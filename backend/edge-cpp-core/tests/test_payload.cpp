#include "../include/itransponder.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace itantra::edge;

    TransponderFrame frame{};
    assert(sizeof(frame) == 24);
    assert(alignof(TransponderFrame) == 1);

    DecodedFrameData input{};
    input.gps_packed      = 0x0007FFFFFFFFFFULL & ((1ULL << kGpsBits) - 1ULL);
    input.triage_packed   = 0x2DU;  // 6 bits
    input.phonemes        = {0x01U, 0x0AU, 0x15U, 0x20U, 0x2BU, 0x3FU};
    input.intent_slots    = {102U, 512U, 999U};
    input.prosody_rms     = 5U;
    input.prosody_pitch   = 7U;
    input.prosody_vad     = 2U;
    input.prosody_cadence = 6U;
    input.sensor_word     = 0x1A4CU;
    input.parity_bits     = 0x0000015555555555ULL & ((1ULL << kParityCoreBits) - 1ULL);

    encode_frame(frame, input);
    const DecodedFrameData decoded = decode_frame(frame);

    assert(decoded.gps_packed == input.gps_packed);
    assert(decoded.triage_packed == input.triage_packed);
    assert(decoded.phonemes == input.phonemes);
    assert(decoded.intent_slots == input.intent_slots);
    assert(decoded.prosody_rms == input.prosody_rms);
    assert(decoded.prosody_pitch == input.prosody_pitch);
    assert(decoded.prosody_vad == input.prosody_vad);
    assert(decoded.prosody_cadence == input.prosody_cadence);
    assert(decoded.sensor_word == input.sensor_word);
    assert(decoded.parity_bits == input.parity_bits);

    std::cout << "PASS: TransponderFrame = " << sizeof(frame)
              << " bytes (" << kFrameBits << " bits), round-trip verified.\n";
    return 0;
}