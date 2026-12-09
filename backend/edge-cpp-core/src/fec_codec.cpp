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

std::uint8_t gf8_mul(std::uint8_t a, std::uint8_t b) noexcept {
    std::uint8_t p = 0U;
    std::uint8_t aa = a;
    std::uint8_t bb = b;

    for (int i = 0; i < 8; ++i) {
        if ((bb & 1U) != 0U) {
            p = static_cast<std::uint8_t>(p ^ aa);
        }
        const bool carry = (aa & 0x80U) != 0U;
        aa = static_cast<std::uint8_t>(aa << 1);
        if (carry) {
            aa = static_cast<std::uint8_t>(aa ^ static_cast<std::uint8_t>(kGf8Poly & 0xFFU));
        }
        bb = static_cast<std::uint8_t>(bb >> 1);
    }
    return p;
}

}  // namespace itantra::edge