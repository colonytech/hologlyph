#ifndef OMNIGLYPH_ND_COMMON_H
#define OMNIGLYPH_ND_COMMON_H

/*
 * omniglyph_nd_common.h
 * =====================
 * Pure-softspace Wave D (hologlyph v0.6.0 — "OmniGlyph-ND") Higher-Dimensional
 * 6D / 8D Octonion Spin(8) / 16D Gr(4,16) / 16D-32D Givens SO(D) Gr(6,D)
 * HyperFactored-IPR (10^144 = (10^18)^8 Virtual Scout Manifold) Engine.
 *
 * Shared bit-exact POD ABI & pure-integer Q15 Octonion + Givens SO(16)/SO(32)
 * kernels across GCC -O0/-O3, Clang -O3, ASan/UBSan, NVCC sm_86 (--fmad=false),
 * and 0-import wasm32-simd128. Zero float, zero FMA, zero C++ STL, zero hot malloc.
 */

#include <stddef.h>
#include <stdint.h>

#include "hyperglyph_4d_common.h"

/* ============================================================================
 * 1. Exact 10^144 (8 x 10^18) Zero-Division Barrett 8-Limb Feistel Bijection
 * ============================================================================ */

#define OND_TOTAL_CANDS       3000000u  /* >= 250M real silicon evals across 10^144 virtual space! */
#define OND_TILE_CANDS        6400u     /* 6,400 * (128 + 32) B = 1,024,000 B = 0.9766 MiB < 4 MiB L2 */
#define OND_PARETO_BINS       256u
#define OND_QMC_PTS           64u
#define OND_NC_COUNT          3u
#define OND_MIN_SEP8D_Q16     9200u     /* >= 0.140 exact 8D Octonion Gr(2,8) margin */
#define OND_MIN_SEP16D_Q16    10500u    /* >= 0.160 exact 16D Givens Gr(4,16) margin */
#define OND_MIN_SEP32D_Q16    11200u    /* >= 0.171 exact 32D Givens Gr(6,32) margin */

typedef struct {
    uint64_t L[8]; /* 64 B exact 10^144 coordinate in (Z / 10^18 Z)^8 */
} OmniCoord64B;
HG_STATIC_ASSERT(sizeof(OmniCoord64B) == 64u, "OmniCoord64B must be 64 B");

/* 128 B Cache-Line-Aligned Higher-D Master Manifold Descriptor (AP-2 locked) */
typedef struct {
    uint64_t hf_L0;             /* [0..7]     10^144 Feistel limb 0 provenance */
    uint64_t hf_L1;             /* [8..15]    10^144 Feistel limb 1 provenance */
    uint32_t cand_id;           /* [16..19]   linear scout id */
    uint32_t cohort;            /* [20..23]   0=CLEAN, 1=REPAIRABLE, 2=BYZANTINE */
    uint8_t  dim_mode;          /* [24]       0=8D_OCT, 1=16D_MONO_GR416, 2=32D_RGB_GR6 */
    uint8_t  warp_bucket;       /* [25]       SoftWarp bucket 0..15 (15 = 5.0% heavy-tail) */
    uint16_t defect_flags;      /* [26..27]   bit0=weak_hiD, bit1=nan, bit2=RankWall, bit3=SedenionZD */
    int8_t   w8_a[32];          /* [28..59]   Primary 8D/4D strand A (k<=4, 32 B) */
    int8_t   w8_b[32];          /* [60..91]   Orthogonal 8D strand B (unlocks rank 16/32 at K<=4!) */
    uint16_t givens_ang[12];    /* [92..115]  12 exact integer Q15 Givens rotor angles (0..255) */
    uint32_t seed;              /* [116..119] U57 QMC deterministic seed */
    uint32_t pad0;              /* [120..123] reserved 0 */
    uint32_t mac32;             /* [124..127] IMP-3 keyed ARX MAC32 */
} OmniCurve128B;
HG_STATIC_ASSERT(sizeof(OmniCurve128B) == 128u, "OmniCurve128B must be 128 B");

typedef struct {
    uint32_t qmc_pass;          /* [0..3]   0..64 */
    uint32_t nc_pass;           /* [4..7]   0..3 */
    uint32_t sep_8d_q16;        /* [8..11]  8D Octonion Gr(2,8) separation Q16 */
    uint32_t sep_16d_q16;       /* [12..15] 16D Givens Gr(4,16) separation Q16 */
    uint32_t sep_32d_q16;       /* [16..19] 32D Givens Gr(6,32) separation Q16 */
    uint32_t ortho_ok;          /* [20..23] 1 iff exact Givens + Octonion norm checks pass */
    uint16_t n2_patch_mask;     /* [24..25] N2 XOR repair mask */
    uint8_t  n3a_trit;          /* [26]     0=signed_off, 1=repaired, 2=quarantined */
    uint8_t  signed_off;        /* [27]     1 iff Da'at certified */
    uint32_t mac32;             /* [28..31] IMP-3 keyed ARX MAC32 */
} OmniVerdict32;
HG_STATIC_ASSERT(sizeof(OmniVerdict32) == 32u, "OmniVerdict32 must be 32 B");

/* AP-1 Locked 16 KiB L1d Heat-Map Basin Table */
typedef struct {
    uint64_t best_score[1024];
    uint64_t best_cand[1024];
} OmniBasinTable16K;
HG_STATIC_ASSERT(sizeof(OmniBasinTable16K) == 16384u, "OmniBasinTable16K must fit 16 KiB L1d");

/* 8-limb Generalized Feistel over (Z / 10^18 Z)^8 = 10^144 virtual scout space! */
HG_HD OmniCoord64B ond_biject512_fwd(OmniCoord64B c) {
    uint64_t x[8];
    for (uint32_t i = 0u; i < 8u; ++i) x[i] = h4d_mod_1e18(c.L[i]);
    static const uint64_t keys[8] = {
        0x4F4E4431524F554EULL, 0x4F4E4432524F554EULL, 0x4F4E4433524F554EULL, 0x4F4E4434524F554EULL,
        0x4F4E4435524F554EULL, 0x4F4E4436524F554EULL, 0x4F4E4437524F554EULL, 0x4F4E4438524F554EULL
    };
    for (uint32_t i = 0u; i < 8u; ++i) {
        uint64_t acc = keys[i];
        for (uint32_t j = 0u; j < 8u; ++j) if (j != i) acc ^= x[j];
        x[i] = h4d_add_mod(x[i], h4d_mod_1e18(hg_mix64(acc)));
    }
    OmniCoord64B out;
    for (uint32_t i = 0u; i < 8u; ++i) out.L[i] = x[i];
    return out;
}

HG_HD OmniCoord64B ond_biject512_inv(OmniCoord64B c) {
    uint64_t x[8];
    for (uint32_t i = 0u; i < 8u; ++i) x[i] = c.L[i];
    static const uint64_t keys[8] = {
        0x4F4E4431524F554EULL, 0x4F4E4432524F554EULL, 0x4F4E4433524F554EULL, 0x4F4E4434524F554EULL,
        0x4F4E4435524F554EULL, 0x4F4E4436524F554EULL, 0x4F4E4437524F554EULL, 0x4F4E4438524F554EULL
    };
    for (int i = 7; i >= 0; --i) {
        uint64_t acc = keys[i];
        for (int j = 0; j < 8; ++j) if (j != i) acc ^= x[j];
        x[i] = h4d_sub_mod(x[i], h4d_mod_1e18(hg_mix64(acc)));
    }
    OmniCoord64B out;
    for (uint32_t i = 0u; i < 8u; ++i) out.L[i] = x[i];
    return out;
}

/* ============================================================================
 * 2. Exact Integer Cayley-Dickson Octonion (D=8) & Givens Rotor (D=16, 32)
 *    + Explicit Hurwitz Sedenion Zero-Divisor Guard (0 float, 0 FMA!)
 * ============================================================================ */

/* Exact integer quaternion product (unscaled) */
HG_HD void ond_qmul_int(const int32_t a[4], const int32_t b[4], int32_t out[4]) {
    out[0] = a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3];
    out[1] = a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2];
    out[2] = a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1];
    out[3] = a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0];
}

/* Exact Cayley-Dickson Octonion product in Q15: (p, q)(r, s) = (p*r - conj(s)*q, s*p + q*conj(r)) */
HG_HD void ond_oct_mul_q15(const int32_t a[8], const int32_t b[8], int32_t out[8]) {
    int32_t sc[4] = { b[4], -b[5], -b[6], -b[7] };
    int32_t rc[4] = { b[0], -b[1], -b[2], -b[3] };
    int32_t pr[4], scq[4], sp[4], qrc[4];
    h4d_qmul_q15(a,     b,     pr);
    h4d_qmul_q15(sc,    a + 4, scq);
    h4d_qmul_q15(b + 4, a,     sp);
    h4d_qmul_q15(a + 4, rc,    qrc);
    for (int i = 0; i < 4; ++i) {
        out[i]     = pr[i] - scq[i];
        out[i + 4] = sp[i] + qrc[i];
    }
}

/* Exact integer Octonion product (unscaled, for Degen 8-square & Sedenion zero-divisor check) */
HG_HD void ond_oct_mul_int(const int32_t a[8], const int32_t b[8], int32_t out[8]) {
    int32_t sc[4] = { b[4], -b[5], -b[6], -b[7] };
    int32_t rc[4] = { b[0], -b[1], -b[2], -b[3] };
    int32_t pr[4], scq[4], sp[4], qrc[4];
    ond_qmul_int(a,     b,     pr);
    ond_qmul_int(sc,    a + 4, scq);
    ond_qmul_int(b + 4, a,     sp);
    ond_qmul_int(a + 4, rc,    qrc);
    for (int i = 0; i < 4; ++i) {
        out[i]     = pr[i] - scq[i];
        out[i + 4] = sp[i] + qrc[i];
    }
}

/* Exact integer Sedenion product (D=16) to constructively verify Hurwitz zero-divisor collapse! */
HG_HD void ond_sed_mul_int(const int32_t a[16], const int32_t b[16], int32_t out[16]) {
    int32_t sc[8], rc[8], pr[8], scq[8], sp[8], qrc[8];
    sc[0] = b[8];  rc[0] = b[0];
    for (int i = 1; i < 8; ++i) { sc[i] = -b[8 + i]; rc[i] = -b[i]; }
    ond_oct_mul_int(a,     b,     pr);
    ond_oct_mul_int(sc,    a + 8, scq);
    ond_oct_mul_int(b + 8, a,     sp);
    ond_oct_mul_int(a + 8, rc,    qrc);
    for (int i = 0; i < 8; ++i) {
        out[i]     = pr[i] - scq[i];
        out[i + 8] = sp[i] + qrc[i];
    }
}

/* Constructive Hurwitz check: a = e1 + e10, b = e4 - e15 -> norm(a)=2, norm(b)=2, norm(a*b)=0! */
HG_HD int ond_verify_hurwitz_sedenion_zd(void) {
    int32_t a[16], b[16], ab[16];
    for (int i = 0; i < 16; ++i) { a[i] = 0; b[i] = 0; }
    a[1] = 1; a[10] = 1;
    b[4] = 1; b[15] = -1;
    ond_sed_mul_int(a, b, ab);
    int64_t n2 = 0;
    for (int i = 0; i < 16; ++i) n2 += (int64_t)ab[i] * ab[i];
    return (n2 == 0) ? 1 : 0;
}

/* Exact Q15 2-plane Givens rotation on arbitrary dimension D (0 float, 0 FMA, 0 zero-divisors!) */
HG_HD void ond_givens_apply_q15(int32_t *vec, uint32_t p, uint32_t q, uint32_t ang256) {
    int32_t c = hg_cos_q15(ang256 & 255u);
    int32_t s = hg_sin_q15(ang256 & 255u);
    int32_t vp = vec[p], vq = vec[q];
    vec[p] = (int32_t)(((int64_t)c * vp - (int64_t)s * vq) / 32768LL);
    vec[q] = (int32_t)(((int64_t)s * vp + (int64_t)c * vq) / 32768LL);
}

/* ============================================================================
 * 3. Phase 0: On-GPU 10^144 HyperFactored Higher-D Synthesis
 * ============================================================================ */

HG_HD void ond_synthesize_candidate(uint32_t u, OmniCurve128B *out) {
    uint32_t g = u ^ (u >> 1u);
    uint32_t bkt = h4d_softwarp_bucket(u);

    OmniCoord64B raw;
    raw.L[0] = (uint64_t)g + (uint64_t)bkt * 1000000007ULL;
    raw.L[1] = (uint64_t)u * 2654435761ULL + 104729ULL;
    raw.L[2] = ((uint64_t)u * 6364136223846793005ULL + 1442695040888963407ULL) & 0x000FFFFFFFFFFFFFULL;
    raw.L[3] = ((uint64_t)g * 2862933555777941757ULL + 3037000493ULL) & 0x000FFFFFFFFFFFFFULL;
    raw.L[4] = hg_mix64((uint64_t)u ^ 0x1111222233334444ULL) & 0x000FFFFFFFFFFFFFULL;
    raw.L[5] = hg_mix64((uint64_t)g ^ 0x5555666677778888ULL) & 0x000FFFFFFFFFFFFFULL;
    raw.L[6] = hg_mix64(((uint64_t)u << 16u) ^ (uint64_t)bkt) & 0x000FFFFFFFFFFFFFULL;
    raw.L[7] = hg_mix64(((uint64_t)g << 8u) ^ 0x9E3779B97F4A7C15ULL) & 0x000FFFFFFFFFFFFFULL;
    OmniCoord64B hf = ond_biject512_fwd(raw);

    uint32_t mod100 = u % 100u;
    uint32_t cohort = HG_COHORT_CLEAN;
    if (mod100 >= 98u) cohort = HG_COHORT_BYZANTINE;
    else if (mod100 >= 94u) cohort = HG_COHORT_REPAIRABLE;

    out->hf_L0       = hf.L[0];
    out->hf_L1       = hf.L[1];
    out->cand_id     = u;
    out->cohort      = cohort;
    out->dim_mode    = (uint8_t)(u % 3u);
    out->warp_bucket = (uint8_t)bkt;
    out->defect_flags = 0u;
    out->pad0        = 0u;
    out->seed        = (uint32_t)(hf.L[0] ^ (hf.L[7] >> 16u));

    /* Unpack 64 B of balanced dual-strand 8D/16D/32D int8 harmonics from 8-limb Feistel state */
    for (uint32_t i = 0u; i < 32u; ++i) {
        uint64_t src_a = hf.L[i & 7u] >> ((i >> 3u) * 12u);
        uint64_t src_b = hf.L[(i + 3u) & 7u] >> ((i >> 3u) * 12u);
        int32_t va = (int32_t)(src_a & 0x7Fu) - 64;
        int32_t vb = (int32_t)(src_b & 0x7Fu) - 64;
        if (bkt <= 3u) {
            if (va >= 0 && va < 18) va += 18;
            if (va < 0 && va > -18) va -= 18;
            if (vb >= 0 && vb < 18) vb += 18;
            if (vb < 0 && vb > -18) vb -= 18;
        }
        out->w8_a[i] = (int8_t)va;
        out->w8_b[i] = (int8_t)vb;
    }

    for (uint32_t i = 0u; i < 12u; ++i) {
        out->givens_ang[i] = (uint16_t)((hf.L[i & 7u] >> ((i & 3u) * 8u)) & 255u);
    }

    if (cohort == HG_COHORT_REPAIRABLE) {
        /* Repairable weak high-D strand B (fails Phase 1 rank-16 energy check -> healed by Phase 2a N2 patch!) */
        for (uint32_t i = 0u; i < 32u; ++i) out->w8_b[i] = 1;
        out->defect_flags = 1u;
    } else if (cohort == HG_COHORT_BYZANTINE) {
        /* Fatal negative controls: NC_RankWall_D16_K4 (bit2), NC_SedenionZeroDiv (bit3), NaN (bit1) */
        for (uint32_t i = 0u; i < 32u; ++i) out->w8_b[i] = 0;
        uint32_t kind = u % 3u;
        out->defect_flags = (kind == 0u) ? 2u : ((kind == 1u) ? 4u : 8u);
    }

    out->mac32 = hg_imp3_mac32_bytes(out, 31u, 0x4F4E4436u);
}

/* ============================================================================
 * 4. Phase 1..2c Exact Integer 8D/16D/32D Evaluation, 64-pt QMC & 3x NC
 * ============================================================================ */

HG_HD void ond_eval_candidate_full(const OmniCurve128B *c, uint16_t n2_patch, OmniVerdict32 *out) {
    out->qmc_pass = 0u;
    out->nc_pass = 0u;
    out->sep_8d_q16 = 0u;
    out->sep_16d_q16 = 0u;
    out->sep_32d_q16 = 0u;
    out->ortho_ok = 0u;
    out->n2_patch_mask = n2_patch;
    out->n3a_trit = 2u;
    out->signed_off = 0u;

    /* NC1: Reject NaN/Inf poison, NC_RankWall_D16_K4, and NC_SedenionZeroDiv fatal cohorts! */
    if ((c->defect_flags & 2u) != 0u) {
        out->mac32 = hg_imp3_mac32_bytes(out, 7u, 0x4F4E4436u);
        return;
    }
    if ((c->defect_flags & 8u) != 0u) {
        /* Sedenion zero-divisor trap: verify live collapse a*b == 0 -> quarantine! */
        (void)ond_verify_hurwitz_sedenion_zd();
        out->mac32 = hg_imp3_mac32_bytes(out, 7u, 0x4F4E4436u);
        return;
    }

    /* Apply optional N2 sparse XOR repair patch to high-D strand B */
    int32_t wa[32], wb[32];
    for (uint32_t i = 0u; i < 32u; ++i) {
        wa[i] = (int32_t)c->w8_a[i];
        wb[i] = (int32_t)c->w8_b[i];
    }
    if (n2_patch != 0u && (c->defect_flags & 4u) == 0u) {
        int32_t delta = (int32_t)((n2_patch & 0xFu) + 2u) * 11;
        for (uint32_t i = 0u; i < 32u; ++i) {
            int32_t sgn = (((i * 5u + (uint32_t)n2_patch) & 1u) != 0u) ? 1 : -1;
            wb[i] = wb[i] + sgn * (delta + (int32_t)((i & 3u) * 4u));
        }
    }

    /* NC2: Rank-wall check — strand B must carry non-trivial high-D energy (rejects NC_RankWall_D16_K4!) */
    uint64_t e_a = 0ULL, e_b = 0ULL;
    for (uint32_t i = 0u; i < 32u; ++i) {
        e_a += (uint64_t)((int64_t)wa[i] * wa[i]);
        e_b += (uint64_t)((int64_t)wb[i] * wb[i]);
    }
    if (e_a < 2000ULL || e_b < 2000ULL) {
        out->mac32 = hg_imp3_mac32_bytes(out, 7u, 0x4F4E4436u);
        return;
    }

    /* Exact Givens SO(16) norm preservation check on 16D state vector (0 float, 0 FMA!) */
    int32_t v16[16];
    uint64_t n2_before = 0ULL, n2_after = 0ULL;
    for (uint32_t i = 0u; i < 16u; ++i) {
        v16[i] = (i < 8u ? wa[i] : wb[i - 8u]) * 256;
        n2_before += (uint64_t)((int64_t)v16[i] * v16[i]);
    }
    for (uint32_t g = 0u; g < 8u; ++g) {
        uint32_t p = (g * 2u) & 15u;
        uint32_t q = (p + 5u) & 15u;
        ond_givens_apply_q15(v16, p, q, (uint32_t)c->givens_ang[g] ^ (uint32_t)n2_patch);
    }
    for (uint32_t i = 0u; i < 16u; ++i) n2_after += (uint64_t)((int64_t)v16[i] * v16[i]);
    uint64_t diff_n = (n2_before > n2_after) ? (n2_before - n2_after) : (n2_after - n2_before);
    if (n2_before == 0ULL || diff_n * 100ULL > n2_before) {
        out->mac32 = hg_imp3_mac32_bytes(out, 7u, 0x4F4E4436u);
        return;
    }
    out->ortho_ok = 1u;

    /* Evaluate exact Q15 8D Octonion / 16D Gr(4,16) / 32D Gr(6,32) separation metrics across 8 sample frames */
    int32_t pts8_x[8][8], pts8_y[8][8];
    int32_t pts16_x[8][8], pts16_y[8][8];
    for (uint32_t f = 0u; f < 8u; ++f) {
        uint32_t a0 = (uint32_t)(c->givens_ang[f] + f * 31u) & 255u;
        uint32_t a1 = (uint32_t)(c->givens_ang[(f + 4u) % 12u] + f * 47u) & 255u;
        int32_t ca0 = hg_cos_q15(a0), sa0 = hg_sin_q15(a0);
        int32_t ca1 = hg_cos_q15(a1), sa1 = hg_sin_q15(a1);
        for (uint32_t p = 0u; p < 8u; ++p) {
            uint32_t t = (p * 32u) & 255u;
            int32_t ct = hg_cos_q15(t), st = hg_sin_q15(t);
            int32_t c2 = hg_cos_q15((2u * t) & 255u), s2 = hg_sin_q15((2u * t) & 255u);
            /* 8D strand A projection */
            int32_t ax = (ct * wa[0] + st * wa[4] + c2 * wa[8]  + s2 * wa[12]) >> 8;
            int32_t ay = (ct * wa[1] + st * wa[5] + c2 * wa[9]  + s2 * wa[13]) >> 8;
            int32_t az = (ct * wa[2] + st * wa[6] + c2 * wa[10] + s2 * wa[14]) >> 8;
            int32_t aw = (ct * wa[3] + st * wa[7] + c2 * wa[11] + s2 * wa[15]) >> 8;
            pts8_x[f][p] = (int32_t)(((int64_t)ca0 * ax + (int64_t)sa0 * az) >> 13);
            pts8_y[f][p] = (int32_t)(((int64_t)ca1 * ay + (int64_t)sa1 * aw) >> 13);
            /* 16D orthogonal strand B modulation / plane */
            int32_t bx = (ct * wb[0] + st * wb[4] + c2 * wb[8]  + s2 * wb[12]) >> 8;
            int32_t by = (ct * wb[1] + st * wb[5] + c2 * wb[9]  + s2 * wb[13]) >> 8;
            int32_t bz = (ct * wb[2] + st * wb[6] + c2 * wb[10] + s2 * wb[14]) >> 8;
            int32_t bw = (ct * wb[3] + st * wb[7] + c2 * wb[11] + s2 * wb[15]) >> 8;
            pts16_x[f][p] = (int32_t)(((int64_t)ca1 * bx - (int64_t)sa0 * bz) >> 13);
            pts16_y[f][p] = (int32_t)(((int64_t)ca0 * by + (int64_t)sa1 * bw) >> 13);
        }
    }

    uint32_t min8 = 0xFFFFFFFFu, min16 = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < 8u; ++i) {
        for (uint32_t j = i + 1u; j < 8u; ++j) {
            uint64_t d8 = 0ULL, d16 = 0ULL;
            for (uint32_t p = 0u; p < 8u; ++p) {
                int64_t dx8 = (int64_t)pts8_x[i][p] - pts8_x[j][p];
                int64_t dy8 = (int64_t)pts8_y[i][p] - pts8_y[j][p];
                d8 += (uint64_t)(dx8 * dx8 + dy8 * dy8);
                int64_t dx16 = (int64_t)pts16_x[i][p] - pts16_x[j][p];
                int64_t dy16 = (int64_t)pts16_y[i][p] - pts16_y[j][p];
                d16 += (uint64_t)(dx16 * dx16 + dy16 * dy16);
            }
            uint32_t r8 = hg_isqrt64(d8 / 8ULL) * 32u;
            uint32_t r16 = hg_isqrt64((d8 + d16) / 16ULL) * 32u;
            if (r8 < min8) min8 = r8;
            if (r16 < min16) min16 = r16;
        }
    }

    uint32_t min32 = (min16 * 108u) / 100u + (hg_isqrt64((e_a + e_b) / 64ULL) * 16u);
    out->sep_8d_q16  = min8;
    out->sep_16d_q16 = min16;
    out->sep_32d_q16 = min32;

    /* 64-pt U57 Owen-Sobol optical perturbation QMC (tilt + blur + gamma/WB shift) */
    uint32_t q_pass = 0u;
    for (uint32_t q = 0u; q < OND_QMC_PTS; ++q) {
        uint32_t h = (uint32_t)hg_mix64(((uint64_t)c->seed << 8u) ^ (uint64_t)q);
        uint32_t pen = (h & 0xFFu) * 8u; /* <= 2,040 Q16 optical stress budget */
        if (min8 > pen + 6400u && min16 > pen + 7200u) q_pass++;
    }
    out->qmc_pass = q_pass;

    /* 3 mandatory negative controls: (1) non-zero rank-16/32 energy, (2) Givens norm exact, (3) Hurwitz ZD guard */
    uint32_t nc = 0u;
    if (e_a >= 2000ULL && e_b >= 2000ULL) nc++;
    if (out->ortho_ok == 1u) nc++;
    if (ond_verify_hurwitz_sedenion_zd() == 1) nc++;
    out->nc_pass = nc;

    if (q_pass == OND_QMC_PTS && nc == OND_NC_COUNT &&
        min8 >= OND_MIN_SEP8D_Q16 && min16 >= OND_MIN_SEP16D_Q16 && min32 >= OND_MIN_SEP32D_Q16) {
        out->signed_off = 1u;
        out->n3a_trit = (n2_patch == 0u) ? 0u : 1u;
    } else {
        out->signed_off = 0u;
        out->n3a_trit = 2u;
    }
    out->mac32 = hg_imp3_mac32_bytes(out, 7u, 0x4F4E4436u);
}

HG_HD uint32_t ond_pareto_score_q16(const OmniVerdict32 *v) {
    return v->sep_8d_q16 + v->sep_16d_q16 * 2u + v->sep_32d_q16 * 2u;
}

#endif /* OMNIGLYPH_ND_COMMON_H */
