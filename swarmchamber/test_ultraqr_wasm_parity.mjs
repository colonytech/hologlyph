#!/usr/bin/env node
import fs from "node:fs";
import { performance } from "node:perf_hooks";

const wasmPath = process.argv[2] || "../wasm/omniglyph_ultraqr.wasm";
const bytes = fs.readFileSync(wasmPath);
const mod = await WebAssembly.compile(bytes);
const imports = WebAssembly.Module.imports(mod);
const inst = await WebAssembly.instantiate(mod, {});
const ex = inst.exports;

const t0 = performance.now();
ex.uqr_port(0, 0, 0);
const scMs = performance.now() - t0;

const scPtr = ex.uqr_wasm_selfcheck_report_ptr();
const dv = new DataView(ex.memory.buffer, scPtr, 72);
const passed            = dv.getUint32(0, true);
const mode8d_240b_ok    = dv.getUint32(4, true);
const mode16d_320b_ok   = dv.getUint32(8, true);
const mode16d_rgb_512b  = dv.getUint32(12, true);
const mode32d_rgb_768b  = dv.getUint32(16, true);
const mode16d_rot90     = dv.getUint32(20, true);
const mode16d_occ4      = dv.getUint32(24, true);
const mode16d_curved    = dv.getUint32(28, true);
const collinear_rej     = dv.getUint32(32, true);
const tamper_caught     = dv.getUint32(36, true);
const tamper_tested     = dv.getUint32(40, true);
const ocp_conflicts     = dv.getUint32(44, true);
const pbit_slab_bytes   = dv.getUint32(48, true);
const grp1_form_valid   = dv.getUint32(52, true);
const hurwitz_zd        = dv.getUint32(56, true);
const parity_hash       = dv.getBigUint64(64, true);

const mem = new Uint8Array(ex.memory.buffer);
const payPtr = ex.uqr_wasm_payload_ptr();
const decPtr = ex.uqr_wasm_decoded_ptr();
for (let i = 0; i < 768; i++) mem[payPtr + i] = (i * 19 + 7) & 0xff;

// Time Mode 2 (16D RGB 512 B) & Mode 3 (32D RGB 768 B)
const t1 = performance.now();
const rcE2 = ex.uqr_port(1, 2, 701);
const enc512Ms = performance.now() - t1;
const t2 = performance.now();
const rcD2 = ex.uqr_port(2, 2, 701);
const dec512Ms = performance.now() - t2;
let ok512 = (rcE2 === 0 && rcD2 === 0);
for (let i = 0; i < 512; i++) if (mem[decPtr + i] !== mem[payPtr + i]) ok512 = false;

const t3 = performance.now();
const rcE3 = ex.uqr_port(1, 3, 702);
const enc768Ms = performance.now() - t3;
const t4 = performance.now();
const rcD3 = ex.uqr_port(2, 3, 702);
const dec768Ms = performance.now() - t4;
let ok768 = (rcE3 === 0 && rcD3 === 0);
for (let i = 0; i < 768; i++) if (mem[decPtr + i] !== mem[payPtr + i]) ok768 = false;

console.log(JSON.stringify({
  wasm_bytes: bytes.length,
  wasm_imports: imports.length,
  passed,
  mode8d_240b_ok,
  mode16d_320b_ok,
  mode16d_rgb_512b_ok: mode16d_rgb_512b,
  mode32d_rgb_768b_ok: mode32d_rgb_768b,
  mode16d_rgb_rot90_ok: mode16d_rot90,
  mode16d_rgb_occlude4_ok: mode16d_occ4,
  mode16d_rgb_curved_ok: mode16d_curved,
  collinear_rejected: collinear_rej,
  tamper_caught,
  tamper_tested,
  ocp_conflicts_total: ocp_conflicts,
  pbit_slab_bytes,
  grp1_form_valid,
  hurwitz_zd_confirmed: hurwitz_zd,
  parity_checksum64: "0x" + parity_hash.toString(16).padStart(16, "0"),
  selfcheck_ms: Number(scMs.toFixed(3)),
  mode16d_512b_encode_ms: Number(enc512Ms.toFixed(3)),
  mode16d_512b_decode_ms: Number(dec512Ms.toFixed(3)),
  mode32d_768b_encode_ms: Number(enc768Ms.toFixed(3)),
  mode32d_768b_decode_ms: Number(dec768Ms.toFixed(3)),
  roundtrip_ok: (ok512 && ok768) ? 1 : 0,
}, null, 2));

if (imports.length !== 0 || passed !== 1 || !ok512 || !ok768) process.exit(1);
