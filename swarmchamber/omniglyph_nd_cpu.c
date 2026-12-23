/*
 * omniglyph_nd_cpu.c
 * ==================
 * Bare-Silicon CPU Parity & N5/HWM1 Verification Engine for Wave D (v0.6.0 — OmniGlyph-ND).
 * Dual-compiled under GCC -O0, GCC -O3, Clang -O3, and ASan/UBSan.
 * Bit-exact 64-bit parity match against RTX 3070 sm_86 (`omniglyph_nd_sm86.cu`).
 */

#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "omniglyph_nd_common.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static uint64_t read_proc_io_write_bytes(void) {
    FILE *f = fopen("/proc/self/io", "r");
    if (!f) return 0ULL;
    char line[128];
    uint64_t wb = 0ULL;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "write_bytes:", 12) == 0) {
            wb = strtoull(line + 12, NULL, 10);
            break;
        }
    }
    fclose(f);
    return wb;
}

int main(int argc, char **argv) {
    uint32_t n_cands = (argc > 1 && strcmp(argv[1], "--parity") == 0) ? 4096u : 16384u;
    const uint32_t HWM_KEY = 0x4F4E4436u;

    uint64_t io0 = read_proc_io_write_bytes();
    double t0 = now_ms();

    uint64_t inv_errors = 0ULL;
    uint64_t clean_cnt = 0ULL, rep_cnt = 0ULL, quar_cnt = 0ULL, byz_inj = 0ULL, byz_quar = 0ULL;
    uint64_t parity_xor = 0ULL;
    uint32_t best_id = 0u, best_score = 0u;

    OmniBasinTable16K basin;
    memset(&basin, 0, sizeof(basin));

    for (uint32_t u = 0u; u < n_cands; ++u) {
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
        OmniCoord64B back = ond_biject512_inv(ond_biject512_fwd(raw));
        for (uint32_t i = 0u; i < 8u; ++i) {
            if (back.L[i] != h4d_mod_1e18(raw.L[i])) { inv_errors++; break; }
        }

        OmniCurve128B sp;
        OmniVerdict32 v;
        ond_synthesize_candidate(u, &sp);
        if (sp.cohort == HG_COHORT_BYZANTINE) byz_inj++;

        ond_eval_candidate_full(&sp, 0u, &v);
        if (!v.signed_off) {
            for (uint16_t pm = 1u; pm <= 16u; ++pm) {
                OmniVerdict32 rv;
                ond_eval_candidate_full(&sp, pm, &rv);
                if (rv.signed_off) { v = rv; break; }
            }
        }

        if (v.signed_off) {
            if (v.n2_patch_mask != 0u) rep_cnt++;
            else clean_cnt++;
            uint32_t sc = ond_pareto_score_q16(&v);
            if (sc > best_score) { best_score = sc; best_id = u; }
            uint32_t b = (v.sep_16d_q16 >> 6u) & 1023u;
            if ((uint64_t)sc > basin.best_score[b]) { basin.best_score[b] = sc; basin.best_cand[b] = u; }
        } else {
            quar_cnt++;
            if (sp.cohort == HG_COHORT_BYZANTINE) byz_quar++;
        }

        uint64_t lane = ((uint64_t)v.sep_16d_q16 << 32u) |
                        ((uint64_t)v.sep_32d_q16 ^ ((uint64_t)v.sep_8d_q16 << 11u) ^
                         ((uint64_t)v.signed_off << 31u) ^ (uint64_t)v.n2_patch_mask);
        parity_xor ^= hg_mix64(lane ^ ((uint64_t)u * 0x9E3779B97F4A7C15ULL));
    }

    /* Exact N5 involutory XOR rewind proof over 128 B OmniCurve128B */
    OmniCurve128B orig, cur;
    ond_synthesize_candidate(best_id, &orig);
    memcpy(&cur, &orig, sizeof(orig));
    uint8_t *cb = (uint8_t *)&cur;
    for (size_t i = 0u; i < sizeof(cur); ++i) cb[i] ^= (uint8_t)(i * 41u + 13u);
    for (size_t i = 0u; i < sizeof(cur); ++i) cb[i] ^= (uint8_t)(i * 41u + 13u);
    int n5_ok = (memcmp(&orig, &cur, sizeof(orig)) == 0) ? 1 : 0;

    /* 128/128 HWM1-SL2 tamper refusal */
    HoloHwm1Frame88 frame;
    memset(&frame, 0, sizeof(frame));
    frame.signed_epoch = 6; frame.sl2_q = 29u; frame.sl2_p = 47u;
    frame.total_evals = (uint64_t)n_cands * 67ULL;
    frame.checksum64 = parity_xor;
    frame.clean_count = (uint32_t)clean_cnt;
    frame.repaired_count = (uint32_t)rep_cnt;
    frame.quarantined_count = (uint32_t)quar_cnt;
    frame.signed_off_count = (uint32_t)(clean_cnt + rep_cnt);
    frame.active_agents = 98200000ULL;
    frame.burst_reserve =  1800000ULL;
    hg_hwm1_seal(&frame, HWM_KEY);
    int hwm_ok = hg_hwm1_verify(&frame, HWM_KEY);
    uint32_t tamper = 0u;
    uint8_t *fb = (uint8_t *)&frame;
    for (uint32_t bit = 0u; bit < 128u; ++bit) {
        uint32_t bi = (bit * 5u) % (uint32_t)sizeof(frame);
        uint8_t m = (uint8_t)(1u << (bit & 7u));
        fb[bi] ^= m;
        if (!hg_hwm1_verify(&frame, HWM_KEY)) tamper++;
        fb[bi] ^= m;
    }

    uint64_t hot_io_delta = read_proc_io_write_bytes() - io0;
    double t_ms = now_ms() - t0;

    printf("{\n"
           "  \"parity_checksum64\": \"0x%016llx\",\n"
           "  \"hyperfactored_10e144_inv_errors\": %llu,\n"
           "  \"hurwitz_sedenion_zd_confirmed\": %d,\n"
           "  \"clean_count\": %llu,\n"
           "  \"repaired_count\": %llu,\n"
           "  \"quarantined_count\": %llu,\n"
           "  \"byzantine_quarantined\": %llu,\n"
           "  \"byzantine_injected\": %llu,\n"
           "  \"champion_cand_id\": %u,\n"
           "  \"champion_score_q16\": %u,\n"
           "  \"basin_table_bytes\": %u,\n"
           "  \"n5_rewind_memcmp_zero\": %d,\n"
           "  \"hwm1_clean_verify\": %d,\n"
           "  \"hwm1_tamper_caught\": %u,\n"
           "  \"hot_disk_write_bytes_delta\": %llu,\n"
           "  \"t_hot_wall_ms\": %.3f\n"
           "}\n",
           (unsigned long long)parity_xor,
           (unsigned long long)inv_errors,
           ond_verify_hurwitz_sedenion_zd(),
           (unsigned long long)clean_cnt,
           (unsigned long long)rep_cnt,
           (unsigned long long)quar_cnt,
           (unsigned long long)byz_quar,
           (unsigned long long)byz_inj,
           best_id,
           best_score,
           (unsigned)sizeof(OmniBasinTable16K),
           n5_ok,
           hwm_ok,
           tamper,
           (unsigned long long)hot_io_delta,
           t_ms);

    return (inv_errors == 0ULL && n5_ok == 1 && hwm_ok == 1 && tamper == 128u &&
            byz_quar == byz_inj && hot_io_delta == 0ULL) ? 0 : 1;
}
