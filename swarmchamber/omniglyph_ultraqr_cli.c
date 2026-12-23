#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "omniglyph_ultraqr_core.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static int hex_to_bytes(const char *hex, uint8_t *out, uint32_t n) {
    for (uint32_t i = 0u; i < n; ++i) {
        unsigned int v = 0u;
        if (sscanf(hex + 2u * i, "%02x", &v) != 1) return 0;
        out[i] = (uint8_t)v;
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--selfcheck") == 0) {
        double t0 = now_ms();
        UqrSelfcheckReport sc;
        uqr_selfcheck(&sc);
        double dt = now_ms() - t0;
        printf("{\n"
               "  \"passed\": %u,\n"
               "  \"mode8d_240b_ok\": %u,\n"
               "  \"mode16d_320b_ok\": %u,\n"
               "  \"mode16d_rgb_512b_ok\": %u,\n"
               "  \"mode32d_rgb_768b_ok\": %u,\n"
               "  \"mode16d_rgb_rot90_ok\": %u,\n"
               "  \"mode16d_rgb_occlude4_ok\": %u,\n"
               "  \"mode16d_rgb_curved_ok\": %u,\n"
               "  \"collinear_rejected\": %u,\n"
               "  \"tamper_caught\": %u,\n"
               "  \"tamper_tested\": %u,\n"
               "  \"ocp_conflicts_total\": %u,\n"
               "  \"pbit_slab_bytes\": %u,\n"
               "  \"grp1_form_valid\": %u,\n"
               "  \"hurwitz_zd_confirmed\": %u,\n"
               "  \"parity_checksum64\": \"0x%016llx\",\n"
               "  \"selfcheck_ms\": %.3f\n"
               "}\n",
               sc.passed, sc.mode8d_240b_ok, sc.mode16d_320b_ok, sc.mode16d_rgb_512b_ok, sc.mode32d_rgb_768b_ok,
               sc.mode16d_rgb_rot90_ok, sc.mode16d_rgb_occlude4_ok, sc.mode16d_rgb_curved_ok,
               sc.collinear_rejected, sc.tamper_caught, sc.tamper_tested, sc.ocp_conflicts_total,
               sc.pbit_slab_bytes, sc.grp1_form_valid, sc.hurwitz_zd_confirmed,
               (unsigned long long)sc.parity_checksum64, dt);
        return sc.passed ? 0 : 1;
    }

    if (argc == 6 && strcmp(argv[1], "--encode") == 0) {
        uint32_t mode = (uint32_t)strtoul(argv[2], NULL, 10);
        uint32_t epoch = (uint32_t)strtoul(argv[4], NULL, 10);
        uint32_t plen = uqr_mode_payload_bytes(mode);
        uint8_t payload[UQR_MAX_PAYLOAD];
        if (!hex_to_bytes(argv[3], payload, plen)) { fprintf(stderr, "Bad hex\n"); return 1; }
        static uint8_t rgb[UQR_IMG_RGB_BYTES];
        uint32_t ocp = 0u;
        int32_t rc = uqr_encode_plate(mode, payload, plen, epoch, rgb, &ocp);
        FILE *f = fopen(argv[5], "wb");
        if (!f) return 1;
        fwrite(rgb, 1u, UQR_IMG_RGB_BYTES, f);
        fclose(f);
        printf("{\"status\": %d, \"mode\": %u, \"payload_bytes\": %u, \"ocp_conflicts\": %u}\n", rc, mode, plen, ocp);
        return (rc == UQR_OK) ? 0 : 1;
    }

    if (argc == 5 && strcmp(argv[1], "--decode") == 0) {
        uint32_t mode = (uint32_t)strtoul(argv[2], NULL, 10);
        uint32_t epoch = (uint32_t)strtoul(argv[4], NULL, 10);
        static uint8_t rgb[UQR_IMG_RGB_BYTES];
        FILE *f = fopen(argv[3], "rb");
        if (!f) return 1;
        size_t nr = fread(rgb, 1u, UQR_IMG_RGB_BYTES, f);
        fclose(f);
        if (nr != UQR_IMG_RGB_BYTES) return 1;

        uint8_t dec[UQR_MAX_PAYLOAD];
        memset(dec, 0, sizeof(dec));
        UqrDecodeReport rep;
        double t0 = now_ms();
        int32_t rc = uqr_decode_plate(mode, rgb, epoch, dec, &rep);
        double dt = now_ms() - t0;

        printf("{\"status\": %d, \"mode\": %u, \"payload_bytes\": %u, \"finders\": %u, "
               "\"proj4\": %u, \"coons\": %u, \"rail_deflect_px\": %d, \"erased\": %u, \"healed\": %u, "
               "\"ocp_conflicts\": %u, \"daat20\": %u, \"sl2\": %u, \"pbit_slab_bytes\": %u, "
               "\"pbit_rewind_ok\": %u, \"min_zncc_q15\": %d, \"decode_ms\": %.3f, \"hex\": \"",
               rc, rep.mode, rep.payload_bytes, rep.finders_found,
               rep.used_projective_4pt, rep.used_coons_spline, rep.max_rail_deflect_px,
               rep.erased_shards, rep.healed_shards, rep.ocp_bank_conflicts,
               rep.daat20_verified, rep.sl2_verified, rep.pbit_slab_bytes, rep.pbit_rewind_ok,
               rep.min_cell_zncc_q15, dt);
        for (uint32_t i = 0u; i < rep.payload_bytes; ++i) printf("%02x", dec[i]);
        printf("\"}\n");
        return (rc == UQR_OK) ? 0 : 1;
    }

    fprintf(stderr, "Usage: %s [--selfcheck | --encode <mode> <hex> <epoch> <out.rgb> | --decode <mode> <in.rgb> <epoch>]\n", argv[0]);
    return 1;
}
