#ifndef ITANTRA_EDGE_C_API_H
#define ITANTRA_EDGE_C_API_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(ITANTRA_EDGE_BUILD_SHARED)
#    if defined(ITANTRA_EDGE_EXPORTS)
#      define ITANTRA_API __declspec(dllexport)
#    else
#      define ITANTRA_API __declspec(dllimport)
#    endif
#  else
#    define ITANTRA_API
#  endif
#else
#  if defined(ITANTRA_EDGE_EXPORTS)
#    define ITANTRA_API __attribute__((visibility("default")))
#  else
#    define ITANTRA_API
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum ItantraStatus {
    ITANTRA_OK = 0,
    ITANTRA_ERR_INVALID_ARG = 1,
    ITANTRA_ERR_CRC_MISMATCH = 2,
    ITANTRA_ERR_FEC_FAILED = 3,
    ITANTRA_ERR_INTERNAL = 4
};

enum {
    ITANTRA_FRAME_BYTES = 24,
    ITANTRA_PHONEME_COUNT = 6,
    ITANTRA_INTENT_SLOT_COUNT = 3
};

typedef struct ItantraFrame24 {
    uint8_t raw[ITANTRA_FRAME_BYTES];
} ItantraFrame24;

typedef struct ItantraDecodedFields {
    uint64_t gps_packed;
    uint8_t triage_packed;
    uint8_t phonemes[ITANTRA_PHONEME_COUNT];
    uint16_t intent_slots[ITANTRA_INTENT_SLOT_COUNT];
    uint8_t prosody_rms;
    uint8_t prosody_pitch;
    uint8_t prosody_vad;
    uint8_t prosody_cadence;
    uint16_t sensor_word;
    uint32_t fec_parity;
    uint16_t crc16;
} ItantraDecodedFields;

ITANTRA_API int32_t itantra_encode_frame(const ItantraDecodedFields* fields,
                                         ItantraFrame24* out_frame);

ITANTRA_API int32_t itantra_decode_frame(const ItantraFrame24* frame,
                                         ItantraDecodedFields* out_fields);

ITANTRA_API int32_t itantra_compute_crc16_ccitt_false(const uint8_t* data,
                                                      size_t len,
                                                      uint16_t* out_crc);

ITANTRA_API int32_t itantra_verify_frame_crc16(const ItantraFrame24* frame,
                                             size_t protected_bytes,
                                             uint16_t expected_crc);

ITANTRA_API int32_t itantra_rs_encode_payload_parity(ItantraFrame24* frame_inout,
                                                     size_t parity_symbols);

ITANTRA_API int32_t itantra_rs_decode_payload_parity(ItantraFrame24* frame_inout,
                                                     size_t parity_symbols);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // ITANTRA_EDGE_C_API_H