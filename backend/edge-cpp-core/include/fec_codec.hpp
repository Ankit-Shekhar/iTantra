#pragma once

#include "ITransponder.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace itantra::edge {

// GF(2^6) over GF(2) using primitive polynomial p(x) = x^6 + x + 1 (0b1000011 = 0x43)
inline constexpr std::uint8_t  kGf6Poly        = 0x43U;
inline constexpr std::size_t   kGf6Order       = 64;
inline constexpr std::size_t   kGf6Period      = 63;

// GF(2^8) byte-symbol field helpers
inline constexpr std::uint16_t kGf8Poly        = 0x11DU;  // x^8 + x^4 + x^3 + x^2 + 1
inline constexpr std::size_t   kGf8Order       = 256;
inline constexpr std::size_t   kGf8Period      = 255;

struct Gf6Tables {
    std::array<std::uint8_t, kGf6Period + 1> exp{};  // alpha^i mod p(alpha)
    std::array<int, kGf6Order> log{};                 // discrete log (-1 for 0)
};

const Gf6Tables& get_gf6_tables() noexcept;

constexpr std::uint8_t gf6_add(std::uint8_t a, std::uint8_t b) noexcept {
    return static_cast<std::uint8_t>((a ^ b) & 0x3FU);
}

std::uint8_t gf6_mul(std::uint8_t a, std::uint8_t b) noexcept;
std::uint8_t gf6_inv(std::uint8_t a) noexcept;
std::uint8_t gf6_div(std::uint8_t a, std::uint8_t b) noexcept;

constexpr std::uint8_t gf8_add(std::uint8_t a, std::uint8_t b) noexcept {
    return static_cast<std::uint8_t>(a ^ b);
}

std::uint8_t gf8_mul(std::uint8_t a, std::uint8_t b) noexcept;

}  // namespace itantra::edge