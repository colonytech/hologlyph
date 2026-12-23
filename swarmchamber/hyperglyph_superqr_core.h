#ifndef HYPERGLYPH_SUPERQR_CORE_H
#define HYPERGLYPH_SUPERQR_CORE_H

/*
 * hyperglyph_superqr_core.h
 * =========================
 * Freestanding ISO C11 + 0-import wasm32-simd128 Wave C "Super-QR" Codec
 * (HyperGlyph-256 / 4D Spin(4) Gr(2,4) + Coons-Patch Curved-Surface Spline Unwarp).
 *
 * Directly wired to pulsar/src/highwayman_core.c (Da'at-20, HWM1-SL2,
 * RS [16,12,5], Form-Locked GRP1) and pulsar/src/pbit_core.c (237,600 B slab).
 *
 * Unified single-plate modes on canonical 512x512 canvas:
 *   Mode 0 (SQR_MODE_8X8)   : HoloGlyph-64  (5 b/cell,  16 B payload, 44 px/cell, long-range)
 *   Mode 1 (SQR_MODE_16X16) : HyperGlyph-256 (7 b/cell, 148 B payload, 22 px/cell, dense Super-QR)
 *   Mode 2 (SQR_MODE_20X20) : HyperGlyph-256 (7 b/cell, 180 B payload + full Da'at-20/SL2, 18 px/cell)
 */

#include <stddef.h>
#include <stdint.h>

#include "highwayman.h"
#include "pbit_core.h"
#include "hyperglyph_4d_common.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __wasm__
#define SQR_EXPORT __attribute__((visibility("default")))
#else
#define SQR_EXPORT
#endif

#define SQR_IMG_W            512u
#define SQR_IMG_H            512u
#define SQR_IMG_BYTES        (SQR_IMG_W * SQR_IMG_H)
#define SQR_TPL_N            16u
#define SQR_TPL_PIXELS       (SQR_TPL_N * SQR_TPL_N)
#define SQR_MAX_PAYLOAD      180u

#define SQR_MODE_8X8         0u   /* 16 B payload,  64 symbols (5 b/cell checkerboard) */
#define SQR_MODE_16X16       1u   /* 148 B payload, 256 symbols (7 b/cell checkerboard) */
#define SQR_MODE_20X20       2u   /* 180 B payload, 256 symbols (7 b/cell checkerboard, 252 B RS) */

#define SQR_FINDER_NW_X      42
#define SQR_FINDER_NW_Y      42
#define SQR_FINDER_NE_X      470
#define SQR_FINDER_NE_Y      42
#define SQR_FINDER_SW_X      42
#define SQR_FINDER_SW_Y      470
#define SQR_FINDER_SE_X      470
#define SQR_FINDER_SE_Y      470

#define SQR_OK                     0
#define SQR_ERR_ARGS              (-1)
#define SQR_ERR_NO_FINDERS        (-2)
#define SQR_ERR_COLLINEAR_FINDERS (-3)
#define SQR_ERR_HOMOGRAPHY        (-4)
#define SQR_ERR_TOO_MANY_ERASURES (-5)
#define SQR_ERR_RS_HEAL_FAIL      (-6)
#define SQR_ERR_DAAT_MAC_FAIL     (-7)
#define SQR_ERR_SL2_AUTH_FAIL     (-8)
#define SQR_ERR_OCP_BANK_CONFLICT (-9)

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
} SqrDecodeReport;

typedef struct {
    uint32_t passed;
    uint32_t mode8_clean_ok;
    uint32_t mode16_clean_ok;
    uint32_t mode16_rot90_ok;
    uint32_t mode16_occlude4_ok;
    uint32_t mode16_curved_ok;
    uint32_t mode20_180b_ok;
    uint32_t collinear_rejected;
    uint32_t tamper_caught;
    uint32_t tamper_tested;
    uint32_t ocp_conflicts_total;
    uint32_t pbit_slab_bytes;
    uint32_t grp1_form_valid;
    uint64_t parity_checksum64;
} SqrSelfcheckReport;

SQR_EXPORT void     sqr_init_default_curve4d(void);
SQR_EXPORT void     sqr_set_curve4d(const Hyper4DCurve64 *c, uint16_t n2_patch);

SQR_EXPORT uint32_t sqr_mode_payload_bytes(uint32_t mode);

SQR_EXPORT int32_t  sqr_encode_plate(uint32_t mode,
                                     const uint8_t *payload, uint32_t payload_len,
                                     uint32_t epoch,
                                     uint8_t out_img[SQR_IMG_BYTES],
                                     uint32_t *out_ocp_conflicts);

SQR_EXPORT int32_t  sqr_decode_plate(uint32_t mode,
                                     const uint8_t img[SQR_IMG_BYTES],
                                     uint32_t expected_epoch,
                                     uint8_t out_payload[SQR_MAX_PAYLOAD],
                                     SqrDecodeReport *rep_out);

/* S19 Single-TU Crystal Capsule entrypoints */
SQR_EXPORT uint64_t sqr_selfcheck(SqrSelfcheckReport *rep_out);
SQR_EXPORT int32_t  sqr_port(uint32_t cmd, uint32_t arg0, uint32_t arg1);

/* Static linear-memory exchange pointers for 0-import wasm32-simd128 */
SQR_EXPORT uint8_t            *sqr_wasm_img_ptr(void);
SQR_EXPORT uint8_t            *sqr_wasm_payload_ptr(void);
SQR_EXPORT uint8_t            *sqr_wasm_decoded_ptr(void);
SQR_EXPORT SqrDecodeReport    *sqr_wasm_decode_report_ptr(void);
SQR_EXPORT SqrSelfcheckReport *sqr_wasm_selfcheck_report_ptr(void);

#ifdef __cplusplus
}
#endif

#endif /* HYPERGLYPH_SUPERQR_CORE_H */
