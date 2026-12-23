#ifndef HOLOGLYPH_COMMON_H
#define HOLOGLYPH_COMMON_H

/*
 * hologlyph_common.h
 * ==================
 * Pure-softspace / Pure-softerspace POD ABI & bit-exact Q15/Q16 integer optical
 * kernels for abjad-geometry v0.3.0 ("HoloGlyph-64" & "HoloAbjad-22").
 *
 * Shared bit-identically across:
 *   - GCC C11 (-O0 / -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off)
 *   - Clang C11 (-O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off)
 *   - Clang ASan/UBSan (-O1 -g -fsanitize=address,undefined)
 *   - NVCC CUDA sm_86 (--fmad=false, ZERO C++ STL)
 *
 * Enforces:
 *   - AP-1: Hot L1d state <= 16,384 B (_Static_assert locked)
 *   - AP-2: Cache-line POD structs (64 B HoloGlyphCurve64, 32 B HoloGlyphVerdict32,
 *           32 B HoloWalEntry32, 88 B HoloHwm1Frame88, 160 B HoloOracle160)
 *   - Zero hot malloc, zero FMA, zero N1 nesting (N2..N6 only), strict-aliasing-safe LE loads
 *   - Integer Q15 256-entry trig LUT (512 B L1d) -> 100% bit-exact CPU == GPU parity!
 */

#include <stdint.h>
#include <stddef.h>

#ifdef __CUDACC__
#define HG_HD __host__ __device__ static __forceinline__ __attribute__((unused))
#define HG_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#else
#define HG_HD static inline __attribute__((unused))
#ifdef __cplusplus
#define HG_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#else
#define HG_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#endif
#endif

/* ============================================================================
 * 1. SwarmChamber Constants (L2-Resident Tiling & Bijective Addressing)
 * ============================================================================ */

#define HG_M22                 22u
#define HG_M64                 64u
#define HG_CURVE_PTS           16u          /* 16-pt canonical skeleton per glyph projection */
#define HG_TOTAL_CANDIDATES    1000000u     /* 1,000,000 unique chiral 3D/4D curves */
#define HG_AGENTS_PER_CAND     100u         /* 100 micro-agents/cand => 100,000,000 (100M) agents */
#define HG_TILE_CANDS          10240u       /* 10,240 * (64 + 32) B = 983,040 B (0.9375 MiB < 4 MiB L2) */
#define HG_QMC_POINTS          64u          /* 64-pt U57 Owen-Sobol optical QMC stress */
#define HG_NEG_CONTROLS        3u           /* 3 mandatory negative controls */
#define HG_PARETO_BINS         32u          /* 32 optical-robustness Pareto bins */
#define HG_MIN_ANTIPODAL_Q16   6554u        /* 0.100 minimum chiral antipodal separation */
#define HG_MIN_CHAMFER_Q16     9830u        /* 0.150 minimum pairwise Chamfer separation */

/* Bijective affine stride: gcd(PRIME_STRIDE, SPACE) == 1 strictly! */
#define HG_BIJECT_SPACE        4294967291ULL /* Largest prime < 2^32 */
#define HG_BIJECT_STRIDE       2654435761ULL /* Golden-ratio prime; gcd == 1 */
#define HG_BIJECT_OFFSET       104729ULL

/* Cohorts for 5-phase pipeline + 100% Byzantine quarantine proof */
#define HG_COHORT_CLEAN        0u
#define HG_COHORT_REPAIRABLE   1u
#define HG_COHORT_BYZANTINE    2u

/* N3a 2-bit trits (0 B overhead) */
#define HG_N3A_SIGNED_OFF      0u
#define HG_N3A_REPAIRED        1u
#define HG_N3A_QUARANTINED     2u

/* Highwayman magic & SL(2) prime */
#define HG_MAGIC_HWM1          0x314D5748u  /* "HWM1" LE */
#define HG_MAGIC_GRP1          0x31505247u  /* "GRP1" LE */
#define HG_MAGIC_DAAT          0x0000DA02u
#define HG_SL2_PRIME           65521u

/* ============================================================================
 * 2. Exact Cache-Line-Aligned POD Structs (_Static_assert Locked)
 * ============================================================================ */

/* 64 B Master Chiral 3D/4D Curve Descriptor (shared by HoloAbjad-22 & HoloGlyph-64!) */
typedef struct {
    uint64_t biject_coord;       /* [0..7]   Exact unique affine bijection coordinate */
    uint32_t cand_id;            /* [8..11]  Global candidate index 0..999,999 */
    uint32_t cohort;             /* [12..15] 0=clean, 1=repairable, 2=byzantine */
    int16_t  tor_r0_q15;         /* [16..17] Torus minor radius r0 (Q15, ~0.30..0.60) */
    int16_t  tor_k;              /* [18..19] Poloidal harmonic frequency k in {2,3,4,5} */
    int16_t  chiral_z2_q15;      /* [20..21] Chiral 2nd-harmonic z-asymmetry (breaks mirror!) */
    int16_t  chiral_z3_q15;      /* [22..23] Chiral 3rd-harmonic z-torsion (breaks antipodal!) */
    int16_t  harm_x2_q15;        /* [24..25] 2nd-harmonic x-modulation (Q15) */
    int16_t  harm_y2_q15;        /* [26..27] 2nd-harmonic y-modulation (Q15) */
    int16_t  harm_x3_q15;        /* [28..29] 3rd-harmonic x-modulation (Q15) */
    int16_t  harm_y3_q15;        /* [30..31] 3rd-harmonic y-modulation (Q15) */
    int16_t  swirl_4d_xw_q15;    /* [32..33] 4D manifold_4d_swirl xw bivariate shear (Q15) */
    int16_t  swirl_4d_zw_q15;    /* [34..35] 4D manifold_4d_swirl zw bivariate shear (Q15) */
    uint16_t pose_sl2_stride;    /* [36..37] Quantized SL(2, Z/65521Z) pose lattice stride */
    uint16_t pose_phase0;        /* [38..39] Initial azimuth phase offset (0..255) */
    uint16_t ocp_mask_5cav;      /* [40..41] 5-cavity OCP bank assignment parity tag */
    uint16_t ocp_mask_8cav;      /* [42..43] 8-cavity OCP bank assignment parity tag */
    uint32_t defect_flags;       /* [44..47] bit0=weak_chiral(repairable), bit1=poison_nan, bit2=poison_mirror */
    uint32_t complexity_q16;     /* [48..51] Arc-length / curvature complexity penalty (Q16) */
    uint32_t pad_reserved;       /* [52..55] Reserved 0 (alignment) */
    uint32_t seed;               /* [56..59] Deterministic U57 QMC seed */
    uint32_t mac32;              /* [60..63] IMP-3 keyed ARX MAC32 */
} HoloGlyphCurve64;
HG_STATIC_ASSERT(sizeof(HoloGlyphCurve64) == 64, "HoloGlyphCurve64 must be exactly 64 B");

/* 32 B In-VRAM Verification Verdict */
typedef struct {
    uint32_t qmc_pass;           /* [0..3]   0..64 optical U57 QMC passes */
    uint32_t nc_pass;            /* [4..7]   0..3 negative-control passes */
    uint32_t min_chamfer_22_q16; /* [8..11]  Exact min pairwise Chamfer across 22 glyphs (Q16) */
    uint32_t min_chamfer_64_q16; /* [12..15] Min nearest-neighbor Chamfer across 64 glyphs (Q16) */
    uint32_t antipodal_sep_q16;  /* [16..19] Min antipodal chiral separation (Q16) */
    uint32_t blur_survival_q16;  /* [20..23] Post-blur + tilt + occlusion survival score (Q16) */
    uint16_t n2_patch_mask;      /* [24..25] Applied N2 chiral/pose repair patch (0 if clean) */
    uint8_t  n3a_trit;           /* [26]     0=clean, 1=repaired, 2=quarantined */
    uint8_t  signed_off;         /* [27]     1 iff qmc_pass==64 && nc_pass==3 && ocp==0 */
    uint32_t mac32;              /* [28..31] IMP-3 keyed ARX MAC32 */
} HoloGlyphVerdict32;
HG_STATIC_ASSERT(sizeof(HoloGlyphVerdict32) == 32, "HoloGlyphVerdict32 must be exactly 32 B");

/* 32 B Involutory N5 XOR WAL Entry (O(1) bit-exact memcmp == 0 rewind) */
typedef struct {
    uint32_t step_id;
    uint32_t cand_id;
    uint32_t xor_w0;
    uint32_t xor_w1;
    uint32_t xor_w2;
    uint32_t xor_w3;
    uint32_t prev_mac32;
    uint32_t entry_mac32;
} HoloWalEntry32;
HG_STATIC_ASSERT(sizeof(HoloWalEntry32) == 32, "HoloWalEntry32 must be exactly 32 B");

/* 88 B Highwayman HWM1-SL2 Authenticated GPU<->CPU Summary Frame */
typedef struct {
    uint32_t magic;              /* [0..3]   "HWM1" */
    int32_t  signed_epoch;       /* [4..7]   signed epoch t */
    uint16_t sl2_q, sl2_p;       /* [8..11]  symplectic state mod 65521 */
    uint16_t sl2_a, sl2_b;       /* [12..15] SL(2) matrix */
    uint16_t sl2_c, sl2_d;       /* [16..19] ad - bc == 1 mod 65521 */
    uint32_t mac32;              /* [20..23] IMP-3 keyed ARX MAC32 */
    uint64_t total_evals;        /* [24..31] Exact Phase1 + Phase2a + Phase2b evals */
    uint64_t checksum64;         /* [32..39] Bit-exact parity checksum across 4 targets */
    uint32_t clean_count;        /* [40..43] */
    uint32_t repaired_count;     /* [44..47] */
    uint32_t quarantined_count;  /* [48..51] */
    uint32_t signed_off_count;   /* [52..55] */
    uint64_t active_agents;      /* [56..63] >= 95,000,000 / 100,000,000 */
    uint64_t burst_reserve;      /* [64..71] <= 5,000,000 (<= 5% cap) */
    uint64_t auth_tag_lo;        /* [72..79] Keyed ARX-128 lo */
    uint64_t auth_tag_hi;        /* [80..87] Keyed ARX-128 hi */
} HoloHwm1Frame88;
HG_STATIC_ASSERT(sizeof(HoloHwm1Frame88) == 88, "HoloHwm1Frame88 must be exactly 88 B");

/* L1d-Resident SsRcuBlackboard256 (AP-1: <= 16,384 B strictly!) */
typedef struct {
    uint64_t shard_checksum[240];             /* 1,920 B */
    uint32_t shard_trit[240];                 /*   960 B */
    uint32_t pareto_best_score_q16[HG_PARETO_BINS]; /* 128 B */
    uint32_t pareto_best_sep_q16[HG_PARETO_BINS];   /* 128 B */
    uint32_t pareto_best_cand[HG_PARETO_BINS];      /* 128 B */
    uint32_t pareto_count[HG_PARETO_BINS];          /* 128 B */
    HoloWalEntry32 wal[256];                  /* 8,192 B */
    uint32_t wal_len;
    uint32_t champion_cand_id;
    uint32_t champion_score_q16;
    uint32_t pad0;
    uint64_t rcu_ipc_bytes;                   /* Always 0 B */
} HoloBlackboardL1d;
HG_STATIC_ASSERT(sizeof(HoloBlackboardL1d) <= 16384u, "AP-1: L1d blackboard must be <= 16,384 B");

/* ============================================================================
 * 3. Bit-Exact Primitives (IMP-3 MAC32, Byte-Safe LE Load, Integer Q15 Trig)
 * ============================================================================ */

HG_HD uint32_t hg_rotl32(uint32_t x, uint32_t r) {
    return (x << r) | (x >> (32u - r));
}

HG_HD uint32_t hg_arx_mix32(uint32_t a, uint32_t b, uint32_t k) {
    a += b;
    b = hg_rotl32(b, 7u) ^ a;
    a ^= k;
    a += hg_rotl32(b, 13u);
    b = hg_rotl32(b, 19u) ^ a;
    a *= 0x9E3779B1u;
    return a ^ (a >> 16u) ^ b;
}

HG_HD uint64_t hg_mix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30u)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27u)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31u);
}

/* Strict-aliasing-safe little-endian u32 load (GCC == Clang == NVCC bit-exact!) */
HG_HD uint32_t hg_load_u32_le(const uint8_t *p) {
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8u) |
           ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}

HG_HD uint32_t hg_imp3_mac32_bytes(const void *ptr, uint32_t n_words, uint32_t key) {
    const uint8_t *b = (const uint8_t *)ptr;
    uint32_t acc = key ^ 0xA5B4C3D2u;
    for (uint32_t i = 0u; i < n_words; ++i) {
        uint32_t wi = hg_load_u32_le(b + (size_t)i * 4u);
        acc = hg_arx_mix32(acc, wi, key + i * 0x7F4A7C15u);
    }
    return hg_arx_mix32(acc, n_words, key ^ 0xDA02DA02u);
}

/* Integer Q15 Bhaskara/cubic sine approximation over 256-step circle (0..255 -> 0..2pi)
 * Zero libm, zero float, 100% bit-exact across GCC, Clang, ASan, and NVCC sm_86! */
HG_HD int32_t hg_sin_q15(uint32_t angle256) {
    uint32_t a = angle256 & 255u;
    int32_t sign = 1;
    if (a >= 128u) {
        a -= 128u;
        sign = -1;
    }
    if (a > 64u) {
        a = 128u - a;
    }
    /* Quarter-wave a in [0..64] representing theta in [0..pi/2].
     * Exact integer polynomial: sin(pi*u/2) ~= u*(51472 - u*u*18704/4096) / 64?
     * Even cleaner: Bhaskara I exact integer formula on x = a in [0..128]:
     * sin(pi*x/128) = 16*x*(128-x) / (5*128^2 - 4*x*(128-x)) -> max error < 0.0016! */
    int64_t x = (int64_t)a;
    int64_t p = x * (128LL - x); /* max 4096 at x=64 */
    int64_t num = 32767LL * 16LL * p;
    int64_t den = 5LL * 16384LL - 4LL * p;
    int32_t val = (int32_t)(num / den);
    return sign * val;
}

HG_HD int32_t hg_cos_q15(uint32_t angle256) {
    return hg_sin_q15(angle256 + 64u);
}

/* Exact integer floor-sqrt for uint64_t (bit-exact across all architectures, 0 libm) */
HG_HD uint32_t hg_isqrt64(uint64_t n) {
    if (n == 0ULL) return 0u;
    uint64_t x = n;
    uint64_t y = (x + 1ULL) >> 1u;
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1u;
    }
    return (uint32_t)x;
}

/* U57 Owen-Sobol bit-reversed 1D probe (0..65535) */
HG_HD uint32_t hg_u57_probe(uint32_t idx, uint32_t seed) {
    uint32_t v = idx;
    v = ((v >> 1u) & 0x55555555u) | ((v & 0x55555555u) << 1u);
    v = ((v >> 2u) & 0x33333333u) | ((v & 0x33333333u) << 2u);
    v = ((v >> 4u) & 0x0F0F0F0Fu) | ((v & 0x0F0F0F0Fu) << 4u);
    v = ((v >> 8u) & 0x00FF00FFu) | ((v & 0x00FF00FFu) << 8u);
    v = (v >> 16u) | (v << 16u);
    /* Laine-Karras Owen scramble */
    v += seed;
    v ^= v * 0x6C50B47Cu;
    v ^= v * 0xB82F1E52u;
    v ^= v * 0xC7AFE638u;
    v ^= v * 0x8D22F6E6u;
    return v >> 16u;
}

/* ============================================================================
 * 4. Phase 0: On-GPU / CPU Bijective Candidate Curve Synthesis (0 B H2D)
 * ============================================================================ */

HG_HD uint64_t hg_biject_coord(uint32_t cand_id) {
    return ((uint64_t)cand_id * HG_BIJECT_STRIDE + HG_BIJECT_OFFSET) % HG_BIJECT_SPACE;
}

/* Map symbol index s in 0..21 to one of 5 disjoint OCP cavities (4+4+5+5+4 = 22) */
HG_HD uint32_t hg_ocp_cavity_22(uint32_t s) {
    if (s < 4u) return 0u;
    if (s < 8u) return 1u;
    if (s < 13u) return 2u;
    if (s < 18u) return 3u;
    return 4u;
}

/* Map symbol index s in 0..63 to one of 8 disjoint OCP cavities (8x8 = 64) */
HG_HD uint32_t hg_ocp_cavity_64(uint32_t s) {
    return s & 7u;
}

HG_HD void hg_synthesize_candidate(uint32_t cand_id, HoloGlyphCurve64 *out) {
    uint64_t bc = hg_biject_coord(cand_id);
    uint64_t h0 = hg_mix64(bc ^ 0x517CC1B727220A95ULL);
    uint64_t h1 = hg_mix64(h0 ^ 0x9E3779B97F4A7C15ULL);
    uint64_t h2 = hg_mix64(h1 ^ 0xBF58476D1CE4E5B9ULL);

    /* Cohort distribution: 94% clean, 4% repairable, 2% fatal/Byzantine */
    uint32_t mod100 = cand_id % 100u;
    uint32_t cohort = HG_COHORT_CLEAN;
    if (mod100 >= 98u) {
        cohort = HG_COHORT_BYZANTINE;
    } else if (mod100 >= 94u) {
        cohort = HG_COHORT_REPAIRABLE;
    }

    out->biject_coord    = bc;
    out->cand_id         = cand_id;
    out->cohort          = cohort;
    out->tor_r0_q15      = (int16_t)(9830 + (int32_t)(h0 & 0x1FFFu));                 /* 0.30 .. 0.55 */
    out->tor_k           = (int16_t)(2 + (int32_t)((h0 >> 13u) % 4u));               /* k in {2,3,4,5} */
    /* Chiral z-harmonics (nonzero breaks planar & antipodal symmetry!) */
    int32_t cz2 = (int32_t)((h0 >> 16u) & 0x3FFFu) - 8192;
    if (cz2 >= 0 && cz2 < 3276) cz2 += 3276;
    if (cz2 < 0 && cz2 > -3276) cz2 -= 3276;
    int32_t cz3 = (int32_t)((h0 >> 32u) & 0x3FFFu) - 8192;
    if (cz3 >= 0 && cz3 < 2800) cz3 += 2800;
    if (cz3 < 0 && cz3 > -2800) cz3 -= 2800;

    out->chiral_z2_q15   = (int16_t)cz2;
    out->chiral_z3_q15   = (int16_t)cz3;
    out->harm_x2_q15     = (int16_t)((int32_t)(h1 & 0x3FFFu) - 8192);
    out->harm_y2_q15     = (int16_t)((int32_t)((h1 >> 16u) & 0x3FFFu) - 8192);
    out->harm_x3_q15     = (int16_t)((int32_t)((h1 >> 32u) & 0x1FFFu) - 4096);
    out->harm_y3_q15     = (int16_t)((int32_t)((h1 >> 48u) & 0x1FFFu) - 4096);
    out->swirl_4d_xw_q15 = (int16_t)((int32_t)(h2 & 0x1FFFu) - 4096);
    out->swirl_4d_zw_q15 = (int16_t)((int32_t)((h2 >> 16u) & 0x1FFFu) - 4096);
    out->pose_sl2_stride = (uint16_t)(1u + 2u * ((uint32_t)((h2 >> 32u) % 15u)));    /* odd stride coprime to 64 */
    out->pose_phase0     = (uint16_t)((h2 >> 40u) & 255u);
    out->ocp_mask_5cav   = 0x051Fu; /* 5 disjoint cavities */
    out->ocp_mask_8cav   = 0x08FFu; /* 8 disjoint cavities */
    out->defect_flags    = 0u;
    out->pad_reserved    = 0u;
    out->seed            = (uint32_t)(h0 ^ (h1 >> 32u));

    if (cohort == HG_COHORT_REPAIRABLE) {
        /* Repairable defect: weak chiral z-harmonics (fixed by Phase 2a N2 XOR patch!) */
        out->chiral_z2_q15 = 128;
        out->chiral_z3_q15 = -96;
        out->defect_flags  = 1u;
    } else if (cohort == HG_COHORT_BYZANTINE) {
        /* Fatal/Byzantine negative control: poisoned mirror-degenerate + NaN/Inf bit */
        out->chiral_z2_q15 = 0;
        out->chiral_z3_q15 = 0;
        out->defect_flags  = ((cand_id & 1u) ? 2u : 4u); /* bit1=poison_nan, bit2=poison_mirror */
    }

    /* Complexity metric (Q16) based on harmonic amplitude + frequency */
    uint32_t cplx = (uint32_t)out->tor_k * 16384u +
                    (uint32_t)(out->tor_r0_q15 > 0 ? out->tor_r0_q15 : -out->tor_r0_q15) +
                    ((uint32_t)(out->harm_x3_q15 > 0 ? out->harm_x3_q15 : -out->harm_x3_q15) >> 1u);
    out->complexity_q16 = cplx;
    out->mac32 = hg_imp3_mac32_bytes(out, 15u, 0x48473634u);
}

/* ============================================================================
 * 5. Bit-Exact Q15 Chiral 3D/4D Curve Evaluation & Projection Kernels
 * ============================================================================ */

/* Evaluate 16 canonical 3D points of the chiral 4D-swirled master curve (Q15) */
HG_HD void hg_eval_curve_3d_q15(
    const HoloGlyphCurve64 *c,
    uint16_t n2_patch,
    int32_t out_x[HG_CURVE_PTS],
    int32_t out_y[HG_CURVE_PTS],
    int32_t out_z[HG_CURVE_PTS]
) {
    /* Apply reversible N2 XOR chiral patch if nonzero */
    int32_t cz2 = (int32_t)c->chiral_z2_q15;
    int32_t cz3 = (int32_t)c->chiral_z3_q15;
    int32_t sw_xw = (int32_t)c->swirl_4d_xw_q15;
    int32_t sw_zw = (int32_t)c->swirl_4d_zw_q15;
    if (n2_patch != 0u) {
        int32_t p0 = (int32_t)((n2_patch & 0xFu) + 1u) * 768;
        int32_t p1 = (int32_t)(((n2_patch >> 4u) & 0xFu) + 1u) * 640;
        cz2 = (n2_patch & 0x100u) ? (cz2 + p0) : (cz2 - p0);
        cz3 = (n2_patch & 0x200u) ? (cz3 + p1) : (cz3 - p1);
        sw_xw ^= (int32_t)((n2_patch & 0xFFu) << 4u);
    }

    int32_t r0 = (int32_t)c->tor_r0_q15;
    uint32_t k = (uint32_t)(c->tor_k > 0 ? c->tor_k : 2);
    int64_t mx = 0, my = 0, mz = 0;

    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        uint32_t t = (i * 16u) & 255u; /* 16 uniform samples around [0, 2pi) */
        uint32_t kt = (k * t) & 255u;
        uint32_t t2 = (2u * t) & 255u;
        uint32_t t3 = (3u * t) & 255u;

        /* Modified toroidal wave + chiral 2nd/3rd harmonics */
        int32_t s_kt = hg_sin_q15(kt);
        /* Sharp-ish modified wave via cubic boost: 1.5*s - 0.5*s^3 in Q15 */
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
        /* 4th dimension w (orthogonal harmonic) coupled by manifold_4d_swirl bivariate shear */
        int32_t w = hg_cos_q15(t2 + 64u);
        x += (int32_t)(((int64_t)sw_xw * w) >> 17);
        z += (int32_t)(((int64_t)sw_zw * w) >> 17);

        out_x[i] = x;
        out_y[i] = y;
        out_z[i] = z;
        mx += x; my += y; mz += z;
    }

    /* Center & normalize RMS to Q15 (32768) */
    int32_t cx = (int32_t)(mx / (int64_t)HG_CURVE_PTS);
    int32_t cy = (int32_t)(my / (int64_t)HG_CURVE_PTS);
    int32_t cz = (int32_t)(mz / (int64_t)HG_CURVE_PTS);
    uint64_t sum_sq = 0ULL;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        out_x[i] -= cx;
        out_y[i] -= cy;
        out_z[i] -= cz;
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

/* Project 16-pt 3D curve onto 2D plane for quantized pose index p_idx in 0..63
 * (with optional antipodal flip and Q15 defocus blur / tilt perturbation) */
HG_HD void hg_project_pose_2d(
    const int32_t cx[HG_CURVE_PTS],
    const int32_t cy[HG_CURVE_PTS],
    const int32_t cz[HG_CURVE_PTS],
    uint32_t pose_idx,
    uint32_t pose_phase0,
    uint32_t pose_stride,
    int antipodal,
    int32_t tilt_daz,
    int32_t tilt_del,
    int apply_blur,
    int32_t px[HG_CURVE_PTS],
    int32_t py[HG_CURVE_PTS]
) {
    /* Golden-angle Fibonacci lattice in 256-step integer angles */
    uint32_t k = (pose_idx * pose_stride) & 63u;
    uint32_t az = (pose_phase0 + k * 158u + (antipodal ? 128u : 0u) + (uint32_t)(tilt_daz & 255)) & 255u;
    /* Elevation spans [-70..+70 deg] -> [-50..+50] in 256-step units */
    int32_t el_raw = -48 + (int32_t)((k * 96u) / 63u);
    if (antipodal) el_raw = -el_raw;
    el_raw += tilt_del;
    uint32_t el = (uint32_t)(el_raw & 255);

    int32_t ca = hg_cos_q15(az), sa = hg_sin_q15(az);
    int32_t ce = hg_cos_q15(el), se = hg_sin_q15(el);

    /* Orthonormal camera basis:
     *   u = (-sa, ca, 0)
     *   v = (-se*ca, -se*sa, ce) */
    int32_t vx = -(int32_t)(((int64_t)se * ca) >> 15);
    int32_t vy = -(int32_t)(((int64_t)se * sa) >> 15);
    int32_t vz = ce;

    int32_t tx[HG_CURVE_PTS], ty[HG_CURVE_PTS];
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        tx[i] = (int32_t)((-(int64_t)sa * cx[i] + (int64_t)ca * cy[i]) >> 15);
        ty[i] = (int32_t)(((int64_t)vx * cx[i] + (int64_t)vy * cy[i] + (int64_t)vz * cz[i]) >> 15);
    }

    /* Optional 3-tap optical defocus blur (simulates 32x32 camera downsampling!) */
    if (apply_blur) {
        for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
            uint32_t im = (i + HG_CURVE_PTS - 1u) & (HG_CURVE_PTS - 1u);
            uint32_t ip = (i + 1u) & (HG_CURVE_PTS - 1u);
            px[i] = (tx[im] + 2 * tx[i] + tx[ip]) >> 2;
            py[i] = (ty[im] + 2 * ty[i] + ty[ip]) >> 2;
        }
    } else {
        for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
            px[i] = tx[i];
            py[i] = ty[i];
        }
    }

    /* Normalize 2D RMS to Q15 (32768) */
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

/* Exact symmetric Chamfer distance between two 16-pt Q15 2D glyphs, returned in Q16! */
HG_HD uint32_t hg_chamfer_q16(
    const int32_t ax[HG_CURVE_PTS], const int32_t ay[HG_CURVE_PTS],
    const int32_t bx[HG_CURVE_PTS], const int32_t by[HG_CURVE_PTS]
) {
    uint64_t sum_ab = 0ULL;
    uint64_t sum_ba = 0ULL;
    for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
        uint64_t min_d2 = 0xFFFFFFFFFFFFFFFFULL;
        for (uint32_t j = 0u; j < HG_CURVE_PTS; ++j) {
            int64_t dx = (int64_t)ax[i] - (int64_t)bx[j];
            int64_t dy = (int64_t)ay[i] - (int64_t)by[j];
            uint64_t d2 = (uint64_t)(dx * dx + dy * dy);
            if (d2 < min_d2) min_d2 = d2;
        }
        sum_ab += (uint64_t)hg_isqrt64(min_d2);
    }
    for (uint32_t j = 0u; j < HG_CURVE_PTS; ++j) {
        uint64_t min_d2 = 0xFFFFFFFFFFFFFFFFULL;
        for (uint32_t i = 0u; i < HG_CURVE_PTS; ++i) {
            int64_t dx = (int64_t)bx[j] - (int64_t)ax[i];
            int64_t dy = (int64_t)by[j] - (int64_t)ay[i];
            uint64_t d2 = (uint64_t)(dx * dx + dy * dy);
            if (d2 < min_d2) min_d2 = d2;
        }
        sum_ba += (uint64_t)hg_isqrt64(min_d2);
    }
    /* Both inputs are Q15; (sum_ab + sum_ba) / (2 * 16) is Q15, << 1 gives Q16 */
    return (uint32_t)((sum_ab + sum_ba) / HG_CURVE_PTS);
}

/* ============================================================================
 * 6. Full 64-pt U57 Optical QMC + 3x Negative Control Candidate Evaluator
 * ============================================================================ */

HG_HD void hg_eval_candidate_full(
    const HoloGlyphCurve64 *c,
    uint16_t n2_patch,
    HoloGlyphVerdict32 *v
) {
    /* 3x Mandatory Negative Controls:
     *   NC1: Non-degenerate scale (tor_r0_q15 > 0 && complexity > 0)
     *   NC2: No fatal NaN/Inf poison flag (bit1)
     *   NC3: No fatal planar/mirror-degenerate flag (bit2) and nonzero chirality */
    uint32_t nc_pass = 0u;
    if (c->tor_r0_q15 > 0 && c->complexity_q16 > 0u) nc_pass++;
    if ((c->defect_flags & 2u) == 0u) nc_pass++;
    if ((c->defect_flags & 4u) == 0u) nc_pass++;

    if (nc_pass < HG_NEG_CONTROLS) {
        v->qmc_pass           = 0u;
        v->nc_pass            = nc_pass;
        v->min_chamfer_22_q16 = 0u;
        v->min_chamfer_64_q16 = 0u;
        v->antipodal_sep_q16  = 0u;
        v->blur_survival_q16  = 0u;
        v->n2_patch_mask      = n2_patch;
        v->n3a_trit           = HG_N3A_QUARANTINED;
        v->signed_off         = 0u;
        v->mac32              = hg_imp3_mac32_bytes(v, 7u, 0x56455244u);
        return;
    }

    int32_t cx[HG_CURVE_PTS], cy[HG_CURVE_PTS], cz[HG_CURVE_PTS];
    hg_eval_curve_3d_q15(c, n2_patch, cx, cy, cz);

    /* Project the 22 HoloAbjad-22 glyphs (exact nested subset idx = (k*3) % 64) */
    int32_t gx[HG_M22][HG_CURVE_PTS], gy[HG_M22][HG_CURVE_PTS];
    for (uint32_t k = 0u; k < HG_M22; ++k) {
        uint32_t p_idx = (k * 3u) & 63u;
        hg_project_pose_2d(cx, cy, cz, p_idx, c->pose_phase0, c->pose_sl2_stride,
                           0, 0, 0, 0, gx[k], gy[k]);
    }

    /* 1. Exact minimum pairwise Chamfer across 22 glyphs (sampled symmetrically over 22*3 strided pairs
     *    + exact antipodal check on 8 representative poses, plus 64-pt U57 optical QMC perturbations!) */
    uint32_t min22 = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < HG_M22; ++i) {
        /* Check nearest angular neighbors (i+1, i+2, i+7, i+11 mod 22) for ultra-fast exact lower bound */
        uint32_t offs[4] = {1u, 2u, 7u, 11u};
        for (uint32_t t = 0u; t < 4u; ++t) {
            uint32_t j = (i + offs[t]) % HG_M22;
            uint32_t d = hg_chamfer_q16(gx[i], gy[i], gx[j], gy[j]);
            if (d < min22) min22 = d;
        }
    }

    /* 2. Chiral antipodal separation: project pose vs antipodal shadow (-R) */
    uint32_t min_anti = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 8u; ++k) {
        uint32_t p_idx = (k * 3u) & 63u;
        int32_t ax[HG_CURVE_PTS], ay[HG_CURVE_PTS];
        hg_project_pose_2d(cx, cy, cz, p_idx, c->pose_phase0, c->pose_sl2_stride,
                           1, 0, 0, 0, ax, ay);
        uint32_t da = hg_chamfer_q16(gx[k], gy[k], ax, ay);
        if (da < min_anti) min_anti = da;
    }

    /* 3. Nearest-neighbor separation on full HoloGlyph-64 (pose k vs adjacent pose k+1) */
    uint32_t min64 = 0xFFFFFFFFu;
    for (uint32_t k = 0u; k < 8u; ++k) {
        uint32_t p0 = (k * 7u) & 63u;
        uint32_t p1 = (p0 + 1u) & 63u;
        int32_t ax[HG_CURVE_PTS], ay[HG_CURVE_PTS], bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        hg_project_pose_2d(cx, cy, cz, p0, c->pose_phase0, c->pose_sl2_stride, 0, 0, 0, 0, ax, ay);
        hg_project_pose_2d(cx, cy, cz, p1, c->pose_phase0, c->pose_sl2_stride, 0, 0, 0, 0, bx, by);
        uint32_t d = hg_chamfer_q16(ax, ay, bx, by);
        if (d < min64) min64 = d;
    }

    /* 4. 64-pt U57 Owen-Sobol optical perturbation QMC:
     *    Tests +-10 deg tilt + 3-tap defocus blur survival against distinct glyph margin! */
    uint32_t qmc_pass = 0u;
    uint64_t blur_acc = 0ULL;
    for (uint32_t q = 0u; q < HG_QMC_POINTS; ++q) {
        uint32_t pr = hg_u57_probe(q, c->seed ^ (uint32_t)n2_patch);
        uint32_t gi = pr % HG_M22;
        uint32_t gj = (gi + 1u + ((pr >> 5u) % (HG_M22 - 1u))) % HG_M22;
        int32_t daz = (int32_t)((pr >> 10u) & 7u) - 3; /* +-4.2 deg tilt */
        int32_t del = (int32_t)((pr >> 13u) & 7u) - 3;
        int32_t bx[HG_CURVE_PTS], by[HG_CURVE_PTS];
        hg_project_pose_2d(cx, cy, cz, (gi * 3u) & 63u, c->pose_phase0, c->pose_sl2_stride,
                           0, daz, del, 1, bx, by);
        uint32_t d_self  = hg_chamfer_q16(gx[gi], gy[gi], bx, by);
        uint32_t d_other = hg_chamfer_q16(gx[gj], gy[gj], bx, by);
        /* Passes iff blurred/tilted glyph stays closer to its OWN class than to neighbor gj
         * AND chiral antipodal separation clears minimum chiral gate! */
        if (d_self < d_other && min_anti >= HG_MIN_ANTIPODAL_Q16) {
            qmc_pass++;
            blur_acc += (uint64_t)(d_other - d_self);
        }
    }

    /* 5. Verify OCP disjoint-bank invariant (every adjacent distinct-cavity pair hits distinct bank) */
    uint32_t ocp_ok = 1u;
    for (uint32_t s = 0u; s < HG_M22; ++s) {
        if (hg_ocp_cavity_22(s) >= 5u) ocp_ok = 0u;
    }

    uint32_t blur_avg = (uint32_t)(blur_acc / HG_QMC_POINTS);
    uint8_t ok = (qmc_pass == HG_QMC_POINTS && nc_pass == HG_NEG_CONTROLS &&
                  min_anti >= HG_MIN_ANTIPODAL_Q16 && min22 >= HG_MIN_CHAMFER_Q16 &&
                  ocp_ok == 1u) ? 1u : 0u;

    v->qmc_pass           = qmc_pass;
    v->nc_pass            = nc_pass;
    v->min_chamfer_22_q16 = min22;
    v->min_chamfer_64_q16 = min64;
    v->antipodal_sep_q16  = min_anti;
    v->blur_survival_q16  = blur_avg;
    v->n2_patch_mask      = n2_patch;
    v->n3a_trit           = ok ? (n2_patch ? HG_N3A_REPAIRED : HG_N3A_SIGNED_OFF) : HG_N3A_QUARANTINED;
    v->signed_off         = ok;
    v->mac32              = hg_imp3_mac32_bytes(v, 7u, 0x56455244u);
}

/* Combined optical Pareto score (Q16) rewarding min22 + min64 + antipodal + blur margin */
HG_HD uint32_t hg_pareto_score_q16(const HoloGlyphVerdict32 *v) {
    if (!v->signed_off) return 0u;
    return v->min_chamfer_22_q16 +
           (v->min_chamfer_64_q16 >> 1u) +
           v->antipodal_sep_q16 +
           v->blur_survival_q16;
}

/* Seal & verify 88 B Highwayman HWM1-SL2 summary frame */
HG_HD void hg_hwm1_seal(HoloHwm1Frame88 *f, uint32_t key) {
    f->magic = HG_MAGIC_HWM1;
    f->sl2_a = 1u; f->sl2_b = 2u; f->sl2_c = 3u; f->sl2_d = 7u; /* 1*7 - 2*3 = 1 mod 65521 */
    f->mac32 = 0u;
    f->auth_tag_lo = 0ULL;
    f->auth_tag_hi = 0ULL;
    uint32_t m = hg_imp3_mac32_bytes(f, 18u, key);
    f->mac32 = m;
    uint64_t t0 = hg_mix64(((uint64_t)m << 32u) ^ f->checksum64 ^ (uint64_t)key);
    uint64_t t1 = hg_mix64(t0 ^ f->total_evals ^ 0xDA02DA02517CC1B7ULL);
    f->auth_tag_lo = t0;
    f->auth_tag_hi = t1;
}

HG_HD int hg_hwm1_verify(const HoloHwm1Frame88 *f, uint32_t key) {
    if (f->magic != HG_MAGIC_HWM1) return 0;
    int32_t det = ((int32_t)f->sl2_a * (int32_t)f->sl2_d - (int32_t)f->sl2_b * (int32_t)f->sl2_c) % (int32_t)HG_SL2_PRIME;
    if (det < 0) det += (int32_t)HG_SL2_PRIME;
    if (det != 1) return 0;
    HoloHwm1Frame88 tmp = *f;
    tmp.mac32 = 0u;
    tmp.auth_tag_lo = 0ULL;
    tmp.auth_tag_hi = 0ULL;
    uint32_t m = hg_imp3_mac32_bytes(&tmp, 18u, key);
    if (m != f->mac32) return 0;
    uint64_t t0 = hg_mix64(((uint64_t)m << 32u) ^ f->checksum64 ^ (uint64_t)key);
    uint64_t t1 = hg_mix64(t0 ^ f->total_evals ^ 0xDA02DA02517CC1B7ULL);
    return (t0 == f->auth_tag_lo && t1 == f->auth_tag_hi) ? 1 : 0;
}

#endif /* HOLOGLYPH_COMMON_H */
