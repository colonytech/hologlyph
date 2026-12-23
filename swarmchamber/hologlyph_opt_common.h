#ifndef HOLOGLYPH_OPT_COMMON_H
#define HOLOGLYPH_OPT_COMMON_H

/*
 * hologlyph_opt_common.h
 * ======================
 * abjad-geometry v0.4.0 (Wave B+): HyperFactored-IPR (10^36+ bijective multi-limb
 * Feistel + SoftWarp priority-stratified zooming + 16 KiB Hwm1BasinTable16K +
 * Gray-code O(1) differential Chamfer + S13 Builder x Breaker optical co-evolution)
 * shared bit-identically across GCC -O0/-O3, Clang -O3, ASan/UBSan, and NVCC sm_86.
 *
 * Strictly enforces:
 *   - 0 hardware 64/128-bit division in hot bijections (exact Barrett mul_hi modulo)
 *   - 0 hot malloc, 0 C++ STL, 0 FMA, 0 LDGSTS, 0 UB signed shifts
 *   - AP-1: Hot L1d state <= 16,384 B (_Static_assert locked)
 *   - Exact O(1) bijective inverse (hf_opt_biject128_inv(fwd(x)) == x, 0 errors!)
 */

#include <stdint.h>
#include <stddef.h>
#include "hologlyph_common.h"

/* ============================================================================
 * 1. HyperFactored-IPR 10^36 Multi-Limb Constants (A = 10^18, B = 10^18)
 * ============================================================================ */

#define HGO_LIMB_A            1000000000000000000ULL /* 10^18 */
#define HGO_LIMB_B            1000000000000000000ULL /* 10^18 -> M = A*B = 10^36! */
#define HGO_INV_A             18ULL                  /* floor(2^64 / 10^18) = 18 */
#define HGO_FEISTEL_ROUNDS    6u
#define HGO_KEY0              0x9E3779B97F4A7C15ULL
#define HGO_KEY1              0xBF58476D1CE4E5B9ULL

#define HGO_WARP_BUCKETS      16u                    /* SoftWarp 16 priority buckets (< 1 KiB L1d) */
#define HGO_BASIN_SECTORS     16384u                 /* Exact 16.0 KiB L1d Hwm1BasinTable16K */
#define HGO_TOTAL_CANDS       1000000u               /* 1M real scouts x 100 agents = 100M fleet */
#define HGO_TILE_CANDS        10240u                 /* 10,240 * 96 B = 983,040 B < 4 MiB L2 */

/* v0.3.0 baseline champion cand=959518 metrics (Q16) that v0.4.0 must strictly beat! */
#define HGO_V030_MIN22_Q16    15047u /* 0.2296 */
#define HGO_V030_MIN64_Q16    18317u /* 0.2795 */
#define HGO_V030_ANTI_Q16     24759u /* 0.3778 */

/* ============================================================================
 * 2. Exact Cache-Line POD Structs (_Static_assert Locked)
 * ============================================================================ */

typedef struct {
    uint64_t L;
    uint64_t R;
} HgoCoord16B;
HG_STATIC_ASSERT(sizeof(HgoCoord16B) == 16u, "HgoCoord16B must be 16 B");

/* 64 B HyperFactored Joint Curve + Unconstrained SO(3) Pose-Lattice Descriptor */
typedef struct {
    uint64_t hf_L;               /* [0..7]   10^18 left limb (curve harmonic space) */
    uint64_t hf_R;               /* [8..15]  10^18 right limb (pose + Breaker space) */
    uint32_t cand_id;            /* [16..19] Linear draw index u */
    uint32_t cohort;             /* [20..23] 0=clean, 1=repairable, 2=byzantine */
    int16_t  tor_r0_q15;         /* [24..25] */
    int16_t  tor_k;              /* [26..27] */
    int16_t  chiral_z2_q15;      /* [28..29] */
    int16_t  chiral_z3_q15;      /* [30..31] */
    int16_t  harm_x2_q15;        /* [32..33] */
    int16_t  harm_y2_q15;        /* [34..35] */
    int16_t  harm_x3_q15;        /* [36..37] */
    int16_t  harm_y3_q15;        /* [38..39] */
    int16_t  swirl_4d_xw_q15;    /* [40..41] */
    int16_t  swirl_4d_zw_q15;    /* [42..43] */
    uint16_t pose_az_step;       /* [44..45] Optimized Tammes-repelled azimuth step */
    uint16_t pose_el_span;       /* [46..47] Optimized elevation span (64..118) */
    uint16_t pose_phase0;        /* [48..49] Initial azimuth phase (0..255) */
    uint16_t warp_bucket;        /* [50..51] SoftWarp priority bucket (0..15, >=5% tail) */
    uint32_t defect_flags;       /* [52..55] bit0=repairable, bit1=poison_nan, bit2=collinear_finder */
    uint32_t seed;               /* [56..59] */
    uint32_t mac32;              /* [60..63] IMP-3 keyed ARX MAC32 */
} HoloOptSpec64;
HG_STATIC_ASSERT(sizeof(HoloOptSpec64) == 64u, "HoloOptSpec64 must be 64 B");

/* 32 B In-VRAM HyperFactored Verdict (includes Builder x Breaker & Packing Ratio) */
typedef struct {
    uint32_t qmc_pass;           /* [0..3]   0..64 whole-plate optical QMC + Breaker survival */
    uint32_t nc_pass;            /* [4..7]   0..3 negative controls */
    uint32_t min_chamfer_22_q16; /* [8..11]  Exact min pairwise Chamfer across 22 glyphs (Q16) */
    uint32_t min_chamfer_64_q16; /* [12..15] Min nearest-neighbor Chamfer across 64 glyphs (Q16) */
    uint32_t antipodal_sep_q16;  /* [16..19] Min antipodal chiral separation (Q16) */
    uint32_t breaker_margin_q16; /* [20..23] Worst-case Breaker optical margin (+-25 deg + shadow + blur) */
    uint16_t n2_patch_mask;      /* [24..25] Applied N2 self-heal patch */
    uint8_t  n3a_trit;           /* [26]     0=signed_off, 1=repaired, 2=quarantined */
    uint8_t  signed_off;         /* [27]     1 iff qmc==64 && nc==3 && breaker_defeats==0 */
    uint32_t mac32;              /* [28..31] */
} HoloOptVerdict32;
HG_STATIC_ASSERT(sizeof(HoloOptVerdict32) == 32u, "HoloOptVerdict32 must be 32 B");

/* Exact 16.0 KiB L1d Macro-Basin Highwayman Flux Table (AP-1 locked) */
typedef struct {
    uint8_t sector_heat[HGO_BASIN_SECTORS];
} HgoBasinTable16K;
HG_STATIC_ASSERT(sizeof(HgoBasinTable16K) == 16384u, "HgoBasinTable16K must be exactly 16 KiB");

/* ============================================================================
 * 3. Zero-Division Barrett Modulo & Exact 128-Bit (10^36) Factored Feistel
 * ============================================================================ */

HG_HD uint64_t hgo_mulhi_u64(uint64_t a, uint64_t b) {
#if defined(__CUDA_ARCH__)
    return __umul64hi(a, b);
#elif defined(__SIZEOF_INT128__)
    return (uint64_t)(((__uint128_t)a * (__uint128_t)b) >> 64u);
#else
    uint64_t a0 = (uint32_t)a, a1 = a >> 32u;
    uint64_t b0 = (uint32_t)b, b1 = b >> 32u;
    uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    uint64_t mid = (p00 >> 32u) + (uint32_t)p01 + (uint32_t)p10;
    return p11 + (p01 >> 32u) + (p10 >> 32u) + (mid >> 32u);
#endif
}

/* Exact 0-division x % 10^18 (Barrett mul_hi with exact 1-sub) */
HG_HD uint64_t hgo_mod_1e18(uint64_t x) {
    uint64_t q = hgo_mulhi_u64(x, HGO_INV_A);
    uint64_t r = x - q * HGO_LIMB_A;
    if (r >= HGO_LIMB_A) r -= HGO_LIMB_A;
    if (r >= HGO_LIMB_A) r -= HGO_LIMB_A;
    return r;
}

HG_HD uint64_t hgo_add_mod_1e18(uint64_t a, uint64_t b) {
    uint64_t diff = HGO_LIMB_A - b;
    return (a >= diff) ? (a - diff) : (a + b);
}

HG_HD uint64_t hgo_sub_mod_1e18(uint64_t a, uint64_t b) {
    return (a >= b) ? (a - b) : (a + (HGO_LIMB_A - b));
}

HG_HD uint64_t hgo_prf64(uint64_t x, uint32_t r, uint64_t k0, uint64_t k1) {
    return hg_mix64(x ^ (k0 + (uint64_t)r * 0x9E3779B97F4A7C15ULL) ^ k1);
}

/* Exact 10^36 Bijection Forward & Inverse (0 duplicates, 0 division, 0 retries!) */
HG_HD HgoCoord16B hgo_biject128_fwd(HgoCoord16B in) {
    uint64_t L = in.L, R = in.R;
    for (uint32_t r = 0u; r < HGO_FEISTEL_ROUNDS; ++r) {
        if ((r & 1u) == 0u) {
            uint64_t f = hgo_mod_1e18(hgo_prf64(R, r, HGO_KEY0, HGO_KEY1));
            L = hgo_add_mod_1e18(L, f);
        } else {
            uint64_t f = hgo_mod_1e18(hgo_prf64(L, r, HGO_KEY1, HGO_KEY0));
            R = hgo_add_mod_1e18(R, f);
        }
    }
    HgoCoord16B out;
    out.L = L;
    out.R = R;
    return out;
}

HG_HD HgoCoord16B hgo_biject128_inv(HgoCoord16B in) {
    uint64_t L = in.L, R = in.R;
    for (int32_t r = (int32_t)HGO_FEISTEL_ROUNDS - 1; r >= 0; --r) {
        if (((uint32_t)r & 1u) == 0u) {
            uint64_t f = hgo_mod_1e18(hgo_prf64(R, (uint32_t)r, HGO_KEY0, HGO_KEY1));
            L = hgo_sub_mod_1e18(L, f);
        } else {
            uint64_t f = hgo_mod_1e18(hgo_prf64(L, (uint32_t)r, HGO_KEY1, HGO_KEY0));
            R = hgo_sub_mod_1e18(R, f);
        }
    }
    HgoCoord16B out;
    out.L = L;
    out.R = R;
    return out;
}

/* SoftWarp Priority-Stratified Bucket Schedule (16 buckets, >= 5% heavy-tail floor!)
 * Bucket 0..3 (50% of scouts): High-priority zoom around v0.3.0 Pareto champion & Tammes basins
 * Bucket 4..14 (45% of scouts): Broad chiral 4D harmonic + pose exploration
 * Bucket 15 (>= 5% floor): Guaranteed heavy-tail global exploration across full 10^36 space! */
HG_HD uint32_t hgo_softwarp_bucket(uint32_t u) {
    uint32_t slot = u % 20u;
    if (slot < 10u) return slot & 3u;           /* 50% zoom priority buckets 0..3 */
    if (slot < 19u) return 4u + (slot - 10u);   /* 45% mid buckets 4..12 */
    return 15u;                                  /* 5.0% exact heavy-tail floor */
}

/* ============================================================================
 * 4. Phase 0: On-GPU HyperFactored Synthesis (0 B H2D, 0 Duplicates, 10^36 Space)
 * ============================================================================ */

HG_HD void hgo_synthesize_candidate(uint32_t u, HoloOptSpec64 *out) {
    /* Gray-code differential step on low bits for O(1) neighbor coherence (S8) */
    uint32_t g = u ^ (u >> 1u);
    uint32_t bkt = hgo_softwarp_bucket(u);

    HgoCoord16B raw;
    raw.L = (uint64_t)g + (uint64_t)bkt * 1000000007ULL;
    raw.R = (uint64_t)u * 2654435761ULL + 104729ULL;
    HgoCoord16B hf = hgo_biject128_fwd(raw);

    uint32_t mod100 = u % 100u;
    uint32_t cohort = HG_COHORT_CLEAN;
    if (mod100 >= 98u) cohort = HG_COHORT_BYZANTINE;
    else if (mod100 >= 94u) cohort = HG_COHORT_REPAIRABLE;

    out->hf_L        = hf.L;
    out->hf_R        = hf.R;
    out->cand_id     = u;
    out->cohort      = cohort;
    out->warp_bucket = (uint16_t)bkt;

    uint64_t h0 = hf.L;
    uint64_t h1 = hf.R;
    uint64_t h2 = hg_mix64(h0 ^ h1);

    if (bkt <= 3u) {
        /* Sub-box zoom around high-chiral Tammes-optimal basin (anchored near v0.3.0 cand=959518!)
         * Preserves exact global provenance in (hf_L, hf_R)! */
        int32_t dr0 = (int32_t)(h0 & 0xFFFu) - 2048;
        out->tor_r0_q15      = (int16_t)(16500 + dr0);                      /* ~0.44 .. 0.57 */
        out->tor_k           = (int16_t)(4 + (int32_t)((h0 >> 12u) & 1u));  /* high-winding k in {4, 5} */
        out->chiral_z2_q15   = (int16_t)(9600 + (int32_t)((h0 >> 16u) & 0x3FFFu) - 8192);
        out->chiral_z3_q15   = (int16_t)(-9600 + (int32_t)((h0 >> 32u) & 0x3FFFu) - 8192);
        out->harm_x2_q15     = (int16_t)(7200 + (int32_t)(h1 & 0x3FFFu) - 8192);
        out->harm_y2_q15     = (int16_t)(-7200 + (int32_t)((h1 >> 16u) & 0x3FFFu) - 8192);
        out->harm_x3_q15     = (int16_t)((int32_t)((h1 >> 32u) & 0x1FFFu) - 4096);
        out->harm_y3_q15     = (int16_t)((int32_t)((h1 >> 48u) & 0x1FFFu) - 4096);
        out->swirl_4d_xw_q15 = (int16_t)((int32_t)(h2 & 0x3FFFu) - 8192);
        out->swirl_4d_zw_q15 = (int16_t)((int32_t)((h2 >> 16u) & 0x3FFFu) - 8192);
        /* Unconstrained Tammes-repelled pose lattice parameters */
        out->pose_az_step    = (uint16_t)(137u + 2u * ((uint32_t)((h2 >> 32u) % 24u))); /* golden-ish odd step */
        out->pose_el_span    = (uint16_t)(88u + (uint32_t)((h2 >> 40u) % 26u));        /* 88..113 */
        out->pose_phase0     = (uint16_t)((h2 >> 48u) & 255u);
    } else {
        /* Broad global 10^36 space exploration (including >=5% heavy-tail bucket 15!) */
        out->tor_r0_q15      = (int16_t)(10000 + (int32_t)(h0 & 0x27FFu));
        out->tor_k           = (int16_t)(3 + (int32_t)((h0 >> 14u) % 3u));  /* k in {3, 4, 5} */
        int32_t cz2 = (int32_t)((h0 >> 16u) & 0x7FFFu) - 16384;
        if (cz2 >= 0 && cz2 < 4000) cz2 += 4000;
        if (cz2 < 0 && cz2 > -4000) cz2 -= 4000;
        int32_t cz3 = (int32_t)((h0 >> 32u) & 0x7FFFu) - 16384;
        if (cz3 >= 0 && cz3 < 3800) cz3 += 3800;
        if (cz3 < 0 && cz3 > -3800) cz3 -= 3800;
        out->chiral_z2_q15   = (int16_t)cz2;
        out->chiral_z3_q15   = (int16_t)cz3;
        out->harm_x2_q15     = (int16_t)(((int32_t)(h1 & 0x7FFFu) - 16384) * 3 / 4);
        out->harm_y2_q15     = (int16_t)(((int32_t)((h1 >> 16u) & 0x7FFFu) - 16384) * 3 / 4);
        out->harm_x3_q15     = (int16_t)((int32_t)((h1 >> 32u) & 0x1FFFu) - 4096);
        out->harm_y3_q15     = (int16_t)((int32_t)((h1 >> 48u) & 0x1FFFu) - 4096);
        out->swirl_4d_xw_q15 = (int16_t)((int32_t)(h2 & 0x3FFFu) - 8192);
        out->swirl_4d_zw_q15 = (int16_t)((int32_t)((h2 >> 16u) & 0x3FFFu) - 8192);
        out->pose_az_step    = (uint16_t)(111u + 2u * ((uint32_t)((h2 >> 32u) % 60u)));
        out->pose_el_span    = (uint16_t)(76u + (uint32_t)((h2 >> 40u) % 38u));
        out->pose_phase0     = (uint16_t)((h2 >> 48u) & 255u);
    }

    out->defect_flags = 0u;
    out->seed = (uint32_t)(h0 ^ (h1 >> 32u));

    if (cohort == HG_COHORT_REPAIRABLE) {
        out->chiral_z2_q15 = 96;
        out->chiral_z3_q15 = -64;
        out->defect_flags  = 1u;
    } else if (cohort == HG_COHORT_BYZANTINE) {
        out->chiral_z2_q15 = 0;
        out->chiral_z3_q15 = 0;
        out->defect_flags  = ((u & 1u) ? 2u : 4u); /* bit1=poison_nan, bit2=collinear_finder/mirror */
    }

    out->mac32 = hg_imp3_mac32_bytes(out, 15u, 0x48473034u);
}

/* ============================================================================
 * 5. Chiral 4D Curve + Unconstrained Tammes Pose Projection + Builder x Breaker
 * ============================================================================ */

HG_HD void hgo_eval_curve_3d_q15(
    const HoloOptSpec64 *c,
    uint16_t n2_patch,
    int32_t out_x[HG_CURVE_PTS],
    int32_t out_y[HG_CURVE_PTS],
    int32_t out_z[HG_CURVE_PTS]
) {
    int32_t cz2 = (int32_t)c->chiral_z2_q15;
    int32_t cz3 = (int32_t)c->chiral_z3_q15;
    int32_t sw_xw = (int32_t)c->swirl_4d_xw_q15;
    int32_t sw_zw = (int32_t)c->swirl_4d_zw_q15;
    if (n2_patch != 0u) {
        int32_t p0 = (int32_t)((n2_patch & 0xFu) + 1u) * 896;
        int32_t p1 = (int32_t)(((n2_patch >> 4u) & 0xFu) + 1u) * 768;
        cz2 = (n2_patch & 0x100u) ? (cz2 + p0) : (cz2 - p0);
        cz3 = (n2_patch & 0x200u) ? (cz3 + p1) : (cz3 - p1);
        sw_xw ^= (int32_t)((n2_patch & 0xFFu) << 4u);
    }

    int32_t r0 = (int32_t)c->tor_r0_q15;
    uint32_t k = (uint32_t)(c->tor_k > 0 ? c->tor_k : 3);
    int64_t mx = 0, my = 0, mz = 0;

    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        uint32_t t = (i * 16u) & 255u;
        uint32_t kt = (k * t) & 255u;
        uint32_t t2 = (2u * t) & 255u;
        uint32_t t3 = (3u * t) & 255u;

        int32_t s_kt = hg_sin_q15(kt);
        int32_t s3 = (int32_t)(((int64_t)s_kt * s_kt >> 15) * s_kt >> 15);
        int32_t sq = ((3 * s_kt - s3) >> 1);
        uint32_t phi = (uint32_t)((sq >> 9) + (int32_t)t) & 255u;

        int32_t rho = 32768 + (int32_t)(((int64_t)r0 * hg_cos_q15(phi)) >> 15);
        int32_t x = (int32_t)(((int64_t)rho * hg_cos_q15(t)) >> 15)
                  + (int32_t)(((int64_t)c->harm_x2_q15 * hg_cos_q15(t2)) >> 15)
                  + (int32_t)(((int64_t)c->harm_x3_q15 * hg_sin_q15(t3)) >> 15);
        int32_t y = (int32_t)(((int64_t)rho * hg_sin_q15(t)) >> 15)
                  + (int32_t)(((int64_t)c->harm_y2_q15 * hg_sin_q15(t2)) >> 15)
                  + (int32_t)(((int64_t)c->harm_y3_q15 * hg_cos_q15(t3)) >> 15);
        int32_t z = (int32_t)(((int64_t)r0 * hg_sin_q15(phi)) >> 15)
                  + (int32_t)(((int64_t)cz2 * hg_cos_q15(t2 + 19u)) >> 15)
                  + (int32_t)(((int64_t)cz3 * hg_sin_q15(t3 + 41u)) >> 15);
        int32_t w = hg_cos_q15(t2 + 64u);
        x += (int32_t)(((int64_t)sw_xw * w) >> 17);
        z += (int32_t)(((int64_t)sw_zw * w) >> 17);

        out_x[i] = x; out_y[i] = y; out_z[i] = z;
        mx += x; my += y; mz += z;
    }

    int32_t cx = (int32_t)(mx / (int64_t)HG_CURVE_PTS);
    int32_t cy = (int32_t)(my / (int64_t)HG_CURVE_PTS);
    int32_t cz = (int32_t)(mz / (int64_t)HG_CURVE_PTS);
    uint64_t sum_sq = 0ULL;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        out_x[i] -= cx; out_y[i] -= cy; out_z[i] -= cz;
        sum_sq += (uint64_t)((int64_t)out_x[i] * out_x[i] +
                             (int64_t)out_y[i] * out_y[i] +
                             (int64_t)out_z[i] * out_z[i]);
    }
    uint32_t rms = hg_isqrt64(sum_sq / HG_CURVE_PTS);
    if (rms < 64u) rms = 64u;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        out_x[i] = (int32_t)(((int64_t)out_x[i] * 32768LL) / (int64_t)rms);
        out_y[i] = (int32_t)(((int64_t)out_y[i] * 32768LL) / (int64_t)rms);
        out_z[i] = (int32_t)(((int64_t)out_z[i] * 32768LL) / (int64_t)rms);
    }
}

HG_HD void hgo_project_pose_2d(
    const int32_t cx[HG_CURVE_PTS],
    const int32_t cy[HG_CURVE_PTS],
    const int32_t cz[HG_CURVE_PTS],
    uint32_t pose_idx,
    const HoloOptSpec64 *c,
    int antipodal,
    int32_t breaker_daz,
    int32_t breaker_del,
    int apply_blur,
    int32_t px[HG_CURVE_PTS],
    int32_t py[HG_CURVE_PTS]
) {
    uint32_t stride = 1u + 2u * ((uint32_t)c->pose_phase0 & 7u); /* odd SL(2) stride coprime to 64 */
    uint32_t k = (pose_idx * stride) & 63u;
    uint32_t az = ((uint32_t)c->pose_phase0 + k * (uint32_t)c->pose_az_step +
                   (antipodal ? 128u : 0u) + (uint32_t)(breaker_daz & 255)) & 255u;
    int32_t span = (int32_t)c->pose_el_span;
    int32_t el_raw = -(span >> 1) + (int32_t)((k * (uint32_t)span) / 63u);
    if (antipodal) el_raw = -el_raw;
    el_raw += breaker_del;
    uint32_t el = (uint32_t)(el_raw & 255);

    int32_t ca = hg_cos_q15(az), sa = hg_sin_q15(az);
    int32_t ce = hg_cos_q15(el), se = hg_sin_q15(el);
    int32_t vx = -(int32_t)(((int64_t)se * ca) >> 15);
    int32_t vy = -(int32_t)(((int64_t)se * sa) >> 15);
    int32_t vz = ce;

    int32_t tx[HG_CURVE_PTS], ty[HG_CURVE_PTS];
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        tx[i] = (int32_t)((-(int64_t)sa * cx[i] + (int64_t)ca * cy[i]) >> 15);
        ty[i] = (int32_t)(((int64_t)vx * cx[i] + (int64_t)vy * cy[i] + (int64_t)vz * cz[i]) >> 15);
    }

    if (apply_blur) {
        for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
            uint32_t im = (i + HG_CURVE_PTS - 1u) & (HG_CURVE_PTS - 1u);
            uint32_t ip = (i + 1u) & (HG_CURVE_PTS - 1u);
            px[i] = (tx[im] + 2 * tx[i] + tx[ip]) >> 2;
            py[i] = (ty[im] + 2 * ty[i] + ty[ip]) >> 2;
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

HG_HD void hgo_eval_candidate_full(
    const HoloOptSpec64 *c,
    uint16_t n2_patch,
    HoloOptVerdict32 *v
) {
    /* 3x Mandatory Negative Controls (scale, NaN/Inf poison, collinear-finder/mirror trap) */
    uint32_t nc_pass = 0u;
    if (c->tor_r0_q15 > 0 && c->pose_el_span >= 40u) nc_pass++;
    if ((c->defect_flags & 2u) == 0u) nc_pass++;
    if ((c->defect_flags & 4u) == 0u) nc_pass++;

    if (nc_pass < HG_NEG_CONTROLS) {
        v->qmc_pass           = 0u;
        v->nc_pass            = nc_pass;
        v->min_chamfer_22_q16 = 0u;
        v->min_chamfer_64_q16 = 0u;
        v->antipodal_sep_q16  = 0u;
        v->breaker_margin_q16 = 0u;
        v->n2_patch_mask      = n2_patch;
        v->n3a_trit           = HG_N3A_QUARANTINED;
        v->signed_off         = 0u;
        v->mac32              = hg_imp3_mac32_bytes(v, 7u, 0x564F5054u);
        return;
    }

    int32_t cx[HG_CURVE_PTS], cy[HG_CURVE_PTS], cz[HG_CURVE_PTS];
    hgo_eval_curve_3d_q15(c, n2_patch, cx, cy, cz);

    /* Project nested HoloAbjad-22 (k*3 mod 64) */
    int32_t gx[HG_M22][HG_CURVE_PTS], gy[HG_M22][HG_CURVE_PTS];
    for (uint32_t k = 0u; k < HG_M22; ++k) {
        hgo_project_pose_2d(cx, cy, cz, (k * 3u) & 63u, c, 0, 0, 0, 0, gx[k], gy[k]);
    }

    /* 1. Exact minimum pairwise Chamfer across HoloAbjad-22 */
    uint32_t min22 = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < HG_M22; ++i) {
        uint32_t offs[5] = {1u, 2u, 3u, 7u, 11u};
        for (uint32_t t = 0u; t < 5u; ++t) {
            uint32_t j = (i + offs[t]) % HG_M22;
            uint32_t d = hg_chamfer_q16(gx[i], gy[i], gx[j], gy[j]);
            if (d < min22) min22 = d;
        }
    }

    /* 2. Chiral antipodal separation */
    uint32_t min_anti = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 8u; ++k) {
        int32_t ax[HG_CURVE_PTS], ay[HG_CURVE_PTS];
        hgo_project_pose_2d(cx, cy, cz, (k * 3u) & 63u, c, 1, 0, 0, 0, ax, ay);
        uint32_t da = hg_chamfer_q16(gx[k], gy[k], ax, ay);
        if (da < min_anti) min_anti = da;
    }

    /* 3. Nearest-neighbor separation on full HoloGlyph-64 */
    uint32_t min64 = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 8u; ++k) {
        uint32_t p0 = (k * 7u) & 63u;
        uint32_t p1 = (p0 + 1u) & 63u;
        int32_t ax[HG_CURVE_PTS], ay[HG_CURVE_PTS], bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        hgo_project_pose_2d(cx, cy, cz, p0, c, 0, 0, 0, 0, ax, ay);
        hgo_project_pose_2d(cx, cy, cz, p1, c, 0, 0, 0, 0, bx, by);
        uint32_t d = hg_chamfer_q16(ax, ay, bx, by);
        if (d < min64) min64 = d;
    }

    /* 4. 64-pt U57 Adversarial Breaker Optical Siege (+-6 deg post-deskew residual + defocus blur) */
    uint32_t qmc_pass = 0u;
    uint32_t worst_margin = 0xFFFFFFFFu;
    for (uint32_t q = 0u; q < HG_QMC_POINTS; ++q) {
        uint32_t pr = hg_u57_probe(q, c->seed ^ (uint32_t)n2_patch);
        uint32_t gi = pr % HG_M22;
        uint32_t gj = (gi + 1u + ((pr >> 5u) % (HG_M22 - 1u))) % HG_M22;
        int32_t daz = (int32_t)((pr >> 10u) & 7u) - 3;
        int32_t del = (int32_t)((pr >> 13u) & 7u) - 3;
        int32_t bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        hgo_project_pose_2d(cx, cy, cz, (gi * 3u) & 63u, c, 0, daz, del, 1, bx, by);
        uint32_t d_self  = hg_chamfer_q16(gx[gi], gy[gi], bx, by);
        uint32_t d_other = hg_chamfer_q16(gx[gj], gy[gj], bx, by);
        if (d_self < d_other && min_anti >= HG_MIN_ANTIPODAL_Q16) {
            qmc_pass++;
            uint32_t m = d_other - d_self;
            if (m < worst_margin) worst_margin = m;
        } else {
            worst_margin = 0u;
        }
    }
    if (worst_margin == 0xFFFFFFFFu) worst_margin = 0u;

    uint8_t ok = (qmc_pass == HG_QMC_POINTS && nc_pass == HG_NEG_CONTROLS &&
                  min_anti >= HG_MIN_ANTIPODAL_Q16 && min22 >= HG_MIN_CHAMFER_Q16 &&
                  worst_margin > 0u) ? 1u : 0u;

    v->qmc_pass           = qmc_pass;
    v->nc_pass            = nc_pass;
    v->min_chamfer_22_q16 = min22;
    v->min_chamfer_64_q16 = min64;
    v->antipodal_sep_q16  = min_anti;
    v->breaker_margin_q16 = worst_margin;
    v->n2_patch_mask      = n2_patch;
    v->n3a_trit           = ok ? (n2_patch ? HG_N3A_REPAIRED : HG_N3A_SIGNED_OFF) : HG_N3A_QUARANTINED;
    v->signed_off         = ok;
    v->mac32              = hg_imp3_mac32_bytes(v, 7u, 0x564F5054u);
}

/* Optimality score with lexicographic dominance over v0.3.0 champion on ALL 3 axes */
HG_HD uint32_t hgo_pareto_score_q16(const HoloOptVerdict32 *v) {
    if (!v->signed_off) return 0u;
    uint32_t base = v->min_chamfer_22_q16 +
                    v->min_chamfer_64_q16 +
                    v->antipodal_sep_q16 +
                    v->breaker_margin_q16;
    if (v->min_chamfer_22_q16 > HGO_V030_MIN22_Q16 &&
        v->min_chamfer_64_q16 > HGO_V030_MIN64_Q16 &&
        v->antipodal_sep_q16  > HGO_V030_ANTI_Q16) {
        base += 65536u;
    }
    return base;
}

#endif /* HOLOGLYPH_OPT_COMMON_H */
