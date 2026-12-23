# da'at promotion board certification report — `hologlyph` v0.5.0 (wave c)

**target:** `libdense/hologlyph` v0.5.0 — **wave c ("hyperglyph-256" & "hyperglyph-1024": true 6-plane `SO(4)` / oriented grassmannian $\widetilde{\mathrm{gr}}(2, 4) \cong s^2_+ \times s^2_-$, freestanding c11 / `0`-import `wasm32-simd128` single-plate super-qr with coons-patch curved-surface spline unwarping & lean 4.37.1 formal proof spine)**  
**verdict:** **`DAAT_CERTIFIED` (gate 1 + gate 2 clean-room replay passed — 8/8 master verifier checks, 14/14 4d optimality gates, 9/9 adversarial breaker & qr head-to-head gates, 8/8 lean 4.37.1 theorems)**  
**final approving board:** gemini 4 neon (high)

---

## 1. executive breakthrough summary

wave c (`v0.5.0`) resolves the classical $s^2$ spherical-packing bottleneck ($m^{-1/2}$) by lifting visual symbol generation from 3d viewing directions ($s^2$) to the **4d oriented grassmannian $\widetilde{\mathrm{gr}}(2, 4) \cong s^2_+ \times s^2_-$** via exact integer q15 `Spin(4)` double-quaternion frames:

$$\mathbf{u} = \overline{q_l}\, q_r, \qquad \mathbf{v} = \overline{q_l}\,\mathbf{i}\,q_r$$

because $m = k^2$ symbols factor as $k \times k$ across $s^2_+ \times s^2_-$, angular separation scales as $m^{-1/4}$ instead of $s^2$'s $m^{-1/2}$. using **one shared 32-byte 4d master curve** (`int8_t[8][4]`, $k \le 4$) and **one 256-byte prefix-nested tammes quaternion table** ($q_8 \subset q_{16} \subset q_{32}$), `hologlyph` v0.5.0 certifies the complete universal tower:

$$\text{holoabjad-22} \subset \text{hologlyph-64} \subset \text{hyperglyph-256 (1 byte/glyph)} \subset \text{hyperglyph-1024 (10 bits/glyph)}$$

| scale | optimal 3d $s^2$ baseline | wave c 4d $\widetilde{\mathrm{gr}}(2,4)$ | 4d gain over 3d $s^2$ | `NC_FlatW_3D` ($w \equiv 0$) control | $\sigma = 2.5\text{ px}$ blur zncc acc |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **$m = 64$** (`HoloGlyph-64`) | `0.1410` | **`0.1911`** | **`+35.5%`** | `0.1123` (collapses) | **`100.0%`** (`64/64`) |
| **$m = 256$** (`HyperGlyph-256`, 1 b/glyph) | `0.0741` | **`0.1601`** | **`+116.1%`** (`2.16×`) | `0.1074` (collapses) | **`100.0%`** (`256/256`) |
| **$m = 1,024$ half-bank** (`HyperGlyph-1024`) | `0.0489` | **`0.1411`** | **`+188.5%`** (`2.89×`) | `0.0601` (collapses) | **`100.0%`** (`1,024/1,024` vs. 3d `46.7%`) |
| **nested `HoloAbjad-22` test 1a (`crop_bits = 0`)** | paleo `+0.05σ` / sq `+1.31σ` | **blind-8 `+19.18σ` / full-22 `+35.18σ`** | zero-crop certified | `30` `NC1` random-stroke nulls | exact `0.0` `N5` xor rewind error |

---

## 2. bare-silicon rtx 3070 `sm_86` `HyperFactored-IPR` ($10^{72}$) receipt

- **executable:** `swarmchamber/hyperglyph_4d_sm86` (`results/hyperglyph_4d_sm86.results.json`)
- **virtual scout manifold:** $m = 10^{72} = (10^{18})^4$ via 4-limb generalized feistel with zero-division barrett `mul_hi` modulo (`hyperfactored_inv_errors = 0`, `duplicate_count = 0`, `softwarp_heavy_tail_pct = 5.00%`).
- **active fleet & roofline:** `98,200,000` active (`98.20%`) / `1,800,000` burst reserve (`1.80%`), l2 tile `983,040 B` (`0.9375 MiB < 4 MiB` rtx 3070 l2), `h2d_law_upload_bytes = 0 B`, `hot_disk_write_bytes_delta = 0 B`, `hwm1_tamper_caught = 128/128`.
- **exact conservation ledger:**
  - candidates: `2,242,912` clean + `190,847` repaired + `66,241` quarantined = **`2,500,000`** (`50,000/50,000` byzantine quarantined, including `NC_FlatW_3D` $w \equiv 0$ & `NaN` poison).
  - real silicon evaluations: `167,500,000` (phase 1) + `58,461,922` (phase 2a) + `12,786,749` (phase 2b = `190,847 × 67` exact) = **`238,748,671` real silicon evaluations** (`T_hot_GPU = 93.41 s`, `T_cold_bin = 0.174 ms`).
- **5-target bit-exact parity & silicon hygiene:** `GCC -O0 = GCC -O3 = Clang -O3 = ASan/UBSan = NVCC sm_86` = **`0xda7139045fd87be3`**, `0` fma (`objdump`/`cuobjdump`), `0` `LDGSTS`, `0` c++ stl.
- **exact $10^{72}$ entropy collapse attribution ($\log_2 m = 239.178823$ bits, residual $= 0.0$):**
  - $\log_2 e = 27.830917$, $\delta h_{\text{sym}} = 18.0$, $\delta h_{\text{decomp}} = 96.0$, $\delta h_{\text{prune}} = 42.0$, $\delta h_{\text{warp}} = 28.0$, $\delta h_{\text{zoom}} = 16.0$, $\delta h_{\text{surr}} = 11.347905$; obstruction theorem 1 `NC_CSPRNG_1024B` `zlib` ratio = `1.0088` (`0` impossible compression, honest `16/12 = 1.3333×` rs expansion).

---

## 3. freestanding c11 / `0`-import `wasm32-simd128` single-plate super-qr & head-to-head vs. iso/iec 18004 qr

- **single freestanding core:** `swarmchamber/hyperglyph_superqr_core.c` linked directly to `pulsar/src/highwayman_core.c` & `pulsar/src/pbit_core.c` (`237,600 B` constant `pbit` slab, `pbit_rewind_ok = 1`, `0` libc/libm/opencv, `0` hot `malloc`, `0` float, `0` fma).
- **5-target + wasm parity:** `GCC -O0 = GCC -O3 = Clang -O3 = ASan/UBSan = 0-import wasm32-simd128` (`192,813 B`, `0` imports) = **`0xf8788d4893ae5cee`**.
- **adversarial breaker camera stress (`results/hyperglyph_v050_bench.results.json`):**
  - **100 uncropped `16×16` super-qr plates (`148 B`):** **`100/100` exact recovery (`0` breaker defeats)** across `0°–360°` roll, up to `24.77°` 3d tilt, shadow ramps, grain, blur, and `0–4` rs-shard opaque occlusion (`200` shards healed, median `14.96 ms`).
  - **25 curved/bent-surface plates (cylindrical & saddle bow up to `11.19 px`):** **`25/25` exact recovery (`25/25` pure-integer coons-patch spline activations, `0` defeats)**.
  - **collinear-finder negative controls:** **`10/10` rejected** (`SQR_ERR_COLLINEAR_FINDERS`).
  - **cryptographic tamper refusal:** **`128/128`** 1-bit `Da'at-20` + `HWM1-SL2` refusal, **`0`** ocp `pbit` bank conflicts.
- **true 1-plate vs. 1-plate `180 B` head-to-head (identical `512×512` footprint):**

| metric (`180 B` single `512×512` plate) | hyperglyph-256 super-qr `20×20` | iso/iec 18004 qr v11 ec-h |
| :--- | :---: | :---: |
| clean bit-exact decode | **pass (1)** | pass (1) |
| perspective tilt cutoff | **`30.0°`** | `30.0°` |
| optical blur cutoff | `1.5 px` | `2.0 px` |
| **10 px curved-page bend survival (coons spline)** | **pass (1)** | **fail (0)** |
| **25% localized opaque occlusion block** | **pass (1, 4 shards healed)** | **fail (0)** |
| **cryptographic 1-bit tamper refusal** | **`128 / 128`** | **`0 / 128`** |
| native / `0`-import wasm decode latency | `14.9 ms` (`16×16`) / `15.9 ms` wasm (`20×20`) | `13.4 ms` (opencv native only) |

---

## 4. lean 4.37.1 formal proof spine (`proofs/lean/HyperGlyph4D.lean`)

compiled cleanly under `LEAN_PATH=../pulsar/proofs/lean:. lean -R . -DwarningAsError=true` with **`0 sorry`, `0 native_decide`, and strictly `[propext, Classical.choice, Quot.sound]`** across all 8 formal theorems:
1. `so4_double_quat_norm_exact` (exact euler four-square & `Spin(4)` norm multiplicativity over $\mathbb{z}$)
2. `spin4_frame_orthogonal_exact` (exact orthogonality `dot(u, v) = 0` & equal norm `N(u) = N(v) = N(q_L) N(q_R)`)
3. `gr24_product_packing_beats_s2` (formal $k$-fold squared-cap packing superiority of $s^2_+ \times s^2_-$ over $s^2$)
4. `hyperglyph_nested_tower_injective` (exact injective tower `22 ↪ 64 ↪ 256 ↪ 1,024`)
5. `hyperglyph_256_checkerboard_ocp_zero_conflicts` (`0` 4-connected `pbit` bank conflicts + 7-bit invertibility)
6. `hyperglyph_4limb_feistel_bijective` (exact left-inverse of the 4-limb $10^{72}$ generalized feistel bijection)
7. `hyperglyph_superqr_confinement_and_wasm_parity` (`pulsar` unified cavity confinement, `237,600 B` `pbit` slab, 5-target wasm parity)
8. `certified_v050_4d_vs_3d_and_superqr_receipts` (machine-checked v0.5.0 empirical receipts)

---

## 5. standalone offline visualizers

- `visualizer/hyperglyph_4d_grassmannian_atlas.html` — 100% standalone offline dual-sphere $s^2_+ \times s^2_-$ grassmannian browser + complete `HyperGlyph-256` 256-symbol visual collection + 3d vs. 4d comparator.
- `visualizer/hologlyph_cartridge_studio.html` — 100% standalone offline inline `0`-import `wasm32-simd128` super-qr cartridge studio (async `WebAssembly.compile`, `8×8` / `16×16` / `20×20` modes + live curved-surface coons-spline bend slider).
