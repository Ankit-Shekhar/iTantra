#include "../include/crc_integrity.hpp"

#include <array>
#include <cassert>
#include <iomanip>
#include <iostream>

int main() {
    using namespace itantra::edge;

    static_assert(kFecParityBitOffset + kFecParityBits == kCrc16BitOffset,
                  "FEC parity slice must immediately precede CRC-16 slice without overlap");
    static_assert(kCrc16BitOffset + kCrc16Bits == kFrameBits,
                  "CRC-16 slice must end at bit 192");

    // 1. Standard check vector: ASCII "123456789" -> 0x29B1 (CRC-16/CCITT-FALSE)
    const std::array<std::uint8_t, 9> check_vec{
        0x31U, 0x32U, 0x33U, 0x34U, 0x35U, 0x36U, 0x37U, 0x38U, 0x39U};
    const std::uint16_t check_crc = compute_crc16_ccitt_false(check_vec.data(), check_vec.size());
    assert(check_crc == kCrc16CcittFalseCheck);

    // 2. Build frame with payload + dedicated FEC parity, then compute and store CRC-16
    constexpr std::uint32_t kParityMask = (1U << kFecParityBits) - 1U;
    constexpr std::size_t kProtectedBytes = kCrc16BitOffset / 8;  // 22 bytes (176 bits)

    TransponderFrame frame{};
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
    input.fec_parity      = 0x01555555U & kParityMask;
    input.crc16           = 0U;

    encode_frame(frame, input);

    const std::uint16_t frame_crc = compute_frame_crc16(frame, kProtectedBytes);
    set_frame_crc16_field(frame, frame_crc);

    // 3. Verify CRC and confirm FEC parity was not overwritten
    const std::uint16_t stored_crc = get_frame_crc16_field(frame);
    assert(stored_crc == frame_crc);
    assert(verify_frame_crc16(frame, stored_crc, kProtectedBytes));
    assert(get_frame_fec_parity(frame) == input.fec_parity);

    const DecodedFrameData decoded = decode_frame(frame);
    assert(decoded.fec_parity == input.fec_parity);
    assert(decoded.crc16 == frame_crc);

    // 4. Flip 1 bit in payload and confirm CRC verification catches it
    TransponderFrame corrupted = frame;
    corrupted.raw[3] ^= 0x01U;
    assert(!verify_frame_crc16(corrupted, stored_crc, kProtectedBytes));

    std::cout << "PASS: CRC-16/CCITT-FALSE check = 0x"
              << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
              << check_crc << ", frame CRC = 0x" << frame_crc
              << ", FEC parity = 0x" << std::setw(7) << decoded.fec_parity
              << ", 1-bit flip rejected." << std::dec << "\n";
    return 0;
}