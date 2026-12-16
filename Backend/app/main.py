from __future__ import annotations

import os
import shutil
import uuid
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from fastapi import FastAPI, File, HTTPException, UploadFile
from PIL import Image, UnidentifiedImageError

APP_DIR = Path(__file__).resolve().parent
DATA_DIR = Path(os.getenv("IPPA_OUTPUT_DIR", str(APP_DIR.parent / "data")))
UPLOAD_DIR = DATA_DIR / "uploads"
UPLOAD_DIR.mkdir(parents=True, exist_ok=True)

app = FastAPI(title="IPPA Photo-to-World API", version="0.1.0")
JOBS: dict[str, dict[str, Any]] = {}


@app.get("/health")
def health() -> dict[str, str]:
    return {"status": "ok", "service": "ippa-reconstruction-api"}


@app.post("/api/v1/jobs", status_code=202)
async def create_job(file: UploadFile = File(...)) -> dict[str, str]:
    if file.content_type not in {"image/jpeg", "image/png", "image/webp"}:
        raise HTTPException(415, "Upload a JPG, PNG, or WebP image.")

    job_id = uuid.uuid4().hex
    suffix = Path(file.filename or "image.jpg").suffix.lower()
    if suffix not in {".jpg", ".jpeg", ".png", ".webp"}:
        suffix = ".jpg"
    target = UPLOAD_DIR / f"{job_id}{suffix}"

    try:
        with target.open("wb") as out:
            shutil.copyfileobj(file.file, out)
        with Image.open(target) as image:
            image.verify()
    except (UnidentifiedImageError, OSError):
        target.unlink(missing_ok=True)
        raise HTTPException(400, "The uploaded file is not a valid image.")

    JOBS[job_id] = {
        "job_id": job_id,
        "status": "queued",
        "scene_url": "",
        "message": (
            "Image accepted. Configure a GPU worker for person removal, "
            "inpainting, monocular depth, and GLB export."
        ),
        "created_at": datetime.now(timezone.utc).isoformat(),
        "source_file": str(target),
    }
    return {"job_id": job_id, "status": "queued"}


@app.get("/api/v1/jobs/{job_id}")
def get_job(job_id: str) -> dict[str, str]:
    job = JOBS.get(job_id)
    if not job:
        raise HTTPException(404, "Job not found.")
    return {key: str(job.get(key, "")) for key in ("job_id", "status", "scene_url", "message")}
