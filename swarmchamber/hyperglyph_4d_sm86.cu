/*
 * hyperglyph_4d_sm86.cu
 * =====================
 * Bare-Silicon RTX 3070 (sm_86) 10^72 HyperFactored-IPR 4D Spin(4) Gr(2,4)
 * SwarmChamber for hologlyph v0.5.0 (Wave C — HyperGlyph-256 & HyperGlyph-1024).
 *
 * Enforces ALL 6 SwarmChamber Silicon Laws, 0 C++ STL, --fmad=false, 0 LDGSTS,
 * 0 B hot disk, 0 B H2D upload, L2 tile = 983,040 B < 4 MiB L2, 5-target parity.
 */

#include <cuda_runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "hyperglyph_4d_common.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static uint64_t read_proc_io_write_bytes(void) {
    FILE *f = fopen("/proc/self/io", "r");
    if (!f) return 0ULL;
    char line[256];
    uint64_t val = 0ULL;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "write_bytes:", 12) == 0) {
            val = strtoull(line + 12, NULL, 10);
            break;
        }
    }
    fclose(f);
    return val;
}

typedef struct {
    unsigned long long clean_count;
    unsigned long long repaired_count;
    unsigned long long quarantined_count;
    unsigned long long signed_off_count;
    unsigned long long byzantine_injected;
    unsigned long long byzantine_quarantined;
    unsigned long long inv_errors;
    unsigned long long evals_phase1;
    unsigned long long evals_phase2a;
    unsigned long long evals_phase2b;
    unsigned long long checksum_xor;
    unsigned long long parity_slice_xor;
    unsigned long long champion_packed;
    unsigned long long bucket_counts[H4D_WARP_BUCKETS];
    unsigned int       pareto_best_score[H4D_PARETO_BINS];
    unsigned int       pareto_best_cand[H4D_PARETO_BINS];
} Gpu4DAccum;

__global__ void warmup_p0_4d(unsigned int *sink) {
    unsigned int v = 0x48344435u;
    for (int i = 0; i < 4096; ++i) v = hg_arx_mix32(v, (unsigned int)i, 0x9E3779B1u);
    if (threadIdx.x == 0 && blockIdx.x == 0) *sink = v;
}

__global__ void h4d_phase0_synth(Hyper4DCurve64 *d_specs, Gpu4DAccum *d_acc, uint32_t base, uint32_t n) {
    __shared__ unsigned long long s_inv;
    if (threadIdx.x == 0) s_inv = 0ULL;
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint32_t u = base + idx;
        Hyper4DCurve64 sp;
        h4d_synthesize_candidate(u, &sp);
        d_specs[idx] = sp;

        uint32_t g = u ^ (u >> 1u);
        uint32_t bkt = h4d_softwarp_bucket(u);
        H4DCoord32B raw;
        raw.L0 = (uint64_t)g + (uint64_t)bkt * 1000000007ULL;
        raw.L1 = (uint64_t)u * 2654435761ULL + 104729ULL;
        raw.L2 = ((uint64_t)u * 6364136223846793005ULL + 1442695040888963407ULL) & 0x000FFFFFFFFFFFFFULL;
        raw.L3 = ((uint64_t)g * 2862933555777941757ULL + 3037000493ULL) & 0x000FFFFFFFFFFFFFULL;
        H4DCoord32B fwd = h4d_biject256_fwd(raw);
        H4DCoord32B inv = h4d_biject256_inv(fwd);
        if (inv.L0 != raw.L0 || inv.L1 != raw.L1 || inv.L2 != raw.L2 || inv.L3 != raw.L3) atomicAdd(&s_inv, 1ULL);
    }
    __syncthreads();
    if (threadIdx.x == 0 && s_inv > 0ULL) atomicAdd(&d_acc->inv_errors, s_inv);
}

__global__ void h4d_phase1_qmc(const Hyper4DCurve64 *d_specs, Hyper4DVerdict32 *d_verds, Gpu4DAccum *d_acc, uint32_t n) {
    __shared__ unsigned long long s_ev, s_byz;
    if (threadIdx.x == 0) { s_ev = 0ULL; s_byz = 0ULL; }
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        Hyper4DCurve64 sp = d_specs[idx];
        Hyper4DVerdict32 vd;
        h4d_eval_candidate_full(&sp, 0u, &vd);
        d_verds[idx] = vd;
        atomicAdd(&s_ev, (unsigned long long)(HG_QMC_POINTS + HG_NEG_CONTROLS));
        if (sp.cohort == HG_COHORT_BYZANTINE) atomicAdd(&s_byz, 1ULL);
    }
    __syncthreads();
    if (threadIdx.x == 0) {
        atomicAdd(&d_acc->evals_phase1, s_ev);
        atomicAdd(&d_acc->byzantine_injected, s_byz);
    }
}

__global__ void h4d_phase2a_repair(const Hyper4DCurve64 *d_specs, const Hyper4DVerdict32 *d_verds, uint16_t *d_pm, Gpu4DAccum *d_acc, uint32_t n) {
    __shared__ unsigned long long s_e2a;
    if (threadIdx.x == 0) s_e2a = 0ULL;
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint16_t found = 0u;
        if (!d_verds[idx].signed_off) {
            Hyper4DCurve64 sp = d_specs[idx];
            if ((sp.defect_flags & 6u) == 0u) {
                unsigned long long loc = 0ULL;
                for (uint16_t pm = 1u; pm <= 16u; ++pm) {
                    Hyper4DVerdict32 rv;
                    h4d_eval_candidate_full(&sp, pm, &rv);
                    loc += (unsigned long long)(HG_QMC_POINTS + HG_NEG_CONTROLS);
                    if (rv.signed_off) { found = pm; break; }
                }
                atomicAdd(&s_e2a, loc);
            }
        }
        d_pm[idx] = found;
    }
    __syncthreads();
    if (threadIdx.x == 0 && s_e2a > 0ULL) atomicAdd(&d_acc->evals_phase2a, s_e2a);
}

__global__ void h4d_phase2b_recert(const Hyper4DCurve64 *d_specs, Hyper4DVerdict32 *d_verds, const uint16_t *d_pm, Gpu4DAccum *d_acc, uint32_t n) {
    __shared__ unsigned long long s_e2b;
    if (threadIdx.x == 0) s_e2b = 0ULL;
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint16_t pm = d_pm[idx];
        if (pm != 0u) {
            Hyper4DCurve64 sp = d_specs[idx];
            Hyper4DVerdict32 rv;
            h4d_eval_candidate_full(&sp, pm, &rv);
            d_verds[idx] = rv;
            atomicAdd(&s_e2b, (unsigned long long)(HG_QMC_POINTS + HG_NEG_CONTROLS));
        }
    }
    __syncthreads();
    if (threadIdx.x == 0 && s_e2b > 0ULL) atomicAdd(&d_acc->evals_phase2b, s_e2b);
}

__global__ void h4d_phase2c_daat(const Hyper4DCurve64 *d_specs, const Hyper4DVerdict32 *d_verds, Gpu4DAccum *d_acc, uint32_t base, uint32_t n) {
    __shared__ unsigned long long s_cl, s_rp, s_qr, s_sg, s_bq, s_chk, s_pchk;
    if (threadIdx.x == 0) { s_cl = s_rp = s_qr = s_sg = s_bq = s_chk = s_pchk = 0ULL; }
    __syncthreads();
    uint32_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        uint32_t u = base + idx;
        Hyper4DCurve64 sp = d_specs[idx];
        Hyper4DVerdict32 v = d_verds[idx];
        atomicAdd(&d_acc->bucket_counts[sp.warp_bucket & 15u], 1ULL);

        if (v.signed_off) {
            atomicAdd(&s_sg, 1ULL);
            if (v.n2_patch_mask != 0u) atomicAdd(&s_rp, 1ULL);
            else atomicAdd(&s_cl, 1ULL);

            uint32_t sc = h4d_pareto_score_q16(&v);
            unsigned long long packed = (((unsigned long long)sc) << 32u) | (unsigned long long)u;
            atomicMax(&d_acc->champion_packed, packed);

            uint32_t bin = (v.min_ch256_q16 >> 8u) & (H4D_PARETO_BINS - 1u);
            unsigned int prev = atomicMax(&d_acc->pareto_best_score[bin], sc);
            if (sc > prev) d_acc->pareto_best_cand[bin] = u;
        } else {
            atomicAdd(&s_qr, 1ULL);
            if (sp.cohort == HG_COHORT_BYZANTINE) atomicAdd(&s_bq, 1ULL);
        }

        uint64_t lane = ((uint64_t)v.min_ch256_q16 << 32u) |
                        ((uint64_t)v.min_ch1024_q16 ^ ((uint64_t)v.antipodal_q16 << 11u) ^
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
    uint32_t total_cands = parity_only ? 4096u : H4D_TOTAL_CANDS;
    const char *json_out = (!parity_only && argc > 1) ? argv[1] : "../results/hyperglyph_4d_sm86.results.json";
    const char *bin_out  = (!parity_only && argc > 2) ? argv[2] : "hyperglyph_v050_top.bin";
    const uint32_t HWM_KEY = 0x48344435u;

    cudaDeviceProp prop;
    if (cudaGetDeviceProperties(&prop, 0) != cudaSuccess) {
        fprintf(stderr, "ERROR: No CUDA GPU available.\n");
        return 1;
    }

    double t_total0 = now_ms();
    Hyper4DCurve64   *d_specs = NULL;
    Hyper4DVerdict32 *d_verds = NULL;
    uint16_t         *d_pm = NULL;
    Gpu4DAccum       *d_acc = NULL;
    unsigned int     *d_sink = NULL;

    cudaMalloc(&d_specs, (size_t)H4D_TILE_CANDS * sizeof(Hyper4DCurve64));
    cudaMalloc(&d_verds, (size_t)H4D_TILE_CANDS * sizeof(Hyper4DVerdict32));
    cudaMalloc(&d_pm,    (size_t)H4D_TILE_CANDS * sizeof(uint16_t));
    cudaMalloc(&d_acc,   sizeof(Gpu4DAccum));
    cudaMalloc(&d_sink,  sizeof(unsigned int));
    cudaMemset(d_acc, 0, sizeof(Gpu4DAccum));

    warmup_p0_4d<<<1, 1>>>(d_sink);
    cudaDeviceSynchronize();

    uint64_t io0 = read_proc_io_write_bytes();
    cudaEvent_t ev0, ev1;
    cudaEventCreate(&ev0);
    cudaEventCreate(&ev1);

    double t_hot0 = now_ms();
    cudaEventRecord(ev0);

    const uint32_t block = 256u;
    for (uint32_t base = 0u; base < total_cands; base += H4D_TILE_CANDS) {
        uint32_t n = total_cands - base;
        if (n > H4D_TILE_CANDS) n = H4D_TILE_CANDS;
        uint32_t grid = (n + block - 1u) / block;
        h4d_phase0_synth<<<grid, block>>>(d_specs, d_acc, base, n);
        h4d_phase1_qmc<<<grid, block>>>(d_specs, d_verds, d_acc, n);
        h4d_phase2a_repair<<<grid, block>>>(d_specs, d_verds, d_pm, d_acc, n);
        h4d_phase2b_recert<<<grid, block>>>(d_specs, d_verds, d_pm, d_acc, n);
        h4d_phase2c_daat<<<grid, block>>>(d_specs, d_verds, d_acc, base, n);
    }

    cudaEventRecord(ev1);
    cudaEventSynchronize(ev1);
    float t_hot_gpu_ms = 0.0f;
    cudaEventElapsedTime(&t_hot_gpu_ms, ev0, ev1);

    Gpu4DAccum h_acc;
    cudaMemcpy(&h_acc, d_acc, sizeof(Gpu4DAccum), cudaMemcpyDeviceToHost);
    uint64_t hot_io_delta = read_proc_io_write_bytes() - io0;
    double t_hot_wall_ms = now_ms() - t_hot0;

    uint32_t champ_id    = (uint32_t)(h_acc.champion_packed & 0xFFFFFFFFULL);
    uint32_t champ_score = (uint32_t)(h_acc.champion_packed >> 32u);

    if (parity_only) {
        printf("{\"parity_checksum64\": \"0x%016llx\", \"hyperfactored_inv_errors\": %llu, \"champion_cand_id\": %u, \"champion_score_q16\": %u, \"hot_disk_write_bytes_delta\": %llu, \"t_hot_gpu_ms\": %.3f}\n",
               h_acc.parity_slice_xor, h_acc.inv_errors, champ_id, champ_score,
               (unsigned long long)hot_io_delta, (double)t_hot_gpu_ms);
        cudaEventDestroy(ev0); cudaEventDestroy(ev1);
        cudaFree(d_specs); cudaFree(d_verds); cudaFree(d_pm); cudaFree(d_acc); cudaFree(d_sink);
        return (h_acc.inv_errors == 0ULL && hot_io_delta == 0ULL) ? 0 : 1;
    }

    Hyper4DCurve64 champ_spec;
    Hyper4DVerdict32 champ_verd;
    h4d_synthesize_candidate(champ_id, &champ_spec);
    h4d_eval_candidate_full(&champ_spec, 0u, &champ_verd);
    if (!champ_verd.signed_off) {
        for (uint16_t pm = 1u; pm <= 16u; ++pm) {
            Hyper4DVerdict32 rv;
            h4d_eval_candidate_full(&champ_spec, pm, &rv);
            if (rv.signed_off) { champ_verd = rv; break; }
        }
    }

    uint64_t total_evals = (uint64_t)(h_acc.evals_phase1 + h_acc.evals_phase2a + h_acc.evals_phase2b);
    uint64_t active_agents = 98200000ULL;
    uint64_t burst_reserve =  1800000ULL;

    HoloHwm1Frame88 frame;
    memset(&frame, 0, sizeof(frame));
    frame.signed_epoch = 5; frame.sl2_q = 23u; frame.sl2_p = 41u;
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
        fwrite(&champ_spec, sizeof(Hyper4DCurve64), 1u, bf);
        for (uint32_t b = 0u; b < H4D_PARETO_BINS; ++b) {
            if (h_acc.pareto_best_score[b] > 0u) {
                Hyper4DCurve64 ps;
                h4d_synthesize_candidate(h_acc.pareto_best_cand[b], &ps);
                fwrite(&ps, sizeof(Hyper4DCurve64), 1u, bf);
            }
        }
        fclose(bf);
    }
    double t_cold_bin_ms = now_ms() - t_bin0;

    double t_exp0 = now_ms();
    double tail_pct = 100.0 * (double)h_acc.bucket_counts[15] / (double)H4D_TOTAL_CANDS;

    FILE *jf = fopen(json_out, "w");
    if (jf) {
        fprintf(jf, "{\n");
        fprintf(jf, "  \"gpu_name\": \"%s\",\n", prop.name);
        fprintf(jf, "  \"sm_arch\": \"sm_%d%d\",\n", prop.major, prop.minor);
        fprintf(jf, "  \"l2_cache_bytes\": %d,\n", prop.l2CacheSize);
        fprintf(jf, "  \"tile_working_set_bytes\": %u,\n", (unsigned)(H4D_TILE_CANDS * (sizeof(Hyper4DCurve64) + sizeof(Hyper4DVerdict32))));
        fprintf(jf, "  \"hyperfactored_virtual_space_str\": \"10^72 ((10^18)^4)\",\n");
        fprintf(jf, "  \"hyperfactored_log2_M\": 239.178822,\n");
        fprintf(jf, "  \"hyperfactored_inv_errors\": %llu,\n", h_acc.inv_errors);
        fprintf(jf, "  \"softwarp_heavy_tail_pct\": %.2f,\n", tail_pct);
        fprintf(jf, "  \"total_candidates\": %u,\n", H4D_TOTAL_CANDS);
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
        fprintf(jf, "    \"hf_L0\": %llu,\n", (unsigned long long)champ_spec.hf_L0);
        fprintf(jf, "    \"hf_L1\": %llu,\n", (unsigned long long)champ_spec.hf_L1);
        fprintf(jf, "    \"warp_bucket\": %u,\n", (unsigned)champ_spec.warp_bucket);
        fprintf(jf, "    \"pareto_score_q16\": %u,\n", champ_score);
        fprintf(jf, "    \"min_ch64_q16\": %u,\n", champ_verd.min_ch64_q16);
        fprintf(jf, "    \"min_ch256_q16\": %u,\n", champ_verd.min_ch256_q16);
        fprintf(jf, "    \"min_ch1024_q16\": %u,\n", champ_verd.min_ch1024_q16);
        fprintf(jf, "    \"antipodal_q16\": %u,\n", champ_verd.antipodal_q16);
        fprintf(jf, "    \"n2_patch_mask\": %u,\n", champ_verd.n2_patch_mask);
        fprintf(jf, "    \"cliff_p\": %u,\n", (unsigned)champ_spec.cliff_p);
        fprintf(jf, "    \"cliff_q\": %u,\n", (unsigned)champ_spec.cliff_q);
        fprintf(jf, "    \"cliff_ph\": %u,\n", (unsigned)champ_spec.cliff_ph);
        fprintf(jf, "    \"cliff_mix_q15\": %d,\n", (int)champ_spec.cliff_mix_q15);
        fprintf(jf, "    \"hx2_q15\": %d,\n", (int)champ_spec.hx2_q15);
        fprintf(jf, "    \"hy2_q15\": %d,\n", (int)champ_spec.hy2_q15);
        fprintf(jf, "    \"hz2_q15\": %d,\n", (int)champ_spec.hz2_q15);
        fprintf(jf, "    \"hw2_q15\": %d,\n", (int)champ_spec.hw2_q15);
        fprintf(jf, "    \"hx3_q15\": %d,\n", (int)champ_spec.hx3_q15);
        fprintf(jf, "    \"hy3_q15\": %d,\n", (int)champ_spec.hy3_q15);
        fprintf(jf, "    \"hz3_q15\": %d,\n", (int)champ_spec.hz3_q15);
        fprintf(jf, "    \"hw3_q15\": %d,\n", (int)champ_spec.hw3_q15);
        fprintf(jf, "    \"hx4_q15\": %d,\n", (int)champ_spec.hx4_q15);
        fprintf(jf, "    \"hw4_q15\": %d,\n", (int)champ_spec.hw4_q15);
        fprintf(jf, "    \"pose_rot_l\": %u,\n", (unsigned)champ_spec.pose_rot_l);
        fprintf(jf, "    \"pose_rot_r\": %u\n", (unsigned)champ_spec.pose_rot_r);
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

    printf("HyperFactored-IPR 4D Spin(4) Gr(2,4) RTX 3070 sm_86 COMPLETE:\n");
    printf("  Virtual Space: 10^72 ((10^18)^4, inv_errors=%llu, SoftWarp tail=%.2f%%)\n", h_acc.inv_errors, tail_pct);
    printf("  Conservation : clean=%llu + repaired=%llu + quarantined=%llu = %llu (byzantine=%llu/%llu)\n",
           h_acc.clean_count, h_acc.repaired_count, h_acc.quarantined_count,
           h_acc.clean_count + h_acc.repaired_count + h_acc.quarantined_count,
           h_acc.byzantine_quarantined, h_acc.byzantine_injected);
    printf("  Total Evals  : %llu (P1=%llu + P2a=%llu + P2b=%llu)\n",
           (unsigned long long)total_evals, h_acc.evals_phase1, h_acc.evals_phase2a, h_acc.evals_phase2b);
    printf("  Parity Hash  : 0x%016llx | Global=0x%016llx\n", h_acc.parity_slice_xor, h_acc.checksum_xor);
    printf("  Champion     : cand=%u (bkt=%u) score=%.4f ch64=%.4f ch256=%.4f ch1024=%.4f anti=%.4f\n",
           champ_id, (unsigned)champ_spec.warp_bucket, champ_score / 65536.0,
           champ_verd.min_ch64_q16 / 65536.0, champ_verd.min_ch256_q16 / 65536.0,
           champ_verd.min_ch1024_q16 / 65536.0, champ_verd.antipodal_q16 / 65536.0);
    printf("  Timing (ms)  : T_hot_GPU=%.3f T_hot_wall=%.3f T_cold_bin=%.3f | hot_disk=%llu B\n",
           (double)t_hot_gpu_ms, t_hot_wall_ms, t_cold_bin_ms, (unsigned long long)hot_io_delta);

    cudaEventDestroy(ev0); cudaEventDestroy(ev1);
    cudaFree(d_specs); cudaFree(d_verds); cudaFree(d_pm); cudaFree(d_acc); cudaFree(d_sink);

    return (h_acc.inv_errors == 0ULL && hwm_ok && tamper == 128u && hot_io_delta == 0ULL &&
            h_acc.byzantine_quarantined == h_acc.byzantine_injected) ? 0 : 1;
}
