/*
 * omniglyph_ultraqr_core.c
 * ========================
 * Freestanding ISO C11 + 0-import wasm32-simd128 Wave D "Ultra-QR" Codec:
 *   - Mode 0 (UQR_MODE_8D_MONO_240B)  : 16x16 Grayscale 8D Octonion Spin(8) (11 b/cell -> 240 B)
 *   - Mode 1 (UQR_MODE_16D_MONO_320B) : 20x20 Grayscale 16D Gr(4,16) (10 b/cell -> 320 B)
 *   - Mode 2 (UQR_MODE_16D_RGB_512B)  : 20x20 RGB 16D Gr(6,16) 3-plane (6+6+6=18 b/cell -> 512 B!)
 *   - Mode 3 (UQR_MODE_32D_RGB_768B)  : 20x20 RGB 32D Gr(6,32) 3-plane (7+7+7=21 b/cell -> 768 B!)
 *   - Neutral black GRP1 corner finders + SE ring + 12-dot curvature rail (pure-integer Coons spline)
 *   - Subtractive CMY-to-RGB encoding so R, G, B planes decode independently with exact affine WB invariance!
 *   - Directly wired to pulsar/src/highwayman_core.c & pulsar/src/pbit_core.c (237,600 B slab).
 *   - Zero libc, zero libm, zero OpenCV, zero hot malloc, zero float, zero FMA.
 */

#include "omniglyph_ultraqr_core.h"

/* Freestanding helpers */
static void uqr_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0u; i < n; ++i) p[i] = 0u;
}
static void uqr_fill(uint8_t *dst, uint8_t val, size_t n) {
    for (size_t i = 0u; i < n; ++i) dst[i] = val;
}
static void uqr_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0u; i < n; ++i) d[i] = s[i];
}
static int32_t uqr_iabs32(int32_t x) { return x < 0 ? -x : x; }
static int64_t uqr_iabs64(int64_t x) { return x < 0 ? -x : x; }

static const uint8_t UQR_SIP_KEY[16] = {
    0x4Fu, 0x4Du, 0x4Eu, 0x49u, 0x47u, 0x4Cu, 0x59u, 0x50u,
    0x48u, 0x33u, 0x32u, 0x44u, 0x55u, 0x51u, 0x52u, 0x36u
};
static const uint64_t UQR_DAAT_K0 = 0x4F4D4E49474C5950ULL;
static const uint64_t UQR_DAAT_K1 = 0x554C545241515236ULL;

/* Static BSS workspace (zero hot malloc, bit-exact native & 0-import wasm32) */
static int                g_uqr_ready = 0;
static int16_t            g_tpl256_zm[256][UQR_TPL_PIXELS];
static uint8_t            g_tpl256_img[256][UQR_TPL_PIXELS];

/* Luminance & binarization scratchpads for finder + curvature-rail localization */
static uint8_t            g_uqr_luma[UQR_IMG_PIXELS];
static uint32_t           g_uqr_integ[(UQR_IMG_H + 1u) * (UQR_IMG_W + 1u)];
static uint8_t            g_uqr_bin[UQR_IMG_PIXELS];

/* WASM linear-memory exchange buffers */
static uint8_t            g_wasm_rgb[UQR_IMG_RGB_BYTES];
static uint8_t            g_wasm_payload[UQR_MAX_PAYLOAD];
static uint8_t            g_wasm_decoded[UQR_MAX_PAYLOAD];
static UqrDecodeReport    g_wasm_dec_rep;
static UqrSelfcheckReport g_wasm_sc_rep;

/* Selfcheck scratch plates */
static uint8_t            g_sc_a[UQR_IMG_RGB_BYTES];
static uint8_t            g_sc_b[UQR_IMG_RGB_BYTES];

/* ============================================================================
 * 1. Exact Q15 4D/8D/16D/32D Template Bank (Certified Prefix-Nested Q8⊂Q16⊂Q32)
 * ============================================================================ */

static const int16_t UQR_TAMMES_Q32[32][4] = {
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

static const int32_t UQR_CHIRAL_TWIST_Q15[4] = { 29050, 7490, 12653, 3262 };

static const int8_t UQR_CHAMPION_W32[8][4] = {
    { -38,  -8,  50,  27 },
    {   4, -26, -45,  21 },
    {   0, -49,  33, -19 },
    {  54,  -2,  25,  49 },
    { -62,   5,  -2,  -5 },
    {   6, -14,  14,  14 },
    { -13,  24,  -4,  22 },
    {  30,  21,  13,  31 },
};

static void uqr_draw_line_aa(uint8_t *buf, int32_t w, int32_t h,
                             int32_t x0_q4, int32_t y0_q4, int32_t x1_q4, int32_t y1_q4) {
    int32_t dx = x1_q4 - x0_q4;
    int32_t dy = y1_q4 - y0_q4;
    int32_t dist = uqr_iabs32(dx) > uqr_iabs32(dy) ? uqr_iabs32(dx) : uqr_iabs32(dy);
    int32_t steps = (dist >> 2) + 1;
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
                int32_t d2 = dxq * dxq + dyq * dyq;
                if (d2 < 466) {
                    int32_t val = (d2 <= 144) ? 12 : (12 + ((d2 - 144) * 243) / 322);
                    if (val < (int32_t)buf[py * w + px]) buf[py * w + px] = (uint8_t)val;
                }
            }
        }
    }
}

static void uqr_spin_frame_q15(uint32_t il, uint32_t ir, int32_t u[4], int32_t v[4]) {
    int32_t ql[4] = { UQR_TAMMES_Q32[il & 31u][0], UQR_TAMMES_Q32[il & 31u][1],
                      UQR_TAMMES_Q32[il & 31u][2], UQR_TAMMES_Q32[il & 31u][3] };
    int32_t qr_raw[4] = { UQR_TAMMES_Q32[ir & 31u][0], UQR_TAMMES_Q32[ir & 31u][1],
                          UQR_TAMMES_Q32[ir & 31u][2], UQR_TAMMES_Q32[ir & 31u][3] };
    int32_t qr[4];
    h4d_qmul_q15(qr_raw, UQR_CHIRAL_TWIST_Q15, qr);
    int32_t ql_c[4] = { ql[0], -ql[1], -ql[2], -ql[3] };
    int32_t iqr[4]  = { -qr[1], qr[0], -qr[3], qr[2] };
    h4d_qmul_q15(ql_c, qr, u);
    h4d_qmul_q15(ql_c, iqr, v);
}

UQR_EXPORT void uqr_init(void) {
    if (g_uqr_ready) return;
    enum { N_FINE = 64 };
    int32_t fx[N_FINE], fy[N_FINE], fz[N_FINE], fw[N_FINE];
    int64_t mx = 0, my = 0, mz = 0, mw = 0;

    for (uint32_t i = 0u; i < N_FINE; ++i) {
        uint32_t t1 = (i * 4u) & 255u;
        uint32_t t2 = (2u * t1) & 255u;
        uint32_t t3 = (3u * t1) & 255u;
        uint32_t t4 = (4u * t1) & 255u;
        int32_t b[8] = {
            hg_cos_q15(t1), hg_sin_q15(t1), hg_cos_q15(t2), hg_sin_q15(t2),
            hg_cos_q15(t3), hg_sin_q15(t3), hg_cos_q15(t4), hg_sin_q15(t4)
        };
        int32_t acc[4] = { 0, 0, 0, 0 };
        for (uint32_t k = 0u; k < 8u; ++k)
            for (uint32_t ax = 0u; ax < 4u; ++ax)
                acc[ax] += (b[k] * (int32_t)UQR_CHAMPION_W32[k][ax]) / 128;
        fx[i] = acc[0]; fy[i] = acc[1]; fz[i] = acc[2]; fw[i] = acc[3];
        mx += acc[0]; my += acc[1]; mz += acc[2]; mw += acc[3];
    }

    int32_t cx = (int32_t)(mx / N_FINE), cy = (int32_t)(my / N_FINE);
    int32_t cz = (int32_t)(mz / N_FINE), cw = (int32_t)(mw / N_FINE);
    uint64_t s2 = 0ULL;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        fx[i] -= cx; fy[i] -= cy; fz[i] -= cz; fw[i] -= cw;
        s2 += (uint64_t)((int64_t)fx[i]*fx[i] + (int64_t)fy[i]*fy[i] +
                         (int64_t)fz[i]*fz[i] + (int64_t)fw[i]*fw[i]);
    }
    uint32_t rms = hg_isqrt64(s2 / N_FINE);
    if (rms < 64u) rms = 64u;
    for (uint32_t i = 0u; i < N_FINE; ++i) {
        fx[i] = (int32_t)(((int64_t)fx[i] * 32768LL) / (int64_t)rms);
        fy[i] = (int32_t)(((int64_t)fy[i] * 32768LL) / (int64_t)rms);
        fz[i] = (int32_t)(((int64_t)fz[i] * 32768LL) / (int64_t)rms);
        fw[i] = (int32_t)(((int64_t)fw[i] * 32768LL) / (int64_t)rms);
    }

    for (uint32_t sym = 0u; sym < 256u; ++sym) {
        uint32_t il = (sym >> 4u) & 15u;
        uint32_t ir = sym & 15u;
        int32_t u[4], v[4];
        uqr_spin_frame_q15(il, ir, u, v);

        int32_t px[N_FINE], py[N_FINE];
        int64_t sx = 0, sy = 0;
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            px[i] = (int32_t)(((int64_t)u[0]*fx[i] + (int64_t)u[1]*fy[i] + (int64_t)u[2]*fz[i] + (int64_t)u[3]*fw[i]) / 32768LL);
            py[i] = (int32_t)(((int64_t)v[0]*fx[i] + (int64_t)v[1]*fy[i] + (int64_t)v[2]*fz[i] + (int64_t)v[3]*fw[i]) / 32768LL);
            sx += px[i]; sy += py[i];
        }
        int32_t pmx = (int32_t)(sx / N_FINE), pmy = (int32_t)(sy / N_FINE);
        int32_t max_abs = 64;
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            px[i] -= pmx; py[i] -= pmy;
            int32_t ax = uqr_iabs32(px[i]), ay = uqr_iabs32(py[i]);
            if (ax > max_abs) max_abs = ax;
            if (ay > max_abs) max_abs = ay;
        }

        uint8_t *img = g_tpl256_img[sym];
        uqr_fill(img, 255u, UQR_TPL_PIXELS);
        for (uint32_t i = 0u; i < N_FINE; ++i) {
            uint32_t j = (i + 1u) % N_FINE;
            int32_t x0 = 120 + (int32_t)(((int64_t)px[i] * 106LL) / (int64_t)max_abs);
            int32_t y0 = 120 + (int32_t)(((int64_t)py[i] * 106LL) / (int64_t)max_abs);
            int32_t x1 = 120 + (int32_t)(((int64_t)px[j] * 106LL) / (int64_t)max_abs);
            int32_t y1 = 120 + (int32_t)(((int64_t)py[j] * 106LL) / (int64_t)max_abs);
            uqr_draw_line_aa(img, (int32_t)UQR_TPL_N, (int32_t)UQR_TPL_N, x0, y0, x1, y1);
        }

        /* Matched 3x3 binomial optical-PSF pass for ZNCC template bank */
        uint8_t psf[UQR_TPL_PIXELS];
        for (int32_t y = 0; y < (int32_t)UQR_TPL_N; ++y) {
            for (int32_t x = 0; x < (int32_t)UQR_TPL_N; ++x) {
                int32_t xm = x > 0 ? x - 1 : 0;
                int32_t xp = x + 1 < (int32_t)UQR_TPL_N ? x + 1 : (int32_t)UQR_TPL_N - 1;
                int32_t ym = y > 0 ? y - 1 : 0;
                int32_t yp = y + 1 < (int32_t)UQR_TPL_N ? y + 1 : (int32_t)UQR_TPL_N - 1;
                int32_t acc = (int32_t)img[y*16 + x] * 4
                            + ((int32_t)img[y*16 + xm] + img[y*16 + xp] + img[ym*16 + x] + img[yp*16 + x]) * 2
                            + img[ym*16 + xm] + img[ym*16 + xp] + img[yp*16 + xm] + img[yp*16 + xp];
                psf[y*16 + x] = (uint8_t)((acc + 8) >> 4);
            }
        }

        int64_t sum = 0;
        for (uint32_t p_i = 0u; p_i < UQR_TPL_PIXELS; ++p_i) sum += (int64_t)psf[p_i];
        int32_t mean_q4 = (int32_t)((sum * 16LL) / (int64_t)UQR_TPL_PIXELS);
        uint64_t norm2 = 0ULL;
        int32_t diff[UQR_TPL_PIXELS];
        for (uint32_t p_i = 0u; p_i < UQR_TPL_PIXELS; ++p_i) {
            diff[p_i] = ((int32_t)psf[p_i] * 16) - mean_q4;
            norm2 += (uint64_t)((int64_t)diff[p_i] * (int64_t)diff[p_i]);
        }
        uint32_t norm = hg_isqrt64(norm2);
        if (norm < 1u) norm = 1u;
        for (uint32_t p_i = 0u; p_i < UQR_TPL_PIXELS; ++p_i)
            g_tpl256_zm[sym][p_i] = (int16_t)(((int64_t)diff[p_i] * 32768LL) / (int64_t)norm);
    }

    g_uqr_ready = 1;
}

/* ============================================================================
 * 2. Mode Specs, Checkerboard OCP & Highwayman Auth Framing
 * ============================================================================ */

typedef struct {
    uint32_t grid_n;         /* 16 or 20 */
    uint32_t tile_n;         /* 4 or 5 */
    uint32_t n_channels;     /* 1 (mono) or 3 (RGB) */
    uint32_t loop_bits;      /* 6 (64 syms/parity) or 7 (128 syms/parity) */
    uint32_t mod_bits;       /* 4 (8D mono), 3 (16D mono), or 0 (RGB) */
    uint32_t bits_per_cell;  /* 11, 10, 18, or 21 */
    uint32_t shard_bytes;    /* 21, 30, 55, or 65 */
    uint32_t crc_bits;       /* 8, 8, 8, or 5 */
    uint32_t payload_bytes;  /* 240, 320, 512, or 768 */
    int32_t  grid_x0;        /* 80 or 76 */
    int32_t  cell_px;        /* 22 or 18 */
} UqrModeSpec;

static UqrModeSpec uqr_get_mode_spec(uint32_t mode) {
    UqrModeSpec s;
    if (mode == UQR_MODE_8D_MONO_240B) {
        s.grid_n = 16u; s.tile_n = 4u; s.n_channels = 1u; s.loop_bits = 7u; s.mod_bits = 4u;
        s.bits_per_cell = 11u; s.shard_bytes = 21u; s.crc_bits = 8u; s.payload_bytes = 240u;
        s.grid_x0 = 80; s.cell_px = 22;
    } else if (mode == UQR_MODE_16D_MONO_320B) {
        s.grid_n = 20u; s.tile_n = 5u; s.n_channels = 1u; s.loop_bits = 7u; s.mod_bits = 3u;
        s.bits_per_cell = 10u; s.shard_bytes = 30u; s.crc_bits = 10u; s.payload_bytes = 320u;
        s.grid_x0 = 76; s.cell_px = 18;
    } else if (mode == UQR_MODE_16D_RGB_512B) {
        s.grid_n = 20u; s.tile_n = 5u; s.n_channels = 3u; s.loop_bits = 6u; s.mod_bits = 0u;
        s.bits_per_cell = 18u; s.shard_bytes = 55u; s.crc_bits = 10u; s.payload_bytes = 512u;
        s.grid_x0 = 76; s.cell_px = 18;
    } else {
        s.grid_n = 20u; s.tile_n = 5u; s.n_channels = 3u; s.loop_bits = 7u; s.mod_bits = 0u;
        s.bits_per_cell = 21u; s.shard_bytes = 65u; s.crc_bits = 5u; s.payload_bytes = 768u;
        s.grid_x0 = 76; s.cell_px = 18;
    }
    return s;
}

UQR_EXPORT uint32_t uqr_mode_payload_bytes(uint32_t mode) {
    return uqr_get_mode_spec(mode).payload_bytes;
}

/* Checkerboard OCP mapping guaranteeing 0 adjacent pbit bank conflicts for both 6-bit & 7-bit planes!
 *   even (r+c)%2==0 -> banks {0..3}, odd -> banks {4..7}
 *   loop_bits=6 -> 64 values/parity mapped into 128 high-distance symbols (stride 2 across 256!)
 *   loop_bits=7 -> 128 values/parity mapped across all 256 symbols! */
static uint8_t uqr_val_to_sym(uint8_t val, uint32_t r, uint32_t c, uint32_t loop_bits) {
    uint32_t parity = (r + c) & 1u;
    if (loop_bits == 6u) {
        uint32_t v6 = val & 63u;
        return (uint8_t)(((v6 >> 2u) * 16u) + (parity ? 4u : 0u) + (v6 & 3u));
    }
    uint32_t v7 = val & 127u;
    return (uint8_t)(((v7 >> 2u) * 8u) + (parity ? 4u : 0u) + (v7 & 3u));
}

static uint8_t uqr_sym_to_val(uint8_t sym, uint32_t loop_bits) {
    if (loop_bits == 6u) return (uint8_t)(((sym >> 4u) * 4u) + (sym & 3u));
    return (uint8_t)(((sym >> 3u) * 4u) + (sym & 3u));
}

static uint16_t uqr_shard_crc(const uint8_t *buf, uint32_t n_bytes, uint32_t s_idx, uint32_t crc_bits) {
    uint32_t h = 0x55515236u ^ (s_idx * 0x9E3779B1u);
    for (uint32_t i = 0u; i < n_bytes; ++i)
        h = hg_arx_mix32(h, (uint32_t)buf[i], 0x85EBCA6Bu ^ i);
    uint32_t mask = (1u << crc_bits) - 1u;
    return (uint16_t)(h & mask);
}

static void uqr_pack_shard_cells(const uint8_t *shard_bytes, uint32_t n_bytes, uint16_t crc,
                                 uint32_t crc_bits, uint32_t n_cells, uint32_t bits_per_cell,
                                 uint32_t *out_cell_vals) {
    uint32_t bit_pos = 0u;
    for (uint32_t k = 0u; k < n_cells; ++k) {
        uint32_t v = 0u;
        for (uint32_t b = 0u; b < bits_per_cell; ++b) {
            uint32_t bit = 0u;
            uint32_t total_data_bits = n_bytes * 8u;
            if (bit_pos < total_data_bits) {
                bit = (shard_bytes[bit_pos >> 3u] >> (bit_pos & 7u)) & 1u;
            } else if (bit_pos < total_data_bits + crc_bits) {
                bit = ((uint32_t)crc >> (bit_pos - total_data_bits)) & 1u;
            }
            v |= (bit << b);
            bit_pos++;
        }
        out_cell_vals[k] = v;
    }
}

static void uqr_unpack_shard_cells(const uint32_t *cell_vals, uint32_t n_cells, uint32_t bits_per_cell,
                                   uint8_t *out_bytes, uint32_t n_bytes, uint32_t crc_bits,
                                   uint16_t *out_crc) {
    uqr_zero(out_bytes, n_bytes);
    uint32_t crc_acc = 0u;
    uint32_t bit_pos = 0u;
    uint32_t total_data_bits = n_bytes * 8u;
    for (uint32_t k = 0u; k < n_cells; ++k) {
        uint32_t v = cell_vals[k];
        for (uint32_t b = 0u; b < bits_per_cell; ++b) {
            uint32_t bit = (v >> b) & 1u;
            if (bit_pos < total_data_bits) {
                if (bit) out_bytes[bit_pos >> 3u] |= (uint8_t)(1u << (bit_pos & 7u));
            } else if (bit_pos < total_data_bits + crc_bits) {
                if (bit) crc_acc |= (1u << (bit_pos - total_data_bits));
            }
            bit_pos++;
        }
    }
    if (out_crc) *out_crc = (uint16_t)crc_acc;
}

static inline void uqr_store_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8u) & 0xFFu);
    p[2] = (uint8_t)((v >> 16u) & 0xFFu);
    p[3] = (uint8_t)((v >> 24u) & 0xFFu);
}

static void uqr_build_auth(const uint8_t *payload, uint32_t len, uint32_t epoch,
                           hwm_daat20_t *daat_out, hwm_sl2_t *sl2_out) {
    uint8_t digest32[32];
    hwm_sha256(payload, len, digest32);

    hwm_daat20_t d;
    uqr_zero(&d, sizeof(d));
    d.magic     = HWM_MAGIC_DAAT;
    d.tag       = 0x66u; /* Wave D OmniGlyph-ND Ultra-QR */
    d.arity     = 16u;
    d.ref_id    = hg_load_u32_le(digest32 + 4u);
    d.epoch     = epoch;
    d.payload32 = hg_load_u32_le(digest32);
    hwm_daat20_seal(&d, UQR_DAAT_K0, UQR_DAAT_K1);
    if (daat_out) *daat_out = d;

    hwm_sl2_t sl2;
    uqr_zero(&sl2, sizeof(sl2));
    sl2.magic        = HWM_MAGIC_HWM1;
    sl2.signed_epoch = (int32_t)epoch;
    sl2.q            = 23u;
    sl2.p            = 41u;
    sl2.a            = 1u;
    sl2.b            = 0u;
    sl2.c            = 0u;
    sl2.d            = 1u;
    sl2.policy_u64   = 0x4F4D4E494E443036ULL;
    sl2.wave_id      = 6u;
    uqr_copy(sl2.state_root, digest32, 32u);
    hwm_sl2_seal(&sl2, UQR_SIP_KEY, UQR_DAAT_K0, UQR_DAAT_K1);
    if (sl2_out) *sl2_out = sl2;
}

static void uqr_draw_disk_rgb(uint8_t *rgb, int32_t cx, int32_t cy, int32_t rad, uint8_t col) {
    int32_t r2 = rad * rad;
    int32_t y0 = cy - rad; if (y0 < 0) y0 = 0;
    int32_t y1 = cy + rad; if (y1 >= (int32_t)UQR_IMG_H) y1 = (int32_t)UQR_IMG_H - 1;
    int32_t x0 = cx - rad; if (x0 < 0) x0 = 0;
    int32_t x1 = cx + rad; if (x1 >= (int32_t)UQR_IMG_W) x1 = (int32_t)UQR_IMG_W - 1;
    for (int32_t y = y0; y <= y1; ++y) {
        int32_t dy = y - cy;
        for (int32_t x = x0; x <= x1; ++x) {
            int32_t dx = x - cx;
            if (dx * dx + dy * dy <= r2) {
                size_t idx = (size_t)(y * (int32_t)UQR_IMG_W + x) * 3u;
                rgb[idx] = col; rgb[idx + 1u] = col; rgb[idx + 2u] = col;
            }
        }
    }
}

static void uqr_draw_finder_ring_rgb(uint8_t *rgb, int32_t cx, int32_t cy, int32_t ro, int32_t rm, int32_t ri) {
    uqr_draw_disk_rgb(rgb, cx, cy, ro, 16u);
    uqr_draw_disk_rgb(rgb, cx, cy, rm, 250u);
    uqr_draw_disk_rgb(rgb, cx, cy, ri, 16u);
}

/* Blit one 16x16 template into a specific RGB channel (ch=0,1,2) or all 3 channels (ch=-1 for mono!) */
static void uqr_blit_tpl_channel(uint8_t *rgb, const uint8_t *tpl, int32_t ox, int32_t oy,
                                 int32_t inner_px, int ch) {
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
            uint8_t v = (uint8_t)((top * (16 - fy) + bot * fy + 128) >> 8);
            size_t p = (size_t)((oy + dy) * (int32_t)UQR_IMG_W + (ox + dx)) * 3u;
            if (ch < 0) {
                rgb[p] = v; rgb[p + 1u] = v; rgb[p + 2u] = v;
            } else {
                rgb[p + (size_t)ch] = v;
            }
        }
    }
}

/* Draw orthogonal modulation corner dots (NW, NE, SW, SE) for 8D-Mono (4 bits) & 16D-Mono (3 bits) */
static void uqr_draw_mod_dots(uint8_t *rgb, int32_t cell_x0, int32_t cell_y0, int32_t cell_px,
                              uint32_t mod_val, uint32_t mod_bits) {
    /* 4 safe corner squares inside cell margin: NW, NE, SW, SE */
    int32_t cpos[4][2] = {
        { cell_x0 + 2,           cell_y0 + 2 },
        { cell_x0 + cell_px - 3, cell_y0 + 2 },
        { cell_x0 + 2,           cell_y0 + cell_px - 3 },
        { cell_x0 + cell_px - 3, cell_y0 + cell_px - 3 }
    };
    for (uint32_t b = 0u; b < mod_bits; ++b) {
        if (((mod_val >> b) & 1u) != 0u) {
            int32_t cx = cpos[b][0], cy = cpos[b][1];
            for (int32_t dy = -1; dy <= 1; ++dy) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    size_t p = (size_t)((cy + dy) * (int32_t)UQR_IMG_W + (cx + dx)) * 3u;
                    rgb[p] = 12u; rgb[p + 1u] = 12u; rgb[p + 2u] = 12u;
                }
            }
        }
    }
}

UQR_EXPORT int32_t uqr_encode_plate(uint32_t mode,
                                    const uint8_t *payload,
                                    uint32_t payload_len,
                                    uint32_t epoch,
                                    uint8_t out_rgb[UQR_IMG_RGB_BYTES],
                                    uint32_t *out_ocp_conflicts) {
    if (!payload || !out_rgb || mode > UQR_MODE_32D_RGB_768B) return UQR_ERR_ARGS;
    if (!g_uqr_ready) uqr_init();
    UqrModeSpec ms = uqr_get_mode_spec(mode);
    if (payload_len != ms.payload_bytes) return UQR_ERR_ARGS;

    /* 1. Build authenticated block + N2 XOR whitening + RS [16,12,5] 4-shard parity */
    hwm_daat20_t daat;
    hwm_sl2_t sl2;
    uqr_build_auth(payload, ms.payload_bytes, epoch, &daat, &sl2);

    uint8_t data_block[800];
    uqr_zero(data_block, sizeof(data_block));
    uqr_copy(data_block, payload, ms.payload_bytes);
    uqr_store_u32_le(data_block + ms.payload_bytes,      daat.mac32);
    uqr_store_u32_le(data_block + ms.payload_bytes + 4u, hg_load_u32_le(sl2.siphash128));

    uint8_t rs_buf[16][68];
    uint8_t *shards[16];
    uqr_zero(rs_buf, sizeof(rs_buf));
    uint32_t mask_seed = 0x5551524Du ^ (epoch * 0x9E3779B1u) ^ (mode * 0x85EBCA6Bu);
    for (uint32_t s = 0u; s < 16u; ++s) shards[s] = rs_buf[s];
    for (uint32_t s = 0u; s < 12u; ++s) {
        for (uint32_t j = 0u; j < ms.shard_bytes; ++j) {
            uint32_t idx = s * ms.shard_bytes + j;
            uint8_t m = (uint8_t)(hg_arx_mix32(mask_seed, idx, 0xA5A55A5Au) & 0xFFu);
            rs_buf[s][j] = (uint8_t)(data_block[idx] ^ m);
        }
    }
    hwm_rs_encode16(shards, ms.shard_bytes);

    /* 2. Map all 16 shards into checkerboard OCP symbols + verify 0 adjacent bank conflicts */
    uint8_t grid_sym[3][20][20];
    uint8_t grid_mod[20][20];
    uqr_zero(grid_sym, sizeof(grid_sym));
    uqr_zero(grid_mod, sizeof(grid_mod));

    uint32_t n_cells = ms.tile_n * ms.tile_n;
    for (uint32_t s = 0u; s < 16u; ++s) {
        uint16_t crc = uqr_shard_crc(rs_buf[s], ms.shard_bytes, s, ms.crc_bits);
        uint32_t cell_vals[25];
        uqr_pack_shard_cells(rs_buf[s], ms.shard_bytes, crc, ms.crc_bits, n_cells, ms.bits_per_cell, cell_vals);
        uint32_t tr = (s >> 2u) * ms.tile_n;
        uint32_t tc = (s & 3u) * ms.tile_n;
        uint32_t k = 0u;
        for (uint32_t dr = 0u; dr < ms.tile_n; ++dr) {
            for (uint32_t dc = 0u; dc < ms.tile_n; ++dc) {
                uint32_t r = tr + dr, c = tc + dc;
                uint32_t cv = cell_vals[k++];
                if (ms.n_channels == 1u) {
                    uint8_t lv = (uint8_t)(cv & ((1u << ms.loop_bits) - 1u));
                    grid_sym[0][r][c] = uqr_val_to_sym(lv, r, c, ms.loop_bits);
                    grid_mod[r][c] = (uint8_t)((cv >> ms.loop_bits) & ((1u << ms.mod_bits) - 1u));
                } else {
                    uint32_t lmask = (1u << ms.loop_bits) - 1u;
                    for (uint32_t ch = 0u; ch < 3u; ++ch) {
                        uint8_t lv = (uint8_t)((cv >> (ch * ms.loop_bits)) & lmask);
                        grid_sym[ch][r][c] = uqr_val_to_sym(lv, r, c, ms.loop_bits);
                    }
                }
            }
        }
    }

    uint32_t conflicts = 0u;
    for (uint32_t ch = 0u; ch < ms.n_channels; ++ch) {
        for (uint32_t r = 0u; r < ms.grid_n; ++r) {
            for (uint32_t c = 0u; c < ms.grid_n; ++c) {
                uint32_t b = grid_sym[ch][r][c] & 7u;
                if (c + 1u < ms.grid_n && b == (grid_sym[ch][r][c + 1u] & 7u)) conflicts++;
                if (r + 1u < ms.grid_n && b == (grid_sym[ch][r + 1u][c] & 7u)) conflicts++;
            }
        }
    }
    if (out_ocp_conflicts) *out_ocp_conflicts = conflicts;

    /* 3. Render canonical 512x512 RGB plate: neutral black GRP1 finders + 12-dot curvature rail */
    uqr_fill(out_rgb, 255u, UQR_IMG_RGB_BYTES);
    uqr_draw_finder_ring_rgb(out_rgb, UQR_FINDER_NW_X, UQR_FINDER_NW_Y, 27, 18, 11);
    uqr_draw_finder_ring_rgb(out_rgb, UQR_FINDER_NE_X, UQR_FINDER_NE_Y, 27, 18, 11);
    uqr_draw_finder_ring_rgb(out_rgb, UQR_FINDER_SW_X, UQR_FINDER_SW_Y, 27, 18, 11);
    uqr_draw_finder_ring_rgb(out_rgb, UQR_FINDER_SE_X, UQR_FINDER_SE_Y, 25, 17,  7);

    uqr_draw_disk_rgb(out_rgb, 256, 42,  6, 14u);
    uqr_draw_disk_rgb(out_rgb, 256, 470, 6, 14u);
    uqr_draw_disk_rgb(out_rgb, 42,  256, 6, 14u);
    uqr_draw_disk_rgb(out_rgb, 470, 256, 6, 14u);
    static const int32_t rail_pos[2] = { 149, 363 };
    for (int i = 0; i < 2; ++i) {
        uqr_draw_disk_rgb(out_rgb, rail_pos[i], 42,  4, 18u);
        uqr_draw_disk_rgb(out_rgb, rail_pos[i], 470, 4, 18u);
        uqr_draw_disk_rgb(out_rgb, 42,  rail_pos[i], 4, 18u);
        uqr_draw_disk_rgb(out_rgb, 470, rail_pos[i], 4, 18u);
    }

    /* 4. Blit all cells (mono loop+corner-mod OR 3-plane subtractive CMY-to-RGB!) */
    for (uint32_t r = 0u; r < ms.grid_n; ++r) {
        for (uint32_t c = 0u; c < ms.grid_n; ++c) {
            int32_t cx0 = ms.grid_x0 + (int32_t)c * ms.cell_px;
            int32_t cy0 = ms.grid_x0 + (int32_t)r * ms.cell_px;
            if (ms.n_channels == 1u) {
                /* Inset loop by 3 px when corner-modulation dots are present so loop & dots NEVER touch! */
                int32_t pad = 3;
                int32_t inner = ms.cell_px - 2 * pad;
                uqr_blit_tpl_channel(out_rgb, g_tpl256_img[grid_sym[0][r][c]], cx0 + pad, cy0 + pad, inner, -1);
                uqr_draw_mod_dots(out_rgb, cx0, cy0, ms.cell_px, grid_mod[r][c], ms.mod_bits);
            } else {
                int32_t inner = ms.cell_px - 2;
                for (int ch = 0; ch < 3; ++ch) {
                    uqr_blit_tpl_channel(out_rgb, g_tpl256_img[grid_sym[ch][r][c]], cx0 + 1, cy0 + 1, inner, ch);
                }
            }
        }
    }
    return UQR_OK;
}

/* ============================================================================
 * 3. Whole-Plate Finder Detector + Heckbert Homography + Coons-Patch Spline
 * ============================================================================ */

typedef struct {
    int64_t  sum_x_q4, sum_y_q4, sum_span, sum_dc;
    uint32_t hits;
    int32_t  cx_q4, cy_q4, avg_span, dc_ratio_q10;
} UqrRingCluster;

static int uqr_check_ray_ring(const uint8_t *bin, int32_t cx, int32_t cy,
                              int32_t dx, int32_t dy, int32_t *span_out, int32_t *dc_out,
                              int32_t *rw_out, int32_t *rd_out) {
    if (!bin[cy * (int32_t)UQR_IMG_W + cx]) return 0;
    int32_t rp[3] = {0, 0, 0}, rn[3] = {0, 0, 0};
    for (int dir = 0; dir < 2; ++dir) {
        int32_t sx = dir == 0 ? dx : -dx, sy = dir == 0 ? dy : -dy;
        int32_t *rr = dir == 0 ? rp : rn;
        int32_t x = cx, y = cy, st = 0;
        for (int step = 1; step <= 48; ++step) {
            x += sx; y += sy;
            if (x < 0 || x >= (int32_t)UQR_IMG_W || y < 0 || y >= (int32_t)UQR_IMG_H) break;
            uint8_t d = bin[y * (int32_t)UQR_IMG_W + x];
            if (st == 0) { if (d) rr[0]++; else { st = 1; rr[1] = 1; } }
            else if (st == 1) { if (!d) rr[1]++; else { st = 2; rr[2] = 1; } }
            else { if (d) rr[2]++; else break; }
        }
        if (st < 2 || rr[1] < 2 || rr[2] < 2) return 0;
    }
    int32_t dc = rp[0] + rn[0] + 1;
    int32_t wp = rp[1], wn = rn[1], dp = rp[2], dn = rn[2];
    int32_t span = dc + wp + wn + dp + dn;
    int32_t min_span = (dx != 0 && dy != 0) ? 14 : 21;
    if (span < min_span || span > 96) return 0;
    if (uqr_iabs32(rp[0] - rn[0]) > (dc / 2 + 2)) return 0;
    if (uqr_iabs32(wp - wn) > (span / 4 + 3)) return 0;
    if (uqr_iabs32(dp - dn) > (span / 4 + 3)) return 0;
    if (dc * 10 < span || dc * 5 > span * 3) return 0;
    if ((wp + wn) * 7 < span || (wp + wn) * 5 > span * 3) return 0;
    if ((dp + dn) * 7 < span || (dp + dn) * 5 > span * 3) return 0;
    if (span_out) *span_out = span;
    if (dc_out) *dc_out = dc;
    if (rw_out) *rw_out = (2 * dc + wp + wn) >> 2;
    if (rd_out) *rd_out = (2 * dc + 2 * (wp + wn) + dp + dn) >> 2;
    return 1;
}

static int uqr_verify_ring_ellipse(const uint8_t *bin, int32_t cx, int32_t cy,
                                   int32_t rx_w, int32_t ry_w, int32_t rx_d, int32_t ry_d,
                                   int32_t rx_q, int32_t ry_q) {
    static const int16_t c16[16] = {
        256, 237, 181, 98, 0, -98, -181, -237, -256,-237,-181,-98, 0, 98, 181, 237
    };
    static const int16_t s16[16] = {
        0, 98, 181, 237, 256, 237, 181, 98, 0,-98,-181,-237,-256,-237,-181,-98
    };
    int32_t c_dark = 0;
    for (int32_t dy = -1; dy <= 1; ++dy)
        for (int32_t dx = -1; dx <= 1; ++dx)
            c_dark += bin[(cy + dy) * (int32_t)UQR_IMG_W + (cx + dx)];
    if (c_dark < 7) return 0;

    int32_t w_ok = 0, d_ok = 0, q_ok = 0;
    for (int k = 0; k < 16; ++k) {
        int32_t wx = cx + ((rx_w * c16[k] + 128) >> 8), wy = cy + ((ry_w * s16[k] + 128) >> 8);
        int32_t dx = cx + ((rx_d * c16[k] + 128) >> 8), dy = cy + ((ry_d * s16[k] + 128) >> 8);
        int32_t qx = cx + ((rx_q * c16[k] + 128) >> 8), qy = cy + ((ry_q * s16[k] + 128) >> 8);
        if (wx < 0 || wx >= (int32_t)UQR_IMG_W || wy < 0 || wy >= (int32_t)UQR_IMG_H) return 0;
        if (dx < 0 || dx >= (int32_t)UQR_IMG_W || dy < 0 || dy >= (int32_t)UQR_IMG_H) return 0;
        if (!bin[wy * (int32_t)UQR_IMG_W + wx]) w_ok++;
        if ( bin[dy * (int32_t)UQR_IMG_W + dx]) d_ok++;
        if (qx < 0 || qx >= (int32_t)UQR_IMG_W || qy < 0 || qy >= (int32_t)UQR_IMG_H) q_ok++;
        else if (!bin[qy * (int32_t)UQR_IMG_W + qx]) q_ok++;
    }
    return (w_ok >= 11 && d_ok >= 11 && q_ok >= 11) ? 1 : 0;
}

static void uqr_build_adaptive_binary_from_rgb(const uint8_t *rgb) {
    for (uint32_t i = 0u; i < UQR_IMG_PIXELS; ++i) {
        uint32_t r = rgb[i * 3u], g = rgb[i * 3u + 1u], b = rgb[i * 3u + 2u];
        g_uqr_luma[i] = (uint8_t)((r + 2u * g + b) >> 2u);
    }
    const int32_t W = (int32_t)UQR_IMG_W, H = (int32_t)UQR_IMG_H, S = W + 1;
    for (int32_t x = 0; x <= W; ++x) g_uqr_integ[x] = 0u;
    for (int32_t y = 1; y <= H; ++y) {
        uint32_t rs = 0u;
        g_uqr_integ[y * S] = 0u;
        for (int32_t x = 1; x <= W; ++x) {
            rs += (uint32_t)g_uqr_luma[(y - 1) * W + (x - 1)];
            g_uqr_integ[y * S + x] = g_uqr_integ[(y - 1) * S + x] + rs;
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
            uint32_t sum = g_uqr_integ[y1 * S + x1] - g_uqr_integ[y0 * S + x1]
                         - g_uqr_integ[y1 * S + x0] + g_uqr_integ[y0 * S + x0];
            uint32_t mean = sum / area;
            uint32_t px = (uint32_t)g_uqr_luma[y * W + x];
            g_uqr_bin[y * W + x] = (px + 10u < mean && px * 100u < mean * 91u) ? 1u : 0u;
        }
    }
}

static void uqr_refine_center_q4(const uint8_t *bin, int32_t *cx_q4, int32_t *cy_q4, int32_t rad_px) {
    int32_t cx = (*cx_q4 + 8) >> 4, cy = (*cy_q4 + 8) >> 4;
    if (rad_px < 3) rad_px = 3;
    if (rad_px > 14) rad_px = 14;
    int32_t r2 = rad_px * rad_px;
    int64_t sx = 0, sy = 0, cnt = 0;
    for (int32_t dy = -rad_px; dy <= rad_px; ++dy) {
        int32_t y = cy + dy;
        if (y < 0 || y >= (int32_t)UQR_IMG_H) continue;
        for (int32_t dx = -rad_px; dx <= rad_px; ++dx) {
            if (dx * dx + dy * dy > r2) continue;
            int32_t x = cx + dx;
            if (x < 0 || x >= (int32_t)UQR_IMG_W) continue;
            if (bin[y * (int32_t)UQR_IMG_W + x]) {
                sx += (int64_t)x * 16LL; sy += (int64_t)y * 16LL; cnt++;
            }
        }
    }
    if (cnt > 0) { *cx_q4 = (int32_t)(sx / cnt); *cy_q4 = (int32_t)(sy / cnt); }
}

typedef struct {
    int64_t a, b, c, d, e, f, g, h;
    int32_t dt_x, dt_y, db_x, db_y, dl_x, dl_y, dr_x, dr_y;
    int     spline_active;
    int     valid;
} UqrWarpQ20;

static UqrWarpQ20 uqr_solve_homog(int32_t nw_x, int32_t nw_y, int32_t ne_x, int32_t ne_y,
                                  int32_t sw_x, int32_t sw_y, int32_t se_x, int32_t se_y, int use_4pt) {
    UqrWarpQ20 W;
    uqr_zero(&W, sizeof(W));
    int64_t x0 = nw_x, y0 = nw_y, x1 = ne_x, y1 = ne_y, x2 = sw_x, y2 = sw_y, x3 = se_x, y3 = se_y;
    int64_t gq = 0, hq = 0;
    if (use_4pt) {
        int64_t dx1 = x1 - x3, dy1 = y1 - y3, dx2 = x2 - x3, dy2 = y2 - y3;
        int64_t sx = x0 - x1 + x3 - x2, sy = y0 - y1 + y3 - y2;
        int64_t det = dx1 * dy2 - dx2 * dy1;
        if (uqr_iabs64(det) > 1000LL) {
            gq = ((sx * dy2 - sy * dx2) * 1048576LL) / det;
            hq = ((dx1 * sy - dy1 * sx) * 1048576LL) / det;
            if (uqr_iabs64(gq) > 700000LL || uqr_iabs64(hq) > 700000LL) { gq = 0; hq = 0; }
        }
    }
    W.g = gq; W.h = hq;
    W.a = (x1 - x0) * 1048576LL + gq * x1; W.b = (x2 - x0) * 1048576LL + hq * x2; W.c = x0 * 1048576LL;
    W.d = (y1 - y0) * 1048576LL + gq * y1; W.e = (y2 - y0) * 1048576LL + hq * y2; W.f = y0 * 1048576LL;
    W.valid = 1;
    return W;
}

static void uqr_eval_homog_q4(const UqrWarpQ20 *W, int64_t u_q16, int64_t v_q16, int32_t *ox_q4, int32_t *oy_q4) {
    int64_t den = 68719476736LL + W->g * u_q16 + W->h * v_q16;
    if (den <= 1024LL) { *ox_q4 = -16; *oy_q4 = -16; return; }
    int64_t nx = (W->a >> 4) * (u_q16 >> 4) + (W->b >> 4) * (v_q16 >> 4) + (W->c << 8);
    int64_t ny = (W->d >> 4) * (u_q16 >> 4) + (W->e >> 4) * (v_q16 >> 4) + (W->f << 8);
    int64_t ds = den >> 8;
    if (ds <= 1LL) { *ox_q4 = -16; *oy_q4 = -16; return; }
    int32_t xq = (int32_t)(nx / ds), yq = (int32_t)(ny / ds);
    if (W->spline_active) {
        int64_t bu = (4LL * u_q16 * (65536LL - u_q16)) >> 16;
        int64_t bv = (4LL * v_q16 * (65536LL - v_q16)) >> 16;
        int64_t tb_x = ((int64_t)W->dt_x * (65536LL - v_q16) + (int64_t)W->db_x * v_q16) >> 16;
        int64_t tb_y = ((int64_t)W->dt_y * (65536LL - v_q16) + (int64_t)W->db_y * v_q16) >> 16;
        int64_t lr_x = ((int64_t)W->dl_x * (65536LL - u_q16) + (int64_t)W->dr_x * u_q16) >> 16;
        int64_t lr_y = ((int64_t)W->dl_y * (65536LL - u_q16) + (int64_t)W->dr_y * u_q16) >> 16;
        xq += (int32_t)((bu * tb_x + bv * lr_x) >> 16);
        yq += (int32_t)((bu * tb_y + bv * lr_y) >> 16);
    }
    *ox_q4 = xq; *oy_q4 = yq;
}

static int32_t uqr_fit_coons_rail(const uint8_t *bin, UqrWarpQ20 *W) {
    static const int64_t uv[4][2] = { {32768, 0}, {32768, 65536}, {0, 32768}, {65536, 32768} };
    int32_t *dx_p[4] = { &W->dt_x, &W->db_x, &W->dl_x, &W->dr_x };
    int32_t *dy_p[4] = { &W->dt_y, &W->db_y, &W->dl_y, &W->dr_y };
    int32_t max_def_px = 0;

    for (int e = 0; e < 4; ++e) {
        int32_t px_q4 = 0, py_q4 = 0;
        uqr_eval_homog_q4(W, uv[e][0], uv[e][1], &px_q4, &py_q4);
        int32_t cx = px_q4 >> 4, cy = py_q4 >> 4;
        int32_t best_score = 0, bx = cx, by = cy;
        for (int32_t dy = -22; dy <= 22; dy += 2) {
            int32_t y = cy + dy;
            if (y < 6 || y >= (int32_t)UQR_IMG_H - 6) continue;
            for (int32_t dx = -22; dx <= 22; dx += 2) {
                int32_t x = cx + dx;
                if (x < 6 || x >= (int32_t)UQR_IMG_W - 6) continue;
                if (!bin[y * (int32_t)UQR_IMG_W + x]) continue;
                int32_t inner = 0, ring = 0;
                for (int32_t ky = -3; ky <= 3; ++ky)
                    for (int32_t kx = -3; kx <= 3; ++kx)
                        inner += bin[(y + ky) * (int32_t)UQR_IMG_W + (x + kx)];
                for (int32_t ky = -7; ky <= 7; ky += 7)
                    for (int32_t kx = -7; kx <= 7; kx += 7)
                        if (kx != 0 || ky != 0)
                            ring += bin[(y + ky) * (int32_t)UQR_IMG_W + (x + kx)];
                if (inner >= 12 && ring <= 1) {
                    int32_t sc = inner * 8 - (uqr_iabs32(dx) + uqr_iabs32(dy)) * 12;
                    if (sc > best_score) { best_score = sc; bx = x; by = y; }
                }
            }
        }
        if (best_score > 0) {
            int32_t fx = bx * 16, fy = by * 16;
            uqr_refine_center_q4(bin, &fx, &fy, 7);
            int32_t ddx = fx - px_q4, ddy = fy - py_q4;
            int32_t mag_px = (uqr_iabs32(ddx) > uqr_iabs32(ddy) ? uqr_iabs32(ddx) : uqr_iabs32(ddy)) >> 4;
            if (mag_px <= 22) {
                *dx_p[e] = ddx; *dy_p[e] = ddy;
                if (mag_px > max_def_px) max_def_px = mag_px;
            }
        }
    }
    if (max_def_px >= 3) W->spline_active = 1;
    return max_def_px;
}

static uint8_t uqr_sample_channel_q4(const uint8_t *rgb, const UqrWarpQ20 *W,
                                     int32_t u_q4, int32_t v_q4, int ch) {
    int64_t u_q16 = ((int64_t)(u_q4 - UQR_FINDER_NW_X * 16) * 4096LL) / 428LL;
    int64_t v_q16 = ((int64_t)(v_q4 - UQR_FINDER_NW_Y * 16) * 4096LL) / 428LL;
    int32_t ox_q4 = 0, oy_q4 = 0;
    uqr_eval_homog_q4(W, u_q16, v_q16, &ox_q4, &oy_q4);
    int32_t ix = ox_q4 >> 4, iy = oy_q4 >> 4;
    int32_t fx = ox_q4 & 15, fy = oy_q4 & 15;
    if (ix < 0 || ix >= (int32_t)UQR_IMG_W - 1 || iy < 0 || iy >= (int32_t)UQR_IMG_H - 1) return 255u;
    size_t i00 = (size_t)(iy * (int32_t)UQR_IMG_W + ix) * 3u + (size_t)ch;
    size_t i10 = i00 + 3u;
    size_t i01 = i00 + (size_t)UQR_IMG_W * 3u;
    size_t i11 = i01 + 3u;
    int32_t top = (int32_t)rgb[i00] * (16 - fx) + (int32_t)rgb[i10] * fx;
    int32_t bot = (int32_t)rgb[i01] * (16 - fx) + (int32_t)rgb[i11] * fx;
    int32_t val = (top * (16 - fy) + bot * fy + 128) >> 8;
    return (uint8_t)(val < 0 ? 0 : (val > 255 ? 255 : val));
}

static uint8_t uqr_decode_plane_at(const uint8_t *rgb, const UqrWarpQ20 *W, const UqrModeSpec *ms,
                                   uint32_t r, uint32_t c, int ch, int32_t pad,
                                   int32_t off_x_q4, int32_t off_y_q4,
                                   int32_t *best_z_out, uint8_t *sec_sym_out, int32_t *sec_z_out,
                                   uint8_t *thr_sym_out, int32_t *thr_z_out) {
    int32_t inner_px = ms->cell_px - 2 * pad;
    int32_t ox_q4 = (ms->grid_x0 + (int32_t)c * ms->cell_px + pad) * 16 + off_x_q4;
    int32_t oy_q4 = (ms->grid_x0 + (int32_t)r * ms->cell_px + pad) * 16 + off_y_q4;

    uint8_t patch[UQR_TPL_PIXELS];
    int64_t sum = 0;
    for (int32_t dy = 0; dy < 16; ++dy) {
        int32_t v_q4 = oy_q4 + (dy * (inner_px - 1) * 16 + 7) / 15;
        for (int32_t dx = 0; dx < 16; ++dx) {
            int32_t u_q4 = ox_q4 + (dx * (inner_px - 1) * 16 + 7) / 15;
            uint8_t px = uqr_sample_channel_q4(rgb, W, u_q4, v_q4, ch);
            patch[dy * 16 + dx] = px;
            sum += (int64_t)px;
        }
    }

    int32_t mean_q4 = (int32_t)((sum * 16LL) / (int64_t)UQR_TPL_PIXELS);
    int32_t diff[UQR_TPL_PIXELS];
    uint64_t norm2 = 0ULL;
    for (uint32_t i = 0u; i < UQR_TPL_PIXELS; ++i) {
        diff[i] = ((int32_t)patch[i] * 16) - mean_q4;
        norm2 += (uint64_t)((int64_t)diff[i] * (int64_t)diff[i]);
    }
    uint32_t norm = hg_isqrt64(norm2);
    if (norm < 500u) {
        uint8_t zsym = uqr_val_to_sym(0u, r, c, ms->loop_bits);
        if (best_z_out) *best_z_out = 0;
        if (sec_sym_out) *sec_sym_out = zsym;
        if (sec_z_out) *sec_z_out = 0;
        if (thr_sym_out) *thr_sym_out = zsym;
        if (thr_z_out) *thr_z_out = 0;
        return zsym;
    }

    uint32_t n_cands = (1u << ms->loop_bits);
    int32_t best_z = -32768, sec_z = -32768, thr_z = -32768;
    uint8_t best_s = uqr_val_to_sym(0u, r, c, ms->loop_bits), sec_s = best_s, thr_s = best_s;
    for (uint32_t v = 0u; v < n_cands; ++v) {
        uint8_t sym = uqr_val_to_sym((uint8_t)v, r, c, ms->loop_bits);
        const int16_t *t = g_tpl256_zm[sym];
        int64_t dot = 0;
        for (uint32_t p_i = 0u; p_i < UQR_TPL_PIXELS; ++p_i) dot += (int64_t)diff[p_i] * (int64_t)t[p_i];
        int32_t z = (int32_t)(dot / (int64_t)norm);
        if (z > best_z) {
            thr_z = sec_z; thr_s = sec_s;
            sec_z = best_z; sec_s = best_s;
            best_z = z; best_s = sym;
        } else if (z > sec_z) {
            thr_z = sec_z; thr_s = sec_s;
            sec_z = z; sec_s = sym;
        } else if (z > thr_z) {
            thr_z = z; thr_s = sym;
        }
    }
    if (best_z_out) *best_z_out = best_z;
    if (sec_sym_out) *sec_sym_out = sec_s;
    if (sec_z_out) *sec_z_out = sec_z;
    if (thr_sym_out) *thr_sym_out = thr_s;
    if (thr_z_out) *thr_z_out = thr_z;
    return best_s;
}

static uint8_t uqr_decode_plane(const uint8_t *rgb, const UqrWarpQ20 *W, const UqrModeSpec *ms,
                                uint32_t r, uint32_t c, int ch, int32_t pad, int force_deep,
                                int32_t *best_z_out, uint8_t *sec_sym_out, int32_t *sec_z_out,
                                uint8_t *thr_sym_out, int32_t *thr_z_out) {
    int32_t bz = -32768, sz = -32768, tz3 = -32768;
    uint8_t ss = 0u, ts3 = 0u;
    uint8_t bs = uqr_decode_plane_at(rgb, W, ms, r, c, ch, pad, 0, 0, &bz, &ss, &sz, &ts3, &tz3);
    if (bz > 0 && (force_deep || bz < 31400)) {
        static const int32_t offs[24][2] = {
            {-8, 0}, {8, 0}, {0, -8}, {0, 8},
            {-16, 0}, {16, 0}, {0, -16}, {0, 16},
            {-12, -12}, {12, -12}, {-12, 12}, {12, 12},
            {-24, 0}, {24, 0}, {0, -24}, {0, 24},
            {-20, -20}, {20, -20}, {-20, 20}, {20, 20},
            {-32, 0}, {32, 0}, {0, -32}, {0, 32}
        };
        int n_off = force_deep ? 24 : ((bz < 24500) ? 24 : ((bz < 27500) ? 16 : ((bz < 29800) ? 8 : 4)));
        for (int k = 0; k < n_off; ++k) {
            int32_t tz = -32768, tsz = -32768, ttz3 = -32768;
            uint8_t tss = 0u, tts3 = 0u;
            uint8_t ts = uqr_decode_plane_at(rgb, W, ms, r, c, ch, pad, offs[k][0], offs[k][1], &tz, &tss, &tsz, &tts3, &ttz3);
            if (tz > bz) { bz = tz; bs = ts; ss = tss; sz = tsz; ts3 = tts3; tz3 = ttz3; }
        }
    }
    if (best_z_out) *best_z_out = bz;
    if (sec_sym_out) *sec_sym_out = ss;
    if (sec_z_out) *sec_z_out = sz;
    if (thr_sym_out) *thr_sym_out = ts3;
    if (thr_z_out) *thr_z_out = tz3;
    return bs;
}

/* Shadow-invariant corner-dot demodulator for 8D-Mono (4 bits) & 16D-Mono (3 bits) */
static uint32_t uqr_decode_mod_dots(const uint8_t *rgb, const UqrWarpQ20 *W, const UqrModeSpec *ms,
                                    uint32_t r, uint32_t c, int32_t dot_margin_out[4]) {
    int32_t cx0 = ms->grid_x0 + (int32_t)c * ms->cell_px;
    int32_t cy0 = ms->grid_x0 + (int32_t)r * ms->cell_px;
    /* Reference local white background from the 4 mid-edge white border points of the cell */
    int32_t wref = 0;
    int32_t m = ms->cell_px / 2;
    wref += (int32_t)uqr_sample_channel_q4(rgb, W, (cx0 + m) * 16, (cy0 + 1) * 16, 1);
    wref += (int32_t)uqr_sample_channel_q4(rgb, W, (cx0 + m) * 16, (cy0 + ms->cell_px - 2) * 16, 1);
    wref += (int32_t)uqr_sample_channel_q4(rgb, W, (cx0 + 1) * 16, (cy0 + m) * 16, 1);
    wref += (int32_t)uqr_sample_channel_q4(rgb, W, (cx0 + ms->cell_px - 2) * 16, (cy0 + m) * 16, 1);
    int32_t white_est = wref >> 2;
    int32_t thresh = (white_est * 74) / 100;

    int32_t cpos[4][2] = {
        { cx0 + 2,               cy0 + 2 },
        { cx0 + ms->cell_px - 3, cy0 + 2 },
        { cx0 + 2,               cy0 + ms->cell_px - 3 },
        { cx0 + ms->cell_px - 3, cy0 + ms->cell_px - 3 }
    };
    uint32_t bits = 0u;
    for (uint32_t b = 0u; b < ms->mod_bits; ++b) {
        int32_t px = cpos[b][0] * 16, py = cpos[b][1] * 16;
        int32_t val = (int32_t)uqr_sample_channel_q4(rgb, W, px, py, 1) * 2
                    + (int32_t)uqr_sample_channel_q4(rgb, W, px - 8, py, 1)
                    + (int32_t)uqr_sample_channel_q4(rgb, W, px + 8, py, 1)
                    + (int32_t)uqr_sample_channel_q4(rgb, W, px, py - 8, 1)
                    + (int32_t)uqr_sample_channel_q4(rgb, W, px, py + 8, 1);
        int32_t avg = val / 6;
        if (avg < thresh) bits |= (1u << b);
        if (dot_margin_out) dot_margin_out[b] = uqr_iabs32(avg - thresh) * 64;
    }
    return bits;
}

UQR_EXPORT int32_t uqr_decode_plate(uint32_t mode,
                                    const uint8_t img_rgb[UQR_IMG_RGB_BYTES],
                                    uint32_t expected_epoch,
                                    uint8_t out_payload[UQR_MAX_PAYLOAD],
                                    UqrDecodeReport *rep_out) {
    UqrDecodeReport rep;
    uqr_zero(&rep, sizeof(rep));
    rep.status = UQR_ERR_ARGS;
    rep.mode = mode;
    if (!img_rgb || !out_payload || mode > UQR_MODE_32D_RGB_768B) {
        if (rep_out) *rep_out = rep;
        return UQR_ERR_ARGS;
    }
    if (!g_uqr_ready) uqr_init();
    UqrModeSpec ms = uqr_get_mode_spec(mode);
    rep.payload_bytes = ms.payload_bytes;

    /* 1. Luminance adaptive binarization + finder detection */
    uqr_build_adaptive_binary_from_rgb(img_rgb);

    enum { MAX_CL = 48 };
    UqrRingCluster cl[MAX_CL];
    uint32_t n_cl = 0u;
    for (int32_t y = 6; y < (int32_t)UQR_IMG_H - 6; y += 2) {
        for (int32_t x = 6; x < (int32_t)UQR_IMG_W - 6; x += 2) {
            if (!g_uqr_bin[y * (int32_t)UQR_IMG_W + x]) continue;
            int32_t sh = 0, sv = 0, sd1 = 0, sd2 = 0, dch = 0, dcv = 0, dcd1 = 0, dcd2 = 0;
            int32_t rwh = 0, rwv = 0, rdh = 0, rdv = 0;
            if (!uqr_check_ray_ring(g_uqr_bin, x, y, 1, 0, &sh, &dch, &rwh, &rdh)) continue;
            if (!uqr_check_ray_ring(g_uqr_bin, x, y, 0, 1, &sv, &dcv, &rwv, &rdv)) continue;
            int dok = uqr_check_ray_ring(g_uqr_bin, x, y, 1, 1, &sd1, &dcd1, NULL, NULL) +
                      uqr_check_ray_ring(g_uqr_bin, x, y, 1, -1, &sd2, &dcd2, NULL, NULL);
            if (dok < 1) continue;
            if (!uqr_verify_ring_ellipse(g_uqr_bin, x, y, rwh, rwv, rdh, rdv, (sh >> 1) + 4, (sv >> 1) + 4)) continue;

            int32_t span = (sh + sv) >> 1, dc = (dch + dcv) >> 1;
            int32_t xq = x * 16, yq = y * 16;
            int merged = 0;
            for (uint32_t i = 0u; i < n_cl; ++i) {
                int32_t cx = (int32_t)(cl[i].sum_x_q4 / (int64_t)cl[i].hits);
                int32_t cy = (int32_t)(cl[i].sum_y_q4 / (int64_t)cl[i].hits);
                if (uqr_iabs32(xq - cx) < 26 * 16 && uqr_iabs32(yq - cy) < 26 * 16) {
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
        if (cl[i].avg_span < 23) continue;
        cl[i].dc_ratio_q10 = (cl[i].sum_span > 0) ? (int32_t)((cl[i].sum_dc * 1024LL) / cl[i].sum_span) : 0;
        uqr_refine_center_q4(g_uqr_bin, &cl[i].cx_q4, &cl[i].cy_q4,
                             (cl[i].dc_ratio_q10 < 350) ? (cl[i].avg_span / 6) : (cl[i].avg_span / 5));
        valid_idx[n_valid++] = i;
    }

    rep.finders_found = n_valid;
    if (n_valid < 3u) { rep.status = UQR_ERR_NO_FINDERS; if (rep_out) *rep_out = rep; return UQR_ERR_NO_FINDERS; }

    if (n_valid > 4u) {
        int64_t cx_sum = 0, cy_sum = 0;
        for (uint32_t i = 0u; i < n_valid; ++i) {
            cx_sum += (int64_t)cl[valid_idx[i]].cx_q4;
            cy_sum += (int64_t)cl[valid_idx[i]].cy_q4;
        }
        int64_t cmx = cx_sum / (int64_t)n_valid, cmy = cy_sum / (int64_t)n_valid;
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
    if (uqr_iabs64(cross_chk) < 6000LL) {
        rep.status = UQR_ERR_COLLINEAR_FINDERS; if (rep_out) *rep_out = rep; return UQR_ERR_COLLINEAR_FINDERS;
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

    UqrWarpQ20 W = uqr_solve_homog(nw_x, nw_y, ne_x, ne_y, sw_x, sw_y, se_x, se_y, use_4pt);
    if (!W.valid) { rep.status = UQR_ERR_HOMOGRAPHY; if (rep_out) *rep_out = rep; return UQR_ERR_HOMOGRAPHY; }
    rep.max_rail_deflect_px = use_4pt ? uqr_fit_coons_rail(g_uqr_bin, &W) : 0;
    rep.used_coons_spline = (uint32_t)W.spline_active;

    /* 2. Decode all 16 RS shards with checkerboard OCP + Chase-1/Chase-2 soft decision */
    uint8_t rs_buf[16][68];
    uint8_t *shards[16];
    uint8_t dec_grid[3][20][20];
    uqr_zero(rs_buf, sizeof(rs_buf));
    uqr_zero(dec_grid, sizeof(dec_grid));

    uint16_t present_mask = 0u;
    uint32_t erased = 0u;
    int32_t min_zncc = 32767;
    int32_t shard_conf[16];
    uint32_t n_cells = ms.tile_n * ms.tile_n;

    for (uint32_t s = 0u; s < 16u; ++s) {
        shards[s] = rs_buf[s];
        uint32_t tr = (s >> 2u) * ms.tile_n;
        uint32_t tc = (s & 3u) * ms.tile_n;

        uint32_t vals[25];
        typedef struct { uint8_t ck; uint8_t ch_id; uint32_t xor_val; int32_t margin; int32_t sz; } UqrFlipCand;
        UqrFlipCand fc[200];
        uint32_t n_fc = 0u;
        int32_t s_min_z = 32767;
        uint16_t got_crc = 0u, exp_crc = 1u;

        for (int pass = 0; pass < 2; ++pass) {
            n_fc = 0u;
            s_min_z = 32767;
            uint32_t k = 0u;
            for (uint32_t dr = 0u; dr < ms.tile_n; ++dr) {
                for (uint32_t dc = 0u; dc < ms.tile_n; ++dc) {
                    uint32_t r = tr + dr, c = tc + dc;
                    if (ms.n_channels == 1u) {
                        uint8_t ssym = 0u, tsym = 0u;
                        int32_t bz = 0, sz = 0, tz = 0;
                        uint8_t sym = uqr_decode_plane(img_rgb, &W, &ms, r, c, 1, 3, pass, &bz, &ssym, &sz, &tsym, &tz);
                        dec_grid[0][r][c] = sym;
                        int32_t dm[4] = {0, 0, 0, 0};
                        uint32_t mod_b = uqr_decode_mod_dots(img_rgb, &W, &ms, r, c, dm);
                        uint32_t v0 = (uint32_t)uqr_sym_to_val(sym, ms.loop_bits);
                        uint32_t v1 = (uint32_t)uqr_sym_to_val(ssym, ms.loop_bits);
                        uint32_t v2 = (uint32_t)uqr_sym_to_val(tsym, ms.loop_bits);
                        vals[k] = v0 | (mod_b << ms.loop_bits);
                        if (n_fc < 200u && sz > 3500) {
                            fc[n_fc].ck = (uint8_t)k; fc[n_fc].ch_id = 0u;
                            fc[n_fc].xor_val = (v0 ^ v1); fc[n_fc].margin = bz - sz; fc[n_fc].sz = sz;
                            n_fc++;
                        }
                        if (n_fc < 200u && tz > 3500) {
                            fc[n_fc].ck = (uint8_t)k; fc[n_fc].ch_id = 0u;
                            fc[n_fc].xor_val = (v0 ^ v2); fc[n_fc].margin = bz - tz; fc[n_fc].sz = tz;
                            n_fc++;
                        }
                        for (uint32_t b = 0u; b < ms.mod_bits; ++b) {
                            if (n_fc < 200u) {
                                fc[n_fc].ck = (uint8_t)k; fc[n_fc].ch_id = (uint8_t)(4u + b);
                                fc[n_fc].xor_val = (1u << (ms.loop_bits + b));
                                fc[n_fc].margin = dm[b]; fc[n_fc].sz = bz;
                                n_fc++;
                            }
                        }
                        if (bz < s_min_z) s_min_z = bz;
                    } else {
                        uint32_t cv = 0u;
                        for (int ch = 0; ch < 3; ++ch) {
                            uint8_t ssym = 0u, tsym = 0u;
                            int32_t bz = 0, sz = 0, tz = 0;
                            uint8_t sym = uqr_decode_plane(img_rgb, &W, &ms, r, c, ch, 1, pass, &bz, &ssym, &sz, &tsym, &tz);
                            dec_grid[ch][r][c] = sym;
                            uint32_t v0 = (uint32_t)uqr_sym_to_val(sym, ms.loop_bits);
                            uint32_t v1 = (uint32_t)uqr_sym_to_val(ssym, ms.loop_bits);
                            uint32_t v2 = (uint32_t)uqr_sym_to_val(tsym, ms.loop_bits);
                            uint32_t sh = (uint32_t)ch * ms.loop_bits;
                            cv |= (v0 << sh);
                            if (bz < s_min_z) s_min_z = bz;
                            if (n_fc < 200u && sz > 3500) {
                                fc[n_fc].ck = (uint8_t)k; fc[n_fc].ch_id = (uint8_t)ch;
                                fc[n_fc].xor_val = ((v0 ^ v1) << sh); fc[n_fc].margin = bz - sz; fc[n_fc].sz = sz;
                                n_fc++;
                            }
                            if (n_fc < 200u && tz > 3500) {
                                fc[n_fc].ck = (uint8_t)k; fc[n_fc].ch_id = (uint8_t)ch;
                                fc[n_fc].xor_val = ((v0 ^ v2) << sh); fc[n_fc].margin = bz - tz; fc[n_fc].sz = tz;
                                n_fc++;
                            }
                        }
                        vals[k] = cv;
                    }
                    k++;
                }
            }
            uqr_unpack_shard_cells(vals, n_cells, ms.bits_per_cell, rs_buf[s], ms.shard_bytes, ms.crc_bits, &got_crc);
            exp_crc = uqr_shard_crc(rs_buf[s], ms.shard_bytes, s, ms.crc_bits);
            if (got_crc == exp_crc || s_min_z <= 3500) break;
        }
        shard_conf[s] = s_min_z;

        /* Chase-1, Chase-2 & Chase-3 exact per-channel soft-decision (incl. rank-3 symbols) */
        if (got_crc != exp_crc && s_min_z > 3500) {
            int32_t best_m = 0x7FFFFFFF;
            int found1 = 0;
            uint8_t best_buf[68];
            uqr_zero(best_buf, sizeof(best_buf));
            for (uint32_t fi = 0u; fi < n_fc; ++fi) {
                uint32_t ck = fc[fi].ck;
                vals[ck] ^= fc[fi].xor_val;
                uint8_t tmp_b[68]; uint16_t tcrc = 0u;
                uqr_unpack_shard_cells(vals, n_cells, ms.bits_per_cell, tmp_b, ms.shard_bytes, ms.crc_bits, &tcrc);
                if (tcrc == uqr_shard_crc(tmp_b, ms.shard_bytes, s, ms.crc_bits)) {
                    if (fc[fi].margin < best_m) {
                        best_m = fc[fi].margin; found1 = 1; uqr_copy(best_buf, tmp_b, ms.shard_bytes);
                    }
                }
                vals[ck] ^= fc[fi].xor_val;
            }
            if (found1) {
                uqr_copy(rs_buf[s], best_buf, ms.shard_bytes);
                got_crc = exp_crc;
            } else {
                uint32_t low_idx[12], n_low = 0u;
                for (uint32_t fi = 0u; fi < n_fc; ++fi) {
                    int32_t m = fc[fi].margin;
                    uint32_t pos = n_low;
                    while (pos > 0u && fc[low_idx[pos - 1u]].margin > m) {
                        if (pos < 12u) low_idx[pos] = low_idx[pos - 1u];
                        pos--;
                    }
                    if (pos < 12u) low_idx[pos] = fi;
                    if (n_low < 12u) n_low++;
                }
                int found2 = 0; int32_t best_m2 = 0x7FFFFFFF;
                for (uint32_t a = 0u; a < n_low; ++a) {
                    for (uint32_t b = a + 1u; b < n_low; ++b) {
                        uint32_t fa = low_idx[a], fb = low_idx[b];
                        if (fc[fa].ck == fc[fb].ck && fc[fa].ch_id == fc[fb].ch_id) continue;
                        uint32_t ca = fc[fa].ck, cb = fc[fb].ck;
                        vals[ca] ^= fc[fa].xor_val;
                        vals[cb] ^= fc[fb].xor_val;
                        uint8_t tmp_b[68]; uint16_t tcrc = 0u;
                        uqr_unpack_shard_cells(vals, n_cells, ms.bits_per_cell, tmp_b, ms.shard_bytes, ms.crc_bits, &tcrc);
                        if (tcrc == uqr_shard_crc(tmp_b, ms.shard_bytes, s, ms.crc_bits)) {
                            int32_t m2 = fc[fa].margin + fc[fb].margin;
                            if (m2 < best_m2) { best_m2 = m2; found2 = 1; uqr_copy(best_buf, tmp_b, ms.shard_bytes); }
                        }
                        vals[cb] ^= fc[fb].xor_val;
                        vals[ca] ^= fc[fa].xor_val;
                    }
                }
                if (found2) {
                    uqr_copy(rs_buf[s], best_buf, ms.shard_bytes);
                    got_crc = exp_crc;
                } else if (ms.crc_bits >= 10u) {
                    uint32_t n3 = (n_low < 7u) ? n_low : 7u;
                    int found3 = 0; int32_t best_m3 = 0x7FFFFFFF;
                    for (uint32_t a = 0u; a < n3; ++a) {
                        for (uint32_t b = a + 1u; b < n3; ++b) {
                            uint32_t fa = low_idx[a], fb = low_idx[b];
                            if (fc[fa].ck == fc[fb].ck && fc[fa].ch_id == fc[fb].ch_id) continue;
                            for (uint32_t c_i = b + 1u; c_i < n3; ++c_i) {
                                uint32_t fc_i = low_idx[c_i];
                                if ((fc[fa].ck == fc[fc_i].ck && fc[fa].ch_id == fc[fc_i].ch_id) ||
                                    (fc[fb].ck == fc[fc_i].ck && fc[fb].ch_id == fc[fc_i].ch_id)) continue;
                                uint32_t ca = fc[fa].ck, cb = fc[fb].ck, cc = fc[fc_i].ck;
                                vals[ca] ^= fc[fa].xor_val;
                                vals[cb] ^= fc[fb].xor_val;
                                vals[cc] ^= fc[fc_i].xor_val;
                                uint8_t tmp_b[68]; uint16_t tcrc = 0u;
                                uqr_unpack_shard_cells(vals, n_cells, ms.bits_per_cell, tmp_b, ms.shard_bytes, ms.crc_bits, &tcrc);
                                if (tcrc == uqr_shard_crc(tmp_b, ms.shard_bytes, s, ms.crc_bits)) {
                                    int32_t m3 = fc[fa].margin + fc[fb].margin + fc[fc_i].margin;
                                    if (m3 < best_m3) { best_m3 = m3; found3 = 1; uqr_copy(best_buf, tmp_b, ms.shard_bytes); }
                                }
                                vals[cc] ^= fc[fc_i].xor_val;
                                vals[cb] ^= fc[fb].xor_val;
                                vals[ca] ^= fc[fa].xor_val;
                            }
                        }
                    }
                    if (found3) { uqr_copy(rs_buf[s], best_buf, ms.shard_bytes); got_crc = exp_crc; }
                }
            }
        }

        if (got_crc == exp_crc && s_min_z > 3500) {
            present_mask |= (uint16_t)(1u << s);
            if (s_min_z < min_zncc) min_zncc = s_min_z;
        } else {
            erased++;
        }
    }

    rep.min_cell_zncc_q15 = (min_zncc == 32767) ? 0 : min_zncc;
    rep.erased_shards = erased;

    uint32_t ocp_conf = 0u;
    for (uint32_t ch = 0u; ch < ms.n_channels; ++ch) {
        for (uint32_t r = 0u; r < ms.grid_n; ++r) {
            for (uint32_t c = 0u; c < ms.grid_n; ++c) {
                uint32_t b = dec_grid[ch][r][c] & 7u;
                if (c + 1u < ms.grid_n && b == (dec_grid[ch][r][c + 1u] & 7u)) ocp_conf++;
                if (r + 1u < ms.grid_n && b == (dec_grid[ch][r + 1u][c] & 7u)) ocp_conf++;
            }
        }
    }
    rep.ocp_bank_conflicts = ocp_conf;

    if (erased > 4u) { rep.status = UQR_ERR_TOO_MANY_ERASURES; if (rep_out) *rep_out = rep; return UQR_ERR_TOO_MANY_ERASURES; }
    if (erased > 0u) {
        if (!hwm_rs_heal16(shards, present_mask, ms.shard_bytes)) {
            rep.status = UQR_ERR_RS_HEAL_FAIL; if (rep_out) *rep_out = rep; return UQR_ERR_RS_HEAL_FAIL;
        }
        rep.healed_shards = erased;
    }

    /* 3. Unmask & verify Da'at-20 + HWM1-SL2 (with lowest-ZNCC shard-drop fallback if erased < 4) */
    uint32_t mask_seed = 0x5551524Du ^ (expected_epoch * 0x9E3779B1u) ^ (mode * 0x85EBCA6Bu);
    uint8_t data_block[800];
    for (uint32_t s = 0u; s < 12u; ++s) {
        for (uint32_t j = 0u; j < ms.shard_bytes; ++j) {
            uint32_t idx = s * ms.shard_bytes + j;
            uint8_t m = (uint8_t)(hg_arx_mix32(mask_seed, idx, 0xA5A55A5Au) & 0xFFu);
            data_block[idx] = (uint8_t)(rs_buf[s][j] ^ m);
        }
    }

    hwm_daat20_t exp_daat; hwm_sl2_t exp_sl2;
    uqr_build_auth(data_block, ms.payload_bytes, expected_epoch, &exp_daat, &exp_sl2);
    uint32_t got_dmac = hg_load_u32_le(data_block + ms.payload_bytes);
    uint32_t got_stag = hg_load_u32_le(data_block + ms.payload_bytes + 4u);
    uint32_t exp_stag = hg_load_u32_le(exp_sl2.siphash128);

    if ((got_dmac != exp_daat.mac32 || got_stag != exp_stag) && erased < 4u) {
        uint8_t saved_rs[16][68];
        uqr_copy(saved_rs, rs_buf, sizeof(rs_buf));
        uint16_t try_mask = present_mask;
        uint32_t try_er = erased;
        while (try_er < 4u) {
            int32_t low_z = 32767, low_s = -1;
            for (uint32_t s = 0u; s < 16u; ++s)
                if ((try_mask & (uint16_t)(1u << s)) && shard_conf[s] < low_z) { low_z = shard_conf[s]; low_s = (int32_t)s; }
            if (low_s < 0) break;
            try_mask &= (uint16_t)~(1u << (uint32_t)low_s);
            try_er++;
            uqr_copy(rs_buf, saved_rs, sizeof(rs_buf));
            if (hwm_rs_heal16(shards, try_mask, ms.shard_bytes)) {
                for (uint32_t s = 0u; s < 12u; ++s)
                    for (uint32_t j = 0u; j < ms.shard_bytes; ++j) {
                        uint32_t idx = s * ms.shard_bytes + j;
                        uint8_t m = (uint8_t)(hg_arx_mix32(mask_seed, idx, 0xA5A55A5Au) & 0xFFu);
                        data_block[idx] = (uint8_t)(rs_buf[s][j] ^ m);
                    }
                uqr_build_auth(data_block, ms.payload_bytes, expected_epoch, &exp_daat, &exp_sl2);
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
    if (!hwm_daat20_verify(&chk_daat, UQR_DAAT_K0, UQR_DAAT_K1)) {
        rep.status = UQR_ERR_DAAT_MAC_FAIL; if (rep_out) *rep_out = rep; return UQR_ERR_DAAT_MAC_FAIL;
    }
    rep.daat20_verified = 1u;

    hwm_sl2_t chk_sl2 = exp_sl2;
    chk_sl2.siphash128[0] = (uint8_t)(got_stag & 0xFFu);
    chk_sl2.siphash128[1] = (uint8_t)((got_stag >> 8u) & 0xFFu);
    chk_sl2.siphash128[2] = (uint8_t)((got_stag >> 16u) & 0xFFu);
    chk_sl2.siphash128[3] = (uint8_t)((got_stag >> 24u) & 0xFFu);
    if (!hwm_sl2_verify(&chk_sl2, UQR_SIP_KEY, UQR_DAAT_K0, UQR_DAAT_K1)) {
        rep.status = UQR_ERR_SL2_AUTH_FAIL; if (rep_out) *rep_out = rep; return UQR_ERR_SL2_AUTH_FAIL;
    }
    rep.sl2_verified = 1u;

    if (ocp_conf != 0u) {
        rep.status = UQR_ERR_OCP_BANK_CONFLICT; if (rep_out) *rep_out = rep; return UQR_ERR_OCP_BANK_CONFLICT;
    }

    /* 4. Commit & exact-rewind verify into pulsar's constant 237,600 B pbit slab */
    pbit_init(64ULL, 0x4F4E4436ULL ^ (uint64_t)expected_epoch);
    rep.pbit_slab_bytes = pbit_resident_slab_bytes();
    uint64_t dig = 0x517CC1B727220A95ULL;
    for (uint32_t s = 0u; s < 8u; ++s) {
        uint64_t bank = (uint64_t)(dec_grid[0][0][s] & 7u);
        uint64_t w64 = (uint64_t)data_block[s] | ((uint64_t)data_block[s + 8u] << 8u);
        pbit_write(bank, (uint64_t)s, w64, 1u);
        uint32_t trit = 0u;
        uint64_t got = pbit_probe_fast(bank, (uint64_t)s, &trit);
        dig = hg_mix64(dig ^ got ^ ((uint64_t)bank << 32u));
    }
    int32_t rw = pbit_rewind(8u);
    rep.pbit_rewind_ok = (rw == 8 && pbit_verify_vault() == 1) ? 1u : 0u;
    rep.decoded_digest64 = dig;

    uqr_copy(out_payload, data_block, ms.payload_bytes);
    rep.status = UQR_OK;
    if (rep_out) *rep_out = rep;
    return UQR_OK;
}

/* ============================================================================
 * 4. S19 Single-TU Selfcheck & Port Entrypoints
 * ============================================================================ */

static int uqr_eq(const uint8_t *a, const uint8_t *b, uint32_t n) {
    for (uint32_t i = 0u; i < n; ++i) if (a[i] != b[i]) return 0;
    return 1;
}

UQR_EXPORT uint64_t uqr_selfcheck(UqrSelfcheckReport *rep_out) {
    UqrSelfcheckReport sc;
    uqr_zero(&sc, sizeof(sc));
    if (!g_uqr_ready) uqr_init();

    uint8_t msg[UQR_MAX_PAYLOAD], dec[UQR_MAX_PAYLOAD];
    for (uint32_t i = 0u; i < UQR_MAX_PAYLOAD; ++i) msg[i] = (uint8_t)('A' + (i % 26u));
    UqrDecodeReport dr;
    uint32_t ocp = 0u;

    /* 1. Mode 0: 8D-Mono 240 B */
    uqr_encode_plate(UQR_MODE_8D_MONO_240B, msg, 240u, 61u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (uqr_decode_plate(UQR_MODE_8D_MONO_240B, g_sc_a, 61u, dec, &dr) == UQR_OK && uqr_eq(msg, dec, 240u)) {
        sc.mode8d_240b_ok = 1u;
        sc.pbit_slab_bytes = dr.pbit_slab_bytes;
    }

    /* 2. Mode 1: 16D-Mono 320 B */
    uqr_encode_plate(UQR_MODE_16D_MONO_320B, msg, 320u, 62u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (uqr_decode_plate(UQR_MODE_16D_MONO_320B, g_sc_a, 62u, dec, &dr) == UQR_OK && uqr_eq(msg, dec, 320u))
        sc.mode16d_320b_ok = 1u;

    /* 3. Mode 2: 16D-RGB Gr(6,16) 512 B + 90-deg roll + 4-shard occlusion + 10px curved bend! */
    uqr_encode_plate(UQR_MODE_16D_RGB_512B, msg, 512u, 63u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (uqr_decode_plate(UQR_MODE_16D_RGB_512B, g_sc_a, 63u, dec, &dr) == UQR_OK && uqr_eq(msg, dec, 512u))
        sc.mode16d_rgb_512b_ok = 1u;

    /* 90-deg CW roll on RGB plate */
    for (uint32_t y = 0u; y < UQR_IMG_H; ++y) {
        for (uint32_t x = 0u; x < UQR_IMG_W; ++x) {
            size_t src = (size_t)(y * UQR_IMG_W + x) * 3u;
            size_t dst = (size_t)(x * UQR_IMG_W + (UQR_IMG_W - 1u - y)) * 3u;
            g_sc_b[dst] = g_sc_a[src]; g_sc_b[dst + 1u] = g_sc_a[src + 1u]; g_sc_b[dst + 2u] = g_sc_a[src + 2u];
        }
    }
    if (uqr_decode_plate(UQR_MODE_16D_RGB_512B, g_sc_b, 63u, dec, &dr) == UQR_OK && uqr_eq(msg, dec, 512u))
        sc.mode16d_rgb_rot90_ok = 1u;

    /* 4-shard opaque occlusion block (25% of 20x20 grid = 180x180 px!) */
    uqr_copy(g_sc_b, g_sc_a, UQR_IMG_RGB_BYTES);
    for (int32_t y = 76; y < 76 + 180; ++y)
        for (int32_t x = 76; x < 76 + 180; ++x) {
            size_t p = (size_t)(y * (int32_t)UQR_IMG_W + x) * 3u;
            g_sc_b[p] = 0u; g_sc_b[p + 1u] = 0u; g_sc_b[p + 2u] = 0u;
        }
    if (uqr_decode_plate(UQR_MODE_16D_RGB_512B, g_sc_b, 63u, dec, &dr) == UQR_OK &&
        uqr_eq(msg, dec, 512u) && dr.healed_shards == 4u)
        sc.mode16d_rgb_occlude4_ok = 1u;

    /* 10 px cylindrical page bend -> Coons-patch spline unwarp! */
    for (int32_t y = 0; y < (int32_t)UQR_IMG_H; ++y) {
        for (int32_t x = 0; x < (int32_t)UQR_IMG_W; ++x) {
            int64_t u = ((int64_t)(x - 42) * 256LL) / 428LL;
            if (u < 0) u = 0;
            if (u > 256) u = 256;
            int32_t bow = (int32_t)((10LL * 4LL * u * (256LL - u)) >> 16);
            int32_t sy = y - bow;
            size_t dp = (size_t)(y * (int32_t)UQR_IMG_W + x) * 3u;
            if (sy >= 0 && sy < (int32_t)UQR_IMG_H) {
                size_t sp = (size_t)(sy * (int32_t)UQR_IMG_W + x) * 3u;
                g_sc_b[dp] = g_sc_a[sp]; g_sc_b[dp + 1u] = g_sc_a[sp + 1u]; g_sc_b[dp + 2u] = g_sc_a[sp + 2u];
            } else {
                g_sc_b[dp] = 255u; g_sc_b[dp + 1u] = 255u; g_sc_b[dp + 2u] = 255u;
            }
        }
    }
    if (uqr_decode_plate(UQR_MODE_16D_RGB_512B, g_sc_b, 63u, dec, &dr) == UQR_OK &&
        uqr_eq(msg, dec, 512u) && dr.used_coons_spline == 1u)
        sc.mode16d_rgb_curved_ok = 1u;

    /* 4. Mode 3: 32D-RGB Gr(6,32) 768 B! */
    uqr_encode_plate(UQR_MODE_32D_RGB_768B, msg, 768u, 64u, g_sc_a, &ocp);
    sc.ocp_conflicts_total += ocp;
    if (uqr_decode_plate(UQR_MODE_32D_RGB_768B, g_sc_a, 64u, dec, &dr) == UQR_OK && uqr_eq(msg, dec, 768u))
        sc.mode32d_rgb_768b_ok = 1u;

    /* 5. Collinear-finder negative control */
    uqr_fill(g_sc_b, 255u, UQR_IMG_RGB_BYTES);
    uqr_draw_finder_ring_rgb(g_sc_b, 80,  256, 27, 18, 11);
    uqr_draw_finder_ring_rgb(g_sc_b, 256, 256, 27, 18, 11);
    uqr_draw_finder_ring_rgb(g_sc_b, 432, 256, 27, 18, 11);
    if (uqr_decode_plate(UQR_MODE_16D_RGB_512B, g_sc_b, 63u, dec, &dr) == UQR_ERR_COLLINEAR_FINDERS)
        sc.collinear_rejected = 1u;

    /* 6. 128/128 1-bit Da'at-20 + HWM1-SL2 tamper refusal */
    hwm_daat20_t daat; hwm_sl2_t sl2;
    uqr_build_auth(msg, 768u, 64u, &daat, &sl2);
    uint8_t *db = (uint8_t *)&daat, *sb = (uint8_t *)&sl2;
    sc.tamper_tested = 128u;
    for (uint32_t bit = 0u; bit < 64u; ++bit) {
        uint32_t bi = (bit * 3u) % (uint32_t)sizeof(daat);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        db[bi] ^= m; if (!hwm_daat20_verify(&daat, UQR_DAAT_K0, UQR_DAAT_K1)) sc.tamper_caught++; db[bi] ^= m;
    }
    for (uint32_t bit = 0u; bit < 64u; ++bit) {
        uint32_t bi = (bit * 5u) % (uint32_t)sizeof(sl2);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        sb[bi] ^= m; if (!hwm_sl2_verify(&sl2, UQR_SIP_KEY, UQR_DAAT_K0, UQR_DAAT_K1)) sc.tamper_caught++; sb[bi] ^= m;
    }

    hwm_form_unfold_report_t grp_rep;
    uint64_t grp_hash = hwm_form_selftest(&grp_rep);
    sc.grp1_form_valid = (grp_rep.valid && grp_rep.finders_verified == 3u && grp_rep.raw_lang_refused == 1u) ? 1u : 0u;
    sc.hurwitz_zd_confirmed = (uint32_t)ond_verify_hurwitz_sedenion_zd();

    sc.passed = (sc.mode8d_240b_ok && sc.mode16d_320b_ok && sc.mode16d_rgb_512b_ok && sc.mode32d_rgb_768b_ok &&
                 sc.mode16d_rgb_rot90_ok && sc.mode16d_rgb_occlude4_ok && sc.mode16d_rgb_curved_ok &&
                 sc.collinear_rejected && sc.tamper_caught == 128u && sc.ocp_conflicts_total == 0u &&
                 sc.pbit_slab_bytes == 237600u && sc.grp1_form_valid && sc.hurwitz_zd_confirmed) ? 1u : 0u;

    uint64_t h = 0x5551523332444F4EULL ^ grp_hash;
    for (uint32_t i = 0u; i < 64u; ++i)
        h = hg_mix64(h ^ (uint64_t)(uint16_t)g_tpl256_zm[i * 4u][i * 3u] ^ ((uint64_t)g_sc_a[i * 12281u] << 16u));
    h = hg_mix64(h ^ ((uint64_t)sc.passed << 40u) ^ ((uint64_t)sc.tamper_caught << 24u) ^ (uint64_t)sc.pbit_slab_bytes);
    sc.parity_checksum64 = h;

    if (rep_out) *rep_out = sc;
    g_wasm_sc_rep = sc;
    return h;
}

UQR_EXPORT int32_t uqr_port(uint32_t cmd, uint32_t arg0, uint32_t arg1) {
    if (cmd == 0u) { uqr_selfcheck(&g_wasm_sc_rep); return g_wasm_sc_rep.passed ? UQR_OK : UQR_ERR_ARGS; }
    if (cmd == 1u) {
        uint32_t ocp = 0u;
        return uqr_encode_plate(arg0, g_wasm_payload, uqr_mode_payload_bytes(arg0), arg1, g_wasm_rgb, &ocp);
    }
    if (cmd == 2u) {
        return uqr_decode_plate(arg0, g_wasm_rgb, arg1, g_wasm_decoded, &g_wasm_dec_rep);
    }
    return UQR_ERR_ARGS;
}

UQR_EXPORT uint8_t            *uqr_wasm_rgb_ptr(void)              { return g_wasm_rgb; }
UQR_EXPORT uint8_t            *uqr_wasm_payload_ptr(void)          { return g_wasm_payload; }
UQR_EXPORT uint8_t            *uqr_wasm_decoded_ptr(void)          { return g_wasm_decoded; }
UQR_EXPORT UqrDecodeReport    *uqr_wasm_decode_report_ptr(void)    { return &g_wasm_dec_rep; }
UQR_EXPORT UqrSelfcheckReport *uqr_wasm_selfcheck_report_ptr(void) { return &g_wasm_sc_rep; }
