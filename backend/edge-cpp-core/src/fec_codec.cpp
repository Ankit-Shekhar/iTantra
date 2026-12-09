#include "../include/fec_codec.hpp"

namespace itantra::edge {

namespace {

constexpr Gf6Tables build_gf6_tables() noexcept {
    Gf6Tables tables{};
    for (int i = 0; i < static_cast<int>(kGf6Order); ++i) {
        tables.log[i] = -1;
    }

    std::uint8_t val = 1U;
    for (std::size_t i = 0; i < kGf6Period; ++i) {
        tables.exp[i] = val;
        tables.log[val] = static_cast<int>(i);

        const bool msb_set = (val & 0x20U) != 0U;
        val = static_cast<std::uint8_t>((val << 1) & 0x3FU);
        if (msb_set) {
            val = static_cast<std::uint8_t>(val ^ (kGf6Poly & 0x3FU));
        }
    }
    tables.exp[kGf6Period] = tables.exp[0];
    return tables;
}

constexpr Gf8Tables build_gf8_tables() noexcept {
    Gf8Tables tables{};
    for (int i = 0; i < static_cast<int>(kGf8Order); ++i) {
        tables.log[i] = -1;
    }

    std::uint8_t val = 1U;
    for (std::size_t i = 0; i < kGf8Period; ++i) {
        tables.exp[i] = val;
        tables.log[val] = static_cast<int>(i);

        const bool msb_set = (val & 0x80U) != 0U;
        val = static_cast<std::uint8_t>(val << 1);
        if (msb_set) {
            val = static_cast<std::uint8_t>(val ^ static_cast<std::uint8_t>(kGf8Poly & 0xFFU));
        }
    }
    tables.exp[kGf8Period] = tables.exp[0];
    return tables;
}

std::uint8_t gf8_eval_poly_horner(const std::uint8_t* coeffs_msb_first,
                                  std::size_t len,
                                  std::uint8_t x) noexcept {
    std::uint8_t acc = 0U;
    for (std::size_t i = 0; i < len; ++i) {
        acc = gf8_add(gf8_mul(acc, x), coeffs_msb_first[i]);
    }
    return acc;
}

std::uint8_t gf8_eval_asc(const std::uint8_t* coeffs_asc,
                          std::size_t num_terms,
                          std::uint8_t z) noexcept {
    std::uint8_t acc = 0U;
    std::uint8_t z_pow = 1U;
    for (std::size_t i = 0; i < num_terms; ++i) {
        acc = gf8_add(acc, gf8_mul(coeffs_asc[i], z_pow));
        z_pow = gf8_mul(z_pow, z);
    }
    return acc;
}

std::uint8_t gf8_eval_lambda_prime(const std::array<std::uint8_t, kMaxRsParity + 1>& lambda_asc,
                                   std::size_t deg,
                                   std::uint8_t z) noexcept {
    std::uint8_t acc = 0U;
    std::uint8_t z_even_pow = 1U;
    for (std::size_t d = 1; d <= deg; d += 2) {
        acc = gf8_add(acc, gf8_mul(lambda_asc[d], z_even_pow));
        z_even_pow = gf8_mul(z_even_pow, gf8_mul(z, z));
    }
    return acc;
}

bool bm_find_locator(const std::array<std::uint8_t, kMaxRsParity>& syndromes,
                     std::size_t nsym,
                     std::array<std::uint8_t, kMaxRsParity + 1>& out_lambda,
                     std::size_t& out_deg) noexcept {
    const std::size_t max_errors = nsym / 2;

    out_lambda.fill(0U);
    out_lambda[0] = 1U;

    std::array<std::uint8_t, kMaxRsParity + 1> b_poly{};
    b_poly[0] = 1U;

    std::size_t l_cur = 0;
    std::size_t m_shift = 1;
    std::uint8_t b_disc = 1U;

    for (std::size_t n = 0; n < nsym; ++n) {
        std::uint8_t d = syndromes[n];
        for (std::size_t i = 1; i <= l_cur; ++i) {
            d = gf8_add(d, gf8_mul(out_lambda[i], syndromes[n - i]));
        }

        if (d == 0U) {
            ++m_shift;
        } else if (2 * l_cur <= n) {
            std::array<std::uint8_t, kMaxRsParity + 1> t_poly = out_lambda;
            const std::uint8_t scale = gf8_div(d, b_disc);

            for (std::size_t i = 0; i + m_shift <= kMaxRsParity; ++i) {
                if (b_poly[i] != 0U) {
                    out_lambda[i + m_shift] = gf8_add(
                        out_lambda[i + m_shift], gf8_mul(scale, b_poly[i]));
                }
            }

            l_cur = (n + 1) - l_cur;
            if (l_cur > max_errors) {
                return false;
            }
            b_poly = t_poly;
            b_disc = d;
            m_shift = 1;
        } else {
            const std::uint8_t scale = gf8_div(d, b_disc);
            for (std::size_t i = 0; i + m_shift <= kMaxRsParity; ++i) {
                if (b_poly[i] != 0U) {
                    out_lambda[i + m_shift] = gf8_add(
                        out_lambda[i + m_shift], gf8_mul(scale, b_poly[i]));
                }
            }
            ++m_shift;
        }
    }

    out_deg = l_cur;
    return out_deg <= max_errors;
}

// Multiplies binary polynomial `a_desc[0..deg_a]` by binary polynomial `b_desc[0..deg_b]` over GF(2).
bool gf2_poly_mul_desc(const std::uint8_t* a_desc,
                       std::size_t deg_a,
                       const std::uint8_t* b_desc,
                       std::size_t deg_b,
                       std::uint8_t* out_desc,
                       std::size_t out_capacity,
                       std::size_t& out_deg) noexcept {
    if (deg_a + deg_b >= out_capacity) {
        return false;
    }
    for (std::size_t i = 0; i <= deg_a + deg_b; ++i) {
        out_desc[i] = 0U;
    }
    for (std::size_t i = 0; i <= deg_a; ++i) {
        if ((a_desc[i] & 1U) != 0U) {
            for (std::size_t j = 0; j <= deg_b; ++j) {
                out_desc[i + j] = static_cast<std::uint8_t>(
                    (out_desc[i + j] ^ (b_desc[j] & 1U)) & 1U);
            }
        }
    }
    out_deg = deg_a + deg_b;
    return true;
}

// Builds minimal polynomial over GF(2) for the 2-cyclotomic coset of exponent `start_exp` mod 63.
bool gf6_build_minimal_poly(std::size_t start_exp,
                            std::uint8_t* out_desc,
                            std::size_t out_capacity,
                            std::size_t& out_deg) noexcept {
    const auto& gf6 = get_gf6_tables();
    std::array<bool, kGf6Period> visited{};
    std::array<std::size_t, 6> coset{};
    std::size_t coset_len = 0;

    std::size_t cur = start_exp % kGf6Period;
    while (!visited[cur] && coset_len < coset.size()) {
        visited[cur] = true;
        coset[coset_len++] = cur;
        cur = (cur * 2U) % kGf6Period;
    }

    // Start with polynomial = 1 (degree 0)
    std::array<std::uint8_t, kBch6MaxParity + 1> poly{};
    std::array<std::uint8_t, kBch6MaxParity + 1> next{};
    poly[0] = 1U;
    std::size_t deg = 0;

    // In GF(2^6), (x + alpha^e) over GF(2^6) is multiplied across coset elements;
    // since coset is closed under squaring, the product has coefficients in GF(2).
    // Build via GF(2^6) coefficients first, then take real parts (low 1 bit).
    std::array<std::uint8_t, 8> gf6_poly{};
    std::array<std::uint8_t, 8> gf6_next{};
    gf6_poly[0] = 1U;
    std::size_t gf6_deg = 0;

    for (std::size_t c = 0; c < coset_len; ++c) {
        const std::uint8_t root = gf6.exp[coset[c]];
        gf6_next.fill(0U);
        for (std::size_t i = 0; i <= gf6_deg; ++i) {
            gf6_next[i] = gf6_add(gf6_next[i], gf6_poly[i]);
            gf6_next[i + 1] = gf6_add(gf6_next[i + 1], gf6_mul(gf6_poly[i], root));
        }
        ++gf6_deg;
        gf6_poly = gf6_next;
    }

    if (gf6_deg >= out_capacity) {
        return false;
    }
    for (std::size_t i = 0; i <= gf6_deg; ++i) {
        out_desc[i] = static_cast<std::uint8_t>(gf6_poly[i] & 1U);
    }
    out_deg = gf6_deg;
    (void)poly;
    (void)next;
    (void)deg;
    return true;
}

std::uint8_t gf6_eval_asc_bits(const std::uint8_t* bits_asc,
                               std::size_t len,
                               std::uint8_t x) noexcept {
    std::uint8_t acc = 0U;
    std::uint8_t x_pow = 1U;
    for (std::size_t i = 0; i < len; ++i) {
        if ((bits_asc[i] & 1U) != 0U) {
            acc = gf6_add(acc, x_pow);
        }
        x_pow = gf6_mul(x_pow, x);
    }
    return acc;
}

std::uint8_t gf6_eval_lambda_asc(const std::array<std::uint8_t, 2 * kBch6MaxT + 1>& lambda_asc,
                                 std::size_t deg,
                                 std::uint8_t z) noexcept {
    std::uint8_t acc = 0U;
    std::uint8_t z_pow = 1U;
    for (std::size_t i = 0; i <= deg; ++i) {
        acc = gf6_add(acc, gf6_mul(lambda_asc[i], z_pow));
        z_pow = gf6_mul(z_pow, z);
    }
    return acc;
}

bool bm_find_binary_locator(const std::array<std::uint8_t, 2 * kBch6MaxT>& syndromes,
                            std::size_t num_syn,
                            std::array<std::uint8_t, 2 * kBch6MaxT + 1>& out_lambda,
                            std::size_t& out_deg) noexcept {
    const std::size_t max_errors = num_syn / 2;

    out_lambda.fill(0U);
    out_lambda[0] = 1U;

    std::array<std::uint8_t, 2 * kBch6MaxT + 1> b_poly{};
    b_poly[0] = 1U;

    std::size_t l_cur = 0;
    std::size_t m_shift = 1;
    std::uint8_t b_disc = 1U;

    for (std::size_t n = 0; n < num_syn; ++n) {
        std::uint8_t d = syndromes[n];
        for (std::size_t i = 1; i <= l_cur; ++i) {
            d = gf6_add(d, gf6_mul(out_lambda[i], syndromes[n - i]));
        }

        if (d == 0U) {
            ++m_shift;
        } else if (2 * l_cur <= n) {
            std::array<std::uint8_t, 2 * kBch6MaxT + 1> t_poly = out_lambda;
            const std::uint8_t scale = gf6_div(d, b_disc);

            for (std::size_t i = 0; i + m_shift <= 2 * kBch6MaxT; ++i) {
                if (b_poly[i] != 0U) {
                    out_lambda[i + m_shift] = gf6_add(
                        out_lambda[i + m_shift], gf6_mul(scale, b_poly[i]));
                }
            }

            l_cur = (n + 1) - l_cur;
            if (l_cur > max_errors) {
                return false;
            }
            b_poly = t_poly;
            b_disc = d;
            m_shift = 1;
        } else {
            const std::uint8_t scale = gf6_div(d, b_disc);
            for (std::size_t i = 0; i + m_shift <= 2 * kBch6MaxT; ++i) {
                if (b_poly[i] != 0U) {
                    out_lambda[i + m_shift] = gf6_add(
                        out_lambda[i + m_shift], gf6_mul(scale, b_poly[i]));
                }
            }
            ++m_shift;
        }
    }

    out_deg = l_cur;
    return out_deg <= max_errors;
}

}  // namespace

const Gf6Tables& get_gf6_tables() noexcept {
    static const Gf6Tables kTables = build_gf6_tables();
    return kTables;
}

std::uint8_t gf6_mul(std::uint8_t a, std::uint8_t b) noexcept {
    a &= 0x3FU;
    b &= 0x3FU;
    if (a == 0U || b == 0U) {
        return 0U;
    }
    const auto& t = get_gf6_tables();
    const int sum_log = (t.log[a] + t.log[b]) % static_cast<int>(kGf6Period);
    return t.exp[static_cast<std::size_t>(sum_log)];
}

std::uint8_t gf6_inv(std::uint8_t a) noexcept {
    a &= 0x3FU;
    if (a == 0U) {
        return 0U;
    }
    const auto& t = get_gf6_tables();
    const int inv_log =
        (static_cast<int>(kGf6Period) - t.log[a]) % static_cast<int>(kGf6Period);
    return t.exp[static_cast<std::size_t>(inv_log)];
}

std::uint8_t gf6_div(std::uint8_t a, std::uint8_t b) noexcept {
    a &= 0x3FU;
    b &= 0x3FU;
    if (a == 0U || b == 0U) {
        return 0U;
    }
    return gf6_mul(a, gf6_inv(b));
}

const Gf8Tables& get_gf8_tables() noexcept {
    static const Gf8Tables kTables = build_gf8_tables();
    return kTables;
}

std::uint8_t gf8_mul(std::uint8_t a, std::uint8_t b) noexcept {
    if (a == 0U || b == 0U) {
        return 0U;
    }
    const auto& t = get_gf8_tables();
    const int sum_log = (t.log[a] + t.log[b]) % static_cast<int>(kGf8Period);
    return t.exp[static_cast<std::size_t>(sum_log)];
}

std::uint8_t gf8_inv(std::uint8_t a) noexcept {
    if (a == 0U) {
        return 0U;
    }
    const auto& t = get_gf8_tables();
    const int inv_log =
        (static_cast<int>(kGf8Period) - t.log[a]) % static_cast<int>(kGf8Period);
    return t.exp[static_cast<std::size_t>(inv_log)];
}

std::uint8_t gf8_div(std::uint8_t a, std::uint8_t b) noexcept {
    if (a == 0U || b == 0U) {
        return 0U;
    }
    return gf8_mul(a, gf8_inv(b));
}

bool rs_build_generator(std::size_t nsym, RsGenerator& out_gen) noexcept {
    if (nsym == 0 || nsym > kMaxRsParity) {
        return false;
    }

    out_gen.nsym = nsym;
    out_gen.poly.fill(0U);
    out_gen.poly[0] = 1U;

    const auto& gf8 = get_gf8_tables();
    for (std::size_t i = 0; i < nsym; ++i) {
        const std::uint8_t root = gf8.exp[i % kGf8Period];
        const std::size_t deg = i;

        for (std::size_t j = deg + 1; j > 0; --j) {
            out_gen.poly[j] = gf8_add(out_gen.poly[j], gf8_mul(out_gen.poly[j - 1], root));
        }
        out_gen.poly[0] = 1U;
    }

    return true;
}

bool rs_encode_systematic(const std::uint8_t* data,
                          std::size_t data_len,
                          const RsGenerator& gen,
                          std::uint8_t* parity_out,
                          std::size_t parity_capacity) noexcept {
    if (gen.nsym == 0 || gen.nsym > kMaxRsParity || parity_out == nullptr ||
        parity_capacity < gen.nsym || (data_len > 0 && data == nullptr)) {
        return false;
    }

    std::array<std::uint8_t, kMaxRsParity> reg{};
    for (std::size_t i = 0; i < data_len; ++i) {
        const std::uint8_t msg_byte = data[i];
        const std::uint8_t feedback = gf8_add(msg_byte, reg[0]);

        for (std::size_t j = 0; j < gen.nsym; ++j) {
            const std::uint8_t next_reg = (j + 1 < gen.nsym) ? reg[j + 1] : 0U;
            reg[j] = gf8_add(next_reg, gf8_mul(feedback, gen.poly[j + 1]));
        }
    }

    for (std::size_t i = 0; i < gen.nsym; ++i) {
        parity_out[i] = reg[i];
    }
    return true;
}

bool rs_compute_syndromes(const std::uint8_t* codeword,
                          std::size_t codeword_len,
                          const RsGenerator& gen,
                          std::uint8_t* syndromes_out,
                          std::size_t syndromes_capacity) noexcept {
    if (gen.nsym == 0 || gen.nsym > kMaxRsParity || codeword == nullptr ||
        codeword_len <= gen.nsym || syndromes_out == nullptr || syndromes_capacity < gen.nsym) {
        return false;
    }

    const auto& gf8 = get_gf8_tables();
    bool all_zero = true;

    for (std::size_t i = 0; i < gen.nsym; ++i) {
        const std::uint8_t alpha_i = gf8.exp[i % kGf8Period];
        const std::uint8_t syn = gf8_eval_poly_horner(codeword, codeword_len, alpha_i);
        syndromes_out[i] = syn;
        if (syn != 0U) {
            all_zero = false;
        }
    }

    return all_zero;
}

bool rs_decode_correct(std::uint8_t* codeword_inout,
                       std::size_t codeword_len,
                       const RsGenerator& gen) noexcept {
    if (gen.nsym < 2 || gen.nsym > kMaxRsParity || codeword_inout == nullptr ||
        codeword_len <= gen.nsym || codeword_len > kGf8Period) {
        return false;
    }

    std::array<std::uint8_t, kMaxRsParity> syndromes{};
    if (rs_compute_syndromes(
            codeword_inout, codeword_len, gen, syndromes.data(), syndromes.size())) {
        return true;
    }

    std::array<std::uint8_t, kMaxRsParity + 1> lambda{};
    std::size_t deg = 0;
    if (!bm_find_locator(syndromes, gen.nsym, lambda, deg) || deg == 0) {
        return false;
    }

    std::array<std::uint8_t, kMaxRsParity> omega{};
    for (std::size_t k = 0; k < gen.nsym; ++k) {
        std::uint8_t acc = 0U;
        const std::size_t limit = (k < deg) ? k : deg;
        for (std::size_t j = 0; j <= limit; ++j) {
            acc = gf8_add(acc, gf8_mul(lambda[j], syndromes[k - j]));
        }
        omega[k] = acc;
    }

    const auto& gf8 = get_gf8_tables();
    std::array<std::size_t, kMaxRsParity / 2> err_indices{};
    std::array<std::uint8_t, kMaxRsParity / 2> err_locators{};
    std::array<std::uint8_t, kMaxRsParity / 2> err_inv_roots{};
    std::size_t found_roots = 0;

    for (std::size_t idx = 0; idx < codeword_len; ++idx) {
        const std::size_t forward_exp = (codeword_len - 1 - idx) % kGf8Period;
        const std::size_t inv_exp = (kGf8Period - forward_exp) % kGf8Period;
        const std::uint8_t z_inv = gf8.exp[inv_exp];

        if (gf8_eval_asc(lambda.data(), deg + 1, z_inv) == 0U) {
            if (found_roots >= deg) {
                return false;
            }
            err_indices[found_roots]   = idx;
            err_locators[found_roots]  = gf8.exp[forward_exp];
            err_inv_roots[found_roots] = z_inv;
            ++found_roots;
        }
    }

    if (found_roots != deg) {
        return false;
    }

    for (std::size_t r = 0; r < found_roots; ++r) {
        const std::uint8_t num = gf8_eval_asc(omega.data(), gen.nsym, err_inv_roots[r]);
        const std::uint8_t den = gf8_eval_lambda_prime(lambda, deg, err_inv_roots[r]);
        if (den == 0U) {
            return false;
        }
        const std::uint8_t mag = gf8_mul(err_locators[r], gf8_div(num, den));
        codeword_inout[err_indices[r]] = gf8_add(codeword_inout[err_indices[r]], mag);
    }

    return rs_compute_syndromes(
        codeword_inout, codeword_len, gen, syndromes.data(), syndromes.size());
}

bool rs_encode_payload_parity(TransponderFrame& frame, const RsGenerator& gen) noexcept {
    if (gen.nsym < 2 || gen.nsym > kMaxFrameRsParityBytes) {
        return false;
    }

    std::array<std::uint8_t, kMaxFrameRsParityBytes> parity{};
    if (!rs_encode_systematic(
            frame.raw.data(), kPayloadBytes, gen, parity.data(), parity.size())) {
        return false;
    }

    std::uint32_t packed = 0U;
    for (std::size_t i = 0; i < gen.nsym; ++i) {
        packed = (packed << 8) | static_cast<std::uint32_t>(parity[i]);
    }
    set_frame_fec_parity(frame, packed);
    return true;
}

bool rs_decode_payload_parity(TransponderFrame& frame, const RsGenerator& gen) noexcept {
    if (gen.nsym < 2 || gen.nsym > kMaxFrameRsParityBytes) {
        return false;
    }

    const std::uint32_t packed = get_frame_fec_parity(frame);
    std::array<std::uint8_t, kPayloadBytes + kMaxFrameRsParityBytes> cw{};

    for (std::size_t i = 0; i < kPayloadBytes; ++i) {
        cw[i] = frame.raw[i];
    }
    for (std::size_t i = 0; i < gen.nsym; ++i) {
        const std::size_t shift = (gen.nsym - 1 - i) * 8;
        cw[kPayloadBytes + i] = static_cast<std::uint8_t>((packed >> shift) & 0xFFU);
    }

    if (!rs_decode_correct(cw.data(), kPayloadBytes + gen.nsym, gen)) {
        return false;
    }

    for (std::size_t i = 0; i < kPayloadBytes; ++i) {
        frame.raw[i] = cw[i];
    }
    return true;
}

bool bch6_build_code(std::size_t t,
                     Bch6Code& out_code,
                     std::size_t n) noexcept {
    if (t == 0 || t > kBch6MaxT || n == 0 || n > kBch6MaxLen) {
        return false;
    }

    std::array<bool, kGf6Period> coset_seen{};
    std::array<std::uint8_t, kBch6MaxParity + 1> g_desc{};
    std::array<std::uint8_t, kBch6MaxParity + 1> prod_desc{};
    g_desc[0] = 1U;
    std::size_t g_deg = 0;

    for (std::size_t i = 1; i <= 2 * t; ++i) {
        const std::size_t exp_mod = i % kGf6Period;
        if (coset_seen[exp_mod]) {
            continue;
        }

        std::array<std::uint8_t, 8> min_poly_desc{};
        std::size_t min_deg = 0;
        if (!gf6_build_minimal_poly(exp_mod, min_poly_desc.data(), min_poly_desc.size(), min_deg)) {
            return false;
        }

        // Mark all cyclotomic conjugates in this coset as included
        std::size_t cur = exp_mod;
        for (std::size_t step = 0; step < kGf6Period; ++step) {
            if (coset_seen[cur]) {
                break;
            }
            coset_seen[cur] = true;
            cur = (cur * 2U) % kGf6Period;
        }

        std::size_t next_deg = 0;
        if (!gf2_poly_mul_desc(g_desc.data(), g_deg,
                               min_poly_desc.data(), min_deg,
                               prod_desc.data(), prod_desc.size(), next_deg)) {
            return false;
        }
        g_desc = prod_desc;
        g_deg = next_deg;
    }

    if (g_deg == 0 || g_deg >= n || g_deg > kBch6MaxParity) {
        return false;
    }

    out_code.t = t;
    out_code.n = n;
    out_code.r = g_deg;
    out_code.k = n - g_deg;
    out_code.gen_bits_desc.fill(0U);
    for (std::size_t i = 0; i <= g_deg; ++i) {
        out_code.gen_bits_desc[i] = static_cast<std::uint8_t>(g_desc[i] & 1U);
    }
    return true;
}

bool bch6_encode_systematic(const std::uint8_t* msg_bits,
                           std::size_t msg_len,
                           const Bch6Code& code,
                           std::uint8_t* parity_bits_out,
                           std::size_t parity_capacity) noexcept {
    if (code.r == 0 || code.k == 0 || msg_len != code.k || msg_bits == nullptr ||
        parity_bits_out == nullptr || parity_capacity < code.r) {
        return false;
    }

    // Shift-register remainder of x^r * m(x) mod g(x) over GF(2)
    std::array<std::uint8_t, kBch6MaxParity> rem{};
    for (std::size_t i = 0; i < code.k; ++i) {
        const std::uint8_t bit = static_cast<std::uint8_t>(msg_bits[i] & 1U);
        const std::uint8_t fb = static_cast<std::uint8_t>((bit ^ rem[0]) & 1U);
        for (std::size_t j = 0; j < code.r; ++j) {
            const std::uint8_t next_r = (j + 1 < code.r) ? rem[j + 1] : 0U;
            rem[j] = static_cast<std::uint8_t>(
                (next_r ^ (fb & code.gen_bits_desc[j + 1])) & 1U);
        }
    }

    for (std::size_t i = 0; i < code.r; ++i) {
        parity_bits_out[i] = static_cast<std::uint8_t>(rem[i] & 1U);
    }
    return true;
}

bool bch6_compute_syndromes(const std::uint8_t* codeword_bits,
                            std::size_t codeword_len,
                            const Bch6Code& code,
                            std::uint8_t* syndromes_out,
                            std::size_t syndromes_capacity) noexcept {
    if (code.t == 0 || code.n == 0 || codeword_len != code.n || codeword_bits == nullptr ||
        syndromes_out == nullptr || syndromes_capacity < 2 * code.t) {
        return false;
    }

    // Convert descending codeword bits c[0..n-1] (where c[0] is coeff of x^(n-1)) into ascending
    // polynomial order r_0 + r_1*x + ... + r_{n-1}*x^{n-1} so R(alpha^j) is evaluated cleanly.
    std::array<std::uint8_t, kBch6MaxLen> asc{};
    for (std::size_t i = 0; i < code.n; ++i) {
        asc[i] = static_cast<std::uint8_t>(codeword_bits[code.n - 1 - i] & 1U);
    }

    const auto& gf6 = get_gf6_tables();
    bool all_zero = true;

    for (std::size_t j = 1; j <= 2 * code.t; ++j) {
        const std::uint8_t alpha_j = gf6.exp[j % kGf6Period];
        const std::uint8_t syn = gf6_eval_asc_bits(asc.data(), code.n, alpha_j);
        syndromes_out[j - 1] = syn;
        if (syn != 0U) {
            all_zero = false;
        }
    }

    return all_zero;
}

bool bch6_decode_correct(std::uint8_t* codeword_bits_inout,
                         std::size_t codeword_len,
                         const Bch6Code& code) noexcept {
    if (code.t == 0 || code.n == 0 || codeword_len != code.n || codeword_bits_inout == nullptr) {
        return false;
    }

    std::array<std::uint8_t, 2 * kBch6MaxT> syndromes{};
    if (bch6_compute_syndromes(
            codeword_bits_inout, codeword_len, code, syndromes.data(), syndromes.size())) {
        return true;
    }

    std::array<std::uint8_t, 2 * kBch6MaxT + 1> lambda{};
    std::size_t deg = 0;
    if (!bm_find_binary_locator(syndromes, 2 * code.t, lambda, deg) || deg == 0) {
        return false;
    }

    // For descending codeword bit `idx` (coeff of x^(n - 1 - idx)), error locator is
    // X = alpha^(n - 1 - idx), so root condition for Lambda(z) is z = X^(-1) = alpha^(-(n-1-idx)).
    const auto& gf6 = get_gf6_tables();
    std::size_t found_roots = 0;
    std::array<std::size_t, kBch6MaxT> err_indices{};

    for (std::size_t idx = 0; idx < code.n; ++idx) {
        const std::size_t exp_pos = (code.n - 1 - idx) % kGf6Period;
        const std::size_t inv_exp = (kGf6Period - exp_pos) % kGf6Period;
        const std::uint8_t z_inv = gf6.exp[inv_exp];

        if (gf6_eval_lambda_asc(lambda, deg, z_inv) == 0U) {
            if (found_roots >= deg) {
                return false;
            }
            err_indices[found_roots++] = idx;
        }
    }

    if (found_roots != deg) {
        return false;
    }

    for (std::size_t r = 0; r < found_roots; ++r) {
        codeword_bits_inout[err_indices[r]] =
            static_cast<std::uint8_t>((codeword_bits_inout[err_indices[r]] ^ 1U) & 1U);
    }

    return bch6_compute_syndromes(
        codeword_bits_inout, codeword_len, code, syndromes.data(), syndromes.size());
}

}  // namespace itantra::edge