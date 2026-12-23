#ifndef HOLOGLYPH_GRP1_CORE_H
#define HOLOGLYPH_GRP1_CORE_H

/*
 * hologlyph_grp1_core.h
 * =====================
 * Freestanding ISO C11 + 0-import wasm32-simd128 Highwayman GRP1 Whole-Plate
 * Uncropped Optical Scanner & Encoder for HoloGlyph-64 / HoloAbjad-22.
 *
 * Wired directly to pulsar/src/highwayman_core.c (Da'at-20, HWM1-SL2,
 * RS [16,12,5], Form-Locked GRP1) and pulsar/src/pbit_core.c (237,600 B slab).
 * Zero libc, zero libm, zero OpenCV, zero hot malloc, bit-exact across
 * GCC -O0, GCC -O3, Clang -O3, ASan/UBSan, and 0-import wasm32-simd128.
 */

#include <stddef.h>
#include <stdint.h>

#include "highwayman.h"
#include "pbit_core.h"
#include "hologlyph_opt_common.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __wasm__
#define HG1_EXPORT __attribute__((visibility("default")))
#else
#define HG1_EXPORT
#endif

#define HG1_IMG_W            512u
#define HG1_IMG_H            512u
#define HG1_IMG_BYTES        (HG1_IMG_W * HG1_IMG_H)
#define HG1_GRID_N           8u
#define HG1_GRID_CELLS       64u
#define HG1_TPL_N            32u
#define HG1_TPL_PIXELS       (HG1_TPL_N * HG1_TPL_N)
#define HG1_PAYLOAD_BYTES    16u
#define HG1_RS_DATA_BYTES    24u   /* 12 shards x 2 B = 16 B payload + 4 B Da'at tag + 4 B SL2 tag */
#define HG1_RS_TOTAL_BYTES   32u   /* 16 shards x 2 B */
#define HG1_RS_SHARD_BYTES   2u

/* Canonical plate geometry in [0..511]^2 */
#define HG1_FINDER_NW_X      44
#define HG1_FINDER_NW_Y      44
#define HG1_FINDER_NE_X      468
#define HG1_FINDER_NE_Y      44
#define HG1_FINDER_SW_X      44
#define HG1_FINDER_SW_Y      468
#define HG1_FINDER_SE_X      468
#define HG1_FINDER_SE_Y      468
#define HG1_GRID_X0          80
#define HG1_GRID_Y0          80
#define HG1_GRID_CELL_PX     44    /* 8 * 44 = 352 -> [80..432] */

/* Status codes */
#define HG1_OK                      0
#define HG1_ERR_ARGS               (-1)
#define HG1_ERR_NO_FINDERS         (-2)
#define HG1_ERR_COLLINEAR_FINDERS  (-3)
#define HG1_ERR_HOMOGRAPHY         (-4)
#define HG1_ERR_TOO_MANY_ERASURES  (-5)
#define HG1_ERR_RS_HEAL_FAIL       (-6)
#define HG1_ERR_DAAT_MAC_FAIL      (-7)
#define HG1_ERR_SL2_AUTH_FAIL      (-8)
#define HG1_ERR_OCP_BANK_CONFLICT  (-9)

typedef struct {
    int32_t  status;
    uint32_t finders_found;
    uint32_t used_projective_4pt;
    uint32_t erased_shards;
    uint32_t healed_shards;
    uint32_t ocp_bank_conflicts;
    uint32_t daat20_verified;
    uint32_t sl2_verified;
    uint32_t pbit_slab_bytes;
    uint32_t pbit_rewind_ok;
    int32_t  min_cell_zncc_q15;
    int32_t  nw_x, nw_y, ne_x, ne_y, sw_x, sw_y, se_x, se_y;
    uint32_t daat20_mac32;
    uint32_t sl2_tag32;
    uint64_t decoded_digest64;
} Hg1DecodeReport;

typedef struct {
    uint32_t passed;
    uint32_t clean_ok;
    uint32_t rot90_ok;
    uint32_t rot180_ok;
    uint32_t occlude4_ok;
    uint32_t shadow_ok;
    uint32_t collinear_rejected;
    uint32_t tamper_caught;
    uint32_t tamper_tested;
    uint32_t ocp_conflicts_total;
    uint32_t pbit_slab_bytes;
    uint32_t grp1_form_valid;
    uint64_t parity_checksum64;
} Hg1SelfcheckReport;

/* Curve setup & template synthesis (pure integer Q15, 0 libm, 0 malloc) */
HG1_EXPORT void     hg1_init_default_curve(void);
HG1_EXPORT void     hg1_set_curve_params(int16_t tor_r0_q15, int16_t tor_k,
                                         int16_t cz2_q15, int16_t cz3_q15,
                                         int16_t hx2_q15, int16_t hy2_q15,
                                         int16_t hx3_q15, int16_t hy3_q15,
                                         int16_t sw_xw_q15, int16_t sw_zw_q15,
                                         uint16_t az_step, uint16_t el_span,
                                         uint16_t phase0, uint16_t n2_patch);

/* Encode 16 B payload into a full uncropped 512x512 HoloGlyph-64 GRP1 plate */
HG1_EXPORT int32_t  hg1_encode_plate_8x8(const uint8_t payload[HG1_PAYLOAD_BYTES],
                                         uint32_t epoch,
                                         uint8_t out_img[HG1_IMG_BYTES],
                                         uint32_t *out_ocp_conflicts);

/* Decode any uncropped 512x512 camera image (0..360 roll, +-25 deg tilt, shadow, blur, <=4 shard occlusion) */
HG1_EXPORT int32_t  hg1_decode_plate_8x8(const uint8_t img[HG1_IMG_BYTES],
                                         uint32_t expected_epoch,
                                         uint8_t out_payload[HG1_PAYLOAD_BYTES],
                                         Hg1DecodeReport *rep_out);

/* Render a single 32x32 grayscale glyph (0..63) for Studio/Inspection */
HG1_EXPORT void     hg1_render_glyph_32x32(uint32_t sym, uint8_t out_px[HG1_TPL_PIXELS]);

/* S19 Single-TU Crystal Capsule entrypoints (selfcheck + port) */
HG1_EXPORT uint64_t hg1_selfcheck(Hg1SelfcheckReport *rep_out);
HG1_EXPORT int32_t  hg1_port(uint32_t cmd, uint32_t arg0, uint32_t arg1);

/* Static linear-memory scratch pointers for 0-import wasm32-simd128 callers */
HG1_EXPORT uint8_t            *hg1_wasm_img_ptr(void);
HG1_EXPORT uint8_t            *hg1_wasm_payload_ptr(void);
HG1_EXPORT uint8_t            *hg1_wasm_decoded_ptr(void);
HG1_EXPORT Hg1DecodeReport    *hg1_wasm_decode_report_ptr(void);
HG1_EXPORT Hg1SelfcheckReport *hg1_wasm_selfcheck_report_ptr(void);

#ifdef __cplusplus
}
#endif

#endif /* HOLOGLYPH_GRP1_CORE_H */
