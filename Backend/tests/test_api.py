from io import BytesIO

from fastapi.testclient import TestClient
from PIL import Image

from app.main import app

client = TestClient(app)


def test_health():
    response = client.get("/health")
    assert response.status_code == 200
    assert response.json()["status"] == "ok"


def test_rejects_non_image_upload():
    response = client.post(
        "/api/v1/jobs",
        files={"file": ("notes.txt", b"not an image", "text/plain")},
    )
    assert response.status_code == 415


def test_accepts_valid_image_and_creates_job():
    buffer = BytesIO()
    Image.new("RGB", (32, 24), color=(30, 120, 80)).save(buffer, format="PNG")
    response = client.post(
        "/api/v1/jobs",
        files={"file": ("landscape.png", buffer.getvalue(), "image/png")},
    )
    assert response.status_code == 202
    job_id = response.json()["job_id"]
    assert response.json()["status"] == "queued"

    status = client.get(f"/api/v1/jobs/{job_id}")
    assert status.status_code == 200
    assert status.json()["job_id"] == job_id
    assert status.json()["status"] in {"queued", "processing", "completed", "failed"}
