#include "../include/fec_codec.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace itantra::edge;

    const auto& gf6 = get_gf6_tables();
    // Verify alpha^63 == alpha^0 == 1 over GF(2^6)
    assert(gf6.exp[0] == 1U);
    assert(gf6.exp[kGf6Period] == 1U);

    // Verify multiplicative inverse and division identities for all non-zero GF(2^6) elements
    for (std::uint8_t x = 1U; x < kGf6Order; ++x) {
        const std::uint8_t inv = gf6_inv(x);
        assert(inv != 0U);
        assert(gf6_mul(x, inv) == 1U);
        assert(gf6_div(gf6_mul(x, 7U), 7U) == x);
    }

    // Verify GF(2^8) identity element (1) and zero element (0)
    for (int v = 0; v < 256; ++v) {
        const auto x = static_cast<std::uint8_t>(v);
        assert(gf8_mul(x, 0U) == 0U);
        assert(gf8_mul(x, 1U) == x);
    }

    std::cout << "PASS: GF(2^6) table/inverse/division and GF(2^8) mul identities verified.\n";
    return 0;
}