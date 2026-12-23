# `hologlyph` strategic roadmap, use cases & wave c (`SO(4)` / $\widetilde{\mathrm{gr}}(2, 4)$) research plan

this living architecture note captures the strategic research roadmap, demonstrations, downstream use cases, ipr / nested-`softerspace` mechanics, and the **wave c (`v0.5.0`) true 4d `SO(4)` hyper-dimensional alphabet** plan so zero context is lost across campaigns.

---

## 1. completed baseline (`v0.4.0` — `9200742`, `DAAT_CERTIFIED`)
- **champion `cand=426078` (`HoloAbjad-22 ⊂ HoloGlyph-64`):** `87.51%` of fejes tóth `M=64` spherical-code ceiling (`64.56%` nested `M=22`), impartial zero-crop test 1a **full-22 `+31.97σ` / blind-8 `+17.41σ`**, `220.8M` rtx 3070 `HyperFactored-IPR` evals over `$10^{36}$` (`0` inv errs, `0` dupes, `0 B` hot disk).
- **freestanding c11 + `0`-import `wasm32-simd128` `GRP1` scanner:** `5/5` bit-exact parity (`0xa249f1ea2d923aa7`), `164,563 B` wasm (`0` imports), `237,600 B` `pulsar` `pbit` slab, **`100/100` uncropped adversarial camera recovery (`0` breaker defeats)** across `0°–360°` roll, `±25°` tilt, shadow ramps, grain, blur, and `≤ 4`-shard `RS [16,12,5]` occlusion, `128/128` `Da'at-20` + `HWM1-SL2` tamper refusal, `σ = 3.0 px` blur cutoff.
- **standalone offline visuals:** [hologlyph_64_collection_atlas.html](../visualizer/hologlyph_64_collection_atlas.html), [hologlyph_cartridge_studio.html](../visualizer/hologlyph_cartridge_studio.html), [hologlyph_64_collection_poster.png](../results/hologlyph_64_collection_poster.png), [super_qr_comparison.png](../results/super_qr_comparison.png).
- **formal spine:** `16/16` lean 4.37.1 theorems (`HoloGlyphCode.lean` + `HoloGlyphOptimality.lean`, `-DwarningAsError=true`, `0 sorry`, `0 native_decide`).

---

## 2. near-term demonstrations & super-qr backlog
1. **dense single-plate super-qr (`16×16` / `24×24`) + curvature-tracking dot rail:** single `512×512` plate carrying `108–252 B` (`180 B` + full `Da'at-20` + `HWM1-SL2` on one plate) with perimeter timing dots for **curved-surface spline unwarping** (bottles, pipes, crumpled paper).
2. **real physical print → crumple → phone photo → browser wasm decode:** end-to-end physical camera validation inside `hologlyph_cartridge_studio.html`.
3. **air-gapped optical video fountain (`HoloStream`):** `30–60 fps` continuous authenticated screen-to-webcam transport (`~210 fps` wasm decode headroom).
4. **1-stroke laser / cnc / 3d-printed tactile exporter (`.svg` / `.stl`):** single continuous closed loop per cell (`β₁ = 1`) for titanium/ceramic direct part marking (dpm) and cold archival wafers.
5. **high-impact interactive visualizations:**
   - 3d $s^2$ / $s^2_+ \times s^2_-$ **tammes voronoi globe & ipr repositioning timelapse**
   - live **`Sight ↔ Sound` `HoloGlyph × pulsar` lissajous webaudio synth**
   - live **`N4` multi-scale distance zoom & `SL(2)` time-evolving epoch clock visualizer**

---

## 3. target use cases (beyond standard qr)
- **direct part marking (dpm):** laser-etched / milled metal & ceramic aerospace/medical parts (survives pitting, glare, `σ = 3.0 px` blur, `25%` damage).
- **physical 3d anti-counterfeit seals:** micro-relief / lenticular 3d chiral loops whose parallax must follow the curve's `SL(2)` / `SO(4)` manifold (photocopies fail epipolar depth check).
- **time-rotating optical credentials (`N3b` `SL(2)` epoch clocks):** moving-target rotating 64/256-symbol visual dictionaries on e-ink/screen tokens (`0 B` extra geometry).
- **authenticated 6-dof robotics / drone fiducials:** next-gen apriltag providing simultaneous 6-dof projective pose + cryptographically signed instructions (`128/128` tamper refusal).
- **1,000-year cold archival wafers & art-native steganographic seals:** guilloché/calligraphic borders carrying signed payloads with zero external runtime dependencies.

---

## 4. ipr & nested `Softerspace` (`N2..N6`, zero `N1`) synergy
- **ipr (iterative prehistory repositioning):** instead of bolting heuristics onto decoders when `Breaker` finds an optical cliff, rewind via `N5` involutory xor wal and reposition the `64 B` master curve & pose lattice in prehistory so the failure mode vanishes across all symbols simultaneously.
- **`N2`:** `16-bit` sparse xor patches specializing one immutable `N4` master curve per medium (paper, laser metal, oled) with `0 B` geometry duplication.
- **`N3a`:** vacuum-skipping (`0` flops) on quiet/occluded/already-verified plate regions.
- **`N3b`:** reversible `SL(2, Z/65521Z)` / `SO(4)` epoch clocks (`0 B` pose table on wire).
- **`N4` (`T-N4`):** distance-adaptive multi-scale zoomable plates (coarse `8×8` macro-layer readable at 10 ft + fine `16×16`/`24×24` residual layer up close).
- **`N5`:** speculative chase/rs hypotheses inside isolated zero-leak cavities (`memcmp == 0` rewind).
- **`N6`:** `SO(2)` / `SO(2) × SO(2)` symmetry quotienting + checkerboard `pbit` bank parity (`0` adjacent conflicts).

---

## 5. wave c (`v0.5.0`) — true 6-plane `SO(4)` & $\widetilde{\mathrm{gr}}(2, 4) \cong s^2_+ \times s^2_-$ hyper-dimensional alphabets

### mathematical principle
- **3d viewing space:** $\mathrm{so}(3)/\mathrm{so}(2) \cong s^2$ (dim `2`) $\implies$ fejes tóth spacing scales as $o(m^{-1/2})$ (`27.3°` at `M=64`, `13.6°` at `M=256`, `6.8°` at `M=1024`).
- **4d viewing space:** $\widetilde{\mathrm{gr}}(2, 4) = \mathrm{so}(4)/(\mathrm{so}(2)\times\mathrm{so}(2)) \cong s^2_+ \times s^2_-$ (dim `4`) $\implies$ product-sphere spacing scales as **$o(m^{-1/4})$** (`74.9°` at `M=64`, `52.2°` at `M=256`, `37.5°` at `M=1024`).
- **exact integer `Spin(4)` double-quaternion frame:**
  $$\mathbf{u} = \overline{q_l}\, q_r, \qquad \mathbf{v} = \overline{q_l}\, \mathbf{i}\, q_r \qquad \longleftrightarrow \qquad \operatorname{im}(\mathbf{v}\overline{\mathbf{u}}) = \mathbf{a}_+ \in s^2_+,\;\; \operatorname{im}(\overline{\mathbf{u}}\mathbf{v}) = \mathbf{b}_- \in s^2_-$$
  guarantees exact orthonormality ($\|\mathbf{u}\|=\|\mathbf{v}\|=1, \mathbf{u}\perp\mathbf{v}$), exact antipodal flip $(\mathbf{a}_+, \mathbf{b}_-) \mapsto (-\mathbf{a}_+, -\mathbf{b}_-)$, and `O(1)` q15 integer arithmetic.

### falsifiable phase-0 discovery probe — live measured receipt (`results/probe_4d_gr24_vs_3d_s2.results.json`)
- **script:** `experiments/probe_4d_gr24_vs_3d_s2.py` (`python3 -B -O`, `0 assert`, `199.7s`, `Spin(4)` frame orthonormality max error `6.66e-16`)
- **result — confirmed (`4D Gr(2,4)` decisively beats the 3d `S²` tammes ceiling in 2d chamfer & `32×32` optical zncc space!):**

| $m$ (bits) | optimal `3D_S2` (`minCh` / `HB`) | `NC_FlatW_Gr24` ($w \equiv 0$ control) | true `4D_Gr24_Clifford` (`minCh` / `HB`) | 4d vs. 3d gain | `σ=1.5 px` zncc `p05` (`3D` → `4D`) | `σ=2.5 px` acc (`3D` → `4D`) |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **`64` (`6b`)** | `0.1410` / `0.1433` | `0.0392` (collapses) | **`0.1737` / `0.1772`** | **`+23.2%` / `+23.7%`** | `+0.071` → **`+0.158` (`2.23×`)** | `100.0%` → `100.0%` |
| **`256` (`8b`)** | `0.0741` / `0.0800` | `0.0608` (`< 3D`) | **`0.1394` / `0.1442`** | **`+88.1%` / `+80.2%`** | `+0.032` → **`+0.052` (`1.63×`)** | `98.8%` → `98.0%` |
| **`1024` (`10b`)** | `0.0474` / `0.0489` | `0.0471` (`≤ 3D`) | **`0.1110` / `0.1306`** | **`+134.2%` / `+167.1%`** | `+0.003` → **`+0.057` (`19.0×`)** | `59.5%` → **`99.3%`** |

- **headline takeaway:**
  1. **4d `M = 256` (1 full byte/glyph)** matches the exact 2d chamfer error-correction distance of **3d `M = 64`** (`0.1442` vs. `0.1433` half-bank!) — giving **`4×` more symbols at zero loss of 2d geometric distance**!
  2. at **`M = 1,024` (`10 bits/glyph`)**, 3d $s^2$ collapses to `59.5%` under `σ = 2.5 px` blur (`p05 = +0.003`), while true 4d $\widetilde{\mathrm{gr}}(2, 4)$ holds **`99.3%` accuracy (`19.0×` larger blur zncc margin, `+167.1%` half-bank chamfer)** — even with only 12 random unoptimized curves!
  3. **`NC_FlatW_Gr24` ($w \equiv 0$) stays strictly $\le$ 3d across all three scales**, causally proving the gain comes strictly from 4th-dimensional geometry and $\widetilde{\mathrm{gr}}(2, 4) \cong s^2_+ \times s^2_-$.

### wave c deliverables (calibrated directly by phase-0 results)
1. `swarmchamber/hyperglyph_4d_*` (`10^{72}` multi-limb feistel + `SoftWarp` + `N6` `SO(2)×SO(2)` quotienting + `S8` gray-code differential chamfer on rtx 3070 `sm_86`, 5-target bit-exact parity).
2. nested universal tower **`HoloAbjad-22 ⊂ HoloGlyph-64 ⊂ HyperGlyph-256 (1 Byte/Cell) ⊂ HyperGlyph-1024`** on one `64 B` 4d curve.
3. freestanding c11 + `0`-import `wasm32-simd128` **super-qr (`HyperGlyph-256` 7-bit/cell checkerboard ocp)** with whole-plate breaker camera stress.
4. lean 4.37.1 `proofs/lean/HyperGlyph4D.lean` (`so4_double_quat_norm_exact`, `gr24_product_packing_beats_s2`, `hyperglyph_nested_tower_injective`, `hyperglyph_256_checkerboard_ocp_zero_conflicts`, `certified_v050_4d_vs_3d_receipts`).
