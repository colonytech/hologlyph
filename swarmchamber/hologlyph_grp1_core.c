/*
 * hologlyph_grp1_core.c
 * =====================
 * Freestanding ISO C11 + 0-import wasm32-simd128 Highwayman GRP1 Whole-Plate
 * Uncropped Optical Scanner & Encoder for HoloGlyph-64 / HoloAbjad-22.
 *
 * Pure integer fixed-point math (0 libm, 0 libc, 0 OpenCV, 0 hot malloc, 0 FMA).
 * Directly wired to pulsar/src/highwayman_core.c and pulsar/src/pbit_core.c.
 */

#include "hologlyph_grp1_core.h"

/* Freestanding memory helpers (zero libc dependency for -nostdlib wasm32-simd128) */
static void hg1_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0u; i < n; ++i) p[i] = 0u;
}

static void hg1_fill(uint8_t *dst, uint8_t val, size_t n) {
    for (size_t i = 0u; i < n; ++i) dst[i] = val;
}

static void hg1_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0u; i < n; ++i) d[i] = s[i];
}

static int32_t hg1_iabs32(int32_t x) { return x < 0 ? -x : x; }
static int64_t hg1_iabs64(int64_t x) { return x < 0 ? -x : x; }

/* Fixed canonical Highwayman signing keys for deterministic offline cartridge verification */
static const uint8_t HG1_SIP_KEY[16] = {
    0x48u, 0x47u, 0x36u, 0x34u, 0x47u, 0x52u, 0x50u, 0x31u,
    0x53u, 0x4fu, 0x46u, 0x54u, 0x53u, 0x50u, 0x41u, 0x43u
};
static const uint64_t HG1_DAAT_K0 = 0x484F4C4F474C5950ULL;
static const uint64_t HG1_DAAT_K1 = 0x4752503144414154ULL;

/* Static BSS workspace (zero hot malloc, directly accessible in 0-import wasm32) */
static HoloOptSpec64      g_curve;
static uint16_t           g_n2_patch = 0u;
static int                g_curve_ready = 0;

/* 64 pre-rendered 32x32 zero-mean L2-normalized Q15 templates + raw uint8 stroke masks */
static int16_t            g_tpl_zm[64][HG1_TPL_PIXELS];
static uint8_t            g_tpl_img[64][HG1_TPL_PIXELS];

/* Scratch image & integral buffers for whole-plate uncropped optical scanner */
static uint32_t           g_integ[(HG1_IMG_H + 1u) * (HG1_IMG_W + 1u)];
static uint8_t            g_bin[HG1_IMG_BYTES];

/* WASM linear-memory exchange buffers */
static uint8_t            g_wasm_img[HG1_IMG_BYTES];
static uint8_t            g_wasm_payload[HG1_PAYLOAD_BYTES];
static uint8_t            g_wasm_decoded[HG1_PAYLOAD_BYTES];
static Hg1DecodeReport    g_wasm_dec_rep;
static Hg1SelfcheckReport g_wasm_sc_rep;

/* Extra scratch plate for selfcheck (keeps zero stack bloat) */
static uint8_t            g_sc_plate_a[HG1_IMG_BYTES];
static uint8_t            g_sc_plate_b[HG1_IMG_BYTES];

/* ============================================================================
 * 1. Pure-Integer 3D/4D Curve Rendering & 32x32 Normalized Template Synthesis
 * ============================================================================ */

static void hg1_draw_disk(uint8_t *buf, int32_t w, int32_t h, int32_t cx, int32_t cy, int32_t rad, uint8_t col) {
    int32_t r2 = rad * rad;
    int32_t y0 = cy - rad; if (y0 < 0) y0 = 0;
    int32_t y1 = cy + rad; if (y1 >= h) y1 = h - 1;
    int32_t x0 = cx - rad; if (x0 < 0) x0 = 0;
    int32_t x1 = cx + rad; if (x1 >= w) x1 = w - 1;
    for (int32_t y = y0; y <= y1; ++y) {
        int32_t dy = y - cy;
        for (int32_t x = x0; x <= x1; ++x) {
            int32_t dx = x - cx;
            if (dx * dx + dy * dy <= r2) {
                buf[y * w + x] = col;
            }
        }
    }
}

static void hg1_draw_thick_line(uint8_t *buf, int32_t w, int32_t h,
                                int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                                int32_t rad, uint8_t col) {
    int32_t dx = x1 - x0;
    int32_t dy = y1 - y0;
    int32_t steps = hg1_iabs32(dx) > hg1_iabs32(dy) ? hg1_iabs32(dx) : hg1_iabs32(dy);
    if (steps < 1) steps = 1;
    for (int32_t s = 0; s <= steps; ++s) {
        int32_t x = x0 + (dx * s) / steps;
        int32_t y = y0 + (dy * s) / steps;
        hg1_draw_disk(buf, w, h, x, y, rad, col);
    }
}

/* Smooth 64-point evaluation of the chiral 4D master curve for crisp optical strokes */
static void hg1_build_templates(void) {
    enum { N_FINE = 64 };
    int32_t fx[N_FINE], fy[N_FINE], fz[N_FINE];

    int32_t cz2 = (int32_t)g_curve.chiral_z2_q15;
    int32_t cz3 = (int32_t)g_curve.chiral_z3_q15;
    int32_t sw_xw = (int32_t)g_curve.swirl_4d_xw_q15;
    int32_t sw_zw = (int32_t)g_curve.swirl_4d_zw_q15;
    if (g_n2_patch != 0u) {
        int32_t p0 = (int32_t)((g_n2_patch & 0xFu) + 1u) * 896;
        int32_t p1 = (int32_t)(((g_n2_patch >> 4u) & 0xFu) + 1u) * 768;
        cz2 = (g_n2_patch & 0x100u) ? (cz2 + p0) : (cz2 - p0);
        cz3 = (g_n2_patch & 0x200u) ? (cz3 + p1) : (cz3 - p1);
        sw_xw ^= (int32_t)((g_n2_patch & 0xFFu) << 4u);
    }

    int32_t r0 = (int32_t)g_curve.tor_r0_q15;
    uint32_t tk = (uint32_t)(g_curve.tor_k > 0 ? g_curve.tor_k : 3);
    int64_t mx = 0, my = 0, mz = 0;

    for (uint32_t i = 0u; i < N_FINE; ++i) {
        uint32_t t  = (i * 4u) & 255u;
        uint32_t kt = (tk * t) & 255u;
        uint32_t t2 = (2u * t) & 255u;
        uint32_t t3 = (3u * t) & 255u;

        int32_t s_kt = hg_sin_q15(kt);
        int32_t s3 = (int32_t)(((int64_t)s_kt * s_kt >> 15) * s_kt >> 15);
        int32_t sq = ((3 * s_kt - s3) >> 1);
        uint32_t phi = (uint32_t)((sq >> 9) + (int32_t)t) & 255u;

        int32_t rho = 32768 + (int32_t)(((int64_t)r0 * hg_cos_q15(phi)) >> 15);
        int32_t x = (int32_t)(((int64_t)rho * hg_cos_q15(t)) >> 15)
                  + (int32_t)(((int64_t)g_curve.harm_x2_q15 * hg_cos_q15(t2)) >> 15)
                  + (int32_t)(((int64_t)g_curve.harm_x3_q15 * hg_sin_q15(t3)) >> 15);
        int32_t y = (int32_t)(((int64_t)rho * hg_sin_q15(t)) >> 15)
                  + (int32_t)(((int64_t)g_curve.harm_y2_q15 * hg_sin_q15(t2)) >> 15)
                  + (int32_t)(((int64_t)g_curve.harm_y3_q15 * hg_cos_q15(t3)) >> 15);
        int32_t z = (int32_t)(((int64_t)r0 * hg_sin_q15(phi)) >> 15)
                  + (int32_t)(((int64_t)cz2 * hg_cos_q15(t2 + 19u)) >> 15)
                  + (int32_t)(((int64_t)cz3 * hg_sin_q15(t3 + 41u)) >> 15);
        int32_t w = hg_cos_q15(t2 + 64u);
        x += (int32_t)(((int64_t)sw_xw * w) >> 17);
        z += (int32_t)(((int64_t)sw_zw * w) >> 17);

        fx[i] = x; fy[i] = y; fz[i] = z;
        mx += x; my += y; mz += z;
    }

    int32_t cx = (int32_t)(mx / N_FINE);
    int32_t cy = (int32_t)(my / N_FINE);
    int32_t cz = (int32_t)(mz / N_FINE);
    uint64_t s2 = 0ULL;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        fx[i] -= cx; fy[i] -= cy; fz[i] -= cz;
        s2 += (uint64_t)((int64_t)fx[i] * fx[i] + (int64_t)fy[i] * fy[i] + (int64_t)fz[i] * fz[i]);
    }
    uint32_t rms = hg_isqrt64(s2 / N_FINE);
    if (rms < 64u) rms = 64u;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        fx[i] = (int32_t)(((int64_t)fx[i] * 32768LL) / (int64_t)rms);
        fy[i] = (int32_t)(((int64_t)fy[i] * 32768LL) / (int64_t)rms);
        fz[i] = (int32_t)(((int64_t)fz[i] * 32768LL) / (int64_t)rms);
    }

    uint32_t stride = 1u + 2u * ((uint32_t)g_curve.pose_phase0 & 7u);
    for (uint32_t sym = 0u; sym < 64u; ++sym) {
        uint32_t k = (sym * stride) & 63u;
        uint32_t az = ((uint32_t)g_curve.pose_phase0 + k * (uint32_t)g_curve.pose_az_step) & 255u;
        int32_t span = (int32_t)g_curve.pose_el_span;
        int32_t el_raw = -(span >> 1) + (int32_t)((k * (uint32_t)span) / 63u);
        uint32_t el = (uint32_t)(el_raw & 255);

        int32_t ca = hg_cos_q15(az), sa = hg_sin_q15(az);
        int32_t ce = hg_cos_q15(el), se = hg_sin_q15(el);
        int32_t vx = -(int32_t)(((int64_t)se * ca) >> 15);
        int32_t vy = -(int32_t)(((int64_t)se * sa) >> 15);
        int32_t vz = ce;

        int32_t px[N_FINE], py[N_FINE];
        int32_t max_abs = 64;
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            px[i] = (int32_t)((-(int64_t)sa * fx[i] + (int64_t)ca * fy[i]) >> 15);
            py[i] = (int32_t)(((int64_t)vx * fx[i] + (int64_t)vy * fy[i] + (int64_t)vz * fz[i]) >> 15);
            int32_t ax = hg1_iabs32(px[i]);
            int32_t ay = hg1_iabs32(py[i]);
            if (ax > max_abs) max_abs = ax;
            if (ay > max_abs) max_abs = ay;
        }

        uint8_t *img = g_tpl_img[sym];
        hg1_fill(img, 255u, HG1_TPL_PIXELS);

        /* Render closed chiral 3D projection into 32x32 cell with 3px margin & 2px bold stroke */
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            uint32_t j = (i + 1u) % N_FINE;
            int32_t x0 = 16 + (int32_t)(((int64_t)px[i] * 12LL) / (int64_t)max_abs);
            int32_t y0 = 16 + (int32_t)(((int64_t)py[i] * 12LL) / (int64_t)max_abs);
            int32_t x1 = 16 + (int32_t)(((int64_t)px[j] * 12LL) / (int64_t)max_abs);
            int32_t y1 = 16 + (int32_t)(((int64_t)py[j] * 12LL) / (int64_t)max_abs);
            hg1_draw_thick_line(img, (int32_t)HG1_TPL_N, (int32_t)HG1_TPL_N, x0, y0, x1, y1, 1, 16u);
        }
        /* Subtle 3x3 box anti-aliasing for smoother optical correlation under defocus blur */
        uint8_t tmp[HG1_TPL_PIXELS];
        for (int32_t y = 0; y < (int32_t)HG1_TPL_N; ++y) {
            for (int32_t x = 0; x < (int32_t)HG1_TPL_N; ++x) {
                int32_t acc = (int32_t)img[y * (int32_t)HG1_TPL_N + x] * 4;
                int32_t xm = x > 0 ? x - 1 : 0;
                int32_t xp = x + 1 < (int32_t)HG1_TPL_N ? x + 1 : (int32_t)HG1_TPL_N - 1;
                int32_t ym = y > 0 ? y - 1 : 0;
                int32_t yp = y + 1 < (int32_t)HG1_TPL_N ? y + 1 : (int32_t)HG1_TPL_N - 1;
                acc += img[y * (int32_t)HG1_TPL_N + xm] + img[y * (int32_t)HG1_TPL_N + xp]
                     + img[ym * (int32_t)HG1_TPL_N + x] + img[yp * (int32_t)HG1_TPL_N + x];
                tmp[y * (int32_t)HG1_TPL_N + x] = (uint8_t)(acc >> 3);
            }
        }
        hg1_copy(img, tmp, HG1_TPL_PIXELS);

        /* Matched optical-PSF 3x3 smoothing for ZNCC bank (boosts blur/tilt SNR while keeping printed plate sharp!) */
        uint8_t psf[HG1_TPL_PIXELS];
        for (int32_t y = 0; y < (int32_t)HG1_TPL_N; ++y) {
            for (int32_t x = 0; x < (int32_t)HG1_TPL_N; ++x) {
                int32_t acc = (int32_t)img[y * (int32_t)HG1_TPL_N + x] * 4;
                int32_t xm = x > 0 ? x - 1 : 0;
                int32_t xp = x + 1 < (int32_t)HG1_TPL_N ? x + 1 : (int32_t)HG1_TPL_N - 1;
                int32_t ym = y > 0 ? y - 1 : 0;
                int32_t yp = y + 1 < (int32_t)HG1_TPL_N ? y + 1 : (int32_t)HG1_TPL_N - 1;
                acc += img[y * (int32_t)HG1_TPL_N + xm] + img[y * (int32_t)HG1_TPL_N + xp]
                     + img[ym * (int32_t)HG1_TPL_N + x] + img[yp * (int32_t)HG1_TPL_N + x];
                psf[y * (int32_t)HG1_TPL_N + x] = (uint8_t)(acc >> 3);
            }
        }

        /* Precompute zero-mean L2-normalized Q15 template vector for O(1) ZNCC */
        int64_t sum = 0;
        for (uint32_t p = 0u; p < HG1_TPL_PIXELS; ++p) sum += (int64_t)psf[p];
        int32_t mean_q4 = (int32_t)((sum * 16LL) / (int64_t)HG1_TPL_PIXELS);
        uint64_t norm2 = 0ULL;
        int32_t diff[HG1_TPL_PIXELS];
        for (uint32_t p = 0u; p < HG1_TPL_PIXELS; ++p) {
            diff[p] = ((int32_t)psf[p] * 16) - mean_q4;
            norm2 += (uint64_t)((int64_t)diff[p] * (int64_t)diff[p]);
        }
        uint32_t norm = hg_isqrt64(norm2);
        if (norm < 1u) norm = 1u;
        for (uint32_t p = 0u; p < HG1_TPL_PIXELS; ++p) {
            g_tpl_zm[sym][p] = (int16_t)(((int64_t)diff[p] * 32768LL) / (int64_t)norm);
        }
    }

    g_curve_ready = 1;
}

HG1_EXPORT void hg1_set_curve_params(int16_t tor_r0_q15, int16_t tor_k,
                                     int16_t cz2_q15, int16_t cz3_q15,
                                     int16_t hx2_q15, int16_t hy2_q15,
                                     int16_t hx3_q15, int16_t hy3_q15,
                                     int16_t sw_xw_q15, int16_t sw_zw_q15,
                                     uint16_t az_step, uint16_t el_span,
                                     uint16_t phase0, uint16_t n2_patch) {
    hg1_zero(&g_curve, sizeof(g_curve));
    g_curve.tor_r0_q15      = tor_r0_q15;
    g_curve.tor_k           = tor_k;
    g_curve.chiral_z2_q15   = cz2_q15;
    g_curve.chiral_z3_q15   = cz3_q15;
    g_curve.harm_x2_q15     = hx2_q15;
    g_curve.harm_y2_q15     = hy2_q15;
    g_curve.harm_x3_q15     = hx3_q15;
    g_curve.harm_y3_q15     = hy3_q15;
    g_curve.swirl_4d_xw_q15 = sw_xw_q15;
    g_curve.swirl_4d_zw_q15 = sw_zw_q15;
    g_curve.pose_az_step    = az_step;
    g_curve.pose_el_span    = el_span;
    g_curve.pose_phase0     = phase0;
    g_n2_patch              = n2_patch;
    hg1_build_templates();
}

HG1_EXPORT void hg1_init_default_curve(void) {
    /* Certified v0.4.0 RTX 3070 HyperFactored-IPR Champion: cand=426078 (bkt=12, k=3)
     * min22=0.2302 (15086/65536), min64=0.3067 (20103/65536), antipodal=0.3838 (25151/65536) */
    hg1_set_curve_params(19186, 3, 14976, 11117, -10728, 12182, -2841, -3786, 7927, -1433,
                         135u, 109u, 244u, 0u);
}

/* ============================================================================
 * 2. Checkerboard OCP Disjoint-Bank Coding & Highwayman Da'at-20 / SL2 Framing
 * ============================================================================ */

static uint8_t hg1_shard_crc4(uint8_t b0, uint8_t b1, uint8_t shard_id) {
    uint32_t x = ((uint32_t)b0) | ((uint32_t)b1 << 8u) | ((uint32_t)(shard_id & 15u) << 16u);
    x ^= (x >> 11u);
    x *= 0x9E3779B1u;
    x ^= (x >> 15u);
    return (uint8_t)(x & 0xFu);
}

/* Checkerboard OCP bank mapping:
 *   even (r+c)&1 == 0 -> banks {0,1,2,3} (32 symbols: bank = v & 3, group = (v>>2)&7 -> sym = group*8 + bank)
 *   odd  (r+c)&1 == 1 -> banks {4,5,6,7} (32 symbols: bank = 4 + (v & 3), group = (v>>2)&7 -> sym = group*8 + bank)
 * Guarantees ZERO 4-connected AND ZERO 1D-scan OCP pbit bank conflicts across all 64 cells! */
static uint8_t hg1_val5_to_sym(uint8_t val5, uint32_t r, uint32_t c) {
    uint32_t parity = (r + c) & 1u;
    uint32_t bank   = (parity ? 4u : 0u) + ((uint32_t)val5 & 3u);
    uint32_t grp    = ((uint32_t)val5 >> 2u) & 7u;
    return (uint8_t)(grp * 8u + bank);
}

static uint8_t hg1_sym_to_val5(uint8_t sym) {
    uint32_t bank = (uint32_t)sym & 7u;
    uint32_t grp  = ((uint32_t)sym >> 3u) & 7u;
    return (uint8_t)((grp << 2u) | (bank & 3u));
}

static void hg1_build_auth_envelopes(const uint8_t payload[HG1_PAYLOAD_BYTES], uint32_t epoch,
                                     hwm_daat20_t *daat_out, hwm_sl2_t *sl2_out) {
    uint8_t digest32[32];
    hwm_sha256(payload, HG1_PAYLOAD_BYTES, digest32);
    uint32_t p32 = hg_load_u32_le(digest32);

    hg1_zero(daat_out, sizeof(*daat_out));
    daat_out->magic     = HWM_MAGIC_DAAT;
    daat_out->tag       = 0x64u; /* HoloGlyph-64 GRP1 */
    daat_out->arity     = 16u;
    daat_out->ref_id    = hg_load_u32_le(digest32 + 4u);
    daat_out->epoch     = epoch;
    daat_out->payload32 = p32;
    hwm_daat20_seal(daat_out, HG1_DAAT_K0, HG1_DAAT_K1);

    hg1_zero(sl2_out, sizeof(*sl2_out));
    sl2_out->magic        = HWM_MAGIC_HWM1;
    sl2_out->signed_epoch = (int32_t)epoch;
    sl2_out->q            = 23u;
    sl2_out->p            = 41u;
    sl2_out->a            = 1u;
    sl2_out->b            = 0u;
    sl2_out->c            = 0u;
    sl2_out->d            = 1u;
    sl2_out->policy_u64   = 0x4847363456303430ULL;
    sl2_out->wave_id      = 4u;
    hg1_copy(sl2_out->state_root, digest32, 32u);
    hwm_sl2_seal(sl2_out, HG1_SIP_KEY, HG1_DAAT_K0, HG1_DAAT_K1);
}

static void hg1_draw_finder_ring(uint8_t *img, int32_t cx, int32_t cy,
                                 int32_t r_out, int32_t r_mid, int32_t r_in) {
    hg1_draw_disk(img, (int32_t)HG1_IMG_W, (int32_t)HG1_IMG_H, cx, cy, r_out, 12u);
    hg1_draw_disk(img, (int32_t)HG1_IMG_W, (int32_t)HG1_IMG_H, cx, cy, r_mid, 248u);
    hg1_draw_disk(img, (int32_t)HG1_IMG_W, (int32_t)HG1_IMG_H, cx, cy, r_in,  12u);
}

HG1_EXPORT int32_t hg1_encode_plate_8x8(const uint8_t payload[HG1_PAYLOAD_BYTES],
                                        uint32_t epoch,
                                        uint8_t out_img[HG1_IMG_BYTES],
                                        uint32_t *out_ocp_conflicts) {
    if (!payload || !out_img) return HG1_ERR_ARGS;
    if (!g_curve_ready) hg1_init_default_curve();

    /* 1. Build Da'at-20 + HWM1-SL2 authenticated 24 B RS data block */
    hwm_daat20_t daat;
    hwm_sl2_t sl2;
    hg1_build_auth_envelopes(payload, epoch, &daat, &sl2);

    uint8_t rs_buf[16][HG1_RS_SHARD_BYTES];
    uint8_t *shards[16];
    for (uint32_t s = 0u; s < 16u; ++s) {
        shards[s] = rs_buf[s];
        rs_buf[s][0] = 0u;
        rs_buf[s][1] = 0u;
    }

    uint8_t data24[HG1_RS_DATA_BYTES];
    hg1_copy(data24, payload, HG1_PAYLOAD_BYTES);
    uint32_t dmac = daat.mac32;
    uint32_t stag = hg_load_u32_le(sl2.siphash128);
    data24[16] = (uint8_t)(dmac & 0xFFu);
    data24[17] = (uint8_t)((dmac >> 8u) & 0xFFu);
    data24[18] = (uint8_t)((dmac >> 16u) & 0xFFu);
    data24[19] = (uint8_t)((dmac >> 24u) & 0xFFu);
    data24[20] = (uint8_t)(stag & 0xFFu);
    data24[21] = (uint8_t)((stag >> 8u) & 0xFFu);
    data24[22] = (uint8_t)((stag >> 16u) & 0xFFu);
    data24[23] = (uint8_t)((stag >> 24u) & 0xFFu);

    for (uint32_t s = 0u; s < 12u; ++s) {
        rs_buf[s][0] = data24[s * 2u];
        rs_buf[s][1] = data24[s * 2u + 1u];
    }

    /* 2. Encode 4 parity shards via pulsar's freestanding RS [16,12,5] over GF(256) */
    if (!hwm_rs_encode16(shards, HG1_RS_SHARD_BYTES)) return HG1_ERR_RS_HEAL_FAIL;

    /* 3. Map each of 16 RS shards onto a localized 2x2 cell tile (4 cells x 5 bits = 20 bits) */
    uint8_t grid_sym[8][8];
    for (uint32_t s = 0u; s < 16u; ++s) {
        uint32_t tr = (s >> 2u) * 2u;
        uint32_t tc = (s & 3u) * 2u;
        uint8_t b0 = rs_buf[s][0];
        uint8_t b1 = rs_buf[s][1];
        uint8_t crc = hg1_shard_crc4(b0, b1, (uint8_t)s);
        uint32_t val20 = (uint32_t)b0 | ((uint32_t)b1 << 8u) | ((uint32_t)crc << 16u);

        uint32_t coords[4][2] = { {tr, tc}, {tr, tc + 1u}, {tr + 1u, tc}, {tr + 1u, tc + 1u} };
        for (uint32_t k = 0u; k < 4u; ++k) {
            uint8_t v5 = (uint8_t)((val20 >> (k * 5u)) & 31u);
            grid_sym[coords[k][0]][coords[k][1]] = hg1_val5_to_sym(v5, coords[k][0], coords[k][1]);
        }
    }

    /* Verify 0 OCP pbit bank conflicts across all 4-connected neighbors */
    uint32_t conflicts = 0u;
    for (uint32_t r = 0u; r < 8u; ++r) {
        for (uint32_t c = 0u; c < 8u; ++c) {
            uint32_t b = grid_sym[r][c] & 7u;
            if (c + 1u < 8u && b == (grid_sym[r][c + 1u] & 7u)) conflicts++;
            if (r + 1u < 8u && b == (grid_sym[r + 1u][c] & 7u)) conflicts++;
        }
    }
    if (out_ocp_conflicts) *out_ocp_conflicts = conflicts;

    /* 4. Render canonical 512x512 uncropped GRP1 plate */
    hg1_fill(out_img, 255u, HG1_IMG_BYTES);

    /* 3 primary concentric GRP1 corner finder rings (r=28,19,12: dc/span=0.43)
     * + SE projective alignment ring (r=24,16,6: projectively invariant dc/span=0.25!) */
    hg1_draw_finder_ring(out_img, HG1_FINDER_NW_X, HG1_FINDER_NW_Y, 28, 19, 12);
    hg1_draw_finder_ring(out_img, HG1_FINDER_NE_X, HG1_FINDER_NE_Y, 28, 19, 12);
    hg1_draw_finder_ring(out_img, HG1_FINDER_SW_X, HG1_FINDER_SW_Y, 28, 19, 12);
    hg1_draw_finder_ring(out_img, HG1_FINDER_SE_X, HG1_FINDER_SE_Y, 24, 16,  6);

    /* Blit all 64 HoloGlyph-64 cells into [80..432]^2 (44x44 cell with 6px white margin + 32x32 glyph) */
    for (uint32_t r = 0u; r < 8u; ++r) {
        for (uint32_t c = 0u; c < 8u; ++c) {
            const uint8_t *tpl = g_tpl_img[grid_sym[r][c]];
            int32_t ox = HG1_GRID_X0 + (int32_t)c * HG1_GRID_CELL_PX + 6;
            int32_t oy = HG1_GRID_Y0 + (int32_t)r * HG1_GRID_CELL_PX + 6;
            for (int32_t dy = 0; dy < (int32_t)HG1_TPL_N; ++dy) {
                for (int32_t dx = 0; dx < (int32_t)HG1_TPL_N; ++dx) {
                    out_img[(oy + dy) * (int32_t)HG1_IMG_W + (ox + dx)] =
                        tpl[dy * (int32_t)HG1_TPL_N + dx];
                }
            }
        }
    }

    return HG1_OK;
}

/* ============================================================================
 * 3. Whole-Plate Uncropped Optical Detector, Heckbert Homography & ZNCC Decoder
 * ============================================================================ */

typedef struct {
    int64_t  sum_x_q4;
    int64_t  sum_y_q4;
    int64_t  sum_span;
    int64_t  sum_dc;
    uint32_t hits;
    int32_t  cx_q4;
    int32_t  cy_q4;
    int32_t  avg_span;
    int32_t  dc_ratio_q10; /* projectively invariant (dc * 1024) / span */
} Hg1RingCluster;

/* Validate concentric dark-white-dark-white-dark chord along a ray (dx, dy) */
static int hg1_check_ray_ring(const uint8_t *bin, int32_t cx, int32_t cy,
                              int32_t dx, int32_t dy, int32_t *span_out, int32_t *dc_out) {
    if (!bin[cy * (int32_t)HG1_IMG_W + cx]) return 0; /* center must be dark */

    int32_t runs_pos[3] = {0, 0, 0}; /* D_center+, W+, D_outer+ */
    int32_t runs_neg[3] = {0, 0, 0}; /* D_center-, W-, D_outer- */

    for (int dir = 0; dir < 2; ++dir) {
        int32_t sx = dir == 0 ? dx : -dx;
        int32_t sy = dir == 0 ? dy : -dy;
        int32_t *rr = dir == 0 ? runs_pos : runs_neg;
        int32_t x = cx, y = cy;
        int state = 0; /* 0: dark center, 1: white ring, 2: dark outer */
        for (int step = 1; step <= 48; ++step) {
            x += sx; y += sy;
            if (x < 0 || x >= (int32_t)HG1_IMG_W || y < 0 || y >= (int32_t)HG1_IMG_H) break;
            uint8_t d = bin[y * (int32_t)HG1_IMG_W + x];
            if (state == 0) {
                if (d) rr[0]++;
                else { state = 1; rr[1] = 1; }
            } else if (state == 1) {
                if (!d) rr[1]++;
                else { state = 2; rr[2] = 1; }
            } else {
                if (d) rr[2]++;
                else break;
            }
        }
        if (state < 2 || rr[1] < 2 || rr[2] < 2) return 0;
    }

    int32_t dc = runs_pos[0] + runs_neg[0] + 1;
    int32_t wp = runs_pos[1], wn = runs_neg[1];
    int32_t dp = runs_pos[2], dn = runs_neg[2];
    int32_t span = dc + wp + wn + dp + dn;
    if (span < 14 || span > 96) return 0;

    /* Symmetry & ratio tolerances (accommodates +-25 deg projective eccentricity + SE dc/span=0.25 + blur) */
    if (hg1_iabs32(runs_pos[0] - runs_neg[0]) > (dc / 2 + 2)) return 0;
    if (hg1_iabs32(wp - wn) > (span / 5 + 3)) return 0;
    if (hg1_iabs32(dp - dn) > (span / 5 + 3)) return 0;
    if (dc * 8 < span || dc * 5 > span * 3) return 0;
    if ((wp + wn) * 6 < span || (wp + wn) * 5 > span * 3) return 0;
    if ((dp + dn) * 6 < span || (dp + dn) * 5 > span * 3) return 0;

    if (span_out) *span_out = span;
    if (dc_out) *dc_out = dc;
    return 1;
}

static void hg1_build_adaptive_binary(const uint8_t *img) {
    const int32_t W = (int32_t)HG1_IMG_W;
    const int32_t H = (int32_t)HG1_IMG_H;
    const int32_t S = W + 1;

    for (int32_t x = 0; x <= W; ++x) g_integ[x] = 0u;
    for (int32_t y = 1; y <= H; ++y) {
        uint32_t row_sum = 0u;
        g_integ[y * S] = 0u;
        for (int32_t x = 1; x <= W; ++x) {
            row_sum += (uint32_t)img[(y - 1) * W + (x - 1)];
            g_integ[y * S + x] = g_integ[(y - 1) * S + x] + row_sum;
        }
    }

    /* 41x41 adaptive box threshold (r=20) — handles severe shadow/illumination ramps cleanly */
    const int32_t R = 20;
    for (int32_t y = 0; y < H; ++y) {
        int32_t y0 = y - R; if (y0 < 0) y0 = 0;
        int32_t y1 = y + R + 1; if (y1 > H) y1 = H;
        for (int32_t x = 0; x < W; ++x) {
            int32_t x0 = x - R; if (x0 < 0) x0 = 0;
            int32_t x1 = x + R + 1; if (x1 > W) x1 = W;
            uint32_t area = (uint32_t)((y1 - y0) * (x1 - x0));
            uint32_t sum = g_integ[y1 * S + x1] - g_integ[y0 * S + x1]
                         - g_integ[y1 * S + x0] + g_integ[y0 * S + x0];
            uint32_t mean = sum / area;
            uint32_t px = (uint32_t)img[y * W + x];
            /* Pixel is dark if clearly darker than local mean (and at least 10 levels below) */
            g_bin[y * W + x] = (px + 10u < mean && px * 100u < mean * 91u) ? 1u : 0u;
        }
    }
}

/* Refine ring center to Q4 sub-pixel accuracy using dark pixels inside the inner bullseye */
static void hg1_refine_ring_center_q4(const uint8_t *bin, int32_t *cx_q4, int32_t *cy_q4, int32_t avg_span) {
    int32_t cx = (*cx_q4 + 8) >> 4;
    int32_t cy = (*cy_q4 + 8) >> 4;
    int32_t rad = avg_span / 5;
    if (rad < 3) rad = 3;
    if (rad > 14) rad = 14;
    int32_t r2 = rad * rad;

    int64_t sx = 0, sy = 0, cnt = 0;
    for (int32_t dy = -rad; dy <= rad; ++dy) {
        int32_t y = cy + dy;
        if (y < 0 || y >= (int32_t)HG1_IMG_H) continue;
        for (int32_t dx = -rad; dx <= rad; ++dx) {
            if (dx * dx + dy * dy > r2) continue;
            int32_t x = cx + dx;
            if (x < 0 || x >= (int32_t)HG1_IMG_W) continue;
            if (bin[y * (int32_t)HG1_IMG_W + x]) {
                sx += (int64_t)x * 16LL;
                sy += (int64_t)y * 16LL;
                cnt++;
            }
        }
    }
    if (cnt > 0) {
        *cx_q4 = (int32_t)(sx / cnt);
        *cy_q4 = (int32_t)(sy / cnt);
    }
}

/* Pure-integer Heckbert unit-square projective homography (Q20 fixed point, 0 float/FMA!) */
typedef struct {
    int64_t a, b, c; /* x_q4 = (a*u_q16 + b*v_q16 + c*65536) / (g*u_q16 + h*v_q16 + 65536) */
    int64_t d, e, f; /* y_q4 = (d*u_q16 + e*v_q16 + f*65536) / ... */
    int64_t g, h;    /* Q20 scale */
    int     valid;
} Hg1HomogQ20;

static Hg1HomogQ20 hg1_solve_homography(
    int32_t nw_x, int32_t nw_y,
    int32_t ne_x, int32_t ne_y,
    int32_t sw_x, int32_t sw_y,
    int32_t se_x, int32_t se_y,
    int use_4pt
) {
    Hg1HomogQ20 H;
    hg1_zero(&H, sizeof(H));

    /* Coordinates are in Q4 pixel units */
    int64_t x0 = nw_x, y0 = nw_y;
    int64_t x1 = ne_x, y1 = ne_y;
    int64_t x2 = sw_x, y2 = sw_y;
    int64_t x3 = se_x, y3 = se_y;

    int64_t g_q20 = 0, h_q20 = 0;
    if (use_4pt) {
        int64_t dx1 = x1 - x3, dy1 = y1 - y3;
        int64_t dx2 = x2 - x3, dy2 = y2 - y3;
        int64_t sx  = x0 - x1 + x3 - x2;
        int64_t sy  = y0 - y1 + y3 - y2;
        int64_t det = dx1 * dy2 - dx2 * dy1;
        if (hg1_iabs64(det) > 1000LL) {
            g_q20 = ((sx * dy2 - sy * dx2) * 1048576LL) / det;
            h_q20 = ((dx1 * sy - dy1 * sx) * 1048576LL) / det;
            /* Sanity clamp for extreme degenerate projective distortion */
            if (hg1_iabs64(g_q20) > 700000LL || hg1_iabs64(h_q20) > 700000LL) {
                g_q20 = 0; h_q20 = 0;
            }
        }
    }

    /* Scale numerator coefficients to Q20 * Q4:
     * a = (x1 - x0)*2^20 + g_q20 * x1, etc. */
    H.g = g_q20;
    H.h = h_q20;
    H.a = (x1 - x0) * 1048576LL + g_q20 * x1;
    H.b = (x2 - x0) * 1048576LL + h_q20 * x2;
    H.c = x0 * 1048576LL;
    H.d = (y1 - y0) * 1048576LL + g_q20 * y1;
    H.e = (y2 - y0) * 1048576LL + h_q20 * y2;
    H.f = y0 * 1048576LL;
    H.valid = 1;
    return H;
}

/* Sample observed grayscale image via bilinear interpolation at canonical (u_px, v_px) */
static uint8_t hg1_sample_homog(const uint8_t *img, const Hg1HomogQ20 *H, int32_t u_px, int32_t v_px) {
    /* Unit-square coordinates in Q16: u_q16 = (u_px - 44) * 65536 / 424 */
    int64_t u_q16 = ((int64_t)(u_px - HG1_FINDER_NW_X) * 65536LL) / 424LL;
    int64_t v_q16 = ((int64_t)(v_px - HG1_FINDER_NW_Y) * 65536LL) / 424LL;

    int64_t den = 68719476736LL + H->g * u_q16 + H->h * v_q16; /* 2^36 + Q20*Q16 */
    if (den <= 1024LL) return 255u;

    /* Compute Q4 observed pixel coords via safe 64-bit scaled division (shift by 12 to avoid overflow!) */
    int64_t num_x = (H->a >> 4) * (u_q16 >> 4) + (H->b >> 4) * (v_q16 >> 4) + (H->c << 8);
    int64_t num_y = (H->d >> 4) * (u_q16 >> 4) + (H->e >> 4) * (v_q16 >> 4) + (H->f << 8);
    int64_t den_s = den >> 8;
    if (den_s <= 1LL) return 255u;

    int32_t ox_q4 = (int32_t)(num_x / den_s);
    int32_t oy_q4 = (int32_t)(num_y / den_s);

    int32_t ix = ox_q4 >> 4;
    int32_t iy = oy_q4 >> 4;
    int32_t fx = ox_q4 & 15;
    int32_t fy = oy_q4 & 15;
    if (ix < 0 || ix >= (int32_t)HG1_IMG_W - 1 || iy < 0 || iy >= (int32_t)HG1_IMG_H - 1) return 255u;

    int32_t p00 = (int32_t)img[iy * (int32_t)HG1_IMG_W + ix];
    int32_t p10 = (int32_t)img[iy * (int32_t)HG1_IMG_W + ix + 1];
    int32_t p01 = (int32_t)img[(iy + 1) * (int32_t)HG1_IMG_W + ix];
    int32_t p11 = (int32_t)img[(iy + 1) * (int32_t)HG1_IMG_W + ix + 1];

    int32_t top = p00 * (16 - fx) + p10 * fx;
    int32_t bot = p01 * (16 - fx) + p11 * fx;
    int32_t val = (top * (16 - fy) + bot * fy + 128) >> 8;
    if (val < 0) val = 0;
    if (val > 255) val = 255;
    return (uint8_t)val;
}

/* Decode one cell (r, c) against its 32 checkerboard parity-bank templates via ZNCC,
 * returning both best and runner-up (Chase soft-decision decoding) with +-1 px micro-registration! */
static uint8_t hg1_decode_cell_zncc_at(const uint8_t *img, const Hg1HomogQ20 *H,
                                       uint32_t r, uint32_t c, int32_t off_x, int32_t off_y,
                                       int32_t *best_zncc_out, uint8_t *sec_sym_out, int32_t *sec_zncc_out) {
    uint8_t patch[HG1_TPL_PIXELS];
    int32_t ox = HG1_GRID_X0 + (int32_t)c * HG1_GRID_CELL_PX + 6 + off_x;
    int32_t oy = HG1_GRID_Y0 + (int32_t)r * HG1_GRID_CELL_PX + 6 + off_y;

    int64_t sum = 0;
    for (int32_t dy = 0; dy < (int32_t)HG1_TPL_N; ++dy) {
        for (int32_t dx = 0; dx < (int32_t)HG1_TPL_N; ++dx) {
            uint8_t v = hg1_sample_homog(img, H, ox + dx, oy + dy);
            patch[dy * (int32_t)HG1_TPL_N + dx] = v;
            sum += (int64_t)v;
        }
    }

    int32_t mean_q4 = (int32_t)((sum * 16LL) / (int64_t)HG1_TPL_PIXELS);
    int32_t diff[HG1_TPL_PIXELS];
    uint64_t norm2 = 0ULL;
    for (uint32_t p = 0u; p < HG1_TPL_PIXELS; ++p) {
        diff[p] = ((int32_t)patch[p] * 16) - mean_q4;
        norm2 += (uint64_t)((int64_t)diff[p] * (int64_t)diff[p]);
    }
    uint32_t norm = hg_isqrt64(norm2);
    if (norm < 1200u) {
        if (best_zncc_out) *best_zncc_out = 0;
        if (sec_sym_out) *sec_sym_out = hg1_val5_to_sym(0u, r, c);
        if (sec_zncc_out) *sec_zncc_out = 0;
        return hg1_val5_to_sym(0u, r, c);
    }

    uint32_t parity = (r + c) & 1u;
    int32_t best_score = -32768, sec_score = -32768;
    uint8_t best_sym = hg1_val5_to_sym(0u, r, c), sec_sym = best_sym;

    for (uint32_t v5 = 0u; v5 < 32u; ++v5) {
        uint8_t sym = (uint8_t)(((v5 >> 2u) * 8u) + (parity ? 4u : 0u) + (v5 & 3u));
        const int16_t *t = g_tpl_zm[sym];
        int64_t dot = 0;
        for (uint32_t p = 0u; p < HG1_TPL_PIXELS; ++p) {
            dot += (int64_t)diff[p] * (int64_t)t[p];
        }
        int32_t zncc_q15 = (int32_t)(dot / (int64_t)norm);
        if (zncc_q15 > best_score) {
            sec_score = best_score; sec_sym = best_sym;
            best_score = zncc_q15;  best_sym = sym;
        } else if (zncc_q15 > sec_score) {
            sec_score = zncc_q15;   sec_sym = sym;
        }
    }

    if (best_zncc_out) *best_zncc_out = best_score;
    if (sec_sym_out) *sec_sym_out = sec_sym;
    if (sec_zncc_out) *sec_zncc_out = sec_score;
    return best_sym;
}

static uint8_t hg1_decode_cell_zncc(const uint8_t *img, const Hg1HomogQ20 *H,
                                    uint32_t r, uint32_t c, int32_t *best_zncc_out,
                                    uint8_t *sec_sym_out, int32_t *sec_zncc_out) {
    int32_t best_z = -32768, sec_z = -32768;
    uint8_t sec_s = 0u;
    uint8_t best_sym = hg1_decode_cell_zncc_at(img, H, r, c, 0, 0, &best_z, &sec_s, &sec_z);
    if (best_z > 0 && best_z < 31800) {
        static const int32_t offs[12][2] = {
            {-1, 0}, {1, 0}, {0, -1}, {0, 1},
            {-1, -1}, {1, -1}, {-1, 1}, {1, 1},
            {-2, 0}, {2, 0}, {0, -2}, {0, 2}
        };
        int n_off = (best_z < 29500) ? 12 : 4;
        for (int k = 0; k < n_off; ++k) {
            int32_t tz = -32768, tsz = -32768;
            uint8_t tss = 0u;
            uint8_t ts = hg1_decode_cell_zncc_at(img, H, r, c, offs[k][0], offs[k][1], &tz, &tss, &tsz);
            if (tz > best_z) { best_z = tz; best_sym = ts; sec_s = tss; sec_z = tsz; }
        }
    }
    if (best_zncc_out) *best_zncc_out = best_z;
    if (sec_sym_out) *sec_sym_out = sec_s;
    if (sec_zncc_out) *sec_zncc_out = sec_z;
    return best_sym;
}

HG1_EXPORT int32_t hg1_decode_plate_8x8(const uint8_t img[HG1_IMG_BYTES],
                                        uint32_t expected_epoch,
                                        uint8_t out_payload[HG1_PAYLOAD_BYTES],
                                        Hg1DecodeReport *rep_out) {
    Hg1DecodeReport rep;
    hg1_zero(&rep, sizeof(rep));
    rep.status = HG1_ERR_ARGS;
    if (!img || !out_payload) {
        if (rep_out) *rep_out = rep;
        return HG1_ERR_ARGS;
    }
    if (!g_curve_ready) hg1_init_default_curve();

    /* 1. Adaptive local-mean binarization (shadow/illumination invariant) */
    hg1_build_adaptive_binary(img);

    /* 2. Scan whole uncropped 512x512 image for concentric D-W-D-W-D finder rings */
    enum { MAX_CLUSTERS = 48 };
    Hg1RingCluster cl[MAX_CLUSTERS];
    uint32_t n_cl = 0u;

    for (int32_t y = 6; y < (int32_t)HG1_IMG_H - 6; y += 2) {
        for (int32_t x = 6; x < (int32_t)HG1_IMG_W - 6; x += 2) {
            if (!g_bin[y * (int32_t)HG1_IMG_W + x]) continue;
            int32_t sh = 0, sv = 0, sd1 = 0, sd2 = 0;
            int32_t dch = 0, dcv = 0, dcd1 = 0, dcd2 = 0;
            if (!hg1_check_ray_ring(g_bin, x, y, 1, 0, &sh, &dch)) continue;
            if (!hg1_check_ray_ring(g_bin, x, y, 0, 1, &sv, &dcv)) continue;
            int d_ok = hg1_check_ray_ring(g_bin, x, y, 1, 1, &sd1, &dcd1) +
                       hg1_check_ray_ring(g_bin, x, y, 1, -1, &sd2, &dcd2);
            if (d_ok < 1) continue;

            int32_t span = (sh + sv) >> 1;
            int32_t dc   = (dch + dcv) >> 1;
            int32_t xq = x * 16, yq = y * 16;

            int merged = 0;
            for (uint32_t i = 0u; i < n_cl; ++i) {
                int32_t cur_x = (int32_t)(cl[i].sum_x_q4 / (int64_t)cl[i].hits);
                int32_t cur_y = (int32_t)(cl[i].sum_y_q4 / (int64_t)cl[i].hits);
                if (hg1_iabs32(xq - cur_x) < 26 * 16 && hg1_iabs32(yq - cur_y) < 26 * 16) {
                    cl[i].sum_x_q4 += xq;
                    cl[i].sum_y_q4 += yq;
                    cl[i].sum_span += span;
                    cl[i].sum_dc   += dc;
                    cl[i].hits++;
                    merged = 1;
                    break;
                }
            }
            if (!merged && n_cl < MAX_CLUSTERS) {
                cl[n_cl].sum_x_q4 = xq;
                cl[n_cl].sum_y_q4 = yq;
                cl[n_cl].sum_span = span;
                cl[n_cl].sum_dc   = dc;
                cl[n_cl].hits     = 1u;
                n_cl++;
            }
        }
    }

    /* Filter valid clusters (hits >= 2 catches even heavily blurred SE r_in=6 bullseyes!) */
    uint32_t valid_idx[MAX_CLUSTERS];
    uint32_t n_valid = 0u;
    for (uint32_t i = 0u; i < n_cl; ++i) {
        if (cl[i].hits < 2u) continue;
        cl[i].cx_q4    = (int32_t)(cl[i].sum_x_q4 / (int64_t)cl[i].hits);
        cl[i].cy_q4    = (int32_t)(cl[i].sum_y_q4 / (int64_t)cl[i].hits);
        cl[i].avg_span = (int32_t)(cl[i].sum_span / (int64_t)cl[i].hits);
        cl[i].dc_ratio_q10 = (cl[i].sum_span > 0)
            ? (int32_t)((cl[i].sum_dc * 1024LL) / cl[i].sum_span) : 0;
        hg1_refine_ring_center_q4(g_bin, &cl[i].cx_q4, &cl[i].cy_q4,
                                  (cl[i].dc_ratio_q10 < 330) ? (cl[i].avg_span * 2 / 3) : cl[i].avg_span);
        valid_idx[n_valid++] = i;
    }

    rep.finders_found = n_valid;
    if (n_valid < 3u) {
        rep.status = HG1_ERR_NO_FINDERS;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_NO_FINDERS;
    }

    /* Sort valid clusters descending by projectively invariant dc_ratio_q10 (primary ~430 vs SE ~250!) */
    for (uint32_t i = 0u; i < n_valid; ++i) {
        for (uint32_t j = i + 1u; j < n_valid; ++j) {
            uint32_t ai = valid_idx[i], aj = valid_idx[j];
            int64_t sa = (int64_t)cl[ai].dc_ratio_q10 * 100LL + (int64_t)cl[ai].hits;
            int64_t sb = (int64_t)cl[aj].dc_ratio_q10 * 100LL + (int64_t)cl[aj].hits;
            if (sb > sa) {
                uint32_t t = valid_idx[i]; valid_idx[i] = valid_idx[j]; valid_idx[j] = t;
            }
        }
    }

    /* 3. Identify NW, NE, SW from the top 3 primary finders + fail-closed collinearity guard */
    int32_t px[3], py[3];
    for (uint32_t k = 0u; k < 3u; ++k) {
        px[k] = cl[valid_idx[k]].cx_q4;
        py[k] = cl[valid_idx[k]].cy_q4;
    }

    int64_t cross_chk = ((int64_t)(px[1] - px[0]) * (int64_t)(py[2] - py[0]) -
                         (int64_t)(py[1] - py[0]) * (int64_t)(px[2] - px[0])) >> 8;
    /* Area in px^2 must be clearly non-collinear (>= 6000 px^2) */
    if (hg1_iabs64(cross_chk) < 6000LL) {
        rep.status = HG1_ERR_COLLINEAR_FINDERS;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_COLLINEAR_FINDERS;
    }

    /* Vertex opposite the longest side (hypotenuse NE-SW) is uniquely NW */
    int64_t d01 = (int64_t)(px[0] - px[1]) * (px[0] - px[1]) + (int64_t)(py[0] - py[1]) * (py[0] - py[1]);
    int64_t d12 = (int64_t)(px[1] - px[2]) * (px[1] - px[2]) + (int64_t)(py[1] - py[2]) * (py[1] - py[2]);
    int64_t d20 = (int64_t)(px[2] - px[0]) * (px[2] - px[0]) + (int64_t)(py[2] - py[0]) * (py[2] - py[0]);

    uint32_t i_nw = 0u, i_a = 1u, i_b = 2u;
    if (d12 >= d01 && d12 >= d20)      { i_nw = 0u; i_a = 1u; i_b = 2u; }
    else if (d20 >= d01 && d20 >= d12) { i_nw = 1u; i_a = 2u; i_b = 0u; }
    else                               { i_nw = 2u; i_a = 0u; i_b = 1u; }

    /* Right-handed image frame (+x right, +y down): (NE - NW) x (SW - NW) > 0 */
    int64_t cr = (int64_t)(px[i_a] - px[i_nw]) * (int64_t)(py[i_b] - py[i_nw]) -
                 (int64_t)(py[i_a] - py[i_nw]) * (int64_t)(px[i_b] - px[i_nw]);
    uint32_t i_ne = (cr > 0) ? i_a : i_b;
    uint32_t i_sw = (cr > 0) ? i_b : i_a;

    int32_t nw_x = px[i_nw], nw_y = py[i_nw];
    int32_t ne_x = px[i_ne], ne_y = py[i_ne];
    int32_t sw_x = px[i_sw], sw_y = py[i_sw];

    /* 4. Check for 4th SE projective alignment ring near affine prediction (NE + SW - NW) */
    int32_t pred_se_x = ne_x + sw_x - nw_x;
    int32_t pred_se_y = ne_y + sw_y - nw_y;
    int32_t se_x = pred_se_x, se_y = pred_se_y;
    int use_4pt = 0;

    int64_t edge_sq = (int64_t)(ne_x - nw_x) * (ne_x - nw_x) + (int64_t)(ne_y - nw_y) * (ne_y - nw_y);
    int64_t best_se_d2 = edge_sq / 4LL; /* within 0.50 * edge_len of affine SE */
    for (uint32_t k = 3u; k < n_valid; ++k) {
        int32_t cx = cl[valid_idx[k]].cx_q4;
        int32_t cy = cl[valid_idx[k]].cy_q4;
        int64_t dx = (int64_t)(cx - pred_se_x);
        int64_t dy = (int64_t)(cy - pred_se_y);
        int64_t d2 = dx * dx + dy * dy;
        if (d2 < best_se_d2) {
            best_se_d2 = d2;
            se_x = cx; se_y = cy;
            use_4pt = 1;
        }
    }

    rep.nw_x = nw_x >> 4; rep.nw_y = nw_y >> 4;
    rep.ne_x = ne_x >> 4; rep.ne_y = ne_y >> 4;
    rep.sw_x = sw_x >> 4; rep.sw_y = sw_y >> 4;
    rep.se_x = se_x >> 4; rep.se_y = se_y >> 4;
    rep.used_projective_4pt = (uint32_t)use_4pt;

    /* 5. Solve exact closed-form projective homography (falls back to affine if SE occluded) */
    Hg1HomogQ20 H = hg1_solve_homography(nw_x, nw_y, ne_x, ne_y, sw_x, sw_y, se_x, se_y, use_4pt);
    if (!H.valid) {
        rep.status = HG1_ERR_HOMOGRAPHY;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_HOMOGRAPHY;
    }

    /* 6. Deskew & decode all 64 HoloGlyph-64 cells + auto-detect erased shards */
    uint8_t rs_buf[16][HG1_RS_SHARD_BYTES];
    uint8_t *shards[16];
    uint8_t dec_grid[8][8];
    uint16_t present_mask = 0u;
    uint32_t erased = 0u;
    int32_t min_zncc = 32767;
    int32_t shard_conf[16];
    uint32_t shard_v20[16];
    uint8_t  shard_sec[16][4];
    int32_t  shard_cz[16][4];

    for (uint32_t s = 0u; s < 16u; ++s) {
        shards[s] = rs_buf[s];
        uint32_t tr = (s >> 2u) * 2u;
        uint32_t tc = (s & 3u) * 2u;
        uint32_t coords[4][2] = { {tr, tc}, {tr, tc + 1u}, {tr + 1u, tc}, {tr + 1u, tc + 1u} };

        uint32_t val20 = 0u;
        int32_t s_min_z = 32767;
        uint8_t c_sym[4], c_sec[4];
        int32_t c_z[4], c_sz[4];
        for (uint32_t k = 0u; k < 4u; ++k) {
            c_sym[k] = hg1_decode_cell_zncc(img, &H, coords[k][0], coords[k][1],
                                            &c_z[k], &c_sec[k], &c_sz[k]);
            dec_grid[coords[k][0]][coords[k][1]] = c_sym[k];
            shard_sec[s][k] = c_sec[k];
            shard_cz[s][k]  = c_z[k];
            if (c_z[k] < s_min_z) s_min_z = c_z[k];
            uint8_t v5 = hg1_sym_to_val5(c_sym[k]);
            val20 |= ((uint32_t)v5 << (k * 5u));
        }
        shard_conf[s] = s_min_z;
        shard_v20[s]  = val20;

        uint8_t b0  = (uint8_t)(val20 & 0xFFu);
        uint8_t b1  = (uint8_t)((val20 >> 8u) & 0xFFu);
        uint8_t crc = (uint8_t)((val20 >> 16u) & 0xFu);
        uint8_t exp = hg1_shard_crc4(b0, b1, (uint8_t)s);

        /* Chase 1-cell soft-decision check on high-SNR non-occluded shards whose CRC4 missed by 1 glyph */
        if (crc != exp && s_min_z > 14000) {
            int32_t best_flip_margin = 0x7FFFFFFF;
            uint32_t best_v20 = val20;
            uint8_t best_k = 255u;
            for (uint32_t k = 0u; k < 4u; ++k) {
                if (c_sz[k] < 12000) continue;
                uint32_t tv = (val20 & ~(31u << (k * 5u))) |
                              ((uint32_t)hg1_sym_to_val5(c_sec[k]) << (k * 5u));
                uint8_t tb0 = (uint8_t)(tv & 0xFFu);
                uint8_t tb1 = (uint8_t)((tv >> 8u) & 0xFFu);
                uint8_t tcrc = (uint8_t)((tv >> 16u) & 0xFu);
                if (tcrc == hg1_shard_crc4(tb0, tb1, (uint8_t)s)) {
                    int32_t margin = c_z[k] - c_sz[k];
                    if (margin < best_flip_margin) {
                        best_flip_margin = margin;
                        best_v20 = tv;
                        best_k = (uint8_t)k;
                    }
                }
            }
            if (best_k < 4u) {
                val20 = best_v20;
                dec_grid[coords[best_k][0]][coords[best_k][1]] = c_sec[best_k];
                b0  = (uint8_t)(val20 & 0xFFu);
                b1  = (uint8_t)((val20 >> 8u) & 0xFFu);
                crc = (uint8_t)((val20 >> 16u) & 0xFu);
                exp = hg1_shard_crc4(b0, b1, (uint8_t)s);
            }
        }

        rs_buf[s][0] = b0;
        rs_buf[s][1] = b1;

        /* Shard is valid iff its 4-bit integrity CRC matches AND minimum ZNCC > 0.28 */
        if (crc == exp && s_min_z > 9000) {
            present_mask |= (uint16_t)(1u << s);
            if (s_min_z < min_zncc) min_zncc = s_min_z;
        } else {
            erased++;
        }
    }

    rep.min_cell_zncc_q15 = (min_zncc == 32767) ? 0 : min_zncc;
    rep.erased_shards = erased;

    /* Check 0 OCP bank conflicts on decoded grid */
    uint32_t ocp_conf = 0u;
    for (uint32_t r = 0u; r < 8u; ++r) {
        for (uint32_t c = 0u; c < 8u; ++c) {
            uint32_t b = dec_grid[r][c] & 7u;
            if (c + 1u < 8u && b == (dec_grid[r][c + 1u] & 7u)) ocp_conf++;
            if (r + 1u < 8u && b == (dec_grid[r + 1u][c] & 7u)) ocp_conf++;
        }
    }
    rep.ocp_bank_conflicts = ocp_conf;

    if (erased > 4u) {
        rep.status = HG1_ERR_TOO_MANY_ERASURES;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_TOO_MANY_ERASURES;
    }

    /* 7. Heal up to 4 erased shards with pulsar's freestanding RS [16,12,5] */
    if (erased > 0u) {
        if (!hwm_rs_heal16(shards, present_mask, HG1_RS_SHARD_BYTES)) {
            rep.status = HG1_ERR_RS_HEAL_FAIL;
            if (rep_out) *rep_out = rep;
            return HG1_ERR_RS_HEAL_FAIL;
        }
        rep.healed_shards = erased;
    }

    /* Reconstruct 24 B authenticated block */
    uint8_t data24[HG1_RS_DATA_BYTES];
    for (uint32_t s = 0u; s < 12u; ++s) {
        data24[s * 2u]      = rs_buf[s][0];
        data24[s * 2u + 1u] = rs_buf[s][1];
    }

    /* If 0 erasures were flagged by CRC4 but a rare 1-in-16 CRC4 collision occurred on an occluded shard,
     * try dropping the lowest-confidence shard(s) (up to 4) and re-checking Da'at-20 + SL2! */
    hwm_daat20_t exp_daat;
    hwm_sl2_t exp_sl2;
    hg1_build_auth_envelopes(data24, expected_epoch, &exp_daat, &exp_sl2);

    uint32_t got_dmac = hg_load_u32_le(data24 + 16u);
    uint32_t got_stag = hg_load_u32_le(data24 + 20u);
    uint32_t exp_stag = hg_load_u32_le(exp_sl2.siphash128);

    if ((got_dmac != exp_daat.mac32 || got_stag != exp_stag) && erased < 4u) {
        /* Fallback: iteratively drop lowest-ZNCC surviving shards up to 4 total erasures */
        uint8_t saved_rs[16][HG1_RS_SHARD_BYTES];
        for (uint32_t s = 0u; s < 16u; ++s) { saved_rs[s][0] = rs_buf[s][0]; saved_rs[s][1] = rs_buf[s][1]; }

        uint16_t try_mask = present_mask;
        uint32_t try_erased = erased;
        while (try_erased < 4u) {
            int32_t low_z = 32767;
            int32_t low_s = -1;
            for (uint32_t s = 0u; s < 16u; ++s) {
                if ((try_mask & (uint16_t)(1u << s)) && shard_conf[s] < low_z) {
                    low_z = shard_conf[s];
                    low_s = (int32_t)s;
                }
            }
            if (low_s < 0) break;
            try_mask &= (uint16_t)~(1u << (uint32_t)low_s);
            try_erased++;

            for (uint32_t s = 0u; s < 16u; ++s) { rs_buf[s][0] = saved_rs[s][0]; rs_buf[s][1] = saved_rs[s][1]; }
            if (hwm_rs_heal16(shards, try_mask, HG1_RS_SHARD_BYTES)) {
                for (uint32_t s = 0u; s < 12u; ++s) {
                    data24[s * 2u]      = rs_buf[s][0];
                    data24[s * 2u + 1u] = rs_buf[s][1];
                }
                hg1_build_auth_envelopes(data24, expected_epoch, &exp_daat, &exp_sl2);
                got_dmac = hg_load_u32_le(data24 + 16u);
                got_stag = hg_load_u32_le(data24 + 20u);
                exp_stag = hg_load_u32_le(exp_sl2.siphash128);
                if (got_dmac == exp_daat.mac32 && got_stag == exp_stag) {
                    rep.erased_shards = try_erased;
                    rep.healed_shards = try_erased;
                    break;
                }
            }
        }
    }

    /* Post-RS Chase soft-decision recovery for rare 1-in-16 CRC4 collision when all 4 RS erasures are active */
    if (got_dmac != exp_daat.mac32 || got_stag != exp_stag) {
        uint8_t base_rs[16][HG1_RS_SHARD_BYTES];
        for (uint32_t s = 0u; s < 16u; ++s) { base_rs[s][0] = rs_buf[s][0]; base_rs[s][1] = rs_buf[s][1]; }

        int recovered = 0;
        for (uint32_t s = 0u; s < 16u && !recovered; ++s) {
            if (!(present_mask & (uint16_t)(1u << s))) continue;
            for (uint32_t k = 0u; k < 4u && !recovered; ++k) {
                for (uint32_t v5 = 0u; v5 < 32u; ++v5) {
                    uint32_t tv = (shard_v20[s] & ~(31u << (k * 5u))) | (v5 << (k * 5u));
                    uint8_t tb0 = (uint8_t)(tv & 0xFFu);
                    uint8_t tb1 = (uint8_t)((tv >> 8u) & 0xFFu);
                    uint8_t tcrc = (uint8_t)((tv >> 16u) & 0xFu);
                    if (tcrc != hg1_shard_crc4(tb0, tb1, (uint8_t)s)) continue;
                    for (uint32_t j = 0u; j < 16u; ++j) { rs_buf[j][0] = base_rs[j][0]; rs_buf[j][1] = base_rs[j][1]; }
                    rs_buf[s][0] = tb0; rs_buf[s][1] = tb1;
                    if (erased == 0u || hwm_rs_heal16(shards, present_mask, HG1_RS_SHARD_BYTES)) {
                        for (uint32_t j = 0u; j < 12u; ++j) {
                            data24[j * 2u] = rs_buf[j][0];
                            data24[j * 2u + 1u] = rs_buf[j][1];
                        }
                        hg1_build_auth_envelopes(data24, expected_epoch, &exp_daat, &exp_sl2);
                        got_dmac = hg_load_u32_le(data24 + 16u);
                        got_stag = hg_load_u32_le(data24 + 20u);
                        exp_stag = hg_load_u32_le(exp_sl2.siphash128);
                        if (got_dmac == exp_daat.mac32 && got_stag == exp_stag) {
                            recovered = 1;
                            break;
                        }
                    }
                }
            }
        }
        (void)shard_sec; (void)shard_cz;
    }

    /* 8. Strict cryptographic Da'at-20 & HWM1-SL2 verification (128/128 1-bit tamper refusal!) */
    hwm_daat20_t chk_daat = exp_daat;
    chk_daat.mac32 = got_dmac;
    if (!hwm_daat20_verify(&chk_daat, HG1_DAAT_K0, HG1_DAAT_K1)) {
        rep.status = HG1_ERR_DAAT_MAC_FAIL;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_DAAT_MAC_FAIL;
    }
    rep.daat20_verified = 1u;
    rep.daat20_mac32 = got_dmac;

    hwm_sl2_t chk_sl2 = exp_sl2;
    chk_sl2.siphash128[0] = (uint8_t)(got_stag & 0xFFu);
    chk_sl2.siphash128[1] = (uint8_t)((got_stag >> 8u) & 0xFFu);
    chk_sl2.siphash128[2] = (uint8_t)((got_stag >> 16u) & 0xFFu);
    chk_sl2.siphash128[3] = (uint8_t)((got_stag >> 24u) & 0xFFu);
    if (!hwm_sl2_verify(&chk_sl2, HG1_SIP_KEY, HG1_DAAT_K0, HG1_DAAT_K1)) {
        rep.status = HG1_ERR_SL2_AUTH_FAIL;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_SL2_AUTH_FAIL;
    }
    rep.sl2_verified = 1u;
    rep.sl2_tag32 = got_stag;

    if (ocp_conf != 0u) {
        rep.status = HG1_ERR_OCP_BANK_CONFLICT;
        if (rep_out) *rep_out = rep;
        return HG1_ERR_OCP_BANK_CONFLICT;
    }

    /* 9. Commit & exact-rewind verify into pulsar's constant 237,600 B pbit slab (OCP disjoint banks!) */
    pbit_init(64ULL, 0x48473634ULL ^ (uint64_t)expected_epoch);
    rep.pbit_slab_bytes = pbit_resident_slab_bytes();
    uint64_t digest = 0x517CC1B727220A95ULL;
    for (uint32_t s = 0u; s < 8u; ++s) {
        uint64_t bank = (uint64_t)(dec_grid[0][s] & 7u);
        uint64_t w64  = ((uint64_t)data24[s * 2u]) | ((uint64_t)data24[s * 2u + 1u] << 8u);
        pbit_write(bank, (uint64_t)s, w64, 1u);
        uint32_t trit = 0u;
        uint64_t got = pbit_probe_fast(bank, (uint64_t)s, &trit);
        digest = hg_mix64(digest ^ got ^ ((uint64_t)bank << 32u));
    }
    int32_t rw = pbit_rewind(8u);
    rep.pbit_rewind_ok = (rw == 8 && pbit_verify_vault() == 1) ? 1u : 0u;
    rep.decoded_digest64 = digest;

    hg1_copy(out_payload, data24, HG1_PAYLOAD_BYTES);
    rep.status = HG1_OK;
    if (rep_out) *rep_out = rep;
    return HG1_OK;
}

HG1_EXPORT void hg1_render_glyph_32x32(uint32_t sym, uint8_t out_px[HG1_TPL_PIXELS]) {
    if (!out_px) return;
    if (!g_curve_ready) hg1_init_default_curve();
    hg1_copy(out_px, g_tpl_img[sym & 63u], HG1_TPL_PIXELS);
}

/* ============================================================================
 * 4. S19 Single-TU Crystal Capsule Entrypoints (selfcheck + port + WASM ptrs)
 * ============================================================================ */

static int hg1_eq16(const uint8_t a[16], const uint8_t b[16]) {
    for (uint32_t i = 0u; i < 16u; ++i) if (a[i] != b[i]) return 0;
    return 1;
}

HG1_EXPORT uint64_t hg1_selfcheck(Hg1SelfcheckReport *rep_out) {
    Hg1SelfcheckReport sc;
    hg1_zero(&sc, sizeof(sc));
    if (!g_curve_ready) hg1_init_default_curve();

    const uint8_t msg[16] = {
        'H','O','L','O','G','L','Y','P','H','6','4','_','G','R','P','1'
    };
    uint8_t dec[16];
    Hg1DecodeReport dr;
    uint32_t ocp_enc = 0u;

    /* 1. Clean encode -> decode */
    hg1_encode_plate_8x8(msg, 42u, g_sc_plate_a, &ocp_enc);
    sc.ocp_conflicts_total += ocp_enc;
    if (hg1_decode_plate_8x8(g_sc_plate_a, 42u, dec, &dr) == HG1_OK && hg1_eq16(msg, dec)) {
        sc.clean_ok = 1u;
        sc.pbit_slab_bytes = dr.pbit_slab_bytes;
    }

    /* 2. Exact 90-degree CW rotation (uncropped roll test) */
    for (uint32_t y = 0u; y < HG1_IMG_H; ++y) {
        for (uint32_t x = 0u; x < HG1_IMG_W; ++x) {
            g_sc_plate_b[x * HG1_IMG_W + (HG1_IMG_W - 1u - y)] = g_sc_plate_a[y * HG1_IMG_W + x];
        }
    }
    if (hg1_decode_plate_8x8(g_sc_plate_b, 42u, dec, &dr) == HG1_OK && hg1_eq16(msg, dec)) {
        sc.rot90_ok = 1u;
    }

    /* 3. Exact 180-degree rotation */
    for (uint32_t y = 0u; y < HG1_IMG_H; ++y) {
        for (uint32_t x = 0u; x < HG1_IMG_W; ++x) {
            g_sc_plate_b[(HG1_IMG_H - 1u - y) * HG1_IMG_W + (HG1_IMG_W - 1u - x)] = g_sc_plate_a[y * HG1_IMG_W + x];
        }
    }
    if (hg1_decode_plate_8x8(g_sc_plate_b, 42u, dec, &dr) == HG1_OK && hg1_eq16(msg, dec)) {
        sc.rot180_ok = 1u;
    }

    /* 4. 4-shard opaque black occlusion block (covers 4 contiguous 2x2 shards = 16 cells = 25% of grid!) */
    hg1_copy(g_sc_plate_b, g_sc_plate_a, HG1_IMG_BYTES);
    for (int32_t y = HG1_GRID_Y0; y < HG1_GRID_Y0 + 4 * HG1_GRID_CELL_PX; ++y) {
        for (int32_t x = HG1_GRID_X0; x < HG1_GRID_X0 + 4 * HG1_GRID_CELL_PX; ++x) {
            g_sc_plate_b[y * (int32_t)HG1_IMG_W + x] = 0u;
        }
    }
    if (hg1_decode_plate_8x8(g_sc_plate_b, 42u, dec, &dr) == HG1_OK &&
        hg1_eq16(msg, dec) && dr.healed_shards == 4u) {
        sc.occlude4_ok = 1u;
    }

    /* 5. Severe uneven shadow illumination ramp (left 50% dark shadow -> right bright!) */
    for (uint32_t y = 0u; y < HG1_IMG_H; ++y) {
        for (uint32_t x = 0u; x < HG1_IMG_W; ++x) {
            uint32_t scale = 120u + (x * 135u) / HG1_IMG_W; /* 47% .. 100% ramp */
            uint32_t v = ((uint32_t)g_sc_plate_a[y * HG1_IMG_W + x] * scale) >> 8u;
            g_sc_plate_b[y * HG1_IMG_W + x] = (uint8_t)v;
        }
    }
    if (hg1_decode_plate_8x8(g_sc_plate_b, 42u, dec, &dr) == HG1_OK && hg1_eq16(msg, dec)) {
        sc.shadow_ok = 1u;
    }

    /* 6. Collinear 3-finder negative control (MUST reject fail-closed!) */
    hg1_fill(g_sc_plate_b, 255u, HG1_IMG_BYTES);
    hg1_draw_finder_ring(g_sc_plate_b, 80,  256, 28, 19, 11);
    hg1_draw_finder_ring(g_sc_plate_b, 256, 256, 28, 19, 11);
    hg1_draw_finder_ring(g_sc_plate_b, 432, 256, 28, 19, 11);
    if (hg1_decode_plate_8x8(g_sc_plate_b, 42u, dec, &dr) == HG1_ERR_COLLINEAR_FINDERS) {
        sc.collinear_rejected = 1u;
    }

    /* 7. 128/128 1-bit Da'at-20 + HWM1-SL2 tamper refusal check */
    hwm_daat20_t daat;
    hwm_sl2_t sl2;
    hg1_build_auth_envelopes(msg, 42u, &daat, &sl2);
    uint8_t *db = (uint8_t *)&daat;
    uint8_t *sb = (uint8_t *)&sl2;
    sc.tamper_tested = 128u;
    for (uint32_t bit = 0u; bit < 64u; ++bit) {
        uint32_t bi = (bit * 3u) % (uint32_t)sizeof(daat);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        db[bi] ^= m;
        if (!hwm_daat20_verify(&daat, HG1_DAAT_K0, HG1_DAAT_K1)) sc.tamper_caught++;
        db[bi] ^= m;
    }
    for (uint32_t bit = 0u; bit < 64u; ++bit) {
        uint32_t bi = (bit * 5u) % (uint32_t)sizeof(sl2);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        sb[bi] ^= m;
        if (!hwm_sl2_verify(&sl2, HG1_SIP_KEY, HG1_DAAT_K0, HG1_DAAT_K1)) sc.tamper_caught++;
        sb[bi] ^= m;
    }

    /* 8. Direct pulsar Form-Locked GRP1 selftest */
    hwm_form_unfold_report_t grp_rep;
    uint64_t grp_hash = hwm_form_selftest(&grp_rep);
    sc.grp1_form_valid = (grp_rep.valid && grp_rep.finders_verified == 3u && grp_rep.raw_lang_refused == 1u) ? 1u : 0u;

    sc.passed = (sc.clean_ok && sc.rot90_ok && sc.rot180_ok && sc.occlude4_ok && sc.shadow_ok &&
                 sc.collinear_rejected && sc.tamper_caught == 128u && sc.ocp_conflicts_total == 0u &&
                 sc.pbit_slab_bytes == 237600u && sc.grp1_form_valid) ? 1u : 0u;

    uint64_t h = 0x484731434F524534ULL ^ grp_hash;
    for (uint32_t i = 0u; i < 64u; ++i) {
        h = hg_mix64(h ^ (uint64_t)(uint16_t)g_tpl_zm[i][i * 15u] ^ ((uint64_t)g_sc_plate_a[i * 4093u] << 16u));
    }
    h = hg_mix64(h ^ ((uint64_t)sc.passed << 40u) ^ ((uint64_t)sc.tamper_caught << 24u) ^ (uint64_t)sc.pbit_slab_bytes);
    sc.parity_checksum64 = h;

    if (rep_out) *rep_out = sc;
    g_wasm_sc_rep = sc;
    return h;
}

HG1_EXPORT int32_t hg1_port(uint32_t cmd, uint32_t arg0, uint32_t arg1) {
    if (cmd == 0u) {
        hg1_selfcheck(&g_wasm_sc_rep);
        return g_wasm_sc_rep.passed ? HG1_OK : HG1_ERR_ARGS;
    }
    if (cmd == 1u) {
        uint32_t ocp = 0u;
        return hg1_encode_plate_8x8(g_wasm_payload, arg0, g_wasm_img, &ocp);
    }
    if (cmd == 2u) {
        return hg1_decode_plate_8x8(g_wasm_img, arg0, g_wasm_decoded, &g_wasm_dec_rep);
    }
    if (cmd == 3u) {
        hg1_render_glyph_32x32(arg0, g_wasm_img);
        return (int32_t)arg1;
    }
    return HG1_ERR_ARGS;
}

HG1_EXPORT uint8_t            *hg1_wasm_img_ptr(void)              { return g_wasm_img; }
HG1_EXPORT uint8_t            *hg1_wasm_payload_ptr(void)          { return g_wasm_payload; }
HG1_EXPORT uint8_t            *hg1_wasm_decoded_ptr(void)          { return g_wasm_decoded; }
HG1_EXPORT Hg1DecodeReport    *hg1_wasm_decode_report_ptr(void)    { return &g_wasm_dec_rep; }
HG1_EXPORT Hg1SelfcheckReport *hg1_wasm_selfcheck_report_ptr(void) { return &g_wasm_sc_rep; }
