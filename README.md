# iTantra (SIH PS26173)

Decoupled monorepo for **Project iTantra**, structured so frontend and backend work proceed independently with lightweight local builds.

## Repository Layout
- `contracts/` — Shared protocol notes, schemas, and mock data between frontend and backend.
- `frontend/` — Frontend workspace (Android UI + Base Camp web/desktop UI).
- `backend/` — Backend & edge systems workspace:
  - `colab-pipelines/` — Google Colab model prep, quantization, and exported artifacts.
  - `edge-cpp-core/` — Portable C++20 engine (`include/`, `src/`, `tests/`).
  - `android-daemon/` — Android native/NDK bridge and background services.
  - `basecamp-services/` — Rust crates and Tauri gateway for Base Camp.

## Workflow & Hardware Notes
- Heavy ML training/quantization stays in **Google Colab**, not on low-spec local machines.
- Pure C++20 modules are compiled and tested locally via CLI (`g++`) before touching mobile builds.