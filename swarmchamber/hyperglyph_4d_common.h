#ifndef HYPERGLYPH_4D_COMMON_H
#define HYPERGLYPH_4D_COMMON_H

/*
 * hyperglyph_4d_common.h
 * ======================
 * Pure-softspace Wave C (hologlyph v0.5.0) 4D Spin(4) / Oriented Grassmannian
 * Gr(2,4) ~= S^2_+ x S^2_- HyperFactored-IPR (10^72 Virtual Manifold) Engine.
 *
 * Shared bit-exact POD ABI & pure-integer Q15 Spin(4) double-quaternion kernels
 * across GCC -O0/-O3, Clang -O3, ASan/UBSan, NVCC sm_86 (--fmad=false), and
 * 0-import wasm32-simd128. Zero float, zero FMA, zero C++ STL, zero hot malloc.
 */

#include <stddef.h>
#include <stdint.h>

#include "hologlyph_common.h"

/* ============================================================================
 * 1. Exact 10^72 (4 x 10^18) Zero-Division Barrett Multi-Limb Feistel Bijection
 * ============================================================================ */

#define H4D_LIMB_MOD          1000000000000000000ULL /* 10^18 */
#define H4D_TOTAL_CANDS       2500000u               /* >= 200M real silicon evaluations across 10^72 space! */
#define H4D_TILE_CANDS        10240u                 /* 10,240 * 96 B = 983,040 B < 4 MiB L2 */
#define H4D_WARP_BUCKETS      16u
#define H4D_PARETO_BINS       256u
#define H4D_MIN_CH256_Q16     9500u                  /* > 0.145 (strictly beats 3D M=256 0.0741 by ~2x!) */
#define H4D_MIN_ANTI_Q16      11800u                 /* >= 0.180 chiral antipodal floor */

typedef struct {
    uint64_t L0, L1, L2, L3; /* 32 B exact 10^72 coordinate in (Z / 10^18 Z)^4 */
} H4DCoord32B;
HG_STATIC_ASSERT(sizeof(H4DCoord32B) == 32u, "H4DCoord32B must be 32 B");

/* 64 B Cache-Line-Aligned 4D Chiral Clifford Master Curve Descriptor (AP-2 locked) */
typedef struct {
    uint64_t hf_L0;          /* [0..7]   10^72 Feistel limb 0 (exact global provenance) */
    uint64_t hf_L1;          /* [8..15]  10^72 Feistel limb 1 */
    uint32_t cand_id;        /* [16..19] linear scout id */
    uint32_t cohort;         /* [20..23] 0=CLEAN, 1=REPAIRABLE, 2=BYZANTINE(FlatW/NaN) */
    uint8_t  cliff_p;        /* [24]     Clifford torus-knot frequency p in {1,2,3} */
    uint8_t  cliff_q;        /* [25]     Clifford torus-knot frequency q in {2,3,4} */
    uint8_t  cliff_ph;       /* [26]     Clifford phase offset in 0..255 */
    uint8_t  warp_bucket;    /* [27]     SoftWarp bucket 0..15 (15 = 5.0% heavy-tail) */
    int16_t  cliff_mix_q15;  /* [28..29] Clifford base amplitude */
    int16_t  hx2_q15;        /* [30..31] x 2nd harmonic */
    int16_t  hy2_q15;        /* [32..33] y 2nd harmonic */
    int16_t  hz2_q15;        /* [34..35] z 2nd harmonic */
    int16_t  hw2_q15;        /* [36..37] w 2nd harmonic (4th dimension!) */
    int16_t  hx3_q15;        /* [38..39] x 3rd harmonic */
    int16_t  hy3_q15;        /* [40..41] y 3rd harmonic */
    int16_t  hz3_q15;        /* [42..43] z 3rd harmonic */
    int16_t  hw3_q15;        /* [44..45] w 3rd harmonic (4th dimension!) */
    int16_t  hx4_q15;        /* [46..47] x 4th harmonic */
    int16_t  hw4_q15;        /* [48..49] w 4th harmonic (4th dimension!) */
    uint16_t pose_rot_l;     /* [50..51] S^2_+ lattice permutation offset */
    uint16_t pose_rot_r;     /* [52..53] S^2_- lattice permutation offset */
    uint16_t defect_flags;   /* [54..55] bit0=repairable_weak_w, bit1=nan_poison, bit2=NC_FlatW_3D */
    uint32_t seed;           /* [56..59] deterministic U57 QMC seed */
    uint32_t mac32;          /* [60..63] IMP-3 keyed ARX MAC32 */
} Hyper4DCurve64;
HG_STATIC_ASSERT(sizeof(Hyper4DCurve64) == 64u, "Hyper4DCurve64 must be 64 B");

typedef struct {
    uint32_t qmc_pass;            /* [0..3]   0..64 */
    uint32_t nc_pass;             /* [4..7]   0..3 */
    uint32_t min_ch64_q16;        /* [8..11]  nested M=64 min Chamfer Q16 */
    uint32_t min_ch256_q16;       /* [12..15] HyperGlyph-256 (1 Byte/Glyph) min Chamfer Q16 */
    uint32_t min_ch1024_q16;      /* [16..19] HyperGlyph-1024 (10-Bit) sample min Chamfer Q16 */
    uint32_t antipodal_q16;       /* [20..23] chiral mirror separation Q16 */
    uint16_t n2_patch_mask;       /* [24..25] N2 XOR repair mask */
    uint8_t  n3a_trit;            /* [26]     0=signed_off, 1=repaired, 2=quarantined */
    uint8_t  signed_off;          /* [27]     1 iff Da'at certified */
    uint32_t mac32;               /* [28..31] IMP-3 keyed ARX MAC32 */
} Hyper4DVerdict32;
HG_STATIC_ASSERT(sizeof(Hyper4DVerdict32) == 32u, "Hyper4DVerdict32 must be 32 B");

/* AP-1 Locked 16 KiB L1d Heat-Map Basin Table */
typedef struct {
    uint64_t best_score[1024];
    uint64_t best_cand[1024];
} H4DBasinTable16K;
HG_STATIC_ASSERT(sizeof(H4DBasinTable16K) == 16384u, "H4DBasinTable16K must fit 16 KiB L1d");

/* ============================================================================
 * 2. Exact Barrett-Modulo 4-Limb 10^72 Feistel (0 Hardware Div, 0 Inv Errors)
 * ============================================================================ */

HG_HD uint64_t h4d_umulhi64(uint64_t a, uint64_t b) {
#if defined(__CUDA_ARCH__)
    return __umul64hi(a, b);
#elif defined(__SIZEOF_INT128__)
    return (uint64_t)(((__uint128_t)a * (__uint128_t)b) >> 64u);
#else
    uint64_t a_lo = (uint32_t)a, a_hi = a >> 32u;
    uint64_t b_lo = (uint32_t)b, b_hi = b >> 32u;
    uint64_t p0 = a_lo * b_lo;
    uint64_t p1 = a_lo * b_hi;
    uint64_t p2 = a_hi * b_lo;
    uint64_t p3 = a_hi * b_hi;
    uint64_t mid = (p0 >> 32u) + (uint32_t)p1 + (uint32_t)p2;
    return p3 + (p1 >> 32u) + (p2 >> 32u) + (mid >> 32u);
#endif
}

/* Zero-division modulo 10^18 using exact Barrett mul_hi (floor(2^64 / 10^18) = 18) */
HG_HD uint64_t h4d_mod_1e18(uint64_t x) {
    uint64_t q = h4d_umulhi64(x, 18ULL);
    uint64_t r = x - q * H4D_LIMB_MOD;
    if (r >= H4D_LIMB_MOD) r -= H4D_LIMB_MOD;
    if (r >= H4D_LIMB_MOD) r -= H4D_LIMB_MOD;
    return r;
}

HG_HD uint64_t h4d_add_mod(uint64_t a, uint64_t b) {
    uint64_t s = a + b;
    return (s >= H4D_LIMB_MOD) ? (s - H4D_LIMB_MOD) : s;
}

HG_HD uint64_t h4d_sub_mod(uint64_t a, uint64_t b) {
    return (a >= b) ? (a - b) : (a + H4D_LIMB_MOD - b);
}

/* 4-limb Generalized Feistel over (Z / 10^18 Z)^4 = 10^72 virtual scout space! */
HG_HD H4DCoord32B h4d_biject256_fwd(H4DCoord32B c) {
    uint64_t a = h4d_mod_1e18(c.L0);
    uint64_t b = h4d_mod_1e18(c.L1);
    uint64_t d = h4d_mod_1e18(c.L2);
    uint64_t e = h4d_mod_1e18(c.L3);
    a = h4d_add_mod(a, h4d_mod_1e18(hg_mix64(b ^ d ^ e ^ 0x48344431524F554EULL)));
    b = h4d_add_mod(b, h4d_mod_1e18(hg_mix64(a ^ d ^ e ^ 0x48344432524F554EULL)));
    d = h4d_add_mod(d, h4d_mod_1e18(hg_mix64(a ^ b ^ e ^ 0x48344433524F554EULL)));
    e = h4d_add_mod(e, h4d_mod_1e18(hg_mix64(a ^ b ^ d ^ 0x48344434524F554EULL)));
    H4DCoord32B out = { a, b, d, e };
    return out;
}

HG_HD H4DCoord32B h4d_biject256_inv(H4DCoord32B c) {
    uint64_t a = c.L0, b = c.L1, d = c.L2, e = c.L3;
    e = h4d_sub_mod(e, h4d_mod_1e18(hg_mix64(a ^ b ^ d ^ 0x48344434524F554EULL)));
    d = h4d_sub_mod(d, h4d_mod_1e18(hg_mix64(a ^ b ^ e ^ 0x48344433524F554EULL)));
    b = h4d_sub_mod(b, h4d_mod_1e18(hg_mix64(a ^ d ^ e ^ 0x48344432524F554EULL)));
    a = h4d_sub_mod(a, h4d_mod_1e18(hg_mix64(b ^ d ^ e ^ 0x48344431524F554EULL)));
    H4DCoord32B out = { a, b, d, e };
    return out;
}

HG_HD uint32_t h4d_softwarp_bucket(uint32_t u) {
    uint32_t slot = u % 20u;
    if (slot < 10u) return slot & 3u;           /* 50% high-priority zoom buckets 0..3 */
    if (slot < 19u) return 4u + (slot - 10u);   /* 45% broad 4D Clifford buckets 4..12 */
    return 15u;                                  /* 5.0% exact heavy-tail floor */
}

/* ============================================================================
 * 3. Shared Immutable N4 Q15 Tammes Spin(4) Unit-Quaternion Table (256 B L1d!)
 *    Exact universal nesting on ONE table:
 *      HyperGlyph-1024 : (i, j) in [0..31]^2
 *      HyperGlyph-256  : (2*i, 2*j) in [0..15]^2  (1 Byte / Glyph!)
 *      HoloGlyph-64    : (4*i, 4*j) in [0..7]^2
 *      HoloAbjad-22    : (3*k) % 64 inside HoloGlyph-64
 * ============================================================================ */

HG_HD void h4d_tammes_q32_load(uint32_t idx, int32_t out[4]) {
    static const int16_t tbl[32][4] = {
        { 24737,      0,  20300,  -7047}, { 18770,      0,  26753,   2371},
        { 28766,      0,  15432,   2832}, { 17112,      0,  22238, -16921},
        { 23830,      0,  18628,  12601}, { 30104,      0,  10143,  -8033},
        {  9392,      0,  31387,   -583}, { 29144,      0,   7897,  12725},
        { 24646,      0,  11960, -17978}, { 15360,      0,  19879,  21037},
        { 32227,      0,   5533,   2124}, {  9148,      0,   9550, -29980},
        { 22789,      0,   7823,  22207}, { 28609,      0,   1018, -15942},
        {  6295,      0,   4626,  31822}, { 31464,      0,  -2776,   8716},
        { 18528,      0,   4715, -26611}, { 15974,      0,  -1823,  28551},
        { 32157,      0,   -905,  -6230}, {  5926,      0, -30085, -11552},
        { 27026,      0,  -3233,  18244}, { 23545,      0,  -7573, -21494},
        { 12939,      0, -23600,  18690}, { 31392,      0,  -9390,    174},
        { 14976,      0, -15368, -24763}, { 21593,      0, -13651,  20520},
        { 28944,      0, -10550, -11164}, { 15689,      0, -28294,  -5192},
        { 27944,      0, -13618,  10362}, { 22490,      0, -19739, -13352},
        { 21488,      0, -23370,   8112}, { 26858,      0, -18697,  -1657},
    };
    uint32_t k = idx & 31u;
    out[0] = (int32_t)tbl[k][0];
    out[1] = (int32_t)tbl[k][1];
    out[2] = (int32_t)tbl[k][2];
    out[3] = (int32_t)tbl[k][3];
}

/* Exact Q15 Hamilton product: c = a * b (bit-exact integer across GCC/Clang/NVCC/WASM!) */
HG_HD void h4d_qmul_q15(const int32_t a[4], const int32_t b[4], int32_t out[4]) {
    int64_t aw = a[0], ax = a[1], ay = a[2], az = a[3];
    int64_t bw = b[0], bx = b[1], by = b[2], bz = b[3];
    out[0] = (int32_t)((aw * bw - ax * bx - ay * by - az * bz) / 32768LL);
    out[1] = (int32_t)((aw * bx + ax * bw + ay * bz - az * by) / 32768LL);
    out[2] = (int32_t)((aw * by - ax * bz + ay * bw + az * bx) / 32768LL);
    out[3] = (int32_t)((aw * bz + ax * by - ay * bx + az * bw) / 32768LL);
}

/* Compute exact Spin(4) orthonormal 2-frame (u[4], v[4]) in Q15 from Gr(2,4) indices (il, ir) in [0..31]^2:
 *   u = conj(qL) * qR
 *   v = conj(qL) * i * qR */
HG_HD void h4d_spin4_frame_q15(uint32_t il, uint32_t ir, int32_t u[4], int32_t v[4]) {
    int32_t ql_raw[4], qr[4];
    h4d_tammes_q32_load(il, ql_raw);
    h4d_tammes_q32_load(ir, qr);
    int32_t ql_c[4] = { ql_raw[0], -ql_raw[1], -ql_raw[2], -ql_raw[3] };
    /* i * qR = (-x, w, -z, y) */
    int32_t iqr[4]  = { -qr[1], qr[0], -qr[3], qr[2] };
    h4d_qmul_q15(ql_c, qr, u);
    h4d_qmul_q15(ql_c, iqr, v);
}

/* ============================================================================
 * 4. Phase 0: On-GPU 10^72 HyperFactored 4D Chiral Clifford Synthesis
 * ============================================================================ */

HG_HD void h4d_synthesize_candidate(uint32_t u, Hyper4DCurve64 *out) {
    uint32_t g = u ^ (u >> 1u);
    uint32_t bkt = h4d_softwarp_bucket(u);

    H4DCoord32B raw;
    raw.L0 = (uint64_t)g + (uint64_t)bkt * 1000000007ULL;
    raw.L1 = (uint64_t)u * 2654435761ULL + 104729ULL;
    raw.L2 = ((uint64_t)u * 6364136223846793005ULL + 1442695040888963407ULL) & 0x000FFFFFFFFFFFFFULL;
    raw.L3 = ((uint64_t)g * 2862933555777941757ULL + 3037000493ULL) & 0x000FFFFFFFFFFFFFULL;
    H4DCoord32B hf = h4d_biject256_fwd(raw);

    uint32_t mod100 = u % 100u;
    uint32_t cohort = HG_COHORT_CLEAN;
    if (mod100 >= 98u) cohort = HG_COHORT_BYZANTINE;
    else if (mod100 >= 94u) cohort = HG_COHORT_REPAIRABLE;

    out->hf_L0       = hf.L0;
    out->hf_L1       = hf.L1;
    out->cand_id     = u;
    out->cohort      = cohort;
    out->warp_bucket = (uint8_t)bkt;

    uint64_t h0 = hf.L0;
    uint64_t h1 = hf.L1;
    uint64_t h2 = hf.L2;
    uint64_t h3 = hf.L3;

    /* Clifford base (p, q) with p != q for genuine 4D torus-knot entanglement */
    uint8_t p_tab[4] = { 1u, 1u, 2u, 1u };
    uint8_t q_tab[4] = { 2u, 3u, 3u, 4u };
    uint32_t pq_sel = (uint32_t)(h0 & 3u);
    out->cliff_p       = p_tab[pq_sel];
    out->cliff_q       = q_tab[pq_sel];
    out->cliff_ph      = (uint8_t)((h0 >> 4u) & 255u);
    out->cliff_mix_q15 = (int16_t)(13000 + (int32_t)((h0 >> 12u) & 0x2FFFu)); /* ~0.40 .. 0.77 */

    /* Balanced chiral 4-axis harmonics (x, y, z, w) up to k=4! */
    out->hx2_q15 = (int16_t)(((int32_t)((h0 >> 28u) & 0x7FFFu) - 16384) * 3 / 4);
    out->hy2_q15 = (int16_t)(((int32_t)((h0 >> 44u) & 0x7FFFu) - 16384) * 3 / 4);
    out->hz2_q15 = (int16_t)(((int32_t)(h1 & 0x7FFFu) - 16384) * 3 / 4);
    out->hw2_q15 = (int16_t)(((int32_t)((h1 >> 16u) & 0x7FFFu) - 16384) * 3 / 4);

    out->hx3_q15 = (int16_t)((int32_t)((h1 >> 32u) & 0x3FFFu) - 8192);
    out->hy3_q15 = (int16_t)((int32_t)((h1 >> 48u) & 0x3FFFu) - 8192);
    out->hz3_q15 = (int16_t)((int32_t)(h2 & 0x3FFFu) - 8192);
    out->hw3_q15 = (int16_t)((int32_t)((h2 >> 16u) & 0x3FFFu) - 8192);

    out->hx4_q15 = (int16_t)((int32_t)((h2 >> 32u) & 0x1FFFu) - 4096);
    out->hw4_q15 = (int16_t)((int32_t)((h2 >> 48u) & 0x1FFFu) - 4096);

    /* Ensure non-trivial w-axis amplitude in zoom buckets 0..3 */
    if (bkt <= 3u) {
        if (out->hw2_q15 >= 0 && out->hw2_q15 < 5000) out->hw2_q15 += 5000;
        if (out->hw2_q15 < 0 && out->hw2_q15 > -5000) out->hw2_q15 -= 5000;
        if (out->hz2_q15 >= 0 && out->hz2_q15 < 4500) out->hz2_q15 += 4500;
        if (out->hz2_q15 < 0 && out->hz2_q15 > -4500) out->hz2_q15 -= 4500;
    }

    out->pose_rot_l   = (uint16_t)(h3 & 31u);
    out->pose_rot_r   = (uint16_t)((h3 >> 8u) & 31u);
    out->defect_flags = 0u;
    out->seed         = (uint32_t)(h0 ^ (h3 >> 16u));

    if (cohort == HG_COHORT_REPAIRABLE) {
        /* Repairable weak-w defect (healed by Phase 2a N2 XOR patch!) */
        out->hw2_q15 = 128;
        out->hw3_q15 = -96;
        out->defect_flags = 1u;
    } else if (cohort == HG_COHORT_BYZANTINE) {
        /* Fatal negative control: NC_FlatW_3D (w === 0) or NaN/Inf poison flag! */
        out->hw2_q15 = 0;
        out->hw3_q15 = 0;
        out->hw4_q15 = 0;
        out->defect_flags = ((u & 1u) ? 2u : 4u); /* bit1=nan_poison, bit2=NC_FlatW_3D */
    }

    out->mac32 = hg_imp3_mac32_bytes(out, 15u, 0x48344435u);
}

/* ============================================================================
 * 5. Exact Q15 4D Chiral Clifford Curve & Spin(4) Gr(2,4) Projection Kernels
 * ============================================================================ */

HG_HD void h4d_eval_curve_4d_q15(
    const Hyper4DCurve64 *c,
    uint16_t n2_patch,
    int32_t ox[HG_CURVE_PTS],
    int32_t oy[HG_CURVE_PTS],
    int32_t oz[HG_CURVE_PTS],
    int32_t ow[HG_CURVE_PTS]
) {
    int32_t hw2 = (int32_t)c->hw2_q15;
    int32_t hw3 = (int32_t)c->hw3_q15;
    int32_t hz2 = (int32_t)c->hz2_q15;
    if (n2_patch != 0u) {
        int32_t p0 = (int32_t)((n2_patch & 0xFu) + 1u) * 960;
        int32_t p1 = (int32_t)(((n2_patch >> 4u) & 0xFu) + 1u) * 768;
        hw2 = (n2_patch & 0x100u) ? (hw2 + p0) : (hw2 - p0);
        hw3 = (n2_patch & 0x200u) ? (hw3 + p1) : (hw3 - p1);
        hz2 ^= (int32_t)((n2_patch & 0x7Fu) * 64);
    }

    int32_t cmix = (int32_t)c->cliff_mix_q15;
    uint32_t p = (uint32_t)(c->cliff_p > 0u ? c->cliff_p : 1u);
    uint32_t q = (uint32_t)(c->cliff_q > 0u ? c->cliff_q : 3u);
    uint32_t ph = (uint32_t)c->cliff_ph;
    int flat_w = ((c->defect_flags & 4u) != 0u);

    int64_t mx = 0, my = 0, mz = 0, mw = 0;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        uint32_t t  = (i * 16u) & 255u;
        uint32_t pt = (p * t) & 255u;
        uint32_t qt = (q * t + ph) & 255u;
        uint32_t t2 = (2u * t) & 255u;
        uint32_t t3 = (3u * t) & 255u;
        uint32_t t4 = (4u * t) & 255u;

        int32_t x = (int32_t)(((int64_t)cmix * hg_cos_q15(pt)) / 32768LL)
                  + (int32_t)(((int64_t)c->hx2_q15 * hg_cos_q15(t2 + 11u)) / 32768LL)
                  + (int32_t)(((int64_t)c->hx3_q15 * hg_sin_q15(t3 + 29u)) / 32768LL)
                  + (int32_t)(((int64_t)c->hx4_q15 * hg_cos_q15(t4 + 7u))  / 32768LL);
        int32_t y = (int32_t)(((int64_t)cmix * hg_sin_q15(pt)) / 32768LL)
                  + (int32_t)(((int64_t)c->hy2_q15 * hg_sin_q15(t2 + 37u)) / 32768LL)
                  + (int32_t)(((int64_t)c->hy3_q15 * hg_cos_q15(t3 + 53u)) / 32768LL);
        int32_t z = (int32_t)(((int64_t)cmix * hg_cos_q15(qt)) / 32768LL)
                  + (int32_t)(((int64_t)hz2 * hg_cos_q15(t2 + 71u)) / 32768LL)
                  + (int32_t)(((int64_t)c->hz3_q15 * hg_sin_q15(t3 + 17u)) / 32768LL);
        int32_t w = flat_w ? 0 :
                    (int32_t)(((int64_t)cmix * hg_sin_q15(qt)) / 32768LL)
                  + (int32_t)(((int64_t)hw2 * hg_sin_q15(t2 + 83u)) / 32768LL)
                  + (int32_t)(((int64_t)hw3 * hg_cos_q15(t3 + 41u)) / 32768LL)
                  + (int32_t)(((int64_t)c->hw4_q15 * hg_sin_q15(t4 + 19u)) / 32768LL);

        ox[i] = x; oy[i] = y; oz[i] = z; ow[i] = w;
        mx += x; my += y; mz += z; mw += w;
    }

    int32_t cx = (int32_t)(mx / HG_CURVE_PTS);
    int32_t cy = (int32_t)(my / HG_CURVE_PTS);
    int32_t cz = (int32_t)(mz / HG_CURVE_PTS);
    int32_t cw = (int32_t)(mw / HG_CURVE_PTS);
    uint64_t s2 = 0ULL;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        ox[i] -= cx; oy[i] -= cy; oz[i] -= cz; ow[i] -= cw;
        s2 += (uint64_t)((int64_t)ox[i] * ox[i] + (int64_t)oy[i] * oy[i] +
                         (int64_t)oz[i] * oz[i] + (int64_t)ow[i] * ow[i]);
    }
    uint32_t rms = hg_isqrt64(s2 / HG_CURVE_PTS);
    if (rms < 64u) rms = 64u;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        ox[i] = (int32_t)(((int64_t)ox[i] * 32768LL) / (int64_t)rms);
        oy[i] = (int32_t)(((int64_t)oy[i] * 32768LL) / (int64_t)rms);
        oz[i] = (int32_t)(((int64_t)oz[i] * 32768LL) / (int64_t)rms);
        ow[i] = (int32_t)(((int64_t)ow[i] * 32768LL) / (int64_t)rms);
    }
}

/* Project 4D curve onto Spin(4) Gr(2,4) frame (il, ir) in [0..31]^2, with optional mirror & blur */
HG_HD void h4d_project_gr24_2d(
    const int32_t cx[HG_CURVE_PTS], const int32_t cy[HG_CURVE_PTS],
    const int32_t cz[HG_CURVE_PTS], const int32_t cw[HG_CURVE_PTS],
    uint32_t il, uint32_t ir, int mirror_x, int apply_blur,
    int32_t px[HG_CURVE_PTS], int32_t py[HG_CURVE_PTS]
) {
    int32_t u[4], v[4];
    h4d_spin4_frame_q15(il, ir, u, v);
    if (mirror_x) { u[0] = -u[0]; u[1] = -u[1]; u[2] = -u[2]; u[3] = -u[3]; }

    int32_t tx[HG_CURVE_PTS], ty[HG_CURVE_PTS];
    int64_t sx = 0, sy = 0;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        tx[i] = (int32_t)(((int64_t)u[0] * cx[i] + (int64_t)u[1] * cy[i] +
                           (int64_t)u[2] * cz[i] + (int64_t)u[3] * cw[i]) / 32768LL);
        ty[i] = (int32_t)(((int64_t)v[0] * cx[i] + (int64_t)v[1] * cy[i] +
                           (int64_t)v[2] * cz[i] + (int64_t)v[3] * cw[i]) / 32768LL);
        sx += tx[i]; sy += ty[i];
    }
    int32_t mx = (int32_t)(sx / HG_CURVE_PTS);
    int32_t my = (int32_t)(sy / HG_CURVE_PTS);
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) { tx[i] -= mx; ty[i] -= my; }

    if (apply_blur) {
        for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
            uint32_t im = (i + HG_CURVE_PTS - 1u) & (HG_CURVE_PTS - 1u);
            uint32_t ip = (i + 1u) & (HG_CURVE_PTS - 1u);
            px[i] = (tx[im] + 2 * tx[i] + tx[ip]) / 4;
            py[i] = (ty[im] + 2 * ty[i] + ty[ip]) / 4;
        }
    } else {
        for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) { px[i] = tx[i]; py[i] = ty[i]; }
    }

    uint64_t s2 = 0ULL;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        s2 += (uint64_t)((int64_t)px[i] * px[i] + (int64_t)py[i] * py[i]);
    }
    uint32_t rms = hg_isqrt64(s2 / HG_CURVE_PTS);
    if (rms < 64u) rms = 64u;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        px[i] = (int32_t)(((int64_t)px[i] * 32768LL) / (int64_t)rms);
        py[i] = (int32_t)(((int64_t)py[i] * 32768LL) / (int64_t)rms);
    }
}

HG_HD void h4d_eval_candidate_full(
    const Hyper4DCurve64 *c,
    uint16_t n2_patch,
    Hyper4DVerdict32 *v
) {
    /* 3x Mandatory Negative Controls:
     *   NC1: Non-degenerate Clifford scale (cliff_mix_q15 > 0 && p != q)
     *   NC2: No fatal NaN/Inf poison flag (bit1)
     *   NC3: No fatal NC_FlatW_3D (w === 0) trap flag (bit2) */
    uint32_t nc_pass = 0u;
    if (c->cliff_mix_q15 > 0 && c->cliff_p != c->cliff_q) nc_pass++;
    if ((c->defect_flags & 2u) == 0u) nc_pass++;
    if ((c->defect_flags & 4u) == 0u) nc_pass++;

    if (nc_pass < HG_NEG_CONTROLS) {
        v->qmc_pass       = 0u;
        v->nc_pass        = nc_pass;
        v->min_ch64_q16   = 0u;
        v->min_ch256_q16  = 0u;
        v->min_ch1024_q16 = 0u;
        v->antipodal_q16  = 0u;
        v->n2_patch_mask  = n2_patch;
        v->n3a_trit       = HG_N3A_QUARANTINED;
        v->signed_off     = 0u;
        v->mac32          = hg_imp3_mac32_bytes(v, 7u, 0x56344435u);
        return;
    }

    int32_t cx[HG_CURVE_PTS], cy[HG_CURVE_PTS], cz[HG_CURVE_PTS], cw[HG_CURVE_PTS];
    h4d_eval_curve_4d_q15(c, n2_patch, cx, cy, cz, cw);

    /* Ensure non-zero 4th dimension energy (guards repairable weak-w cohort!) */
    uint64_t w_en = 0ULL;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) w_en += (uint64_t)((int64_t)cw[i] * cw[i]);

    /* Project 16 representative HyperGlyph-256 poses (2*i, 2*j) & 8 HoloGlyph-64 poses */
    int32_t gx[16][HG_CURVE_PTS], gy[16][HG_CURVE_PTS];
    uint32_t rl = (uint32_t)c->pose_rot_l;
    uint32_t rr = (uint32_t)c->pose_rot_r;
    for (uint32_t k = 0u; k < 16u; ++k) {
        uint32_t il = ((k & 3u) * 8u + rl) & 31u;
        uint32_t ir = (((k >> 2u) & 3u) * 8u + rr) & 31u;
        h4d_project_gr24_2d(cx, cy, cz, cw, il, ir, 0, 0, gx[k], gy[k]);
    }

    /* 1. Nested M=64 separation (stride-4 on Q32) */
    uint32_t min64 = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < 16u; ++i) {
        uint32_t offs[3] = {1u, 4u, 5u};
        for (uint32_t t = 0u; t < 3u; ++t) {
            uint32_t j = (i + offs[t]) & 15u;
            uint32_t d = hg_chamfer_q16(gx[i], gy[i], gx[j], gy[j]);
            if (d < min64) min64 = d;
        }
    }

    /* 2. HyperGlyph-256 (1 Byte/Glyph) separation across stride-2 S^2_+ x S^2_- neighbors */
    uint32_t min256 = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 12u; ++k) {
        uint32_t il0 = (k * 2u + rl) & 31u;
        uint32_t ir0 = ((k * 6u) + rr) & 31u;
        uint32_t il1 = (il0 + 2u) & 31u;
        uint32_t ir1 = (ir0 + 2u) & 31u;
        int32_t ax[HG_CURVE_PTS], ay[HG_CURVE_PTS], bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        h4d_project_gr24_2d(cx, cy, cz, cw, il0, ir0, 0, 0, ax, ay);
        h4d_project_gr24_2d(cx, cy, cz, cw, il1, ir0, 0, 0, bx, by);
        uint32_t d1 = hg_chamfer_q16(ax, ay, bx, by);
        if (d1 < min256) min256 = d1;
        h4d_project_gr24_2d(cx, cy, cz, cw, il0, ir1, 0, 0, bx, by);
        uint32_t d2 = hg_chamfer_q16(ax, ay, bx, by);
        if (d2 < min256) min256 = d2;
    }

    /* 3. HyperGlyph-1024 (10-Bit) separation across stride-1 S^2_+ x S^2_- neighbors */
    uint32_t min1024 = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 8u; ++k) {
        uint32_t il0 = (k * 3u + rl) & 31u;
        uint32_t ir0 = (k * 5u + rr) & 31u;
        int32_t ax[HG_CURVE_PTS], ay[HG_CURVE_PTS], bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        h4d_project_gr24_2d(cx, cy, cz, cw, il0, ir0, 0, 0, ax, ay);
        h4d_project_gr24_2d(cx, cy, cz, cw, (il0 + 1u) & 31u, (ir0 + 1u) & 31u, 0, 0, bx, by);
        uint32_t d = hg_chamfer_q16(ax, ay, bx, by);
        if (d < min1024) min1024 = d;
    }

    /* 4. Chiral antipodal mirror separation */
    uint32_t min_anti = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 8u; ++k) {
        uint32_t il = ((k & 3u) * 8u + rl) & 31u;
        uint32_t ir = (((k >> 2u) & 3u) * 8u + rr) & 31u;
        int32_t mx[HG_CURVE_PTS], my[HG_CURVE_PTS];
        h4d_project_gr24_2d(cx, cy, cz, cw, il, ir, 1, 0, mx, my);
        uint32_t da = hg_chamfer_q16(gx[k], gy[k], mx, my);
        if (da < min_anti) min_anti = da;
    }

    /* 5. 64-pt U57 Optical Blur & Cross-Bank QMC Siege (verifies blurred glyph beats rival!) */
    uint32_t qmc_pass = 0u;
    for (uint32_t q = 0u; q < HG_QMC_POINTS; ++q) {
        uint32_t pr = hg_u57_probe(q, c->seed ^ (uint32_t)n2_patch);
        uint32_t gi = pr & 15u;
        uint32_t gj = (gi + 1u + ((pr >> 4u) % 15u)) & 15u;
        uint32_t il = ((gi & 3u) * 8u + rl) & 31u;
        uint32_t ir = (((gi >> 2u) & 3u) * 8u + rr) & 31u;
        int32_t bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        h4d_project_gr24_2d(cx, cy, cz, cw, il, ir, 0, 1, bx, by);
        uint32_t d_self  = hg_chamfer_q16(gx[gi], gy[gi], bx, by);
        uint32_t d_other = hg_chamfer_q16(gx[gj], gy[gj], bx, by);
        if (d_self < d_other && min_anti >= H4D_MIN_ANTI_Q16 && w_en >= 500000000ULL) {
            qmc_pass++;
        }
    }

    uint8_t ok = (qmc_pass == HG_QMC_POINTS && nc_pass == HG_NEG_CONTROLS &&
                  min256 >= H4D_MIN_CH256_Q16 && min_anti >= H4D_MIN_ANTI_Q16 &&
                  w_en >= 500000000ULL) ? 1u : 0u;

    v->qmc_pass       = qmc_pass;
    v->nc_pass        = nc_pass;
    v->min_ch64_q16   = min64;
    v->min_ch256_q16  = min256;
    v->min_ch1024_q16 = min1024;
    v->antipodal_q16  = min_anti;
    v->n2_patch_mask  = n2_patch;
    v->n3a_trit       = ok ? (n2_patch ? HG_N3A_REPAIRED : HG_N3A_SIGNED_OFF) : HG_N3A_QUARANTINED;
    v->signed_off     = ok;
    v->mac32          = hg_imp3_mac32_bytes(v, 7u, 0x56344435u);
}

/* Composite optimality score weighting M=256 + M=1024 + M=64 + chiral antipodal */
HG_HD uint32_t h4d_pareto_score_q16(const Hyper4DVerdict32 *v) {
    if (!v->signed_off) return 0u;
    return v->min_ch256_q16 * 2u +
           v->min_ch1024_q16 * 2u +
           v->min_ch64_q16 +
           v->antipodal_q16;
}

#endif /* HYPERGLYPH_4D_COMMON_H */
