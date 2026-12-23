<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/mark-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="assets/mark.svg">
  <img alt="hologlyph" src="assets/mark.svg" width="112">
</picture>

# hologlyph

higher-dimensional stiefel-grassmannian optical alphabets and single-plate ultra-qr codecs on `softerspace`, spanning 4d spin(4), 8d octonion spin(8), 16d monochrome, and 16d or 32d givens chromatic rgb alphabets inside a constant `237,600`-byte `pbit` slab.

## architecture

`hologlyph` packs `240` to `768` bytes onto one `512x512` optical plate with reed-solomon erasure healing, coons-patch curved-surface spline unwarping, and fail-closed `grp1` authentication. all three webassembly modules compile freestanding with zero external imports and match native `-o0` and `-o3` execution bit for bit.

| mode | geometry | payload per plate | wasm verification |
| --- | --- | ---: | --- |
| `8d-mono` | octonion spin(8) | `240` bytes | `0` imports, `128/128` tamper refusal |
| `16d-mono` | grassmannian `gr(4,16)` | `320` bytes | `0` imports, `128/128` tamper refusal |
| `16d-rgb` | chromatic `gr(6,16)` | `512` bytes | `0` imports, coons curved unwarping |
| `32d-rgb` | chromatic `gr(6,32)` | `768` bytes | `0` imports, `0xf921d1c7ce40cb25` parity |

## quickstart

```sh
git clone https://git.colony.technology/hologlyph.git
cd hologlyph
node swarmchamber/test_ultraqr_wasm_parity.mjs
node swarmchamber/test_superqr_wasm_parity.mjs
node swarmchamber/test_wasm_parity.mjs
```

## offline interactive studios

open any single-file html visualizer directly in a browser: `visualizer/omniglyph_nd_explorer.html`, `visualizer/hologlyph_cartridge_studio.html`, `visualizer/hyperglyph_4d_grassmannian_atlas.html`, and `visualizer/hologlyph_64_collection_atlas.html`.

## connected stack

`hologlyph` connects directly with [`pulsar`](https://git.colony.technology/pulsar), [`highwayman`](https://git.colony.technology/highwayman), [`pbit`](https://git.colony.technology/pbit), [`monad`](https://git.colony.technology/monad), [`denserender`](https://git.colony.technology/denserender), and [`leanonme`](https://git.colony.technology/leanonme).
