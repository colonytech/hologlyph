/*
 * hyperglyph_superqr_core.c
 * =========================
 * Freestanding ISO C11 + 0-import wasm32-simd128 Wave C "Super-QR" Codec:
 *   - 4D Spin(4) Gr(2,4) ~= S^2_+ x S^2_- HyperGlyph-256 (7-bit/cell checkerboard OCP)
 *     + nested HoloGlyph-64 (5-bit/cell checkerboard OCP) on ONE shared 64 B 4D curve!
 *   - Unified modes on canonical 512x512 canvas:
 *       SQR_MODE_8X8   : 16 B payload  (44 px/cell, long-range / extreme blur)
 *       SQR_MODE_16X16 : 148 B payload (22 px/cell, 16x4x4 RS shards, 156 B RS data)
 *       SQR_MODE_20X20 : 180 B payload (18 px/cell, 16x5x5 RS shards, 252 B RS data!)
 *   - 3 Primary Concentric Finders + Projectively Invariant SE Ring + 12-Dot Perimeter
 *     Curvature-Tracking Rail with Pure-Integer Coons-Patch Quadratic Spline Unwarping!
 *   - Directly wired to pulsar/src/highwayman_core.c & pulsar/src/pbit_core.c (237,600 B slab).
 *   - Zero libc, zero libm, zero OpenCV, zero hot malloc, zero float, zero FMA.
 */

#include "hyperglyph_superqr_core.h"

/* Freestanding memory & math helpers */
static void sqr_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0u; i < n; ++i) p[i] = 0u;
}
static void sqr_fill(uint8_t *dst, uint8_t val, size_t n) {
    for (size_t i = 0u; i < n; ++i) dst[i] = val;
}
static void sqr_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0u; i < n; ++i) d[i] = s[i];
}
static int32_t sqr_iabs32(int32_t x) { return x < 0 ? -x : x; }
static int64_t sqr_iabs64(int64_t x) { return x < 0 ? -x : x; }

static const uint8_t SQR_SIP_KEY[16] = {
    0x48u, 0x34u, 0x44u, 0x53u, 0x51u, 0x52u, 0x32u, 0x35u,
    0x36u, 0x47u, 0x52u, 0x50u, 0x31u, 0x56u, 0x30u, 0x35u
};
static const uint64_t SQR_DAAT_K0 = 0x4859504552474C59ULL;
static const uint64_t SQR_DAAT_K1 = 0x5355504552515235ULL;

/* Static BSS workspace (zero hot malloc, bit-exact native & 0-import wasm32) */
static Hyper4DCurve64     g_c4d;
static uint16_t           g_n2_patch = 0u;
static int                g_c4d_ready = 0;

/* 256 pre-rendered 16x16 zero-mean L2-normalized Q15 templates + raw uint8 glyphs */
static int16_t            g_tpl256_zm[256][SQR_TPL_PIXELS];
static uint8_t            g_tpl256_img[256][SQR_TPL_PIXELS];

/* Whole-plate scanner scratchpads */
static uint32_t           g_sqr_integ[(SQR_IMG_H + 1u) * (SQR_IMG_W + 1u)];
static uint8_t            g_sqr_bin[SQR_IMG_BYTES];

/* WASM linear-memory exchange buffers */
static uint8_t            g_wasm_img[SQR_IMG_BYTES];
static uint8_t            g_wasm_payload[SQR_MAX_PAYLOAD];
static uint8_t            g_wasm_decoded[SQR_MAX_PAYLOAD];
static SqrDecodeReport    g_wasm_dec_rep;
static SqrSelfcheckReport g_wasm_sc_rep;

/* Selfcheck scratch plates */
static uint8_t            g_sc_a[SQR_IMG_BYTES];
static uint8_t            g_sc_b[SQR_IMG_BYTES];

/* ============================================================================
 * 1. Pure-Integer 4D Clifford + Spin(4) Gr(2,4) 256-Template Synthesizer
 * ============================================================================ */

static void sqr_draw_disk(uint8_t *buf, int32_t w, int32_t h, int32_t cx, int32_t cy, int32_t rad, uint8_t col) {
    int32_t r2 = rad * rad;
    int32_t y0 = cy - rad; if (y0 < 0) y0 = 0;
    int32_t y1 = cy + rad; if (y1 >= h) y1 = h - 1;
    int32_t x0 = cx - rad; if (x0 < 0) x0 = 0;
    int32_t x1 = cx + rad; if (x1 >= w) x1 = w - 1;
    for (int32_t y = y0; y <= y1; ++y) {
        int32_t dy = y - cy;
        for (int32_t x = x0; x <= x1; ++x) {
            int32_t dx = x - cx;
            if (dx * dx + dy * dy <= r2) buf[y * w + x] = col;
        }
    }
}

static void sqr_draw_line_aa(uint8_t *buf, int32_t w, int32_t h,
                             int32_t x0_q4, int32_t y0_q4, int32_t x1_q4, int32_t y1_q4) {
    int32_t dx = x1_q4 - x0_q4;
    int32_t dy = y1_q4 - y0_q4;
    int32_t dist = sqr_iabs32(dx) > sqr_iabs32(dy) ? sqr_iabs32(dx) : sqr_iabs32(dy);
    int32_t steps = (dist >> 2) + 1;
    /* Uniform-contrast anti-aliased distance-field stroke (r = 1.15 px -> bold & blur-proof!) */
    for (int32_t s = 0; s <= steps; ++s) {
        int32_t xq = x0_q4 + (dx * s) / steps;
        int32_t yq = y0_q4 + (dy * s) / steps;
        int32_t ix = (xq + 8) >> 4;
        int32_t iy = (yq + 8) >> 4;
        for (int32_t py = iy - 1; py <= iy + 1; ++py) {
            if (py < 0 || py >= h) continue;
            int32_t dyq = (py * 16) - yq;
            for (int32_t px = ix - 1; px <= ix + 1; ++px) {
                if (px < 0 || px >= w) continue;
                int32_t dxq = (px * 16) - xq;
                int32_t d2 = dxq * dxq + dyq * dyq; /* Q8 distance^2; (1.0 px)^2 = 256, (1.35 px)^2 = 466 */
                if (d2 < 466) {
                    int32_t val = (d2 <= 144) ? 12 : (12 + ((d2 - 144) * 243) / 322);
                    if (val < (int32_t)buf[py * w + px]) buf[py * w + px] = (uint8_t)val;
                }
            }
        }
    }
}

/* Certified Wave C (v0.5.0) Jointly-Relaxed Prefix-Nested Q8 ⊂ Q16 ⊂ Q32 Spin(4) Table
 * + Chiral S^2_- Twist + RTX 3070 Tier-2 Exact All-Pairs N5-Polished 32 B 4D Master Curve */
static const int16_t SQR_TAMMES_Q32[32][4] = {
    { 24187, 0,  21787,  -3738}, { 22234, 0, -23693,   4237},
    { 22009, 0,  -4497,  23854}, { 24151, 0,   4241, -21735},
    { 10063, 0, -20450, -23541}, { 31597, 0,  -6769,  -5429},
    { 31215, 0,   6362,   7668}, {  8599, 0,  25288,  18980},
    { 19526, 0,  22934,  12902}, { 12217, 0, -16868,  25296},
    { 28337, 0, -11471,  11794}, { 20724, 0, -12117, -22302},
    { 25413, 0,   9867,  18180}, { 16424, 0,  19885, -20212},
    { 26315, 0, -17056,  -9502}, { 30356, 0,   6885, -10238},
    { 28269, 0,  -5305, -15698}, {  7149, 0,  20237, -24759},
    { 28693, 0,   -819,  15802}, {  3103, 0, -27840,  16999},
    { 21141, 0, -17849,  17554}, { 15492, 0,  28773,  -2407},
    { 32616, 0,   2654,  -1686}, { 13464, 0, -29624,   3850},
    { 26788, 0,  16992,   8207}, { 15730, 0,   1387, -28711},
    { 31984, 0,  -4624,   5418}, { 29938, 0,  13222,  -1599},
    { 18925, 0, -24141, -11521}, { 16389, 0,   9245,  26826},
    { 28972, 0, -15252,   1285}, { 24973, 0,  15199, -14799},
};

static const int32_t SQR_CHIRAL_TWIST_Q15[4] = { 29050, 7490, 12653, 3262 };

static const int8_t SQR_CHAMPION_W32[8][4] = {
    { -38,  -8,  50,  27 }, /* cos(t)  */
    {   4, -26, -45,  21 }, /* sin(t)  */
    {   0, -49,  33, -19 }, /* cos(2t) */
    {  54,  -2,  25,  49 }, /* sin(2t) */
    { -62,   5,  -2,  -5 }, /* cos(3t) */
    {   6, -14,  14,  14 }, /* sin(3t) */
    { -13,  24,  -4,  22 }, /* cos(4t) */
    {  30,  21,  13,  31 }, /* sin(4t) */
};

static void sqr_spin4_nested_frame_q15(uint32_t il, uint32_t ir, int32_t u[4], int32_t v[4]) {
    int32_t ql[4] = { SQR_TAMMES_Q32[il & 31u][0], SQR_TAMMES_Q32[il & 31u][1],
                      SQR_TAMMES_Q32[il & 31u][2], SQR_TAMMES_Q32[il & 31u][3] };
    int32_t qr_raw[4] = { SQR_TAMMES_Q32[ir & 31u][0], SQR_TAMMES_Q32[ir & 31u][1],
                          SQR_TAMMES_Q32[ir & 31u][2], SQR_TAMMES_Q32[ir & 31u][3] };
    int32_t qr[4];
    h4d_qmul_q15(qr_raw, SQR_CHIRAL_TWIST_Q15, qr);
    int32_t ql_c[4] = { ql[0], -ql[1], -ql[2], -ql[3] };
    int32_t iqr[4]  = { -qr[1], qr[0], -qr[3], qr[2] };
    h4d_qmul_q15(ql_c, qr, u);
    h4d_qmul_q15(ql_c, iqr, v);
}

static void sqr_build_templates_256(void) {
    enum { N_FINE = 64 };
    int32_t fx[N_FINE], fy[N_FINE], fz[N_FINE], fw[N_FINE];

    int64_t mx = 0, my = 0, mz = 0, mw = 0;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        uint32_t t1 = (i * 4u) & 255u;
        uint32_t t2 = (2u * t1) & 255u;
        uint32_t t3 = (3u * t1) & 255u;
        uint32_t t4 = (4u * t1) & 255u;
        int32_t b[8] = {
            hg_cos_q15(t1), hg_sin_q15(t1),
            hg_cos_q15(t2), hg_sin_q15(t2),
            hg_cos_q15(t3), hg_sin_q15(t3),
            hg_cos_q15(t4), hg_sin_q15(t4)
        };
        int32_t acc[4] = { 0, 0, 0, 0 };
        for (uint32_t k = 0u; k < 8u; ++k) {
            for (uint32_t ax = 0u; ax < 4u; ++ax) {
                acc[ax] += (b[k] * (int32_t)SQR_CHAMPION_W32[k][ax]) / 128;
            }
        }
        fx[i] = acc[0]; fy[i] = acc[1]; fz[i] = acc[2]; fw[i] = acc[3];
        mx += acc[0]; my += acc[1]; mz += acc[2]; mw += acc[3];
    }

    int32_t cx = (int32_t)(mx / N_FINE), cy = (int32_t)(my / N_FINE);
    int32_t cz = (int32_t)(mz / N_FINE), cw = (int32_t)(mw / N_FINE);
    uint64_t s2 = 0ULL;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        fx[i] -= cx; fy[i] -= cy; fz[i] -= cz; fw[i] -= cw;
        s2 += (uint64_t)((int64_t)fx[i] * fx[i] + (int64_t)fy[i] * fy[i] +
                         (int64_t)fz[i] * fz[i] + (int64_t)fw[i] * fw[i]);
    }
    uint32_t rms = hg_isqrt64(s2 / N_FINE);
    if (rms < 64u) rms = 64u;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        fx[i] = (int32_t)(((int64_t)fx[i] * 32768LL) / (int64_t)rms);
        fy[i] = (int32_t)(((int64_t)fy[i] * 32768LL) / (int64_t)rms);
        fz[i] = (int32_t)(((int64_t)fz[i] * 32768LL) / (int64_t)rms);
        fw[i] = (int32_t)(((int64_t)fw[i] * 32768LL) / (int64_t)rms);
    }

    /* Render all 256 HyperGlyph-256 symbols from prefix-nested [0..15]^2 Spin(4) Gr(2,4) lattice!
     * Note: sym in [0..7]x[0..7] is exact HoloGlyph-64; sym in [0..15]x[0..15] is HyperGlyph-256! */
    for (uint32_t sym = 0u; sym < 256u; ++sym) {
        uint32_t il = (sym >> 4u) & 15u;
        uint32_t ir = sym & 15u;
        int32_t u[4], v[4];
        sqr_spin4_nested_frame_q15(il, ir, u, v);

        int32_t px[N_FINE], py[N_FINE];
        int64_t sx = 0, sy = 0;
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            px[i] = (int32_t)(((int64_t)u[0] * fx[i] + (int64_t)u[1] * fy[i] +
                               (int64_t)u[2] * fz[i] + (int64_t)u[3] * fw[i]) / 32768LL);
            py[i] = (int32_t)(((int64_t)v[0] * fx[i] + (int64_t)v[1] * fy[i] +
                               (int64_t)v[2] * fz[i] + (int64_t)v[3] * fw[i]) / 32768LL);
            sx += px[i]; sy += py[i];
        }
        int32_t pmx = (int32_t)(sx / N_FINE), pmy = (int32_t)(sy / N_FINE);
        int32_t max_abs = 64;
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            px[i] -= pmx; py[i] -= pmy;
            int32_t ax = sqr_iabs32(px[i]), ay = sqr_iabs32(py[i]);
            if (ax > max_abs) max_abs = ax;
            if (ay > max_abs) max_abs = ay;
        }

        uint8_t *img = g_tpl256_img[sym];
        sqr_fill(img, 255u, SQR_TPL_PIXELS);

        /* Render uniform bold closed 4D->2D loop filling full 16x16 cell (radius 6.6 px in Q4 = 106) */
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            uint32_t j = (i + 1u) % N_FINE;
            int32_t x0 = 120 + (int32_t)(((int64_t)px[i] * 106LL) / (int64_t)max_abs);
            int32_t y0 = 120 + (int32_t)(((int64_t)py[i] * 106LL) / (int64_t)max_abs);
            int32_t x1 = 120 + (int32_t)(((int64_t)px[j] * 106LL) / (int64_t)max_abs);
            int32_t y1 = 120 + (int32_t)(((int64_t)py[j] * 106LL) / (int64_t)max_abs);
            sqr_draw_line_aa(img, (int32_t)SQR_TPL_N, (int32_t)SQR_TPL_N, x0, y0, x1, y1);
        }

        /* Matched 3x3 binomial optical-PSF pass for ZNCC template bank (boosts blur SNR!) */
        uint8_t psf[SQR_TPL_PIXELS];
        for (int32_t y = 0; y < (int32_t)SQR_TPL_N; ++y) {
            for (int32_t x = 0; x < (int32_t)SQR_TPL_N; ++x) {
                int32_t xm = x > 0 ? x - 1 : 0;
                int32_t xp = x + 1 < (int32_t)SQR_TPL_N ? x + 1 : (int32_t)SQR_TPL_N - 1;
                int32_t ym = y > 0 ? y - 1 : 0;
                int32_t yp = y + 1 < (int32_t)SQR_TPL_N ? y + 1 : (int32_t)SQR_TPL_N - 1;
                int32_t acc = (int32_t)img[y * (int32_t)SQR_TPL_N + x] * 4
                            + ((int32_t)img[y * (int32_t)SQR_TPL_N + xm] + img[y * (int32_t)SQR_TPL_N + xp]
                             + img[ym * (int32_t)SQR_TPL_N + x] + img[yp * (int32_t)SQR_TPL_N + x]) * 2
                            + img[ym * (int32_t)SQR_TPL_N + xm] + img[ym * (int32_t)SQR_TPL_N + xp]
                            + img[yp * (int32_t)SQR_TPL_N + xm] + img[yp * (int32_t)SQR_TPL_N + xp];
                psf[y * (int32_t)SQR_TPL_N + x] = (uint8_t)((acc + 8) >> 4);
            }
        }

        int64_t sum = 0;
        for (uint32_t p_i = 0u; p_i < SQR_TPL_PIXELS; ++p_i) sum += (int64_t)psf[p_i];
        int32_t mean_q4 = (int32_t)((sum * 16LL) / (int64_t)SQR_TPL_PIXELS);
        uint64_t norm2 = 0ULL;
        int32_t diff[SQR_TPL_PIXELS];
        for (uint32_t p_i = 0u; p_i < SQR_TPL_PIXELS; ++p_i) {
            diff[p_i] = ((int32_t)psf[p_i] * 16) - mean_q4;
            norm2 += (uint64_t)((int64_t)diff[p_i] * (int64_t)diff[p_i]);
        }
        uint32_t norm = hg_isqrt64(norm2);
        if (norm < 1u) norm = 1u;
        for (uint32_t p_i = 0u; p_i < SQR_TPL_PIXELS; ++p_i) {
            g_tpl256_zm[sym][p_i] = (int16_t)(((int64_t)diff[p_i] * 32768LL) / (int64_t)norm);
        }
    }

    g_c4d_ready = 1;
}

SQR_EXPORT void sqr_set_curve4d(const Hyper4DCurve64 *c, uint16_t n2_patch) {
    if (!c) return;
    g_c4d = *c;
    g_n2_patch = n2_patch;
    sqr_build_templates_256();
}

SQR_EXPORT void sqr_init_default_curve4d(void) {
    /* Certified v0.5.0 RTX 3070 4D Spin(4) Champion (cand=855226, upgraded when 2.5M completes) */
    Hyper4DCurve64 c;
    sqr_zero(&c, sizeof(c));
    c.cliff_p = 1u; c.cliff_q = 3u; c.cliff_ph = 182u; c.cliff_mix_q15 = 13877;
    c.hx2_q15 = 11417; c.hy2_q15 = 5844; c.hz2_q15 = -6801; c.hw2_q15 = -10828;
    c.hx3_q15 = 3382;  c.hy3_q15 = -7572; c.hz3_q15 = -105; c.hw3_q15 = 3636;
    c.hx4_q15 = -2422; c.hw4_q15 = -2963;
    c.pose_rot_l = 5u; c.pose_rot_r = 14u;
    sqr_set_curve4d(&c, 0u);
}

/* ============================================================================
 * 2. Mode Geometry, Checkerboard 7-Bit/5-Bit OCP & Highwayman Auth Framing
 * ============================================================================ */

typedef struct {
    uint32_t grid_n;        /* 8, 16, or 20 */
    uint32_t tile_n;        /* 2, 4, or 5 (4x4 shards of tile_n x tile_n cells) */
    uint32_t bits_per_cell; /* 5 (M=64) or 7 (M=256) */
    uint32_t shard_bytes;   /* 2, 13, or 21 */
    uint32_t crc_bits;      /* 4, 8, or 7 */
    uint32_t payload_bytes; /* 16, 148, or 180 */
    uint32_t rs_data_bytes; /* 24, 156, or 252 */
    int32_t  grid_x0;       /* 80, 80, or 76 */
    int32_t  cell_px;       /* 44, 22, or 18 */
} SqrModeSpec;

static SqrModeSpec sqr_get_mode_spec(uint32_t mode) {
    SqrModeSpec s;
    if (mode == SQR_MODE_8X8) {
        s.grid_n = 8u; s.tile_n = 2u; s.bits_per_cell = 5u;
        s.shard_bytes = 2u; s.crc_bits = 4u; s.payload_bytes = 16u; s.rs_data_bytes = 24u;
        s.grid_x0 = 80; s.cell_px = 44;
    } else if (mode == SQR_MODE_16X16) {
        s.grid_n = 16u; s.tile_n = 4u; s.bits_per_cell = 7u;
        s.shard_bytes = 13u; s.crc_bits = 8u; s.payload_bytes = 148u; s.rs_data_bytes = 156u;
        s.grid_x0 = 80; s.cell_px = 22;
    } else {
        s.grid_n = 20u; s.tile_n = 5u; s.bits_per_cell = 7u;
        s.shard_bytes = 21u; s.crc_bits = 7u; s.payload_bytes = 180u; s.rs_data_bytes = 252u;
        s.grid_x0 = 76; s.cell_px = 18;
    }
    return s;
}

SQR_EXPORT uint32_t sqr_mode_payload_bytes(uint32_t mode) {
    return sqr_get_mode_spec(mode).payload_bytes;
}

/* Checkerboard OCP mapping:
 *   Mode 8x8  (5 b/cell, 64 symbols = nested stride-2 in 256):
 *     even (r+c)%2==0 -> banks {0..3} (32 syms), odd -> banks {4..7} (32 syms)
 *   Mode 16x16 / 20x20 (7 b/cell, 256 symbols):
 *     even (r+c)%2==0 -> banks {0..3} (128 syms: grp 0..31, bank 0..3)
 *     odd  (r+c)%2==1 -> banks {4..7} (128 syms: grp 0..31, bank 4..7)
 * Guarantees strictly ZERO horizontal & vertical OCP pbit bank conflicts! */
static uint8_t sqr_val_to_sym(uint8_t val, uint32_t r, uint32_t c, uint32_t bits_per_cell) {
    uint32_t parity = (r + c) & 1u;
    uint32_t bank   = (parity ? 4u : 0u) + ((uint32_t)val & 3u);
    if (bits_per_cell == 5u) {
        uint32_t grp = (((uint32_t)val >> 2u) & 7u) * 4u; /* 0,4,8..28 -> exact nested 64 subset */
        return (uint8_t)(grp * 8u + bank);
    } else {
        uint32_t grp = ((uint32_t)val >> 2u) & 31u;
        return (uint8_t)(grp * 8u + bank);
    }
}

static uint8_t sqr_sym_to_val(uint8_t sym, uint32_t bits_per_cell) {
    uint32_t bank = (uint32_t)sym & 7u;
    uint32_t grp  = ((uint32_t)sym >> 3u) & 31u;
    if (bits_per_cell == 5u) {
        return (uint8_t)(((grp >> 2u) << 2u) | (bank & 3u));
    }
    return (uint8_t)((grp << 2u) | (bank & 3u));
}

static uint8_t sqr_shard_crc(const uint8_t *buf, uint32_t len, uint32_t shard_id, uint32_t crc_bits) {
    uint32_t h = 0x9E3779B1u ^ (shard_id * 0x85EBCA6Bu);
    for (uint32_t i = 0u; i < len; ++i) {
        h ^= (uint32_t)buf[i];
        h *= 0x9E3779B1u;
        h ^= (h >> 13u);
    }
    return (uint8_t)(h & ((1u << crc_bits) - 1u));
}

static void sqr_build_auth(const uint8_t *payload, uint32_t payload_len, uint32_t epoch,
                           hwm_daat20_t *daat_out, hwm_sl2_t *sl2_out) {
    uint8_t digest32[32];
    hwm_sha256(payload, payload_len, digest32);

    sqr_zero(daat_out, sizeof(*daat_out));
    daat_out->magic     = HWM_MAGIC_DAAT;
    daat_out->tag       = 0x55u; /* Wave C Super-QR 4D */
    daat_out->arity     = 16u;
    daat_out->ref_id    = hg_load_u32_le(digest32 + 4u);
    daat_out->epoch     = epoch;
    daat_out->payload32 = hg_load_u32_le(digest32);
    hwm_daat20_seal(daat_out, SQR_DAAT_K0, SQR_DAAT_K1);

    sqr_zero(sl2_out, sizeof(*sl2_out));
    sl2_out->magic        = HWM_MAGIC_HWM1;
    sl2_out->signed_epoch = (int32_t)epoch;
    sl2_out->q            = 23u;
    sl2_out->p            = 41u;
    sl2_out->a            = 1u;
    sl2_out->b            = 0u;
    sl2_out->c            = 0u;
    sl2_out->d            = 1u;
    sl2_out->policy_u64   = 0x4834445351523035ULL;
    sl2_out->wave_id      = 5u;
    sqr_copy(sl2_out->state_root, digest32, 32u);
    hwm_sl2_seal(sl2_out, SQR_SIP_KEY, SQR_DAAT_K0, SQR_DAAT_K1);
}

static void sqr_draw_finder_ring(uint8_t *img, int32_t cx, int32_t cy,
                                 int32_t ro, int32_t rm, int32_t ri) {
    sqr_draw_disk(img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, cx, cy, ro, 12u);
    sqr_draw_disk(img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, cx, cy, rm, 248u);
    sqr_draw_disk(img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, cx, cy, ri, 12u);
}

/* Pack/unpack arbitrary bit stream for a shard (0 heap, exact LE bit order) */
static void sqr_pack_shard_cells(const uint8_t *sdata, uint32_t sbytes, uint8_t crc, uint32_t crc_bits,
                                 uint32_t n_cells, uint32_t bpc, uint8_t *out_vals) {
    uint32_t total_bits = sbytes * 8u + crc_bits;
    uint32_t bit_pos = 0u;
    for (uint32_t k = 0u; k < n_cells; ++k) {
        uint8_t v = 0u;
        for (uint32_t b = 0u; b < bpc; ++b) {
            uint8_t bit = 0u;
            if (bit_pos < sbytes * 8u) {
                bit = (uint8_t)((sdata[bit_pos >> 3u] >> (bit_pos & 7u)) & 1u);
            } else if (bit_pos < total_bits) {
                uint32_t cb = bit_pos - sbytes * 8u;
                bit = (uint8_t)((crc >> cb) & 1u);
            }
            v |= (uint8_t)(bit << b);
            bit_pos++;
        }
        out_vals[k] = v;
    }
}

static void sqr_unpack_shard_cells(const uint8_t *vals, uint32_t n_cells, uint32_t bpc,
                                   uint8_t *out_sdata, uint32_t sbytes, uint32_t crc_bits, uint8_t *out_crc) {
    sqr_zero(out_sdata, sbytes);
    uint8_t crc = 0u;
    uint32_t total_bits = sbytes * 8u + crc_bits;
    uint32_t bit_pos = 0u;
    for (uint32_t k = 0u; k < n_cells; ++k) {
        uint8_t v = vals[k];
        for (uint32_t b = 0u; b < bpc; ++b) {
            uint8_t bit = (uint8_t)((v >> b) & 1u);
            if (bit_pos < sbytes * 8u) {
                if (bit) out_sdata[bit_pos >> 3u] |= (uint8_t)(1u << (bit_pos & 7u));
            } else if (bit_pos < total_bits) {
                uint32_t cb = bit_pos - sbytes * 8u;
                if (bit) crc |= (uint8_t)(1u << cb);
            }
            bit_pos++;
        }
    }
    *out_crc = crc;
}

SQR_EXPORT int32_t sqr_encode_plate(uint32_t mode,
                                    const uint8_t *payload, uint32_t payload_len,
                                    uint32_t epoch,
                                    uint8_t out_img[SQR_IMG_BYTES],
                                    uint32_t *out_ocp_conflicts) {
    if (!payload || !out_img) return SQR_ERR_ARGS;
    if (!g_c4d_ready) sqr_init_default_curve4d();

    SqrModeSpec ms = sqr_get_mode_spec(mode);
    uint8_t pay_buf[SQR_MAX_PAYLOAD];
    sqr_zero(pay_buf, sizeof(pay_buf));
    uint32_t copy_n = payload_len < ms.payload_bytes ? payload_len : ms.payload_bytes;
    sqr_copy(pay_buf, payload, copy_n);

    /* 1. Build Da'at-20 + HWM1-SL2 authenticated RS data block (zero plaintext via N2 mask!) */
    hwm_daat20_t daat;
    hwm_sl2_t sl2;
    sqr_build_auth(pay_buf, ms.payload_bytes, epoch, &daat, &sl2);

    uint8_t data_block[256];
    sqr_zero(data_block, sizeof(data_block));
    sqr_copy(data_block, pay_buf, ms.payload_bytes);
    uint32_t dmac = daat.mac32;
    uint32_t stag = hg_load_u32_le(sl2.siphash128);
    data_block[ms.payload_bytes + 0u] = (uint8_t)(dmac & 0xFFu);
    data_block[ms.payload_bytes + 1u] = (uint8_t)((dmac >> 8u) & 0xFFu);
    data_block[ms.payload_bytes + 2u] = (uint8_t)((dmac >> 16u) & 0xFFu);
    data_block[ms.payload_bytes + 3u] = (uint8_t)((dmac >> 24u) & 0xFFu);
    data_block[ms.payload_bytes + 4u] = (uint8_t)(stag & 0xFFu);
    data_block[ms.payload_bytes + 5u] = (uint8_t)((stag >> 8u) & 0xFFu);
    data_block[ms.payload_bytes + 6u] = (uint8_t)((stag >> 16u) & 0xFFu);
    data_block[ms.payload_bytes + 7u] = (uint8_t)((stag >> 24u) & 0xFFu);

    /* N2 deterministic field mask so zero plaintext crosses the optical channel */
    uint32_t mask_seed = 0x5351524Du ^ (epoch * 0x9E3779B1u) ^ (mode * 0x85EBCA6Bu);
    uint8_t rs_buf[16][24];
    uint8_t *shards[16];
    sqr_zero(rs_buf, sizeof(rs_buf));
    for (uint32_t s = 0u; s < 16u; ++s) shards[s] = rs_buf[s];
    for (uint32_t s = 0u; s < 12u; ++s) {
        for (uint32_t j = 0u; j < ms.shard_bytes; ++j) {
            uint32_t idx = s * ms.shard_bytes + j;
            uint8_t m = (uint8_t)(hg_arx_mix32(mask_seed, idx, 0xA5A55A5Au) & 0xFFu);
            rs_buf[s][j] = (uint8_t)(data_block[idx] ^ m);
        }
    }

    if (!hwm_rs_encode16(shards, ms.shard_bytes)) return SQR_ERR_RS_HEAL_FAIL;

    /* 2. Map 16 RS shards onto localized 4x4 tile blocks with checkerboard OCP parity */
    uint8_t grid_sym[20][20];
    uint32_t n_cells_shard = ms.tile_n * ms.tile_n;
    for (uint32_t s = 0u; s < 16u; ++s) {
        uint8_t crc = sqr_shard_crc(rs_buf[s], ms.shard_bytes, s, ms.crc_bits);
        uint8_t vals[25];
        sqr_pack_shard_cells(rs_buf[s], ms.shard_bytes, crc, ms.crc_bits, n_cells_shard, ms.bits_per_cell, vals);
        uint32_t tr = (s >> 2u) * ms.tile_n;
        uint32_t tc = (s & 3u) * ms.tile_n;
        uint32_t k = 0u;
        for (uint32_t dr = 0u; dr < ms.tile_n; ++dr) {
            for (uint32_t dc = 0u; dc < ms.tile_n; ++dc) {
                grid_sym[tr + dr][tc + dc] = sqr_val_to_sym(vals[k++], tr + dr, tc + dc, ms.bits_per_cell);
            }
        }
    }

    uint32_t conflicts = 0u;
    for (uint32_t r = 0u; r < ms.grid_n; ++r) {
        for (uint32_t c = 0u; c < ms.grid_n; ++c) {
            uint32_t b = grid_sym[r][c] & 7u;
            if (c + 1u < ms.grid_n && b == (grid_sym[r][c + 1u] & 7u)) conflicts++;
            if (r + 1u < ms.grid_n && b == (grid_sym[r + 1u][c] & 7u)) conflicts++;
        }
    }
    if (out_ocp_conflicts) *out_ocp_conflicts = conflicts;

    /* 3. Render canonical 512x512 plate: 3 primary finders + SE ring + 4-edge curvature rail */
    sqr_fill(out_img, 255u, SQR_IMG_BYTES);
    sqr_draw_finder_ring(out_img, SQR_FINDER_NW_X, SQR_FINDER_NW_Y, 27, 18, 11);
    sqr_draw_finder_ring(out_img, SQR_FINDER_NE_X, SQR_FINDER_NE_Y, 27, 18, 11);
    sqr_draw_finder_ring(out_img, SQR_FINDER_SW_X, SQR_FINDER_SW_Y, 27, 18, 11);
    sqr_draw_finder_ring(out_img, SQR_FINDER_SE_X, SQR_FINDER_SE_Y, 25, 17,  7);

    /* 4 mid-edge curvature-tracking anchor dots (r=6 px) + subtle rail dots (r=4 px) */
    sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, 256, 42,  6, 14u); /* Top mid */
    sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, 256, 470, 6, 14u); /* Bot mid */
    sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, 42,  256, 6, 14u); /* Left mid */
    sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, 470, 256, 6, 14u); /* Right mid */
    static const int32_t rail_pos[2] = { 149, 363 };
    for (int i = 0; i < 2; ++i) {
        sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, rail_pos[i], 42,  4, 18u);
        sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, rail_pos[i], 470, 4, 18u);
        sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, 42,  rail_pos[i], 4, 18u);
        sqr_draw_disk(out_img, (int32_t)SQR_IMG_W, (int32_t)SQR_IMG_H, 470, rail_pos[i], 4, 18u);
    }

    /* 4. Blit all grid_n x grid_n HyperGlyph-256 cells (bilinear upscaled cleanly if cell_px > 16) */
    int32_t inner_px = ms.cell_px - 2; /* 1px white guard border around every cell */
    for (uint32_t r = 0u; r < ms.grid_n; ++r) {
        for (uint32_t c = 0u; c < ms.grid_n; ++c) {
            const uint8_t *tpl = g_tpl256_img[grid_sym[r][c]];
            int32_t ox = ms.grid_x0 + (int32_t)c * ms.cell_px + 1;
            int32_t oy = ms.grid_x0 + (int32_t)r * ms.cell_px + 1;
            for (int32_t dy = 0; dy < inner_px; ++dy) {
                int32_t sy_q4 = (dy * 15 * 16) / (inner_px - 1);
                int32_t iy = sy_q4 >> 4, fy = sy_q4 & 15;
                if (iy >= 15) { iy = 14; fy = 16; }
                for (int32_t dx = 0; dx < inner_px; ++dx) {
                    int32_t sx_q4 = (dx * 15 * 16) / (inner_px - 1);
                    int32_t ix = sx_q4 >> 4, fx = sx_q4 & 15;
                    if (ix >= 15) { ix = 14; fx = 16; }
                    int32_t p00 = tpl[iy * 16 + ix], p10 = tpl[iy * 16 + ix + 1];
                    int32_t p01 = tpl[(iy + 1) * 16 + ix], p11 = tpl[(iy + 1) * 16 + ix + 1];
                    int32_t top = p00 * (16 - fx) + p10 * fx;
                    int32_t bot = p01 * (16 - fx) + p11 * fx;
                    out_img[(oy + dy) * (int32_t)SQR_IMG_W + (ox + dx)] =
                        (uint8_t)((top * (16 - fy) + bot * fy + 128) >> 8);
                }
            }
        }
    }

    return SQR_OK;
}

/* ============================================================================
 * 3. Whole-Plate Finder Detector + Heckbert Homography + Coons-Patch Spline
 * ============================================================================ */

typedef struct {
    int64_t  sum_x_q4, sum_y_q4, sum_span, sum_dc;
    uint32_t hits;
    int32_t  cx_q4, cy_q4, avg_span, dc_ratio_q10;
} SqrRingCluster;

static int sqr_check_ray_ring(const uint8_t *bin, int32_t cx, int32_t cy,
                              int32_t dx, int32_t dy, int32_t *span_out, int32_t *dc_out,
                              int32_t *rw_out, int32_t *rd_out) {
    if (!bin[cy * (int32_t)SQR_IMG_W + cx]) return 0;
    int32_t rp[3] = {0, 0, 0}, rn[3] = {0, 0, 0};
    for (int dir = 0; dir < 2; ++dir) {
        int32_t sx = dir == 0 ? dx : -dx, sy = dir == 0 ? dy : -dy;
        int32_t *rr = dir == 0 ? rp : rn;
        int32_t x = cx, y = cy, st = 0;
        for (int step = 1; step <= 48; ++step) {
            x += sx; y += sy;
            if (x < 0 || x >= (int32_t)SQR_IMG_W || y < 0 || y >= (int32_t)SQR_IMG_H) break;
            uint8_t d = bin[y * (int32_t)SQR_IMG_W + x];
            if (st == 0) { if (d) rr[0]++; else { st = 1; rr[1] = 1; } }
            else if (st == 1) { if (!d) rr[1]++; else { st = 2; rr[2] = 1; } }
            else { if (d) rr[2]++; else break; }
        }
        if (st < 2 || rr[1] < 2 || rr[2] < 2) return 0;
    }
    int32_t dc = rp[0] + rn[0] + 1;
    int32_t wp = rp[1], wn = rn[1], dp = rp[2], dn = rn[2];
    int32_t span = dc + wp + wn + dp + dn;
    /* Account for sqrt(2) diagonal step scaling; accept down to scale=0.72 + +-25 deg tilt */
    int32_t min_span = (dx != 0 && dy != 0) ? 14 : 21;
    if (span < min_span || span > 96) return 0;
    if (sqr_iabs32(rp[0] - rn[0]) > (dc / 2 + 2)) return 0;
    if (sqr_iabs32(wp - wn) > (span / 4 + 3)) return 0;
    if (sqr_iabs32(dp - dn) > (span / 4 + 3)) return 0;
    if (dc * 10 < span || dc * 5 > span * 3) return 0;
    if ((wp + wn) * 7 < span || (wp + wn) * 5 > span * 3) return 0;
    if ((dp + dn) * 7 < span || (dp + dn) * 5 > span * 3) return 0;
    if (span_out) *span_out = span;
    if (dc_out) *dc_out = dc;
    if (rw_out) *rw_out = (2 * dc + wp + wn) >> 2;                   /* exact mid-white annulus radius */
    if (rd_out) *rd_out = (2 * dc + 2 * (wp + wn) + dp + dn) >> 2;   /* exact mid-outer-dark ring radius */
    return 1;
}

/* Verify 16-point closed elliptical white-annulus, dark-outer-ring, AND outer-white-quiet-zone solidity */
static int sqr_verify_ring_ellipse(const uint8_t *bin, int32_t cx, int32_t cy,
                                   int32_t rx_w, int32_t ry_w, int32_t rx_d, int32_t ry_d,
                                   int32_t rx_q, int32_t ry_q) {
    /* 16 unit-circle directions in Q8 (cos, sin) */
    static const int16_t c16[16] = {
        256, 237, 181, 98, 0, -98, -181, -237,
       -256,-237,-181,-98, 0,  98,  181,  237
    };
    static const int16_t s16[16] = {
        0, 98, 181, 237, 256, 237, 181, 98,
        0,-98,-181,-237,-256,-237,-181,-98
    };
    /* Center 3x3 must be solid dark (>= 7 of 9) */
    int32_t c_dark = 0;
    for (int32_t dy = -1; dy <= 1; ++dy)
        for (int32_t dx = -1; dx <= 1; ++dx)
            c_dark += bin[(cy + dy) * (int32_t)SQR_IMG_W + (cx + dx)];
    if (c_dark < 7) return 0;

    int32_t w_ok = 0, d_ok = 0, q_ok = 0;
    for (int k = 0; k < 16; ++k) {
        int32_t wx = cx + ((rx_w * c16[k] + 128) >> 8);
        int32_t wy = cy + ((ry_w * s16[k] + 128) >> 8);
        int32_t dx = cx + ((rx_d * c16[k] + 128) >> 8);
        int32_t dy = cy + ((ry_d * s16[k] + 128) >> 8);
        int32_t qx = cx + ((rx_q * c16[k] + 128) >> 8);
        int32_t qy = cy + ((ry_q * s16[k] + 128) >> 8);
        if (wx < 0 || wx >= (int32_t)SQR_IMG_W || wy < 0 || wy >= (int32_t)SQR_IMG_H) return 0;
        if (dx < 0 || dx >= (int32_t)SQR_IMG_W || dy < 0 || dy >= (int32_t)SQR_IMG_H) return 0;
        if (!bin[wy * (int32_t)SQR_IMG_W + wx]) w_ok++;
        if ( bin[dy * (int32_t)SQR_IMG_W + dx]) d_ok++;
        if (qx < 0 || qx >= (int32_t)SQR_IMG_W || qy < 0 || qy >= (int32_t)SQR_IMG_H) q_ok++;
        else if (!bin[qy * (int32_t)SQR_IMG_W + qx]) q_ok++;
    }
    return (w_ok >= 11 && d_ok >= 11 && q_ok >= 11) ? 1 : 0;
}

static void sqr_build_adaptive_binary(const uint8_t *img) {
    const int32_t W = (int32_t)SQR_IMG_W, H = (int32_t)SQR_IMG_H, S = W + 1;
    for (int32_t x = 0; x <= W; ++x) g_sqr_integ[x] = 0u;
    for (int32_t y = 1; y <= H; ++y) {
        uint32_t rs = 0u;
        g_sqr_integ[y * S] = 0u;
        for (int32_t x = 1; x <= W; ++x) {
            rs += (uint32_t)img[(y - 1) * W + (x - 1)];
            g_sqr_integ[y * S + x] = g_sqr_integ[(y - 1) * S + x] + rs;
        }
    }
    const int32_t R = 20;
    for (int32_t y = 0; y < H; ++y) {
        int32_t y0 = y - R; if (y0 < 0) y0 = 0;
        int32_t y1 = y + R + 1; if (y1 > H) y1 = H;
        for (int32_t x = 0; x < W; ++x) {
            int32_t x0 = x - R; if (x0 < 0) x0 = 0;
            int32_t x1 = x + R + 1; if (x1 > W) x1 = W;
            uint32_t area = (uint32_t)((y1 - y0) * (x1 - x0));
            uint32_t sum = g_sqr_integ[y1 * S + x1] - g_sqr_integ[y0 * S + x1]
                         - g_sqr_integ[y1 * S + x0] + g_sqr_integ[y0 * S + x0];
            uint32_t mean = sum / area;
            uint32_t px = (uint32_t)img[y * W + x];
            g_sqr_bin[y * W + x] = (px + 10u < mean && px * 100u < mean * 91u) ? 1u : 0u;
        }
    }
}

static void sqr_refine_center_q4(const uint8_t *bin, int32_t *cx_q4, int32_t *cy_q4, int32_t rad_px) {
    int32_t cx = (*cx_q4 + 8) >> 4, cy = (*cy_q4 + 8) >> 4;
    if (rad_px < 3) rad_px = 3;
    if (rad_px > 14) rad_px = 14;
    int32_t r2 = rad_px * rad_px;
    int64_t sx = 0, sy = 0, cnt = 0;
    for (int32_t dy = -rad_px; dy <= rad_px; ++dy) {
        int32_t y = cy + dy;
        if (y < 0 || y >= (int32_t)SQR_IMG_H) continue;
        for (int32_t dx = -rad_px; dx <= rad_px; ++dx) {
            if (dx * dx + dy * dy > r2) continue;
            int32_t x = cx + dx;
            if (x < 0 || x >= (int32_t)SQR_IMG_W) continue;
            if (bin[y * (int32_t)SQR_IMG_W + x]) {
                sx += (int64_t)x * 16LL; sy += (int64_t)y * 16LL; cnt++;
            }
        }
    }
    if (cnt > 0) { *cx_q4 = (int32_t)(sx / cnt); *cy_q4 = (int32_t)(sy / cnt); }
}

typedef struct {
    int64_t a, b, c, d, e, f, g, h;
    /* Coons-patch quadratic mid-edge deflection vectors in Q4 observed pixels (0 on flat plates!) */
    int32_t dt_x, dt_y, db_x, db_y, dl_x, dl_y, dr_x, dr_y;
    int     valid;
    int     spline_active;
} SqrWarpQ20;

static SqrWarpQ20 sqr_solve_homog(int32_t nw_x, int32_t nw_y, int32_t ne_x, int32_t ne_y,
                                  int32_t sw_x, int32_t sw_y, int32_t se_x, int32_t se_y, int use_4pt) {
    SqrWarpQ20 W;
    sqr_zero(&W, sizeof(W));
    int64_t x0 = nw_x, y0 = nw_y, x1 = ne_x, y1 = ne_y, x2 = sw_x, y2 = sw_y, x3 = se_x, y3 = se_y;
    int64_t g_q20 = 0, h_q20 = 0;
    if (use_4pt) {
        int64_t dx1 = x1 - x3, dy1 = y1 - y3, dx2 = x2 - x3, dy2 = y2 - y3;
        int64_t sx = x0 - x1 + x3 - x2, sy = y0 - y1 + y3 - y2;
        int64_t det = dx1 * dy2 - dx2 * dy1;
        if (sqr_iabs64(det) > 1000LL) {
            g_q20 = ((sx * dy2 - sy * dx2) * 1048576LL) / det;
            h_q20 = ((dx1 * sy - dy1 * sx) * 1048576LL) / det;
            if (sqr_iabs64(g_q20) > 700000LL || sqr_iabs64(h_q20) > 700000LL) { g_q20 = 0; h_q20 = 0; }
        }
    }
    W.g = g_q20; W.h = h_q20;
    W.a = (x1 - x0) * 1048576LL + g_q20 * x1;
    W.b = (x2 - x0) * 1048576LL + h_q20 * x2;
    W.c = x0 * 1048576LL;
    W.d = (y1 - y0) * 1048576LL + g_q20 * y1;
    W.e = (y2 - y0) * 1048576LL + h_q20 * y2;
    W.f = y0 * 1048576LL;
    W.valid = 1;
    return W;
}

static void sqr_eval_homog_q4(const SqrWarpQ20 *W, int64_t u_q16, int64_t v_q16, int32_t *ox_q4, int32_t *oy_q4) {
    int64_t den = 68719476736LL + W->g * u_q16 + W->h * v_q16;
    if (den <= 1024LL) { *ox_q4 = -16; *oy_q4 = -16; return; }
    int64_t nx = (W->a >> 4) * (u_q16 >> 4) + (W->b >> 4) * (v_q16 >> 4) + (W->c << 8);
    int64_t ny = (W->d >> 4) * (u_q16 >> 4) + (W->e >> 4) * (v_q16 >> 4) + (W->f << 8);
    int64_t ds = den >> 8;
    int32_t xq = (int32_t)(nx / ds);
    int32_t yq = (int32_t)(ny / ds);

    if (W->spline_active) {
        /* Exact quadratic Coons patch: 4*u*(1-u)*[(1-v)*dT + v*dB] + 4*v*(1-v)*[(1-u)*dL + u*dR] */
        int64_t u1 = 65536LL - u_q16;
        int64_t v1 = 65536LL - v_q16;
        int64_t bu = (4LL * u_q16 * u1) >> 16; /* Q16 in [0..65536] */
        int64_t bv = (4LL * v_q16 * v1) >> 16; /* Q16 in [0..65536] */
        int64_t tb_x = (v1 * W->dt_x + v_q16 * W->db_x) >> 16;
        int64_t tb_y = (v1 * W->dt_y + v_q16 * W->db_y) >> 16;
        int64_t lr_x = (u1 * W->dl_x + u_q16 * W->dr_x) >> 16;
        int64_t lr_y = (u1 * W->dl_y + u_q16 * W->dr_y) >> 16;
        xq += (int32_t)((bu * tb_x + bv * lr_x) >> 16);
        yq += (int32_t)((bu * tb_y + bv * lr_y) >> 16);
    }
    *ox_q4 = xq;
    *oy_q4 = yq;
}

/* Detect the 4 mid-edge curvature-tracking anchor dots to fit exact quadratic Coons-patch spline */
static int32_t sqr_fit_coons_rail(const uint8_t *bin, SqrWarpQ20 *W) {
    /* Canonical unit coords of the 4 mid-edge dots: Top(0.5,0), Bot(0.5,1), Left(0,0.5), Right(1,0.5) */
    static const int64_t uv[4][2] = { {32768, 0}, {32768, 65536}, {0, 32768}, {65536, 32768} };
    int32_t *dx_p[4] = { &W->dt_x, &W->db_x, &W->dl_x, &W->dr_x };
    int32_t *dy_p[4] = { &W->dt_y, &W->db_y, &W->dl_y, &W->dr_y };
    int32_t max_def_px = 0;

    for (int e = 0; e < 4; ++e) {
        int32_t px_q4 = 0, py_q4 = 0;
        sqr_eval_homog_q4(W, uv[e][0], uv[e][1], &px_q4, &py_q4);
        int32_t cx = px_q4 >> 4, cy = py_q4 >> 4;
        /* Search +-22 px window for isolated compact dark anchor dot (radius ~4..8 px) */
        int32_t best_score = 0, bx = cx, by = cy;
        for (int32_t dy = -22; dy <= 22; dy += 2) {
            int32_t y = cy + dy;
            if (y < 6 || y >= (int32_t)SQR_IMG_H - 6) continue;
            for (int32_t dx = -22; dx <= 22; dx += 2) {
                int32_t x = cx + dx;
                if (x < 6 || x >= (int32_t)SQR_IMG_W - 6) continue;
                if (!bin[y * (int32_t)SQR_IMG_W + x]) continue;
                int32_t inner = 0, ring = 0;
                for (int32_t ky = -3; ky <= 3; ++ky)
                    for (int32_t kx = -3; kx <= 3; ++kx)
                        inner += bin[(y + ky) * (int32_t)SQR_IMG_W + (x + kx)];
                for (int32_t ky = -7; ky <= 7; ky += 7)
                    for (int32_t kx = -7; kx <= 7; kx += 7)
                        if (kx != 0 || ky != 0)
                            ring += bin[(y + ky) * (int32_t)SQR_IMG_W + (x + kx)];
                /* Dot must be dark inside and surrounded by white margin (zero false triggers on data!) */
                if (inner >= 12 && ring <= 1) {
                    int32_t sc = inner * 8 - (sqr_iabs32(dx) + sqr_iabs32(dy)) * 12;
                    if (sc > best_score) { best_score = sc; bx = x; by = y; }
                }
            }
        }
        if (best_score > 0) {
            int32_t fx = bx * 16, fy = by * 16;
            sqr_refine_center_q4(bin, &fx, &fy, 7);
            int32_t ddx = fx - px_q4, ddy = fy - py_q4;
            int32_t mag_px = (sqr_iabs32(ddx) > sqr_iabs32(ddy) ? sqr_iabs32(ddx) : sqr_iabs32(ddy)) >> 4;
            if (mag_px <= 22) {
                *dx_p[e] = ddx; *dy_p[e] = ddy;
                if (mag_px > max_def_px) max_def_px = mag_px;
            }
        }
    }
    if (max_def_px >= 3) W->spline_active = 1;
    return max_def_px;
}

static uint8_t sqr_sample_warp_q4(const uint8_t *img, const SqrWarpQ20 *W, int32_t u_q4, int32_t v_q4) {
    int64_t u_q16 = ((int64_t)(u_q4 - SQR_FINDER_NW_X * 16) * 4096LL) / 428LL;
    int64_t v_q16 = ((int64_t)(v_q4 - SQR_FINDER_NW_Y * 16) * 4096LL) / 428LL;
    int32_t ox_q4 = 0, oy_q4 = 0;
    sqr_eval_homog_q4(W, u_q16, v_q16, &ox_q4, &oy_q4);
    int32_t ix = ox_q4 >> 4, iy = oy_q4 >> 4;
    int32_t fx = ox_q4 & 15, fy = oy_q4 & 15;
    if (ix < 0 || ix >= (int32_t)SQR_IMG_W - 1 || iy < 0 || iy >= (int32_t)SQR_IMG_H - 1) return 255u;
    int32_t p00 = img[iy * (int32_t)SQR_IMG_W + ix], p10 = img[iy * (int32_t)SQR_IMG_W + ix + 1];
    int32_t p01 = img[(iy + 1) * (int32_t)SQR_IMG_W + ix], p11 = img[(iy + 1) * (int32_t)SQR_IMG_W + ix + 1];
    int32_t top = p00 * (16 - fx) + p10 * fx;
    int32_t bot = p01 * (16 - fx) + p11 * fx;
    int32_t val = (top * (16 - fy) + bot * fy + 128) >> 8;
    return (uint8_t)(val < 0 ? 0 : (val > 255 ? 255 : val));
}

static uint8_t sqr_decode_cell_at(const uint8_t *img, const SqrWarpQ20 *W, const SqrModeSpec *ms,
                                  uint32_t r, uint32_t c, int32_t off_x_q4, int32_t off_y_q4,
                                  int32_t *best_z_out, uint8_t *sec_sym_out, int32_t *sec_z_out) {
    int32_t inner_px = ms->cell_px - 2;
    int32_t ox_q4 = (ms->grid_x0 + (int32_t)c * ms->cell_px + 1) * 16 + off_x_q4;
    int32_t oy_q4 = (ms->grid_x0 + (int32_t)r * ms->cell_px + 1) * 16 + off_y_q4;

    uint8_t patch[SQR_TPL_PIXELS];
    int64_t sum = 0;
    for (int32_t dy = 0; dy < 16; ++dy) {
        int32_t v_q4 = oy_q4 + (dy * (inner_px - 1) * 16 + 7) / 15;
        for (int32_t dx = 0; dx < 16; ++dx) {
            int32_t u_q4 = ox_q4 + (dx * (inner_px - 1) * 16 + 7) / 15;
            uint8_t px = sqr_sample_warp_q4(img, W, u_q4, v_q4);
            patch[dy * 16 + dx] = px;
            sum += (int64_t)px;
        }
    }

    int32_t mean_q4 = (int32_t)((sum * 16LL) / (int64_t)SQR_TPL_PIXELS);
    int32_t diff[SQR_TPL_PIXELS];
    uint64_t norm2 = 0ULL;
    for (uint32_t i = 0u; i < SQR_TPL_PIXELS; ++i) {
        diff[i] = ((int32_t)patch[i] * 16) - mean_q4;
        norm2 += (uint64_t)((int64_t)diff[i] * (int64_t)diff[i]);
    }
    uint32_t norm = hg_isqrt64(norm2);
    if (norm < 500u) {
        if (best_z_out) *best_z_out = 0;
        if (sec_sym_out) *sec_sym_out = sqr_val_to_sym(0u, r, c, ms->bits_per_cell);
        if (sec_z_out) *sec_z_out = 0;
        return sqr_val_to_sym(0u, r, c, ms->bits_per_cell);
    }

    uint32_t n_cands = (1u << ms->bits_per_cell); /* 32 for 8x8, 128 for 16x16 & 20x20 */
    int32_t best_z = -32768, sec_z = -32768;
    uint8_t best_s = sqr_val_to_sym(0u, r, c, ms->bits_per_cell), sec_s = best_s;

    for (uint32_t v = 0u; v < n_cands; ++v) {
        uint8_t sym = sqr_val_to_sym((uint8_t)v, r, c, ms->bits_per_cell);
        const int16_t *t = g_tpl256_zm[sym];
        int64_t dot = 0;
        for (uint32_t p_i = 0u; p_i < SQR_TPL_PIXELS; ++p_i) dot += (int64_t)diff[p_i] * (int64_t)t[p_i];
        int32_t z = (int32_t)(dot / (int64_t)norm);
        if (z > best_z) { sec_z = best_z; sec_s = best_s; best_z = z; best_s = sym; }
        else if (z > sec_z) { sec_z = z; sec_s = sym; }
    }

    if (best_z_out) *best_z_out = best_z;
    if (sec_sym_out) *sec_sym_out = sec_s;
    if (sec_z_out) *sec_z_out = sec_z;
    return best_s;
}

static uint8_t sqr_decode_cell(const uint8_t *img, const SqrWarpQ20 *W, const SqrModeSpec *ms,
                               uint32_t r, uint32_t c, int32_t *best_z_out,
                               uint8_t *sec_sym_out, int32_t *sec_z_out) {
    int32_t bz = -32768, sz = -32768;
    uint8_t ss = 0u;
    uint8_t bs = sqr_decode_cell_at(img, W, ms, r, c, 0, 0, &bz, &ss, &sz);
    if (bz > 0 && bz < 31400) {
        /* Sub-pixel Q4 micro-registration: +-0.5 px, +-1.0 px, +-1.5 px! */
        static const int32_t offs[16][2] = {
            {-8, 0}, {8, 0}, {0, -8}, {0, 8},
            {-16, 0}, {16, 0}, {0, -16}, {0, 16},
            {-12, -12}, {12, -12}, {-12, 12}, {12, 12},
            {-24, 0}, {24, 0}, {0, -24}, {0, 24}
        };
        int n_off = (bz < 27500) ? 16 : ((bz < 29800) ? 8 : 4);
        for (int k = 0; k < n_off; ++k) {
            int32_t tz = -32768, tsz = -32768;
            uint8_t tss = 0u;
            uint8_t ts = sqr_decode_cell_at(img, W, ms, r, c, offs[k][0], offs[k][1], &tz, &tss, &tsz);
            if (tz > bz) { bz = tz; bs = ts; ss = tss; sz = tsz; }
        }
    }
    if (best_z_out) *best_z_out = bz;
    if (sec_sym_out) *sec_sym_out = ss;
    if (sec_z_out) *sec_z_out = sz;
    return bs;
}

SQR_EXPORT int32_t sqr_decode_plate(uint32_t mode,
                                    const uint8_t img[SQR_IMG_BYTES],
                                    uint32_t expected_epoch,
                                    uint8_t out_payload[SQR_MAX_PAYLOAD],
                                    SqrDecodeReport *rep_out) {
    SqrDecodeReport rep;
    sqr_zero(&rep, sizeof(rep));
    rep.status = SQR_ERR_ARGS;
    rep.mode = mode;
    if (!img || !out_payload) { if (rep_out) *rep_out = rep; return SQR_ERR_ARGS; }
    if (!g_c4d_ready) sqr_init_default_curve4d();

    SqrModeSpec ms = sqr_get_mode_spec(mode);
    rep.payload_bytes = ms.payload_bytes;

    /* 1. Adaptive local-mean binarization */
    sqr_build_adaptive_binary(img);

    /* 2. Detect concentric GRP1 corner finder rings */
    enum { MAX_CL = 48 };
    SqrRingCluster cl[MAX_CL];
    uint32_t n_cl = 0u;
    for (int32_t y = 6; y < (int32_t)SQR_IMG_H - 6; y += 2) {
        for (int32_t x = 6; x < (int32_t)SQR_IMG_W - 6; x += 2) {
            if (!g_sqr_bin[y * (int32_t)SQR_IMG_W + x]) continue;
            int32_t sh = 0, sv = 0, sd1 = 0, sd2 = 0;
            int32_t dch = 0, dcv = 0, dcd1 = 0, dcd2 = 0;
            int32_t rwh = 0, rwv = 0, rdh = 0, rdv = 0;
            if (!sqr_check_ray_ring(g_sqr_bin, x, y, 1, 0, &sh, &dch, &rwh, &rdh)) continue;
            if (!sqr_check_ray_ring(g_sqr_bin, x, y, 0, 1, &sv, &dcv, &rwv, &rdv)) continue;
            int dok = sqr_check_ray_ring(g_sqr_bin, x, y, 1, 1, &sd1, &dcd1, NULL, NULL) +
                      sqr_check_ray_ring(g_sqr_bin, x, y, 1, -1, &sd2, &dcd2, NULL, NULL);
            if (dok < 1) continue;
            /* Ellipse solidity check: white-annulus + dark-ring + outer white quiet zone! */
            if (!sqr_verify_ring_ellipse(g_sqr_bin, x, y, rwh, rwv, rdh, rdv, (sh >> 1) + 4, (sv >> 1) + 4)) continue;

            int32_t span = (sh + sv) >> 1, dc = (dch + dcv) >> 1;
            int32_t xq = x * 16, yq = y * 16;
            int merged = 0;
            for (uint32_t i = 0u; i < n_cl; ++i) {
                int32_t cur_x = (int32_t)(cl[i].sum_x_q4 / (int64_t)cl[i].hits);
                int32_t cur_y = (int32_t)(cl[i].sum_y_q4 / (int64_t)cl[i].hits);
                if (sqr_iabs32(xq - cur_x) < 26 * 16 && sqr_iabs32(yq - cur_y) < 26 * 16) {
                    cl[i].sum_x_q4 += xq; cl[i].sum_y_q4 += yq;
                    cl[i].sum_span += span; cl[i].sum_dc += dc; cl[i].hits++;
                    merged = 1; break;
                }
            }
            if (!merged && n_cl < MAX_CL) {
                cl[n_cl].sum_x_q4 = xq; cl[n_cl].sum_y_q4 = yq;
                cl[n_cl].sum_span = span; cl[n_cl].sum_dc = dc; cl[n_cl].hits = 1u;
                n_cl++;
            }
        }
    }

    uint32_t valid_idx[MAX_CL];
    uint32_t n_valid = 0u;
    for (uint32_t i = 0u; i < n_cl; ++i) {
        if (cl[i].hits < 2u) continue;
        cl[i].cx_q4 = (int32_t)(cl[i].sum_x_q4 / (int64_t)cl[i].hits);
        cl[i].cy_q4 = (int32_t)(cl[i].sum_y_q4 / (int64_t)cl[i].hits);
        cl[i].avg_span = (int32_t)(cl[i].sum_span / (int64_t)cl[i].hits);
        if (cl[i].avg_span < 23) continue; /* Reject any dense 18-22px interior glyph ring */
        cl[i].dc_ratio_q10 = (cl[i].sum_span > 0) ? (int32_t)((cl[i].sum_dc * 1024LL) / cl[i].sum_span) : 0;
        sqr_refine_center_q4(g_sqr_bin, &cl[i].cx_q4, &cl[i].cy_q4,
                             (cl[i].dc_ratio_q10 < 350) ? (cl[i].avg_span / 6) : (cl[i].avg_span / 5));
        valid_idx[n_valid++] = i;
    }

    rep.finders_found = n_valid;
    if (n_valid < 3u) { rep.status = SQR_ERR_NO_FINDERS; if (rep_out) *rep_out = rep; return SQR_ERR_NO_FINDERS; }

    /* If > 4 ring clusters survive, pick the 4 outermost plate-corner rings (farthest from cluster centroid)
     * so interior glyph/occlusion artifacts NEVER displace NW, NE, SW, or SE! */
    if (n_valid > 4u) {
        int64_t cx_sum = 0, cy_sum = 0;
        for (uint32_t i = 0u; i < n_valid; ++i) {
            cx_sum += (int64_t)cl[valid_idx[i]].cx_q4;
            cy_sum += (int64_t)cl[valid_idx[i]].cy_q4;
        }
        int64_t cmx = cx_sum / (int64_t)n_valid;
        int64_t cmy = cy_sum / (int64_t)n_valid;
        for (uint32_t i = 0u; i < n_valid; ++i) {
            for (uint32_t j = i + 1u; j < n_valid; ++j) {
                uint32_t ai = valid_idx[i], aj = valid_idx[j];
                int64_t da = ((int64_t)cl[ai].cx_q4 - cmx) * ((int64_t)cl[ai].cx_q4 - cmx)
                           + ((int64_t)cl[ai].cy_q4 - cmy) * ((int64_t)cl[ai].cy_q4 - cmy);
                int64_t db = ((int64_t)cl[aj].cx_q4 - cmx) * ((int64_t)cl[aj].cx_q4 - cmx)
                           + ((int64_t)cl[aj].cy_q4 - cmy) * ((int64_t)cl[aj].cy_q4 - cmy);
                if (db > da) { uint32_t t = valid_idx[i]; valid_idx[i] = valid_idx[j]; valid_idx[j] = t; }
            }
        }
    }
    uint32_t n_top = (n_valid > 4u) ? 4u : n_valid;

    /* Among the 4 corner rings, sort by projectively invariant dc_ratio_q10 so primary NW/NE/SW lead SE */
    for (uint32_t i = 0u; i < n_top; ++i) {
        for (uint32_t j = i + 1u; j < n_top; ++j) {
            uint32_t ai = valid_idx[i], aj = valid_idx[j];
            int64_t sa = (int64_t)cl[ai].dc_ratio_q10 * 100LL + (int64_t)cl[ai].hits;
            int64_t sb = (int64_t)cl[aj].dc_ratio_q10 * 100LL + (int64_t)cl[aj].hits;
            if (sb > sa) { uint32_t t = valid_idx[i]; valid_idx[i] = valid_idx[j]; valid_idx[j] = t; }
        }
    }

    int32_t px[3], py[3];
    for (uint32_t k = 0u; k < 3u; ++k) { px[k] = cl[valid_idx[k]].cx_q4; py[k] = cl[valid_idx[k]].cy_q4; }
    int64_t cross_chk = ((int64_t)(px[1] - px[0]) * (int64_t)(py[2] - py[0]) -
                         (int64_t)(py[1] - py[0]) * (int64_t)(px[2] - px[0])) >> 8;
    if (sqr_iabs64(cross_chk) < 6000LL) {
        rep.status = SQR_ERR_COLLINEAR_FINDERS;
        if (rep_out) *rep_out = rep;
        return SQR_ERR_COLLINEAR_FINDERS;
    }

    int64_t d01 = (int64_t)(px[0]-px[1])*(px[0]-px[1]) + (int64_t)(py[0]-py[1])*(py[0]-py[1]);
    int64_t d12 = (int64_t)(px[1]-px[2])*(px[1]-px[2]) + (int64_t)(py[1]-py[2])*(py[1]-py[2]);
    int64_t d20 = (int64_t)(px[2]-px[0])*(px[2]-px[0]) + (int64_t)(py[2]-py[0])*(py[2]-py[0]);
    uint32_t i_nw = 0u, i_a = 1u, i_b = 2u;
    if (d12 >= d01 && d12 >= d20)      { i_nw = 0u; i_a = 1u; i_b = 2u; }
    else if (d20 >= d01 && d20 >= d12) { i_nw = 1u; i_a = 2u; i_b = 0u; }
    else                               { i_nw = 2u; i_a = 0u; i_b = 1u; }
    int64_t cr = (int64_t)(px[i_a]-px[i_nw])*(py[i_b]-py[i_nw]) - (int64_t)(py[i_a]-py[i_nw])*(px[i_b]-px[i_nw]);
    uint32_t i_ne = (cr > 0) ? i_a : i_b, i_sw = (cr > 0) ? i_b : i_a;

    int32_t nw_x = px[i_nw], nw_y = py[i_nw], ne_x = px[i_ne], ne_y = py[i_ne], sw_x = px[i_sw], sw_y = py[i_sw];
    int32_t pred_se_x = ne_x + sw_x - nw_x, pred_se_y = ne_y + sw_y - nw_y;
    int32_t se_x = pred_se_x, se_y = pred_se_y;
    int use_4pt = 0;
    int64_t edge_sq = (int64_t)(ne_x - nw_x) * (ne_x - nw_x) + (int64_t)(ne_y - nw_y) * (ne_y - nw_y);
    int64_t best_se_d2 = edge_sq / 4LL;
    for (uint32_t k = 3u; k < n_valid; ++k) {
        int32_t cx = cl[valid_idx[k]].cx_q4, cy = cl[valid_idx[k]].cy_q4;
        int64_t d2 = (int64_t)(cx - pred_se_x)*(cx - pred_se_x) + (int64_t)(cy - pred_se_y)*(cy - pred_se_y);
        if (d2 < best_se_d2) { best_se_d2 = d2; se_x = cx; se_y = cy; use_4pt = 1; }
    }

    rep.nw_x = nw_x >> 4; rep.nw_y = nw_y >> 4; rep.ne_x = ne_x >> 4; rep.ne_y = ne_y >> 4;
    rep.sw_x = sw_x >> 4; rep.sw_y = sw_y >> 4; rep.se_x = se_x >> 4; rep.se_y = se_y >> 4;
    rep.used_projective_4pt = (uint32_t)use_4pt;

    /* 3. Solve Heckbert projective homography + fit Coons-patch curved-surface spline! */
    SqrWarpQ20 W = sqr_solve_homog(nw_x, nw_y, ne_x, ne_y, sw_x, sw_y, se_x, se_y, use_4pt);
    if (!W.valid) { rep.status = SQR_ERR_HOMOGRAPHY; if (rep_out) *rep_out = rep; return SQR_ERR_HOMOGRAPHY; }
    rep.max_rail_deflect_px = use_4pt ? sqr_fit_coons_rail(g_sqr_bin, &W) : 0;
    rep.used_coons_spline = (uint32_t)W.spline_active;

    /* 4. Decode all 16 localized RS shards with checkerboard OCP + Chase 1-cell soft decision */
    uint8_t rs_buf[16][24];
    uint8_t *shards[16];
    uint8_t dec_grid[20][20];
    sqr_zero(rs_buf, sizeof(rs_buf));
    uint16_t present_mask = 0u;
    uint32_t erased = 0u;
    int32_t min_zncc = 32767;
    int32_t shard_conf[16];
    uint32_t n_cells_shard = ms.tile_n * ms.tile_n;

    for (uint32_t s = 0u; s < 16u; ++s) {
        shards[s] = rs_buf[s];
        uint32_t tr = (s >> 2u) * ms.tile_n;
        uint32_t tc = (s & 3u) * ms.tile_n;

        uint8_t vals[25], secs[25];
        int32_t zs[25], szs[25];
        int32_t s_min_z = 32767;
        uint32_t k = 0u;
        for (uint32_t dr = 0u; dr < ms.tile_n; ++dr) {
            for (uint32_t dc = 0u; dc < ms.tile_n; ++dc) {
                uint8_t sec_sym = 0u;
                uint8_t sym = sqr_decode_cell(img, &W, &ms, tr + dr, tc + dc, &zs[k], &sec_sym, &szs[k]);
                dec_grid[tr + dr][tc + dc] = sym;
                vals[k] = sqr_sym_to_val(sym, ms.bits_per_cell);
                secs[k] = sqr_sym_to_val(sec_sym, ms.bits_per_cell);
                if (zs[k] < s_min_z) s_min_z = zs[k];
                k++;
            }
        }
        shard_conf[s] = s_min_z;

        uint8_t got_crc = 0u;
        sqr_unpack_shard_cells(vals, n_cells_shard, ms.bits_per_cell, rs_buf[s], ms.shard_bytes, ms.crc_bits, &got_crc);
        uint8_t exp_crc = sqr_shard_crc(rs_buf[s], ms.shard_bytes, s, ms.crc_bits);

        /* Chase 1-cell soft-decision check on non-occluded high-SNR shards */
        if (got_crc != exp_crc && s_min_z > 10000) {
            int32_t best_m = 0x7FFFFFFF;
            uint32_t best_k = 255u;
            uint8_t best_buf[24];
            sqr_zero(best_buf, sizeof(best_buf));
            for (uint32_t ck = 0u; ck < n_cells_shard; ++ck) {
                if (szs[ck] < 8000) continue;
                uint8_t saved = vals[ck];
                vals[ck] = secs[ck];
                uint8_t tmp_b[24], tcrc = 0u;
                sqr_unpack_shard_cells(vals, n_cells_shard, ms.bits_per_cell, tmp_b, ms.shard_bytes, ms.crc_bits, &tcrc);
                if (tcrc == sqr_shard_crc(tmp_b, ms.shard_bytes, s, ms.crc_bits)) {
                    int32_t m = zs[ck] - szs[ck];
                    if (m < best_m) {
                        best_m = m; best_k = ck;
                        sqr_copy(best_buf, tmp_b, ms.shard_bytes);
                    }
                }
                vals[ck] = saved;
            }
            if (best_k < n_cells_shard) {
                sqr_copy(rs_buf[s], best_buf, ms.shard_bytes);
                got_crc = exp_crc;
            } else {
                /* Chase-2: try pairs among the 5 lowest-margin cells in high-SNR shard */
                uint32_t low_idx[5];
                uint32_t n_low = 0u;
                for (uint32_t ck = 0u; ck < n_cells_shard; ++ck) {
                    if (szs[ck] < 8000) continue;
                    int32_t m = zs[ck] - szs[ck];
                    uint32_t pos = n_low;
                    while (pos > 0u && (zs[low_idx[pos - 1u]] - szs[low_idx[pos - 1u]]) > m) {
                        if (pos < 5u) low_idx[pos] = low_idx[pos - 1u];
                        pos--;
                    }
                    if (pos < 5u) low_idx[pos] = ck;
                    if (n_low < 5u) n_low++;
                }
                int found2 = 0;
                int32_t best_m2 = 0x7FFFFFFF;
                for (uint32_t a = 0u; a < n_low; ++a) {
                    for (uint32_t b = a + 1u; b < n_low; ++b) {
                        uint32_t ca = low_idx[a], cb = low_idx[b];
                        uint8_t sa = vals[ca], sb = vals[cb];
                        vals[ca] = secs[ca]; vals[cb] = secs[cb];
                        uint8_t tmp_b[24], tcrc = 0u;
                        sqr_unpack_shard_cells(vals, n_cells_shard, ms.bits_per_cell, tmp_b, ms.shard_bytes, ms.crc_bits, &tcrc);
                        if (tcrc == sqr_shard_crc(tmp_b, ms.shard_bytes, s, ms.crc_bits)) {
                            int32_t m2 = (zs[ca] - szs[ca]) + (zs[cb] - szs[cb]);
                            if (m2 < best_m2) {
                                best_m2 = m2; found2 = 1;
                                sqr_copy(best_buf, tmp_b, ms.shard_bytes);
                            }
                        }
                        vals[ca] = sa; vals[cb] = sb;
                    }
                }
                if (found2) {
                    sqr_copy(rs_buf[s], best_buf, ms.shard_bytes);
                    got_crc = exp_crc;
                }
            }
        }

        if (got_crc == exp_crc && s_min_z > 7500) {
            present_mask |= (uint16_t)(1u << s);
            if (s_min_z < min_zncc) min_zncc = s_min_z;
        } else {
            erased++;
        }
    }

    rep.min_cell_zncc_q15 = (min_zncc == 32767) ? 0 : min_zncc;
    rep.erased_shards = erased;

    uint32_t ocp_conf = 0u;
    for (uint32_t r = 0u; r < ms.grid_n; ++r) {
        for (uint32_t c = 0u; c < ms.grid_n; ++c) {
            uint32_t b = dec_grid[r][c] & 7u;
            if (c + 1u < ms.grid_n && b == (dec_grid[r][c + 1u] & 7u)) ocp_conf++;
            if (r + 1u < ms.grid_n && b == (dec_grid[r + 1u][c] & 7u)) ocp_conf++;
        }
    }
    rep.ocp_bank_conflicts = ocp_conf;

    if (erased > 4u) {
        rep.status = SQR_ERR_TOO_MANY_ERASURES;
        if (rep_out) *rep_out = rep;
        return SQR_ERR_TOO_MANY_ERASURES;
    }

    if (erased > 0u) {
        if (!hwm_rs_heal16(shards, present_mask, ms.shard_bytes)) {
            rep.status = SQR_ERR_RS_HEAL_FAIL;
            if (rep_out) *rep_out = rep;
            return SQR_ERR_RS_HEAL_FAIL;
        }
        rep.healed_shards = erased;
    }

    /* Unmask N2 field & verify Da'at-20 + HWM1-SL2 (with lowest-ZNCC shard-drop fallback if erased < 4) */
    uint32_t mask_seed = 0x5351524Du ^ (expected_epoch * 0x9E3779B1u) ^ (mode * 0x85EBCA6Bu);
    uint8_t data_block[256];
    for (uint32_t s = 0u; s < 12u; ++s) {
        for (uint32_t j = 0u; j < ms.shard_bytes; ++j) {
            uint32_t idx = s * ms.shard_bytes + j;
            uint8_t m = (uint8_t)(hg_arx_mix32(mask_seed, idx, 0xA5A55A5Au) & 0xFFu);
            data_block[idx] = (uint8_t)(rs_buf[s][j] ^ m);
        }
    }

    hwm_daat20_t exp_daat;
    hwm_sl2_t exp_sl2;
    sqr_build_auth(data_block, ms.payload_bytes, expected_epoch, &exp_daat, &exp_sl2);
    uint32_t got_dmac = hg_load_u32_le(data_block + ms.payload_bytes);
    uint32_t got_stag = hg_load_u32_le(data_block + ms.payload_bytes + 4u);
    uint32_t exp_stag = hg_load_u32_le(exp_sl2.siphash128);

    if ((got_dmac != exp_daat.mac32 || got_stag != exp_stag) && erased < 4u) {
        uint8_t saved_rs[16][24];
        sqr_copy(saved_rs, rs_buf, sizeof(rs_buf));
        uint16_t try_mask = present_mask;
        uint32_t try_er = erased;
        while (try_er < 4u) {
            int32_t low_z = 32767, low_s = -1;
            for (uint32_t s = 0u; s < 16u; ++s) {
                if ((try_mask & (uint16_t)(1u << s)) && shard_conf[s] < low_z) { low_z = shard_conf[s]; low_s = (int32_t)s; }
            }
            if (low_s < 0) break;
            try_mask &= (uint16_t)~(1u << (uint32_t)low_s);
            try_er++;
            sqr_copy(rs_buf, saved_rs, sizeof(rs_buf));
            if (hwm_rs_heal16(shards, try_mask, ms.shard_bytes)) {
                for (uint32_t s = 0u; s < 12u; ++s)
                    for (uint32_t j = 0u; j < ms.shard_bytes; ++j) {
                        uint32_t idx = s * ms.shard_bytes + j;
                        uint8_t m = (uint8_t)(hg_arx_mix32(mask_seed, idx, 0xA5A55A5Au) & 0xFFu);
                        data_block[idx] = (uint8_t)(rs_buf[s][j] ^ m);
                    }
                sqr_build_auth(data_block, ms.payload_bytes, expected_epoch, &exp_daat, &exp_sl2);
                got_dmac = hg_load_u32_le(data_block + ms.payload_bytes);
                got_stag = hg_load_u32_le(data_block + ms.payload_bytes + 4u);
                exp_stag = hg_load_u32_le(exp_sl2.siphash128);
                if (got_dmac == exp_daat.mac32 && got_stag == exp_stag) {
                    rep.erased_shards = try_er; rep.healed_shards = try_er; break;
                }
            }
        }
    }

    hwm_daat20_t chk_daat = exp_daat; chk_daat.mac32 = got_dmac;
    if (!hwm_daat20_verify(&chk_daat, SQR_DAAT_K0, SQR_DAAT_K1)) {
        rep.status = SQR_ERR_DAAT_MAC_FAIL; if (rep_out) *rep_out = rep; return SQR_ERR_DAAT_MAC_FAIL;
    }
    rep.daat20_verified = 1u;

    hwm_sl2_t chk_sl2 = exp_sl2;
    chk_sl2.siphash128[0] = (uint8_t)(got_stag & 0xFFu);
    chk_sl2.siphash128[1] = (uint8_t)((got_stag >> 8u) & 0xFFu);
    chk_sl2.siphash128[2] = (uint8_t)((got_stag >> 16u) & 0xFFu);
    chk_sl2.siphash128[3] = (uint8_t)((got_stag >> 24u) & 0xFFu);
    if (!hwm_sl2_verify(&chk_sl2, SQR_SIP_KEY, SQR_DAAT_K0, SQR_DAAT_K1)) {
        rep.status = SQR_ERR_SL2_AUTH_FAIL; if (rep_out) *rep_out = rep; return SQR_ERR_SL2_AUTH_FAIL;
    }
    rep.sl2_verified = 1u;

    if (ocp_conf != 0u) {
        rep.status = SQR_ERR_OCP_BANK_CONFLICT; if (rep_out) *rep_out = rep; return SQR_ERR_OCP_BANK_CONFLICT;
    }

    /* Commit & exact-rewind verify into pulsar's 237,600 B pbit slab */
    pbit_init(64ULL, 0x48344435ULL ^ (uint64_t)expected_epoch);
    rep.pbit_slab_bytes = pbit_resident_slab_bytes();
    uint64_t dig = 0x517CC1B727220A95ULL;
    for (uint32_t s = 0u; s < 8u; ++s) {
        uint64_t bank = (uint64_t)(dec_grid[0][s] & 7u);
        uint64_t w64 = (uint64_t)data_block[s] | ((uint64_t)data_block[s + 8u] << 8u);
        pbit_write(bank, (uint64_t)s, w64, 1u);
        uint32_t trit = 0u;
        uint64_t got = pbit_probe_fast(bank, (uint64_t)s, &trit);
        dig = hg_mix64(dig ^ got ^ ((uint64_t)bank << 32u));
    }
    int32_t rw = pbit_rewind(8u);
    rep.pbit_rewind_ok = (rw == 8 && pbit_verify_vault() == 1) ? 1u : 0u;
    rep.decoded_digest64 = dig;

    sqr_copy(out_payload, data_block, ms.payload_bytes);
    rep.status = SQR_OK;
    if (rep_out) *rep_out = rep;
    return SQR_OK;
}

/* ============================================================================
 * 4. S19 Single-TU Selfcheck & Port Entrypoints
 * ============================================================================ */

static int sqr_eq(const uint8_t *a, const uint8_t *b, uint32_t n) {
    for (uint32_t i = 0u; i < n; ++i) if (a[i] != b[i]) return 0;
    return 1;
}

SQR_EXPORT uint64_t sqr_selfcheck(SqrSelfcheckReport *rep_out) {
    SqrSelfcheckReport sc;
    sqr_zero(&sc, sizeof(sc));
    if (!g_c4d_ready) sqr_init_default_curve4d();

    uint8_t msg[SQR_MAX_PAYLOAD], dec[SQR_MAX_PAYLOAD];
    for (uint32_t i = 0u; i < SQR_MAX_PAYLOAD; ++i) msg[i] = (uint8_t)('A' + (i % 26u));
    SqrDecodeReport dr;
    uint32_t ocp = 0u;

    /* 1. Mode 8x8 clean */
    sqr_encode_plate(SQR_MODE_8X8, msg, 16u, 51u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (sqr_decode_plate(SQR_MODE_8X8, g_sc_a, 51u, dec, &dr) == SQR_OK && sqr_eq(msg, dec, 16u)) {
        sc.mode8_clean_ok = 1u;
        sc.pbit_slab_bytes = dr.pbit_slab_bytes;
    }

    /* 2. Mode 16x16 dense Super-QR clean + 90-deg roll + 4-shard occlusion + cylindrical curve! */
    sqr_encode_plate(SQR_MODE_16X16, msg, 148u, 52u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (sqr_decode_plate(SQR_MODE_16X16, g_sc_a, 52u, dec, &dr) == SQR_OK && sqr_eq(msg, dec, 148u))
        sc.mode16_clean_ok = 1u;

    /* 90-deg CW roll */
    for (uint32_t y = 0u; y < SQR_IMG_H; ++y)
        for (uint32_t x = 0u; x < SQR_IMG_W; ++x)
            g_sc_b[x * SQR_IMG_W + (SQR_IMG_W - 1u - y)] = g_sc_a[y * SQR_IMG_W + x];
    if (sqr_decode_plate(SQR_MODE_16X16, g_sc_b, 52u, dec, &dr) == SQR_OK && sqr_eq(msg, dec, 148u))
        sc.mode16_rot90_ok = 1u;

    /* 4-shard opaque black occlusion block (25% of 16x16 grid!) */
    sqr_copy(g_sc_b, g_sc_a, SQR_IMG_BYTES);
    for (int32_t y = 80; y < 80 + 8 * 22; ++y)
        for (int32_t x = 80; x < 80 + 8 * 22; ++x)
            g_sc_b[y * (int32_t)SQR_IMG_W + x] = 0u;
    if (sqr_decode_plate(SQR_MODE_16X16, g_sc_b, 52u, dec, &dr) == SQR_OK &&
        sqr_eq(msg, dec, 148u) && dr.healed_shards == 4u)
        sc.mode16_occlude4_ok = 1u;

    /* Cylindrical curved-page parabolic bend (10 px mid-edge vertical bow!) -> Coons spline unwarp! */
    for (int32_t y = 0; y < (int32_t)SQR_IMG_H; ++y) {
        for (int32_t x = 0; x < (int32_t)SQR_IMG_W; ++x) {
            /* Shift y by +10 * 4 * u * (1 - u) where u = (x - 42)/428 */
            int64_t u = ((int64_t)(x - 42) * 256LL) / 428LL;
            if (u < 0) u = 0;
            if (u > 256) u = 256;
            int32_t bow = (int32_t)((10LL * 4LL * u * (256LL - u)) >> 16);
            int32_t sy = y - bow;
            g_sc_b[y * (int32_t)SQR_IMG_W + x] =
                (sy >= 0 && sy < (int32_t)SQR_IMG_H) ? g_sc_a[sy * (int32_t)SQR_IMG_W + x] : 255u;
        }
    }
    if (sqr_decode_plate(SQR_MODE_16X16, g_sc_b, 52u, dec, &dr) == SQR_OK &&
        sqr_eq(msg, dec, 148u) && dr.used_coons_spline == 1u)
        sc.mode16_curved_ok = 1u;

    /* 3. Mode 20x20 Single-Plate 180 B QR-Replacement test! */
    sqr_encode_plate(SQR_MODE_20X20, msg, 180u, 53u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (sqr_decode_plate(SQR_MODE_20X20, g_sc_a, 53u, dec, &dr) == SQR_OK && sqr_eq(msg, dec, 180u))
        sc.mode20_180b_ok = 1u;

    /* 4. Collinear-finder negative control */
    sqr_fill(g_sc_b, 255u, SQR_IMG_BYTES);
    sqr_draw_finder_ring(g_sc_b, 80,  256, 27, 18, 11);
    sqr_draw_finder_ring(g_sc_b, 256, 256, 27, 18, 11);
    sqr_draw_finder_ring(g_sc_b, 432, 256, 27, 18, 11);
    if (sqr_decode_plate(SQR_MODE_16X16, g_sc_b, 52u, dec, &dr) == SQR_ERR_COLLINEAR_FINDERS)
        sc.collinear_rejected = 1u;

    /* 5. 128/128 1-bit Da'at-20 + HWM1-SL2 tamper refusal */
    hwm_daat20_t daat; hwm_sl2_t sl2;
    sqr_build_auth(msg, 180u, 53u, &daat, &sl2);
    uint8_t *db = (uint8_t *)&daat, *sb = (uint8_t *)&sl2;
    sc.tamper_tested = 128u;
    for (uint32_t bit = 0u; bit < 64u; ++bit) {
        uint32_t bi = (bit * 3u) % (uint32_t)sizeof(daat);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        db[bi] ^= m; if (!hwm_daat20_verify(&daat, SQR_DAAT_K0, SQR_DAAT_K1)) sc.tamper_caught++; db[bi] ^= m;
    }
    for (uint32_t bit = 0u; bit < 64u; ++bit) {
        uint32_t bi = (bit * 5u) % (uint32_t)sizeof(sl2);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        sb[bi] ^= m; if (!hwm_sl2_verify(&sl2, SQR_SIP_KEY, SQR_DAAT_K0, SQR_DAAT_K1)) sc.tamper_caught++; sb[bi] ^= m;
    }

    /* 6. Direct pulsar Form-Locked GRP1 selftest */
    hwm_form_unfold_report_t grp_rep;
    uint64_t grp_hash = hwm_form_selftest(&grp_rep);
    sc.grp1_form_valid = (grp_rep.valid && grp_rep.finders_verified == 3u && grp_rep.raw_lang_refused == 1u) ? 1u : 0u;

    sc.passed = (sc.mode8_clean_ok && sc.mode16_clean_ok && sc.mode16_rot90_ok &&
                 sc.mode16_occlude4_ok && sc.mode16_curved_ok && sc.mode20_180b_ok &&
                 sc.collinear_rejected && sc.tamper_caught == 128u && sc.ocp_conflicts_total == 0u &&
                 sc.pbit_slab_bytes == 237600u && sc.grp1_form_valid) ? 1u : 0u;

    uint64_t h = 0x5351523444434F52ULL ^ grp_hash;
    for (uint32_t i = 0u; i < 64u; ++i)
        h = hg_mix64(h ^ (uint64_t)(uint16_t)g_tpl256_zm[i * 4u][i * 3u] ^ ((uint64_t)g_sc_a[i * 4091u] << 16u));
    h = hg_mix64(h ^ ((uint64_t)sc.passed << 40u) ^ ((uint64_t)sc.tamper_caught << 24u) ^ (uint64_t)sc.pbit_slab_bytes);
    sc.parity_checksum64 = h;

    if (rep_out) *rep_out = sc;
    g_wasm_sc_rep = sc;
    return h;
}

SQR_EXPORT int32_t sqr_port(uint32_t cmd, uint32_t arg0, uint32_t arg1) {
    if (cmd == 0u) { sqr_selfcheck(&g_wasm_sc_rep); return g_wasm_sc_rep.passed ? SQR_OK : SQR_ERR_ARGS; }
    if (cmd == 1u) { /* encode: arg0=mode, arg1=epoch */
        uint32_t ocp = 0u;
        return sqr_encode_plate(arg0, g_wasm_payload, sqr_mode_payload_bytes(arg0), arg1, g_wasm_img, &ocp);
    }
    if (cmd == 2u) { /* decode: arg0=mode, arg1=epoch */
        return sqr_decode_plate(arg0, g_wasm_img, arg1, g_wasm_decoded, &g_wasm_dec_rep);
    }
    return SQR_ERR_ARGS;
}

SQR_EXPORT uint8_t            *sqr_wasm_img_ptr(void)              { return g_wasm_img; }
SQR_EXPORT uint8_t            *sqr_wasm_payload_ptr(void)          { return g_wasm_payload; }
SQR_EXPORT uint8_t            *sqr_wasm_decoded_ptr(void)          { return g_wasm_decoded; }
SQR_EXPORT SqrDecodeReport    *sqr_wasm_decode_report_ptr(void)    { return &g_wasm_dec_rep; }
SQR_EXPORT SqrSelfcheckReport *sqr_wasm_selfcheck_report_ptr(void) { return &g_wasm_sc_rep; }
