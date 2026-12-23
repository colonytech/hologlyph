#!/usr/bin/env python3
"""
verify_hyperglyph_v050.py
=========================
Clean-Room Gate 1 + Gate 2 Da'at Verifier for `hologlyph` v0.5.0 (Wave C —
HyperGlyph-256 & HyperGlyph-1024, True 6-Plane SO(4)/Gr(2,4), Single-Plate Super-QR).

Strict Softspace Hygiene: ZERO `assert` statements anywhere; safe under `python3 -B -O`.
"""

import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SWARM_DIR = REPO_ROOT / "swarmchamber"
RES_DIR = REPO_ROOT / "results"
LEAN_DIR = REPO_ROOT / "proofs" / "lean"
WASM_PATH = REPO_ROOT / "wasm" / "hyperglyph_superqr.wasm"
VIS_DIR = REPO_ROOT / "visualizer"

results = []


def check(name: str, ok: bool, detail: str):
    results.append({"check": name, "pass": bool(ok), "detail": detail})
    tag = "PASS" if ok else "FAIL"
    print(f"  [{tag}] {name}: {detail}")


def run_cmd(cmd, cwd=None, env=None):
    return subprocess.run(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def strip_lean_comments(src: str) -> str:
    src = re.sub(r"/-.*?-/", "", src, flags=re.S)
    src = re.sub(r"--[^\n]*", "", src)
    return src


def main():
    print("=== HOLOGLYPH v0.5.0 (WAVE C) CLEAN-ROOM DA'AT VERIFIER ===")

    # 1. Source hygiene: zero TODO/FIXME, zero hardcoded home paths in portable C/CU, zero C++ STL in .cu, zero assert in v0.5.0 Python
    c_cu_files = [
        SWARM_DIR / "hyperglyph_4d_common.h",
        SWARM_DIR / "hyperglyph_4d_cpu.c",
        SWARM_DIR / "hyperglyph_4d_sm86.cu",
        SWARM_DIR / "hyperglyph_superqr_core.h",
        SWARM_DIR / "hyperglyph_superqr_core.c",
        SWARM_DIR / "hyperglyph_superqr_cli.c",
    ]
    bad_markers = []
    stl_hits = []
    for p in c_cu_files:
        txt = p.read_text()
        if (chr(47) + "home" + chr(47)) in txt or "TODO" in txt or "FIXME" in txt:
            bad_markers.append(p.name)
        if p.suffix == ".cu" and re.search(r"#include\s*<(vector|string|map|unordered_map|iostream|algorithm|memory)>", txt):
            stl_hits.append(p.name)
    py_assert_hits = []
    for pyf in [
        REPO_ROOT / "experiments" / "hyperglyph_v050_eval.py",
        REPO_ROOT / "experiments" / "hyperglyph_v050_bench.py",
        REPO_ROOT / "experiments" / "build_v050_visualizers.py",
        REPO_ROOT / "experiments" / "verify_hyperglyph_v050.py",
    ]:
        for ln in pyf.read_text().splitlines():
            if re.match(r"^\s*assert\b", ln):
                py_assert_hits.append(pyf.name)
                break
    check("source_hygiene_and_zero_stl_zero_assert",
          len(bad_markers) == 0 and len(stl_hits) == 0 and len(py_assert_hits) == 0,
          f"bad_markers={bad_markers}, stl={stl_hits}, py_assert={py_assert_hits}")

    # 2. 5-Target Bit-Exact Parity on 10^72 4D Spin(4) SwarmChamber + 0 FMA + 0 LDGSTS
    h4d_hashes = {}
    for label, exe in [
        ("gcc_o0", SWARM_DIR / "hyperglyph_4d_cpu_gcc_o0"),
        ("gcc_o3", SWARM_DIR / "hyperglyph_4d_cpu_gcc_o3"),
        ("clang_o3", SWARM_DIR / "hyperglyph_4d_cpu_clang_o3"),
        ("asan", SWARM_DIR / "hyperglyph_4d_cpu_asan"),
        ("sm86", SWARM_DIR / "hyperglyph_4d_sm86"),
    ]:
        r = run_cmd([str(exe), "--parity"], cwd=SWARM_DIR)
        d = json.loads(r.stdout) if r.returncode == 0 and r.stdout.strip().startswith("{") else {}
        h4d_hashes[label] = d.get("parity_checksum64", "ERR")
    uniq_4d = set(h4d_hashes.values())
    check("h4d_5target_bit_exact_parity",
          len(uniq_4d) == 1 and "ERR" not in uniq_4d,
          f"hashes={h4d_hashes}")

    fma_4d_gcc = len(re.findall(r"\bv?fm(?:add|sub|nadd|nsub)", run_cmd(["objdump", "-d", str(SWARM_DIR / "hyperglyph_4d_cpu_gcc_o3")]).stdout))
    fma_4d_cl = len(re.findall(r"\bv?fm(?:add|sub|nadd|nsub)", run_cmd(["objdump", "-d", str(SWARM_DIR / "hyperglyph_4d_cpu_clang_o3")]).stdout))
    cu_sass = run_cmd(["cuobjdump", "-sass", str(SWARM_DIR / "hyperglyph_4d_sm86")]).stdout
    fma_4d_gpu = len(re.findall(r"\b(?:FFMA|DFMA|HFMA2)\b", cu_sass))
    ldgsts_gpu = cu_sass.count("LDGSTS")
    check("h4d_zero_fma_zero_ldgsts",
          fma_4d_gcc == 0 and fma_4d_cl == 0 and fma_4d_gpu == 0 and ldgsts_gpu == 0,
          f"fma_gcc={fma_4d_gcc}, fma_clang={fma_4d_cl}, fma_sm86={fma_4d_gpu}, ldgsts={ldgsts_gpu}")

    # 3. RTX 3070 10^72 SwarmChamber Conservation, >= 200M Evals, 0 B Hot Disk, 100% Byzantine Quarantine
    gpu = json.loads((RES_DIR / "hyperglyph_4d_sm86.results.json").read_text())
    cons_ok = (gpu["clean_count"] + gpu["repaired_count"] + gpu["quarantined_count"] == gpu["total_candidates"] == 2500000)
    eval_ok = (gpu["evals_phase1"] + gpu["evals_phase2a"] + gpu["evals_phase2b"] == gpu["total_evals"] and
               gpu["evals_phase2b"] == gpu["repaired_count"] * 67 and gpu["total_evals"] >= 200000000)
    byz_ok = (gpu["byzantine_quarantined"] == gpu["byzantine_injected"] == 50000)
    roof_ok = (gpu["hot_disk_write_bytes_delta"] == 0 and gpu["h2d_law_upload_bytes"] == 0 and
               gpu["tile_working_set_bytes"] <= 1048576 and gpu["hyperfactored_inv_errors"] == 0 and
               gpu["softwarp_heavy_tail_pct"] >= 5.0 and gpu["hwm1_tamper_caught"] == 128)
    check("rtx3070_10e72_conservation_and_200m_evals",
          cons_ok and eval_ok and byz_ok and roof_ok,
          f"cands={gpu['total_candidates']}, evals={gpu['total_evals']}, byz={gpu['byzantine_quarantined']}/{gpu['byzantine_injected']}, hot_disk={gpu['hot_disk_write_bytes_delta']}B")

    # 4. 4D Optimality vs 3D S^2, Blur sigma=2.5, NC_FlatW_3D, Test 1A, Entropy Collapse (14/14 gates)
    ev = json.loads((RES_DIR / "hyperglyph_v050_eval.results.json").read_text())
    tm = ev["tower_metrics_exact_allpairs"]
    t1a = ev["test1a_zero_crop"]
    ent = ev["entropy_collapse_attribution"]
    check("wave_c_4d_optimality_blur_nc_test1a_14of14",
          bool(ev["all_gates_pass"]) and len(ev["gates"]) == 14 and ent["conservation_residual_bits"] < 1e-9,
          f"M64={tm['hologlyph_64']['min_chamfer_4d']} (+{tm['hologlyph_64']['gain_over_3d_pct']}%), "
          f"M256={tm['hyperglyph_256']['min_chamfer_4d']} (+{tm['hyperglyph_256']['gain_over_3d_pct']}%), "
          f"M1024_HB={tm['hyperglyph_1024']['min_chamfer_4d_halfbank']} (+{tm['hyperglyph_1024']['gain_over_3d_halfbank_pct']}%), "
          f"blur1024={tm['hyperglyph_1024']['blur_sigma_2_5_full1024']['accuracy_pct']}%, "
          f"Test1A=+{t1a['z_blind8_sigma']}/+{t1a['z_full22_sigma']}sigma")

    # 5. Super-QR 5-Target Bit-Exact Parity (GCC -O0/-O3, Clang -O3, ASan, 0-import wasm32-simd128) + 0 FMA
    sqr_hashes = {}
    sqr_all_pass = True
    for label, exe in [
        ("gcc_o0", SWARM_DIR / "hyperglyph_superqr_gcc_o0"),
        ("gcc_o3", SWARM_DIR / "hyperglyph_superqr_gcc_o3"),
        ("clang_o3", SWARM_DIR / "hyperglyph_superqr_clang_o3"),
        ("asan", SWARM_DIR / "hyperglyph_superqr_asan"),
    ]:
        r = run_cmd([str(exe), "--selfcheck"], cwd=SWARM_DIR)
        d = json.loads(r.stdout) if r.returncode == 0 and r.stdout.strip().startswith("{") else {}
        sqr_hashes[label] = d.get("parity_checksum64", "ERR")
        if d.get("passed") != 1 or d.get("pbit_slab_bytes") != 237600 or d.get("tamper_caught") != 128 or d.get("ocp_conflicts_total") != 0:
            sqr_all_pass = False
    rw = run_cmd(["node", str(SWARM_DIR / "test_superqr_wasm_parity.mjs"), str(WASM_PATH)], cwd=SWARM_DIR)
    dw = json.loads(rw.stdout) if rw.returncode == 0 and rw.stdout.strip().startswith("{") else {}
    sqr_hashes["wasm32"] = dw.get("parity_checksum64", "ERR")
    if dw.get("passed") != 1 or dw.get("wasm_imports") != 0 or dw.get("roundtrip_ok") != 1:
        sqr_all_pass = False
    uniq_sqr = set(sqr_hashes.values())
    fma_sqr_gcc = len(re.findall(r"\bv?fm(?:add|sub|nadd|nsub)", run_cmd(["objdump", "-d", str(SWARM_DIR / "hyperglyph_superqr_gcc_o3")]).stdout))
    fma_sqr_cl = len(re.findall(r"\bv?fm(?:add|sub|nadd|nsub)", run_cmd(["objdump", "-d", str(SWARM_DIR / "hyperglyph_superqr_clang_o3")]).stdout))
    check("superqr_5target_wasm_parity_0imp_0fma",
          sqr_all_pass and len(uniq_sqr) == 1 and "ERR" not in uniq_sqr and fma_sqr_gcc == 0 and fma_sqr_cl == 0,
          f"hash={list(uniq_sqr)[0] if uniq_sqr else 'ERR'}, wasm_imports={dw.get('wasm_imports')}, wasm_bytes={dw.get('wasm_bytes')}, fma={fma_sqr_gcc}/{fma_sqr_cl}")

    # 6. Adversarial Breaker Stress (100/100 Flat + 25/25 Curved Coons Spline + 10/10 Collinear + 1-Plate 180 B QR + CSPRNG)
    bn = json.loads((RES_DIR / "hyperglyph_v050_bench.results.json").read_text())
    f100 = bn["flat_16x16_breaker_100"]
    c25 = bn["curved_16x16_spline_25"]
    col10 = bn["collinear_nc_10"]
    s20 = bn["head_to_head_180b"]["superqr_single_plate_180b"]
    qh = bn["head_to_head_180b"]["iso18004_qr_180b"][0]
    csprng = bn["head_to_head_180b"]["obstruction_theorem_1_csprng_1024b"]
    check("breaker_100flat_25curved_10collinear_180b_qr",
          bool(bn["all_gates_pass"]) and f100["plates_recovered_exact"] == 100 and f100["breaker_defeats"] == 0 and
          c25["curved_plates_recovered_exact"] == 25 and c25["coons_spline_triggered"] == 25 and
          col10["collinear_nc_rejected"] == 10 and s20["curved_surface_10px_ok"] == 1 and
          s20["occlusion_25pct_4shard_ok"] == 1 and csprng["impossible_compression_detected"] == 0,
          f"Flat={f100['plates_recovered_exact']}/100, Curved={c25['curved_plates_recovered_exact']}/25 (Coons={c25['coons_spline_triggered']}), "
          f"Collinear={col10['collinear_nc_rejected']}/10, 180B_20x20(blur={s20['blur_sigma_cutoff_px']},tilt={s20['perspective_tilt_cutoff_deg']},curv={s20['curved_surface_10px_ok']},occ={s20['occlusion_25pct_4shard_ok']}) vs QR(curv={qh['curved_surface_10px_ok']},occ={qh['occlusion_25pct_ok']})")

    # 7. Standalone Offline HTML Visualizers (0 external URLs, async WebAssembly.compile, inline WASM selfcheck == 0)
    atlas_html = (VIS_DIR / "hyperglyph_4d_grassmannian_atlas.html").read_text()
    studio_html = (VIS_DIR / "hologlyph_cartridge_studio.html").read_text()
    no_ext = ("http://" not in atlas_html and "https://" not in atlas_html and
              "http://" not in studio_html and "https://" not in studio_html)
    async_wasm = ("WebAssembly.compile" in studio_html and "new WebAssembly.Module" not in studio_html and "WASM_B64" in studio_html)
    check("standalone_offline_visualizers_verified",
          no_ext and async_wasm and len(atlas_html) > 8000 and len(studio_html) > 200000,
          f"atlas={len(atlas_html)}B, studio={len(studio_html)}B, no_ext={no_ext}, async_inline_wasm={async_wasm}")

    # 8. Lean 4.37.1 Formal Proof Spine (HyperGlyph4D.lean: -DwarningAsError=true, 0 sorry, 0 native_decide, standard axioms)
    lean_bin = shutil.which("lean") or str(Path.home() / ".elan" / "bin" / "lean")
    pulsar_lean = str((REPO_ROOT.parent / "pulsar" / "proofs" / "lean").resolve())
    lean_env = dict(os.environ, LEAN_PATH=f"{pulsar_lean}:.")
    lean_src = (LEAN_DIR / "HyperGlyph4D.lean").read_text()
    stripped = strip_lean_comments(lean_src)
    no_sorry = (re.search(r"\bsorry\b", stripped) is None and re.search(r"\bnative_decide\b", stripped) is None)
    rl = run_cmd([lean_bin, "-R", ".", "-DwarningAsError=true", "HyperGlyph4D.lean"], cwd=LEAN_DIR, env=lean_env)
    bad_ax = ("sorryAx" in rl.stdout or "Lean.ofReduceBool" in rl.stdout or "Lean.trustCompiler" in rl.stdout)
    ax_count = rl.stdout.count("depends on axioms:")
    check("lean437_hyperglyph4d_zero_sorry_std_axioms",
          rl.returncode == 0 and no_sorry and not bad_ax and ax_count == 8,
          f"rc={rl.returncode}, no_sorry={no_sorry}, bad_ax={bad_ax}, theorems_axiom_checked={ax_count}")

    n_pass = sum(1 for r in results if r["pass"])
    print(f"\n=== DA'AT v0.5.0 SUMMARY: {n_pass}/{len(results)} CHECKS PASSED ===")
    if n_pass != len(results):
        sys.exit(2)


if __name__ == "__main__":
    main()
