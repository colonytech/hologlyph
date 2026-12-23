#!/usr/bin/env python3
"""
probe_4d_gr24_vs_3d_s2.py
=========================
Phase-0 Controlled Empirical Discovery Probe (Wave C Option A):
Tests whether true 6-plane SO(4) / Oriented Grassmannian Gr(2,4) ~= S^2_+ x S^2_-
projections of a single 4D chiral curve strictly beat the classical 3D S^2 Fejes Toth
Tammes ceiling in 2D Chamfer AND 32x32 optical ZNCC space across M in {64, 256, 1024}.

Strict Scientific Controls (Identical harmonic ceiling k <= 4 & equal candidate budget):
  - 3D_S2            : Optimal 3D chiral curves projected from Tammes-repelled M-point S^2 codes.
  - NC_FlatW_Gr24    : Negative control — pure 3D curve (w(t) = 0) through the 4D Gr(2,4) projector.
  - 4D_Gr24_Clifford : True 4D chiral Clifford (p,q) knots + 4-axis harmonics through exact
                       Spin(4) double-quaternion frames over Tammes k x k lattices on S^2_+ x S^2_-.

Strict Softspace hygiene: ZERO `assert` statements; runs under `python3 -B -O`.
"""

import json
import math
import time
from pathlib import Path

import cv2
import numpy as np

ROOT = Path(__file__).resolve().parent.parent
OUT_JSON = ROOT / "results" / "probe_4d_gr24_vs_3d_s2.results.json"


# ============================================================================
# 1. Exact Tammes Sphere Packing (S^2) & Spin(4) Double-Quaternion Gr(2,4)
# ============================================================================

def tammes_s2_points(n: int, steps: int = 240) -> np.ndarray:
    """Riemannian Riesz s=8 repulsion on S^2 starting from Fibonacci spiral."""
    idx = np.arange(n, dtype=np.float64) + 0.5
    golden = math.pi * (3.0 - math.sqrt(5.0))
    z = 1.0 - 2.0 * idx / n
    r = np.sqrt(np.maximum(1.0 - z * z, 0.0))
    phi = idx * golden
    pts = np.stack([r * np.cos(phi), r * np.sin(phi), z], axis=1)

    def min_chord(p):
        dots = np.clip(p @ p.T, -1.0, 1.0)
        np.fill_diagonal(dots, -1.0)
        return float(np.sqrt(np.maximum(2.0 - 2.0 * np.max(dots), 0.0)))

    best = pts.copy()
    best_c = min_chord(pts)
    lr = 0.04 if n <= 64 else 0.02
    for st in range(steps):
        diff = pts[:, None, :] - pts[None, :, :]
        d2 = np.sum(diff ** 2, axis=2) + 1e-6
        np.fill_diagonal(d2, 1e9)
        inv = d2 ** (-4.0)
        grad = np.sum(diff * inv[:, :, None], axis=1)
        tang = grad - np.sum(grad * pts, axis=1, keepdims=True) * pts
        gn = np.max(np.linalg.norm(tang, axis=1)) + 1e-12
        pts = pts + (lr * (0.985 ** st)) * (tang / gn)
        pts /= np.linalg.norm(pts, axis=1, keepdims=True)
        c = min_chord(pts)
        if c > best_c:
            best_c = c
            best = pts.copy()
    return best


def qmul(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    """Hamilton product for quaternion arrays (..., 4) = (w, x, y, z)."""
    aw, ax, ay, az = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    bw, bx, by, bz = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    return np.stack([
        aw * bw - ax * bx - ay * by - az * bz,
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
    ], axis=-1)


def qconj(q: np.ndarray) -> np.ndarray:
    out = q.copy()
    out[..., 1:] = -out[..., 1:]
    return out


def s2_to_unit_quat_lifting_i(vec3: np.ndarray) -> np.ndarray:
    """
    Maps unit vector v in S^2 to unit quaternion q in S^3 such that:
        qconj(q) * i * q == v  (exact Hopf lift into Spin(4)!)
    For v = (vx, vy, vz), rotate i=(1,0,0) to v around axis i x v = (0, -vz, vy).
    """
    n = len(vec3)
    out = np.zeros((n, 4), dtype=np.float64)
    for k in range(n):
        vx, vy, vz = float(vec3[k, 0]), float(vec3[k, 1]), float(vec3[k, 2])
        if vx < -0.999999:
            # 180-deg rotation around j maps i -> -i
            out[k] = [0.0, 0.0, 1.0, 0.0]
        else:
            # Half-angle formula: q = normalize(1 + vx, 0, vz, -vy) gives qconj*i*q = v!
            # Verify: for q = (w, 0, y, z), qconj*i*q = ((w^2-y^2-z^2), -2wz, 2wy)
            # So setting y = vz, z = -vy gives (w^2-y^2-z^2, 2w*vy, 2w*vz) -> exact v!
            w = 1.0 + vx
            y = vz
            z = -vy
            norm = math.sqrt(w * w + y * y + z * z)
            out[k] = [w / norm, 0.0, y / norm, z / norm]
    return out


def build_gr24_frames(m_total: int) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """
    Constructs exact orthonormal 2-frames (U, V) in R^{M x 4} representing an optimal
    k x k Tammes product lattice on Gr(2,4) ~= S^2_+ x S^2_-.
    Returns (U, V, parity_bits, anti_U_V_pair).
    """
    k_side = int(round(math.sqrt(m_total)))
    s_pts = tammes_s2_points(k_side, steps=260)
    q_s = s2_to_unit_quat_lifting_i(s_pts)  # (k_side, 4)

    # Product grid (i, j) in k_side x k_side
    ql = np.repeat(q_s, k_side, axis=0)   # (M, 4)
    qr = np.tile(q_s, (k_side, 1))        # (M, 4)
    qi = np.zeros_like(ql)
    qi[:, 1] = 1.0  # pure i quaternion

    # Exact Spin(4) orthonormal 2-frame:
    #   u = conj(qL) * 1 * qR
    #   v = conj(qL) * i * qR
    # Guarantees Im(v * conj(u)) = a_+ in S^2_+ and Im(conj(u) * v) = b_- in S^2_-!
    U = qmul(qconj(ql), qr)
    V = qmul(qconj(ql), qmul(qi, qr))

    # Antipodal orientation flip (a_+, b_-) -> (-a_+, -b_-) corresponds to (u, -v) in 2D
    # Wait: in 3D, antipodal -n reflects x -> -x (chirality test!). In 4D, reversing the
    # orientation of the 2-plane (u, v) -> (-u, v) is the exact chiral mirror check!
    # Parity bit for checkerboard OCP half-bank (exact balanced M/2 split)
    ii = np.repeat(np.arange(k_side), k_side)
    jj = np.tile(np.arange(k_side), k_side)
    parity = (ii + jj) & 1

    # Verify orthonormality numerically
    u_err = float(np.max(np.abs(np.sum(U * U, axis=1) - 1.0)))
    v_err = float(np.max(np.abs(np.sum(V * V, axis=1) - 1.0)))
    uv_err = float(np.max(np.abs(np.sum(U * V, axis=1))))
    return U, V, parity, np.array([u_err, v_err, uv_err])


def build_s2_frames_3d(m_total: int) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Tammes-optimal M-point S^2 viewing frames (U, V) in R^{M x 3}."""
    normals = tammes_s2_points(m_total, steps=260 if m_total <= 256 else 120)
    U = np.zeros((m_total, 3), dtype=np.float64)
    V = np.zeros((m_total, 3), dtype=np.float64)
    for i in range(m_total):
        nx, ny, nz = float(normals[i, 0]), float(normals[i, 1]), float(normals[i, 2])
        az = math.atan2(ny, nx)
        el = math.asin(max(-0.9999, min(0.9999, nz)))
        ca, sa = math.cos(az), math.sin(az)
        ce, se = math.cos(el), math.sin(el)
        U[i] = [-sa, ca, 0.0]
        V[i] = [-se * ca, -se * sa, ce]
    parity = np.arange(m_total) & 1
    return U, V, parity


# ============================================================================
# 2. Curve Generators (Equal Harmonic Ceiling k <= 4!) & Fast Vectorized Metrics
# ============================================================================

def sample_3d_curve(rng: np.random.Generator, n_pts: int = 32) -> np.ndarray:
    """Random chiral 3D curve using harmonics k in {1, 2, 3, 4} (RMS=1)."""
    t = np.linspace(0.0, 2.0 * math.pi, n_pts, endpoint=False)
    # 3 axes x 4 harmonics (cos + sin = 24 params -> same harmonic ceiling k <= 4!)
    pts = np.zeros((n_pts, 3), dtype=np.float64)
    for ax in range(3):
        for k in range(1, 5):
            scale = 1.0 / (k ** 0.75)
            ac = float(rng.normal(0.0, scale))
            bs = float(rng.normal(0.0, scale))
            pts[:, ax] += ac * np.cos(k * t) + bs * np.sin(k * t)
    pts -= pts.mean(axis=0, keepdims=True)
    rms = math.sqrt(float(np.mean(np.sum(pts ** 2, axis=1))))
    return pts / max(rms, 1e-9)


def sample_4d_clifford_curve(rng: np.random.Generator, n_pts: int = 32) -> np.ndarray:
    """
    True 4D chiral Clifford torus-knot + 4-axis harmonics (k in {1, 2, 3, 4}, RMS=1).
    Uses genuinely 4D-coupled (x, y, z, w) components so every SO(4) plane captures
    independent orthogonal geometry!
    """
    t = np.linspace(0.0, 2.0 * math.pi, n_pts, endpoint=False)
    # Clifford base torus knot on S^3: (cos(p t), sin(p t), cos(q t + ph), sin(q t + ph))
    p = int(rng.choice([1, 2, 3]))
    q = int(rng.choice([2, 3, 4]))
    if p == q:
        q = (q % 4) + 1
    ph = float(rng.uniform(0.0, 2.0 * math.pi))
    c_mix = float(rng.uniform(0.35, 0.75))

    pts = np.zeros((n_pts, 4), dtype=np.float64)
    pts[:, 0] = c_mix * np.cos(p * t)
    pts[:, 1] = c_mix * np.sin(p * t)
    pts[:, 2] = c_mix * np.cos(q * t + ph)
    pts[:, 3] = c_mix * np.sin(q * t + ph)

    # Chiral 4-axis asymmetric harmonic perturbations (k in {1, 2, 3, 4})
    for ax in range(4):
        for k in range(1, 5):
            scale = 0.65 / (k ** 0.8)
            ac = float(rng.normal(0.0, scale))
            bs = float(rng.normal(0.0, scale))
            pts[:, ax] += ac * np.cos(k * t) + bs * np.sin(k * t)

    pts -= pts.mean(axis=0, keepdims=True)
    rms = math.sqrt(float(np.mean(np.sum(pts ** 2, axis=1))))
    return pts / max(rms, 1e-9)


def project_batch(curve: np.ndarray, U: np.ndarray, V: np.ndarray) -> np.ndarray:
    """Projects curve (P, D) onto M frames U, V (M, D) -> normalized (M, P, 2)."""
    px = U @ curve.T  # (M, P)
    py = V @ curve.T  # (M, P)
    g = np.stack([px, py], axis=2)  # (M, P, 2)
    g -= g.mean(axis=1, keepdims=True)
    rms = np.sqrt(np.mean(np.sum(g ** 2, axis=2), axis=1, keepdims=True))[:, :, None]
    return g / np.maximum(rms, 1e-9)


def fast_all_pairs_chamfer(glyphs: np.ndarray) -> np.ndarray:
    """
    Exact symmetric all-pairs 2D Chamfer matrix (M, M) using vectorized chunking.
    glyphs: (M, P, 2) with P=24..32.
    """
    M, P, _ = glyphs.shape
    mat = np.zeros((M, M), dtype=np.float32)
    g32 = glyphs.astype(np.float32)
    # Chunk rows for bounded L3 cache footprint
    chunk = 32 if M >= 256 else M
    for i0 in range(0, M, chunk):
        i1 = min(M, i0 + chunk)
        A = g32[i0:i1]  # (C, P, 2)
        for j0 in range(i0, M, chunk):
            j1 = min(M, j0 + chunk)
            B = g32[j0:j1]  # (D, P, 2)
            # Squared distance: ||a||^2 + ||b||^2 - 2 a.b -> (C, D, P, P)
            # Compute via einsum for fast BLAS-backed speed!
            aa = np.sum(A * A, axis=2)[:, None, :, None]      # (C, 1, P, 1)
            bb = np.sum(B * B, axis=2)[None, :, None, :]      # (1, D, 1, P)
            ab = np.einsum("cpk,dqk->cdpq", A, B)             # (C, D, P, P)
            d2 = np.maximum(aa + bb - 2.0 * ab, 0.0)
            d_ab = np.mean(np.sqrt(np.min(d2, axis=3)), axis=2)
            d_ba = np.mean(np.sqrt(np.min(d2, axis=2)), axis=2)
            ch = 0.5 * (d_ab + d_ba)
            mat[i0:i1, j0:j1] = ch
            if j0 != i0:
                mat[j0:j1, i0:i1] = ch.T
    np.fill_diagonal(mat, 999.0)
    return mat


def compute_optical_zncc_metrics(glyphs_64pt: np.ndarray, parity: np.ndarray) -> dict:
    """
    Renders every symbol onto a real 32x32 antialiased optical cell (matching
    hologlyph_grp1_core.c) and measures exact ZNCC margins clean, blur=1.5px, blur=2.5px!
    """
    M = len(glyphs_64pt)
    tpl_clean = np.zeros((M, 1024), dtype=np.float32)
    tpl_b15 = np.zeros((M, 1024), dtype=np.float32)
    tpl_b25 = np.zeros((M, 1024), dtype=np.float32)
    psf_k = np.array([[0, 1, 0], [1, 4, 1], [0, 1, 0]], dtype=np.float32) / 8.0

    for m in range(M):
        xy = glyphs_64pt[m]
        ma = float(np.max(np.abs(xy))) + 1e-9
        pts = np.rint(16.0 + (xy / ma) * 12.0).astype(np.int32)
        im = np.full((32, 32), 255, dtype=np.uint8)
        cv2.polylines(im, [pts], True, 16, thickness=2, lineType=cv2.LINE_AA)
        im_psf = cv2.filter2D(im, -1, psf_k)

        def norm_vec(arr):
            v = arr.astype(np.float32).ravel()
            v -= v.mean()
            return v / max(float(np.linalg.norm(v)), 1e-6)

        tpl_clean[m] = norm_vec(im_psf)
        tpl_b15[m] = norm_vec(cv2.GaussianBlur(im, (0, 0), sigmaX=1.5, sigmaY=1.5))
        tpl_b25[m] = norm_vec(cv2.GaussianBlur(im, (0, 0), sigmaX=2.5, sigmaY=2.5))

    def eval_bank(query_mat, bank_mask_only=False):
        sim = query_mat @ tpl_clean.T  # (M, M)
        self_sim = np.diag(sim).copy()
        np.fill_diagonal(sim, -9.0)
        if bank_mask_only:
            diff_par = (parity[:, None] != parity[None, :])
            sim[diff_par] = -9.0
        best_rival = np.max(sim, axis=1)
        margins = self_sim - best_rival
        return {
            "min_margin": round(float(np.min(margins)), 4),
            "p05_margin": round(float(np.percentile(margins, 5)), 4),
            "mean_margin": round(float(np.mean(margins)), 4),
            "acc_pct": round(100.0 * float(np.mean(margins > 0.0)), 2),
        }

    return {
        "full_M_clean": eval_bank(tpl_clean, False),
        "full_M_blur15": eval_bank(tpl_b15, False),
        "full_M_blur25": eval_bank(tpl_b25, False),
        "half_bank_clean": eval_bank(tpl_clean, True),
        "half_bank_blur15": eval_bank(tpl_b15, True),
        "half_bank_blur25": eval_bank(tpl_b25, True),
    }


def eval_condition(name: str, m_total: int, n_trials: int, seed: int, U: np.ndarray, V: np.ndarray, parity: np.ndarray):
    rng = np.random.default_rng(seed)
    best_min_ch = -1.0
    best_curve = None
    best_mat = None

    # Use 24-pt fast screening for M=1024, 32-pt for M<=256
    n_pts_screen = 24 if m_total >= 1024 else 32

    for _ in range(n_trials):
        if name == "3D_S2":
            c = sample_3d_curve(rng, n_pts_screen)
            g = project_batch(c, U, V)
        elif name == "NC_FlatW_Gr24":
            c3 = sample_3d_curve(rng, n_pts_screen)
            c = np.concatenate([c3, np.zeros((n_pts_screen, 1))], axis=1)  # w(t) === 0!
            g = project_batch(c, U, V)
        else:
            c = sample_4d_clifford_curve(rng, n_pts_screen)
            g = project_batch(c, U, V)

        mat = fast_all_pairs_chamfer(g)
        # Score by min pairwise Chamfer (with 5th-percentile tie-break)
        nn = np.min(mat, axis=1)
        sc = float(np.min(nn)) + 0.15 * float(np.percentile(nn, 5))
        if sc > best_min_ch:
            best_min_ch = sc
            best_curve = c
            best_mat = mat

    # Detailed evaluation on winning curve
    g_best = project_batch(best_curve, U, V)
    nn_all = np.min(best_mat, axis=1)

    # Half-bank (checkerboard OCP parity) nearest-neighbor Chamfer
    mat_hb = best_mat.copy()
    mat_hb[parity[:, None] != parity[None, :]] = 999.0
    nn_hb = np.min(mat_hb, axis=1)

    # Chiral antipodal mirror separation: compare (x, y) vs (-x, y)
    g_mir = g_best.copy()
    g_mir[:, :, 0] = -g_mir[:, :, 0]
    anti_d = []
    for m in range(min(m_total, 128)):
        a, b = g_best[m], g_mir[m]
        d2 = np.sum((a[:, None, :] - b[None, :, :]) ** 2, axis=2)
        anti_d.append(0.5 * (float(np.mean(np.sqrt(np.min(d2, axis=1)))) + float(np.mean(np.sqrt(np.min(d2, axis=0))))))

    # Upsample winning curve cleanly via FFT/trig to 64 pts for crisp 32x32 optical template test
    fft_c = np.fft.rfft(best_curve, axis=0)
    c64 = np.fft.irfft(fft_c, n=64, axis=0) * (64.0 / len(best_curve))
    g64 = project_batch(c64, U, V)
    opt = compute_optical_zncc_metrics(g64, parity)

    return {
        "condition": name,
        "M": m_total,
        "trials": n_trials,
        "min_chamfer_all": round(float(np.min(nn_all)), 4),
        "p05_chamfer_all": round(float(np.percentile(nn_all, 5)), 4),
        "mean_nn_chamfer_all": round(float(np.mean(nn_all)), 4),
        "min_chamfer_halfbank": round(float(np.min(nn_hb)), 4),
        "p05_chamfer_halfbank": round(float(np.percentile(nn_hb, 5)), 4),
        "min_antipodal_chamfer": round(float(np.min(anti_d)), 4),
        "mean_antipodal_chamfer": round(float(np.mean(anti_d)), 4),
        "optical_32x32_zncc": opt,
    }


def main():
    t0 = time.perf_counter()
    results = {"version": "wave-c-phase0-probe", "benchmarks": []}

    # Equal trial budget per condition for 100% fair comparison!
    schedule = [(64, 50), (256, 30), (1024, 12)]

    for m_total, n_trials in schedule:
        print(f"\n=== M = {m_total} ({int(round(math.log2(m_total)))} bits/symbol, {n_trials} curves/condition) ===")
        U3, V3, p3 = build_s2_frames_3d(m_total)
        U4, V4, p4, ortho_err = build_gr24_frames(m_total)
        print(f"  Gr(2,4) Spin(4) frame orthonormality max err: {ortho_err.max():.2e}")

        r_3d = eval_condition("3D_S2", m_total, n_trials, 7000 + m_total, U3, V3, p3)
        r_nc = eval_condition("NC_FlatW_Gr24", m_total, n_trials, 8000 + m_total, U4, V4, p4)
        r_4d = eval_condition("4D_Gr24_Clifford", m_total, n_trials, 9000 + m_total, U4, V4, p4)

        gain_all = (r_4d["min_chamfer_all"] / max(r_3d["min_chamfer_all"], 1e-9) - 1.0) * 100.0
        gain_hb = (r_4d["min_chamfer_halfbank"] / max(r_3d["min_chamfer_halfbank"], 1e-9) - 1.0) * 100.0
        gain_p05 = (r_4d["p05_chamfer_all"] / max(r_3d["p05_chamfer_all"], 1e-9) - 1.0) * 100.0

        for r in (r_3d, r_nc, r_4d):
            o = r["optical_32x32_zncc"]
            print(
                f"  {r['condition']:17s} | minCh={r['min_chamfer_all']:.4f} (p05={r['p05_chamfer_all']:.4f}, HB={r['min_chamfer_halfbank']:.4f}) "
                f"| anti={r['mean_antipodal_chamfer']:.3f} "
                f"| ZNCC(HB) clean={o['half_bank_clean']['acc_pct']:5.1f}% (m={o['half_bank_clean']['min_margin']:+.3f}) "
                f"b1.5={o['half_bank_blur15']['acc_pct']:5.1f}% (p05={o['half_bank_blur15']['p05_margin']:+.3f}) "
                f"b2.5={o['half_bank_blur25']['acc_pct']:5.1f}%"
            )
        print(f"  >>> 4D Gr(2,4) vs 3D S^2 Gain: minCh={gain_all:+.1f}%, p05Ch={gain_p05:+.1f}%, HalfBank minCh={gain_hb:+.1f}%")

        results["benchmarks"].append({
            "M": m_total,
            "bits_per_symbol": int(round(math.log2(m_total))),
            "spin4_frame_ortho_max_err": float(ortho_err.max()),
            "3D_S2": r_3d,
            "NC_FlatW_Gr24": r_nc,
            "4D_Gr24_Clifford": r_4d,
            "delta_4d_vs_3d_pct": {
                "min_chamfer_all": round(gain_all, 2),
                "p05_chamfer_all": round(gain_p05, 2),
                "min_chamfer_halfbank": round(gain_hb, 2),
            },
        })

    results["wall_seconds"] = round(time.perf_counter() - t0, 3)
    OUT_JSON.write_text(json.dumps(results, indent=2) + "\n")
    print(f"\nSAVED {OUT_JSON} in {results['wall_seconds']}s")


if __name__ == "__main__":
    main()
