import fs from "node:fs";

const wasmPath = process.argv[2] || "../wasm/hologlyph_grp1.wasm";
const bytes = fs.readFileSync(wasmPath);
const mod = new WebAssembly.Module(bytes);
const imports = WebAssembly.Module.imports(mod);
if (imports.length !== 0) {
  console.error("FAIL: Expected 0 WASM imports, got:", imports);
  process.exit(1);
}

const inst = new WebAssembly.Instance(mod, {});
const ex = inst.exports;
ex.hg1_init_default_curve();

const repPtr = ex.hg1_wasm_selfcheck_report_ptr();
const t0 = performance.now();
const hash = ex.hg1_selfcheck(repPtr);
const dt = performance.now() - t0;

const dv = new DataView(ex.memory.buffer, repPtr, 64);
const passed = dv.getUint32(0, true);
const clean_ok = dv.getUint32(4, true);
const rot90_ok = dv.getUint32(8, true);
const rot180_ok = dv.getUint32(12, true);
const occlude4_ok = dv.getUint32(16, true);
const shadow_ok = dv.getUint32(20, true);
const collinear_rejected = dv.getUint32(24, true);
const tamper_caught = dv.getUint32(28, true);
const tamper_tested = dv.getUint32(32, true);
const ocp_conflicts_total = dv.getUint32(36, true);
const pbit_slab_bytes = dv.getUint32(40, true);
const grp1_form_valid = dv.getUint32(44, true);

// Also benchmark single 512x512 uncropped encode + decode latency in 0-import wasm32-simd128
const pPtr = ex.hg1_wasm_payload_ptr();
const dPtr = ex.hg1_wasm_decoded_ptr();
const mem8 = new Uint8Array(ex.memory.buffer);
const msg = new TextEncoder().encode("HOLOGLYPH64_WASM");
mem8.set(msg, pPtr);
const te0 = performance.now();
const encRc = ex.hg1_port(1, 77, 0);
const te1 = performance.now();
const decRc = ex.hg1_port(2, 77, 0);
const te2 = performance.now();
const decStr = new TextDecoder().decode(mem8.slice(dPtr, dPtr + 16));
const roundtrip_ok = (encRc === 0 && decRc === 0 && decStr === "HOLOGLYPH64_WASM") ? 1 : 0;

const out = {
  wasm_bytes: bytes.length,
  wasm_imports: imports.length,
  passed,
  clean_ok,
  rot90_ok,
  rot180_ok,
  occlude4_ok,
  shadow_ok,
  collinear_rejected,
  tamper_caught,
  tamper_tested,
  ocp_conflicts_total,
  pbit_slab_bytes,
  grp1_form_valid,
  parity_checksum64: "0x" + BigInt.asUintN(64, hash).toString(16).padStart(16, "0"),
  selfcheck_ms: Number(dt.toFixed(3)),
  wasm_encode_ms: Number((te1 - te0).toFixed(3)),
  wasm_decode_ms: Number((te2 - te1).toFixed(3)),
  roundtrip_ok,
};
console.log(JSON.stringify(out, null, 2));
if (!passed || !roundtrip_ok) process.exit(1);
