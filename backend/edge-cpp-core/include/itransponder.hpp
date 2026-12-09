#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace itantra::edge {

// ============================================================================
// Frame Dimensions & Non-Overlapping Bit Budget (24 bytes = 192 bits total)
// ============================================================================
inline constexpr std::size_t kFrameBytes = 24;
inline constexpr std::size_t kFrameBits  = kFrameBytes * 8;  // 192 bits

// Payload Field Bit Widths
inline constexpr std::size_t kGpsBits            = 51;  // Sub-meter latitude/longitude packed field
inline constexpr std::size_t kTriageBits         = 6;   // Triage status & casualty count
inline constexpr std::size_t kPhonemeBits        = 36;  // 6 Varnamala phonemes x 6 bits each
inline constexpr std::size_t kSinglePhonemeBits  = 6;
inline constexpr std::size_t kPhonemeCount       = 6;
inline constexpr std::size_t kIntentBits         = 30;  // 3 emergency intent slots x 10 bits
inline constexpr std::size_t kSingleIntentBits   = 10;
inline constexpr std::size_t kIntentSlotCount    = 3;

// 12-Bit Prosody Vector (3 + 3 + 3 + 3 = 12 bits)
inline constexpr std::size_t kProsodyRmsBits     = 3;
inline constexpr std::size_t kProsodyPitchBits   = 3;
inline constexpr std::size_t kProsodyVadBits     = 3;
inline constexpr std::size_t kProsodyCadenceBits = 3;
inline constexpr std::size_t kProsodyTotalBits   =
    kProsodyRmsBits + kProsodyPitchBits + kProsodyVadBits + kProsodyCadenceBits;

// 16-Bit Sensor / Scene / Telemetry Word
inline constexpr std::size_t kSensorBlockBits  = 16;
inline constexpr std::size_t kAmbientSceneBits = 4;

// Non-overlapping Integrity & Parity Regions (151 + 25 + 16 = 192 bits)
inline constexpr std::size_t kPayloadBits      =
    kGpsBits + kTriageBits + kPhonemeBits + kIntentBits + kProsodyTotalBits + kSensorBlockBits;  // 151 bits
inline constexpr std::size_t kFecParityBits    = 25;  // Dedicated FEC parity slice (does not touch CRC)
inline constexpr std::size_t kCrc16Bits        = 16;  // Dedicated CRC-16/CCITT-FALSE slice (does not touch FEC)

// Explicit Bit Offsets in the 192-Bit Frame
inline constexpr std::size_t kGpsBitOffset       = 0;
inline constexpr std::size_t kTriageBitOffset    = kGpsBitOffset + kGpsBits;                 // 51
inline constexpr std::size_t kPhonemeBitOffset   = kTriageBitOffset + kTriageBits;           // 57
inline constexpr std::size_t kIntentBitOffset    = kPhonemeBitOffset + kPhonemeBits;         // 93
inline constexpr std::size_t kProsodyBitOffset   = kIntentBitOffset + kIntentBits;           // 123
inline constexpr std::size_t kSensorBitOffset    = kProsodyBitOffset + kProsodyTotalBits;    // 135
inline constexpr std::size_t kFecParityBitOffset = kSensorBitOffset + kSensorBlockBits;      // 151
inline constexpr std::size_t kCrc16BitOffset     = kFecParityBitOffset + kFecParityBits;    // 176

static_assert(kPayloadBits + kFecParityBits + kCrc16Bits == kFrameBits,
              "Payload + FEC parity + CRC-16 must equal exactly 192 bits");
static_assert(kCrc16BitOffset + kCrc16Bits == kFrameBits,
              "CRC-16 field must end cleanly at bit 192");
static_assert(kProsodyTotalBits == 12, "Prosody vector must be exactly 12 bits");
static_assert(kPhonemeCount * kSinglePhonemeBits == kPhonemeBits, "Phoneme bit width mismatch");
static_assert(kIntentSlotCount * kSingleIntentBits == kIntentBits, "Intent bit width mismatch");

// ============================================================================
// Ambient Scene Fingerprints (4-bit code)
// ============================================================================
enum class AmbientScene : std::uint8_t {
    Unknown = 0x0,
    Water   = 0x1,
    Rubble  = 0x2,
    Wind    = 0x3,
    Fire    = 0x4
};

// ============================================================================
// Decoded High-Level Frame View
// ============================================================================
struct DecodedFrameData {
    std::uint64_t gps_packed{0};                                // 51-bit value
    std::uint8_t  triage_packed{0};                              // 6-bit value
    std::array<std::uint8_t, kPhonemeCount> phonemes{};          // Six 6-bit Varnamala codes
    std::array<std::uint16_t, kIntentSlotCount> intent_slots{};  // Three 10-bit codebook indices

    // 12-bit prosody components (each 3 bits)
    std::uint8_t prosody_rms{0};
    std::uint8_t prosody_pitch{0};
    std::uint8_t prosody_vad{0};
    std::uint8_t prosody_cadence{0};

    // 16-bit sensor/scene/telemetry word
    std::uint16_t sensor_word{0};

    // Dedicated non-overlapping FEC parity and CRC-16 fields
    std::uint32_t fec_parity{0};  // Uses lower kFecParityBits (25 bits)
    std::uint16_t crc16{0};       // 16-bit CRC-16/CCITT-FALSE value
};

// ============================================================================
// Packed 24-Byte Wire Frame
// ============================================================================
#pragma pack(push, 1)
struct TransponderFrame {
    std::array<std::uint8_t, kFrameBytes> raw{};
};
#pragma pack(pop)

static_assert(sizeof(TransponderFrame) == kFrameBytes,
              "TransponderFrame must be strictly 24 bytes (192 bits)");
static_assert(alignof(TransponderFrame) == 1,
              "TransponderFrame must have 1-byte alignment");

// ============================================================================
// Bit-Stream Packing & Unpacking Helpers (Big-Endian Bit Order)
// ============================================================================
constexpr void pack_bits(std::array<std::uint8_t, kFrameBytes>& buf,
                         std::size_t bit_offset,
                         std::size_t bit_width,
                         std::uint64_t value) noexcept {
    if (bit_width == 0 || bit_width > 64 || (bit_offset + bit_width) > kFrameBits) {
        return;
    }
    const std::uint64_t mask = (bit_width == 64) ? ~0ULL : ((1ULL << bit_width) - 1ULL);
    const std::uint64_t clean_val = value & mask;

    for (std::size_t i = 0; i < bit_width; ++i) {
        const std::size_t src_bit = bit_width - 1 - i;
        const std::uint8_t bit = static_cast<std::uint8_t>((clean_val >> src_bit) & 1ULL);
        const std::size_t abs_bit = bit_offset + i;
        const std::size_t byte_idx = abs_bit / 8;
        const std::size_t bit_in_byte = 7 - (abs_bit % 8);

        if (bit != 0U) {
            buf[byte_idx] = static_cast<std::uint8_t>(buf[byte_idx] | (1U << bit_in_byte));
        } else {
            buf[byte_idx] = static_cast<std::uint8_t>(buf[byte_idx] & ~(1U << bit_in_byte));
        }
    }
}

constexpr std::uint64_t unpack_bits(const std::array<std::uint8_t, kFrameBytes>& buf,
                                    std::size_t bit_offset,
                                    std::size_t bit_width) noexcept {
    if (bit_width == 0 || bit_width > 64 || (bit_offset + bit_width) > kFrameBits) {
        return 0ULL;
    }
    std::uint64_t out = 0ULL;
    for (std::size_t i = 0; i < bit_width; ++i) {
        const std::size_t abs_bit = bit_offset + i;
        const std::size_t byte_idx = abs_bit / 8;
        const std::size_t bit_in_byte = 7 - (abs_bit % 8);
        const std::uint64_t bit = (buf[byte_idx] >> bit_in_byte) & 1ULL;
        out = (out << 1) | bit;
    }
    return out;
}

constexpr std::uint16_t pack_prosody_12bit(std::uint8_t rms_3b,
                                         std::uint8_t pitch_3b,
                                         std::uint8_t vad_3b,
                                         std::uint8_t cadence_3b) noexcept {
    return static_cast<std::uint16_t>(
        ((rms_3b & 0x07U) << 9) |
        ((pitch_3b & 0x07U) << 6) |
        ((vad_3b & 0x07U) << 3) |
        (cadence_3b & 0x07U));
}

constexpr void unpack_prosody_12bit(std::uint16_t prosody_12b,
                                    std::uint8_t& rms_3b,
                                    std::uint8_t& pitch_3b,
                                    std::uint8_t& vad_3b,
                                    std::uint8_t& cadence_3b) noexcept {
    rms_3b     = static_cast<std::uint8_t>((prosody_12b >> 9) & 0x07U);
    pitch_3b   = static_cast<std::uint8_t>((prosody_12b >> 6) & 0x07U);
    vad_3b     = static_cast<std::uint8_t>((prosody_12b >> 3) & 0x07U);
    cadence_3b = static_cast<std::uint8_t>(prosody_12b & 0x07U);
}

constexpr void set_frame_fec_parity(TransponderFrame& frame, std::uint32_t parity_val) noexcept {
    pack_bits(frame.raw, kFecParityBitOffset, kFecParityBits, parity_val);
}

constexpr std::uint32_t get_frame_fec_parity(const TransponderFrame& frame) noexcept {
    return static_cast<std::uint32_t>(
        unpack_bits(frame.raw, kFecParityBitOffset, kFecParityBits));
}

constexpr void set_frame_crc16_field(TransponderFrame& frame, std::uint16_t crc_val) noexcept {
    pack_bits(frame.raw, kCrc16BitOffset, kCrc16Bits, crc_val);
}

constexpr std::uint16_t get_frame_crc16_field(const TransponderFrame& frame) noexcept {
    return static_cast<std::uint16_t>(
        unpack_bits(frame.raw, kCrc16BitOffset, kCrc16Bits));
}

constexpr void encode_frame(TransponderFrame& frame, const DecodedFrameData& data) noexcept {
    frame.raw.fill(0U);

    pack_bits(frame.raw, kGpsBitOffset, kGpsBits, data.gps_packed);
    pack_bits(frame.raw, kTriageBitOffset, kTriageBits, data.triage_packed);

    for (std::size_t i = 0; i < kPhonemeCount; ++i) {
        pack_bits(frame.raw,
                  kPhonemeBitOffset + (i * kSinglePhonemeBits),
                  kSinglePhonemeBits,
                  data.phonemes[i]);
    }

    for (std::size_t i = 0; i < kIntentSlotCount; ++i) {
        pack_bits(frame.raw,
                  kIntentBitOffset + (i * kSingleIntentBits),
                  kSingleIntentBits,
                  data.intent_slots[i]);
    }

    const std::uint16_t prosody = pack_prosody_12bit(
        data.prosody_rms, data.prosody_pitch, data.prosody_vad, data.prosody_cadence);
    pack_bits(frame.raw, kProsodyBitOffset, kProsodyTotalBits, prosody);
    pack_bits(frame.raw, kSensorBitOffset, kSensorBlockBits, data.sensor_word);

    // Separate non-overlapping parity and CRC-16 slots
    set_frame_fec_parity(frame, data.fec_parity);
    set_frame_crc16_field(frame, data.crc16);
}

constexpr DecodedFrameData decode_frame(const TransponderFrame& frame) noexcept {
    DecodedFrameData out{};

    out.gps_packed = unpack_bits(frame.raw, kGpsBitOffset, kGpsBits);
    out.triage_packed = static_cast<std::uint8_t>(
        unpack_bits(frame.raw, kTriageBitOffset, kTriageBits));

    for (std::size_t i = 0; i < kPhonemeCount; ++i) {
        out.phonemes[i] = static_cast<std::uint8_t>(
            unpack_bits(frame.raw,
                        kPhonemeBitOffset + (i * kSinglePhonemeBits),
                        kSinglePhonemeBits));
    }

    for (std::size_t i = 0; i < kIntentSlotCount; ++i) {
        out.intent_slots[i] = static_cast<std::uint16_t>(
            unpack_bits(frame.raw,
                        kIntentBitOffset + (i * kSingleIntentBits),
                        kSingleIntentBits));
    }

    const auto prosody = static_cast<std::uint16_t>(
        unpack_bits(frame.raw, kProsodyBitOffset, kProsodyTotalBits));
    unpack_prosody_12bit(
        prosody, out.prosody_rms, out.prosody_pitch, out.prosody_vad, out.prosody_cadence);

    out.sensor_word = static_cast<std::uint16_t>(
        unpack_bits(frame.raw, kSensorBitOffset, kSensorBlockBits));

    out.fec_parity = get_frame_fec_parity(frame);
    out.crc16      = get_frame_crc16_field(frame);

    return out;
}

}  // namespace itantra::edge