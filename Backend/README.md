# IPPA reconstruction backend

The backend accepts a landscape photograph and manages reconstruction jobs. AI inference is deliberately server-side so Android devices do not need to load large neural networks.

## Development

```bash
python -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
uvicorn app.main:app --host 0.0.0.0 --port 8000
```

OpenAPI docs: `/docs`.

## Pipeline contract

A production worker must run person segmentation, remove detected people with image inpainting, estimate monocular depth, construct a textured depth mesh, and export GLB. The API currently provides job storage/status and a clear processing adapter boundary; it does not pretend to generate a finished 3D scene until model weights and a GPU worker are configured.

Set `IPPA_OUTPUT_DIR` to persistent storage. Do not expose the development server directly to the public internet.
