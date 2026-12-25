# campaign brief: `HoloGlyph-64` verified optical cartridge & publication visual materials for `HyperFactored-IPR`

**target repositories:**
- producer / campaign workspace: `.` (`HoloGlyph-64` & `HoloAbjad-22`, `v0.4.0` `DAAT_CERTIFIED`)
- consumer publication repo: `../hyperfactored-ipr` (`HyperFactored-IPR v1.0.0`, apache-2.0)

**mission objective:**
run reproducible bare-silicon and verification campaigns inside `.` to produce a **100% genuine, round-trip-decoded, cryptographically verified bundle of `HoloGlyph-64` (`GRP1`) optical cartridges, geometric datasets, archival vector svgs, stress-test renders, and an offline wasm receipt verifier**. every visual artifact returned in this bundle will be handed directly to a downstream visual design & typography pass (dense-plates archival publication aesthetic) for integration into the `HyperFactored-IPR` zenodo preprint and companion showcase materials.

---

## 1. hard scientific & engineering constraints (non-negotiable)

1. **zero decorative / fake glyphs:** every `HoloGlyph-64` cartridge produced must be encoded by the real freestanding iso c11 / `wasm32-simd128` encoder (`swarmchamber/hologlyph_grp1_core.c` + `hologlyph_grp1_cli`) and **round-trip decoded bit-identically (`status == 0`, `daat20 == 1`, `sl2 == 1`, `pbit_rewind_ok == 1`)** by both native `hologlyph_grp1_gcc_o3` and `wasm/hologlyph_grp1.wasm` — **including after pdf-to-raster conversion (`pdftoppm -r 140` and `-r 300`)**.
2. **pure-softspace & binary hygiene:** preserve `0` fma (`-ffp-contract=off` / `--fmad=false`), `0` turing `sm_75` `LDGSTS`, `0` c++ stl in `.cu`, `0` hot heap allocations, `0` `wasm32` imports, and `0` `assert`-gated checks in python scripts (every verifier must run cleanly under `python3 -B -O`).
3. **zero sabotage / exact provenance:** every number, coordinate, zncc score, chamfer distance, fejes tóth packing ratio, and parity digest exported to json or svg must be computed directly from live binaries and primary receipts (`results/hologlyph_opt_sm86.results.json`, `results/hologlyph_v040_bench.results.json`, `results/hologlyph_64_catalog.json`, and `hyperfactored-ipr/receipts/*.json`). zero hand-typed approximations.
4. **pdf-safe vector svg discipline:**
   - pure ascii svg output (`xmlcharrefreplace` for mathematical symbols).
   - **zero** `<text paint-order="stroke">` or text `stroke` attributes (prevents chromium from emitting invisible duplicate pdf text glyphs).
   - **zero** em dashes (`—`) and **zero** internal workspace paths (`local-home-paths`) in exported svgs, json manifests, or public-facing html tools.
   - dual palette support: **archival light (dense-plates)** for white/parchment print pdfs and **studio dark** for web/poster showcases.
5. **no repository pushes:** do not run `git push` or `dev-git.sh push`. stage all outputs cleanly inside `results/hyperfactored_visual_bundle/` with a sha-256 manifest for review.

---

## 2. canonical `HyperFactored-IPR v1.0.0` optical receipt payload

derive a deterministic, publicly auditable **16-byte (`128-bit`) cryptographic commitment** (`hex16`) representing the `HyperFactored-IPR v1.0.0` apache-2.0 release:

```json
{
  "project": "HyperFactored-IPR",
  "version": "1.0.0",
  "license": "Apache-2.0",
  "org": "aquarius lab",
  "author": "Merlin Numa",
  "repo": "https://git.colony.technology/hyperfactored-ipr",
  "parity_digests": {
    "softdeck_gpu_cpu": "0x545ea792c6bc2b46",
    "softdeck_wasm32": "0x6f13c6bc918e0630",
    "selfheal_r7": "0xa307b238599d2a51",
    "coevolve_r8": "0xa51f3695b3dfd298",
    "unified_r9": "0xaa163924eea5237c"
  }
}
```

- serialize with canonical compact sorted-key json (`separators=(",", ":")`, `sort_keys=True`, utf-8).
- compute `commitment_sha256 = SHA-256(canonical_json)` and take `hex16 = commitment_sha256[:32]` (first 16 bytes) with a fixed public `epoch` (e.g., `epoch = 20261222`).
- record the exact canonical json, full `SHA-256`, `hex16`, and `epoch` in `results/hyperfactored_visual_bundle/receipt_commitment.json` so any independent third party can recompute `hex16` from the paper's table 9.2 parity digests and match it bit-for-bit against the decoded `HoloGlyph-64` plate.

---

## 3. dense-plates archival palette (required for print/pdf assets)

all light-mode archival visual materials must use the exact aquarius lab dense-plates palette so downstream visual layout integrates seamlessly onto white (`#FFFFFF`) and cover parchment (`#E9E2D2`) pages:

| token | hex | role |
| :--- | :--- | :--- |
| `PAGE_WHITE` | `#FFFFFF` | outer svg background on interior pages |
| `COVER_PARCHMENT` | `#E9E2D2` | warm cover parchment |
| `PLATE_FIELD` | `#EFE9D9` | framed archival plate field |
| `PANEL_IVORY` | `#F8F4EA` | inner specimen / chart card fill |
| `INK_PRIMARY` | `#1C1A16` | obsidian glyph strokes (near camera / foreground) |
| `INK_SECONDARY` | `#292720` | double-hairline outer frame & primary labels |
| `INK_MUTED` | `#645F55` | depth-far stroke tint & captions |
| `SAND_RULE` | `#C6BEAA` | fine gridlines & subtle dividers |
| `MOSS` | `#2F4F45` | primary semantic highlight (certified / winner) |
| `BLUE` | `#2B5591` | secondary highlight (even parity banks / geodesics) |
| `UMBER` | `#7D6A3E` | tertiary accent (inner hairline / finder rings / nested holoabjad-22 highlight) |
| `OCHRE` | `#AA7323` | warm contrast accent (odd parity banks / heat peaks) |
| `RUST` | `#9E4238` | adversarial / tamper / breaker stress indicator |

typography tokens:
- serif: `'TeX Gyre Pagella','P052','Palatino Linotype',Palatino,Georgia,serif`
- mono: `'Noto Sans Mono','Liberation Mono','DejaVu Sans Mono',monospace`

---

## 4. required campaign runs & deliverables (`5` workstreams)

stage all deliverables inside `./results/hyperfactored_visual_bundle/`.

### campaign 1 — print-polarity & pdf-raster optical certification (`GRP1` light-on-dark + dark-on-parchment)
current `hologlyph_grp1_core.c` encodes bright strokes on a black ground (`255` ink on `0` background). print publications render dark archival ink (`#1C1A16`) on warm parchment (`#EFE9D9` / `#FFFFFF`).
- **task:**
  1. encode the canonical `HyperFactored-IPR v1.0.0` `hex16` payload via `hologlyph_grp1_gcc_o3 --encode <hex16> 20261222`.
  2. render **both** a crisp vector svg (`cartridge_colophon_dense_plates.svg`) and high-res raster pngs (`cartridge_colophon_dense_plates_300dpi.png`, `cartridge_colophon_dark_300dpi.png`) from the exact encoded cell symbols, 3 corner finders, and `v5` orientation dots — using **true depth-modulated stroke width/ink** on `#EFE9D9` / `#F8F4EA` archival ground.
  3. **mandatory closed-loop print stress campaign:**
     - render `cartridge_colophon_dense_plates.svg` through headless chromium into a test pdf at target colophon print size (`2.2in × 2.2in` and `2.8in × 2.8in`), rasterize back via `pdftoppm -png -r 140` and `-r 300`, convert to grayscale (testing both auto-polarity inversion `255 - gray` and raw luminance normalization), and decode via **both** `hologlyph_grp1_gcc_o3 --decode` and `wasm/hologlyph_grp1.wasm`.
     - run a **100-plate adversarial camera/print stress sweep** on the dense-plates light-mode render (0°–360° roll, ±25° perspective tilt, gaussian blur up to `3.0 px`, paper shadow gradients, paper grain noise, and 4-shard ink smudges/occlusions).
     - **pass gate:** `100/100` bit-exact recovery (`0` breaker defeats, `min_zncc_q15` logged, `daat20 == 1`, `sl2 == 1`, `ocp_conflicts == 0`, and `128/128` 1-bit tamper refusal). if light-mode print contrast drops `min_zncc_q15` near margin, tune stroke width and corner-finder ring contrast via an ipr micro-sweep until `min_zncc_q15` matches or exceeds the dark-mode baseline!
- **outputs:**
  - `01_cartridge/cartridge_colophon_dense_plates.svg` (pure vector, print-ready)
  - `01_cartridge/cartridge_colophon_dense_plates_300dpi.png`
  - `01_cartridge/cartridge_colophon_dark_300dpi.png`
  - `01_cartridge/cartridge_colophon_512x512.raw`
  - `01_cartridge/print_decode_certification.json` (exact zncc, decode latency, 140/300 dpi pdf round-trip proof, 100/100 adversarial pass receipt)

### campaign 2 — 4d→3d→2d chiral manifold & tammes packing geometry dataset (for impressive hero visuals)
to let downstream visual designers craft extraordinary illustrations (3d exploded projections, spherical tammes packing diagrams, and dense-plate geometric figures) **with 100% mathematical fidelity to `cand=426078`**:
- **task:**
  1. export the exact certified 4d→3d master chiral curve (`cand=426078`, `tor_k=3`, `N=256` high-res curve samples `(t, x, y, z, w)` plus tangent/curvature/torsion) and all 64 optimal `SO(3)` camera viewing axes `(az, el, u, v, n)` on $s^2$.
  2. compute exact spherical voronoi cells on $s^2$ around the 64 viewing poles (and highlight the nested 22 `HoloAbjad-22` poles `(3*k) % 64`), plus the exact nearest-neighbor chamfer separation graph (`NN32`, `min22=0.2302`, `min64=0.3067`, `antipodal=0.3838`, `87.51%` of the fejes tóth `M=64` upper bound).
  3. generate clean, publication-ready vector svg primitives (layered groups `<g id="...">` so a visual designer can re-style or composite them cleanly):
     - `chiral_curve_3d_orthographic_views.svg` (3 orthographic + 1 isometric depth-shaded projection of the single `64 B` master 3d curve)
     - `tammes_sphere_64_poles.svg` (equatorial + polar lambert/orthographic projection of $s^2$ showing all 64 viewing axes, great-circle separation arcs, and nested 22 gold-ringed poles)
     - `one_curve_to_sixtyfour_glyphs_exploded.svg` (hero exploded schematic showing the central 3d chiral knot projecting along 8 representative viewing rays into 8 crisp 2d glyph projections with exact `(az, el)` labels and depth-tapered ink strokes)
- **outputs:**
  - `02_geometry/master_curve_cand426078_geometry.json` (full high-res 4d/3d points, 64 `SO(3)` frames, spherical voronoi polygons, chamfer matrix)
  - `02_geometry/chiral_curve_3d_orthographic_views.svg`
  - `02_geometry/tammes_sphere_64_poles.svg`
  - `02_geometry/one_curve_to_sixtyfour_glyphs_exploded.svg`

### campaign 3 — dense-plates archival `HoloGlyph-64` specimen plate (light & dark editions)
the existing `hologlyph_64_collection_poster.png` is dark-mode neon. produce a museum-grade **dense-plates archival edition** of the complete 64-symbol alphabet (`8×8` grid) suitable for a standalone plate v / appendix plate or companion poster:
- **task:**
  1. render all 64 symbols from `cand=426078` onto `#EFE9D9` / `#F8F4EA` archival parchment with crisp double-hairline `#292720` framing, depth-tapered ink strokes (`#1C1A16` near camera fading smoothly to `#7D6A3E` far depth), muted bank color coding (`#2B5591` / `#2F4F45` for even parity banks 0–3, `#7D6A3E` / `#AA7323` for odd parity banks 4–7), and refined umber double-borders marking the 22 nested `HoloAbjad-22` symbols.
  2. emit both full-detail poster (`3200×3720` png + pure vector svg) and a compact **preprint-width (`960×560` or `960×1040`) archival specimen plate** legible at us letter print scale (`100%` legible labels, zero overlapping glyphs, zero text-stroke duplication).
- **outputs:**
  - `03_specimen/hologlyph_64_dense_plates_poster.svg`
  - `03_specimen/hologlyph_64_dense_plates_poster.png`
  - `03_specimen/hologlyph_64_preprint_plate.svg`

### campaign 4 — `HyperFactored-IPR` optical co-evolution & qr head-to-head visual evidence pack
provide real bare-silicon visual comparison strips and exact machine-readable chart data demonstrating how `HyperFactored-IPR` discovered `HoloGlyph-64` and why it beats standard qr codes:
- **task:**
  1. **ipr evolution trajectory (`R0 -> v0.3.0 -> v0.4.0`):** export exact measured pareto & packing progression across:
     - `R0` random unoptimized 4d→3d curve
     - `v0.3.0` baseline champion (`cand=959518`: `min22=0.2296`, `min64=0.2795`, `antipodal=0.3778`)
     - `v0.4.0` `HyperFactored-IPR` champion (`cand=426078`: `min22=0.2302`, `min64=0.3067`, `antipodal=0.3838`, `87.51%` fejes tóth, `220,803,123` real evals, `98.20%` active / `1.80%` reserve, `20,000/20,000` byzantine quarantined).
     render side-by-side clean svgs of representative glyphs & nearest-neighbor confusion pairs improving across rounds.
  2. **adversarial stress strip (real captured decoder input/output):** run the actual `HyperFactored-IPR v1.0.0` dense-plates cartridge through 4 calibrated real degradations and save both the exact degraded png frames and exact json decode receipts:
     - frame a: clean print (`0°`, `0 px` blur)
     - frame b: perspective tilt (`+25°`) + diagonal shadow ramp
     - frame c: optical defocus (`3.0 px` gaussian blur — where standard qr at `≥ 1 KiB` fails)
     - frame d: `4`-shard heavy occlusion (25% physical blotch — healed by `RS[16,12,5]`, exact `hex16` recovered!)
     - frame e (negative control): 1-bit cryptographic tamper → `FAIL-CLOSED REFUSAL` (`daat20 == 0` / `sl2 == 0`).
  3. **head-to-head vs. standard qr (`ISO/IEC 18004`) chart dataset:** export clean verified json + dense-plates vector svg chart from `results/hologlyph_v040_bench.results.json` (blur cutoff `3.0 px` vs `0.0–2.0 px`, tilt `±30°` vs `0°` at `≥ 1 KiB`, `25%` occlusion, `3.52 ms` native / `4.71 ms` wasm, `128/128` tamper refusal vs qr `0`).
- **outputs:**
  - `04_evidence/ipr_optical_evolution.json` + `ipr_optical_evolution.svg`
  - `04_evidence/stress_strip_A_clean.png` .. `stress_strip_E_tamper_refused.png` + `stress_strip_receipts.json`
  - `04_evidence/qr_head_to_head_dense_plates.svg` + `qr_head_to_head.json`

### campaign 5 — standalone offline `HyperFactored-IPR` receipt verifier (zero-import `wasm32-simd128`)
- **task:**
  1. package a clean, dense-plates-styled single-file offline html verifier (`hyperfactored_receipt_verifier.html`) embedding `wasm/hologlyph_grp1.wasm` (base64 inline, `0` external network requests, `0` wasm imports).
  2. pre-configure it to recognize the `HyperFactored-IPR v1.0.0` `receipt_commitment.json`, support both dark-mode and dense-plates light-mode polarity auto-detection, and allow a reviewer to drop any screenshot/photo of page 18 of the pdf to immediately decode `hex16`, verify all 5 bare-silicon parity digests, inspect `min_zncc_q15` / `healed_shards` / `daat20` / `sl2`, and test 1-bit tamper rejection live.
- **outputs:**
  - `05_verifier/hyperfactored_receipt_verifier.html`
  - `05_verifier/verifier_headless_test.json` (automated node/chromium verification proving bit-exact decode of the pdf-rasterized cartridge)

---

## 5. mandatory verification & handoff gate (before returning bundle)

create and run a zero-`assert` verification script `experiments/verify_hyperfactored_visual_bundle.py` under `python3 -B -O` that checks all 8 gates and writes `results/hyperfactored_visual_bundle/BUNDLE_VERIFICATION_RECEIPT.json`:

1. **upstream `hologlyph` integrity:** `make lean && make verify-v040` passes `16/16` lean 4.37.1 theorems and `17/17` v0.4.0 checks (`0 sorry`, `0` warnings).
2. **exact commitment match:** `hex16` equals the first 16 bytes of `SHA-256` of the canonical json containing all 5 `HyperFactored-IPR v1.0.0` parity digests.
3. **pdf-to-raster round-trip decode:** rendering `01_cartridge/cartridge_colophon_dense_plates.svg` through chromium pdf → `pdftoppm` (`140 DPI` and `300 DPI`) → both `hologlyph_grp1_gcc_o3` and `wasm/hologlyph_grp1.wasm` recovers `hex16` bit-identically with `daat20 == 1`, `sl2 == 1`, `ocp_conflicts == 0`.
4. **100/100 light-mode print adversarial stress:** zero breaker defeats across roll, tilt, blur, shadow, grain, and 4-shard occlusion; `128/128` 1-bit tamper refusal.
5. **svg & typography hygiene:** every `.svg` file is pure ascii, contains `0` `paint-order` text strokes, `0` em dashes (`—`), `0` local `local-home-dir` paths, and parses cleanly with `xml.etree.ElementTree`.
6. **numerical provenance check:** every metric in `02_geometry/`, `03_specimen/`, and `04_evidence/` matches its primary receipt (`hologlyph_opt_sm86.results.json`, `hologlyph_v040_bench.results.json`, `hyperfactored-ipr/receipts/*.json`) with `0` discrepancies.
7. **complete manifest:** emit `results/hyperfactored_visual_bundle/MANIFEST_SHA256.json` listing every generated file, byte size, pixel/viewbox dimensions, and sha-256 digest.
8. **clean handoff summary:** emit `results/hyperfactored_visual_bundle/VISUAL_DESIGNER_HANDOFF.md` summarizing exact file paths, color tokens, safe-zone optical margins (exact pixel/mm quiet zones and minimum print dimensions so downstream visual designers never break optical decodability when styling!), and verified copy-ready captions.

---

## 6. downstream visual layout rules (important note for final composition pass)

include these **optical safe-zone rules** verbatim in `VISUAL_DESIGNER_HANDOFF.md` so the downstream visual design agents never accidentally break scannability while elevating aesthetics:
- **never distort aspect ratio** (`1:1` square strictly preserved) or clip the 3 corner finder rings (`>= 1` cell quiet-zone margin around all 4 edges).
- **never overlay watermarks, drop shadows, or text across the `8×8` glyph matrix or finder rings.** decorative dense-plates borders, captions, and typography must sit strictly outside the quiet zone.
- **preserve luminance contrast `>= 65%`** between glyph strokes (`#1C1A16` / `#292720`) and the cell ground (`#EFE9D9` / `#F8F4EA` / `#FFFFFF`), and re-run the `pdftoppm` round-trip decode check (`verify_hyperfactored_visual_bundle.py`) after any visual styling change to the colophon cartridge!
