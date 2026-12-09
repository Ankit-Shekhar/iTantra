#pragma once

#include "ITransponder.hpp"

#include <cstddef>
#include <cstdint>

namespace itantra::edge {

inline constexpr std::uint16_t kCrc16CcittFalsePoly   = 0x1021U;
inline constexpr std::uint16_t kCrc16CcittFalseInit   = 0xFFFFU;
inline constexpr std::uint16_t kCrc16CcittFalseXorOut = 0x0000U;
inline constexpr std::uint16_t kCrc16CcittFalseCheck  = 0x29B1U;  // For ASCII "123456789"

// Computes CRC-16/CCITT-FALSE over a byte buffer (MSB-first, no reflection, xorout = 0x0000).
std::uint16_t compute_crc16_ccitt_false(const std::uint8_t* data, std::size_t length) noexcept;

// Computes CRC-16/CCITT-FALSE across a fixed-size byte array.
template <std::size_t N>
inline std::uint16_t compute_crc16_ccitt_false(const std::array<std::uint8_t, N>& bytes) noexcept {
    return compute_crc16_ccitt_false(bytes.data(), N);
}

// Computes CRC-16/CCITT-FALSE over the first `payload_bytes` of a TransponderFrame.
std::uint16_t compute_frame_crc16(const TransponderFrame& frame,
                                  std::size_t payload_bytes = kFrameBytes - 2) noexcept;

// Verifies whether a 16-bit CRC matches the first `payload_bytes` of a TransponderFrame.
bool verify_frame_crc16(const TransponderFrame& frame,
                        std::uint16_t expected_crc,
                        std::size_t payload_bytes = kFrameBytes - 2) noexcept;

}  // namespace itantra::edge