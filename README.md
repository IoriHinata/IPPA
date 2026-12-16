# IPPA — Photo to World

IPPA is an Android-focused Unreal Engine project that turns one uploaded landscape photograph into an explorable, depth-aware 3D environment.

## Current implementation target

- **Mobile client:** Unreal Engine 5.5 C++ project, Android (ARM64).
- **Reconstruction service:** Python/FastAPI service. Heavy AI inference runs on a server rather than on the phone.
- **Input:** one JPG/PNG landscape photo.
- **Processing:** detect and remove people, inpaint the revealed background, estimate monocular depth, build a textured depth mesh, export GLB.
- **Output:** an explorable 2.5D scene with bounded camera parallax. It is not a metrically exact 360-degree reconstruction: hidden surfaces must be inferred.

## Repository layout

- `IPPA.uproject` — Unreal project descriptor.
- `Source/IPPA/` — Unreal C++ runtime module and reconstruction API client.
- `Backend/` — FastAPI reconstruction service and AI pipeline.
- `Config/` — mobile rendering and Android defaults.

## Build the Unreal Android app

1. Install the matching Unreal Engine 5.5 source/binary build.
2. Install the Android toolchain required by that exact UE release using Epic's Turnkey/Android setup.
3. Generate project files and open `IPPA.uproject`.
4. Build the Development Editor target, then package the Android (ASTC) target for ARM64.

The Unreal Engine installation and Android SDK/NDK are not included in this repository. A GitHub source scaffold alone cannot produce an APK without that toolchain.

## Run the reconstruction backend

See [Backend/README.md](Backend/README.md). The mobile client sends the selected image to the backend and receives a GLB scene URL.

## Important quality note

A single photo provides only one viewpoint. IPPA estimates depth and creates a textured surface; it cannot recover unseen geometry as factual data. The pipeline marks newly generated/inpainted areas as inferred. More photographs or video are needed for a genuinely complete 3D world.
