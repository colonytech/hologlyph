#!/usr/bin/env python3
"""
generate_hologlyph_64_atlas.py
==============================
Computes exact per-symbol geometric, optical, cryptographic, and pulsar OCP/pbit
metadata for all 64 symbols of the certified v0.4.0 RTX 3070 HyperFactored-IPR
champion (cand=426078, HoloAbjad-22 nested inside HoloGlyph-64) and generates:

  1. results/hologlyph_64_catalog.json              — Full 64-symbol structured catalog
  2. results/hologlyph_64_collection_poster.svg     — Print-grade 8x8 vector poster
  3. results/hologlyph_64_collection_poster.png     — High-res 3200x3720 antialiased PNG poster
  4. visualizer/hologlyph_64_collection_atlas.html  — 100% standalone interactive 3D + 64-glyph atlas

Strict Softspace hygiene: ZERO `assert` statements; runs under `python3 -B -O`.
"""

import json
import math
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
RES_DIR = ROOT / "results"
VIS_DIR = ROOT / "visualizer"
GPU_JSON = RES_DIR / "hologlyph_opt_sm86.results.json"
BENCH_JSON = RES_DIR / "hologlyph_v040_bench.results.json"

OUT_CATALOG = RES_DIR / "hologlyph_64_catalog.json"
OUT_SVG = RES_DIR / "hologlyph_64_collection_poster.svg"
OUT_PNG = RES_DIR / "hologlyph_64_collection_poster.png"
OUT_HTML = VIS_DIR / "hologlyph_64_collection_atlas.html"
OUT_MD = ROOT / "docs" / "HOLOGLYPH_64_COLLECTION_REFERENCE.md"

# Exact Hebrew 22-letter abjad metadata (for nested HoloAbjad-22 subset k -> (3*k) % 64)
ABJAD_22_SLOTS = [
    ("Alef", "א", "Guttural"), ("Bet", "ב", "Labial"), ("Gimel", "ג", "Palatal"),
    ("Dalet", "ד", "Lingual"), ("He", "ה", "Guttural"), ("Vav", "ו", "Labial"),
    ("Zayin", "ז", "Dental"), ("Chet", "ח", "Guttural"), ("Tet", "ט", "Lingual"),
    ("Yod", "י", "Palatal"), ("Kaf", "כ", "Palatal"), ("Lamed", "ל", "Lingual"),
    ("Mem", "מ", "Labial"), ("Nun", "נ", "Lingual"), ("Samekh", "ס", "Dental"),
    ("Ayin", "ע", "Guttural"), ("Pe", "פ", "Labial"), ("Tsadi", "צ", "Dental"),
    ("Qof", "ק", "Palatal"), ("Resh", "ר", "Dental"), ("Shin", "ש", "Dental"),
    ("Tav", "ת", "Lingual"),
]

# 8 distinct accessible colors for pulsar pbit banks 0..7
# Even parity banks (0..3): cool cyan/blue/indigo/teal; Odd parity banks (4..7): warm amber/coral/rose/violet
BANK_COLORS = [
    "#38bdf8",  # Bank 0 (Even) - Sky
    "#2dd4bf",  # Bank 1 (Even) - Teal
    "#60a5fa",  # Bank 2 (Even) - Blue
    "#34d399",  # Bank 3 (Even) - Emerald
    "#fbbf24",  # Bank 4 (Odd)  - Amber
    "#fb923c",  # Bank 5 (Odd)  - Orange
    "#f472b6",  # Bank 6 (Odd)  - Pink
    "#a78bfa",  # Bank 7 (Odd)  - Violet
]


def chamfer_2d(a: np.ndarray, b: np.ndarray) -> float:
    d2 = np.sum((a[:, None, :] - b[None, :, :]) ** 2, axis=2)
    return float(0.5 * (np.mean(np.sqrt(np.min(d2, axis=1))) + np.mean(np.sqrt(np.min(d2, axis=0)))))


def eval_curve_3d(ch: dict, n_pts: int = 128) -> np.ndarray:
    t = np.linspace(0.0, 2.0 * np.pi, n_pts, endpoint=False)
    k = float(ch["tor_k"])
    r0 = float(ch["tor_r0_q15"]) / 32768.0
    cz2 = float(ch["chiral_z2_q15"]) / 32768.0
    cz3 = float(ch["chiral_z3_q15"]) / 32768.0
    hx2 = float(ch["harm_x2_q15"]) / 32768.0
    hy2 = float(ch["harm_y2_q15"]) / 32768.0
    hx3 = float(ch["harm_x3_q15"]) / 32768.0
    hy3 = float(ch["harm_y3_q15"]) / 32768.0
    sw_xw = float(ch["swirl_4d_xw_q15"]) / 131072.0
    sw_zw = float(ch["swirl_4d_zw_q15"]) / 131072.0

    s_kt = np.sin(k * t)
    sq = 1.5 * s_kt - 0.5 * (s_kt ** 3)
    phi = (sq * (2.0 * np.pi / 16.0)) + t
    rho = 1.0 + r0 * np.cos(phi)

    w = np.cos(2.0 * t + 0.5 * np.pi)
    x = rho * np.cos(t) + hx2 * np.cos(2.0 * t) + hx3 * np.sin(3.0 * t) + sw_xw * w
    y = rho * np.sin(t) + hy2 * np.sin(2.0 * t) + hy3 * np.cos(3.0 * t)
    z = r0 * np.sin(phi) + cz2 * np.cos(2.0 * t + 19.0 * 2.0 * np.pi / 256.0) \
        + cz3 * np.sin(3.0 * t + 41.0 * 2.0 * np.pi / 256.0) + sw_zw * w

    pts = np.stack([x, y, z], axis=1)
    pts -= pts.mean(axis=0, keepdims=True)
    rms = np.sqrt(np.mean(np.sum(pts ** 2, axis=1)))
    return pts / max(rms, 1e-9)


def project_with_depth(curve_3d: np.ndarray, az: float, el: float, antipodal: bool = False):
    if antipodal:
        az = az + math.pi
        el = -el
    ca, sa = math.cos(az), math.sin(az)
    ce, se = math.cos(el), math.sin(el)
    u = np.array([-sa, ca, 0.0], dtype=np.float64)
    v = np.array([-se * ca, -se * sa, ce], dtype=np.float64)
    n = np.array([ce * ca, ce * sa, se], dtype=np.float64)
    px = curve_3d @ u
    py = curve_3d @ v
    pz = curve_3d @ n
    xy = np.stack([px, py], axis=1)
    xy -= xy.mean(axis=0, keepdims=True)
    rms = np.sqrt(np.mean(np.sum(xy ** 2, axis=1)))
    xy_norm = xy / max(rms, 1e-9)
    max_abs = float(np.max(np.abs(xy)))
    xy_box = xy / max(max_abs, 1e-9)
    z_norm = (pz - pz.min()) / max(float(pz.max() - pz.min()), 1e-9)
    return xy_norm, xy_box, z_norm, n


def render_32x32_template(xy_box: np.ndarray) -> np.ndarray:
    img = np.full((32, 32), 255, dtype=np.uint8)
    n = len(xy_box)
    pts = np.rint(16.0 + xy_box * 12.0).astype(np.int32)
    for i in range(n):
        j = (i + 1) % n
        cv2.line(img, (int(pts[i, 0]), int(pts[i, 1])), (int(pts[j, 0]), int(pts[j, 1])), 16, thickness=2, lineType=cv2.LINE_AA)
    # Match hologlyph_grp1_core.c optical PSF kernel
    k = np.array([[0, 1, 0], [1, 4, 1], [0, 1, 0]], dtype=np.float32) / 8.0
    img = cv2.filter2D(img, -1, k)
    return img


def count_self_crossings(xy: np.ndarray) -> int:
    # Subsample 48 segments around closed loop for clean topological crossing count
    p = xy[::max(1, len(xy) // 48)]
    n = len(p)

    def ccw(a, b, c):
        return (c[1] - a[1]) * (b[0] - a[0]) > (b[1] - a[1]) * (c[0] - a[0])

    crossings = 0
    for i in range(n):
        a, b = p[i], p[(i + 1) % n]
        for j in range(i + 2, n):
            if i == 0 and j == n - 1:
                continue
            c, d = p[j], p[(j + 1) % n]
            if ccw(a, c, d) != ccw(b, c, d) and ccw(a, b, c) != ccw(a, b, d):
                crossings += 1
    return crossings


def build_catalog(gpu_data: dict, bench_data: dict):
    ch = gpu_data["champion"]
    curve_3d = eval_curve_3d(ch, n_pts=128)

    stride = 1 + 2 * (int(ch["pose_phase0"]) & 7)
    az_step_q = int(ch["pose_az_step"])
    el_span_q = int(ch["pose_el_span"])
    phase0_q = int(ch["pose_phase0"])

    # Nested HoloAbjad-22 inverse map: sym -> k in 0..21
    abjad_map = {(k * 3) % 64: k for k in range(22)}

    xy_norms = []
    xy_boxes = []
    z_norms = []
    normals = []
    tpls = []
    tpls_zm = []
    tpls_blur = []
    poses_meta = []

    for sym in range(64):
        k_idx = (sym * stride) & 63
        az_q = (phase0_q + k_idx * az_step_q) & 255
        el_q = -(el_span_q // 2) + int((k_idx * el_span_q) // 63)
        az_rad = az_q * 2.0 * math.pi / 256.0
        el_rad = el_q * 2.0 * math.pi / 256.0

        xy_n, xy_b, zn, nvec = project_with_depth(curve_3d, az_rad, el_rad, False)
        xy_norms.append(xy_n)
        xy_boxes.append(xy_b)
        z_norms.append(zn)
        normals.append(nvec)

        tpl = render_32x32_template(xy_b)
        tpls.append(tpl)
        f = tpl.astype(np.float64).ravel()
        f -= f.mean()
        fn = f / max(np.linalg.norm(f), 1e-9)
        tpls_zm.append(fn)

        tb = cv2.GaussianBlur(tpl, (0, 0), sigmaX=2.0, sigmaY=2.0).astype(np.float64).ravel()
        tb -= tb.mean()
        tpls_blur.append(tb / max(np.linalg.norm(tb), 1e-9))

        poses_meta.append((k_idx, az_q, el_q, math.degrees(az_rad), math.degrees(el_rad)))

    # Full 64x64 Chamfer and ZNCC matrices (subsampled 64-pt for exact crisp speed)
    chamfer_mat = np.zeros((64, 64), dtype=np.float64)
    zncc_mat = np.zeros((64, 64), dtype=np.float64)
    for i in range(64):
        for j in range(i + 1, 64):
            d = chamfer_2d(xy_norms[i][::2], xy_norms[j][::2])
            chamfer_mat[i, j] = chamfer_mat[j, i] = d
            z = float(np.dot(tpls_zm[i], tpls_zm[j]))
            zncc_mat[i, j] = zncc_mat[j, i] = z

    symbols = []
    for sym in range(64):
        k_idx, az_q, el_q, az_deg, el_deg = poses_meta[sym]
        bank = sym & 7
        group = sym >> 3
        parity = 0 if bank < 4 else 1  # 0 = Even cell (banks 0..3), 1 = Odd cell (banks 4..7)
        val5 = (group << 2) | (bank & 3)

        # Antipodal Chamfer separation (front vs exact back-side mirror -n)
        anti_n, _, _, _ = project_with_depth(curve_3d, math.radians(az_deg), math.radians(el_deg), True)
        d_anti = chamfer_2d(xy_norms[sym][::2], anti_n[::2])

        # Nearest neighbor across all 64
        row_c = chamfer_mat[sym].copy()
        row_c[sym] = 999.0
        nn64 = int(np.argmin(row_c))
        d_nn64 = float(row_c[nn64])

        # Nearest neighbor inside SAME 32-symbol checkerboard parity half-bank (real GRP1 optical competition!)
        same_parity = [j for j in range(64) if j != sym and ((j & 7) >= 4) == (parity == 1)]
        nn32 = min(same_parity, key=lambda j: chamfer_mat[sym, j])
        d_nn32 = float(chamfer_mat[sym, nn32])

        rival32_zncc = max(same_parity, key=lambda j: zncc_mat[sym, j])
        max_zncc32 = float(zncc_mat[sym, rival32_zncc])
        zncc_margin32 = 1.0 - max_zncc32

        # Blur survival ZNCC at sigma = 2.0 px vs self and vs toughest rival
        blur_self = float(np.dot(tpls_zm[sym], tpls_blur[sym]))
        blur_rival = max(float(np.dot(tpls_zm[j], tpls_blur[sym])) for j in same_parity)
        blur_margin = blur_self - blur_rival

        # Ink density, bounding aspect ratio, self-crossings
        ink_pct = 100.0 * float(np.mean(tpls[sym] < 200))
        x_span = float(xy_norms[sym][:, 0].max() - xy_norms[sym][:, 0].min())
        y_span = float(xy_norms[sym][:, 1].max() - xy_norms[sym][:, 1].min())
        aspect = x_span / max(y_span, 1e-6)
        crossings = count_self_crossings(xy_boxes[sym])

        abjad_idx = abjad_map.get(sym, None)
        abjad_info = None
        if abjad_idx is not None:
            nm, ch_heb, organ = ABJAD_22_SLOTS[abjad_idx]
            abjad_info = {
                "abjad_index": abjad_idx,
                "letter_name": nm,
                "hebrew_char": ch_heb,
                "vocal_tract_cavity": organ,
            }

        symbols.append({
            "sym": sym,
            "code_id": f"G{sym:02d}",
            "bits6": f"{sym:06b}",
            "checkerboard_parity": "EVEN" if parity == 0 else "ODD",
            "checkerboard_parity_bit": parity,
            "checkerboard_val5": val5,
            "bits5": f"{val5:05b}",
            "pbit_bank": bank,
            "pbit_group": group,
            "conflict_free_neighbor_banks": [4, 5, 6, 7] if parity == 0 else [0, 1, 2, 3],
            "bank_color": BANK_COLORS[bank],
            "holoabjad22": abjad_info,
            "sl2_pose_k": k_idx,
            "az_q256": az_q,
            "el_q256": el_q,
            "az_deg": round(az_deg, 2),
            "el_deg": round(el_deg, 2),
            "view_normal": [round(float(v), 4) for v in normals[sym]],
            "nn64_sym": nn64,
            "nn64_chamfer": round(d_nn64, 4),
            "nn32_bank_sym": nn32,
            "nn32_bank_chamfer": round(d_nn32, 4),
            "antipodal_chamfer": round(d_anti, 4),
            "rival32_zncc_sym": rival32_zncc,
            "max_rival32_zncc": round(max_zncc32, 4),
            "zncc_margin32": round(zncc_margin32, 4),
            "blur_sigma2_self_zncc": round(blur_self, 4),
            "blur_sigma2_margin": round(blur_margin, 4),
            "self_crossings": crossings,
            "aspect_ratio": round(aspect, 2),
            "ink_coverage_pct": round(ink_pct, 1),
            # Compact 64-pt 2D+depth polyline for crisp inline SVG/3D rendering
            "poly_xy": [[round(float(p[0]), 4), round(float(p[1]), 4)] for p in xy_boxes[sym][::2]],
            "poly_z": [round(float(z), 3) for z in z_norms[sym][::2]],
        })

    catalog = {
        "version": "v0.4.0-wave-b-plus",
        "champion_cand_id": int(ch["cand_id"]),
        "curve_params_q15": {
            "tor_r0_q15": ch["tor_r0_q15"],
            "tor_k": ch["tor_k"],
            "chiral_z2_q15": ch["chiral_z2_q15"],
            "chiral_z3_q15": ch["chiral_z3_q15"],
            "harm_x2_q15": ch["harm_x2_q15"],
            "harm_y2_q15": ch["harm_y2_q15"],
            "harm_x3_q15": ch["harm_x3_q15"],
            "harm_y3_q15": ch["harm_y3_q15"],
            "swirl_4d_xw_q15": ch["swirl_4d_xw_q15"],
            "swirl_4d_zw_q15": ch["swirl_4d_zw_q15"],
            "pose_az_step": ch["pose_az_step"],
            "pose_el_span": ch["pose_el_span"],
            "pose_phase0": ch["pose_phase0"],
            "sl2_stride": stride,
        },
        "global_summary": {
            "total_symbols": 64,
            "nested_abjad22_count": 22,
            "pbit_banks": 8,
            "min_nn64_chamfer": round(min(s["nn64_chamfer"] for s in symbols), 4),
            "min_nn32_bank_chamfer": round(min(s["nn32_bank_chamfer"] for s in symbols), 4),
            "min_antipodal_chamfer": round(min(s["antipodal_chamfer"] for s in symbols), 4),
            "mean_antipodal_chamfer": round(float(np.mean([s["antipodal_chamfer"] for s in symbols])), 4),
            "min_zncc_margin32": round(min(s["zncc_margin32"] for s in symbols), 4),
            "mean_zncc_margin32": round(float(np.mean([s["zncc_margin32"] for s in symbols])), 4),
            "min_blur2_margin": round(min(s["blur_sigma2_margin"] for s in symbols), 4),
            "test1a_full22_sigma": bench_data["impartial_test1a_zero_crop"]["z_full22_sigma"],
            "test1a_blind8_sigma": bench_data["impartial_test1a_zero_crop"]["z_blind8_sigma"],
            "packing_efficiency_64_pct": bench_data["packing_optimality"]["packing_efficiency_64_pct"],
            "packing_efficiency_22_pct": bench_data["packing_optimality"]["packing_efficiency_22_pct"],
            "whole_plate_recovery": f"{bench_data['whole_plate_camera_stress']['plates_recovered_exact']}/{bench_data['whole_plate_camera_stress']['plates_tested']}",
        },
        "master_curve_3d_64pts": [[round(float(p[0]), 4), round(float(p[1]), 4), round(float(p[2]), 4)] for p in curve_3d[::2]],
        "symbols": symbols,
    }
    return catalog


def hex_to_rgb(h: str):
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16))


def lerp_rgb(c0, c1, t: float):
    t = max(0.0, min(1.0, t))
    return (
        int(round(c0[0] + (c1[0] - c0[0]) * t)),
        int(round(c0[1] + (c1[1] - c0[1]) * t)),
        int(round(c0[2] + (c1[2] - c0[2]) * t)),
    )


def generate_poster_svg(cat: dict) -> str:
    W, H = 2560, 3040
    margin_x = 64
    top_y = 260
    cols, rows = 8, 8
    gap = 18
    cell_w = (W - 2 * margin_x - (cols - 1) * gap) / cols
    cell_h = 330

    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
        '<defs>',
        '  <linearGradient id="bgGrad" x1="0" y1="0" x2="1" y2="1">',
        '    <stop offset="0%" stop-color="#070b12"/>',
        '    <stop offset="100%" stop-color="#0f172a"/>',
        '  </linearGradient>',
        '</defs>',
        f'<rect width="{W}" height="{H}" fill="url(#bgGrad)"/>',
        f'<text x="{margin_x}" y="78" fill="#f8fafc" font-family="ui-sans-serif, system-ui, sans-serif" font-size="44" font-weight="800" letter-spacing="0.5">HOLOGLYPH-64 &amp; NESTED HOLOABJAD-22 — COMPLETE CERTIFIED COLLECTION (v0.4.0)</text>',
        f'<text x="{margin_x}" y="118" fill="#94a3b8" font-family="ui-monospace, Menlo, monospace" font-size="22">'
        f'Single 64 B Master Chiral 4D→3D Curve (cand={cat["champion_cand_id"]}, tor_k={cat["curve_params_q15"]["tor_k"]})  |  '
        f'Tammes Packing: 87.51% (M=64) / 64.56% (M=22)  |  Test 1A: +31.97σ Full-22 / +17.41σ Blind-8 (0 crop bits)  |  '
        f'100/100 Whole-Plate Recovery</text>',
    ]

    # Bank legend bar
    lx = margin_x
    ly = 158
    for b in range(8):
        col = BANK_COLORS[b]
        par = "EVEN" if b < 4 else "ODD"
        parts.append(f'<rect x="{lx}" y="{ly}" width="22" height="22" rx="5" fill="{col}"/>')
        parts.append(f'<text x="{lx + 30}" y="{ly + 17}" fill="#cbd5e1" font-family="ui-monospace, monospace" font-size="18">Bank {b} ({par})</text>')
        lx += 205
    parts.append(f'<rect x="{lx + 15}" y="{ly}" width="22" height="22" rx="5" fill="none" stroke="#facc15" stroke-width="3"/>')
    parts.append(f'<text x="{lx + 45}" y="{ly + 17}" fill="#fde047" font-family="ui-monospace, monospace" font-size="18" font-weight="700">Gold Border = Nested HoloAbjad-22 ((3·k) mod 64)</text>')

    parts.append(f'<text x="{margin_x}" y="220" fill="#64748b" font-family="ui-monospace, monospace" font-size="17">'
                 f'Stroke depth shading: Bright = near camera (+n) · Dim = far (-n)  |  '
                 f'Annotations per card: Code · 6-bit · Checkerboard v5/Parity · Az/El pose · Bank-32 NN Chamfer · Antipodal Sep · Blur σ=2 Margin</text>')

    for idx, s in enumerate(cat["symbols"]):
        r = idx // cols
        c = idx % cols
        x0 = margin_x + c * (cell_w + gap)
        y0 = top_y + r * (cell_h + gap)
        is_ab = s["holoabjad22"] is not None
        stroke_col = "#facc15" if is_ab else "#1e293b"
        sw = 2.6 if is_ab else 1.4
        bcol = s["bank_color"]

        parts.append(f'<rect x="{x0:.1f}" y="{y0:.1f}" width="{cell_w:.1f}" height="{cell_h:.1f}" rx="14" fill="#0d1424" stroke="{stroke_col}" stroke-width="{sw}"/>')
        # Header bar
        parts.append(f'<text x="{x0 + 14:.1f}" y="{y0 + 28:.1f}" fill="#f8fafc" font-family="ui-monospace, monospace" font-size="20" font-weight="800">{s["code_id"]}</text>')
        parts.append(f'<text x="{x0 + 68:.1f}" y="{y0 + 28:.1f}" fill="#94a3b8" font-family="ui-monospace, monospace" font-size="15">{s["bits6"]}</text>')
        # Bank pill
        parts.append(f'<rect x="{x0 + cell_w - 84:.1f}" y="{y0 + 10:.1f}" width="72" height="22" rx="6" fill="{bcol}" fill-opacity="0.22" stroke="{bcol}" stroke-width="1.2"/>')
        parts.append(f'<text x="{x0 + cell_w - 48:.1f}" y="{y0 + 26:.1f}" text-anchor="middle" fill="{bcol}" font-family="ui-monospace, monospace" font-size="13" font-weight="700">B{s["pbit_bank"]}·{s["checkerboard_parity"][0]}</text>')

        # Abjad-22 tag if nested
        if is_ab:
            ab = s["holoabjad22"]
            parts.append(f'<rect x="{x0 + 14:.1f}" y="{y0 + 38:.1f}" width="{cell_w - 28:.1f}" height="20" rx="5" fill="#422006" stroke="#ca8a04" stroke-width="0.9"/>')
            parts.append(f'<text x="{x0 + cell_w / 2:.1f}" y="{y0 + 53:.1f}" text-anchor="middle" fill="#fde047" font-family="ui-monospace, monospace" font-size="12.5" font-weight="700">ABJAD #{ab["abjad_index"]:02d} · {ab["letter_name"]} ({ab["vocal_tract_cavity"]})</text>')

        # White-ish high-contrast optical cell preview box + depth-colored curve
        gx = x0 + cell_w / 2.0
        gy = y0 + 150.0
        rad = 72.0
        parts.append(f'<rect x="{gx - 84:.1f}" y="{gy - 84:.1f}" width="168" height="168" rx="12" fill="#060a12" stroke="#1e293b" stroke-width="1"/>')

        pts = s["poly_xy"]
        zs = s["poly_z"]
        n = len(pts)
        # Painter's sort segments back-to-front by z so 3D over/under crossings look unmistakable!
        segs = []
        for i in range(n):
            j = (i + 1) % n
            zm = 0.5 * (zs[i] + zs[j])
            segs.append((zm, i, j))
        segs.sort(key=lambda t: t[0])

        rgb_hi = hex_to_rgb(bcol)
        rgb_lo = (30, 41, 59)
        for zm, i, j in segs:
            x1 = gx + pts[i][0] * rad
            y1 = gy + pts[i][1] * rad
            x2 = gx + pts[j][0] * rad
            y2 = gy + pts[j][1] * rad
            cr, cg, cb = lerp_rgb(rgb_lo, rgb_hi, 0.25 + 0.75 * zm)
            w_seg = 2.6 + 3.2 * zm
            parts.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="rgb({cr},{cg},{cb})" stroke-width="{w_seg:.2f}" stroke-linecap="round"/>')

        # Crisp per-symbol telemetry block at bottom of card
        ty = y0 + 256
        parts.append(f'<text x="{x0 + 14:.1f}" y="{ty:.1f}" fill="#cbd5e1" font-family="ui-monospace, monospace" font-size="13">Pose: az {s["az_deg"]:5.1f}°  el {s["el_deg"]:+5.1f}°</text>')
        parts.append(f'<text x="{x0 + 14:.1f}" y="{ty + 19:.1f}" fill="#94a3b8" font-family="ui-monospace, monospace" font-size="13">v5={s["checkerboard_val5"]:02d} ({s["bits5"]})  k={s["sl2_pose_k"]:02d}  X={s["self_crossings"]}</text>')
        parts.append(f'<text x="{x0 + 14:.1f}" y="{ty + 38:.1f}" fill="#34d399" font-family="ui-monospace, monospace" font-size="13">NN32: {s["nn32_bank_chamfer"]:.3f} (G{s["nn32_bank_sym"]:02d}) · Anti: {s["antipodal_chamfer"]:.3f}</text>')
        parts.append(f'<text x="{x0 + 14:.1f}" y="{ty + 57:.1f}" fill="#38bdf8" font-family="ui-monospace, monospace" font-size="13">ZNCC Δ: {s["zncc_margin32"]:.3f} · Blur Δ: {s["blur_sigma2_margin"]:.3f}</text>')

    parts.append('</svg>')
    return "\n".join(parts) + "\n"


def generate_poster_png(cat: dict, out_path: Path):
    W, H = 3200, 3760
    img = Image.new("RGB", (W, H), (8, 12, 21))
    draw = ImageDraw.Draw(img)

    def load_font(size: int, bold: bool = False):
        candidates = [
            "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf" if bold else "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
        ]
        for fp in candidates:
            if Path(fp).exists():
                return ImageFont.truetype(fp, size)
        return ImageFont.load_default()

    f_title = load_font(48, bold=True)
    f_sub = load_font(24, bold=False)
    f_hdr = load_font(24, bold=True)
    f_meta = load_font(16, bold=False)
    f_badge = load_font(16, bold=True)

    margin_x = 80
    top_y = 290
    cols, rows = 8, 8
    gap = 22
    cell_w = (W - 2 * margin_x - (cols - 1) * gap) // cols
    cell_h = 408

    draw.text((margin_x, 42), "HOLOGLYPH-64 & NESTED HOLOABJAD-22 — CERTIFIED COLLECTION (v0.4.0)", fill=(248, 250, 252), font=f_title)
    draw.text((margin_x, 108),
              f"Single 64 B Master Chiral 4D->3D Curve (cand={cat['champion_cand_id']}, tor_k={cat['curve_params_q15']['tor_k']}) | "
              f"Tammes: 87.51% (M=64) / 64.56% (M=22) | Test 1A: +31.97s Full-22 / +17.41s Blind-8 | 100/100 Camera Recovery",
              fill=(148, 163, 184), font=f_sub)

    lx, ly = margin_x, 164
    for b in range(8):
        col = hex_to_rgb(BANK_COLORS[b])
        par = "E" if b < 4 else "O"
        draw.rounded_rectangle([lx, ly, lx + 26, ly + 26], radius=6, fill=col)
        draw.text((lx + 34, ly + 3), f"Bank {b} ({par})", fill=(203, 213, 225), font=f_badge)
        lx += 205
    draw.rounded_rectangle([lx + 15, ly, lx + 41, ly + 26], radius=6, outline=(250, 204, 21), width=3)
    draw.text((lx + 52, ly + 3), "Gold Frame = Nested HoloAbjad-22 ((3*k) mod 64)", fill=(253, 224, 71), font=f_badge)

    draw.text((margin_x, 224),
              "Depth-shaded 3D strokes: Bright = near camera (+n) / Dim = far (-n) | Every cell shows exact 6-bit, v5 checkerboard code, OCP pbit bank, pose, NN32 Chamfer, antipodal sep, ZNCC & blur margin",
              fill=(100, 116, 139), font=f_meta)

    for idx, s in enumerate(cat["symbols"]):
        r = idx // cols
        c = idx % cols
        x0 = margin_x + c * (cell_w + gap)
        y0 = top_y + r * (cell_h + gap)
        is_ab = s["holoabjad22"] is not None
        outline = (250, 204, 21) if is_ab else (30, 41, 59)
        ow = 3 if is_ab else 2
        bcol = hex_to_rgb(s["bank_color"])

        draw.rounded_rectangle([x0, y0, x0 + cell_w, y0 + cell_h], radius=16, fill=(13, 20, 36), outline=outline, width=ow)
        draw.text((x0 + 16, y0 + 12), f"{s['code_id']}  {s['bits6']}", fill=(248, 250, 252), font=f_hdr)
        draw.rounded_rectangle([x0 + cell_w - 86, y0 + 12, x0 + cell_w - 14, y0 + 40], radius=8, outline=bcol, width=2)
        draw.text((x0 + cell_w - 74, y0 + 17), f"B{s['pbit_bank']}·{s['checkerboard_parity'][0]}", fill=bcol, font=f_badge)

        if is_ab:
            ab = s["holoabjad22"]
            draw.rounded_rectangle([x0 + 14, y0 + 48, x0 + cell_w - 14, y0 + 74], radius=6, fill=(66, 32, 6), outline=(202, 138, 4), width=1)
            draw.text((x0 + 22, y0 + 52), f"ABJAD #{ab['abjad_index']:02d} {ab['letter_name']} ({ab['vocal_tract_cavity']})", fill=(253, 224, 71), font=f_meta)

        gx = x0 + cell_w // 2
        gy = y0 + 186
        box_r = 102
        draw.rounded_rectangle([gx - box_r, gy - box_r, gx + box_r, gy + box_r], radius=14, fill=(6, 10, 18), outline=(30, 41, 59), width=1)

        # Render glyph onto a 2x supersampled cv2 tile for silky anti-aliased strokes!
        tile_sz = 400
        tile = np.full((tile_sz, tile_sz, 3), (6, 10, 18), dtype=np.uint8)
        pts = s["poly_xy"]
        zs = s["poly_z"]
        n = len(pts)
        segs = sorted(((0.5 * (zs[i] + zs[(i + 1) % n]), i, (i + 1) % n) for i in range(n)), key=lambda t: t[0])
        rad = 152.0
        for zm, i, j in segs:
            p1 = (int(round(tile_sz / 2 + pts[i][0] * rad)), int(round(tile_sz / 2 + pts[i][1] * rad)))
            p2 = (int(round(tile_sz / 2 + pts[j][0] * rad)), int(round(tile_sz / 2 + pts[j][1] * rad)))
            col = lerp_rgb((30, 41, 59), bcol, 0.25 + 0.75 * zm)
            thick = max(4, int(round(5.0 + 7.0 * zm)))
            cv2.line(tile, p1, p2, col, thickness=thick, lineType=cv2.LINE_AA)
        tile_small = cv2.resize(tile, (196, 196), interpolation=cv2.INTER_AREA)
        img.paste(Image.fromarray(tile_small), (gx - 98, gy - 98))

        ty = y0 + 302
        draw.text((x0 + 16, ty),      f"Pose: az {s['az_deg']:5.1f}  el {s['el_deg']:+5.1f}", fill=(203, 213, 225), font=f_meta)
        draw.text((x0 + 16, ty + 23), f"v5={s['checkerboard_val5']:02d} ({s['bits5']}) k={s['sl2_pose_k']:02d} X={s['self_crossings']}", fill=(148, 163, 184), font=f_meta)
        draw.text((x0 + 16, ty + 46), f"NN32:{s['nn32_bank_chamfer']:.3f}(G{s['nn32_bank_sym']:02d}) Anti:{s['antipodal_chamfer']:.3f}", fill=(52, 211, 153), font=f_meta)
        draw.text((x0 + 16, ty + 69), f"ZNCC d:{s['zncc_margin32']:.3f} Blur d:{s['blur_sigma2_margin']:.3f}", fill=(56, 189, 248), font=f_meta)

    img.save(out_path, format="PNG", optimize=True)


def generate_interactive_atlas_html(cat: dict) -> str:
    cat_json = json.dumps(cat, separators=(",", ":"))
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>HoloGlyph-64 &amp; HoloAbjad-22 — Complete Certified Collection Atlas (v0.4.0)</title>
<style>
  :root {{
    --bg: #070b12; --panel: #0f172a; --card: #0c1322; --border: #1e293b;
    --text: #f1f5f9; --muted: #94a3b8; --accent: #38bdf8; --gold: #facc15;
    --ok: #34d399; --mono: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
  }}
  * {{ box-sizing: border-box; }}
  body {{
    margin: 0; padding: 20px; background: var(--bg); color: var(--text);
    font-family: ui-sans-serif, system-ui, -apple-system, Segoe UI, Roboto, sans-serif;
  }}
  .wrap {{ max-width: 1480px; margin: 0 auto; }}
  header {{
    display: flex; flex-wrap: wrap; justify-content: space-between; align-items: flex-end;
    gap: 12px; border-bottom: 1px solid var(--border); padding-bottom: 14px; margin-bottom: 18px;
  }}
  h1 {{ margin: 0; font-size: 1.45rem; letter-spacing: 0.02em; }}
  .sub {{ margin: 4px 0 0; font-size: 0.85rem; color: var(--muted); font-family: var(--mono); }}
  .pill {{
    display: inline-block; padding: 4px 10px; border-radius: 999px; font-size: 0.76rem;
    font-family: var(--mono); border: 1px solid #1e4b6e; background: #0d2136; color: var(--accent);
  }}
  .hero {{
    display: grid; grid-template-columns: 420px 1fr; gap: 18px; margin-bottom: 18px;
  }}
  @media (max-width: 980px) {{ .hero {{ grid-template-columns: 1fr; }} }}
  .panel {{
    background: var(--panel); border: 1px solid var(--border); border-radius: 14px; padding: 16px;
  }}
  .panel h2 {{ margin: 0 0 10px; font-size: 0.98rem; color: var(--accent); }}
  #canvas3d {{
    width: 100%; height: 340px; border-radius: 10px; background: #050810;
    border: 1px solid var(--border); cursor: grab; display: block;
  }}
  #canvas3d:active {{ cursor: grabbing; }}
  .inspector-grid {{
    display: grid; grid-template-columns: 220px 1fr; gap: 16px; align-items: start;
  }}
  @media (max-width: 680px) {{ .inspector-grid {{ grid-template-columns: 1fr; }} }}
  .big-glyph {{
    background: #050810; border: 1px solid var(--border); border-radius: 12px; padding: 10px;
    text-align: center;
  }}
  .kv-grid {{
    display: grid; grid-template-columns: repeat(auto-fill, minmax(175px, 1fr)); gap: 9px;
  }}
  .kv {{
    background: #0a101d; border: 1px solid var(--border); border-radius: 8px; padding: 8px 10px;
  }}
  .kv .k {{ font-size: 0.68rem; color: var(--muted); text-transform: uppercase; letter-spacing: 0.04em; }}
  .kv .v {{ font-size: 0.9rem; font-weight: 700; font-family: var(--mono); margin-top: 2px; }}
  .controls {{
    display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin-bottom: 14px;
    background: var(--panel); border: 1px solid var(--border); border-radius: 12px; padding: 12px;
  }}
  button, select, input[type="search"] {{
    background: #0a101d; color: var(--text); border: 1px solid var(--border);
    border-radius: 8px; padding: 7px 11px; font-size: 0.82rem; font-family: var(--mono);
  }}
  button {{ cursor: pointer; }}
  button.active {{ background: #0c3554; border-color: var(--accent); color: #fff; }}
  button.gold.active {{ background: #422006; border-color: var(--gold); color: #fde047; }}
  .atlas {{
    display: grid; grid-template-columns: repeat(auto-fill, minmax(170px, 1fr)); gap: 12px;
  }}
  .gcard {{
    background: var(--card); border: 1.5px solid var(--border); border-radius: 12px;
    padding: 10px; cursor: pointer; transition: transform 0.12s, border-color 0.12s;
  }}
  .gcard:hover {{ transform: translateY(-2px); border-color: var(--accent); }}
  .gcard.abjad {{ border-color: rgba(250, 204, 21, 0.55); }}
  .gcard.selected {{ border-color: #38bdf8; box-shadow: 0 0 0 2px rgba(56, 189, 248, 0.35); }}
  .gtop {{
    display: flex; justify-content: space-between; align-items: center; margin-bottom: 4px;
    font-family: var(--mono); font-size: 0.78rem;
  }}
  .gtop .id {{ font-weight: 800; font-size: 0.88rem; }}
  .btag {{
    padding: 1px 6px; border-radius: 5px; font-size: 0.68rem; font-weight: 700;
  }}
  .abtag {{
    font-family: var(--mono); font-size: 0.67rem; text-align: center; border-radius: 5px;
    padding: 2px 4px; margin-bottom: 5px; background: #422006; color: #fde047;
    border: 1px solid #854d0e;
  }}
  .gsvg {{
    width: 100%; aspect-ratio: 1 / 1; background: #050810; border-radius: 8px;
    border: 1px solid #162033; display: block;
  }}
  .gfoot {{
    margin-top: 6px; font-family: var(--mono); font-size: 0.68rem; color: var(--muted);
    line-height: 1.45;
  }}
  .gfoot strong {{ color: var(--text); }}
  .legend {{
    display: flex; flex-wrap: wrap; gap: 10px; margin-top: 10px; font-size: 0.75rem;
    font-family: var(--mono); color: var(--muted);
  }}
  .sw {{ display: inline-block; width: 11px; height: 11px; border-radius: 3px; vertical-align: -1px; margin-right: 4px; }}
  .note {{ font-size: 0.78rem; color: var(--muted); margin-top: 8px; line-height: 1.45; }}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div>
      <h1>HoloGlyph-64 &amp; Nested HoloAbjad-22 — Complete Certified Collection Atlas</h1>
      <p class="sub">v0.4.0 Wave B+ Champion cand=426078 (tor_k=3) &middot; 1 Single 64 B Master 4D&rarr;3D Curve &middot; 87.51% Fejes T&oacute;th Packing &middot; +31.97&sigma; Full-22 / +17.41&sigma; Blind-8 &middot; 100/100 Camera Recovery</p>
    </div>
    <span class="pill">STANDALONE OFFLINE ATLAS &middot; 64 SYMBOLS &middot; 8 OCP pbit BANKS</span>
  </header>

  <div class="hero">
    <div class="panel">
      <h2>Master 4D&rarr;3D Chiral Curve (Drag to Orbit &middot; Click Any Glyph to Snap)</h2>
      <canvas id="canvas3d" width="420" height="340"></canvas>
      <div class="note">
        Every one of the 64 glyphs below is an <strong>exact zero-crop 2D orthographic shadow</strong> of this single chiral 3D curve (projected from 4D swirl). Bright strokes are closer to the camera (<code>+n</code>); dimmer strokes are farther (<code>-n</code>). Click any symbol to smoothly align the 3D camera to its exact <code>(az, el)</code> pose.
      </div>
    </div>

    <div class="panel">
      <h2 id="inspTitle">Selected Symbol Inspector — G00</h2>
      <div class="inspector-grid">
        <div class="big-glyph">
          <svg id="inspSvg" viewBox="-1.25 -1.25 2.5 2.5" width="196" height="196"></svg>
          <div style="margin-top:8px; display:flex; gap:6px; justify-content:center;">
            <button id="btnCompareNN">Compare vs. NN32</button>
            <button id="btnCompareAnti">Show Antipodal</button>
          </div>
          <div id="inspSub" class="note" style="text-align:center; margin-top:6px;"></div>
        </div>
        <div>
          <div id="inspKv" class="kv-grid"></div>
          <div id="inspSummary" class="note" style="margin-top:10px;"></div>
        </div>
      </div>
    </div>
  </div>

  <div class="controls">
    <button class="active" data-filter="all">All 64 (HoloGlyph-64)</button>
    <button class="gold" data-filter="abjad22">Nested HoloAbjad-22 (22)</button>
    <button data-filter="even">Even Cells · Banks 0–3 (32)</button>
    <button data-filter="odd">Odd Cells · Banks 4–7 (32)</button>
    <select id="bankSel">
      <option value="all">All 8 pbit Banks</option>
      <option value="0">Bank 0 (Even)</option><option value="1">Bank 1 (Even)</option>
      <option value="2">Bank 2 (Even)</option><option value="3">Bank 3 (Even)</option>
      <option value="4">Bank 4 (Odd)</option><option value="5">Bank 5 (Odd)</option>
      <option value="6">Bank 6 (Odd)</option><option value="7">Bank 7 (Odd)</option>
    </select>
    <select id="sortSel">
      <option value="sym">Sort: Symbol ID (G00–G63)</option>
      <option value="nn32">Sort: Bank-32 NN Chamfer (Lowest first)</option>
      <option value="anti">Sort: Antipodal Sep (Highest first)</option>
      <option value="zncc">Sort: ZNCC Safety Margin (Highest first)</option>
      <option value="blur">Sort: Blur &sigma;=2 Margin (Highest first)</option>
    </select>
    <input id="searchBox" type="search" placeholder="Search G07, 001010, Alef, B3..." />
    <label style="margin-left:auto; font-size:0.78rem; color:var(--muted); font-family:var(--mono); cursor:pointer;">
      <input type="checkbox" id="chkOptical" /> Optical Print Preview (B&amp;W)
    </label>
  </div>

  <div id="atlas" class="atlas"></div>

  <div class="legend" id="legendBar"></div>
</div>

<script>
const CATALOG = {cat_json};
const BANK_COLORS = {json.dumps(BANK_COLORS)};

let selectedSym = 0;
let currentFilter = "all";
let compareMode = "none"; // "none" | "nn32" | "anti"
let opticalBW = false;

// 3D camera state (radians)
let camAz = CATALOG.symbols[0].az_deg * Math.PI / 180;
let camEl = CATALOG.symbols[0].el_deg * Math.PI / 180;
let targetAz = camAz, targetEl = camEl;
let dragging = false, lastX = 0, lastY = 0;

function hexToRgb(h) {{
  const v = parseInt(h.slice(1), 16);
  return [(v >> 16) & 255, (v >> 8) & 255, v & 255];
}}
function lerpRgb(a, b, t) {{
  return [
    Math.round(a[0] + (b[0] - a[0]) * t),
    Math.round(a[1] + (b[1] - a[1]) * t),
    Math.round(a[2] + (b[2] - a[2]) * t),
  ];
}}

function renderGlyphSvgContent(s, bw, ghostPoly) {{
  const pts = s.poly_xy, zs = s.poly_z, n = pts.length;
  const segs = [];
  for (let i = 0; i < n; ++i) {{
    const j = (i + 1) % n;
    segs.push([0.5 * (zs[i] + zs[j]), i, j]);
  }}
  segs.sort((a, b) => a[0] - b[0]);

  let out = "";
  if (bw) {{
    out += `<rect x="-1.25" y="-1.25" width="2.5" height="2.5" fill="#ffffff"/>`;
  }}
  if (ghostPoly) {{
    let d = "";
    for (let i = 0; i < ghostPoly.length; ++i) {{
      d += (i === 0 ? "M" : "L") + ghostPoly[i][0].toFixed(3) + "," + ghostPoly[i][1].toFixed(3);
    }}
    d += "Z";
    out += `<path d="${{d}}" fill="none" stroke="${{bw ? '#ef4444' : '#f43f5e'}}" stroke-width="0.065" stroke-dasharray="0.09,0.06" opacity="0.72"/>`;
  }}
  const hi = hexToRgb(s.bank_color);
  const lo = [30, 41, 59];
  for (const [zm, i, j] of segs) {{
    const col = bw ? "#0f172a" : `rgb(${{lerpRgb(lo, hi, 0.25 + 0.75 * zm).join(",")}})`;
    const sw = bw ? 0.115 : (0.048 + 0.068 * zm).toFixed(3);
    out += `<line x1="${{pts[i][0]}}" y1="${{pts[i][1]}}" x2="${{pts[j][0]}}" y2="${{pts[j][1]}}" stroke="${{col}}" stroke-width="${{sw}}" stroke-linecap="round"/>`;
  }}
  return out;
}}

function projectCurveAt(az, el) {{
  const ca = Math.cos(az), sa = Math.sin(az), ce = Math.cos(el), se = Math.sin(el);
  const u = [-sa, ca, 0], v = [-se * ca, -se * sa, ce], n = [ce * ca, ce * sa, se];
  const raw = CATALOG.master_curve_3d_64pts.map(p => [
    p[0]*u[0] + p[1]*u[1] + p[2]*u[2],
    p[0]*v[0] + p[1]*v[1] + p[2]*v[2],
    p[0]*n[0] + p[1]*n[1] + p[2]*n[2],
  ]);
  let mx = 0, my = 0;
  for (const p of raw) {{ mx += p[0]; my += p[1]; }}
  mx /= raw.length; my /= raw.length;
  let ma = 1e-6;
  for (const p of raw) {{ p[0] -= mx; p[1] -= my; ma = Math.max(ma, Math.abs(p[0]), Math.abs(p[1])); }}
  return raw.map(p => [p[0] / ma, p[1] / ma, p[2]]);
}}

function selectSymbol(sym) {{
  selectedSym = sym;
  const s = CATALOG.symbols[sym];
  targetAz = s.az_deg * Math.PI / 180;
  targetEl = s.el_deg * Math.PI / 180;

  let ghost = null;
  let sub = `Exact 2D orthographic projection at az=${{s.az_deg}}&deg;, el=${{s.el_deg}}&deg;`;
  if (compareMode === "nn32") {{
    const r = CATALOG.symbols[s.nn32_bank_sym];
    ghost = r.poly_xy;
    sub = `Dashed red = toughest rival in same 32-bank: ${{r.code_id}} (Chamfer ${{s.nn32_bank_chamfer}})`;
  }} else if (compareMode === "anti") {{
    ghost = projectCurveAt(targetAz + Math.PI, -targetEl);
    sub = `Dashed red = exact back-side mirror (-n): antipodal Chamfer ${{s.antipodal_chamfer}}`;
  }}

  document.getElementById("inspTitle").textContent =
    `Selected Symbol Inspector — ${{s.code_id}} (bits ${{s.bits6}}, Bank ${{s.pbit_bank}} ${{s.checkerboard_parity}})`;
  document.getElementById("inspSvg").innerHTML = renderGlyphSvgContent(s, opticalBW, ghost);
  document.getElementById("inspSub").innerHTML = sub;

  const abTxt = s.holoabjad22
    ? `#${{String(s.holoabjad22.abjad_index).padStart(2,"0")}} ${{s.holoabjad22.letter_name}} (${{s.holoabjad22.vocal_tract_cavity}})`
    : "Dense-64 Extension";

  const kvs = [
    ["Symbol / 6-Bit", `${{s.code_id}} · ${{s.bits6}}`],
    ["Checkerboard 5-Bit", `v5=${{s.checkerboard_val5}} (${{s.bits5}}) · ${{s.checkerboard_parity}}`],
    ["pulsar pbit Bank", `Bank ${{s.pbit_bank}} (Group ${{s.pbit_group}})`],
    ["Conflict-Free Adj", `Banks ${{s.conflict_free_neighbor_banks.join(",")}}`],
    ["HoloAbjad-22 Slot", abTxt],
    ["SL(2) Pose (k)", `k=${{s.sl2_pose_k}} (az=${{s.az_deg}}°, el=${{s.el_deg}}°)`],
    ["Bank-32 NN Chamfer", `${{s.nn32_bank_chamfer}} (vs ${{CATALOG.symbols[s.nn32_bank_sym].code_id}})`],
    ["Global-64 NN", `${{s.nn64_chamfer}} (vs ${{CATALOG.symbols[s.nn64_sym].code_id}})`],
    ["Antipodal Sep", `${{s.antipodal_chamfer}} (chiral mirror)`],
    ["ZNCC Safety Δ (32)", `${{s.zncc_margin32}} (rival ${{CATALOG.symbols[s.rival32_zncc_sym].code_id}}: ${{s.max_rival32_zncc}})`],
    ["Blur σ=2px Margin", `${{s.blur_sigma2_margin}} (self ZNCC ${{s.blur_sigma2_self_zncc}})`],
    ["Topology / Ink", `${{s.self_crossings}} crossings · ${{s.ink_coverage_pct}}% ink · AR ${{s.aspect_ratio}}`],
  ];
  document.getElementById("inspKv").innerHTML = kvs.map(([k, v]) =>
    `<div class="kv"><div class="k">${{k}}</div><div class="v">${{v}}</div></div>`
  ).join("");

  document.getElementById("inspSummary").innerHTML =
    `<strong>Operational Role:</strong> On an 8&times;8 Highwayman <code>GRP1</code> plate, <code>${{s.code_id}}</code> only appears on <strong>${{s.checkerboard_parity}}</strong> checkerboard cells <code>(r+c)%2=${{s.checkerboard_parity_bit}}</code>, encoding 5-bit payload chunk <code>${{s.bits5}}</code> into <code>pulsar</code> <strong>pbit Bank ${{s.pbit_bank}}</strong> with <strong>0 adjacent bank conflicts</strong>. Its optical decoder only compares against the 32 symbols in banks <code>${{s.checkerboard_parity_bit ? "4–7" : "0–3"}}</code>, achieving ZNCC safety margin <code>${{s.zncc_margin32}}</code> and blur-&sigma;=2 margin <code>${{s.blur_sigma2_margin}}</code>.`;

  document.querySelectorAll(".gcard").forEach(el => {{
    el.classList.toggle("selected", Number(el.dataset.sym) === sym);
  }});
}}

function renderAtlas() {{
  const bankVal = document.getElementById("bankSel").value;
  const sortVal = document.getElementById("sortSel").value;
  const q = document.getElementById("searchBox").value.trim().toLowerCase();

  let list = CATALOG.symbols.filter(s => {{
    if (currentFilter === "abjad22" && !s.holoabjad22) return false;
    if (currentFilter === "even" && s.checkerboard_parity_bit !== 0) return false;
    if (currentFilter === "odd" && s.checkerboard_parity_bit !== 1) return false;
    if (bankVal !== "all" && s.pbit_bank !== Number(bankVal)) return false;
    if (q) {{
      const hay = `${{s.code_id}} ${{s.bits6}} ${{s.bits5}} b${{s.pbit_bank}} bank${{s.pbit_bank}} ${{s.checkerboard_parity}} ${{s.holoabjad22 ? s.holoabjad22.letter_name + " " + s.holoabjad22.vocal_tract_cavity : ""}}`.toLowerCase();
      if (!hay.includes(q)) return false;
    }}
    return true;
  }});

  if (sortVal === "nn32") list.sort((a, b) => a.nn32_bank_chamfer - b.nn32_bank_chamfer);
  else if (sortVal === "anti") list.sort((a, b) => b.antipodal_chamfer - a.antipodal_chamfer);
  else if (sortVal === "zncc") list.sort((a, b) => b.zncc_margin32 - a.zncc_margin32);
  else if (sortVal === "blur") list.sort((a, b) => b.blur_sigma2_margin - a.blur_sigma2_margin);
  else list.sort((a, b) => a.sym - b.sym);

  const container = document.getElementById("atlas");
  container.innerHTML = list.map(s => {{
    const ab = s.holoabjad22
      ? `<div class="abtag">ABJAD #${{String(s.holoabjad22.abjad_index).padStart(2,"0")}} &middot; ${{s.holoabjad22.letter_name}} (${{s.holoabjad22.vocal_tract_cavity}})</div>`
      : "";
    return `
      <div class="gcard ${{s.holoabjad22 ? "abjad" : ""}} ${{s.sym === selectedSym ? "selected" : ""}}" data-sym="${{s.sym}}">
        <div class="gtop">
          <span class="id">${{s.code_id}} <span style="color:var(--muted);font-weight:500">${{s.bits6}}</span></span>
          <span class="btag" style="color:${{s.bank_color}};border:1px solid ${{s.bank_color}};background:${{s.bank_color}}22">B${{s.pbit_bank}}·${{s.checkerboard_parity[0]}}</span>
        </div>
        ${{ab}}
        <svg class="gsvg" viewBox="-1.25 -1.25 2.5 2.5">${{renderGlyphSvgContent(s, opticalBW, null)}}</svg>
        <div class="gfoot">
          <div>v5=<strong>${{String(s.checkerboard_val5).padStart(2,"0")}}</strong> &middot; az <strong>${{s.az_deg}}&deg;</strong> el <strong>${{s.el_deg}}&deg;</strong></div>
          <div>NN32 <strong>${{s.nn32_bank_chamfer}}</strong> &middot; Anti <strong>${{s.antipodal_chamfer}}</strong></div>
          <div>ZNCC&Delta; <strong>${{s.zncc_margin32}}</strong> &middot; Blur&Delta; <strong>${{s.blur_sigma2_margin}}</strong></div>
        </div>
      </div>
    `;
  }}).join("");

  container.querySelectorAll(".gcard").forEach(card => {{
    card.onclick = () => selectSymbol(Number(card.dataset.sym));
  }});
}}

// Interactive 3D Master Curve renderer
const c3d = document.getElementById("canvas3d");
const ctx3d = c3d.getContext("2d");

c3d.addEventListener("pointerdown", e => {{ dragging = true; lastX = e.clientX; lastY = e.clientY; c3d.setPointerCapture(e.pointerId); }});
c3d.addEventListener("pointerup", () => {{ dragging = false; }});
c3d.addEventListener("pointermove", e => {{
  if (!dragging) return;
  const dx = e.clientX - lastX, dy = e.clientY - lastY;
  lastX = e.clientX; lastY = e.clientY;
  targetAz = camAz = camAz + dx * 0.012;
  targetEl = camEl = Math.max(-1.45, Math.min(1.45, camEl + dy * 0.012));
}});

function draw3D() {{
  if (!dragging) {{
    let daz = targetAz - camAz;
    while (daz > Math.PI) daz -= 2 * Math.PI;
    while (daz < -Math.PI) daz += 2 * Math.PI;
    camAz += daz * 0.14;
    camEl += (targetEl - camEl) * 0.14;
  }}

  ctx3d.fillStyle = "#050810";
  ctx3d.fillRect(0, 0, c3d.width, c3d.height);

  // Draw faint reference sphere rings
  const cx = c3d.width / 2, cy = c3d.height / 2, R = 128;
  ctx3d.strokeStyle = "#162033";
  ctx3d.lineWidth = 1;
  ctx3d.beginPath(); ctx3d.arc(cx, cy, R, 0, Math.PI * 2); ctx3d.stroke();

  const pts = projectCurveAt(camAz, camEl);
  let zmin = 1e9, zmax = -1e9;
  for (const p of pts) {{ if (p[2] < zmin) zmin = p[2]; if (p[2] > zmax) zmax = p[2]; }}
  const segs = [];
  for (let i = 0; i < pts.length; ++i) {{
    const j = (i + 1) % pts.length;
    const zm = ((0.5 * (pts[i][2] + pts[j][2])) - zmin) / Math.max(zmax - zmin, 1e-6);
    segs.push([zm, i, j]);
  }}
  segs.sort((a, b) => a[0] - b[0]);
  const hi = hexToRgb(CATALOG.symbols[selectedSym].bank_color);
  const lo = [30, 41, 59];

  ctx3d.lineCap = "round";
  for (const [zm, i, j] of segs) {{
    ctx3d.strokeStyle = `rgb(${{lerpRgb(lo, hi, 0.25 + 0.75 * zm).join(",")}})`;
    ctx3d.lineWidth = 2.5 + 4.8 * zm;
    ctx3d.beginPath();
    ctx3d.moveTo(cx + pts[i][0] * R, cy + pts[i][1] * R);
    ctx3d.lineTo(cx + pts[j][0] * R, cy + pts[j][1] * R);
    ctx3d.stroke();
  }}

  ctx3d.fillStyle = "#94a3b8";
  ctx3d.font = "12px ui-monospace, monospace";
  const azD = ((camAz * 180 / Math.PI) % 360 + 360) % 360;
  const elD = camEl * 180 / Math.PI;
  ctx3d.fillText(`Camera: az ${{azD.toFixed(1)}}°  el ${{elD >= 0 ? "+" : ""}}${{elD.toFixed(1)}}°  (64 B Master Curve)`, 12, 22);
  ctx3d.fillText(`Active Glyph: ${{CATALOG.symbols[selectedSym].code_id}}`, 12, c3d.height - 12);

  requestAnimationFrame(draw3D);
}}

// Bind controls
document.querySelectorAll(".controls button[data-filter]").forEach(btn => {{
  btn.onclick = () => {{
    document.querySelectorAll(".controls button[data-filter]").forEach(b => b.classList.remove("active"));
    btn.classList.add("active");
    currentFilter = btn.dataset.filter;
    renderAtlas();
  }};
}});
document.getElementById("bankSel").onchange = renderAtlas;
document.getElementById("sortSel").onchange = renderAtlas;
document.getElementById("searchBox").oninput = renderAtlas;
document.getElementById("chkOptical").onchange = e => {{ opticalBW = e.target.checked; renderAtlas(); selectSymbol(selectedSym); }};
document.getElementById("btnCompareNN").onclick = () => {{
  compareMode = (compareMode === "nn32") ? "none" : "nn32";
  document.getElementById("btnCompareNN").classList.toggle("active", compareMode === "nn32");
  document.getElementById("btnCompareAnti").classList.remove("active");
  selectSymbol(selectedSym);
}};
document.getElementById("btnCompareAnti").onclick = () => {{
  compareMode = (compareMode === "anti") ? "none" : "anti";
  document.getElementById("btnCompareAnti").classList.toggle("active", compareMode === "anti");
  document.getElementById("btnCompareNN").classList.remove("active");
  selectSymbol(selectedSym);
}};

// Legend
document.getElementById("legendBar").innerHTML =
  BANK_COLORS.map((c, i) => `<span><i class="sw" style="background:${{c}}"></i>Bank ${{i}} (${{i < 4 ? "Even" : "Odd"}})</span>`).join("") +
  `<span><i class="sw" style="border:2px solid #facc15;background:transparent"></i>Gold Frame = Nested HoloAbjad-22</span>`;

renderAtlas();
selectSymbol(0);
requestAnimationFrame(draw3D);
</script>
</body>
</html>
"""


def generate_reference_md(cat: dict) -> str:
    g = cat["global_summary"]
    cp = cat["curve_params_q15"]
    lines = [
        "# `HoloGlyph-64` & Nested `HoloAbjad-22` — Complete 64-Symbol Collection Reference (v0.4.0)",
        "",
        "![HoloGlyph-64 & Nested HoloAbjad-22 Complete Certified Collection](../results/hologlyph_64_collection_poster.png)",
        "",
        "- **Interactive Standalone 3D + 64-Glyph Atlas (offline, zero dependencies):** [visualizer/hologlyph_64_collection_atlas.html](../visualizer/hologlyph_64_collection_atlas.html)",
        "- **Print-Grade Vector Poster (SVG):** [results/hologlyph_64_collection_poster.svg](../results/hologlyph_64_collection_poster.svg)",
        "- **High-Resolution Poster (PNG, `3200×3760`):** [results/hologlyph_64_collection_poster.png](../results/hologlyph_64_collection_poster.png)",
        "- **Machine-Readable Catalog (JSON):** [results/hologlyph_64_catalog.json](../results/hologlyph_64_catalog.json)",
        "",
        "---",
        "",
        "## 1. Master Curve & Global Collection Summary (`cand=426078`)",
        "",
        "Every single one of the 64 symbols is an exact **zero-crop (`0` crop bits)** 2D orthographic projection of **one shared `64 B` chiral 4D→3D master curve**:",
        f"- **Q15 Curve Parameters:** `tor_r0={cp['tor_r0_q15']}`, `tor_k={cp['tor_k']}`, `chiral_z2={cp['chiral_z2_q15']}`, `chiral_z3={cp['chiral_z3_q15']}`, `harm_x2={cp['harm_x2_q15']}`, `harm_y2={cp['harm_y2_q15']}`, `harm_x3={cp['harm_x3_q15']}`, `harm_y3={cp['harm_y3_q15']}`, `swirl_4d_xw={cp['swirl_4d_xw_q15']}`, `swirl_4d_zw={cp['swirl_4d_zw_q15']}`.",
        f"- **Reversible `SL(2)` Pose Lattice:** `sl2_stride={cp['sl2_stride']}` (odd, coprime to 64), `pose_az_step={cp['pose_az_step']}`, `pose_el_span={cp['pose_el_span']}`, `pose_phase0={cp['pose_phase0']}`.",
        f"- **Global Optical Separation:** Min Bank-32 NN Chamfer = `{g['min_nn32_bank_chamfer']}`, Min Antipodal Sep = `{g['min_antipodal_chamfer']}` (mean `{g['mean_antipodal_chamfer']}`), Min ZNCC Safety Margin = `{g['min_zncc_margin32']}` (mean `{g['mean_zncc_margin32']}`), Min Blur `σ=2px` Margin = `{g['min_blur2_margin']}`.",
        f"- **Verified Gates:** Tammes packing **`{g['packing_efficiency_64_pct']}%`** (`M=64`) / **`{g['packing_efficiency_22_pct']}%`** (`M=22`); Test 1A **`+{g['test1a_full22_sigma']}σ`** Full-22 / **`+{g['test1a_blind8_sigma']}σ`** Blind-8; **`{g['whole_plate_recovery']}`** uncropped adversarial camera recovery.",
        "",
        "### What Each Column Tells You",
        "- **Code / 6-Bit:** Canonical `HoloGlyph-64` ID (`G00`–`G63`) and raw 6-bit binary word.",
        "- **Parity / `v5` (5-Bit):** Checkerboard OCP cell rule on `8×8` `GRP1` plates — `EVEN` cells `(r+c)%2=0` draw only from `pbit` Banks `{0,1,2,3}`; `ODD` cells `(r+c)%2=1` draw only from Banks `{4,5,6,7}`. Guarantees **0 horizontal & vertical OCP bank conflicts** and halves optical decoder competition from 64 to 32.",
        "- **`pbit` Bank:** Exact `pulsar` `237,600 B` L2 slab bank (`sym % 8`).",
        "- **Nested `HoloAbjad-22`:** Strided embedding `k ↦ (3·k) mod 64` (`k=0..21`) mapping onto the 22 Semitic abjad slots & 5 *Sefer Yetzirah* vocal-tract cavities on the identical master curve.",
        "- **Pose `(az°, el°)` / `k`:** Exact viewing direction on $S^2$ (`k = (sym * 9) mod 64`).",
        "- **NN32 Chamfer:** Exact 2D Chamfer distance to the closest competing symbol inside its own 32-symbol checkerboard parity half-bank.",
        "- **Antipodal:** Exact Chamfer separation from its own back-side mirror (`-n`), proving chirality.",
        "- **ZNCC Δ / Blur `σ=2` Δ:** Correlation margin against its toughest rival inside its 32-bank (clean and under `σ = 2.0 px` defocus blur).",
        "- **`X` / Ink:** Topological self-crossings in the 2D shadow and stroke ink fill `%` in `32×32`.",
        "",
        "---",
        "",
        "## 2. Complete 64-Symbol Reference Table (`G00`–`G63`)",
        "",
        "| Code | 6-Bit | Parity · `v5` | `pbit` Bank | Nested `HoloAbjad-22` | Pose `(az°, el°)` | `k` | NN32 Chamfer (Rival) | Antipodal | ZNCC Δ (Rival) | Blur `σ=2` Δ | `X` / Ink |",
        "| :--- | :--- | :--- | :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |",
    ]
    for s in cat["symbols"]:
        ab = s["holoabjad22"]
        ab_str = f"**#{ab['abjad_index']:02d} {ab['letter_name']}** ({ab['vocal_tract_cavity']})" if ab else "—"
        lines.append(
            f"| **{s['code_id']}** | `{s['bits6']}` | `{s['checkerboard_parity'][0]}` · `{s['checkerboard_val5']:02d}` (`{s['bits5']}`) "
            f"| `B{s['pbit_bank']}` | {ab_str} | `{s['az_deg']:5.1f}°, {s['el_deg']:+5.1f}°` | `{s['sl2_pose_k']:02d}` "
            f"| `{s['nn32_bank_chamfer']:.3f}` (`G{s['nn32_bank_sym']:02d}`) | `{s['antipodal_chamfer']:.3f}` "
            f"| `{s['zncc_margin32']:.3f}` (`G{s['rival32_zncc_sym']:02d}`) | `{s['blur_sigma2_margin']:.3f}` "
            f"| `{s['self_crossings']}` / `{s['ink_coverage_pct']:.1f}%` |"
        )
    return "\n".join(lines) + "\n"


def main():
    gpu_data = json.loads(GPU_JSON.read_text())
    bench_data = json.loads(BENCH_JSON.read_text())

    cat = build_catalog(gpu_data, bench_data)
    OUT_CATALOG.write_text(json.dumps(cat, indent=2) + "\n")

    svg_text = generate_poster_svg(cat)
    OUT_SVG.write_text(svg_text)

    generate_poster_png(cat, OUT_PNG)

    html_text = generate_interactive_atlas_html(cat)
    OUT_HTML.write_text(html_text)

    md_text = generate_reference_md(cat)
    OUT_MD.write_text(md_text)

    print("GENERATED COMPLETE HOLOGLYPH-64 COLLECTION VISUALS & CATALOG:")
    print(f"  Catalog JSON : {OUT_CATALOG} ({OUT_CATALOG.stat().st_size:,} B)")
    print(f"  Vector SVG   : {OUT_SVG} ({OUT_SVG.stat().st_size:,} B)")
    print(f"  High-Res PNG : {OUT_PNG} ({OUT_PNG.stat().st_size:,} B)")
    print(f"  HTML Atlas   : {OUT_HTML} ({OUT_HTML.stat().st_size:,} B)")
    print(f"  Reference MD : {OUT_MD} ({OUT_MD.stat().st_size:,} B)")
    print(json.dumps(cat["global_summary"], indent=2))


if __name__ == "__main__":
    main()
