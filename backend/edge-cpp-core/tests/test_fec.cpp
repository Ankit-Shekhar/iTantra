#include "../include/fec_codec.hpp"

#include <array>
#include <cassert>
#include <iostream>

int main() {
    using namespace itantra::edge;

    const auto& gf6 = get_gf6_tables();
    assert(gf6.exp[0] == 1U);
    assert(gf6.exp[kGf6Period] == 1U);

    for (std::uint8_t x = 1U; x < kGf6Order; ++x) {
        const std::uint8_t inv = gf6_inv(x);
        assert(inv != 0U);
        assert(gf6_mul(x, inv) == 1U);
        assert(gf6_div(gf6_mul(x, 7U), 7U) == x);
    }

    const auto& gf8 = get_gf8_tables();
    assert(gf8.exp[0] == 1U);
    assert(gf8.exp[kGf8Period] == 1U);
    assert(gf8.log[0] == -1);

    for (int v = 1; v < static_cast<int>(kGf8Order); ++v) {
        const auto x = static_cast<std::uint8_t>(v);
        const std::uint8_t inv = gf8_inv(x);
        assert(inv != 0U);
        assert(gf8_mul(x, inv) == 1U);
        assert(gf8_div(gf8_mul(x, 3U), 3U) == x);
        assert(gf8_div(gf8_mul(x, 29U), 29U) == x);
    }

    for (int v = 0; v < static_cast<int>(kGf8Order); ++v) {
        const auto x = static_cast<std::uint8_t>(v);
        assert(gf8_mul(x, 0U) == 0U);
        assert(gf8_div(0U, x == 0U ? 1U : x) == 0U);
    }

    // Step 2B + Step 2C: RS systematic encoding, syndrome check, and BM + Chien + Forney decode
    constexpr std::size_t kDataLen = 16;
    constexpr std::size_t kNsym    = 6;

    RsGenerator gen{};
    assert(rs_build_generator(kNsym, gen));
    assert(gen.poly[0] == 1U);

    const std::array<std::uint8_t, kDataLen> msg{
        0x10U, 0x22U, 0x34U, 0x46U, 0x58U, 0x6AU, 0x7CU, 0x8EU,
        0x90U, 0xA2U, 0xB4U, 0xC6U, 0xD8U, 0xEAU, 0xFCU, 0x0EU};

    std::array<std::uint8_t, kNsym> parity{};
    assert(rs_encode_systematic(msg.data(), msg.size(), gen, parity.data(), parity.size()));

    std::array<std::uint8_t, kDataLen + kNsym> expected_cw{};
    for (std::size_t i = 0; i < kDataLen; ++i) {
        expected_cw[i] = msg[i];
    }
    for (std::size_t i = 0; i < kNsym; ++i) {
        expected_cw[kDataLen + i] = parity[i];
    }

    std::array<std::uint8_t, kDataLen + kNsym> clean_cw = expected_cw;
    assert(rs_decode_correct(clean_cw.data(), clean_cw.size(), gen));
    assert(clean_cw == expected_cw);

    std::array<std::uint8_t, kDataLen + kNsym> err3_cw = expected_cw;
    err3_cw[1]  = gf8_add(err3_cw[1], 0x3BU);
    err3_cw[9]  = gf8_add(err3_cw[9], 0xA7U);
    err3_cw[18] = gf8_add(err3_cw[18], 0x19U);
    assert(rs_decode_correct(err3_cw.data(), err3_cw.size(), gen));
    assert(err3_cw == expected_cw);

    std::array<std::uint8_t, kDataLen + kNsym> err4_cw = expected_cw;
    err4_cw[0]  = gf8_add(err4_cw[0], 0x11U);
    err4_cw[5]  = gf8_add(err4_cw[5], 0x22U);
    err4_cw[11] = gf8_add(err4_cw[11], 0x44U);
    err4_cw[15] = gf8_add(err4_cw[15], 0x88U);
    assert(!rs_decode_correct(err4_cw.data(), err4_cw.size(), gen));

    // Step 2D: TransponderFrame parity encoding and single-byte payload recovery
    RsGenerator frame_gen{};
    assert(rs_build_generator(2, frame_gen));  // 2 parity bytes (16 bits) -> corrects 1 byte error

    DecodedFrameData frame_in{};
    frame_in.gps_packed      = 0x0123456789ABCDULL & ((1ULL << kGpsBits) - 1ULL);
    frame_in.triage_packed   = 0x15U;
    frame_in.phonemes        = {0x02U, 0x04U, 0x08U, 0x10U, 0x20U, 0x3FU};
    frame_in.intent_slots    = {12U, 345U, 678U};
    frame_in.prosody_rms     = 4U;
    frame_in.prosody_pitch   = 5U;
    frame_in.prosody_vad     = 1U;
    frame_in.prosody_cadence = 3U;
    frame_in.sensor_word     = 0x02A1U;

    TransponderFrame good_frame{};
    encode_frame(good_frame, frame_in);
    assert(rs_encode_payload_parity(good_frame, frame_gen));

    TransponderFrame damaged_frame = good_frame;
    damaged_frame.raw[5] = gf8_add(damaged_frame.raw[5], 0x5DU);
    assert(rs_decode_payload_parity(damaged_frame, frame_gen));
    assert(damaged_frame.raw == good_frame.raw);

    std::cout << "PASS: Step 2D frame FEC parity and payload error recovery verified.\n";
    return 0;
}