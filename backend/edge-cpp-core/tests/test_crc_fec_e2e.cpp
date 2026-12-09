#include "../include/crc_integrity.hpp"
#include "../include/fec_codec.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iomanip>
#include <iostream>

int main() {
    using namespace itantra::edge;

    static_assert(kFecParityBitOffset + kFecParityBits == kCrc16BitOffset,
                  "FEC parity must immediately precede CRC-16 without overlap");
    static_assert(kCrc16BitOffset + kCrc16Bits == kFrameBits,
                  "CRC-16 must end at bit 192");

    constexpr std::size_t kProtectedBytes = kCrc16BitOffset / 8;  // 22 bytes (176 bits)
    constexpr std::size_t kParitySymbols  = 2;                    // 2 parity bytes -> corrects 1 byte

    RsGenerator gen{};
    assert(rs_build_generator(kParitySymbols, gen));

    DecodedFrameData input{};
    input.gps_packed      = 0x0123456789ABCDULL & ((1ULL << kGpsBits) - 1ULL);
    input.triage_packed   = 0x15U;
    input.phonemes        = {0x02U, 0x04U, 0x08U, 0x10U, 0x20U, 0x3FU};
    input.intent_slots    = {12U, 345U, 678U};
    input.prosody_rms     = 4U;
    input.prosody_pitch   = 5U;
    input.prosody_vad     = 1U;
    input.prosody_cadence = 3U;
    input.sensor_word     = 0x02A1U;
    input.fec_parity      = 0U;
    input.crc16           = 0U;

    // 1. Transmit path: pack payload -> encode RS parity into fec_parity -> compute & store CRC-16 last
    TransponderFrame tx_frame{};
    encode_frame(tx_frame, input);
    assert(rs_encode_payload_parity(tx_frame, gen));

    const std::uint16_t tx_crc = compute_frame_crc16(tx_frame, kProtectedBytes);
    set_frame_crc16_field(tx_frame, tx_crc);

    const std::uint32_t expected_parity = get_frame_fec_parity(tx_frame);
    assert(expected_parity != 0U);
    assert(get_frame_crc16_field(tx_frame) == tx_crc);

    // 2. Inject a 1-byte error into the payload (byte 5)
    TransponderFrame rx_frame = tx_frame;
    const std::uint8_t original_byte = rx_frame.raw[5];
    rx_frame.raw[5] = gf8_add(rx_frame.raw[5], 0x5DU);
    assert(rx_frame.raw[5] != original_byte);

    // 3. Receive path step A: CRC check detects corruption before FEC runs
    const std::uint16_t rx_stored_crc = get_frame_crc16_field(rx_frame);
    assert(!verify_frame_crc16(rx_frame, rx_stored_crc, kProtectedBytes));

    // 4. Receive path step B: FEC repairs the corrupted payload byte and preserves fec_parity
    assert(rs_decode_payload_parity(rx_frame, gen));
    assert(rx_frame.raw[5] == original_byte);
    assert(get_frame_fec_parity(rx_frame) == expected_parity);

    // 5. Refresh CRC over repaired frame and confirm CRC check passes afterward
    const std::uint16_t repaired_crc = compute_frame_crc16(rx_frame, kProtectedBytes);
    set_frame_crc16_field(rx_frame, repaired_crc);
    assert(repaired_crc == tx_crc);
    assert(verify_frame_crc16(rx_frame, repaired_crc, kProtectedBytes));

    const DecodedFrameData decoded = decode_frame(rx_frame);
    assert(decoded.gps_packed == input.gps_packed);
    assert(decoded.triage_packed == input.triage_packed);
    assert(decoded.phonemes == input.phonemes);
    assert(decoded.intent_slots == input.intent_slots);
    assert(decoded.sensor_word == input.sensor_word);
    assert(decoded.fec_parity == expected_parity);
    assert(decoded.crc16 == repaired_crc);

    std::cout << "PASS: E2E CRC + FEC order verified (CRC=0x"
              << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
              << repaired_crc << ", payload byte 5 restored to 0x"
              << std::setw(2) << static_cast<unsigned>(original_byte)
              << ", CRC valid post-repair)." << std::dec << "\n";
    return 0;
}