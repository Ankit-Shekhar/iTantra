#pragma once

#include "itransponder.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace itantra::edge {

// GF(2^6) over GF(2) using primitive polynomial p(x) = x^6 + x + 1 (0b1000011 = 0x43)
inline constexpr std::uint8_t  kGf6Poly        = 0x43U;
inline constexpr std::size_t   kGf6Order       = 64;
inline constexpr std::size_t   kGf6Period      = 63;

// GF(2^8) byte-symbol field over GF(2) using p(x) = x^8 + x^4 + x^3 + x^2 + 1 (0x11D), alpha = 2
inline constexpr std::uint16_t kGf8Poly        = 0x11DU;
inline constexpr std::size_t   kGf8Order       = 256;
inline constexpr std::size_t   kGf8Period      = 255;

// Reed-Solomon configuration bounds over GF(2^8)
inline constexpr std::size_t   kMaxRsParity    = 32;
inline constexpr std::size_t   kPayloadBytes   = (kPayloadBits + 7) / 8;  // 19 bytes (151 bits)
inline constexpr std::size_t   kMaxFrameRsParityBytes = kFecParityBits / 8;  // 3 bytes (24 bits)

struct Gf6Tables {
    std::array<std::uint8_t, kGf6Period + 1> exp{};  // alpha^i mod p(alpha)
    std::array<int, kGf6Order> log{};                 // discrete log (-1 for 0)
};

struct Gf8Tables {
    std::array<std::uint8_t, kGf8Period + 1> exp{};  // alpha^i mod p(alpha) (exp[255] == 1)
    std::array<int, kGf8Order> log{};                 // discrete log (-1 for 0)
};

struct RsGenerator {
    std::size_t nsym{0};                                // Number of parity symbols (2*t)
    std::array<std::uint8_t, kMaxRsParity + 1> poly{};  // Descending coefficients: poly[0] = 1
};

const Gf6Tables& get_gf6_tables() noexcept;

constexpr std::uint8_t gf6_add(std::uint8_t a, std::uint8_t b) noexcept {
    return static_cast<std::uint8_t>((a ^ b) & 0x3FU);
}

std::uint8_t gf6_mul(std::uint8_t a, std::uint8_t b) noexcept;
std::uint8_t gf6_inv(std::uint8_t a) noexcept;
std::uint8_t gf6_div(std::uint8_t a, std::uint8_t b) noexcept;

const Gf8Tables& get_gf8_tables() noexcept;

constexpr std::uint8_t gf8_add(std::uint8_t a, std::uint8_t b) noexcept {
    return static_cast<std::uint8_t>(a ^ b);
}

std::uint8_t gf8_mul(std::uint8_t a, std::uint8_t b) noexcept;
std::uint8_t gf8_inv(std::uint8_t a) noexcept;
std::uint8_t gf8_div(std::uint8_t a, std::uint8_t b) noexcept;

// Builds g(x) = prod_{i=0}^{nsym-1} (x - alpha^i) over GF(2^8) with primitive root alpha = 2.
bool rs_build_generator(std::size_t nsym, RsGenerator& out_gen) noexcept;

// Computes systematic RS parity bytes for `data[0..data_len-1]` using `gen`.
// `parity_out` must hold at least `gen.nsym` bytes.
bool rs_encode_systematic(const std::uint8_t* data,
                          std::size_t data_len,
                          const RsGenerator& gen,
                          std::uint8_t* parity_out,
                          std::size_t parity_capacity) noexcept;

// Evaluates syndromes S[i] = R(alpha^i) for i = 0..gen.nsym-1 over received `codeword`
// (`codeword_len = data_len + gen.nsym`). Returns true if all syndromes are zero.
bool rs_compute_syndromes(const std::uint8_t* codeword,
                          std::size_t codeword_len,
                          const RsGenerator& gen,
                          std::uint8_t* syndromes_out,
                          std::size_t syndromes_capacity) noexcept;

// Verifies and corrects up to floor(gen.nsym / 2) symbol errors in-place on `codeword_inout`.
// Returns true if `codeword_inout` is valid or successfully corrected; false if uncorrectable.
bool rs_decode_correct(std::uint8_t* codeword_inout,
                       std::size_t codeword_len,
                       const RsGenerator& gen) noexcept;

// Step 2D: Encodes payload bytes (0..kPayloadBytes-1) into `frame.fec_parity`
// (up to kMaxFrameRsParityBytes = 3 bytes / 24 bits inside the 25-bit FEC slice).
bool rs_encode_payload_parity(TransponderFrame& frame, const RsGenerator& gen) noexcept;

// Step 2D: Verifies and corrects payload/parity bytes using `frame.fec_parity` and `gen`,
// writing corrected payload bytes back into `frame.raw[0..kPayloadBytes-1]`.
bool rs_decode_payload_parity(TransponderFrame& frame, const RsGenerator& gen) noexcept;

}  // namespace itantra::edge