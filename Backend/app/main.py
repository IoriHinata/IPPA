from __future__ import annotations

import os
import threading
import uuid
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from fastapi import FastAPI, File, HTTPException, UploadFile
from fastapi.staticfiles import StaticFiles
from PIL import Image, UnidentifiedImageError

APP_DIR = Path(__file__).resolve().parent
DATA_DIR = Path(os.getenv("IPPA_OUTPUT_DIR", str(APP_DIR.parent / "data"))).resolve()
UPLOAD_DIR = DATA_DIR / "uploads"
JOB_DIR = DATA_DIR / "jobs"
UPLOAD_DIR.mkdir(parents=True, exist_ok=True)
JOB_DIR.mkdir(parents=True, exist_ok=True)
MAX_UPLOAD_BYTES = int(os.getenv("IPPA_MAX_UPLOAD_BYTES", str(20 * 1024 * 1024)))

app = FastAPI(title="IPPA Photo-to-World API", version="0.2.0")
JOBS: dict[str, dict[str, Any]] = {}
JOBS_LOCK = threading.Lock()
EXECUTOR = ThreadPoolExecutor(max_workers=max(1, int(os.getenv("IPPA_WORKERS", "1"))))


def _public_job(job: dict[str, Any]) -> dict[str, str]:
    return {key: str(job.get(key, "")) for key in ("job_id", "status", "scene_url", "message", "created_at")}


def _run_job(job_id: str, source: Path) -> None:
    with JOBS_LOCK:
        JOBS[job_id]["status"] = "processing"
        JOBS[job_id]["message"] = "Detecting people, repairing the image and estimating depth."
    try:
        from app.worker import process_photo
        scene = process_photo(source, JOB_DIR / job_id)
        with JOBS_LOCK:
            JOBS[job_id].update({
                "status": "completed",
                "scene_url": f"/files/jobs/{job_id}/{scene.name}",
                "message": "Scene ready. This is a single-view depth mesh, not a complete 360-degree scan.",
            })
    except Exception as exc:
        with JOBS_LOCK:
            JOBS[job_id].update({
                "status": "failed",
                "message": f"Reconstruction failed: {type(exc).__name__}: {str(exc)[:400]}",
            })


app.mount("/files", StaticFiles(directory=str(DATA_DIR)), name="files")


@app.get("/health")
def health() -> dict[str, str]:
    return {"status": "ok", "service": "ippa-reconstruction-api", "version": "0.2.0"}


@app.post("/api/v1/jobs", status_code=202)
async def create_job(file: UploadFile = File(...)) -> dict[str, str]:
    if file.content_type not in {"image/jpeg", "image/png", "image/webp"}:
        raise HTTPException(415, "Upload a JPG, PNG, or WebP image.")
    payload = await file.read(MAX_UPLOAD_BYTES + 1)
    if not payload or len(payload) > MAX_UPLOAD_BYTES:
        raise HTTPException(413, f"Image must be smaller than {MAX_UPLOAD_BYTES // (1024 * 1024)} MB.")
    job_id = uuid.uuid4().hex
    suffix = {"image/jpeg": ".jpg", "image/png": ".png", "image/webp": ".webp"}[file.content_type]
    target = UPLOAD_DIR / f"{job_id}{suffix}"
    try:
        target.write_bytes(payload)
        with Image.open(target) as image:
            image.verify()
    except (UnidentifiedImageError, OSError):
        target.unlink(missing_ok=True)
        raise HTTPException(400, "The uploaded file is not a valid image.")
    with JOBS_LOCK:
        JOBS[job_id] = {
            "job_id": job_id, "status": "queued", "scene_url": "",
            "message": "Image accepted. Waiting for the reconstruction worker.",
            "created_at": datetime.now(timezone.utc).isoformat(),
        }
    EXECUTOR.submit(_run_job, job_id, target)
    return {"job_id": job_id, "status": "queued"}


@app.get("/api/v1/jobs/{job_id}")
def get_job(job_id: str) -> dict[str, str]:
    with JOBS_LOCK:
        job = JOBS.get(job_id)
        if not job:
            raise HTTPException(404, "Job not found.")
        result = _public_job(job)
    if result["scene_url"]:
        result["scene_url"] = f"{os.getenv('IPPA_PUBLIC_BASE_URL', '').rstrip('/')}{result['scene_url']}"
    return result
