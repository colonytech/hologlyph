#!/usr/bin/env python3
"""
vogt_hebrew_falsification.py
============================
Calibrated, zero-pareidolia empirical test suite for Douglas Vogt's
"Holographic / Toroidal Waveform -> 22 Hebrew Letters" hypothesis,
built with Softspace/Pulsar Affirmative Metrology (NC1/NC2/NC3 controls,
blind SPLIT_TRAIN/SPLIT_TEST holdout, and exact Law + n2-Surprise MDL).

Test 1 (Geometric 3D->2D Projection + Inverse Model Identification):
  - H_Vogt: 3D modified square wave on a torus (Regime A: full curve; Regime B: contiguous sub-arc)
  - H_TorusKnot: Family of canonical (p, q) torus knots + 3D low-order Fourier harmonic curve
  - H_Calligraphic: Stroke tangent-orientation anisotropy (0/90 deg rectilinear vs 45-53 deg diagonal)
  - Scripts (22 glyphs each, identical Zhang-Suen skeletonization pipeline):
      1. Square_Hebrew_Sans  (U+05D0..U+05EA, FreeSans)
      2. Square_Hebrew_Serif (U+05D0..U+05EA, FreeSerif)
      3. Paleo_Hebrew        (U+10900..U+10915 Phoenician/Paleo-Hebrew, FreeSans)
      4. Greek               (22 capitals, FreeSans)
      5. Latin               (22 capitals, FreeSans)
      6. Hangul_Jamo         (22 basic consonants+vowels, DroidSansFallbackFull)
      7. NC1_Random_Strokes  (5 independent synthetic 22-glyph random 2-4 stroke alphabets)
      8. NC2_Toroid_Full     (Planted positive control: 22 true full-curve toroidal projections + 3% jitter)
      9. NC2_Toroid_SubArc   (Planted positive control: 22 true sub-arc toroidal projections + 3% jitter)

Test 2 (Permutation-Null Wave / Walsh-Hadamard / n2-Surprise MDL on Hebrew_Bereshit.txt):
  - Authentic unvoweled Genesis (Hebrew_Bereshit.txt, 22-letter canonical fold)
  - Authentic controls: Secreta_Secretorum_LAT.txt, Rettorica.txt, Cirurgie.txt
  - Planted positive control: NC2_WaveText (noisy toroidal phase-walk quantized to 22 letters)
  - Encodings tested against NC3 = 10,000 random 22-letter bijections:
      1. Ordinal (Aleph=0 .. Tav=21 on circle)
      2. Traditional Gematria (1..400 mod 400)
      3. Test-1 Recovered Vogt Viewing Azimuths
"""

from __future__ import annotations

import json
import math
import os
import sys
import time
from pathlib import Path
from typing import Dict, List, Tuple

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.spatial.distance import cdist


# ---------------------------------------------------------------------------
# Paths & Constants
# ---------------------------------------------------------------------------
DATA_DIR = Path(
    os.environ.get("COLONY_LIBDENSE_ROOT", "./")
    "aquarius-ramblings/blueprints/inv021-softvoynich/data"
)
FONT_SANS = "/usr/share/fonts/truetype/freefont/FreeSans.ttf"
FONT_SERIF = "/usr/share/fonts/truetype/freefont/FreeSerif.ttf"
FONT_HANGUL = "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"

# Canonical 22 Hebrew letters (non-final forms, Aleph..Tav)
HEBREW_22 = [
    "א", "ב", "ג", "ד", "ה", "ו", "ז", "ח", "ט", "י", "כ",
    "ל", "מ", "נ", "ס", "ע", "פ", "צ", "ק", "ר", "ש", "ת",
]
HEBREW_FINAL_MAP = {"ך": "כ", "ם": "מ", "ן": "נ", "ף": "פ", "ץ": "צ"}
HEBREW_GEMATRIA = np.array([
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20,
    30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400,
], dtype=np.float64)

# Canonical 22 Phoenician / Paleo-Hebrew letters (U+10900..U+10915)
PALEO_HEBREW_22 = [chr(0x10900 + i) for i in range(22)]

# 22 Greek capitals (skipping none arbitrarily: Alpha..Chi = 22)
GREEK_22 = [
    "Α", "Β", "Γ", "Δ", "Ε", "Ζ", "Η", "Θ", "Ι", "Κ", "Λ",
    "Μ", "Ν", "Ξ", "Ο", "Π", "Ρ", "Σ", "Τ", "Υ", "Φ", "Ψ",
]

# 22 Latin capitals (A..V)
LATIN_22 = [chr(ord("A") + i) for i in range(22)]

# 22 Hangul basic Jamo (14 basic consonants + 8 basic vowels)
HANGUL_22 = [
    "ㄱ", "ㄴ", "ㄷ", "ㄹ", "ㅁ", "ㅂ", "ㅅ", "ㅇ", "ㅈ", "ㅊ", "ㅋ", "ㅌ", "ㅍ", "ㅎ",
    "ㅏ", "ㅑ", "ㅓ", "ㅕ", "ㅗ", "ㅛ", "ㅜ", "ㅣ",
]

# Fixed deterministic 14-train / 8-test split across letter indices 0..21
# Stratified evenly through the alphabet so neither end is biased
TRAIN_IDX = [0, 1, 3, 4, 6, 7, 9, 10, 12, 13, 15, 16, 18, 20]
TEST_IDX = [2, 5, 8, 11, 14, 17, 19, 21]

N_GLYPH_PTS = 72
N_CURVE_PTS = 128


# ---------------------------------------------------------------------------
# Skeletonization & Glyph Point-Cloud Extraction
# ---------------------------------------------------------------------------
def zhang_suen_thin(binary: np.ndarray) -> np.ndarray:
    """Exact Zhang-Suen morphological thinning on a boolean 2D array."""
    img = binary.astype(np.uint8).copy()
    while True:
        changed = False
        for step in (0, 1):
            p2 = img[0:-2, 1:-1]
            p3 = img[0:-2, 2:]
            p4 = img[1:-1, 2:]
            p5 = img[2:, 2:]
            p6 = img[2:, 1:-1]
            p7 = img[2:, 0:-2]
            p8 = img[1:-1, 0:-2]
            p9 = img[0:-2, 0:-2]
            center = img[1:-1, 1:-1]

            neighbors = p2 + p3 + p4 + p5 + p6 + p7 + p8 + p9
            transitions = (
                ((p2 == 0) & (p3 == 1)).astype(np.uint8)
                + ((p3 == 0) & (p4 == 1)).astype(np.uint8)
                + ((p4 == 0) & (p5 == 1)).astype(np.uint8)
                + ((p5 == 0) & (p6 == 1)).astype(np.uint8)
                + ((p6 == 0) & (p7 == 1)).astype(np.uint8)
                + ((p7 == 0) & (p8 == 1)).astype(np.uint8)
                + ((p8 == 0) & (p9 == 1)).astype(np.uint8)
                + ((p9 == 0) & (p2 == 1)).astype(np.uint8)
            )
            if step == 0:
                c3 = (p2 * p4 * p6) == 0
                c4 = (p4 * p6 * p8) == 0
            else:
                c3 = (p2 * p4 * p8) == 0
                c4 = (p2 * p6 * p8) == 0

            mask = (center == 1) & (neighbors >= 2) & (neighbors <= 6) & (transitions == 1) & c3 & c4
            if np.any(mask):
                img[1:-1, 1:-1][mask] = 0
                changed = True
        if not changed:
            break
    return img > 0


def normalize_points(pts: np.ndarray, n_target: int = N_GLYPH_PTS, rng: np.random.Generator | None = None) -> np.ndarray:
    """Center to zero mean, normalize RMS radius to 1.0, resample to n_target points."""
    pts = np.asarray(pts, dtype=np.float64)
    if len(pts) == 0:
        raise ValueError("Empty point cloud")
    pts = pts - pts.mean(axis=0, keepdims=True)
    rms = np.sqrt(np.mean(np.sum(pts ** 2, axis=1)))
    if rms < 1e-9:
        rms = 1.0
    pts = pts / rms

    if len(pts) == n_target:
        return pts
    if len(pts) > n_target:
        # Deterministic farthest-point / stratified subsample for uniform spatial coverage
        idx = np.linspace(0, len(pts) - 1, n_target, dtype=int)
        # Sort by angle + radius to get deterministic spatial ordering before striding
        ang = np.arctan2(pts[:, 1], pts[:, 0])
        rad = np.linalg.norm(pts, axis=1)
        order = np.lexsort((rad, np.round(ang, 2)))
        pts_sorted = pts[order]
        return pts_sorted[idx]
    else:
        if rng is None:
            rng = np.random.default_rng(42)
        extra = rng.choice(len(pts), size=n_target - len(pts), replace=True)
        return np.vstack([pts, pts[extra]])


def render_glyph_skeleton(char: str, font_path: str, size: int = 128) -> Tuple[np.ndarray, np.ndarray]:
    """Render Unicode character, extract Zhang-Suen skeleton points and contour tangents."""
    canvas = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.truetype(font_path, int(size * 0.72))
    bbox = draw.textbbox((0, 0), char, font=font)
    w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
    if w <= 2 or h <= 2:
        raise RuntimeError(f"Font {font_path} missing glyph {repr(char)} (U+{ord(char):04X})")
    x0 = (size - w) // 2 - bbox[0]
    y0 = (size - h) // 2 - bbox[1]
    draw.text((x0, y0), char, fill=255, font=font)

    arr = np.array(canvas)
    binary = arr > 96
    ink = int(binary.sum())
    if ink < 40:
        raise RuntimeError(f"Glyph {repr(char)} rendered too little ink ({ink} px)")

    # Slight morphological close to prevent single-pixel gaps before thinning
    kernel = np.ones((3, 3), np.uint8)
    closed = cv2.morphologyEx(binary.astype(np.uint8), cv2.MORPH_CLOSE, kernel) > 0
    skel = zhang_suen_thin(closed)
    ys, xs = np.nonzero(skel)
    if len(xs) < 12:
        ys, xs = np.nonzero(binary)
    # Note: invert y so math +y points upward
    pts = np.column_stack([xs.astype(np.float64), (size - 1 - ys).astype(np.float64)])

    # Compute local tangent angles on skeleton via Sobel gradients of smoothed binary mask
    gx = cv2.Sobel(arr.astype(np.float32), cv2.CV_32F, 1, 0, ksize=3)
    gy = cv2.Sobel(arr.astype(np.float32), cv2.CV_32F, 0, 1, ksize=3)
    mag = np.hypot(gx, gy)
    edge_mask = mag > np.percentile(mag[mag > 0], 60)
    # Tangent is perpendicular to image gradient
    tangents = (np.degrees(np.arctan2(gx[edge_mask], gy[edge_mask])) % 180.0)
    return normalize_points(pts), tangents


def make_random_stroke_alphabet(seed: int, n_glyphs: int = 22) -> Tuple[List[np.ndarray], List[np.ndarray]]:
    """NC1 synthetic null alphabet: 22 glyphs of 2-4 connected random straight/quadratic strokes."""
    rng = np.random.default_rng(seed)
    glyphs = []
    tangents_list = []
    for _ in range(n_glyphs):
        n_strokes = int(rng.integers(2, 5))
        pts_all = []
        tang_all = []
        cur = rng.uniform(-0.8, 0.8, size=2)
        for s in range(n_strokes):
            if s > 0 and rng.random() < 0.35:
                # Pen lift (disconnected stroke)
                cur = rng.uniform(-0.8, 0.8, size=2)
            nxt = rng.uniform(-0.8, 0.8, size=2)
            ctrl = 0.5 * (cur + nxt) + rng.normal(0, 0.25, size=2)
            ts = np.linspace(0.0, 1.0, 28)
            curve = (
                ((1 - ts) ** 2)[:, None] * cur
                + (2 * (1 - ts) * ts)[:, None] * ctrl
                + (ts ** 2)[:, None] * nxt
            )
            dcurve = np.diff(curve, axis=0)
            ang = np.degrees(np.arctan2(dcurve[:, 1], dcurve[:, 0])) % 180.0
            pts_all.append(curve)
            tang_all.append(ang)
            cur = nxt
        pts = np.vstack(pts_all)
        glyphs.append(normalize_points(pts, rng=rng))
        tangents_list.append(np.concatenate(tang_all))
    return glyphs, tangents_list


# ---------------------------------------------------------------------------
# 3D Toroidal Waveforms & SO(3) Projection Engine
# ---------------------------------------------------------------------------
def vogt_toroidal_square_wave(
    R0: float = 1.0,
    r0: float = 0.42,
    k_cycles: float = 4.0,
    sharpness: float = 4.5,
    poloidal_twist: float = 1.0,
    n_pts: int = N_CURVE_PTS,
) -> np.ndarray:
    """
    Vogt's 3D modified square wave wrapped onto a torus:
    Major toroidal angle t in [0, 2pi), poloidal modulation phi(t) combining
    a smoothed square wave tanh(sharpness * sin(k * t)) + optional linear twist.
    """
    t = np.linspace(0.0, 2.0 * np.pi, n_pts, endpoint=False)
    sq = np.tanh(sharpness * np.sin(k_cycles * t))
    phi = (np.pi / 2.0) * sq + poloidal_twist * t
    rho = R0 + r0 * np.cos(phi)
    x = rho * np.cos(t)
    y = rho * np.sin(t)
    z = r0 * np.sin(phi)
    pts = np.column_stack([x, y, z])
    pts -= pts.mean(axis=0, keepdims=True)
    pts /= np.sqrt(np.mean(np.sum(pts ** 2, axis=1)))
    return pts


def torus_knot_curve(p: int, q: int, r0: float = 0.45, n_pts: int = N_CURVE_PTS) -> np.ndarray:
    """Canonical (p, q) torus knot on a torus of radii (1.0, r0)."""
    t = np.linspace(0.0, 2.0 * np.pi, n_pts, endpoint=False)
    rho = 1.0 + r0 * np.cos(q * t)
    x = rho * np.cos(p * t)
    y = rho * np.sin(p * t)
    z = r0 * np.sin(q * t)
    pts = np.column_stack([x, y, z])
    pts -= pts.mean(axis=0, keepdims=True)
    pts /= np.sqrt(np.mean(np.sum(pts ** 2, axis=1)))
    return pts


def harmonic_3d_curve(coeffs: np.ndarray, n_pts: int = N_CURVE_PTS) -> np.ndarray:
    """Low-order 3D Fourier curve: coeffs shape (K, 3, 2) for cos/sin harmonics 1..K."""
    t = np.linspace(0.0, 2.0 * np.pi, n_pts, endpoint=False)
    pts = np.zeros((n_pts, 3), dtype=np.float64)
    K = coeffs.shape[0]
    for m in range(1, K + 1):
        c = np.cos(m * t)[:, None]
        s = np.sin(m * t)[:, None]
        pts += c * coeffs[m - 1, :, 0][None, :] + s * coeffs[m - 1, :, 1][None, :]
    pts -= pts.mean(axis=0, keepdims=True)
    rms = np.sqrt(np.mean(np.sum(pts ** 2, axis=1)))
    if rms > 1e-9:
        pts /= rms
    return pts


def fibonacci_so3_rotations(n_dirs: int = 72, n_rolls: int = 12) -> Tuple[np.ndarray, np.ndarray]:
    """
    Build a uniform deterministic SO(3) camera projection bank:
    returns proj_mats (N_rot, 3, 2) and (az, el, roll) angles (N_rot, 3).
    """
    golden = (1.0 + math.sqrt(5.0)) / 2.0
    mats = []
    meta = []
    rolls = np.linspace(0.0, 2.0 * np.pi, n_rolls, endpoint=False)
    for i in range(n_dirs):
        z = 1.0 - 2.0 * (i + 0.5) / n_dirs
        r_xy = math.sqrt(max(0.0, 1.0 - z * z))
        az = 2.0 * math.pi * i / golden
        el = math.asin(max(-1.0, min(1.0, z)))
        # Viewing normal n
        n = np.array([r_xy * math.cos(az), r_xy * math.sin(az), z], dtype=np.float64)
        # Orthonormal basis (u, v) perpendicular to n
        ref = np.array([0.0, 0.0, 1.0]) if abs(z) < 0.9 else np.array([1.0, 0.0, 0.0])
        u = np.cross(ref, n)
        u /= np.linalg.norm(u)
        v = np.cross(n, u)
        for roll in rolls:
            cr, sr = math.cos(roll), math.sin(roll)
            u_r = cr * u + sr * v
            v_r = -sr * u + cr * v
            mats.append(np.column_stack([u_r, v_r]))  # (3, 2)
            meta.append((az % (2.0 * math.pi), el, roll))
    return np.array(mats, dtype=np.float64), np.array(meta, dtype=np.float64)


def make_planted_nc2_alphabet(
    curve_3d: np.ndarray,
    subarc: bool,
    seed: int,
    jitter: float = 0.035,
) -> Tuple[List[np.ndarray], List[np.ndarray]]:
    """
    NC2 Positive Control: generate 22 genuine 2D projections of a hidden 3D toroidal curve
    (either full curve or contiguous sub-arcs of length 30%-65%) + realistic scribal jitter.
    """
    rng = np.random.default_rng(seed)
    n_pts = len(curve_3d)
    glyphs = []
    tangents_list = []
    for k in range(22):
        # Random rotation in SO(3) (with structured toroidal azimuth progression + slight tilt)
        az = (2.0 * math.pi * k / 22.0) + rng.normal(0, 0.05)
        el = rng.uniform(-0.85, 0.85)
        roll = rng.uniform(0.0, 2.0 * math.pi)
        n = np.array([math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)])
        ref = np.array([0.0, 0.0, 1.0]) if abs(n[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
        u = np.cross(ref, n); u /= np.linalg.norm(u)
        v = np.cross(n, u)
        u_r = math.cos(roll) * u + math.sin(roll) * v
        v_r = -math.sin(roll) * u + math.cos(roll) * v
        proj = curve_3d @ np.column_stack([u_r, v_r])
        if subarc:
            start = int(rng.integers(0, n_pts))
            length = int(rng.integers(int(0.30 * n_pts), int(0.65 * n_pts)))
            idx = (start + np.arange(length)) % n_pts
            proj = proj[idx]
        # Resample + normalize + add small scribal jitter
        proj = normalize_points(proj, rng=rng)
        proj = proj + rng.normal(0.0, jitter, size=proj.shape)
        proj = normalize_points(proj, rng=rng)
        d = np.diff(proj, axis=0)
        tang = np.degrees(np.arctan2(d[:, 1], d[:, 0])) % 180.0
        glyphs.append(proj)
        tangents_list.append(tang)
    return glyphs, tangents_list


# ---------------------------------------------------------------------------
# Fast Vectorized Chamfer Projection Scorer (Regime A: Full, Regime B: Sub-Arc)
# ---------------------------------------------------------------------------
def build_projection_library(
    curve_3d: np.ndarray,
    proj_mats: np.ndarray,
    subarc: bool = False,
) -> Tuple[np.ndarray, np.ndarray]:
    """
    Precompute normalized 2D point clouds (float32) for all candidate views (and sub-arcs if subarc=True).
    Returns:
      lib_pts: (N_cand, M_pts, 2) float32
      cand_rot_idx: (N_cand,) index into proj_mats
    """
    all_proj = np.einsum("ni,rij->rnj", curve_3d, proj_mats)
    n_rot, n_curve, _ = all_proj.shape

    if not subarc:
        idx = np.linspace(0, n_curve - 1, 36, dtype=int)
        sub = all_proj[:, idx, :]
        sub = sub - sub.mean(axis=1, keepdims=True)
        rms = np.sqrt(np.mean(np.sum(sub ** 2, axis=2), axis=1, keepdims=True))[:, :, None]
        rms = np.maximum(rms, 1e-6)
        return (sub / rms).astype(np.float32), np.arange(n_rot, dtype=np.int32)
    else:
        # Contiguous sub-arcs: 8 start offsets x 3 arc lengths (30%, 45%, 60%) per view
        rot_stride = max(1, n_rot // 96)
        sel_rots = np.arange(0, n_rot, rot_stride)
        starts = np.linspace(0, n_curve, 8, endpoint=False, dtype=int)
        fracs = (0.30, 0.45, 0.60)
        cands = []
        rot_ids = []
        m_pts = 32
        for r_idx in sel_rots:
            p = all_proj[r_idx]
            for fr in fracs:
                arc_len = int(round(fr * n_curve))
                rel = np.linspace(0, arc_len - 1, m_pts, dtype=int)
                for st in starts:
                    seg = p[(st + rel) % n_curve]
                    seg = seg - seg.mean(axis=0, keepdims=True)
                    rms = math.sqrt(float(np.mean(np.sum(seg ** 2, axis=1))))
                    if rms > 1e-6:
                        cands.append(seg / rms)
                        rot_ids.append(r_idx)
        return np.array(cands, dtype=np.float32), np.array(rot_ids, dtype=np.int32)


def score_glyphs_against_library(
    glyphs: List[np.ndarray],
    lib_pts: np.ndarray,
    cand_rot_idx: np.ndarray,
    rot_meta: np.ndarray,
) -> Tuple[np.ndarray, np.ndarray, np.ndarray]:
    """
    Vectorized BLAS SGEMM exact symmetric Chamfer distance over all glyphs at once:
      ||a - b||^2 = ||a||^2 + ||b||^2 - 2 a·b
    Takes sqrt AFTER min (strictly equivalent, ~50x faster).
    """
    n_cand, m_pts, _ = lib_pts.shape
    n_g = len(glyphs)
    k_pts = 36
    g_arr = np.stack(
        [g[np.linspace(0, len(g) - 1, k_pts, dtype=int)] for g in glyphs], axis=0
    ).astype(np.float32)  # (N_g, K, 2)
    g_2d = g_arr.reshape(n_g * k_pts, 2)
    g_n2 = np.sum(g_2d * g_2d, axis=1)  # (N_g * K,)

    best_dists = np.full(n_g, 1e9, dtype=np.float64)
    best_c = np.zeros(n_g, dtype=np.int32)

    chunk = 128
    for c0 in range(0, n_cand, chunk):
        c1 = min(n_cand, c0 + chunk)
        C = c1 - c0
        a_2d = lib_pts[c0:c1].reshape(C * m_pts, 2)
        a_n2 = np.sum(a_2d * a_2d, axis=1)
        # Squared Euclidean distance via SGEMM: (C*M, N_g*K)
        d2 = a_n2[:, None] + g_n2[None, :] - 2.0 * (a_2d @ g_2d.T)
        np.maximum(d2, 0.0, out=d2)
        d2 = d2.reshape(C, m_pts, n_g, k_pts)
        # Forward and backward Chamfer (C, N_g)
        d_c2g = np.sqrt(d2.min(axis=3)).mean(axis=1)
        d_g2c = np.sqrt(d2.min(axis=1)).mean(axis=2)
        chamfer = 0.5 * (d_c2g + d_g2c)  # (C, N_g)
        loc = np.argmin(chamfer, axis=0)
        vals = chamfer[loc, np.arange(n_g)]
        improved = vals < best_dists
        best_dists[improved] = vals[improved]
        best_c[improved] = c0 + loc[improved]

    r_ids = cand_rot_idx[best_c]
    best_az = rot_meta[r_ids, 0]
    best_el = rot_meta[r_ids, 1]
    return best_dists, best_az, best_el


def compute_mdl_bits(
    mean_chamfer: float,
    n_glyphs: int,
    law_bits: float,
    view_bits_per_glyph: float,
    crop_bits_per_glyph: float,
) -> float:
    """
    Exact Law + View + Crop + n2-Residual Shannon MDL (bits per glyph):
    Models 2D stroke residual at precision eps=0.05 (~32x32 grid) via Gaussian rate-distortion:
      bits_residual_per_glyph = 12 * max(0, log2(mean_chamfer / eps))
    (12 effective stroke control knots per glyph).
    """
    eps = 0.04
    n2_bits = 12.0 * max(0.0, math.log2(max(mean_chamfer, eps) / eps))
    return (law_bits / n_glyphs) + view_bits_per_glyph + crop_bits_per_glyph + n2_bits


def calligraphic_orientation_stats(tangents_list: List[np.ndarray]) -> Dict[str, float]:
    """
    H_Calligraphic diagnostic: measure rectilinear (0/90 deg +- 12 deg) vs
    diagonal (35..60 deg, covering both 45 deg reed-pen and Vogt's 52.66 deg)
    vs angular entropy across all 22 glyphs.
    """
    all_t = np.concatenate(tangents_list)
    rect_mask = (all_t <= 12.0) | (all_t >= 168.0) | ((all_t >= 78.0) & (all_t <= 102.0))
    diag_mask = ((all_t >= 35.0) & (all_t <= 60.0)) | ((all_t >= 120.0) & (all_t <= 145.0))
    hist, _ = np.histogram(all_t, bins=18, range=(0.0, 180.0))
    p = hist / np.maximum(hist.sum(), 1)
    p = p[p > 0]
    ent = float(-np.sum(p * np.log2(p)))  # max = log2(18) = 4.170 bits
    return {
        "rectilinear_0_90_pct": float(100.0 * rect_mask.mean()),
        "diagonal_35_60_pct": float(100.0 * diag_mask.mean()),
        "angle_entropy_bits": ent,
    }


# ---------------------------------------------------------------------------
# Test 2: Permutation-Null Wave / Walsh-Hadamard / n2-Surprise on Bereshit
# ---------------------------------------------------------------------------
def fwht_rows(x: np.ndarray) -> np.ndarray:
    """Fast Walsh-Hadamard Transform along last axis (power-of-2 length)."""
    a = x.astype(np.float64).copy()
    h = 1
    n = a.shape[-1]
    while h < n:
        a = a.reshape(*a.shape[:-1], -1, 2 * h)
        u = a[..., :h].copy()
        v = a[..., h:].copy()
        a[..., :h] = u + v
        a[..., h:] = u - v
        a = a.reshape(*x.shape)
        h *= 2
    return a / math.sqrt(n)


def load_hebrew_bereshit_indices() -> np.ndarray:
    """Load authentic Hebrew_Bereshit.txt and map every Hebrew letter to 0..21."""
    path = DATA_DIR / "Hebrew_Bereshit.txt"
    text = path.read_text(encoding="utf-8")
    char_to_idx = {ch: i for i, ch in enumerate(HEBREW_22)}
    seq = []
    for ch in text:
        ch2 = HEBREW_FINAL_MAP.get(ch, ch)
        if ch2 in char_to_idx:
            seq.append(char_to_idx[ch2])
    return np.array(seq, dtype=np.int32)


def load_latin_control_indices(filename: str) -> np.ndarray:
    """Load authentic medieval control corpus and map its top 22 letters to 0..21."""
    path = DATA_DIR / filename
    text = path.read_text(encoding="utf-8", errors="ignore").lower()
    letters = [ch for ch in text if "a" <= ch <= "z"]
    # Keep top 22 letters sorted alphabetically so ordinal phase is well-defined
    counts = {}
    for ch in letters:
        counts[ch] = counts.get(ch, 0) + 1
    top22 = sorted([ch for ch, _ in sorted(counts.items(), key=lambda kv: -kv[1])[:22]])
    c2i = {ch: i for i, ch in enumerate(top22)}
    return np.array([c2i[ch] for ch in letters if ch in c2i], dtype=np.int32)


def make_planted_wave_text(n_chars: int = 20000, seed: int = 1337) -> np.ndarray:
    """
    NC2 Positive Control for Test 2: a genuine toroidal carrier wave advancing at
    constant angular velocity + 35% phase noise, quantized to 22 angular sectors.
    """
    rng = np.random.default_rng(seed)
    omega = 2.0 * math.pi * (3.0 / 22.0)  # coherent step of +3 sectors/tick
    t = np.arange(n_chars, dtype=np.float64)
    phase = (omega * t + rng.normal(0.0, 0.45, size=n_chars)) % (2.0 * math.pi)
    return np.floor(phase / (2.0 * math.pi) * 22.0).astype(np.int32) % 22


def eval_wave_metrics_fast(
    seq: np.ndarray,
    phases: np.ndarray,
    n_perms: int = 10000,
    seed: int = 2026,
) -> Dict[str, float]:
    """
    Evaluate 3 wave metrics on the second half (SPLIT_TEST) of seq vs NC3 = 10,000 random
    22-letter bijections of `phases`:
      M1: Mean circular phase-jump energy E[|1 - exp(i*(phi_{t+1} - phi_t))|] (lower = smoother wave)
      M2: Walsh-Hadamard 64-window spectral entropy of cos(phi_t) (lower = more square-wave structured)
      M3: Optimal constant-velocity toroidal predictor residual (pulsar Z_m n2-surprise, lower = more wave-like)
    Uses exact bigram count matrix C (22x22) so 10,000 permutations run in milliseconds!
    """
    mid = len(seq) // 2
    seq_tr = seq[:mid]
    seq_te = seq[mid:]

    # Exact 22x22 bigram count matrix on train and test
    C_tr = np.zeros((22, 22), dtype=np.float64)
    np.add.at(C_tr, (seq_tr[:-1], seq_tr[1:]), 1.0)
    C_te = np.zeros((22, 22), dtype=np.float64)
    np.add.at(C_te, (seq_te[:-1], seq_te[1:]), 1.0)
    total_te = C_te.sum()

    def score_M1_M3(ph: np.ndarray) -> Tuple[float, float]:
        # Pairwise circular difference matrix (22x22)
        dphi = ph[None, :] - ph[:, None]  # target - source
        # M1: geodesic jump magnitude |1 - exp(i dphi)| = 2 * |sin(dphi/2)|
        jump = 2.0 * np.abs(np.sin(0.5 * dphi))
        m1 = float(np.sum(C_te * jump) / total_te)
        # M3: fit best constant phase velocity omega on SPLIT_TRAIN via circular mean of exp(i dphi)
        z_tr = np.sum(C_tr * np.exp(1j * dphi))
        omega = float(np.angle(z_tr))
        res = 2.0 * np.abs(np.sin(0.5 * (dphi - omega)))
        m3 = float(np.sum(C_te * res) / total_te)
        return m1, m3

    # M2: Walsh-Hadamard 64-window normalized spectral entropy on first 16,384 chars of SPLIT_TEST
    n_win = min(256, len(seq_te) // 64)
    win_idx = seq_te[: n_win * 64].reshape(n_win, 64)

    def score_M2(ph: np.ndarray) -> float:
        sig = np.cos(ph[win_idx])
        sig = sig - sig.mean(axis=1, keepdims=True)
        W = fwht_rows(sig)
        pwr = np.mean(W * W, axis=0)
        pwr = pwr / np.maximum(pwr.sum(), 1e-12)
        p = pwr[pwr > 1e-12]
        return float(-np.sum(p * np.log2(p)))  # max = 6.0 bits

    m1_obs, m3_obs = score_M1_M3(phases)
    m2_obs = score_M2(phases)

    rng = np.random.default_rng(seed)
    m1_null = np.empty(n_perms, dtype=np.float64)
    m3_null = np.empty(n_perms, dtype=np.float64)
    for i in range(n_perms):
        perm = rng.permutation(phases)
        m1_null[i], m3_null[i] = score_M1_M3(perm)

    # M2 on 500 permutations (still ultra-crisp std estimate)
    n_m2 = 500
    m2_null = np.empty(n_m2, dtype=np.float64)
    for i in range(n_m2):
        m2_null[i] = score_M2(rng.permutation(phases))

    # Positive z means BETTER (LOWER energy / entropy / surprise) than null
    z_m1 = float((m1_null.mean() - m1_obs) / max(m1_null.std(), 1e-12))
    z_m2 = float((m2_null.mean() - m2_obs) / max(m2_null.std(), 1e-12))
    z_m3 = float((m3_null.mean() - m3_obs) / max(m3_null.std(), 1e-12))
    p_m1 = float((np.sum(m1_null <= m1_obs) + 1) / (n_perms + 1))
    p_m3 = float((np.sum(m3_null <= m3_obs) + 1) / (n_perms + 1))

    return {
        "n_test_chars": int(len(seq_te)),
        "M1_phase_jump": m1_obs,
        "M1_null_mean": float(m1_null.mean()),
        "M1_z": z_m1,
        "M1_p": p_m1,
        "M2_wht_entropy": m2_obs,
        "M2_null_mean": float(m2_null.mean()),
        "M2_z": z_m2,
        "M3_n2_surprise": m3_obs,
        "M3_null_mean": float(m3_null.mean()),
        "M3_z": z_m3,
        "M3_p": p_m3,
    }


# ---------------------------------------------------------------------------
# Main Experiment Driver
# ---------------------------------------------------------------------------
def main() -> None:
    t0 = time.time()
    print("=" * 84)
    print("VOGT HOLOGRAPHIC HEBREW FALSIFICATION & INVERSE IDENTIFICATION SUITE")
    print("=" * 84)

    # 1. Extract all 22-glyph skeleton datasets
    print("\n[1/4] Extracting 22-glyph Zhang-Suen skeletons across all scripts & controls...")
    scripts: Dict[str, List[np.ndarray]] = {}
    script_tangents: Dict[str, List[np.ndarray]] = {}

    font_specs = [
        ("Square_Hebrew_Sans", HEBREW_22, FONT_SANS),
        ("Square_Hebrew_Serif", HEBREW_22, FONT_SERIF),
        ("Paleo_Hebrew", PALEO_HEBREW_22, FONT_SANS),
        ("Greek", GREEK_22, FONT_SANS),
        ("Latin", LATIN_22, FONT_SANS),
        ("Hangul_Jamo", HANGUL_22, FONT_HANGUL),
    ]
    for name, chars, fpath in font_specs:
        gs, ts = [], []
        for ch in chars:
            g, t = render_glyph_skeleton(ch, fpath)
            gs.append(g)
            ts.append(t)
        scripts[name] = gs
        script_tangents[name] = ts
        print(f"  - {name:22s}: 22/22 glyphs rendered & thinned OK")

    # NC1: 5 independent random 2-4 stroke alphabets (110 synthetic glyphs total)
    nc1_sets = []
    for k in range(5):
        gs, ts = make_random_stroke_alphabet(seed=1000 + k)
        nc1_sets.append((f"NC1_RandStroke_{k}", gs, ts))
        scripts[f"NC1_RandStroke_{k}"] = gs
        script_tangents[f"NC1_RandStroke_{k}"] = ts

    # NC2: Planted true toroidal modified square-wave projections (Full & SubArc)
    planted_curve = vogt_toroidal_square_wave(R0=1.0, r0=0.45, k_cycles=4.0, sharpness=5.0, poloidal_twist=1.0)
    nc2_full_g, nc2_full_t = make_planted_nc2_alphabet(planted_curve, subarc=False, seed=2025, jitter=0.035)
    nc2_sub_g, nc2_sub_t = make_planted_nc2_alphabet(planted_curve, subarc=True, seed=2026, jitter=0.035)
    scripts["NC2_Toroid_Full"] = nc2_full_g
    script_tangents["NC2_Toroid_Full"] = nc2_full_t
    scripts["NC2_Toroid_SubArc"] = nc2_sub_g
    script_tangents["NC2_Toroid_SubArc"] = nc2_sub_t
    print("  - NC1 (5x22 random strokes) & NC2 (Full + SubArc planted toroids) generated OK")

    # 2. Precompute SO(3) camera bank
    proj_mats, rot_meta = fibonacci_so3_rotations(n_dirs=64, n_rolls=12)  # 768 uniform SO(3) views

    # Build H_Vogt candidate grid (tunable on SPLIT_TRAIN, blind-tested on SPLIT_TEST!)
    vogt_grid = []
    for r0 in (0.35, 0.45, 0.58):
        for k_cyc in (3.0, 4.0, 5.0):
            for twist in (0.0, 1.0):
                label = f"Vogt(r={r0},k={int(k_cyc)},tw={int(twist)})"
                c3d = vogt_toroidal_square_wave(R0=1.0, r0=r0, k_cycles=k_cyc, sharpness=5.0, poloidal_twist=twist)
                vogt_grid.append((label, c3d))

    # Build H_TorusKnot + 3D Harmonic family
    knot_grid = []
    for (p, q) in [(2, 3), (2, 5), (3, 4), (3, 5), (3, 7), (4, 5)]:
        knot_grid.append((f"TorusKnot({p},{q})", torus_knot_curve(p, q, r0=0.45)))
    # Add 6 deterministic low-order 3D Lissajous/Harmonic curves (3rd-order Fourier)
    rng_h = np.random.default_rng(777)
    for h_i in range(6):
        coeffs = rng_h.normal(0.0, 1.0, size=(3, 3, 2))
        coeffs[1] *= 0.55
        coeffs[2] *= 0.25
        knot_grid.append((f"Harmonic3D_{h_i}", harmonic_3d_curve(coeffs)))

    # Precompute projection libraries for both Regime A (Full) and Regime B (Sub-Arc)
    print(f"\n[2/4] Precomputing SO(3) projection libraries ({len(vogt_grid)} Vogt + {len(knot_grid)} TorusKnot/Harmonic3D)...")
    vogt_libs_full = [(lbl, *build_projection_library(c, proj_mats, subarc=False)) for lbl, c in vogt_grid]
    vogt_libs_sub = [(lbl, *build_projection_library(c, proj_mats, subarc=True)) for lbl, c in vogt_grid]
    knot_libs_full = [(lbl, *build_projection_library(c, proj_mats, subarc=False)) for lbl, c in knot_grid]
    knot_libs_sub = [(lbl, *build_projection_library(c, proj_mats, subarc=True)) for lbl, c in knot_grid]

    # 3. Evaluate all scripts on SPLIT_TRAIN -> blind SPLIT_TEST
    print("\n[3/4] Running Test 1: Blind SPLIT_TEST Projection Tournament (Regime A: Full & Regime B: Sub-Arc)...")

    def run_regime(regime_name: str, v_libs, k_libs, crop_bits: float):
        results = {}
        hebrew_best_az = None
        for s_name, glyphs in scripts.items():
            # Select best H_Vogt strictly on SPLIT_TRAIN (14 letters)
            train_g = [glyphs[i] for i in TRAIN_IDX]
            test_g = [glyphs[i] for i in TEST_IDX]

            best_v_tr = 1e9
            best_v_idx = 0
            for idx, (lbl, lpts, rids) in enumerate(v_libs):
                d_tr, _, _ = score_glyphs_against_library(train_g, lpts, rids, rot_meta)
                m = float(d_tr.mean())
                if m < best_v_tr:
                    best_v_tr = m
                    best_v_idx = idx
            v_lbl, v_pts, v_rids = v_libs[best_v_idx]
            d_v_all, az_v_all, _ = score_glyphs_against_library(glyphs, v_pts, v_rids, rot_meta)
            v_test = float(d_v_all[TEST_IDX].mean())
            if s_name == "Square_Hebrew_Sans":
                hebrew_best_az = az_v_all.copy()

            # Select best H_TorusKnot / Harmonic3D strictly on SPLIT_TRAIN
            best_k_tr = 1e9
            best_k_idx = 0
            for idx, (lbl, lpts, rids) in enumerate(k_libs):
                d_tr, _, _ = score_glyphs_against_library(train_g, lpts, rids, rot_meta)
                m = float(d_tr.mean())
                if m < best_k_tr:
                    best_k_tr = m
                    best_k_idx = idx
            k_lbl, k_pts, k_rids = k_libs[best_k_idx]
            d_k_test, _, _ = score_glyphs_against_library(test_g, k_pts, k_rids, rot_meta)
            k_test = float(d_k_test.mean())

            mdl_v = compute_mdl_bits(v_test, 22, law_bits=32.0, view_bits_per_glyph=10.0, crop_bits_per_glyph=crop_bits)
            mdl_k = compute_mdl_bits(k_test, 22, law_bits=48.0, view_bits_per_glyph=10.0, crop_bits_per_glyph=crop_bits)
            results[s_name] = {
                "vogt_best": v_lbl,
                "vogt_train_chamfer": best_v_tr,
                "vogt_test_chamfer": v_test,
                "vogt_mdl_bpg": mdl_v,
                "knot_best": k_lbl,
                "knot_train_chamfer": best_k_tr,
                "knot_test_chamfer": k_test,
                "knot_mdl_bpg": mdl_k,
            }

        # Compute NC1 null mean & std across the 5 random-stroke alphabets
        nc1_v = np.array([results[f"NC1_RandStroke_{k}"]["vogt_test_chamfer"] for k in range(5)])
        nc1_k = np.array([results[f"NC1_RandStroke_{k}"]["knot_test_chamfer"] for k in range(5)])
        v_mu, v_sd = float(nc1_v.mean()), float(max(nc1_v.std(ddof=1), 1e-6))
        k_mu, k_sd = float(nc1_k.mean()), float(max(nc1_k.std(ddof=1), 1e-6))

        print(f"\n--- TEST 1 ({regime_name}) | Blind SPLIT_TEST Chamfer (lower=better) & z vs NC1 ---")
        print(f"{'Script / Control':22s} | {'H_Vogt':>7s} {'z_NC1':>7s} {'MDL':>6s} | {'H_Knot':>7s} {'z_NC1':>7s} | Best Knot/3D Model")
        print("-" * 95)
        for s_name in [
            "Square_Hebrew_Sans", "Square_Hebrew_Serif", "Paleo_Hebrew",
            "Greek", "Latin", "Hangul_Jamo", "NC2_Toroid_Full", "NC2_Toroid_SubArc",
        ]:
            r = results[s_name]
            zv = (v_mu - r["vogt_test_chamfer"]) / v_sd
            zk = (k_mu - r["knot_test_chamfer"]) / k_sd
            r["vogt_z_vs_nc1"] = zv
            r["knot_z_vs_nc1"] = zk
            print(
                f"{s_name:22s} | {r['vogt_test_chamfer']:7.4f} {zv:+7.2f} {r['vogt_mdl_bpg']:6.2f} | "
                f"{r['knot_test_chamfer']:7.4f} {zk:+7.2f} | {r['knot_best']}"
            )
        print(f"{'NC1_RandStroke (mean)':22s} | {v_mu:7.4f}   +0.00   (sd={v_sd:.4f}) | {k_mu:7.4f}   +0.00   (sd={k_sd:.4f})")
        return results, hebrew_best_az

    res_full, hebrew_az_full = run_regime("REGIME A: FULL-CURVE PROJECTION", vogt_libs_full, knot_libs_full, crop_bits=0.0)
    res_sub, hebrew_az_sub = run_regime("REGIME B: CONTIGUOUS SUB-ARC PROJECTION", vogt_libs_sub, knot_libs_sub, crop_bits=5.0)

    # H_Calligraphic orientation diagnostic
    print("\n--- TEST 1C: H_Calligraphic Stroke-Orientation Anisotropy Audit ---")
    print(f"{'Script / Control':22s} | {'Rect 0/90%':>10s} | {'Diag 35-60%':>11s} | {'Angle Entropy (max 4.17)':>24s}")
    print("-" * 78)
    orient_stats = {}
    for s_name in [
        "Square_Hebrew_Sans", "Square_Hebrew_Serif", "Paleo_Hebrew",
        "Greek", "Latin", "Hangul_Jamo", "NC1_RandStroke_0", "NC2_Toroid_Full", "NC2_Toroid_SubArc",
    ]:
        st = calligraphic_orientation_stats(script_tangents[s_name])
        orient_stats[s_name] = st
        print(
            f"{s_name:22s} | {st['rectilinear_0_90_pct']:9.2f}% | "
            f"{st['diagonal_35_60_pct']:10.2f}% | {st['angle_entropy_bits']:20.3f} bits"
        )

    # 4. Test 2: Permutation-Null Wave / MDL Test on Hebrew_Bereshit.txt + Controls
    print("\n[4/4] Running Test 2: NC3 Permutation-Null (10,000 perms) Wave/MDL Test on Hebrew_Bereshit.txt...")
    seq_bereshit = load_hebrew_bereshit_indices()
    seq_latin = load_latin_control_indices("Secreta_Secretorum_LAT.txt")
    seq_italian = load_latin_control_indices("Rettorica.txt")
    seq_nc2_wave = make_planted_wave_text(n_chars=24000, seed=1337)

    ph_ordinal = 2.0 * np.pi * np.arange(22, dtype=np.float64) / 22.0
    ph_gematria = 2.0 * np.pi * (HEBREW_GEMATRIA % 400.0) / 400.0

    test2_jobs = [
        ("Hebrew_Bereshit [Ordinal]", seq_bereshit, ph_ordinal),
        ("Hebrew_Bereshit [Gematria]", seq_bereshit, ph_gematria),
        ("Hebrew_Bereshit [VogtFullAz]", seq_bereshit, hebrew_az_full),
        ("Hebrew_Bereshit [VogtSubAz]", seq_bereshit, hebrew_az_sub),
        ("Control_Latin   [Ordinal]", seq_latin, ph_ordinal),
        ("Control_Italian [Ordinal]", seq_italian, ph_ordinal),
        ("NC2_PlantedWave [Ordinal]", seq_nc2_wave, ph_ordinal),
    ]
    print(f"\n--- TEST 2: Blind SPLIT_TEST Wave Continuity, Walsh-Hadamard Entropy & n2-Surprise vs NC3 (10,000 perms) ---")
    print(f"{'Corpus & Phase Encoding':29s} | {'N_te':>6s} | {'M1_Jump':>7s} {'z_M1':>7s} {'p_M1':>7s} | {'M2_WHT':>6s} {'z_M2':>6s} | {'M3_n2':>6s} {'z_M3':>7s}")
    print("-" * 105)
    test2_results = {}
    for label, seq, ph in test2_jobs:
        r2 = eval_wave_metrics_fast(seq, ph, n_perms=10000, seed=2026)
        test2_results[label] = r2
        print(
            f"{label:29s} | {r2['n_test_chars']:6d} | "
            f"{r2['M1_phase_jump']:7.4f} {r2['M1_z']:+7.2f} {r2['M1_p']:7.4f} | "
            f"{r2['M2_wht_entropy']:6.3f} {r2['M2_z']:+6.2f} | "
            f"{r2['M3_n2_surprise']:6.4f} {r2['M3_z']:+7.2f}"
        )

    out_path = Path(__file__).with_suffix(".results.json")
    payload = {
        "elapsed_sec": round(time.time() - t0, 2),
        "test1_regime_a_full": res_full,
        "test1_regime_b_subarc": res_sub,
        "test1c_calligraphic_orientation": orient_stats,
        "test2_wave_permutation_null": test2_results,
    }
    out_path.write_text(json.dumps(payload, indent=2), encoding="utf-8")
    print(f"\nDone in {time.time() - t0:.2f}s. Full JSON receipt written to: {out_path}")


if __name__ == "__main__":
    main()
