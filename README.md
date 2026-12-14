# iTantra (इ-तन्त्र) — Mark 85 Prototype

**Offline-First Emergency Telemetry, Edge DSP & Voice-to-Packet Communication System**

iTantra is an emergency communication architecture built for disaster zones where cellular networks and internet infrastructure are unavailable. Following the **Mark 85** specification, it compresses spoken distress signals, paralinguistic trauma cues, triage states, and sub-meter coordinates into a deterministic **24-byte (192-bit) wire frame** capable of surviving noisy Bluetooth Low Energy (BLE) beacon hops, automatic error recovery, and spoken reconstruction at rescue basecamps.

---

## System Architecture

```text
┌─────────────────────────────┐   BLE Beacons / SoftAP / Relay   ┌────────────────────────────────────┐
│    Android Field Handset    │ ───────────────────────────────▶ │           Middle Server            │
│  (DSP + IMU + Intent -> 24B)│                                  │  (Rust / Axum + C++20 Codec FFI)   │
└─────────────────────────────┘                                  └─────────────────┬──────────────────┘
                                                                                   │ Queue / Poll / Stream
                                                                                   ▼
                                                                 ┌────────────────────────────────────┐
                                                                 │     Basecamp Voice Synthesizer     │
                                                                 │ (Decoded Telemetry + Prosody TTS)  │
                                                                 └────────────────────────────────────┘
```

### Core Pillars
1. **Edge Codec (`backend/edge-cpp-core`)**: C++20 shared library implementing deterministic 24-byte bit-packing, CRC-16/CCITT-FALSE validation, and Reed-Solomon forward error correction (FEC).
2. **Rust Domain & FFI Bridge (`backend/basecamp-services`)**: Memory-safe Rust wrappers generated via `bindgen` that enforce wire invariants (51-bit GPS masking, bounds checks) and isolate unsafe C ABI calls.
3. **Middle Server (`backend/middle-server`)**: Asynchronous `axum` HTTP service handling frame ingestion, automatic RS byte recovery, `packet_id` deduplication, and TTS dispatch queueing.
4. **Basecamp Voice Synthesizer *(In Progress)***: Consumes queued telemetry events and renders spoken alerts (with prosody/urgency framing) for basecamp responders.
5. **Android Field Handset *(Planned)***: Runs offline audio DSP, IMU shock watchdogs, JNI/NDK codec encoding, and BLE beacon broadcasting.

---

## Mathematical & Physics Formulation (Mark 85)

### 1. Information Theory & Channel Coding
- **Joint Source-Channel Compression Ratio**:
  $$\eta = \frac{S_{\text{raw}}}{S_{\text{payload}}} = \frac{96{,}000\text{ bytes}}{24\text{ bytes}} = 4{,}000\times$$
  Compresses a 3-second, 16 kHz, 16-bit mono audio buffer (96 KB) into a 24-byte (192-bit) frame.
- **Shannon Channel Capacity**:
  $$C = B \log_2\!\left(1 + \frac{P_r}{N_0 B}\right)$$
- **BCH(63, 56) Galois Field FEC**: Block length $n = 63$, information $k = 56$, parity $n - k = 7$ over $GF(2^6)$ with primitive polynomial $p(x) = x^6 + x + 1$; Hamming bound $d_{\min} \ge 2t + 1 \implies t = \lfloor (d_{\min} - 1)/2 \rfloor$.
- **Reed-Solomon RS(8, 5) Burst Erasure Coding**: Codeword $N = 8$, message $K = 5$ over $GF(2^8)$, satisfying $2e + E \le N - K = 3$ during deep fading nulls.

### 2. Acoustic DSP & Paralinguistics
- **RMS Loudness Quantization**:
  $$\text{RMS} = \sqrt{\frac{1}{N}\sum_{i=1}^{N} x^2[i]}$$
  Mapped to log-scale energy bounds $[-45\text{ dBFS}, -3\text{ dBFS}]$.
- **Fundamental Frequency ($F_0$) via YIN Autocorrelation**:
  $$d_t(\tau) = \sum_{j=1}^{W} (x[j] - x[j+\tau])^2, \qquad d'_t(\tau) = \begin{cases} 1, & \tau = 0 \\ \dfrac{d_t(\tau)}{\frac{1}{\tau}\sum_{j=1}^{\tau} d_t(j)}, & \tau > 0 \end{cases}$$
  Detects stress-induced pitch spikes via $F_0 = f_s / \tau^*$.
- **Acoustic Cavity Reverberation (Sabine-Eyring)**:
  $$RT_{60} = \frac{0.161 \cdot V}{A} = \frac{0.161 \cdot V}{\sum_i S_i \alpha_i}$$
  Distinguishes open voids ($RT_{60} > 150\text{ ms}$) from crushed substrates ($RT_{60} < 30\text{ ms}$).

### 3. Kinematics, Shock & Biosensing
- **Inertial Shock Vector Magnitude**:
  $$\vert{}a(t)\vert{} = \sqrt{a_x^2(t) + a_y^2(t) + a_z^2(t)} > 5.0g$$
  Sampled at 100 Hz to trigger structural collapse / impact state machines.
- **Ballistocardiography (BCG) Micro-Recoil Filter**: 4th-order Butterworth bandpass ($0.8\text{–}3.5\text{ Hz}$) to isolate $1\text{–}5\text{ Hz}$ aortic micro-accelerations ($0.005g \le \vert{}a_{\text{aortic}}\vert{} \le 0.02g$).

### 4. RF Link Budget, Ranging & Altimetry
- **Friis Transmission Equation**:
  $$P_r = P_t + G_t + G_r + 20\log_{10}\!\left(\frac{c}{4\pi d f}\right) - L_{\text{absorption}}$$
- **Ground-Plane Directive Gain**:
  $$E_{\text{total}}(\theta) = 2 E_0 \sin\!\left(\frac{2\pi h}{\lambda}\cos\theta\right)$$
- **Predictive Signal Fade Derivative**:
  $$\frac{d(\text{RSRP})}{dt} < \tau_{\text{critical}}$$
- **Flash-to-Bang Radio-Acoustic Ranging**:
  $$d = v_{\text{acoustic}} \times (t_{\text{acoustic}} - t_{\text{radio}}) \approx 343\text{ m/s} \times \Delta t, \qquad \Delta d_{\min} = \frac{v_{\text{acoustic}}}{f_s}$$
- **Barometric Hypsometric Altimetry**:
  $$\Delta h = \frac{R \cdot T}{g \cdot M}\ln\!\left(\frac{P_{\text{base}}}{P_{\text{victim}}}\right)$$

### 5. Thermodynamic Survival Governor
- **72-Hour Current Budget**:
  $$I_{\text{budget}} = \frac{C_{\text{batt}}}{72\text{ h}}, \qquad I_{\text{avg}} = D \cdot I_{\text{active}} + (1 - D)\cdot I_{\text{sleep}} \le I_{\text{budget}}$$

---

## Special & Signature Features (Mark 85)

- **Autonomous High-G Impact & Immobility Watchdog**: Detects accelerometer spikes **$> 5g$**, starts a **180-second immobility timer**, opens a **30-second local veto window** (to cancel false alarms), and runs **passive BCG** to check for vital micro-recoils before escalating.
- **Barometric Z-Axis Depth**: Uses differential air pressure (`Sensor.TYPE_PRESSURE`) for multi-story collapse depth with graceful GPS elevation fallback.
- **Dual-Stream Edge DSP & Varnamala Codec**: Combines RNNoise-style pre-filtering, quantized intent slots, 6-phoneme articulatory packing, a 12-bit prosody vector (`rms`, `pitch`, `vad`, `cadence`), and a 4-bit ambient hazard fingerprint (water, rubble, wind, fire).
- **Unequal Semantic Error Protection (USEP)**: Prioritizes survival core bits (GPS + triage), semantic intent slots, and acoustic DNA differently under severe packet loss.
- **Zero-Install Radio Dispatch & Mesh Rotation**: Targets non-connectable BLE advertising, open SoftAP SSID fallback for civilian discovery, and battery-aware rotational sleep across nearby handsets.
- **Predictive Geo-Buffer & Dual-Path Escalation**: Monitors RSRP fade velocity to flush trajectory vectors before dead zones and supports server-side escalation timers.
- **Paralinguistic Basecamp Reconstruction**: Maps decoded prosody and hazard tags into spoken alerts so responders hear urgency, not just raw coordinates.

---

## 24-Byte Wire Frame Specification

| Field | Size / Constraint | Description |
| :--- | :--- | :--- |
| `gps_packed` | 51 bits (`0` to `2^51 - 1`) | Quantized latitude/longitude coordinate block |
| `triage_packed` | 8 bits (`u8`) | Severity and emergency triage classification |
| `phonemes` | 6 × `u8` | Compact phonetic distress tokens |
| `intent_slots` | 3 × `u16` | Structured emergency intent identifiers |
| `prosody` | 4 × `u8` (`rms`, `pitch`, `vad`, `cadence`) | Vocal urgency and speech cadence indicators |
| `sensor_word` | 16 bits (`u16`) | Device/environmental telemetry flags |
| `fec_parity` | 2 parity symbols (default) | Reed-Solomon error-correction parity |
| `crc16` | 16 bits (`u16`) | CRC-16/CCITT-FALSE checksum over protected bytes |

---

## Repository Structure

```text
iTantra/
├── backend/
│   ├── edge-cpp-core/         # C++20 bit-packing, CRC-16, and Reed-Solomon shared library
│   ├── basecamp-services/     # Rust FFI bindings + typed TelemetryPacket & WireFrame crate
│   └── middle-server/         # Axum REST API for ingestion, RS repair, dedup, and TTS queue
├── contracts/
│   └── middle_server/
│       └── version_1/
│           ├── openapi.yaml                   # OpenAPI 3.1 endpoint specification
│           └── telemetry_frame_schema.json    # JSON Schema v1 for wire/packet DTOs
└── README.md
```

---

## Prerequisites & Local Setup (Windows / MSYS2 UCRT64)

- **C++ Toolchain**: MSYS2 UCRT64 (`g++` with C++20 support, `cmake`)
- **Rust Toolchain**: `stable-x86_64-pc-windows-gnu` with `cargo` and `libclang` (for `bindgen`)
- **Runtime `PATH`**: Include both your compiled C++ shared library folder (`backend/edge-cpp-core/build-shared`) and MSYS2 runtime (`C:\msys64\ucrt64\bin`).

---

## Building & Running

### 1. Run Rust FFI & Error-Correction Tests
```bash
cd backend/basecamp-services
cargo test -- --nocapture
```

### 2. Start the Middle Server
```bash
cd backend/middle-server
cargo run
```
Listens on `http://127.0.0.1:8080`.

---

## API Overview (`v1`)

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/healthz` | Service liveness and C++/Rust codec readiness check |
| `POST` | `/api/v1/telemetry/frames` | Ingest a 48-char hex frame, run RS repair + CRC-16 check, deduplicate, and enqueue |
| `POST` | `/api/v1/telemetry/batch` | Batch upload offline-buffered frames from a relay node |
| `GET` | `/api/v1/basecamp/queue` | Poll pending `TtsDispatchEvent` items (`?after_seq=0&limit=20`) |
| `POST` | `/api/v1/basecamp/ack/{packet_id}` | Acknowledge spoken playback (`spoken` / `failed`) and record duration |
| `GET` | `/api/v1/telemetry/{packet_id}` | Inspect stored frame metadata, integrity status, and TTS state |

---

## Project Roadmap

- [x] **Phase 1 — Core Codec (`edge-cpp-core`)**: 24-byte packing, CRC-16, Reed-Solomon FEC, and C ABI tests.
- [x] **Phase 2 — Rust FFI Domain Layer (`basecamp-services`)**: `bindgen` integration, `TelemetryPacket`, `FrameBuilder`, and `WireFrame`.
- [x] **Phase 3 — Middle Server & API Contracts**: OpenAPI v1, JSON Schema, ingestion pipeline, deduplication, and queue endpoints.
- [ ] **Phase 4 — Basecamp Voice Synthesizer**: Queue consumer and prosody-aware spoken alert playback.
- [ ] **Phase 5 — Android Field Handset**: Offline DSP, $>5g$ shock watchdog, JNI/NDK codec bridge, and BLE beacon broadcasting.
```