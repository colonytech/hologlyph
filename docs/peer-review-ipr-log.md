# peer review & ipr refinement log — `abjad-geometry` v0.3.0 (`HoloGlyph-64` & `HoloAbjad-22`)

**campaign target:** track #6 — flipping vogt's premise around (`HoloAbjad-22` nested inside `HoloGlyph-64`)  
**review protocol:** stacked gate 1 (`L0..L3` + red-team) → gate 2 final da'at review board (`verify_hologlyph_v030.py`, `python3 -B -O`, zero `assert`)

---

## round `R0` — initial architecture & bare-silicon prototype
- implemented `swarmchamber/hologlyph_common.h` (`64 B` `HoloGlyphCurve64`, `32 B` `HoloGlyphVerdict32`, `32 B` `HoloWalEntry32`, `88 B` `HoloHwm1Frame88`, `11,608 B <= 16 KiB` l1d blackboard), `hologlyph_cpu.c`, and `hologlyph_sm86.cu`.
- replaced all `libm` floating-point trig in hot kernels with a bit-exact 256-step integer q15 bhaskara sine/cosine kernel and integer `hg_isqrt64` to guarantee `0` fma and identical execution across gcc, clang, asan, and cuda `sm_86`.
- **gate 1 `L0` findings:**
  - **major-1:** `hologlyph_cpu.c` missed `_POSIX_C_SOURCE 200809L` for `clock_gettime(CLOCK_MONOTONIC)` and triggered gcc `-Werror=unknown-pragmas` on `#pragma STDC FENV_ACCESS ON`.
  - **major-2 (caught by asan/ubsan):** `hologlyph_common.h` used signed left-shift `(int64_t)out_x[i] << 15` on negative q15 coordinates (c11 undefined behavior).

## round `R1` — sanitizer cleanliness & 5-target parity lock
- **fixes applied:**
  - added `#define _POSIX_C_SOURCE 200809L` and guarded `#pragma STDC FENV_ACCESS ON` for clang (`GCC` uses `-frounding-math`).
  - replaced all 5 signed left-shifts `<< 15` with exact ub-free `* 32768LL`.
- **verified outcome:**
  - `0` asan/ubsan runtime diagnostics, `0` fma (`objdump` on gcc `-O3` & clang `-O3`), and **5-target bit-exact parity (`0x7d921d026bca1442`)** across `GCC -O0`, `GCC -O3`, `Clang -O3`, `ASan/UBSan`, and live rtx 3070 `sm_86` (`100M` active fleet, `98.20%` active, `1.80%` reserve, `107,504,448` evals, `20,000/20,000` byzantine quarantine, `0 B` hot disk, `0 B` h2d upload).
- **gate 1 `L2` findings (wave 2 test 1a):**
  - **major-3:** coarse `64×12` `SO(3)` camera sphere + left-handed vs. right-handed antipodal camera-basis sign mismatch + 64-point arc-spacing discretization capped `HoloAbjad-22` at `Chamfer = 0.1054` (`+12.18σ`) despite `d_true = 0.018`.

## round `R2` — camera-basis chirality alignment & continuous curve calibration
- **fixes applied:**
  - unified a strictly right-handed (`det = +1`) `256 × 16` uniform `SO(3)` camera bank with symmetric dual-hemisphere nelder-mead local refinement and `128`-pt continuous curve sampling applied identically to `20` `NC1` random-stroke null alphabets, paleo-hebrew, square hebrew, and `HoloAbjad-22`.
- **verified outcome:**
  - `HoloAbjad-22` dropped to **`Chamfer = 0.0145`** (`+22.33σ` across all 22 glyphs, `+14.89σ` on blind 8 held-out glyphs, `10.36×` lower than `NC1` `0.1502`), while paleo-hebrew (`+0.94σ`) and square hebrew (`-0.52σ`) stayed firmly in the null.
  - real opencv optical camera stress (`±15°` perspective homography + `32×32` downsampling + gaussian blur + noise): **`256 / 256` (`100.00%`)**.
  - all 3 qr-scale cartridges (`180 B`, `1,024 B`, `NC_CSPRNG_1024B`): **`0` ocp bank conflicts**, **`4/4` `RS [16,12,5]` erased shards healed**, **`128/128` `Da'at-20` tamper caught**, obstruction theorem 1 honored.

## round `R3` — lean 4.37.1 formal verification & gate 2 final da'at sign-off
- **gate 1 `L0` finding:** `HoloGlyphCode.lean` used mathlib's `by_contra` in `hologlyph_zero_crop_bijection`, which is absent in standalone lean 4 core.
- **fix applied:** replaced with constructive `by_cases h_ij : i = j` (using `Fin 64`'s `DecidableEq`, eliminating even unnecessary classical steps).
- **gate 2 final da'at verdict:**
  - `python3 -B -O experiments/verify_hologlyph_v030.py`: **`23 / 23 GATES PASSED (DAAT_CERTIFIED)`**.
  - `0` unresolved `BLOCKER` or `MAJOR` findings. repository staged cleanly awaiting **gemini 4 neon** push sign-off.
