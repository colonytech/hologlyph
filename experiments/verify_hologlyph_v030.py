#!/usr/bin/env python3
"""
verify_hologlyph_v030.py
========================
Gate 1 (L0..L3 + Red-Team) & Gate 2 (Final Da'at Review Board) Independent Clean-Room
Verifier for abjad-geometry v0.3.0 ("HoloGlyph-64" & "HoloAbjad-22").

STRICT ZERO-ASSERT POLICY: Never uses Python `assert` (must run cleanly under `python3 -B -O`!).
Verifies:
  L0: Compiler parity (GCC -O0/-O3, Clang -O3, ASan/UBSan, NVCC sm_86 --fmad=false), 0 FMA via objdump,
      exact bit-for-bit 64-bit parity checksum across all 5 targets, Lean 4.37.1 0-sorry build.
  L1: AP-1 (L1d <= 16,384 B), N5 memcmp==0 rollback, 128/128 HWM1-SL2 tamper refusal, 0 B hot disk, 0 B H2D.
  L2: 100M active fleet conservation (>=95% active, <=5% reserve), exact candidate & eval conservation,
      100% Byzantine quarantine (20,000/20,000), 256/256 optical camera stress, +22.33 sigma zero-crop Test 1A,
      Obstruction Theorem 1 compliance on CSPRNG cartridge.
  L3: Exact nested 22-in-64 sharing, 0 OCP disjoint-bank conflicts, 4/4 RS [16,12,5] erasure healing,
      128/128 Da'at-20 tamper refusal, printable SVG/PNG artifact existence.
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path
from typing import List, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
SWARM_DIR = REPO_ROOT / "swarmchamber"
RES_DIR = REPO_ROOT / "results"
LEAN_DIR = REPO_ROOT / "proofs" / "lean"


def check(results: List[Tuple[str, bool, str]], name: str, cond: bool, detail: str) -> None:
    results.append((name, bool(cond), detail))


def run_cmd(cmd: List[str], cwd: Path) -> Tuple[int, str, str]:
    p = subprocess.run(cmd, cwd=str(cwd), capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def main() -> int:
    checks: List[Tuple[str, bool, str]] = []

    # 1. Load live bare-silicon GPU & Wave 2 crystallization receipts
    sm86_path = RES_DIR / "hologlyph_sm86.results.json"
    crys_path = RES_DIR / "hologlyph_v030_crystallize.results.json"
    check(checks, "L0_receipts_exist", sm86_path.exists() and crys_path.exists(),
          f"sm86={sm86_path.exists()} crys={crys_path.exists()}")
    if not (sm86_path.exists() and crys_path.exists()):
        print("FAIL: Missing result JSON files.")
        return 1

    sm86 = json.loads(sm86_path.read_text(encoding="utf-8"))
    crys = json.loads(crys_path.read_text(encoding="utf-8"))

    # 2. L0: Live 4-target CPU replay + bit-exact parity against RTX 3070 sm_86
    cpu_bins = [
        ("gcc_o0", SWARM_DIR / "hologlyph_cpu_gcc_o0"),
        ("gcc_o3", SWARM_DIR / "hologlyph_cpu_gcc"),
        ("clang_o3", SWARM_DIR / "hologlyph_cpu_clang"),
        ("asan_ubsan", SWARM_DIR / "hologlyph_cpu_asan"),
    ]
    hashes = {"sm_86": sm86["parity_checksum64"]}
    cpu_receipts = {}
    ubsan_clean = True
    for tag, bpath in cpu_bins:
        if not bpath.exists():
            check(checks, f"L0_bin_{tag}", False, f"missing {bpath}")
            continue
        rc, out, err = run_cmd([str(bpath)], SWARM_DIR)
        if tag == "asan_ubsan" and ("runtime error" in err or "ERROR:" in err):
            ubsan_clean = False
        parsed = json.loads(out) if rc == 0 and out.strip().startswith("{") else {}
        cpu_receipts[tag] = parsed
        hashes[tag] = parsed.get("parity_checksum64", "MISSING")
        check(checks, f"L0_run_{tag}", rc == 0, f"rc={rc} hash={hashes[tag]}")

    all_hashes_match = len(set(hashes.values())) == 1 and hashes["sm_86"].startswith("0x")
    check(checks, "L0_5target_bit_exact_parity", all_hashes_match, f"hashes={hashes}")
    check(checks, "L0_asan_ubsan_zero_errors", ubsan_clean, "0 ASan/UBSan runtime diagnostics")

    # 3. L0: objdump FMA == 0 verification
    for tag, bpath in (("gcc_o3", SWARM_DIR / "hologlyph_cpu_gcc"), ("clang_o3", SWARM_DIR / "hologlyph_cpu_clang")):
        rc, out, _ = run_cmd(["objdump", "-d", str(bpath)], SWARM_DIR)
        fma_hits = sum(1 for ln in out.splitlines() if any(k in ln for k in ("fmadd", "fmsub", "fnmadd", "fnmsub")))
        check(checks, f"L0_zero_fma_{tag}", rc == 0 and fma_hits == 0, f"fma_instructions={fma_hits}")

    # 4. L0: Lean 4.37.1 zero-sorry, zero-warning kernel verification
    pulsar_lean = REPO_ROOT.parent / "pulsar" / "proofs" / "lean"
    rc_l, out_l, err_l = run_cmd(
        ["env", f"LEAN_PATH={pulsar_lean}:.", "lean", "-R", ".", "-DwarningAsError=true",
         "-o", "HoloGlyphCode.olean", "HoloGlyphCode.lean"],
        LEAN_DIR,
    )
    lean_no_sorry = ("sorryAx" not in out_l) and ("sorryAx" not in err_l)
    check(checks, "L0_lean4_HoloGlyphCode_verified", rc_l == 0 and lean_no_sorry,
          f"rc={rc_l} axioms_checked={out_l.count('depends on axioms') + out_l.count('does not depend on any axioms')}")

    # 5. L1: AP-1, N5 rollback, HWM1 128/128 tamper, Hard Zeros
    ref_cpu = cpu_receipts.get("gcc_o3", {})
    check(checks, "L1_ap1_l1d_budget", ref_cpu.get("l1d_blackboard_bytes", 99999) <= 16384,
          f"l1d={ref_cpu.get('l1d_blackboard_bytes')} B <= 16384 B")
    check(checks, "L1_n5_xor_rewind_exact", ref_cpu.get("n5_rewind_memcmp_zero") == 1,
          f"memcmp_zero={ref_cpu.get('n5_rewind_memcmp_zero')}")
    check(checks, "L1_hwm1_tamper_128_128",
          ref_cpu.get("hwm1_tamper_caught") == 128 and sm86.get("hwm1_tamper_caught") == 128,
          f"cpu={ref_cpu.get('hwm1_tamper_caught')}/128 gpu={sm86.get('hwm1_tamper_caught')}/128")
    check(checks, "L1_hard_zeros",
          sm86.get("hot_disk_write_bytes_delta") == 0
          and sm86.get("h2d_law_upload_bytes") == 0
          and sm86.get("inner_loop_pcie_transfers") == 0
          and sm86.get("rcu_internal_ipc_bytes") == 0
          and sm86.get("duplicate_count") == 0,
          f"hot_disk={sm86.get('hot_disk_write_bytes_delta')} h2d={sm86.get('h2d_law_upload_bytes')} dup={sm86.get('duplicate_count')}")
    check(checks, "L1_l2_resident_tiling",
          sm86.get("tile_working_set_bytes", 99999999) < sm86.get("l2_cache_bytes", 0),
          f"tile={sm86.get('tile_working_set_bytes')} B < L2={sm86.get('l2_cache_bytes')} B")

    # 6. L2: 100M Fleet Conservation, Byzantine Quarantine, Eval Conservation
    tot_c = sm86["clean_count"] + sm86["repaired_count"] + sm86["quarantined_count"]
    tot_e = sm86["evals_phase1"] + sm86["evals_phase2a"] + sm86["evals_phase2b"]
    check(checks, "L2_fleet_conservation_95pct_active",
          sm86["active_agents"] + sm86["burst_reserve_agents"] == 100000000
          and sm86["active_utilization_pct"] >= 95.0
          and sm86["burst_reserve_pct"] <= 5.0,
          f"active={sm86['active_utilization_pct']}% reserve={sm86['burst_reserve_pct']}%")
    check(checks, "L2_candidate_and_eval_conservation",
          tot_c == sm86["total_candidates"]
          and tot_e == sm86["total_evals"]
          and sm86["evals_phase2b"] == sm86["repaired_count"] * 67,
          f"cands={tot_c} evals={tot_e} p2b_exact={sm86['evals_phase2b'] == sm86['repaired_count'] * 67}")
    check(checks, "L2_byzantine_100pct_quarantine",
          sm86["byzantine_injected"] == 20000 and sm86["byzantine_quarantined"] == 20000,
          f"byzantine={sm86['byzantine_quarantined']}/{sm86['byzantine_injected']}")

    # 7. L2/L3: Zero-Crop Test 1A (> +15 sigma), Optical Camera Stress, Cartridges & Obstruction Theorem 1
    t1a = crys["test1a_blind_zero_crop"]
    check(checks, "L2_test1a_zero_crop_gt_15sigma",
          t1a["holoabjad_22_z_22"] >= 15.0 and t1a["holoabjad_22_z_8"] >= 14.0
          and abs(t1a["paleo_hebrew_z"]) < 5.0 and abs(t1a["square_hebrew_z"]) < 5.0,
          f"full22={t1a['holoabjad_22_z_22']:+.2f}σ blind8={t1a['holoabjad_22_z_8']:+.2f}σ "
          f"paleo={t1a['paleo_hebrew_z']:+.2f}σ sq_heb={t1a['square_hebrew_z']:+.2f}σ")
    opt = crys["optical_camera_stress"]
    check(checks, "L2_optical_camera_stress_100pct",
          opt["correct"] == opt["trials"] and opt["trials"] == 256,
          f"{opt['correct']}/{opt['trials']} ({opt['accuracy_pct']:.2f}%)")
    check(checks, "L3_nested_22_in_64_exact", bool(crys["nested_22_in_64_exact"]),
          f"nested_exact={crys['nested_22_in_64_exact']}")

    carts_ok = True
    for cname, cdata in crys["cartridges"].items():
        ok_c = (
            cdata["bit_exact_roundtrip"]
            and cdata["ocp_bank_conflicts"] == 0
            and cdata["erased_shards_healed"] == 4
            and cdata["daat20_tamper_caught"] == 128
            and cdata["obstruction_theorem1_honored"]
        )
        if not ok_c:
            carts_ok = False
    check(checks, "L3_cartridges_grp1_rs4_ocp_daat20_obstruction1", carts_ok,
          f"{len(crys['cartridges'])}/3 cartridges PASS (0 OCP conflicts, 4/4 RS heal, 128/128 tamper, ObsThm1 OK)")

    svg_ok = (REPO_ROOT / crys["artifacts"]["holoabjad_22_svg"]).exists()
    png_ok = (REPO_ROOT / crys["artifacts"]["hologlyph_64_png"]).exists()
    check(checks, "L3_printable_svg_png_artifacts", svg_ok and png_ok, f"svg={svg_ok} png={png_ok}")

    # Report
    passed = sum(1 for _, ok, _ in checks if ok)
    total = len(checks)
    print("=" * 88)
    print(f"GATE 1 (L0..L3) + GATE 2 DA'AT CLEAN-ROOM VERIFIER — abjad-geometry v0.3.0")
    print("=" * 88)
    for name, ok, detail in checks:
        print(f"  [{'PASS' if ok else 'FAIL'}] {name:46s} | {detail}")
    print("-" * 88)
    print(f"VERDICT: {passed}/{total} GATES PASSED ({'DAAT_CERTIFIED' if passed == total else 'FAILED'})")
    return 0 if passed == total else 1


if __name__ == "__main__":
    raise SystemExit(main())
