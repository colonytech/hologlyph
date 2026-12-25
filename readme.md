<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/mark-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="assets/mark.svg">
  <img alt="hologlyph" src="assets/mark.svg" width="112">
</picture>

# hologlyph

encode a payload on one 512 × 512 optical plate, then decode the same bytes. the four ultra-qr modes use monochrome or rgb alphabets and carry from 240 to 768 bytes per plate.

## architecture

`hologlyph` uses stiefel-grassmannian optical alphabets on `softerspace` in a 237,600-byte pbit slab. the codec family also includes 4d spin(4). the codecs use reed-solomon erasure healing, coons-patch curved-surface spline unwarping and fail-closed `grp1` authentication. all three webassembly modules compile freestanding with zero external imports and match native `-o0` and `-o3` execution bit for bit.

| mode | geometry | payload per plate | wasm verification |
| --- | --- | ---: | --- |
| `8d-mono` | octonion spin(8) | `240` bytes | `0` imports, `128/128` tamper refusal |
| `16d-mono` | grassmannian `gr(4,16)` | `320` bytes | `0` imports, `128/128` tamper refusal |
| `16d-rgb` | chromatic `gr(6,16)` | `512` bytes | `0` imports, coons curved unwarping |
| `32d-rgb` | chromatic `gr(6,32)` | `768` bytes | `0` imports, `0xf921d1c7ce40cb25` parity |

## quickstart

```sh
git clone https://git.colony.technology/hologlyph.git
cd hologlyph/swarmchamber
node test_ultraqr_wasm_parity.mjs
node test_superqr_wasm_parity.mjs
node test_wasm_parity.mjs
```

the ultra-qr check reports a result for each of the four payload modes. the rgb examples compare every decoded byte with its input.

## offline interactive studios

open any single-file html visualizer directly in a browser: `visualizer/omniglyph_nd_explorer.html`, `visualizer/hologlyph_cartridge_studio.html`, `visualizer/hyperglyph_4d_grassmannian_atlas.html`, and `visualizer/hologlyph_64_collection_atlas.html`.

## connected stack

`hologlyph` connects directly with [`pulsar`](https://git.colony.technology/pulsar), [`highwayman`](https://git.colony.technology/highwayman), [`pbit`](https://git.colony.technology/pbit), [`monad`](https://git.colony.technology/monad), [`denserender`](https://git.colony.technology/denserender), and [`leanonme`](https://git.colony.technology/leanonme).
