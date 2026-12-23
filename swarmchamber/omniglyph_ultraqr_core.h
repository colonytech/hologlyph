#ifndef OMNIGLYPH_ULTRAQR_CORE_H
#define OMNIGLYPH_ULTRAQR_CORE_H

/*
 * omniglyph_ultraqr_core.h
 * ========================
 * Freestanding ISO C11 + 0-import wasm32-simd128 Wave D "Ultra-QR" Codec
 * (8D Octonion Spin(8) Mono, 16D Gr(4,16) Mono, 16D Gr(6,16) RGB 512 B,
 *  and 32D Gr(6,32) RGB 768 B on ONE canonical 512x512 RGB plate!).
 *
 * Directly wired to pulsar/src/highwayman_core.c (Da'at-20, HWM1-SL2,
 * RS [16,12,5], Form-Locked GRP1) and pulsar/src/pbit_core.c (237,600 B slab).
 * Zero libc, zero libm, zero OpenCV, zero hot malloc, zero float, zero FMA.
 */

#include <stddef.h>
#include <stdint.h>

#include "highwayman.h"
#include "pbit_core.h"
#include "omniglyph_nd_common.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __wasm__
#define UQR_EXPORT __attribute__((visibility("default")))
#else
#define UQR_EXPORT
#endif

#define UQR_IMG_W            512u
#define UQR_IMG_H            512u
#define UQR_IMG_PIXELS       (UQR_IMG_W * UQR_IMG_H)
#define UQR_IMG_RGB_BYTES    (UQR_IMG_PIXELS * 3u)
#define UQR_TPL_N            16u
#define UQR_TPL_PIXELS       (UQR_TPL_N * UQR_TPL_N)
#define UQR_MAX_PAYLOAD      768u

/* Unified Single-Plate Ultra-QR Modes (all on canonical 512x512 GRP1 canvas) */
#define UQR_MODE_8D_MONO_240B   0u  /* 16x16 Grayscale: 8D Octonion (7b loop + 4b corner mod = 11 b/cell -> 240 B) */
#define UQR_MODE_16D_MONO_320B  1u  /* 20x20 Grayscale: 16D Gr(4,16) (7b loop + 3b strand-B mod = 10 b/cell -> 320 B) */
#define UQR_MODE_16D_RGB_512B   2u  /* 20x20 RGB Gr(6,16): 3 orthogonal 6-bit planes (18 b/cell -> 512 B!) */
#define UQR_MODE_32D_RGB_768B   3u  /* 20x20 RGB Gr(6,32): 3 orthogonal 7-bit planes (21 b/cell -> 768 B!) */

#define UQR_FINDER_NW_X      42
#define UQR_FINDER_NW_Y      42
#define UQR_FINDER_NE_X      470
#define UQR_FINDER_NE_Y      42
#define UQR_FINDER_SW_X      42
#define UQR_FINDER_SW_Y      470
#define UQR_FINDER_SE_X      470
#define UQR_FINDER_SE_Y      470

#define UQR_OK                     0
#define UQR_ERR_ARGS              (-1)
#define UQR_ERR_NO_FINDERS        (-2)
#define UQR_ERR_COLLINEAR_FINDERS (-3)
#define UQR_ERR_HOMOGRAPHY        (-4)
#define UQR_ERR_TOO_MANY_ERASURES (-5)
#define UQR_ERR_RS_HEAL_FAIL      (-6)
#define UQR_ERR_DAAT_MAC_FAIL     (-7)
#define UQR_ERR_SL2_AUTH_FAIL     (-8)
#define UQR_ERR_OCP_BANK_CONFLICT (-9)

typedef struct {
    int32_t  status;
    uint32_t mode;
    uint32_t payload_bytes;
    uint32_t finders_found;
    uint32_t used_projective_4pt;
    uint32_t used_coons_spline;
    uint32_t erased_shards;
    uint32_t healed_shards;
    uint32_t ocp_bank_conflicts;
    uint32_t daat20_verified;
    uint32_t sl2_verified;
    uint32_t pbit_slab_bytes;
    uint32_t pbit_rewind_ok;
    int32_t  min_cell_zncc_q15;
    int32_t  max_rail_deflect_px;
    int32_t  nw_x, nw_y, ne_x, ne_y, sw_x, sw_y, se_x, se_y;
    uint64_t decoded_digest64;
} UqrDecodeReport;

typedef struct {
    uint32_t passed;
    uint32_t mode8d_240b_ok;
    uint32_t mode16d_320b_ok;
    uint32_t mode16d_rgb_512b_ok;
    uint32_t mode32d_rgb_768b_ok;
    uint32_t mode16d_rgb_rot90_ok;
    uint32_t mode16d_rgb_occlude4_ok;
    uint32_t mode16d_rgb_curved_ok;
    uint32_t collinear_rejected;
    uint32_t tamper_caught;
    uint32_t tamper_tested;
    uint32_t ocp_conflicts_total;
    uint32_t pbit_slab_bytes;
    uint32_t grp1_form_valid;
    uint32_t hurwitz_zd_confirmed;
    uint32_t pad0;
    uint64_t parity_checksum64;
} UqrSelfcheckReport;

UQR_EXPORT void     uqr_init(void);
UQR_EXPORT uint32_t uqr_mode_payload_bytes(uint32_t mode);
UQR_EXPORT int32_t  uqr_encode_plate(uint32_t mode,
                                     const uint8_t *payload,
                                     uint32_t payload_len,
                                     uint32_t epoch,
                                     uint8_t out_rgb[UQR_IMG_RGB_BYTES],
                                     uint32_t *out_ocp_conflicts);
UQR_EXPORT int32_t  uqr_decode_plate(uint32_t mode,
                                     const uint8_t img_rgb[UQR_IMG_RGB_BYTES],
                                     uint32_t expected_epoch,
                                     uint8_t out_payload[UQR_MAX_PAYLOAD],
                                     UqrDecodeReport *rep_out);

/* S19 Single-TU Capsule Entrypoints & WASM Linear-Memory Pointers */
UQR_EXPORT uint64_t            uqr_selfcheck(UqrSelfcheckReport *rep_out);
UQR_EXPORT int32_t             uqr_port(uint32_t cmd, uint32_t arg0, uint32_t arg1);
UQR_EXPORT uint8_t            *uqr_wasm_rgb_ptr(void);
UQR_EXPORT uint8_t            *uqr_wasm_payload_ptr(void);
UQR_EXPORT uint8_t            *uqr_wasm_decoded_ptr(void);
UQR_EXPORT UqrDecodeReport    *uqr_wasm_decode_report_ptr(void);
UQR_EXPORT UqrSelfcheckReport *uqr_wasm_selfcheck_report_ptr(void);

#ifdef __cplusplus
}
#endif

#endif /* OMNIGLYPH_ULTRAQR_CORE_H */
