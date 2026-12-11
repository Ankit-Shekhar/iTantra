pub mod ffi {
    #![allow(non_upper_case_globals)]
    #![allow(non_camel_case_types)]
    #![allow(non_snake_case)]
    #![allow(dead_code)]

    include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
}

pub fn compute_crc16_ccitt_false(data: &[u8]) -> u16 {
    let mut out_crc: u16 = 0;
    let ptr = if data.is_empty() {
        std::ptr::null()
    } else {
        data.as_ptr()
    };

    unsafe {
        ffi::itantra_compute_crc16_ccitt_false(ptr, data.len(), &mut out_crc as *mut u16);
    }

    out_crc
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc16_matches_known_vector() {
        // Standard CRC-16/CCITT-FALSE check vector for "123456789" is 0x29B1.
        let crc = compute_crc16_ccitt_false(b"123456789");
        assert_eq!(crc, 0x29B1);
    }

    #[test]
    fn crc16_changes_when_input_changes() {
        let crc_a = compute_crc16_ccitt_false(b"ITANTRA_FRAME_A");
        let crc_b = compute_crc16_ccitt_false(b"ITANTRA_FRAME_B");
        assert_ne!(crc_a, crc_b);
    }

    #[test]
    fn crc16_empty_slice_does_not_crash() {
        let empty: &[u8] = &[];
        let _crc = compute_crc16_ccitt_false(empty);
    }
}