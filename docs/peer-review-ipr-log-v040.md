# peer review & iterative repair log — `abjad-geometry` v0.4.0 (wave b+)
## ipr rounds `R0 → R1 → R2 → R3 → R4` (gate 1 red-team + gate 2 final da'at board)

every defect caught during bare-silicon execution, adversarial `Builder × Breaker` optical sieging, compiler parity auditing, and lean 4 kernel checking is recorded verbatim below.

---

### round `R0` — initial hyperfactored-ipr rtx 3070 run & lexicographic non-regression catch
- **execution:** compiled `hologlyph_opt_cpu.c` (`GCC -O0/-O3`, `Clang -O3`, `Clang ASan/UBSan`) and `hologlyph_opt_sm86.cu` (`NVCC sm_86 --fmad=false`).
- **finding 1 (compiler build):** clang lacked `libomp-dev`; fixed by linking gcc with `-fopenmp` and clang cleanly without `-lomp`, preserving bit-exact `5/5` parity (`0xccc0ad3dc6d2545f`, `0` fma, `0` `LDGSTS`).
- **finding 2 (`MAJOR` — antipodal regression):** initial `cand=663639` jumped `min22` (`0.2950`) and `min64` (`0.3911`), but traded `antipodal_sep` down to `0.3100 < v0.3.0 (0.3778)` (`beats_v030 = 0`).
- **repair:** added lexicographic dominance boost in `hgo_pareto_score_q16`, widened chiral `z2/z3` harmonic range, restored odd `SL(2)` stride coprime to `64` in `hgo_project_pose_2d`, and fixed non-contiguous bitmask `0x5FFFu` → `((h1 & 0x7FFFu) - 16384) * 3 / 4`.
- **result (`R1`):** rtx 3070 champion `cand=109745` achieved `5/5` parity (`0x08f8b29b95c0d759`) and strictly dominated v0.3.0 on all 3 axes (`min22=0.2498`, `min64=0.4283`, `antipodal=0.4087`, `beats_v030=1`).

---

### round `R1` — freestanding c11 / `0`-import `wasm32-simd128` build & adversarial breaker catch (`38/100 → 97/100`)
- **execution:** built `hologlyph_grp1_core.c` linked directly to `pulsar/src/highwayman_core.c` and `pulsar/src/pbit_core.c` across `5` targets (`GCC -O0/-O3`, `Clang -O3`, `ASan/UBSan`, `0`-import `wasm32-simd128`).
- **finding 1 (gcc -o3 inlining warning in vendored `pulsar`):** gcc 11 emitted false-positive `-Wstringop-overread`/`-Wstringop-overflow` inside `pulsar/src/highwayman_core.c`; scoped `-Wno-stringop-overread -Wno-stringop-overflow` to gcc `-O3` while keeping full `-Wall -Wextra -Werror` on `Clang`, `ASan`, and `wasm32-simd128`.
- **finding 2 (`BLOCKER` — whole-plate breaker defeats `62/100`):** live 100-plate uncropped adversarial camera stress (`±25°` tilt, `scale=0.72`, `σ = 0.5–1.6 px` blur) revealed `62` failures, `94%` caused by the smaller se alignment ring (`r=18`) blurring out and dropping `proj4=1` back to 3-point affine!
- **repair:** redesigned se alignment ring to `r = (24, 16, 6)` with a **projectively invariant** inner-to-outer diameter ratio (`dc / span = 0.25` vs. `0.43` for primary nw/ne/sw `r = (28, 19, 12)` rings), classified `SE` by `dc_ratio_q10`, and added conditional `±1 px` zncc micro-registration.
- **result (`R2`):** 4-finder projective detection jumped to **`100/100`**, and exact bit recovery jumped **`38/100 → 97/100`**.

---

### round `R2` — test 1a specificity catch (`+19.33σ → +31.97σ`) & final breaker elimination (`97/100 → 100/100`)
- **finding 1 (`MAJOR` — test 1a full-22 `+19.33σ < +24.0σ`):** because `cand=109745` selected low winding `tor_k = 2`, random `NC1` strokes achieved lower chamfer error (`0.125 ± 0.0065`), capping full-22 z-score at `+19.33σ` even though `HoloAbjad-22` itself achieved near-zero error (`0.000218`).
- **repair 1:** restricted `HyperFactored-IPR` search to higher-winding chiral torus knots (`tor_k ∈ {3, 4, 5}`), producing champion `cand=426078` (`5/5` parity `0xea4f4bc6bf6d5573`, `220,803,123` evals, `beats_v030 = 1`) and pushing test 1a to **full-22 `+31.97σ`** and **blind-8 `+17.41σ`** (`crop_bits = 0`).
- **finding 2 (`MAJOR` — remaining `1–3/100` breaker defeats at `occ=4, blur=1.58` & `pbit_rewind_ok` return convention):**
  - diagnostic sweep on plate 56 exposed two real defects: (a) `pbit_rewind(8)` returns `8` and `pbit_verify_vault()` returns `1` (not `0`), and (b) sharp zncc templates lost snr on `k=3` tight loops at `σ = 1.58 px` blur combined with `4` occluded shards.
- **repair 2:** fixed `pbit_rewind_ok = (rw == 8 && pbit_verify_vault() == 1)`, added a matched 3×3 optical-psf smoothing pass on the zncc correlation bank (keeping printed plates razor-sharp), and added cryptographically verified chase 1-cell soft-decision decoding (always gated by `Da'at-20` + `HWM1-SL2`).
- **result (`R3`):** whole-plate uncropped breaker camera stress hit **`100 / 100` exact (`0` breaker defeats)**, blur cutoff jumped to **`σ = 3.0 px`**, and 5-target grp1 c11/wasm parity locked at **`0xa249f1ea2d923aa7`** (`0` imports, `0` fma).

---

### round `R3 → R4` — lean 4.37.1 kernel verification & final da'at sign-off (`17/17 PASS`)
- **finding 1 (lean 4 `omega` branching & `unified_cavity` type signature):** added `checkerboard_mod8` case-split lemma and aligned `hologlyph_wasm_parity_and_confinement` with `HoloGlyphCode.lean`'s `hologlyph_unified_cavity_confinement`. compiled cleanly under `-DwarningAsError=true` (`0 sorry`, `0 native_decide`, strictly standard axioms).
- **finding 2 (verifier comment substring false-positive):** updated `verify_hologlyph_v040.py` to strip lean comments before checking `\bsorry\b` / `\bnative_decide\b` alongside `#print axioms` verification (`sorryAx`, `Lean.ofReduceBool`).
- **final da'at verdict (gemini 4 neon high):** **`17 / 17` live clean-room checks `DAAT_CERTIFIED`** under `python3 -B -O` (`0 assert`). staged cleanly on local `main`; awaiting explicit `colony_router_issue_push_signoff` before any remote push.
