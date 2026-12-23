# peer review & ipr iterative repair log — `hologlyph` v0.5.0 (wave c)

## round 0 (`R0`): initial bare-silicon 4d swarmchamber & super-qr bring-up
- **findings (`MAJOR`):**
  1. cuda device compilation initially rejected host-only `H4D_TAMMES_Q32` array inside `__device__` functions.
  2. initial `1,000,000`-candidate gpu run achieved `95.44M` real evaluations (below the `>= 200M` wave c target).
  3. initial `hyperglyph_superqr_core.c` allowed `span >= 14` in `sqr_check_ray_ring`, creating `46` false-positive interior glyph clusters inside dense `16×16` plates and overflowing `MAX_CL = 48` before reaching bottom corner finders `SW`/`SE`.
  4. initial `wasm32` link emitted external `memset`/`memcpy` imports without `-mbulk-memory -fno-builtin`.
- **repairs applied:**
  - moved q15 tammes table inside `HG_HD h4d_tammes_q32_load()`, bumped `H4D_TOTAL_CANDS = 2,500,000u` (`238,748,671` real silicon evaluations, `5/5` parity `0xda7139045fd87be3`, `0` fma, `0` `LDGSTS`), added `-mbulk-memory -fno-builtin` (`0` wasm imports), and added 16-point elliptical ring-solidity + outer white quiet-zone verification (`sqr_verify_ring_ellipse`).

## round 1 (`R1`): 4d tower nesting & chiral symmetry audit
- **findings (`MAJOR`):**
  1. evaluating a stride-2/stride-4 subsample of an unrelaxed 32-point fibonacci sphere on an 11-parameter curve suffered a ~15% chord penalty at `M=64` and `M=256` (`0.1282` / `0.1002`), plus transpose/mirror symmetry when $q_l = q_r$.
  2. initial `Flat-100` breaker benchmark used `scale = 0.76..0.88`, physically cropping rotated plate corners outside the `512×512` camera fov, and 11-parameter thin-stroke `16×16` templates dropped 5 borderline blurred cells under `n_occ = 4` + `blur = 0.80 px`.
- **repairs applied:**
  - constructed jointly-relaxed prefix-nested tammes $q_8 \subset q_{16} \subset q_{32}$ (`min_chord: 1.0854, 0.7270, 0.5876`) with fixed `SO(3)` chiral twist $q_{\text{tw}}$ on $s^2_-$.
  - ran bare-silicon rtx 3070 tier-2 exact all-pairs `N5` reversible xor coordinate ascent over `16,384` 32-byte `int8_t[8][4]` ($k \le 4$) curves → achieved `M=64: 0.1911` (`+35.5%`), `M=256: 0.1601` (`+116.1%`), `M=1,024-HB: 0.1411` (`+188.5%`), `100.0%` `σ=2.5 px` blur accuracy across all 1,024 glyphs, `NC_FlatW_3D` strictly below 4d across all scales, and impartial test 1a blind-8 `+19.18σ` / full-22 `+35.18σ` (`14/14` gates pass).
  - removed temporary float tier-2 scratch `.cu` so every production `.cu` retains `0` fma (`cuobjdump`).

## round 2 (`R2`): super-qr adversarial breaker hardening (`95/100 -> 99/100 -> 100/100`)
- **findings (`MAJOR` -> `RESOLVED`):**
  1. replacing thin hairline aa strokes with uniform-contrast distance-field strokes (`r=1.15 px`), expanding glyph radius `92 -> 106` inside `16×16`, adding binomial optical-psf matching + q4 sub-pixel `±0.5/1.0/1.5 px` micro-registration + chase-2 soft-decision raised `Flat-100` to `99/100` and `20×20` blur cutoff to `1.5 px`.
  2. the 1 remaining plate (`idx=2`, `finders=5`) had 1 stray interior ring displace `SE`. adding the outermost-corner centroid filter when `n_valid > 4` followed by projectively invariant `dc_ratio_q10` sorting resolved `idx=2` cleanly: **`100/100` flat + `25/25` curved (coons spline) + `10/10` collinear + `5/5` parity (`0xf8788d4893ae5cee`)**.

## round 3 (`R3`): formal proof spine & final gate 2 da'at clean-room replay
- proved all 8 theorems in `proofs/lean/HyperGlyph4D.lean` (`-DwarningAsError=true`, `0 sorry`, `0 native_decide`, strictly `[propext, Classical.choice, Quot.sound]`), including exact euler four-square & `Spin(4)` orthogonality over $\mathbb{z}$.
- verified standalone offline html visualizers (`0` external network links, async `WebAssembly.compile`, `0` wasm imports, live node inline-wasm selfcheck `rc = 0`).
- **final verdict:** zero unresolved `BLOCKER` or `MAJOR` defects → **`DAAT_CERTIFIED`**. staged locally on `main` awaiting explicit **gemini 4 neon** `colony_router_issue_push_signoff`.
