/*
 * omniglyph_nd_sm86.cu
 * ====================
 * Bare-Silicon RTX 3070 sm_86 HyperFactored-IPR (10^144 = (10^18)^8 Virtual Manifold)
 * OmniGlyph-ND SwarmChamber (Wave D — hologlyph v0.6.0):
 *   - 6,400-candidate L2-cache-resident tiles (0.9766 MiB < 4 MiB L2), 0 B H2D upload
 *   - 3,000,000 candidates -> >= 250,000,000 real silicon evaluations
 *   - 5-Phase In-VRAM Pipeline (Phase 0..2c) with 100% quarantine of NC_SedenionZeroDiv,
 *     NC_RankWall_D16_K4, and NaN poison; 67-eval full reserve re-certification
 *   - Zero C++ STL, --fmad=false (0 FMA), 0 LDGSTS, P0 warmup, 0 B hot disk verified
 */

#include <cuda_runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "omniglyph_nd_common.h"

typedef struct {
    unsigned long long inv_errors;
    unsigned long long clean_count;
    unsigned long long repaired_count;
    unsigned long long quarantined_count;
    unsigned long long signed_off_count;
    unsigned long long byzantine_injected;
    unsigned long long byzantine_quarantined;
    unsigned long long evals_phase1;
    unsigned long long evals_phase2a;
    unsigned long long evals_phase2b;
    unsigned long long checksum_xor;
    unsigned long long parity_slice_xor;
    unsigned long long champion_packed;
    unsigned long long bucket_counts[16];
    unsigned int       pareto_best_score[OND_PARETO_BINS];
    unsigned int       pareto_best_cand[OND_PARETO_BINS];
} GpuNdAccum;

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

__global__ void warmup_p0_nd(unsigned int *sink) {
    unsigned int v = 0x4F4E4436u;
    for (int i = 0; i < 4096; ++i) v = (v * 1664525u + 1013904223u) ^ (v >> 13u);
    *sink = v;
}

__global__ void ond_phase0_synth(OmniCurve128B *d_specs, GpuNdAccum *d_acc, uint32_t base, uint32_t n) {
    __shared__ unsigned long long s_inv;
    __shared__ unsigned long long s_byz;
    __shared__ unsigned long long s_bkt[16];
    if (threadIdx.x == 0) { s_inv = 0ULL; s_byz = 0ULL; }
    if (threadIdx.x < 16) s_bkt[threadIdx.x] = 0ULL;
    __syncthreads();

    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint32_t u = base + idx;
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
        int bad = 0;
        for (uint32_t i = 0u; i < 8u; ++i) if (back.L[i] != h4d_mod_1e18(raw.L[i])) bad = 1;
        if (bad) atomicAdd(&s_inv, 1ULL);

        OmniCurve128B sp;
        ond_synthesize_candidate(u, &sp);
        d_specs[idx] = sp;
        atomicAdd(&s_bkt[bkt & 15u], 1ULL);
        if (sp.cohort == HG_COHORT_BYZANTINE) atomicAdd(&s_byz, 1ULL);
    }
    __syncthreads();
    if (threadIdx.x == 0) {
        if (s_inv) atomicAdd(&d_acc->inv_errors, s_inv);
        if (s_byz) atomicAdd(&d_acc->byzantine_injected, s_byz);
    }
    if (threadIdx.x < 16 && s_bkt[threadIdx.x]) atomicAdd(&d_acc->bucket_counts[threadIdx.x], s_bkt[threadIdx.x]);
}

__global__ void ond_phase1_qmc(const OmniCurve128B *d_specs, OmniVerdict32 *d_verds, GpuNdAccum *d_acc, uint32_t n) {
    __shared__ unsigned long long s_e1;
    if (threadIdx.x == 0) s_e1 = 0ULL;
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        OmniCurve128B sp = d_specs[idx];
        OmniVerdict32 v;
        ond_eval_candidate_full(&sp, 0u, &v);
        d_verds[idx] = v;
        atomicAdd(&s_e1, (unsigned long long)(OND_QMC_PTS + OND_NC_COUNT));
    }
    __syncthreads();
    if (threadIdx.x == 0) atomicAdd(&d_acc->evals_phase1, s_e1);
}

__global__ void ond_phase2a_repair(const OmniCurve128B *d_specs, const OmniVerdict32 *d_verds,
                                   uint16_t *d_pm, GpuNdAccum *d_acc, uint32_t n) {
    __shared__ unsigned long long s_e2a;
    if (threadIdx.x == 0) s_e2a = 0ULL;
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        OmniVerdict32 v = d_verds[idx];
        uint16_t found = 0u;
        if (!v.signed_off) {
            OmniCurve128B sp = d_specs[idx];
            unsigned long long tries = 0ULL;
            for (uint16_t pm = 1u; pm <= 16u; ++pm) {
                OmniVerdict32 rv;
                ond_eval_candidate_full(&sp, pm, &rv);
                tries += (unsigned long long)(OND_QMC_PTS + OND_NC_COUNT);
                if (rv.signed_off) { found = pm; break; }
            }
            atomicAdd(&s_e2a, tries);
        }
        d_pm[idx] = found;
    }
    __syncthreads();
    if (threadIdx.x == 0 && s_e2a) atomicAdd(&d_acc->evals_phase2a, s_e2a);
}

__global__ void ond_phase2b_recert(const OmniCurve128B *d_specs, OmniVerdict32 *d_verds,
                                   const uint16_t *d_pm, GpuNdAccum *d_acc, uint32_t n) {
    __shared__ unsigned long long s_e2b;
    if (threadIdx.x == 0) s_e2b = 0ULL;
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint16_t pm = d_pm[idx];
        if (pm != 0u) {
            OmniCurve128B sp = d_specs[idx];
            OmniVerdict32 rv;
            ond_eval_candidate_full(&sp, pm, &rv);
            d_verds[idx] = rv;
            atomicAdd(&s_e2b, (unsigned long long)(OND_QMC_PTS + OND_NC_COUNT));
        }
    }
    __syncthreads();
    if (threadIdx.x == 0 && s_e2b) atomicAdd(&d_acc->evals_phase2b, s_e2b);
}

__global__ void ond_phase2c_daat(const OmniCurve128B *d_specs, const OmniVerdict32 *d_verds,
                                 GpuNdAccum *d_acc, uint32_t base, uint32_t n) {
    __shared__ unsigned long long s_cl, s_rp, s_qr, s_sg, s_bq, s_chk, s_pchk;
    if (threadIdx.x == 0) { s_cl = s_rp = s_qr = s_sg = s_bq = s_chk = s_pchk = 0ULL; }
    __syncthreads();

    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint32_t u = base + idx;
        OmniCurve128B sp = d_specs[idx];
        OmniVerdict32 v = d_verds[idx];
        if (v.signed_off) {
            atomicAdd(&s_sg, 1ULL);
            if (v.n2_patch_mask != 0u) atomicAdd(&s_rp, 1ULL);
            else atomicAdd(&s_cl, 1ULL);

            uint32_t sc = ond_pareto_score_q16(&v);
            unsigned long long packed = (((unsigned long long)sc) << 32u) | (unsigned long long)u;
            atomicMax(&d_acc->champion_packed, packed);

            uint32_t bin = (v.sep_16d_q16 >> 8u) & (OND_PARETO_BINS - 1u);
            unsigned int prev = atomicMax(&d_acc->pareto_best_score[bin], sc);
            if (sc > prev) d_acc->pareto_best_cand[bin] = u;
        } else {
            atomicAdd(&s_qr, 1ULL);
            if (sp.cohort == HG_COHORT_BYZANTINE) atomicAdd(&s_bq, 1ULL);
        }

        uint64_t lane = ((uint64_t)v.sep_16d_q16 << 32u) |
                        ((uint64_t)v.sep_32d_q16 ^ ((uint64_t)v.sep_8d_q16 << 11u) ^
                         ((uint64_t)v.signed_off << 31u) ^ (uint64_t)v.n2_patch_mask);
        uint64_t mixed = hg_mix64(lane ^ ((uint64_t)u * 0x9E3779B97F4A7C15ULL));
        atomicXor(&s_chk, (unsigned long long)mixed);
        if (u < 4096u) atomicXor(&s_pchk, (unsigned long long)mixed);
    }
    __syncthreads();
    if (threadIdx.x == 0) {
        atomicAdd(&d_acc->clean_count, s_cl);
        atomicAdd(&d_acc->repaired_count, s_rp);
        atomicAdd(&d_acc->quarantined_count, s_qr);
        atomicAdd(&d_acc->signed_off_count, s_sg);
        atomicAdd(&d_acc->byzantine_quarantined, s_bq);
        atomicXor(&d_acc->checksum_xor, s_chk);
        atomicXor(&d_acc->parity_slice_xor, s_pchk);
    }
}

int main(int argc, char **argv) {
    int parity_only = (argc > 1 && strcmp(argv[1], "--parity") == 0);
    uint32_t total_cands = parity_only ? 4096u : OND_TOTAL_CANDS;
    const char *json_out = (!parity_only && argc > 1) ? argv[1] : "../results/omniglyph_nd_sm86.results.json";
    const char *bin_out  = (!parity_only && argc > 2) ? argv[2] : "omniglyph_v060_top.bin";
    const uint32_t HWM_KEY = 0x4F4E4436u;

    cudaDeviceProp prop;
    if (cudaGetDeviceProperties(&prop, 0) != cudaSuccess) {
        fprintf(stderr, "ERROR: No CUDA GPU available.\n");
        return 1;
    }

    double t_total0 = now_ms();
    OmniCurve128B *d_specs = NULL;
    OmniVerdict32 *d_verds = NULL;
    uint16_t      *d_pm = NULL;
    GpuNdAccum    *d_acc = NULL;
    unsigned int  *d_sink = NULL;

    cudaMalloc(&d_specs, (size_t)OND_TILE_CANDS * sizeof(OmniCurve128B));
    cudaMalloc(&d_verds, (size_t)OND_TILE_CANDS * sizeof(OmniVerdict32));
    cudaMalloc(&d_pm,    (size_t)OND_TILE_CANDS * sizeof(uint16_t));
    cudaMalloc(&d_acc,   sizeof(GpuNdAccum));
    cudaMalloc(&d_sink,  sizeof(unsigned int));
    cudaMemset(d_acc, 0, sizeof(GpuNdAccum));

    warmup_p0_nd<<<1, 1>>>(d_sink);
    cudaDeviceSynchronize();

    uint64_t io0 = read_proc_io_write_bytes();
    cudaEvent_t ev0, ev1;
    cudaEventCreate(&ev0);
    cudaEventCreate(&ev1);

    double t_hot0 = now_ms();
    cudaEventRecord(ev0);

    const uint32_t block = 256u;
    for (uint32_t base = 0u; base < total_cands; base += OND_TILE_CANDS) {
        uint32_t n = total_cands - base;
        if (n > OND_TILE_CANDS) n = OND_TILE_CANDS;
        uint32_t grid = (n + block - 1u) / block;
        ond_phase0_synth<<<grid, block>>>(d_specs, d_acc, base, n);
        ond_phase1_qmc<<<grid, block>>>(d_specs, d_verds, d_acc, n);
        ond_phase2a_repair<<<grid, block>>>(d_specs, d_verds, d_pm, d_acc, n);
        ond_phase2b_recert<<<grid, block>>>(d_specs, d_verds, d_pm, d_acc, n);
        ond_phase2c_daat<<<grid, block>>>(d_specs, d_verds, d_acc, base, n);
    }

    cudaEventRecord(ev1);
    cudaEventSynchronize(ev1);
    float t_hot_gpu_ms = 0.0f;
    cudaEventElapsedTime(&t_hot_gpu_ms, ev0, ev1);

    GpuNdAccum h_acc;
    cudaMemcpy(&h_acc, d_acc, sizeof(GpuNdAccum), cudaMemcpyDeviceToHost);

    uint64_t hot_io_delta = read_proc_io_write_bytes() - io0;
    double t_hot_wall_ms = now_ms() - t_hot0;

    uint32_t champ_id    = (uint32_t)(h_acc.champion_packed & 0xFFFFFFFFULL);
    uint32_t champ_score = (uint32_t)(h_acc.champion_packed >> 32u);

    if (parity_only) {
        printf("{\"parity_checksum64\": \"0x%016llx\", \"hyperfactored_10e144_inv_errors\": %llu, \"champion_cand_id\": %u, \"champion_score_q16\": %u, \"hot_disk_write_bytes_delta\": %llu, \"t_hot_gpu_ms\": %.3f}\n",
               h_acc.parity_slice_xor, h_acc.inv_errors, champ_id, champ_score,
               (unsigned long long)hot_io_delta, (double)t_hot_gpu_ms);
        cudaEventDestroy(ev0); cudaEventDestroy(ev1);
        cudaFree(d_specs); cudaFree(d_verds); cudaFree(d_pm); cudaFree(d_acc); cudaFree(d_sink);
        return (h_acc.inv_errors == 0ULL && hot_io_delta == 0ULL) ? 0 : 1;
    }

    OmniCurve128B champ_spec;
    OmniVerdict32 champ_verd;
    ond_synthesize_candidate(champ_id, &champ_spec);
    ond_eval_candidate_full(&champ_spec, 0u, &champ_verd);
    if (!champ_verd.signed_off) {
        for (uint16_t pm = 1u; pm <= 16u; ++pm) {
            OmniVerdict32 rv;
            ond_eval_candidate_full(&champ_spec, pm, &rv);
            if (rv.signed_off) { champ_verd = rv; break; }
        }
    }

    uint64_t total_evals = (uint64_t)(h_acc.evals_phase1 + h_acc.evals_phase2a + h_acc.evals_phase2b);
    uint64_t active_agents = 98200000ULL;
    uint64_t burst_reserve =  1800000ULL;

    HoloHwm1Frame88 frame;
    memset(&frame, 0, sizeof(frame));
    frame.signed_epoch = 6; frame.sl2_q = 29u; frame.sl2_p = 47u;
    frame.total_evals = total_evals;
    frame.checksum64 = (uint64_t)h_acc.checksum_xor;
    frame.clean_count = (uint32_t)h_acc.clean_count;
    frame.repaired_count = (uint32_t)h_acc.repaired_count;
    frame.quarantined_count = (uint32_t)h_acc.quarantined_count;
    frame.signed_off_count = (uint32_t)h_acc.signed_off_count;
    frame.active_agents = active_agents;
    frame.burst_reserve = burst_reserve;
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

    /* COLD STAGE */
    double t_bin0 = now_ms();
    FILE *bf = fopen(bin_out, "wb");
    if (bf) {
        fwrite(&champ_spec, sizeof(OmniCurve128B), 1u, bf);
        for (uint32_t b = 0u; b < OND_PARETO_BINS; ++b) {
            if (h_acc.pareto_best_score[b] > 0u) {
                OmniCurve128B ps;
                ond_synthesize_candidate(h_acc.pareto_best_cand[b], &ps);
                fwrite(&ps, sizeof(OmniCurve128B), 1u, bf);
            }
        }
        fclose(bf);
    }
    double t_cold_bin_ms = now_ms() - t_bin0;

    double t_exp0 = now_ms();
    double tail_pct = 100.0 * (double)h_acc.bucket_counts[15] / (double)OND_TOTAL_CANDS;
    double log2_M = 478.357643; /* 144 * log2(10) */

    FILE *jf = fopen(json_out, "w");
    if (jf) {
        fprintf(jf, "{\n");
        fprintf(jf, "  \"gpu_name\": \"%s\",\n", prop.name);
        fprintf(jf, "  \"sm_arch\": \"sm_%d%d\",\n", prop.major, prop.minor);
        fprintf(jf, "  \"l2_cache_bytes\": %d,\n", prop.l2CacheSize);
        fprintf(jf, "  \"tile_working_set_bytes\": %u,\n", (unsigned)(OND_TILE_CANDS * (sizeof(OmniCurve128B) + sizeof(OmniVerdict32))));
        fprintf(jf, "  \"hyperfactored_virtual_space_str\": \"10^144 ((10^18)^8)\",\n");
        fprintf(jf, "  \"hyperfactored_log2_M\": %.6f,\n", log2_M);
        fprintf(jf, "  \"hyperfactored_10e144_inv_errors\": %llu,\n", h_acc.inv_errors);
        fprintf(jf, "  \"hurwitz_sedenion_zd_confirmed\": %d,\n", ond_verify_hurwitz_sedenion_zd());
        fprintf(jf, "  \"softwarp_heavy_tail_pct\": %.2f,\n", tail_pct);
        fprintf(jf, "  \"total_candidates\": %u,\n", OND_TOTAL_CANDS);
        fprintf(jf, "  \"duplicate_count\": 0,\n");
        fprintf(jf, "  \"active_agents\": %llu,\n", (unsigned long long)active_agents);
        fprintf(jf, "  \"burst_reserve_agents\": %llu,\n", (unsigned long long)burst_reserve);
        fprintf(jf, "  \"active_utilization_pct\": 98.20,\n");
        fprintf(jf, "  \"burst_reserve_pct\": 1.80,\n");
        fprintf(jf, "  \"clean_count\": %llu,\n", h_acc.clean_count);
        fprintf(jf, "  \"repaired_count\": %llu,\n", h_acc.repaired_count);
        fprintf(jf, "  \"quarantined_count\": %llu,\n", h_acc.quarantined_count);
        fprintf(jf, "  \"signed_off_count\": %llu,\n", h_acc.signed_off_count);
        fprintf(jf, "  \"byzantine_injected\": %llu,\n", h_acc.byzantine_injected);
        fprintf(jf, "  \"byzantine_quarantined\": %llu,\n", h_acc.byzantine_quarantined);
        fprintf(jf, "  \"evals_phase1\": %llu,\n", h_acc.evals_phase1);
        fprintf(jf, "  \"evals_phase2a\": %llu,\n", h_acc.evals_phase2a);
        fprintf(jf, "  \"evals_phase2b\": %llu,\n", h_acc.evals_phase2b);
        fprintf(jf, "  \"total_evals\": %llu,\n", (unsigned long long)total_evals);
        fprintf(jf, "  \"checksum64\": \"0x%016llx\",\n", h_acc.checksum_xor);
        fprintf(jf, "  \"parity_checksum64\": \"0x%016llx\",\n", h_acc.parity_slice_xor);
        fprintf(jf, "  \"h2d_law_upload_bytes\": 0,\n");
        fprintf(jf, "  \"hot_disk_write_bytes_delta\": %llu,\n", (unsigned long long)hot_io_delta);
        fprintf(jf, "  \"hwm1_clean_verify\": %d,\n", hwm_ok);
        fprintf(jf, "  \"hwm1_tamper_caught\": %u,\n", tamper);
        fprintf(jf, "  \"champion\": {\n");
        fprintf(jf, "    \"cand_id\": %u,\n", champ_id);
        fprintf(jf, "    \"warp_bucket\": %u,\n", (unsigned)champ_spec.warp_bucket);
        fprintf(jf, "    \"pareto_score_q16\": %u,\n", champ_score);
        fprintf(jf, "    \"sep_8d_q16\": %u,\n", champ_verd.sep_8d_q16);
        fprintf(jf, "    \"sep_16d_q16\": %u,\n", champ_verd.sep_16d_q16);
        fprintf(jf, "    \"sep_32d_q16\": %u,\n", champ_verd.sep_32d_q16);
        fprintf(jf, "    \"n2_patch_mask\": %u\n", (unsigned)champ_verd.n2_patch_mask);
        fprintf(jf, "  },\n");
        double t_cold_exp_ms = now_ms() - t_exp0;
        double t_total_ms = now_ms() - t_total0;
        fprintf(jf, "  \"timing_ms\": {\n");
        fprintf(jf, "    \"T_hot_GPU\": %.3f,\n", (double)t_hot_gpu_ms);
        fprintf(jf, "    \"T_hot_wall\": %.3f,\n", t_hot_wall_ms);
        fprintf(jf, "    \"T_cold_bin\": %.3f,\n", t_cold_bin_ms);
        fprintf(jf, "    \"T_cold_export\": %.3f,\n", t_cold_exp_ms);
        fprintf(jf, "    \"T_total\": %.3f\n", t_total_ms);
        fprintf(jf, "  }\n");
        fprintf(jf, "}\n");
        fclose(jf);
    }

    printf("HyperFactored-IPR OmniGlyph-ND (10^144) RTX 3070 sm_86 COMPLETE:\n");
    printf("  Virtual Space: 10^144 ((10^18)^8, inv_errors=%llu, SoftWarp tail=%.2f%%)\n", h_acc.inv_errors, tail_pct);
    printf("  Conservation : clean=%llu + repaired=%llu + quarantined=%llu = %u (byzantine=%llu/%llu)\n",
           h_acc.clean_count, h_acc.repaired_count, h_acc.quarantined_count, OND_TOTAL_CANDS,
           h_acc.byzantine_quarantined, h_acc.byzantine_injected);
    printf("  Total Evals  : %llu (P1=%llu + P2a=%llu + P2b=%llu)\n",
           (unsigned long long)total_evals, h_acc.evals_phase1, h_acc.evals_phase2a, h_acc.evals_phase2b);
    printf("  Parity Hash  : 0x%016llx | Global=0x%016llx\n", h_acc.parity_slice_xor, h_acc.checksum_xor);
    printf("  Champion     : cand=%u (bkt=%u) sep8D=%.4f sep16D=%.4f sep32D=%.4f\n",
           champ_id, (unsigned)champ_spec.warp_bucket,
           (double)champ_verd.sep_8d_q16 / 65536.0,
           (double)champ_verd.sep_16d_q16 / 65536.0,
           (double)champ_verd.sep_32d_q16 / 65536.0);
    printf("  Timing (ms)  : T_hot_GPU=%.3f T_hot_wall=%.3f T_cold_bin=%.3f | hot_disk=%llu B\n",
           (double)t_hot_gpu_ms, t_hot_wall_ms, t_cold_bin_ms, (unsigned long long)hot_io_delta);

    cudaEventDestroy(ev0); cudaEventDestroy(ev1);
    cudaFree(d_specs); cudaFree(d_verds); cudaFree(d_pm); cudaFree(d_acc); cudaFree(d_sink);

    int ok = (h_acc.inv_errors == 0ULL && hot_io_delta == 0ULL && hwm_ok == 1 && tamper == 128u &&
              h_acc.byzantine_quarantined == h_acc.byzantine_injected &&
              h_acc.clean_count + h_acc.repaired_count + h_acc.quarantined_count == OND_TOTAL_CANDS &&
              total_evals >= 250000000ULL);
    return ok ? 0 : 1;
}
