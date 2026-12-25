#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "h4d_biject256.inc"
#include "../swarmchamber/hyperglyph_4d_common.h"

static uint64_t fnv64(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (i * 8)) & 0xFFu;
        h *= 1099511628211ULL;
    }
    return h;
}

int main(void) {
    uint64_t digest = 1469598103934665603ULL;
    uint64_t rng = 0x48344430434F5245ULL;

    for (uint32_t i = 0; i < 4096u; i++) {
        H4DCoord32B c;
        rng = hg_mix64(rng + i); c.L0 = h4d_mod_1e18(rng);
        rng = hg_mix64(rng ^ 0x1111ULL); c.L1 = h4d_mod_1e18(rng);
        rng = hg_mix64(rng ^ 0x2222ULL); c.L2 = h4d_mod_1e18(rng);
        rng = hg_mix64(rng ^ 0x3333ULL); c.L3 = h4d_mod_1e18(rng);

        h4d_feistel w;
        w.l0[0] = (int64_t)c.L0; w.l1[0] = (int64_t)c.L1; w.l2[0] = (int64_t)c.L2; w.l3[0] = (int64_t)c.L3;
        const h4d_feistel orig = w;

        const H4DCoord32B ref_fwd = h4d_biject256_fwd(c);
        biject256(&w);
        if ((uint64_t)w.l0[0] != ref_fwd.L0 || (uint64_t)w.l1[0] != ref_fwd.L1 ||
            (uint64_t)w.l2[0] != ref_fwd.L2 || (uint64_t)w.l3[0] != ref_fwd.L3) {
            fprintf(stderr, "forward mismatch at %u\n", i);
            return 1;
        }
        digest = fnv64(digest, (uint64_t)(w.l0[0] ^ w.l3[0]));

        const H4DCoord32B ref_inv = h4d_biject256_inv(ref_fwd);
        biject256_back(&w);
        if ((uint64_t)w.l0[0] != ref_inv.L0 || (uint64_t)w.l1[0] != ref_inv.L1 ||
            (uint64_t)w.l2[0] != ref_inv.L2 || (uint64_t)w.l3[0] != ref_inv.L3 ||
            memcmp(&w, &orig, sizeof(w)) != 0) {
            fprintf(stderr, "reverse mismatch at %u\n", i);
            return 2;
        }
    }

    printf("%zu bytes, 4096 h4d_biject256 vectors, %016" PRIx64 ", returned\n",
           sizeof(h4d_feistel), digest);
    return 0;
}
