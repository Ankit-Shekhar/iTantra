#pragma once

#include "itransponder.hpp"
#include "itantra_edge_export.h"

#include <cstddef>
#include <cstdint>

namespace itantra::edge {

// CRC-16/CCITT-FALSE parameters:
// width = 16, poly = 0x1021, init = 0xFFFF, refin = false, refout = false, xorout = 0x0000, check = 0x29B1
inline constexpr std::uint16_t kCrc16CcittFalsePoly   = 0x1021U;
inline constexpr std::uint16_t kCrc16CcittFalseInit   = 0xFFFFU;
inline constexpr std::uint16_t kCrc16CcittFalseXorOut = 0x0000U;
inline constexpr std::uint16_t kCrc16CcittFalseCheck  = 0x29B1U;

// Number of bits covered by CRC-16 inside a 192-bit TransponderFrame (bits 0..175 = 22 bytes)
inline constexpr std::size_t   kCrcProtectedBits      = kCrc16BitOffset;  // 176
inline constexpr std::size_t   kCrcProtectedBytes     = (kCrcProtectedBits + 7) / 8;  // 22

ITANTRA_EDGE_EXPORT std::uint16_t compute_crc16_ccitt_false(const std::uint8_t* data,
                                                            std::size_t len,
                                                            std::uint16_t init = kCrc16CcittFalseInit) noexcept;

ITANTRA_EDGE_EXPORT std::uint16_t compute_frame_crc16(const TransponderFrame& frame,
                                                      std::size_t protected_bytes = kCrcProtectedBytes) noexcept;

ITANTRA_EDGE_EXPORT bool verify_frame_crc16(const TransponderFrame& frame,
                                            std::uint16_t expected_crc,
                                            std::size_t protected_bytes = kCrcProtectedBytes) noexcept;

}  // namespace itantra::edge