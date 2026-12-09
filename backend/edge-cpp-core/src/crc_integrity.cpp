#include "../include/crc_integrity.hpp"

namespace itantra::edge {

std::uint16_t compute_crc16_ccitt_false(const std::uint8_t* data, std::size_t length) noexcept {
    std::uint16_t crc = kCrc16CcittFalseInit;

    if (data == nullptr || length == 0) {
        return static_cast<std::uint16_t>(crc ^ kCrc16CcittFalseXorOut);
    }

    for (std::size_t i = 0; i < length; ++i) {
        crc = static_cast<std::uint16_t>(
            crc ^ static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[i]) << 8));

        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = static_cast<std::uint16_t>((crc << 1) ^ kCrc16CcittFalsePoly);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1);
            }
        }
    }

    return static_cast<std::uint16_t>(crc ^ kCrc16CcittFalseXorOut);
}

std::uint16_t compute_frame_crc16(const TransponderFrame& frame,
                                  std::size_t payload_bytes) noexcept {
    if (payload_bytes > kFrameBytes) {
        payload_bytes = kFrameBytes;
    }
    return compute_crc16_ccitt_false(frame.raw.data(), payload_bytes);
}

bool verify_frame_crc16(const TransponderFrame& frame,
                        std::uint16_t expected_crc,
                        std::size_t payload_bytes) noexcept {
    return compute_frame_crc16(frame, payload_bytes) == expected_crc;
}

}  // namespace itantra::edge