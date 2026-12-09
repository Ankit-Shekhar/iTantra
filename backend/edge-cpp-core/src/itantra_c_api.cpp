#include "itantra_c_api.h"
#include "crc_integrity.hpp"
#include "fec_codec.hpp"
#include "ITransponder.hpp"

#include <cstring>

namespace {

using itantra::edge::DecodedFrameData;
using itantra::edge::kFrameBytes;
using itantra::edge::kIntentSlotCount;
using itantra::edge::kPhonemeCount;
using itantra::edge::RsGenerator;
using itantra::edge::TransponderFrame;
using itantra::edge::compute_crc16_ccitt_false;
using itantra::edge::decode_frame;
using itantra::edge::encode_frame;
using itantra::edge::rs_build_generator;
using itantra::edge::rs_decode_payload_parity;
using itantra::edge::rs_encode_payload_parity;
using itantra::edge::verify_frame_crc16;

void to_cpp_frame(const ItantraFrame24& c_frame, TransponderFrame& cpp_frame) noexcept {
    std::memcpy(cpp_frame.raw.data(), c_frame.raw, kFrameBytes);
}

void to_c_frame(const TransponderFrame& cpp_frame, ItantraFrame24& c_frame) noexcept {
    std::memcpy(c_frame.raw, cpp_frame.raw.data(), kFrameBytes);
}

DecodedFrameData to_cpp_fields(const ItantraDecodedFields& in) noexcept {
    DecodedFrameData out{};
    out.gps_packed = in.gps_packed;
    out.triage_packed = in.triage_packed;
    for (size_t i = 0; i < kPhonemeCount; ++i) {
        out.phonemes[i] = in.phonemes[i];
    }
    for (size_t i = 0; i < kIntentSlotCount; ++i) {
        out.intent_slots[i] = in.intent_slots[i];
    }
    out.prosody_rms = in.prosody_rms;
    out.prosody_pitch = in.prosody_pitch;
    out.prosody_vad = in.prosody_vad;
    out.prosody_cadence = in.prosody_cadence;
    out.sensor_word = in.sensor_word;
    out.fec_parity = in.fec_parity;
    out.crc16 = in.crc16;
    return out;
}

ItantraDecodedFields to_c_fields(const DecodedFrameData& in) noexcept {
    ItantraDecodedFields out{};
    out.gps_packed = in.gps_packed;
    out.triage_packed = in.triage_packed;
    for (size_t i = 0; i < kPhonemeCount; ++i) {
        out.phonemes[i] = in.phonemes[i];
    }
    for (size_t i = 0; i < kIntentSlotCount; ++i) {
        out.intent_slots[i] = in.intent_slots[i];
    }
    out.prosody_rms = in.prosody_rms;
    out.prosody_pitch = in.prosody_pitch;
    out.prosody_vad = in.prosody_vad;
    out.prosody_cadence = in.prosody_cadence;
    out.sensor_word = in.sensor_word;
    out.fec_parity = in.fec_parity;
    out.crc16 = in.crc16;
    return out;
}

}  // namespace

extern "C" {

int32_t itantra_encode_frame(const ItantraDecodedFields* fields,
                             ItantraFrame24* out_frame) {
    if (fields == nullptr || out_frame == nullptr) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    TransponderFrame cpp_frame{};
    const DecodedFrameData cpp_fields = to_cpp_fields(*fields);
    encode_frame(cpp_frame, cpp_fields);
    to_c_frame(cpp_frame, *out_frame);
    return ITANTRA_OK;
}

int32_t itantra_decode_frame(const ItantraFrame24* frame,
                             ItantraDecodedFields* out_fields) {
    if (frame == nullptr || out_fields == nullptr) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    TransponderFrame cpp_frame{};
    to_cpp_frame(*frame, cpp_frame);
    const DecodedFrameData decoded = decode_frame(cpp_frame);
    *out_fields = to_c_fields(decoded);
    return ITANTRA_OK;
}

int32_t itantra_compute_crc16_ccitt_false(const uint8_t* data,
                                          size_t len,
                                          uint16_t* out_crc) {
    if (out_crc == nullptr || (len > 0 && data == nullptr)) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    *out_crc = compute_crc16_ccitt_false(data, len);
    return ITANTRA_OK;
}

int32_t itantra_verify_frame_crc16(const ItantraFrame24* frame,
                                 size_t protected_bytes,
                                 uint16_t expected_crc) {
    if (frame == nullptr || protected_bytes > kFrameBytes) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    TransponderFrame cpp_frame{};
    to_cpp_frame(*frame, cpp_frame);
    return verify_frame_crc16(cpp_frame, expected_crc, protected_bytes)
               ? ITANTRA_OK
               : ITANTRA_ERR_CRC_MISMATCH;
}

int32_t itantra_rs_encode_payload_parity(ItantraFrame24* frame_inout,
                                         size_t parity_symbols) {
    if (frame_inout == nullptr) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    RsGenerator gen{};
    if (!rs_build_generator(parity_symbols, gen)) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    TransponderFrame cpp_frame{};
    to_cpp_frame(*frame_inout, cpp_frame);
    if (!rs_encode_payload_parity(cpp_frame, gen)) {
        return ITANTRA_ERR_FEC_FAILED;
    }
    to_c_frame(cpp_frame, *frame_inout);
    return ITANTRA_OK;
}

int32_t itantra_rs_decode_payload_parity(ItantraFrame24* frame_inout,
                                         size_t parity_symbols) {
    if (frame_inout == nullptr) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    RsGenerator gen{};
    if (!rs_build_generator(parity_symbols, gen)) {
        return ITANTRA_ERR_INVALID_ARG;
    }
    TransponderFrame cpp_frame{};
    to_cpp_frame(*frame_inout, cpp_frame);
    if (!rs_decode_payload_parity(cpp_frame, gen)) {
        return ITANTRA_ERR_FEC_FAILED;
    }
    to_c_frame(cpp_frame, *frame_inout);
    return ITANTRA_OK;
}

}  // extern "C"