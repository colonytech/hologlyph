#!/usr/bin/env python3
"""
verify_omniglyph_v060.py
========================
Clean-room Da'at Verifier for Wave D (`hologlyph` v0.6.0 — "OmniGlyph-ND").
Runs strictly under `python3 -B -O` with ZERO `assert` statements.
"""

import json
import re
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
PULSAR_LEAN = REPO_ROOT.parent / "pulsar" / "proofs" / "lean"
SWARM_DIR = REPO_ROOT / "swarmchamber"
WASM_FILE = REPO_ROOT / "wasm" / "omniglyph_ultraqr.wasm"
LEAN_DIR = REPO_ROOT / "proofs" / "lean"

PROBE_JSON = REPO_ROOT / "results" / "probe_nd_6d_8d_16d_32d.results.json"
SWARM_JSON = REPO_ROOT / "results" / "omniglyph_nd_sm86.results.json"
BENCH_JSON = REPO_ROOT / "results" / "omniglyph_v060_bench.results.json"
OUT_JSON = REPO_ROOT / "results" / "verify_omniglyph_v060.results.json"


def strip_lean_comments(src: str) -> str:
    src = re.sub(r"/-.*?-/", "", src, flags=re.S)
    src = re.sub(r"--[^\n]*", "", src)
    return src


def run_cmd(cmd: list, cwd: Path, env: dict = None) -> tuple:
    r = subprocess.run(cmd, cwd=str(cwd), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return r.returncode, r.stdout


def main() -> int:
    checks = []

    def record(name: str, ok: bool, detail: str):
        checks.append({"name": name, "passed": bool(ok), "detail": detail})
        tag = "PASS" if ok else "FAIL"
        print(f"[{tag}] {name}: {detail}")

    # 1. Phase-0 Controlled 3D-32D Scaling Probe
    probe = json.loads(PROBE_JSON.read_text(encoding="utf-8"))
    alg = probe["algebra_and_hurwitz"]
    rw = probe["fourier_rank_wall"]
    da4096 = probe["track_da_monochrome"]["4096"]
    da1024 = probe["track_da_monochrome"]["1024"]
    dc = probe["track_dc_chromatic_16d_32d"]
    p1_ok = (
        alg["octonion_d8_max_norm_err_int"] == 0
        and alg["nc_sedenion_d16_zero_divisor"]["norm2_a"] == 2
        and alg["nc_sedenion_d16_zero_divisor"]["norm2_b"] == 2
        and alg["nc_sedenion_d16_zero_divisor"]["norm2_ab"] == 0
        and alg["givens_so_d_max_ortho_err"]["SO(32)"] < 1e-14
        and rw["nc_rankwall_d16_k4_single_strand"]["effective_rank"] == 8
        and da4096["8D_Octonion_Gr28_K4"]["blur_s25"]["acc_pct"] >= 99.5
        and da4096["16D_Spectral_K8"]["blur_s25"]["acc_pct"] >= 99.5
        and da1024["NC_FlatHighD_8Dto4D"]["min_chamfer"] < da1024["8D_Octonion_Gr28_K4"]["min_chamfer"]
        and dc["16D_Chromatic_Gr6_16_16bit_65536"]["joint_acc_pct"] >= 99.5
        and dc["32D_Chromatic_Gr6_32_24bit_16M"]["joint_acc_pct"] >= 99.5
    )
    record(
        "phase0_3d_to_32d_scaling_and_controls",
        p1_ok,
        f"oct_err={alg['octonion_d8_max_norm_err_int']}, sed_zd={alg['nc_sedenion_d16_zero_divisor']['norm2_ab']}, "
        f"rank_wall={rw['nc_rankwall_d16_k4_single_strand']['effective_rank']}, "
        f"8D@4096={da4096['8D_Octonion_Gr28_K4']['blur_s25']['acc_pct']:.2f}%, "
        f"16D_RGB@65536={dc['16D_Chromatic_Gr6_16_16bit_65536']['joint_acc_pct']:.2f}%, "
        f"32D_RGB@16M={dc['32D_Chromatic_Gr6_32_24bit_16M']['joint_acc_pct']:.2f}%",
    )

    # 2. Bare-Silicon RTX 3070 10^144 SwarmChamber Conservation & 5/5 Parity
    swarm = json.loads(SWARM_JSON.read_text(encoding="utf-8"))
    swarm_cpu_bins = ["omniglyph_nd_cpu_gcc_o0", "omniglyph_nd_cpu_gcc_o3", "omniglyph_nd_cpu_clang_o3", "omniglyph_nd_cpu_asan"]
    swarm_chk = []
    for b in swarm_cpu_bins:
        rc, out = run_cmd([f"./{b}", "--parity"], SWARM_DIR)
        d = json.loads(out) if rc == 0 and out.strip().startswith("{") else {}
        swarm_chk.append(d.get("parity_checksum64", "ERR"))
    swarm_chk.append(swarm.get("parity_checksum64", "ERR"))
    fma_nd = 0
    for b in ["omniglyph_nd_cpu_gcc_o3", "omniglyph_nd_cpu_clang_o3"]:
        _, od = run_cmd(["objdump", "-d", b], SWARM_DIR)
        fma_nd += len(re.findall(r"\bv?fn?m(add|sub)", od))
    _, cu_od = run_cmd(["cuobjdump", "-sass", "omniglyph_nd_sm86"], SWARM_DIR)
    cu_fma = len(re.findall(r"\b(?:FFMA|DFMA|HFMA)\b", cu_od))
    cu_ldgsts = len(re.findall(r"\bLDGSTS\b", cu_od))
    mevals_s = swarm["total_evals"] / (swarm["timing_ms"]["T_hot_GPU"] * 1e3)
    p2_ok = (
        len(set(swarm_chk)) == 1 and swarm_chk[0] != "ERR"
        and fma_nd == 0 and cu_fma == 0 and cu_ldgsts == 0
        and swarm["total_evals"] >= 250000000
        and swarm["clean_count"] + swarm["repaired_count"] + swarm["quarantined_count"] == swarm["total_candidates"]
        and swarm["evals_phase1"] + swarm["evals_phase2a"] + swarm["evals_phase2b"] == swarm["total_evals"]
        and swarm["evals_phase2b"] == swarm["repaired_count"] * 67
        and swarm["byzantine_quarantined"] == swarm["byzantine_injected"]
        and swarm["hot_disk_write_bytes_delta"] == 0
        and swarm["h2d_law_upload_bytes"] == 0
        and swarm["tile_working_set_bytes"] <= 1048576
        and swarm["hyperfactored_10e144_inv_errors"] == 0
        and swarm["duplicate_count"] == 0
        and swarm["hwm1_tamper_caught"] == 128
        and swarm["hwm1_clean_verify"] == 1
        and swarm["hurwitz_sedenion_zd_confirmed"] == 1
    )
    record(
        "swarmchamber_10e144_sm86_conservation_and_5target_parity",
        p2_ok,
        f"parity5={swarm_chk[0]}, evals={swarm['total_evals']:,} ({mevals_s:.1f} Mevals/s), "
        f"fma_cpu={fma_nd}, fma_gpu={cu_fma}, ldgsts={cu_ldgsts}, hot_disk={swarm['hot_disk_write_bytes_delta']}B, "
        f"h2d={swarm['h2d_law_upload_bytes']}B, byz={swarm['byzantine_quarantined']}/{swarm['byzantine_injected']}",
    )

    # 3. Ultra-QR Freestanding C11 + 0-Import wasm32-simd128 5/5 Parity & 0 FMA
    uqr_bins = ["omniglyph_ultraqr_gcc_o0", "omniglyph_ultraqr_gcc_o3", "omniglyph_ultraqr_clang_o3", "omniglyph_ultraqr_asan"]
    uqr_chk = []
    uqr_pass = True
    for b in uqr_bins:
        rc, out = run_cmd([f"./{b}", "--selfcheck"], SWARM_DIR)
        d = json.loads(out) if rc == 0 and out.strip().startswith("{") else {}
        uqr_chk.append(d.get("parity_checksum64", "ERR"))
        if not (d.get("passed") == 1 and d.get("pbit_slab_bytes") == 237600 and d.get("tamper_caught") == 128 and d.get("ocp_conflicts_total") == 0):
            uqr_pass = False
    rc_w, out_w = run_cmd(["node", "test_ultraqr_wasm_parity.mjs", str(WASM_FILE)], SWARM_DIR)
    dw = json.loads(out_w) if rc_w == 0 and out_w.strip().startswith("{") else {}
    uqr_chk.append(dw.get("parity_checksum64", "ERR"))
    fma_uqr = 0
    for b in ["omniglyph_ultraqr_gcc_o3", "omniglyph_ultraqr_clang_o3"]:
        _, od = run_cmd(["objdump", "-d", b], SWARM_DIR)
        fma_uqr += len(re.findall(r"\bv?fn?m(add|sub)", od))
    p3_ok = (
        uqr_pass
        and dw.get("passed") == 1
        and dw.get("wasm_imports") == 0
        and dw.get("roundtrip_ok") == 1
        and dw.get("hurwitz_zd_confirmed") == 1
        and len(set(uqr_chk)) == 1 and uqr_chk[0] != "ERR"
        and fma_uqr == 0
    )
    record(
        "ultraqr_5target_c11_wasm_parity_and_zero_fma",
        p3_ok,
        f"parity5={uqr_chk[0]}, wasm_bytes={dw.get('wasm_bytes')}, imports={dw.get('wasm_imports')}, "
        f"fma={fma_uqr}, pbit={dw.get('pbit_slab_bytes')}B, tamper={dw.get('tamper_caught')}/128",
    )

    # 4. Whole-Plate Breaker Stress (100/100 Flat + 25/25 Curved + 10/10 Collinear + ISO QR + CSPRNG)
    bench = json.loads(BENCH_JSON.read_text(encoding="utf-8"))
    bf = bench["breaker_flat_100"]
    bc = bench["breaker_curved_25"]
    bn = bench["collinear_nc_10"]
    cs = bench["head_to_head_vs_qr"]["nc_csprng_1024b"]
    uqr_rows = [r for r in bench["head_to_head_vs_qr"]["rows"] if r["label"].startswith("OmniGlyph")]
    uqr_rows_ok = (
        len(uqr_rows) == 4
        and all(
            r["clean_decode_ok"] == 1
            and r["perspective_tilt_cutoff_deg"] >= 25.0
            and r["curved_surface_10px_ok"] == 1
            and r["occlusion_25pct_4shard_ok"] == 1
            and r["crypto_tamper_refusal_128b"] == 128
            for r in uqr_rows
        )
    )
    p4_ok = (
        bf["plates_recovered_exact"] == 100 and bf["breaker_defeats"] == 0
        and bc["curved_plates_recovered_exact"] == 25 and bc["coons_spline_triggered"] >= 20 and bc["breaker_defeats"] == 0
        and bn["collinear_nc_rejected"] == 10
        and uqr_rows_ok
        and cs["obstruction_thm1_no_impossible_compression"] == 1
        and cs["csprng_2plate_roundtrip_exact"] == 1
    )
    record(
        "breaker_stress_100flat_25curved_qr_h2h_and_csprng",
        p4_ok,
        f"flat={bf['plates_recovered_exact']}/100, curved={bc['curved_plates_recovered_exact']}/25 "
        f"(coons={bc['coons_spline_triggered']}/25), collinear_rej={bn['collinear_nc_rejected']}/10, "
        f"uqr_4modes_ok={uqr_rows_ok}, csprng_ratio={cs['zlib_ratio']}",
    )

    # 5. Standalone Offline Visualizers Smoke Verification
    js_smoke = r"""
import("fs").then(async ({default: fs}) => {
  for (const f of ["visualizer/omniglyph_nd_explorer.html", "visualizer/hologlyph_cartridge_studio.html"]) {
    const t = fs.readFileSync(f, "utf8");
    if ((t.match(/https?:\/\//g) || []).length !== 0) process.exit(2);
    if (t.includes("new WebAssembly.Module")) process.exit(3);
  }
  const st = fs.readFileSync("visualizer/hologlyph_cartridge_studio.html", "utf8");
  const m = st.match(/const WASM_B64 = "([A-Za-z0-9+/=]+)"/);
  if (!m) process.exit(4);
  const mod = await WebAssembly.compile(Buffer.from(m[1], "base64"));
  if (WebAssembly.Module.imports(mod).length !== 0) process.exit(5);
  const inst = await WebAssembly.instantiate(mod, {});
  const W = inst.exports;
  W.uqr_port(0, 0, 0);
  const dv = new DataView(W.memory.buffer, W.uqr_wasm_selfcheck_report_ptr(), 72);
  const passed = dv.getUint32(0, true);
  const hex = "0x" + dv.getBigUint64(64, true).toString(16).padStart(16, "0");
  if (passed !== 1) process.exit(6);
  console.log(hex);
});
"""
    rc_v, out_v = run_cmd(["node", "-e", js_smoke], REPO_ROOT)
    vis_hex = out_v.strip().splitlines()[-1] if out_v.strip() else ""
    p5_ok = (rc_v == 0 and vis_hex == uqr_chk[0])
    record("offline_visualizers_and_inline_wasm", p5_ok, f"rc={rc_v}, inline_parity={vis_hex}, ext_urls=0, sync_wasm=false")

    # 6. Lean 4.37.1 Formal Proof Spine (`OmniGlyphND.lean` + `-DwarningAsError=true`)
    import os
    env = dict(os.environ)
    env["LEAN_PATH"] = f"{PULSAR_LEAN}:."
    rc_l, out_l = run_cmd(["lean", "-R", ".", "-DwarningAsError=true", "OmniGlyphND.lean"], LEAN_DIR, env=env)
    lean_txt = strip_lean_comments((LEAN_DIR / "OmniGlyphND.lean").read_text(encoding="utf-8"))
    has_sorry = bool(re.search(r"\bsorry\b", lean_txt))
    has_native = bool(re.search(r"\bnative_decide\b", lean_txt))
    has_bad_ax = ("sorryAx" in out_l) or ("Lean.ofReduceBool" in out_l)
    ax_count = out_l.count("depends on axioms:") + out_l.count("does not depend on any axioms")
    p6_ok = (rc_l == 0 and not has_sorry and not has_native and not has_bad_ax and ax_count >= 8)
    record(
        "lean4_37_1_omniglyph_nd_proof_spine",
        p6_ok,
        f"rc={rc_l}, theorems_checked={ax_count}, sorry={has_sorry}, native_decide={has_native}, bad_axioms={has_bad_ax}",
    )

    # 7. Static Softspace Anti-Pattern & Clean-Room Hygiene Audit
    c_files = [
        SWARM_DIR / "omniglyph_nd_common.h",
        SWARM_DIR / "omniglyph_nd_cpu.c",
        SWARM_DIR / "omniglyph_nd_sm86.cu",
        SWARM_DIR / "omniglyph_ultraqr_core.h",
        SWARM_DIR / "omniglyph_ultraqr_core.c",
        SWARM_DIR / "omniglyph_ultraqr_cli.c",
    ]
    py_verifiers = [
        REPO_ROOT / "experiments" / "probe_nd_6d_8d_16d_32d.py",
        REPO_ROOT / "experiments" / "omniglyph_v060_bench.py",
        REPO_ROOT / "experiments" / "build_v060_visualizers.py",
        REPO_ROOT / "experiments" / "verify_omniglyph_v060.py",
    ]
    hygiene_errs = []
    for p in c_files:
        txt = p.read_text(encoding="utf-8")
        if re.search(r"\b(TODO|FIXME)\b", txt):
            hygiene_errs.append(f"{p.name}:TODO/FIXME")
        if (chr(47) + "home" + chr(47)) in txt:
            hygiene_errs.append(f"{p.name}:hardcoded_home_path")
    cu_txt = (SWARM_DIR / "omniglyph_nd_sm86.cu").read_text(encoding="utf-8")
    if re.search(r"#include\s*<(vector|string|iostream|algorithm|map|unordered_map|set|memory)>", cu_txt):
        hygiene_errs.append("omniglyph_nd_sm86.cu:cpp_stl")
    for p in py_verifiers:
        txt = p.read_text(encoding="utf-8")
        if re.search(r"^\s*assert\b", txt, flags=re.M):
            hygiene_errs.append(f"{p.name}:assert_stmt")
    p7_ok = (len(hygiene_errs) == 0)
    record("softspace_antipattern_and_hygiene_audit", p7_ok, "0 violations" if p7_ok else ",".join(hygiene_errs))

    all_passed = all(c["passed"] for c in checks)
    report = {
        "campaign": "hologlyph_v060_wave_d_omniglyph_nd",
        "verdict": "DAAT_CERTIFIED" if all_passed else "FAILED",
        "passed_count": sum(1 for c in checks if c["passed"]),
        "total_checks": len(checks),
        "checks": checks,
    }
    OUT_JSON.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"\n=== VERDICT: {report['verdict']} ({report['passed_count']}/{report['total_checks']}) ===")
    return 0 if all_passed else 1


if __name__ == "__main__":
    sys.exit(main())
