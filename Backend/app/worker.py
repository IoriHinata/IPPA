from __future__ import annotations

import os
from pathlib import Path

import numpy as np
import torch
import trimesh
from PIL import Image, ImageFilter
from transformers import pipeline

_DEVICE = 0 if torch.cuda.is_available() else -1
_SEGMENTER = None
_DEPTH = None
_INPAINTER = None


def _models():
    global _SEGMENTER, _DEPTH, _INPAINTER
    if _SEGMENTER is None:
        _SEGMENTER = pipeline(
            "image-segmentation",
            model=os.getenv("IPPA_SEGMENTATION_MODEL", "facebook/mask2former-swin-base-coco-instance"),
            device=_DEVICE,
        )
    if _DEPTH is None:
        _DEPTH = pipeline(
            "depth-estimation",
            model=os.getenv("IPPA_DEPTH_MODEL", "depth-anything/Depth-Anything-V2-Base-hf"),
            device=_DEVICE,
        )
    return _SEGMENTER, _DEPTH


def _person_mask(image: Image.Image) -> Image.Image:
    segmenter, _ = _models()
    result = segmenter(image)
    mask = Image.new("L", image.size, 0)
    for item in result:
        if str(item.get("label", "")).lower() == "person":
            candidate = item["mask"].convert("L").resize(image.size)
            mask = Image.fromarray(np.maximum(np.asarray(mask), np.asarray(candidate)))
    # Expand the mask slightly to cover edges, shadows and segmentation halos.
    return mask.filter(ImageFilter.MaxFilter(17)).filter(ImageFilter.GaussianBlur(2))


def _remove_people(image: Image.Image, mask: Image.Image) -> Image.Image:
    global _INPAINTER
    if np.asarray(mask).max() < 8:
        return image
    try:
        from diffusers import StableDiffusionInpaintPipeline
        if _INPAINTER is None:
            model_id = os.getenv("IPPA_INPAINT_MODEL", "stable-diffusion-v1-5/stable-diffusion-inpainting")
            dtype = torch.float16 if torch.cuda.is_available() else torch.float32
            _INPAINTER = StableDiffusionInpaintPipeline.from_pretrained(
                model_id, torch_dtype=dtype, safety_checker=None
            )
            _INPAINTER = _INPAINTER.to("cuda" if torch.cuda.is_available() else "cpu")
            if torch.cuda.is_available():
                _INPAINTER.enable_attention_slicing()
        width, height = image.size
        scale = min(1.0, 768 / max(width, height))
        size = (max(64, int(width * scale) // 8 * 8), max(64, int(height * scale) // 8 * 8))
        generated = _INPAINTER(
            prompt="photorealistic continuation of the surrounding landscape, natural background, no people",
            image=image.resize(size),
            mask_image=mask.resize(size),
            num_inference_steps=int(os.getenv("IPPA_INPAINT_STEPS", "25")),
            guidance_scale=7.0,
        ).images[0]
        return generated.resize(image.size)
    except Exception:
        # Deterministic fallback keeps the job usable on machines without a diffusion model.
        import cv2
        source = cv2.cvtColor(np.asarray(image), cv2.COLOR_RGB2BGR)
        binary = (np.asarray(mask) > 16).astype("uint8") * 255
        repaired = cv2.inpaint(source, binary, 7, cv2.INPAINT_TELEA)
        return Image.fromarray(cv2.cvtColor(repaired, cv2.COLOR_BGR2RGB))


def _export_depth_mesh(image: Image.Image, depth_image: Image.Image, destination: Path) -> None:
    max_side = 320
    scale = min(1.0, max_side / max(image.size))
    size = (max(2, int(image.width * scale)), max(2, int(image.height * scale)))
    rgb = np.asarray(image.resize(size, Image.Resampling.LANCZOS).convert("RGB"))
    depth = np.asarray(depth_image.resize(size, Image.Resampling.BICUBIC).convert("L"), dtype=np.float32)
    depth = (depth - depth.min()) / max(float(depth.max() - depth.min()), 1e-6)

    height, width = depth.shape
    yy, xx = np.mgrid[0:height, 0:width]
    # Bounded relief: depth is normalized and deliberately not presented as metric geometry.
    z = (1.0 - depth) * 0.22
    vertices = np.column_stack((
        (xx.reshape(-1) / max(width - 1, 1) - 0.5) * 2.0,
        -(yy.reshape(-1) / max(height - 1, 1) - 0.5) * 2.0,
        z.reshape(-1),
    ))
    faces = []
    for y in range(height - 1):
        row = y * width
        for x in range(width - 1):
            a = row + x
            faces.append((a, a + width, a + 1))
            faces.append((a + 1, a + width, a + width + 1))
    mesh = trimesh.Trimesh(
        vertices=vertices,
        faces=np.asarray(faces, dtype=np.int64),
        vertex_colors=rgb.reshape(-1, 3),
        process=False,
    )
    mesh.export(destination, file_type="glb")


def process_photo(source: Path, output_dir: Path) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    original = Image.open(source).convert("RGB")
    if max(original.size) > 2048:
        original.thumbnail((2048, 2048), Image.Resampling.LANCZOS)
    people_mask = _person_mask(original)
    clean = _remove_people(original, people_mask)
    _, depth_estimator = _models()
    depth_result = depth_estimator(clean)
    depth_image = depth_result["depth"].convert("L")
    clean_path = output_dir / "cleaned.jpg"
    clean.save(clean_path, quality=94)
    scene_path = output_dir / "scene.glb"
    _export_depth_mesh(clean, depth_image, scene_path)
    return scene_path
