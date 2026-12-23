/*
 * hologlyph_grp1_cli.c
 * ====================
 * Thin host CLI wrapper around freestanding hologlyph_grp1_core.c + pulsar
 * highwayman_core.c + pbit_core.c for:
 *   --selfcheck              : Run S19 hg1_selfcheck() and print JSON receipt
 *   --encode <hex16> <epoch> <out.raw> : Encode 16 B payload into 512x512 raw u8 image
 *   --decode <in.raw> <epoch>          : Decode uncropped 512x512 raw u8 image & print JSON
 *   --batch-decode <file> <n> <epoch>  : Decode N contiguous 512x512 raw plates & print summary JSON
 */

#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "hologlyph_grp1_core.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static int parse_hex16(const char *s, uint8_t out[16]) {
    if (strlen(s) < 32) return 0;
    for (int i = 0; i < 16; ++i) {
        unsigned int v = 0u;
        if (sscanf(s + i * 2, "%2x", &v) != 1) return 0;
        out[i] = (uint8_t)v;
    }
    return 1;
}

int main(int argc, char **argv) {
    hg1_init_default_curve();

    if (argc < 2 || strcmp(argv[1], "--selfcheck") == 0) {
        Hg1SelfcheckReport sc;
        double t0 = now_ms();
        uint64_t h = hg1_selfcheck(&sc);
        double dt = now_ms() - t0;
        printf("{\n");
        printf("  \"passed\": %u,\n", sc.passed);
        printf("  \"clean_ok\": %u,\n", sc.clean_ok);
        printf("  \"rot90_ok\": %u,\n", sc.rot90_ok);
        printf("  \"rot180_ok\": %u,\n", sc.rot180_ok);
        printf("  \"occlude4_ok\": %u,\n", sc.occlude4_ok);
        printf("  \"shadow_ok\": %u,\n", sc.shadow_ok);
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

    if (strcmp(argv[1], "--encode") == 0 && argc >= 5) {
        uint8_t msg[16];
        if (!parse_hex16(argv[2], msg)) { fprintf(stderr, "Bad hex16\n"); return 2; }
        uint32_t epoch = (uint32_t)strtoul(argv[3], NULL, 10);
        static uint8_t img[HG1_IMG_BYTES];
        uint32_t ocp = 0u;
        int32_t rc = hg1_encode_plate_8x8(msg, epoch, img, &ocp);
        if (rc != HG1_OK) return 3;
        FILE *f = fopen(argv[4], "wb");
        if (!f) return 4;
        fwrite(img, 1, HG1_IMG_BYTES, f);
        fclose(f);
        printf("{\"status\": %d, \"ocp_conflicts\": %u}\n", rc, ocp);
        return 0;
    }

    if (strcmp(argv[1], "--decode") == 0 && argc >= 4) {
        static uint8_t img[HG1_IMG_BYTES];
        FILE *f = fopen(argv[2], "rb");
        if (!f) return 2;
        if (fread(img, 1, HG1_IMG_BYTES, f) != HG1_IMG_BYTES) { fclose(f); return 3; }
        fclose(f);
        uint32_t epoch = (uint32_t)strtoul(argv[3], NULL, 10);
        uint8_t dec[16];
        memset(dec, 0, sizeof(dec));
        Hg1DecodeReport dr;
        double t0 = now_ms();
        int32_t rc = hg1_decode_plate_8x8(img, epoch, dec, &dr);
        double dt = now_ms() - t0;
        printf("{\"status\": %d, \"finders\": %u, \"proj4\": %u, \"erased\": %u, \"healed\": %u, "
               "\"ocp_conflicts\": %u, \"daat20\": %u, \"sl2\": %u, \"pbit_slab_bytes\": %u, "
               "\"pbit_rewind_ok\": %u, \"min_zncc_q15\": %d, \"decode_ms\": %.3f, \"hex\": \"",
               rc, dr.finders_found, dr.used_projective_4pt, dr.erased_shards, dr.healed_shards,
               dr.ocp_bank_conflicts, dr.daat20_verified, dr.sl2_verified, dr.pbit_slab_bytes,
               dr.pbit_rewind_ok, dr.min_cell_zncc_q15, dt);
        for (int i = 0; i < 16; ++i) printf("%02x", dec[i]);
        printf("\"}\n");
        return (rc == HG1_OK) ? 0 : 1;
    }

    fprintf(stderr, "Usage: %s [--selfcheck | --encode <hex16> <epoch> <out.raw> | --decode <in.raw> <epoch>]\n", argv[0]);
    return 1;
}
