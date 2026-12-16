# IPPA reconstruction backend

FastAPI accepts JPG, PNG and WebP uploads and schedules an asynchronous photo-to-scene job.

## Install and run

Python 3.11+ is recommended. Install PyTorch for the target CUDA/CPU platform first (see https://pytorch.org/get-started/locally/).

```bash
cd Backend
python -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
# For actual AI processing, also install the inference stack:
pip install -r requirements-ai.txt
uvicorn app.main:app --host 0.0.0.0 --port 8000
```

The first job downloads model weights and can take several minutes. A CUDA GPU with 12 GB+ VRAM is strongly recommended. Models can be changed with IPPA_INPAINT_MODEL, IPPA_SEGMENTATION_MODEL and IPPA_DEPTH_MODEL.

## API

- GET /health
- POST /api/v1/jobs — multipart field file; returns a job ID.
- GET /api/v1/jobs/{job_id} — queued / processing / completed / failed status and scene URL.
- /files/jobs/{job_id}/scene.glb — generated GLB; cleaned.jpg is also saved for inspection.

Set IPPA_OUTPUT_DIR to persistent storage, IPPA_PUBLIC_BASE_URL to the externally reachable API origin, and IPPA_MAX_UPLOAD_BYTES to change the upload limit.

## Reconstruction limits

The worker segments people, uses diffusion inpainting when the configured model is available (OpenCV inpainting fallback otherwise), estimates monocular depth, and exports a textured GLB depth mesh. A single photograph cannot reveal hidden sides or provide metrically accurate geometry. The output is a 2.5D, single-view environment with inferred depth—not a full photogrammetry scan. For production, run behind authenticated HTTPS, add persistent job storage/queueing, rate limits, and a dedicated GPU worker.
