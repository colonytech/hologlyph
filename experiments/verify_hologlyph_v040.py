#!/usr/bin/env python3
"""
verify_hologlyph_v040.py
========================
Gate 1 (L0..L3 + Red-Team) & Gate 2 (Final Da'at Review Board) Clean-Room Verifier
for abjad-geometry v0.4.0 (Wave B+ — HoloGlyph-64 HyperFactored-IPR & Whole-Plate GRP1).

Strict Softspace rule: ZERO `assert` statements; runs cleanly under `python3 -B -O`.
"""

import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SWARM = ROOT / "swarmchamber"
RES = ROOT / "results"
WASM = ROOT / "wasm"
LEAN_DIR = ROOT / "proofs" / "lean"
PULSAR_LEAN = ROOT.parent / "pulsar" / "proofs" / "lean"

checks = []


def check(name, cond, detail=""):
    ok = bool(cond)
    checks.append((name, ok, detail))
    status = "PASS" if ok else "FAIL"
    print(f"[{status}] {name}" + (f" :: {detail}" if detail else ""))


def run_cmd(cmd, cwd=None):
    return subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def extract_json_field(text, key):
    for line in text.splitlines():
        if f'"{key}"' in line:
            m = re.search(rf'"{key}"\s*:\s*"?([^",\s}}]+)"?', line)
            if m:
                return m.group(1)
    return None


def main():
    # 1. HyperFactored-IPR 5-Target Parity (GCC -O0/-O3, Clang -O3, ASan/UBSan, NVCC sm_86)
    opt_bins = [
        ("gcc_o0", SWARM / "hologlyph_opt_cpu_gcc_o0"),
        ("gcc_o3", SWARM / "hologlyph_opt_cpu_gcc_o3"),
        ("clang_o3", SWARM / "hologlyph_opt_cpu_clang_o3"),
        ("asan", SWARM / "hologlyph_opt_cpu_asan"),
        ("sm86", SWARM / "hologlyph_opt_sm86"),
    ]
    opt_hashes = {}
    for label, bpath in opt_bins:
        if not bpath.exists():
            opt_hashes[label] = "MISSING"
            continue
        p = run_cmd([str(bpath), "--parity"])
        opt_hashes[label] = extract_json_field(p.stdout, "parity_checksum64") if p.returncode == 0 else "ERR"

    opt_vals = set(opt_hashes.values())
    check(
        "opt_5target_bit_exact_parity",
        len(opt_vals) == 1 and next(iter(opt_vals)).startswith("0x"),
        f"hashes={opt_hashes}",
    )

    # 2. Zero FMA (GCC/Clang -O3) & Zero LDGSTS (sm_86 SASS) & Zero C++ STL in .cu
    fma_opt_gcc = len(re.findall(r"v?f(?:n)?m(?:add|sub)", run_cmd(["objdump", "-d", str(SWARM / "hologlyph_opt_cpu_gcc_o3")]).stdout))
    fma_opt_cl = len(re.findall(r"v?f(?:n)?m(?:add|sub)", run_cmd(["objdump", "-d", str(SWARM / "hologlyph_opt_cpu_clang_o3")]).stdout))
    fma_grp_gcc = len(re.findall(r"v?f(?:n)?m(?:add|sub)", run_cmd(["objdump", "-d", str(SWARM / "hologlyph_grp1_gcc_o3")]).stdout))
    fma_grp_cl = len(re.findall(r"v?f(?:n)?m(?:add|sub)", run_cmd(["objdump", "-d", str(SWARM / "hologlyph_grp1_clang_o3")]).stdout))
    check("zero_fma_all_o3_binaries", (fma_opt_gcc + fma_opt_cl + fma_grp_gcc + fma_grp_cl) == 0,
          f"opt_gcc={fma_opt_gcc}, opt_cl={fma_opt_cl}, grp_gcc={fma_grp_gcc}, grp_cl={fma_grp_cl}")

    sass = run_cmd(["cuobjdump", "--dump-sass", str(SWARM / "hologlyph_opt_sm86")]).stdout
    ldgsts_cnt = sass.count("LDGSTS")
    ffma_cnt = len(re.findall(r"\b(?:FFMA|DFMA|HFMA)\b", sass))
    check("sm86_zero_ldgsts_zero_fma", ldgsts_cnt == 0 and ffma_cnt == 0,
          f"LDGSTS={ldgsts_cnt}, FFMA/DFMA={ffma_cnt}")

    cu_src = (SWARM / "hologlyph_opt_sm86.cu").read_text()
    stl_hits = re.findall(r"#include\s*<(?:vector|string|map|unordered_map|algorithm|iostream|memory)>", cu_src)
    check("cu_zero_cpp_stl", len(stl_hits) == 0, f"stl_hits={stl_hits}")

    # 3. Freestanding GRP1 5-Target Parity (GCC -O0/-O3, Clang -O3, ASan/UBSan, 0-import wasm32-simd128)
    grp_bins = [
        ("gcc_o0", SWARM / "hologlyph_grp1_gcc_o0"),
        ("gcc_o3", SWARM / "hologlyph_grp1_gcc_o3"),
        ("clang_o3", SWARM / "hologlyph_grp1_clang_o3"),
        ("asan", SWARM / "hologlyph_grp1_asan"),
    ]
    grp_hashes = {}
    for label, bpath in grp_bins:
        p = run_cmd([str(bpath), "--selfcheck"])
        if p.returncode == 0:
            j = json.loads(p.stdout)
            grp_hashes[label] = j["parity_checksum64"] if j.get("passed") == 1 else "FAIL"
        else:
            grp_hashes[label] = "ERR"

    wp = run_cmd(["node", str(SWARM / "test_wasm_parity.mjs"), str(WASM / "hologlyph_grp1.wasm")])
    wj = json.loads(wp.stdout) if wp.returncode == 0 else {}
    grp_hashes["wasm32_simd128"] = wj.get("parity_checksum64", "ERR") if wj.get("passed") == 1 else "FAIL"

    grp_vals = set(grp_hashes.values())
    check(
        "grp1_5target_wasm_bit_exact_parity",
        len(grp_vals) == 1 and next(iter(grp_vals)).startswith("0x") and wj.get("wasm_imports") == 0,
        f"hashes={grp_hashes}, wasm_imports={wj.get('wasm_imports')}, wasm_bytes={wj.get('wasm_bytes')}",
    )
    check(
        "grp1_pulsar_pbit_and_tamper",
        wj.get("pbit_slab_bytes") == 237600 and wj.get("tamper_caught") == 128 and wj.get("grp1_form_valid") == 1
        and wj.get("collinear_rejected") == 1 and wj.get("ocp_conflicts_total") == 0,
        f"pbit={wj.get('pbit_slab_bytes')} B, tamper={wj.get('tamper_caught')}/128, grp1={wj.get('grp1_form_valid')}",
    )

    # 4. RTX 3070 HyperFactored-IPR SwarmChamber Receipt Verification
    gpu = json.loads((RES / "hologlyph_opt_sm86.results.json").read_text())
    cand_cons = (gpu["clean_count"] + gpu["repaired_count"] + gpu["quarantined_count"] == gpu["total_candidates"])
    eval_cons = (
        gpu["evals_phase1"] + gpu["evals_phase2a"] + gpu["evals_phase2b"] == gpu["total_evals"]
        and gpu["evals_phase2b"] == gpu["repaired_count"] * 67
    )
    check("gpu_hyperfactored_conservation",
          cand_cons and eval_cons and gpu["hyperfactored_inv_errors"] == 0 and gpu["duplicate_count"] == 0
          and gpu["softwarp_heavy_tail_pct"] >= 5.0 and gpu["byzantine_quarantined"] == gpu["byzantine_injected"],
          f"evals={gpu['total_evals']}, inv_err={gpu['hyperfactored_inv_errors']}, byz={gpu['byzantine_quarantined']}/{gpu['byzantine_injected']}")

    check("gpu_roofline_and_zero_hot_io",
          gpu["tile_working_set_bytes"] < gpu["l2_cache_bytes"]
          and gpu["h2d_law_upload_bytes"] == 0
          and gpu["hot_disk_write_bytes_delta"] == 0
          and gpu["active_utilization_pct"] >= 95.0
          and gpu["burst_reserve_pct"] <= 5.0
          and gpu["hwm1_clean_verify"] == 1
          and gpu["hwm1_tamper_caught"] == 128,
          f"tile={gpu['tile_working_set_bytes']} B < L2={gpu['l2_cache_bytes']} B, hot_disk={gpu['hot_disk_write_bytes_delta']} B")

    check("gpu_strictly_beats_v030_champion",
          gpu["strictly_beats_v030_champion"] == 1
          and gpu["champion"]["min_chamfer_22_q16"] > 15048
          and gpu["champion"]["min_chamfer_64_q16"] > 18315
          and gpu["champion"]["antipodal_sep_q16"] > 24758,
          f"cand={gpu['champion']['cand_id']}, min22={gpu['champion']['min_chamfer_22_q16']}, min64={gpu['champion']['min_chamfer_64_q16']}, anti={gpu['champion']['antipodal_sep_q16']}")

    # 5. Wave B+ Optimality, Impartial Zero-Crop Test 1A, Whole-Plate Stress & QR Head-to-Head
    bench = json.loads((RES / "hologlyph_v040_bench.results.json").read_text())
    pk = bench["packing_optimality"]
    ent = bench["entropy_collapse_ledger"]
    t1a = bench["impartial_test1a_zero_crop"]
    cam = bench["whole_plate_camera_stress"]
    qrh = bench["qr_head_to_head"]

    check("tammes_packing_and_entropy_ledger",
          pk["packing_efficiency_64_pct"] >= 85.0 and pk["packing_efficiency_22_pct"] >= 60.0
          and pk["n5_rewind_err"] == 0.0 and ent["conservation_residual_bits"] < 1e-6,
          f"eff64={pk['packing_efficiency_64_pct']}%, eff22={pk['packing_efficiency_22_pct']}%, residual={ent['conservation_residual_bits']}")

    check("impartial_test1a_zero_crop_gates",
          t1a["crop_bits"] == 0 and t1a["n_null_alphabets"] >= 20
          and t1a["z_blind8_sigma"] >= 16.0 and t1a["z_full22_sigma"] >= 24.0,
          f"Full-22=+{t1a['z_full22_sigma']} sigma, Blind-8=+{t1a['z_blind8_sigma']} sigma, crop_bits={t1a['crop_bits']}")

    check("whole_plate_100_camera_zero_breaker_defeats",
          cam["plates_tested"] >= 100
          and cam["plates_recovered_exact"] == cam["plates_tested"]
          and cam["breaker_defeats"] == 0
          and cam["ocp_bank_conflicts_total"] == 0
          and cam["collinear_nc_rejected"] == cam["collinear_nc_tested"],
          f"{cam['plates_recovered_exact']}/{cam['plates_tested']} exact, defeats={cam['breaker_defeats']}, healed={cam['total_rs_shards_healed']}, collinear={cam['collinear_nc_rejected']}/{cam['collinear_nc_tested']}")

    obs = qrh["obstruction_theorem_1_csprng"]
    p_names = {row["payload_name"] for row in qrh["payload_comparison"]}
    check("qr_head_to_head_and_obstruction_thm1",
          {"180B", "1024B", "2953B", "NC_CSPRNG_1024B"}.issubset(p_names)
          and obs["impossible_compression_detected"] == 0
          and obs["zlib_level9_ratio"] >= 0.98
          and all(r["hologlyph64_grp1"]["crypto_tamper_refusal_128b"] == 128 for r in qrh["payload_comparison"]),
          f"payloads={sorted(p_names)}, csprng_zlib={obs['zlib_level9_ratio']}")

    # 6. Lean 4.37.1 Formal Proof Spine (HoloGlyphOptimality.lean)
    lean_bin = Path.home() / ".elan" / "bin" / "lean"
    if not lean_bin.exists():
        lean_bin = Path("lean")
    lean_env = dict(**__import__("os").environ, LEAN_PATH=f"{PULSAR_LEAN}:.")
    lp = subprocess.run(
        [str(lean_bin), "-R", ".", "-DwarningAsError=true", "HoloGlyphOptimality.lean"],
        cwd=str(LEAN_DIR), env=lean_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    )
    lean_src = (LEAN_DIR / "HoloGlyphOptimality.lean").read_text()
    lean_no_comments = re.sub(r"/-.*?-/", "", lean_src, flags=re.DOTALL)
    lean_no_comments = re.sub(r"--[^\n]*", "", lean_no_comments)
    no_sorry = (
        re.search(r"\bsorry\b", lean_no_comments) is None
        and re.search(r"\bnative_decide\b", lean_no_comments) is None
        and "sorryAx" not in lp.stdout
        and "Lean.ofReduceBool" not in lp.stdout
    )
    check("lean4_hologlyph_optimality_kernel_ok", lp.returncode == 0 and no_sorry,
          f"rc={lp.returncode}, sorry_free={no_sorry}")

    # 7. Offline Cartridge Studio & Zero-Assert / Zero-Placeholder Hygiene
    studio_ok = (ROOT / "visualizer" / "hologlyph_cartridge_studio.html").exists() and (WASM / "hologlyph_grp1_b64.js").exists()
    check("offline_cartridge_studio_present", studio_ok)

    py_files = [ROOT / "experiments" / "hologlyph_v040_bench.py", ROOT / "experiments" / "verify_hologlyph_v040.py"]
    assert_hits = []
    for pf in py_files:
        for ln_no, ln in enumerate(pf.read_text().splitlines(), 1):
            if re.match(r"^\s*assert\b", ln):
                assert_hits.append(f"{pf.name}:{ln_no}")
    check("zero_assert_in_v040_python", len(assert_hits) == 0, f"hits={assert_hits}")

    c_files = [
        SWARM / "hologlyph_opt_common.h",
        SWARM / "hologlyph_opt_cpu.c",
        SWARM / "hologlyph_opt_sm86.cu",
        SWARM / "hologlyph_grp1_core.h",
        SWARM / "hologlyph_grp1_core.c",
        SWARM / "hologlyph_grp1_cli.c",
    ]
    bad_tokens = []
    for cf in c_files:
        txt = cf.read_text()
        if "TODO" in txt or "FIXME" in txt or (chr(47) + "home" + chr(47)) in txt:
            bad_tokens.append(cf.name)
    check("zero_todo_or_hardcoded_home_in_c", len(bad_tokens) == 0, f"flagged={bad_tokens}")

    passed = sum(1 for _, ok, _ in checks if ok)
    total = len(checks)
    print(f"\nSUMMARY: {passed}/{total} checks passed — {'DAAT_CERTIFIED' if passed == total else 'FAILED'}")
    sys.exit(0 if passed == total else 1)


if __name__ == "__main__":
    main()
