use std::fmt;

mod ffi {
    #![allow(non_upper_case_globals)]
    #![allow(non_camel_case_types)]
    #![allow(non_snake_case)]
    #![allow(dead_code)]

    include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
}

pub const FRAME_BYTES: usize = 24;
pub const PROTECTED_CRC_BYTES: usize = 22;
pub const GPS_PACKED_BITS: u32 = 51;
pub const GPS_PACKED_MASK: u64 = (1u64 << GPS_PACKED_BITS) - 1;
pub const PHONEME_COUNT: usize = 6;
pub const INTENT_SLOT_COUNT: usize = 3;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ItantraError {
    InvalidArgument(&'static str),
    FfiStatus(i32),
}

impl fmt::Display for ItantraError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            ItantraError::InvalidArgument(msg) => write!(f, "invalid argument: {msg}"),
            ItantraError::FfiStatus(code) => write!(f, "itantra C API returned error code {code}"),
        }
    }
}

impl std::error::Error for ItantraError {}

fn check_status(code: i32) -> Result<(), ItantraError> {
    if code == 0 {
        Ok(())
    } else {
        Err(ItantraError::FfiStatus(code))
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Prosody {
    pub rms: u8,
    pub pitch: u8,
    pub vad: u8,
    pub cadence: u8,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct TelemetryPacket {
    pub gps_packed: u64,
    pub triage_packed: u8,
    pub phonemes: [u8; PHONEME_COUNT],
    pub intent_slots: [u16; INTENT_SLOT_COUNT],
    pub prosody: Prosody,
    pub sensor_word: u16,
    pub fec_parity: u32,
    pub crc16: u16,
}

impl TelemetryPacket {
    pub fn builder() -> FrameBuilder {
        FrameBuilder::new()
    }

    fn to_ffi(self) -> ffi::ItantraDecodedFields {
        ffi::ItantraDecodedFields {
            gps_packed: self.gps_packed & GPS_PACKED_MASK,
            triage_packed: self.triage_packed,
            phonemes: self.phonemes,
            intent_slots: self.intent_slots,
            prosody_rms: self.prosody.rms,
            prosody_pitch: self.prosody.pitch,
            prosody_vad: self.prosody.vad,
            prosody_cadence: self.prosody.cadence,
            sensor_word: self.sensor_word,
            fec_parity: self.fec_parity,
            crc16: self.crc16,
        }
    }

    fn from_ffi(fields: ffi::ItantraDecodedFields) -> Self {
        Self {
            gps_packed: fields.gps_packed & GPS_PACKED_MASK,
            triage_packed: fields.triage_packed,
            phonemes: fields.phonemes,
            intent_slots: fields.intent_slots,
            prosody: Prosody {
                rms: fields.prosody_rms,
                pitch: fields.prosody_pitch,
                vad: fields.prosody_vad,
                cadence: fields.prosody_cadence,
            },
            sensor_word: fields.sensor_word,
            fec_parity: fields.fec_parity,
            crc16: fields.crc16,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct FrameBuilder {
    packet: TelemetryPacket,
}

impl FrameBuilder {
    pub fn new() -> Self {
        Self::default()
    }

    /// Strictly rejects any value that uses more than 51 bits.
    pub fn gps_strict(mut self, gps_packed: u64) -> Result<Self, ItantraError> {
        if gps_packed > GPS_PACKED_MASK {
            return Err(ItantraError::InvalidArgument(
                "gps_packed exceeds 51-bit wire limit",
            ));
        }
        self.packet.gps_packed = gps_packed;
        Ok(self)
    }

    /// Masks `gps_packed` down to the 51-bit wire representation.
    pub fn gps_masked(mut self, gps_packed: u64) -> Self {
        self.packet.gps_packed = gps_packed & GPS_PACKED_MASK;
        self
    }

    pub fn triage_packed(mut self, triage_packed: u8) -> Self {
        self.packet.triage_packed = triage_packed;
        self
    }

    pub fn phonemes(mut self, phonemes: [u8; PHONEME_COUNT]) -> Self {
        self.packet.phonemes = phonemes;
        self
    }

    pub fn intent_slots(mut self, intent_slots: [u16; INTENT_SLOT_COUNT]) -> Self {
        self.packet.intent_slots = intent_slots;
        self
    }

    pub fn prosody(mut self, prosody: Prosody) -> Self {
        self.packet.prosody = prosody;
        self
    }

    pub fn sensor_word(mut self, sensor_word: u16) -> Self {
        self.packet.sensor_word = sensor_word;
        self
    }

    pub fn build(self) -> TelemetryPacket {
        self.packet
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct WireFrame {
    pub raw: [u8; FRAME_BYTES],
}

impl WireFrame {
    pub fn from_packet(packet: &TelemetryPacket) -> Result<Self, ItantraError> {
        let fields = packet.to_ffi();
        let mut out_frame = ffi::ItantraFrame24 {
            raw: [0u8; FRAME_BYTES],
        };
        let status = unsafe {
            ffi::itantra_encode_frame(
                &fields as *const ffi::ItantraDecodedFields,
                &mut out_frame as *mut ffi::ItantraFrame24,
            )
        };
        check_status(status)?;
        Ok(Self { raw: out_frame.raw })
    }

    pub fn to_packet(&self) -> Result<TelemetryPacket, ItantraError> {
        let frame = ffi::ItantraFrame24 { raw: self.raw };
        let mut out_fields = ffi::ItantraDecodedFields {
            gps_packed: 0,
            triage_packed: 0,
            phonemes: [0u8; PHONEME_COUNT],
            intent_slots: [0u16; INTENT_SLOT_COUNT],
            prosody_rms: 0,
            prosody_pitch: 0,
            prosody_vad: 0,
            prosody_cadence: 0,
            sensor_word: 0,
            fec_parity: 0,
            crc16: 0,
        };
        let status = unsafe {
            ffi::itantra_decode_frame(
                &frame as *const ffi::ItantraFrame24,
                &mut out_fields as *mut ffi::ItantraDecodedFields,
            )
        };
        check_status(status)?;
        Ok(TelemetryPacket::from_ffi(out_fields))
    }

    pub fn encode_rs_parity(&mut self, parity_symbols: usize) -> Result<(), ItantraError> {
        let mut frame = ffi::ItantraFrame24 { raw: self.raw };
        let status =
            unsafe { ffi::itantra_rs_encode_payload_parity(&mut frame, parity_symbols) };
        check_status(status)?;
        self.raw = frame.raw;
        Ok(())
    }

    pub fn decode_rs_parity(&mut self, parity_symbols: usize) -> Result<(), ItantraError> {
        let mut frame = ffi::ItantraFrame24 { raw: self.raw };
        let status =
            unsafe { ffi::itantra_rs_decode_payload_parity(&mut frame, parity_symbols) };
        check_status(status)?;
        self.raw = frame.raw;
        Ok(())
    }

    pub fn compute_crc16_protected(&self, protected_bytes: usize) -> Result<u16, ItantraError> {
        if protected_bytes > FRAME_BYTES {
            return Err(ItantraError::InvalidArgument(
                "protected_bytes exceeds 24-byte frame size",
            ));
        }
        compute_crc16_ccitt_false(&self.raw[..protected_bytes])
    }

    pub fn verify_crc16(
        &self,
        protected_bytes: usize,
        expected_crc: u16,
    ) -> Result<bool, ItantraError> {
        if protected_bytes > FRAME_BYTES {
            return Err(ItantraError::InvalidArgument(
                "protected_bytes exceeds 24-byte frame size",
            ));
        }
        let frame = ffi::ItantraFrame24 { raw: self.raw };
        let status = unsafe {
            ffi::itantra_verify_frame_crc16(&frame, protected_bytes, expected_crc)
        };
        match status {
            0 => Ok(true),
            code => Err(ItantraError::FfiStatus(code)),
        }
    }

    pub fn corrupt_byte(&mut self, index: usize, xor_mask: u8) -> Result<(), ItantraError> {
        let byte = self
            .raw
            .get_mut(index)
            .ok_or(ItantraError::InvalidArgument("frame byte index out of range"))?;
        *byte ^= xor_mask;
        Ok(())
    }
}

/// Computes CRC-16/CCITT-FALSE. Empty slices are explicitly allowed by the C++ ABI
/// and return the initial seed/checksum without dereferencing a null pointer.
pub fn compute_crc16_ccitt_false(data: &[u8]) -> Result<u16, ItantraError> {
    let mut out_crc: u16 = 0;
    let ptr = if data.is_empty() {
        std::ptr::null()
    } else {
        data.as_ptr()
    };

    let status = unsafe {
        ffi::itantra_compute_crc16_ccitt_false(ptr, data.len(), &mut out_crc as *mut u16)
    };
    check_status(status)?;
    Ok(out_crc)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample_packet() -> TelemetryPacket {
        TelemetryPacket::builder()
            .gps_masked(0x0123_4567_89AB_CD00)
            .triage_packed(0x15)
            .phonemes([0x02, 0x04, 0x08, 0x10, 0x20, 0x3F])
            .intent_slots([12, 345, 678])
            .prosody(Prosody {
                rms: 4,
                pitch: 5,
                vad: 1,
                cadence: 3,
            })
            .sensor_word(0x02A1)
            .build()
    }

    #[test]
    fn gps_strict_rejects_overflow_and_accepts_51_bits() {
        let overflow = TelemetryPacket::builder().gps_strict(GPS_PACKED_MASK + 1);
        assert!(matches!(overflow, Err(ItantraError::InvalidArgument(_))));

        let ok = TelemetryPacket::builder()
            .gps_strict(GPS_PACKED_MASK)
            .expect("51-bit max should be valid")
            .build();
        assert_eq!(ok.gps_packed, GPS_PACKED_MASK);
    }

    #[test]
    fn crc16_matches_known_vector_and_empty_edge_case() {
        let crc = compute_crc16_ccitt_false(b"123456789").expect("CRC-16 failed");
        assert_eq!(crc, 0x29B1);

        let empty_crc = compute_crc16_ccitt_false(&[]).expect("empty CRC-16 should succeed");
        assert_ne!(empty_crc, 0x29B1);
    }

    #[test]
    fn packet_roundtrip_via_wire_frame() {
        let packet = sample_packet();
        let wire = WireFrame::from_packet(&packet).expect("encode failed");
        let decoded = wire.to_packet().expect("decode failed");

        assert_eq!(decoded.gps_packed, packet.gps_packed);
        assert_eq!(decoded.triage_packed, packet.triage_packed);
        assert_eq!(decoded.phonemes, packet.phonemes);
        assert_eq!(decoded.intent_slots, packet.intent_slots);
        assert_eq!(decoded.prosody, packet.prosody);
        assert_eq!(decoded.sensor_word, packet.sensor_word);
    }

    #[test]
    fn verify_crc16_rejects_out_of_bounds_and_corrupt_index() {
        let mut wire = WireFrame {
            raw: [0u8; FRAME_BYTES],
        };
        assert!(matches!(
            wire.verify_crc16(FRAME_BYTES + 1, 0),
            Err(ItantraError::InvalidArgument(_))
        ));
        assert!(matches!(
            wire.corrupt_byte(FRAME_BYTES, 0x5D),
            Err(ItantraError::InvalidArgument(_))
        ));
    }

    #[test]
    fn rs_encode_crc_corrupt_and_recover_e2e() {
        let packet = sample_packet();
        let mut wire = WireFrame::from_packet(&packet).expect("encode failed");

        wire.encode_rs_parity(2).expect("RS encode failed");

        let crc = wire
            .compute_crc16_protected(PROTECTED_CRC_BYTES)
            .expect("CRC compute failed");
        assert!(wire.verify_crc16(PROTECTED_CRC_BYTES, crc).expect("CRC verify failed"));

        let orig_byte = wire.raw[5];
        wire.corrupt_byte(5, 0x5D).expect("corrupt failed");
        assert!(matches!(
            wire.verify_crc16(PROTECTED_CRC_BYTES, crc),
            Err(ItantraError::FfiStatus(_))
        ));

        wire.decode_rs_parity(2).expect("RS decode failed");
        assert_eq!(wire.raw[5], orig_byte);

        let crc_after = wire
            .compute_crc16_protected(PROTECTED_CRC_BYTES)
            .expect("CRC recompute failed");
        assert!(wire
            .verify_crc16(PROTECTED_CRC_BYTES, crc_after)
            .expect("CRC re-verify failed"));

        let decoded = wire.to_packet().expect("decode after recovery failed");
        assert_eq!(decoded.gps_packed, packet.gps_packed);
        assert_eq!(decoded.sensor_word, packet.sensor_word);
    }
}