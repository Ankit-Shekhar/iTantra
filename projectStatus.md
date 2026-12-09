# Project iTantra — Status, Roadmap & Folder Plan

## Folder Structure

```text
iTantra/
  backend/
    android-daemon/
    basecamp-services/
    colab-pipelines/
    edge-cpp-core/
  contracts/
  frontend/
```

---

## Completed Tasks

* **`backend/edge-cpp-core` Framing (`ITransponder.hpp`, `tests/test_payload.cpp`):** Verified 24-byte (`192`-bit) `TransponderFrame` serialization and round-trip decoding with non-overlapping slices: `151`-bit payload, `25`-bit FEC parity (`kFecParityBitOffset = 151`), and `16`-bit CRC-16 (`kCrc16BitOffset = 176`).
* **`backend/edge-cpp-core` Integrity (`include/crc_integrity.hpp`, `src/crc_integrity.cpp`, `tests/test_crc.cpp`):** Implemented and verified **CRC-16/CCITT-FALSE** (`poly = 0x1021`, `init = 0xFFFF`, `refin = false`, `refout = false`, `xorout = 0x0000`, `check = 0x29B1` for `"123456789"`), frame CRC computation/verification, and 1-bit corruption rejection without overwriting `fec_parity`.
* **`backend/edge-cpp-core` Galois Fields & Reed-Solomon (`include/fec_codec.hpp`, `src/fec_codec.cpp`, `tests/test_fec.cpp`):** Built and verified $GF(2^6)$ and $GF(2^8)$ (`0x11D`, $\alpha = 2$) lookup tables, inverses, and division; Reed-Solomon generator polynomial and systematic parity encoding; syndrome evaluation; Berlekamp-Massey + Chien search + Forney error correction; and `TransponderFrame` payload parity encode/decode.
* **`backend/edge-cpp-core` End-to-End CRC + FEC Order (`tests/test_crc_fec_e2e.cpp`):** Verified transmit ordering (encode payload -> encode RS parity into `fec_parity` -> compute/store CRC-16 at offset `176`) and receive recovery (detect CRC mismatch on damaged payload byte -> repair byte via FEC -> confirm CRC passes post-repair).

---

## Current Completion Status

* **`backend/edge-cpp-core`:** Core protocol math and tests verified; build hygiene, `CMakeLists.txt`, and C ABI facade remaining.
* **`contracts`:** Not started.
* **`backend/android-daemon`:** Not started.
* **`backend/colab-pipelines`:** Not started.
* **`backend/basecamp-services`:** Not started.
* **`frontend`:** Not started.

---

## Upcoming Tasks (Sequential Order Across Folders)

### 1. `backend/edge-cpp-core` (Finish Core Library & ABI)
1. Add `.gitignore` ignoring `*.exe`, `*.o`, `*.obj`, and `*.out`.
2. Add `include/itantra_c_api.h` and `src/itantra_c_api.cpp` with `extern "C"` POD interfaces and export macros.
3. Add `CMakeLists.txt` with C++20, static/shared library targets, hidden default symbol visibility, and test targets.
4. Add boundary, zero-value, and uncorrectable (`> t` symbol error) tests and verify zero compiler warnings under `-std=c++20 -Wall -Wextra -Wpedantic`.

### 2. `contracts` (Shared Protocol & API Contracts)
1. Document the canonical 24-byte (`192`-bit) bit layout, offsets (`151` and `176`), and `CRC-16/CCITT-FALSE` specification (`0x1021`, `init = 0xFFFF`, `check = 0x29B1`).
2. Define API/message schemas and shared test vectors used by `backend/*` and `frontend`.

### 3. `backend/android-daemon` (Android Edge Daemon & Native Bridge)
1. Set up Android CMake / NDK build configuration and target ABIs.
2. Implement the native/JNI daemon bridge invoking `edge-cpp-core` to serialize frames, apply FEC/CRC-16, and queue frames offline.
3. Add local queue persistence, retry/backoff handling, and uplink dispatch to `basecamp-services`.

### 4. `backend/colab-pipelines` (ML / Signal / Synthesis Pipelines)
1. Organize Colab workflows for phoneme, prosody, intent, or sensor feature pipelines and synthetic distress test data.
2. Export models, lookup parameters, and test vectors compatible with `contracts/` and `ITransponder.hpp`.

### 5. `backend/basecamp-services` (Backend Ingestion, Storage & Base-Camp Services)
1. Build ingestion endpoints/services that accept frames/telemetry and validate CRC-16 and FEC status per `contracts/`.
2. Add Redis caching, deduplication, and queueing alongside database storage for frames, incidents, and audit logs.
3. Implement base-camp synthesis/alerting APIs and package services with `Dockerfile` and `docker-compose.yml`.

### 6. `frontend` (Base-Camp & Operator Interface)
1. Build operator views for incoming distress alerts, decoded telemetry fields, integrity/FEC diagnostics, and incident status.
2. Connect `frontend` to `basecamp-services` using the schemas defined in `contracts/`.