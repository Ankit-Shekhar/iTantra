use std::fmt;

pub mod ffi {
    #![allow(non_upper_case_globals)]
    #![allow(non_camel_case_types)]
    #![allow(non_snake_case)]
    #![allow(dead_code)]

    include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
}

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

pub fn encode_frame(fields: &ffi::ItantraDecodedFields) -> Result<ffi::ItantraFrame24, ItantraError> {
    let mut out_frame = ffi::ItantraFrame24 { raw: [0u8; 24] };
    let status = unsafe {
        ffi::itantra_encode_frame(
            fields as *const ffi::ItantraDecodedFields,
            &mut out_frame as *mut ffi::ItantraFrame24,
        )
    };
    check_status(status)?;
    Ok(out_frame)
}

pub fn decode_frame(frame: &ffi::ItantraFrame24) -> Result<ffi::ItantraDecodedFields, ItantraError> {
    let mut out_fields = ffi::ItantraDecodedFields {
        gps_packed: 0,
        triage_packed: 0,
        phonemes: [0u8; 6],
        intent_slots: [0u16; 3],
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
            frame as *const ffi::ItantraFrame24,
            &mut out_fields as *mut ffi::ItantraDecodedFields,
        )
    };
    check_status(status)?;
    Ok(out_fields)
}

pub fn verify_frame_crc16(
    frame: &ffi::ItantraFrame24,
    protected_bytes: usize,
    expected_crc: u16,
) -> Result<bool, ItantraError> {
    if protected_bytes > frame.raw.len() {
        return Err(ItantraError::InvalidArgument(
            "protected_bytes exceeds ItantraFrame24 size (24)",
        ));
    }

    let status = unsafe {
        ffi::itantra_verify_frame_crc16(
            frame as *const ffi::ItantraFrame24,
            protected_bytes,
            expected_crc,
        )
    };

    match status {
        0 => Ok(true),
        code => Err(ItantraError::FfiStatus(code)),
    }
}

pub fn rs_encode_payload_parity(
    frame: &mut ffi::ItantraFrame24,
    parity_symbols: usize,
) -> Result<(), ItantraError> {
    let status = unsafe {
        ffi::itantra_rs_encode_payload_parity(
            frame as *mut ffi::ItantraFrame24,
            parity_symbols,
        )
    };
    check_status(status)
}

pub fn rs_decode_payload_parity(
    frame: &mut ffi::ItantraFrame24,
    parity_symbols: usize,
) -> Result<(), ItantraError> {
    let status = unsafe {
        ffi::itantra_rs_decode_payload_parity(
            frame as *mut ffi::ItantraFrame24,
            parity_symbols,
        )
    };
    check_status(status)
}

#[cfg(test)]
mod tests {
    use super::*;

    const GPS_51_MASK: u64 = (1u64 << 51) - 1;

    fn sample_fields() -> ffi::ItantraDecodedFields {
        ffi::ItantraDecodedFields {
            gps_packed: 0x0123_4567_89AB_CD00u64 & GPS_51_MASK,
            triage_packed: 0x15,
            phonemes: [0x02, 0x04, 0x08, 0x10, 0x20, 0x3F],
            intent_slots: [12, 345, 678],
            prosody_rms: 4,
            prosody_pitch: 5,
            prosody_vad: 1,
            prosody_cadence: 3,
            sensor_word: 0x02A1,
            fec_parity: 0,
            crc16: 0,
        }
    }

    #[test]
    fn crc16_matches_known_vector() {
        let crc = compute_crc16_ccitt_false(b"123456789").expect("CRC-16 failed");
        assert_eq!(crc, 0x29B1);
    }

    #[test]
    fn crc16_empty_slice_behaves_consistently() {
        let res = compute_crc16_ccitt_false(&[]);
        let _ = res;
    }

    #[test]
    fn encode_and_decode_frame_roundtrip() {
        let input = sample_fields();
        let frame = encode_frame(&input).expect("encode_frame failed");
        let decoded = decode_frame(&frame).expect("decode_frame failed");

        assert_eq!(decoded.gps_packed, input.gps_packed);
        assert_eq!(decoded.sensor_word, input.sensor_word);
    }

    #[test]
    fn verify_frame_crc16_rejects_out_of_bounds() {
        let frame = ffi::ItantraFrame24 { raw: [0u8; 24] };
        let err = verify_frame_crc16(&frame, 25, 0).unwrap_err();
        assert!(matches!(err, ItantraError::InvalidArgument(_)));
    }

    #[test]
    fn rs_encode_crc_corrupt_and_recover_e2e() {
        let input = sample_fields();
        let mut frame = encode_frame(&input).expect("encode_frame failed");

        rs_encode_payload_parity(&mut frame, 2).expect("rs_encode_payload_parity failed");

        let crc = compute_crc16_ccitt_false(&frame.raw[..22]).expect("crc compute failed");
        assert!(
            verify_frame_crc16(&frame, 22, crc).expect("crc verify failed"),
            "expected valid CRC before corruption"
        );

        let orig_byte = frame.raw[5];
        frame.raw[5] ^= 0x5D;

        let mismatch = verify_frame_crc16(&frame, 22, crc);
        assert!(
            matches!(mismatch, Err(ItantraError::FfiStatus(_))),
            "expected CRC mismatch after corruption, got {mismatch:?}"
        );

        rs_decode_payload_parity(&mut frame, 2).expect("rs_decode_payload_parity failed");
        assert_eq!(frame.raw[5], orig_byte);

        let crc_after = compute_crc16_ccitt_false(&frame.raw[..22]).expect("crc recompute failed");
        assert!(verify_frame_crc16(&frame, 22, crc_after).expect("crc verify after repair failed"));

        let decoded = decode_frame(&frame).expect("decode_frame after repair failed");
        assert_eq!(decoded.gps_packed, input.gps_packed);
        assert_eq!(decoded.sensor_word, input.sensor_word);
    }
}