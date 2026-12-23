/*
 * hyperglyph_superqr_cli.c
 * ========================
 * Host CLI wrapper for freestanding hyperglyph_superqr_core.c + pulsar
 * highwayman_core.c + pbit_core.c:
 *   --selfcheck
 *   --encode <mode:0|1|2> <hex> <epoch> <out.raw>
 *   --decode <mode:0|1|2> <in.raw> <epoch>
 */

#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "hyperglyph_superqr_core.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static uint32_t parse_hex(const char *s, uint8_t *out, uint32_t cap) {
    size_t n = strlen(s) / 2u;
    if (n > cap) n = cap;
    for (size_t i = 0; i < n; ++i) {
        unsigned int v = 0u;
        if (sscanf(s + i * 2u, "%2x", &v) != 1) return (uint32_t)i;
        out[i] = (uint8_t)v;
    }
    return (uint32_t)n;
}

int main(int argc, char **argv) {
    sqr_init_default_curve4d();

    if (argc < 2 || strcmp(argv[1], "--selfcheck") == 0) {
        SqrSelfcheckReport sc;
        double t0 = now_ms();
        uint64_t h = sqr_selfcheck(&sc);
        double dt = now_ms() - t0;
        printf("{\n");
        printf("  \"passed\": %u,\n", sc.passed);
        printf("  \"mode8_clean_ok\": %u,\n", sc.mode8_clean_ok);
        printf("  \"mode16_clean_ok\": %u,\n", sc.mode16_clean_ok);
        printf("  \"mode16_rot90_ok\": %u,\n", sc.mode16_rot90_ok);
        printf("  \"mode16_occlude4_ok\": %u,\n", sc.mode16_occlude4_ok);
        printf("  \"mode16_curved_ok\": %u,\n", sc.mode16_curved_ok);
        printf("  \"mode20_180b_ok\": %u,\n", sc.mode20_180b_ok);
        printf("  \"collinear_rejected\": %u,\n", sc.collinear_rejected);
        printf("  \"tamper_caught\": %u,\n", sc.tamper_caught);
        printf("  \"tamper_tested\": %u,\n", sc.tamper_tested);
        printf("  \"ocp_conflicts_total\": %u,\n", sc.ocp_conflicts_total);
        printf("  \"pbit_slab_bytes\": %u,\n", sc.pbit_slab_bytes);
        printf("  \"grp1_form_valid\": %u,\n", sc.grp1_form_valid);
        printf("  \"parity_checksum64\": \"0x%016llx\",\n", (unsigned long long)h);
        printf("  \"selfcheck_ms\": %.3f\n", dt);
        printf("}\n");
        return sc.passed ? 0 : 1;
    }

    if (strcmp(argv[1], "--encode") == 0 && argc >= 6) {
        uint32_t mode = (uint32_t)strtoul(argv[2], NULL, 10);
        uint8_t msg[SQR_MAX_PAYLOAD];
        memset(msg, 0, sizeof(msg));
        uint32_t n = parse_hex(argv[3], msg, SQR_MAX_PAYLOAD);
        uint32_t epoch = (uint32_t)strtoul(argv[4], NULL, 10);
        static uint8_t img[SQR_IMG_BYTES];
        uint32_t ocp = 0u;
        int32_t rc = sqr_encode_plate(mode, msg, n, epoch, img, &ocp);
        if (rc != SQR_OK) return 3;
        FILE *f = fopen(argv[5], "wb");
        if (!f) return 4;
        fwrite(img, 1, SQR_IMG_BYTES, f);
        fclose(f);
        printf("{\"status\": %d, \"mode\": %u, \"payload_bytes\": %u, \"ocp_conflicts\": %u}\n",
               rc, mode, sqr_mode_payload_bytes(mode), ocp);
        return 0;
    }

    if (strcmp(argv[1], "--decode") == 0 && argc >= 5) {
        uint32_t mode = (uint32_t)strtoul(argv[2], NULL, 10);
        static uint8_t img[SQR_IMG_BYTES];
        FILE *f = fopen(argv[3], "rb");
        if (!f) return 2;
        if (fread(img, 1, SQR_IMG_BYTES, f) != SQR_IMG_BYTES) { fclose(f); return 3; }
        fclose(f);
        uint32_t epoch = (uint32_t)strtoul(argv[4], NULL, 10);
        uint8_t dec[SQR_MAX_PAYLOAD];
        memset(dec, 0, sizeof(dec));
        SqrDecodeReport dr;
        double t0 = now_ms();
        int32_t rc = sqr_decode_plate(mode, img, epoch, dec, &dr);
        double dt = now_ms() - t0;
        printf("{\"status\": %d, \"mode\": %u, \"payload_bytes\": %u, \"finders\": %u, \"proj4\": %u, "
               "\"coons\": %u, \"rail_deflect_px\": %d, \"erased\": %u, \"healed\": %u, "
               "\"ocp_conflicts\": %u, \"daat20\": %u, \"sl2\": %u, \"pbit_slab_bytes\": %u, "
               "\"pbit_rewind_ok\": %u, \"min_zncc_q15\": %d, \"decode_ms\": %.3f, \"hex\": \"",
               rc, dr.mode, dr.payload_bytes, dr.finders_found, dr.used_projective_4pt,
               dr.used_coons_spline, dr.max_rail_deflect_px, dr.erased_shards, dr.healed_shards,
               dr.ocp_bank_conflicts, dr.daat20_verified, dr.sl2_verified, dr.pbit_slab_bytes,
               dr.pbit_rewind_ok, dr.min_cell_zncc_q15, dt);
        for (uint32_t i = 0u; i < dr.payload_bytes; ++i) printf("%02x", dec[i]);
        printf("\"}\n");
        return (rc == SQR_OK) ? 0 : 1;
    }

    fprintf(stderr, "Usage: %s [--selfcheck | --encode <mode> <hex> <epoch> <out.raw> | --decode <mode> <in.raw> <epoch>]\n", argv[0]);
    return 1;
}
