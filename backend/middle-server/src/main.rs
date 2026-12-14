use std::collections::{HashMap, VecDeque};
use std::sync::{Arc, Mutex};

use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use axum::response::IntoResponse;
use axum::routing::{get, post};
use axum::{Json, Router};
use basecamp_services::{
    compute_crc16_ccitt_false, FrameBuilder, ItantraError, Prosody, TelemetryPacket, WireFrame,
    FRAME_BYTES, GPS_PACKED_MASK, INTENT_SLOT_COUNT, PHONEME_COUNT, PROTECTED_CRC_BYTES,
};
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum TransportKind {
    DirectHttp,
    BleRelay,
    LoraGateway,
    Replay,
}

impl Default for TransportKind {
    fn default() -> Self {
        Self::DirectHttp
    }
}

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "snake_case")]
pub enum FecStatus {
    Ok,
    Repaired,
    Failed,
    Unchecked,
}

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "snake_case")]
pub enum TtsStatus {
    Pending,
    Spoken,
    Failed,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct IntegrityConfig {
    #[serde(default = "default_protected_bytes")]
    pub protected_bytes: usize,
    #[serde(default = "default_parity_symbols")]
    pub parity_symbols: usize,
    pub crc16: Option<u16>,
    #[serde(default = "default_attempt_rs_repair")]
    pub attempt_rs_repair: bool,
}

fn default_protected_bytes() -> usize {
    PROTECTED_CRC_BYTES
}

fn default_parity_symbols() -> usize {
    2
}

fn default_attempt_rs_repair() -> bool {
    true
}

impl Default for IntegrityConfig {
    fn default() -> Self {
        Self {
            protected_bytes: PROTECTED_CRC_BYTES,
            parity_symbols: 2,
            crc16: None,
            attempt_rs_repair: true,
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ProsodyDto {
    pub rms: u8,
    pub pitch: u8,
    pub vad: u8,
    pub cadence: u8,
}

impl From<Prosody> for ProsodyDto {
    fn from(p: Prosody) -> Self {
        Self {
            rms: p.rms,
            pitch: p.pitch,
            vad: p.vad,
            cadence: p.cadence,
        }
    }
}

impl From<ProsodyDto> for Prosody {
    fn from(p: ProsodyDto) -> Self {
        Self {
            rms: p.rms,
            pitch: p.pitch,
            vad: p.vad,
            cadence: p.cadence,
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct TelemetryPacketDto {
    pub gps_packed: u64,
    pub triage_packed: u8,
    pub phonemes: [u8; PHONEME_COUNT],
    pub intent_slots: [u16; INTENT_SLOT_COUNT],
    pub prosody: ProsodyDto,
    pub sensor_word: u16,
    #[serde(default)]
    pub fec_parity: u32,
    #[serde(default)]
    pub crc16: u16,
}

impl From<TelemetryPacket> for TelemetryPacketDto {
    fn from(pkt: TelemetryPacket) -> Self {
        Self {
            gps_packed: pkt.gps_packed,
            triage_packed: pkt.triage_packed,
            phonemes: pkt.phonemes,
            intent_slots: pkt.intent_slots,
            prosody: ProsodyDto::from(pkt.prosody),
            sensor_word: pkt.sensor_word,
            fec_parity: pkt.fec_parity,
            crc16: pkt.crc16,
        }
    }
}

impl TryFrom<TelemetryPacketDto> for TelemetryPacket {
    type Error = ErrorResponse;

    fn try_from(dto: TelemetryPacketDto) -> Result<Self, Self::Error> {
        let mut pkt = FrameBuilder::new()
            .gps_strict(dto.gps_packed)
            .map_err(|_| ErrorResponse {
                error_code: "INVALID_GPS_RANGE".to_string(),
                message: format!("gps_packed exceeds 51-bit wire limit ({GPS_PACKED_MASK})"),
                packet_id: None,
                retryable: false,
            })?
            .triage_packed(dto.triage_packed)
            .phonemes(dto.phonemes)
            .intent_slots(dto.intent_slots)
            .prosody(Prosody::from(dto.prosody))
            .sensor_word(dto.sensor_word)
            .build();
        pkt.fec_parity = dto.fec_parity;
        pkt.crc16 = dto.crc16;
        Ok(pkt)
    }
}

#[derive(Debug, Clone, Deserialize)]
pub struct IngestFrameRequest {
    pub packet_id: String,
    pub source_device_id: String,
    #[serde(default)]
    pub transport: TransportKind,
    pub captured_at_ms: u64,
    pub wire_hex: String,
    #[serde(default)]
    pub integrity: IntegrityConfig,
    pub packet_hint: Option<TelemetryPacketDto>,
}

#[derive(Debug, Clone, Deserialize)]
pub struct BatchIngestRequest {
    pub frames: Vec<IngestFrameRequest>,
}

#[derive(Debug, Clone, Serialize)]
pub struct IngestFrameResponse {
    pub accepted: bool,
    pub duplicate: bool,
    pub packet_id: String,
    pub fec_status: FecStatus,
    pub crc_valid: bool,
    pub packet: TelemetryPacketDto,
    pub queue_seq: u64,
}

#[derive(Debug, Clone, Serialize)]
pub struct BatchItemResult {
    pub packet_id: Option<String>,
    pub accepted: bool,
    pub response: Option<IngestFrameResponse>,
    pub error: Option<ErrorResponse>,
}

#[derive(Debug, Clone, Serialize)]
pub struct BatchIngestResponse {
    pub results: Vec<BatchItemResult>,
}

#[derive(Debug, Clone, Serialize)]
pub struct TtsDispatchEvent {
    pub queue_seq: u64,
    pub packet_id: String,
    pub source_device_id: String,
    pub priority: String,
    pub fec_status: FecStatus,
    pub crc_valid: bool,
    pub wire_hex: String,
    pub packet: TelemetryPacketDto,
    pub tts_status: TtsStatus,
}

#[derive(Debug, Clone, Serialize)]
pub struct QueueResponse {
    pub items: Vec<TtsDispatchEvent>,
}

#[derive(Debug, Clone, Deserialize)]
pub struct AckRequest {
    pub status: TtsStatus,
    pub audio_duration_ms: Option<u64>,
}

#[derive(Debug, Clone, Serialize)]
pub struct AckResponse {
    pub packet_id: String,
    pub tts_status: TtsStatus,
    pub audio_duration_ms: Option<u64>,
}

#[derive(Debug, Clone, Serialize)]
pub struct StoredTelemetryRecord {
    pub queue_seq: u64,
    pub packet_id: String,
    pub source_device_id: String,
    pub transport: TransportKind,
    pub captured_at_ms: u64,
    pub wire_hex: String,
    pub fec_status: FecStatus,
    pub crc_valid: bool,
    pub packet: TelemetryPacketDto,
    pub tts_status: TtsStatus,
    pub audio_duration_ms: Option<u64>,
}

#[derive(Debug, Clone, Serialize)]
pub struct ErrorResponse {
    pub error_code: String,
    pub message: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub packet_id: Option<String>,
    pub retryable: bool,
}

impl IntoResponse for ErrorResponse {
    fn into_response(self) -> axum::response::Response {
        let status = match self.error_code.as_str() {
            "NOT_FOUND" => StatusCode::NOT_FOUND,
            "CODEC_ERROR" => StatusCode::UNPROCESSABLE_ENTITY,
            _ => StatusCode::BAD_REQUEST,
        };
        (status, Json(self)).into_response()
    }
}

#[derive(Debug, Default)]
struct ServerStore {
    next_seq: u64,
    by_packet_id: HashMap<String, StoredTelemetryRecord>,
    queue: VecDeque<TtsDispatchEvent>,
}

#[derive(Clone)]
struct AppState {
    store: Arc<Mutex<ServerStore>>,
}

#[derive(Debug, Deserialize)]
struct QueueQuery {
    #[serde(default)]
    after_seq: u64,
    #[serde(default = "default_limit")]
    limit: usize,
}

fn default_limit() -> usize {
    20
}

fn parse_wire_hex(hex: &str, packet_id: &str) -> Result<WireFrame, ErrorResponse> {
    let trimmed = hex.trim();
    if trimmed.len() != FRAME_BYTES * 2 {
        return Err(ErrorResponse {
            error_code: "INVALID_WIRE_HEX".to_string(),
            message: format!(
                "wire_hex must be exactly {} hex characters",
                FRAME_BYTES * 2
            ),
            packet_id: Some(packet_id.to_string()),
            retryable: false,
        });
    }

    let mut raw = [0u8; FRAME_BYTES];
    for i in 0..FRAME_BYTES {
        let byte_str = &trimmed[i * 2..i * 2 + 2];
        raw[i] = u8::from_str_radix(byte_str, 16).map_err(|_| ErrorResponse {
            error_code: "INVALID_WIRE_HEX".to_string(),
            message: format!("invalid hex byte at offset {i}"),
            packet_id: Some(packet_id.to_string()),
            retryable: false,
        })?;
    }

    Ok(WireFrame { raw })
}

fn to_hex(raw: &[u8; FRAME_BYTES]) -> String {
    let mut out = String::with_capacity(FRAME_BYTES * 2);
    for b in raw {
        out.push_str(&format!("{b:02x}"));
    }
    out
}

fn map_codec_err(err: ItantraError, packet_id: &str) -> ErrorResponse {
    ErrorResponse {
        error_code: "CODEC_ERROR".to_string(),
        message: err.to_string(),
        packet_id: Some(packet_id.to_string()),
        retryable: false,
    }
}

fn process_ingest(
    store: &mut ServerStore,
    req: IngestFrameRequest,
) -> Result<IngestFrameResponse, ErrorResponse> {
    if req.packet_id.trim().len() < 8 || req.source_device_id.trim().is_empty() {
        return Err(ErrorResponse {
            error_code: "INVALID_METADATA".to_string(),
            message: "packet_id (>=8 chars) and source_device_id are required".to_string(),
            packet_id: Some(req.packet_id),
            retryable: false,
        });
    }

    if let Some(existing) = store.by_packet_id.get(&req.packet_id) {
        return Ok(IngestFrameResponse {
            accepted: true,
            duplicate: true,
            packet_id: existing.packet_id.clone(),
            fec_status: existing.fec_status,
            crc_valid: existing.crc_valid,
            packet: existing.packet.clone(),
            queue_seq: existing.queue_seq,
        });
    }

    if let Some(hint) = &req.packet_hint {
        let _ = TelemetryPacket::try_from(hint.clone())?;
    }

    let mut wire = parse_wire_hex(&req.wire_hex, &req.packet_id)?;
    let protected = req.integrity.protected_bytes;
    if protected == 0 || protected > FRAME_BYTES {
        return Err(ErrorResponse {
            error_code: "INVALID_INTEGRITY_CONFIG".to_string(),
            message: "protected_bytes must be in 1..=24".to_string(),
            packet_id: Some(req.packet_id),
            retryable: false,
        });
    }

    let computed_crc = compute_crc16_ccitt_false(&wire.raw[..protected])
        .map_err(|e| map_codec_err(e, &req.packet_id))?;
    let expected_crc = req.integrity.crc16.unwrap_or(computed_crc);

    let mut crc_valid = wire
        .verify_crc16(protected, expected_crc)
        .unwrap_or(false);

    let mut fec_status = FecStatus::Unchecked;
    if req.integrity.parity_symbols > 0 {
        if !crc_valid && req.integrity.attempt_rs_repair {
            match wire.decode_rs_parity(req.integrity.parity_symbols) {
                Ok(()) => {
                    let repaired_crc = compute_crc16_ccitt_false(&wire.raw[..protected])
                        .map_err(|e| map_codec_err(e, &req.packet_id))?;
                    crc_valid = wire
                        .verify_crc16(protected, repaired_crc)
                        .unwrap_or(false);
                    fec_status = if crc_valid {
                        FecStatus::Repaired
                    } else {
                        FecStatus::Failed
                    };
                }
                Err(_) => {
                    fec_status = FecStatus::Failed;
                }
            }
        } else if crc_valid {
            fec_status = FecStatus::Ok;
        }
    } else if crc_valid {
        fec_status = FecStatus::Ok;
    }

    let decoded_packet = wire
        .to_packet()
        .map_err(|e| map_codec_err(e, &req.packet_id))?;
    let mut packet_dto = TelemetryPacketDto::from(decoded_packet);
    packet_dto.crc16 = expected_crc;

    store.next_seq += 1;
    let queue_seq = store.next_seq;
    let canonical_hex = to_hex(&wire.raw);

    let priority = if packet_dto.triage_packed >= 0x10 {
        "high".to_string()
    } else {
        "normal".to_string()
    };

    let event = TtsDispatchEvent {
        queue_seq,
        packet_id: req.packet_id.clone(),
        source_device_id: req.source_device_id.clone(),
        priority,
        fec_status,
        crc_valid,
        wire_hex: canonical_hex.clone(),
        packet: packet_dto.clone(),
        tts_status: TtsStatus::Pending,
    };

    let record = StoredTelemetryRecord {
        queue_seq,
        packet_id: req.packet_id.clone(),
        source_device_id: req.source_device_id,
        transport: req.transport,
        captured_at_ms: req.captured_at_ms,
        wire_hex: canonical_hex,
        fec_status,
        crc_valid,
        packet: packet_dto.clone(),
        tts_status: TtsStatus::Pending,
        audio_duration_ms: None,
    };

    store.by_packet_id.insert(req.packet_id.clone(), record);
    store.queue.push_back(event);

    Ok(IngestFrameResponse {
        accepted: true,
        duplicate: false,
        packet_id: req.packet_id,
        fec_status,
        crc_valid,
        packet: packet_dto,
        queue_seq,
    })
}

async fn healthz() -> impl IntoResponse {
    Json(serde_json::json!({ "status": "ok", "codec": "basecamp-services" }))
}

async fn ingest_frame(
    State(state): State<AppState>,
    Json(req): Json<IngestFrameRequest>,
) -> Result<impl IntoResponse, ErrorResponse> {
    let mut store = state.store.lock().unwrap();
    let resp = process_ingest(&mut store, req)?;
    Ok((StatusCode::ACCEPTED, Json(resp)))
}

async fn ingest_batch(
    State(state): State<AppState>,
    Json(req): Json<BatchIngestRequest>,
) -> impl IntoResponse {
    let mut store = state.store.lock().unwrap();
    let mut results = Vec::with_capacity(req.frames.len());
    for item in req.frames {
        let pid = Some(item.packet_id.clone());
        match process_ingest(&mut store, item) {
            Ok(resp) => results.push(BatchItemResult {
                packet_id: pid,
                accepted: true,
                response: Some(resp),
                error: None,
            }),
            Err(err) => results.push(BatchItemResult {
                packet_id: pid,
                accepted: false,
                response: None,
                error: Some(err),
            }),
        }
    }
    Json(BatchIngestResponse { results })
}

async fn get_queue(
    State(state): State<AppState>,
    Query(q): Query<QueueQuery>,
) -> impl IntoResponse {
    let store = state.store.lock().unwrap();
    let items: Vec<TtsDispatchEvent> = store
        .queue
        .iter()
        .filter(|e| e.queue_seq > q.after_seq && e.tts_status == TtsStatus::Pending)
        .take(q.limit.clamp(1, 100))
        .cloned()
        .collect();
    Json(QueueResponse { items })
}

async fn ack_tts(
    State(state): State<AppState>,
    Path(packet_id): Path<String>,
    Json(req): Json<AckRequest>,
) -> Result<impl IntoResponse, ErrorResponse> {
    let mut store = state.store.lock().unwrap();
    let record = store.by_packet_id.get_mut(&packet_id).ok_or_else(|| ErrorResponse {
        error_code: "NOT_FOUND".to_string(),
        message: "packet_id not found".to_string(),
        packet_id: Some(packet_id.clone()),
        retryable: false,
    })?;

    record.tts_status = req.status;
    record.audio_duration_ms = req.audio_duration_ms;

    if let Some(ev) = store.queue.iter_mut().find(|e| e.packet_id == packet_id) {
        ev.tts_status = req.status;
    }

    Ok(Json(AckResponse {
        packet_id,
        tts_status: req.status,
        audio_duration_ms: req.audio_duration_ms,
    }))
}

async fn get_telemetry(
    State(state): State<AppState>,
    Path(packet_id): Path<String>,
) -> Result<impl IntoResponse, ErrorResponse> {
    let store = state.store.lock().unwrap();
    let record = store.by_packet_id.get(&packet_id).ok_or_else(|| ErrorResponse {
        error_code: "NOT_FOUND".to_string(),
        message: "packet_id not found".to_string(),
        packet_id: Some(packet_id),
        retryable: false,
    })?;
    Ok(Json(record.clone()))
}

#[tokio::main]
async fn main() {
    let state = AppState {
        store: Arc::new(Mutex::new(ServerStore::default())),
    };

    let app = Router::new()
        .route("/healthz", get(healthz))
        .route("/api/v1/telemetry/frames", post(ingest_frame))
        .route("/api/v1/telemetry/batch", post(ingest_batch))
        .route("/api/v1/basecamp/queue", get(get_queue))
        .route("/api/v1/basecamp/ack/:packet_id", post(ack_tts))
        .route("/api/v1/telemetry/:packet_id", get(get_telemetry))
        .with_state(state);

    let addr = "127.0.0.1:8080";
    let listener = tokio::net::TcpListener::bind(addr).await.unwrap();
    println!("middle-server listening on http://{addr}");
    axum::serve(listener, app).await.unwrap();
}