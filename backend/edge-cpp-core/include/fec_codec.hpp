#pragma once

#include "ITransponder.hpp"
#include "itantra_edge_export.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace itantra::edge {

// GF(2^6) over GF(2) using primitive polynomial p(x) = x^6 + x + 1 (0b1000011 = 0x43)
inline constexpr std::uint8_t  kGf6Poly               = 0x43U;
inline constexpr std::size_t   kGf6Order              = 64;
inline constexpr std::size_t   kGf6Period             = 63;

// GF(2^8) byte-symbol field over GF(2) using p(x) = x^8 + x^4 + x^3 + x^2 + 1 (0x11D), alpha = 2
inline constexpr std::uint16_t kGf8Poly               = 0x11DU;
inline constexpr std::size_t   kGf8Order              = 256;
inline constexpr std::size_t   kGf8Period             = 255;

// Reed-Solomon configuration bounds over GF(2^8)
inline constexpr std::size_t   kMaxRsParity           = 32;
//inline constexpr std::size_t   kPayloadBits          = 151;
inline constexpr std::size_t   kPayloadBytes          = (kPayloadBits + 7) / 8;  // 19 bytes (151 bits)
inline constexpr std::size_t   kMaxFrameRsParityBytes = kFecParityBits / 8;  // 3 bytes (24 bits)

// Binary BCH over GF(2^6) bounds: primitive length n = 2^6 - 1 = 63 bits
inline constexpr std::size_t   kBch6MaxLen            = kGf6Period;  // 63
inline constexpr std::size_t   kBch6MaxT              = 5;
inline constexpr std::size_t   kBch6MaxParity         = 36;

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

// Binary BCH code over GF(2^6) of length `n` (<= 63), `k` data bits, `r = n - k` parity bits.
// `gen_bits_desc[0..r]` holds binary (0/1) coefficients of g(x) from x^r down to x^0.
struct Bch6Code {
    std::size_t t{0};
    std::size_t n{0};
    std::size_t k{0};
    std::size_t r{0};
    std::array<std::uint8_t, kBch6MaxParity + 1> gen_bits_desc{};
};

ITANTRA_EDGE_EXPORT const Gf6Tables& get_gf6_tables() noexcept;

constexpr std::uint8_t gf6_add(std::uint8_t a, std::uint8_t b) noexcept {
    return static_cast<std::uint8_t>((a ^ b) & 0x3FU);
}

ITANTRA_EDGE_EXPORT std::uint8_t gf6_mul(std::uint8_t a, std::uint8_t b) noexcept;
ITANTRA_EDGE_EXPORT std::uint8_t gf6_inv(std::uint8_t a) noexcept;
ITANTRA_EDGE_EXPORT std::uint8_t gf6_div(std::uint8_t a, std::uint8_t b) noexcept;

ITANTRA_EDGE_EXPORT const Gf8Tables& get_gf8_tables() noexcept;

constexpr std::uint8_t gf8_add(std::uint8_t a, std::uint8_t b) noexcept {
    return static_cast<std::uint8_t>(a ^ b);
}

ITANTRA_EDGE_EXPORT std::uint8_t gf8_mul(std::uint8_t a, std::uint8_t b) noexcept;
ITANTRA_EDGE_EXPORT std::uint8_t gf8_inv(std::uint8_t a) noexcept;
ITANTRA_EDGE_EXPORT std::uint8_t gf8_div(std::uint8_t a, std::uint8_t b) noexcept;

ITANTRA_EDGE_EXPORT bool rs_build_generator(std::size_t nsym, RsGenerator& out_gen) noexcept;

ITANTRA_EDGE_EXPORT bool rs_encode_systematic(const std::uint8_t* data,
                                              std::size_t data_len,
                                              const RsGenerator& gen,
                                              std::uint8_t* parity_out,
                                              std::size_t parity_capacity) noexcept;

ITANTRA_EDGE_EXPORT bool rs_compute_syndromes(const std::uint8_t* codeword,
                                              std::size_t codeword_len,
                                              const RsGenerator& gen,
                                              std::uint8_t* syndromes_out,
                                              std::size_t syndromes_capacity) noexcept;

ITANTRA_EDGE_EXPORT bool rs_decode_correct(std::uint8_t* codeword_inout,
                                           std::size_t codeword_len,
                                           const RsGenerator& gen) noexcept;

ITANTRA_EDGE_EXPORT bool rs_encode_payload_parity(TransponderFrame& frame,
                                                  const RsGenerator& gen) noexcept;
ITANTRA_EDGE_EXPORT bool rs_decode_payload_parity(TransponderFrame& frame,
                                                  const RsGenerator& gen) noexcept;

// Builds a narrow-sense binary BCH code over GF(2^6) with error capability `t` and block length `n`
// (default n = 63). Sets `code.k = n - code.r`.
ITANTRA_EDGE_EXPORT bool bch6_build_code(std::size_t t,
                                         Bch6Code& out_code,
                                         std::size_t n = kBch6MaxLen) noexcept;

// Encodes `code.k` message bits (`0` or `1` in `msg_bits[0..code.k-1]`) systematically,
// writing `code.r` parity bits into `parity_bits_out[0..code.r-1]`.
ITANTRA_EDGE_EXPORT bool bch6_encode_systematic(const std::uint8_t* msg_bits,
                                               std::size_t msg_len,
                                               const Bch6Code& code,
                                               std::uint8_t* parity_bits_out,
                                               std::size_t parity_capacity) noexcept;

// Computes 2*t syndromes S_1..S_{2t} over GF(2^6) for codeword bits (`0` or `1`) of length `code.n`.
// Returns true when all syndromes are zero.
ITANTRA_EDGE_EXPORT bool bch6_compute_syndromes(const std::uint8_t* codeword_bits,
                                                std::size_t codeword_len,
                                                const Bch6Code& code,
                                                std::uint8_t* syndromes_out,
                                                std::size_t syndromes_capacity) noexcept;

// Verifies and corrects up to `code.t` bit flips in-place on `codeword_bits_inout[0..code.n-1]`.
// Returns true if valid or corrected; false if uncorrectable.
ITANTRA_EDGE_EXPORT bool bch6_decode_correct(std::uint8_t* codeword_bits_inout,
                                             std::size_t codeword_len,
                                             const Bch6Code& code) noexcept;

}  // namespace itantra::edge