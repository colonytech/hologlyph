import fs from "node:fs";

const wasmPath = process.argv[2] || "../wasm/hyperglyph_superqr.wasm";
const bytes = fs.readFileSync(wasmPath);
const mod = await WebAssembly.compile(bytes);
const imports = WebAssembly.Module.imports(mod);
if (imports.length !== 0) {
  console.error("FAIL: Expected 0 WASM imports, got:", imports);
  process.exit(1);
}

const inst = await WebAssembly.instantiate(mod, {});
const ex = inst.exports;
ex.sqr_init_default_curve4d();

const repPtr = ex.sqr_wasm_selfcheck_report_ptr();
const t0 = performance.now();
const hash = ex.sqr_selfcheck(repPtr);
const dt = performance.now() - t0;

const dv = new DataView(ex.memory.buffer, repPtr, 64);
const passed = dv.getUint32(0, true);
const mode8_clean_ok = dv.getUint32(4, true);
const mode16_clean_ok = dv.getUint32(8, true);
const mode16_rot90_ok = dv.getUint32(12, true);
const mode16_occlude4_ok = dv.getUint32(16, true);
const mode16_curved_ok = dv.getUint32(20, true);
const mode20_180b_ok = dv.getUint32(24, true);
const collinear_rejected = dv.getUint32(28, true);
const tamper_caught = dv.getUint32(32, true);
const tamper_tested = dv.getUint32(36, true);
const ocp_conflicts_total = dv.getUint32(40, true);
const pbit_slab_bytes = dv.getUint32(44, true);
const grp1_form_valid = dv.getUint32(48, true);

// Benchmark 16x16 (148 B) & 20x20 (180 B) single-plate encode + decode latency in 0-import WASM
const pPtr = ex.sqr_wasm_payload_ptr();
const dPtr = ex.sqr_wasm_decoded_ptr();
const mem8 = new Uint8Array(ex.memory.buffer);
const msg180 = new Uint8Array(180);
for (let i = 0; i < 180; ++i) msg180[i] = 65 + (i % 26);
mem8.set(msg180, pPtr);

const t16a = performance.now();
const e16 = ex.sqr_port(1, 1, 77);
const t16b = performance.now();
const d16 = ex.sqr_port(2, 1, 77);
const t16c = performance.now();
let ok16 = (e16 === 0 && d16 === 0);
for (let i = 0; i < 148; ++i) if (mem8[dPtr + i] !== msg180[i]) ok16 = false;

mem8.set(msg180, pPtr);
const t20a = performance.now();
const e20 = ex.sqr_port(1, 2, 78);
const t20b = performance.now();
const d20 = ex.sqr_port(2, 2, 78);
const t20c = performance.now();
let ok20 = (e20 === 0 && d20 === 0);
for (let i = 0; i < 180; ++i) if (mem8[dPtr + i] !== msg180[i]) ok20 = false;

const out = {
  wasm_bytes: bytes.length,
  wasm_imports: imports.length,
  passed,
  mode8_clean_ok,
  mode16_clean_ok,
  mode16_rot90_ok,
  mode16_occlude4_ok,
  mode16_curved_ok,
  mode20_180b_ok,
  collinear_rejected,
  tamper_caught,
  tamper_tested,
  ocp_conflicts_total,
  pbit_slab_bytes,
  grp1_form_valid,
  parity_checksum64: "0x" + BigInt.asUintN(64, hash).toString(16).padStart(16, "0"),
  selfcheck_ms: Number(dt.toFixed(3)),
  mode16_encode_ms: Number((t16b - t16a).toFixed(3)),
  mode16_decode_ms: Number((t16c - t16b).toFixed(3)),
  mode20_180b_encode_ms: Number((t20b - t20a).toFixed(3)),
  mode20_180b_decode_ms: Number((t20c - t20b).toFixed(3)),
  roundtrip_ok: (ok16 && ok20) ? 1 : 0,
};
console.log(JSON.stringify(out, null, 2));
if (!passed || !ok16 || !ok20) process.exit(1);
