#include "itantra_c_api.h"

#include <cassert>
#include <cstring>
#include <iostream>

int main() {
    ItantraDecodedFields in{};
    in.gps_packed = 0x0123456789ABCDULL & ((1ULL << 51) - 1ULL);
    in.triage_packed = 0x15U;
    in.phonemes[0] = 0x02U;
    in.phonemes[1] = 0x04U;
    in.phonemes[2] = 0x08U;
    in.phonemes[3] = 0x10U;
    in.phonemes[4] = 0x20U;
    in.phonemes[5] = 0x3FU;
    in.intent_slots[0] = 12U;
    in.intent_slots[1] = 345U;
    in.intent_slots[2] = 678U;
    in.prosody_rms = 4U;
    in.prosody_pitch = 5U;
    in.prosody_vad = 1U;
    in.prosody_cadence = 3U;
    in.sensor_word = 0x02A1U;

    ItantraFrame24 frame{};
    assert(itantra_encode_frame(&in, &frame) == ITANTRA_OK);
    assert(itantra_rs_encode_payload_parity(&frame, 2) == ITANTRA_OK);

    uint16_t crc = 0U;
    // 176 bits = 22 bytes preceding the 16-bit CRC-16 field at offset 176
    assert(itantra_compute_crc16_ccitt_false(frame.raw, 22, &crc) == ITANTRA_OK);
    assert(itantra_verify_frame_crc16(&frame, 22, crc) == ITANTRA_OK);

    // Corrupt 1 payload byte, confirm CRC mismatch, repair via C ABI RS decode, and re-verify
    const uint8_t orig_byte = frame.raw[5];
    frame.raw[5] ^= 0x5DU;
    assert(itantra_verify_frame_crc16(&frame, 22, crc) == ITANTRA_ERR_CRC_MISMATCH);

    assert(itantra_rs_decode_payload_parity(&frame, 2) == ITANTRA_OK);
    assert(frame.raw[5] == orig_byte);

    assert(itantra_compute_crc16_ccitt_false(frame.raw, 22, &crc) == ITANTRA_OK);
    assert(itantra_verify_frame_crc16(&frame, 22, crc) == ITANTRA_OK);

    ItantraDecodedFields out{};
    assert(itantra_decode_frame(&frame, &out) == ITANTRA_OK);
    assert(out.gps_packed == in.gps_packed);
    assert(out.sensor_word == in.sensor_word);

    std::cout << "PASS: extern C ABI encode, CRC-16, and RS FEC recovery verified.\n";
    return 0;
}