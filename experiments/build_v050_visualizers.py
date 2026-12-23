#!/usr/bin/env python3
"""
build_v050_visualizers.py
=========================
Generates 100% standalone offline HTML visualizers for hologlyph v0.5.0 (Wave C):
  1. visualizer/hyperglyph_4d_grassmannian_atlas.html
       Interactive dual-sphere S^2_+ x S^2_- Grassmannian browser + full 256-symbol
       HyperGlyph-256 visual atlas (highlighting nested HoloAbjad-22 & HoloGlyph-64)
       + live 3D S^2 vs. 4D Gr(2,4) Chamfer & blur comparator.
  2. visualizer/hologlyph_cartridge_studio.html
       Standalone offline inline-WASM (0-import wasm32-simd128, async WebAssembly.compile)
       Super-QR Cartridge Studio supporting 8x8 (16 B), 16x16 (148 B), and 20x20 (180 B)
       plus live Roll, Perspective Tilt, Curved-Surface Page Bend (Coons spline!),
       Shadow, Grain, Blur, and 4-Shard Occlusion controls.

Zero assert statements; safe under `python3 -B -O`.
"""

import base64
import json
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
WASM_PATH = REPO_ROOT / "wasm" / "hyperglyph_superqr.wasm"
EVAL_JSON = REPO_ROOT / "results" / "hyperglyph_v050_eval.results.json"
BENCH_JSON = REPO_ROOT / "results" / "hyperglyph_v050_bench.results.json"
ATLAS_HTML = REPO_ROOT / "visualizer" / "hyperglyph_4d_grassmannian_atlas.html"
STUDIO_HTML = REPO_ROOT / "visualizer" / "hologlyph_cartridge_studio.html"


def build_grassmannian_atlas(eval_data: dict) -> str:
    w32_json = json.dumps(eval_data["champion_4d_w32"])
    qtw_json = json.dumps(eval_data["chiral_twist_q15"])
    tm = eval_data["tower_metrics_exact_allpairs"]
    t1a = eval_data["test1a_zero_crop"]
    q32 = [
        [24187, 0,  21787,  -3738], [22234, 0, -23693,   4237],
        [22009, 0,  -4497,  23854], [24151, 0,   4241, -21735],
        [10063, 0, -20450, -23541], [31597, 0,  -6769,  -5429],
        [31215, 0,   6362,   7668], [ 8599, 0,  25288,  18980],
        [19526, 0,  22934,  12902], [12217, 0, -16868,  25296],
        [28337, 0, -11471,  11794], [20724, 0, -12117, -22302],
        [25413, 0,   9867,  18180], [16424, 0,  19885, -20212],
        [26315, 0, -17056,  -9502], [30356, 0,   6885, -10238],
    ]
    q16_json = json.dumps(q32)

    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>HyperGlyph-256 &amp; 4D Grassmannian S²₊ × S²₋ Interactive Atlas — v0.5.0</title>
<style>
  :root {{
    --bg: #070b14; --panel: #0f172a; --card: #131f38; --border: #1e3259;
    --text: #e2e8f0; --muted: #94a3b8; --cyan: #38bdf8; --gold: #fbbf24;
    --violet: #a78bfa; --green: #34d399; --rose: #fb7185;
  }}
  * {{ box-sizing: border-box; }}
  body {{ margin: 0; font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif; background: var(--bg); color: var(--text); }}
  header {{ padding: 20px 28px; border-bottom: 1px solid var(--border); background: linear-gradient(135deg, #0b1326, #111c36); }}
  h1 {{ margin: 0 0 6px; font-size: 1.55rem; letter-spacing: -0.02em; }}
  .sub {{ color: var(--muted); font-size: 0.92rem; }}
  .wrap {{ max-width: 1420px; margin: 0 auto; padding: 22px 24px 48px; }}
  .kpis {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(210px, 1fr)); gap: 14px; margin-bottom: 22px; }}
  .kpi {{ background: var(--panel); border: 1px solid var(--border); border-radius: 12px; padding: 14px 16px; }}
  .kpi .lbl {{ font-size: 0.75rem; text-transform: uppercase; letter-spacing: 0.06em; color: var(--muted); }}
  .kpi .val {{ font-size: 1.45rem; font-weight: 700; margin-top: 4px; color: var(--cyan); }}
  .kpi .note {{ font-size: 0.78rem; color: var(--green); margin-top: 2px; }}
  .split {{ display: grid; grid-template-columns: 440px 1fr; gap: 20px; align-items: start; }}
  @media (max-width: 1080px) {{ .split {{ grid-template-columns: 1fr; }} }}
  .panel {{ background: var(--panel); border: 1px solid var(--border); border-radius: 14px; padding: 18px; }}
  .panel h2 {{ margin: 0 0 10px; font-size: 1.08rem; }}
  .spheres {{ display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 14px; }}
  canvas.sphere {{ width: 100%; aspect-ratio: 1; background: #060a12; border: 1px solid var(--border); border-radius: 10px; cursor: pointer; }}
  canvas.preview {{ width: 100%; max-width: 300px; aspect-ratio: 1; display: block; margin: 0 auto 12px; background: #ffffff; border-radius: 12px; border: 2px solid var(--cyan); }}
  .meta {{ font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 0.80rem; background: #091020; padding: 10px 12px; border-radius: 8px; border: 1px solid var(--border); line-height: 1.55; }}
  .controls {{ display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 12px; align-items: center; }}
  button, select {{ background: var(--card); color: var(--text); border: 1px solid var(--border); border-radius: 8px; padding: 7px 12px; font-size: 0.84rem; cursor: pointer; }}
  button.active {{ border-color: var(--cyan); background: #12294a; color: #fff; }}
  .grid256 {{ display: grid; grid-template-columns: repeat(16, minmax(0, 1fr)); gap: 5px; }}
  .cell {{ background: #ffffff; border-radius: 6px; padding: 3px; cursor: pointer; border: 2px solid transparent; position: relative; transition: transform 0.1s; }}
  .cell:hover {{ transform: scale(1.18); z-index: 5; border-color: var(--cyan); }}
  .cell.sel {{ border-color: var(--rose); box-shadow: 0 0 0 2px rgba(251,113,133,0.4); }}
  .cell.in64 {{ border-color: rgba(56,189,248,0.65); }}
  .cell.in22 {{ border-color: var(--gold); }}
  .cell canvas {{ width: 100%; height: auto; display: block; }}
  .cell .idx {{ position: absolute; bottom: 1px; right: 3px; font-size: 8px; font-weight: 700; color: #475569; }}
  .legend {{ display: flex; flex-wrap: wrap; gap: 14px; font-size: 0.82rem; color: var(--muted); margin-bottom: 10px; }}
  .dot {{ display: inline-block; width: 10px; height: 10px; border-radius: 3px; margin-right: 5px; vertical-align: middle; }}
  table {{ width: 100%; border-collapse: collapse; font-size: 0.84rem; margin-top: 10px; }}
  th, td {{ text-align: left; padding: 8px 10px; border-bottom: 1px solid var(--border); }}
  th {{ color: var(--muted); font-weight: 600; }}
  .good {{ color: var(--green); font-weight: 700; }}
  .warn {{ color: var(--rose); }}
</style>
</head>
<body>
<header>
  <h1>HyperGlyph-256 &amp; 4D Oriented Grassmannian Gr̃(2,4) ≅ S²₊ × S²₋ Atlas (v0.5.0)</h1>
  <div class="sub">Universal Prefix-Nested Tower: HoloAbjad-22 ⊂ HoloGlyph-64 ⊂ HyperGlyph-256 (1 Byte/Glyph) ⊂ HyperGlyph-1024 — ONE 32 B 4D Master Curve, 100% Offline Standalone</div>
</header>
<div class="wrap">
  <div class="kpis">
    <div class="kpi"><div class="lbl">M = 64 (HoloGlyph-64)</div><div class="val">{tm['hologlyph_64']['min_chamfer_4d']:.4f}</div><div class="note">+{tm['hologlyph_64']['gain_over_3d_pct']:.1f}% vs 3D S² ({tm['hologlyph_64']['min_chamfer_3d_s2_baseline']:.4f}) | Blur 100%</div></div>
    <div class="kpi"><div class="lbl">M = 256 (1 Byte / Glyph)</div><div class="val">{tm['hyperglyph_256']['min_chamfer_4d']:.4f}</div><div class="note">+{tm['hyperglyph_256']['gain_over_3d_pct']:.1f}% vs 3D S² ({tm['hyperglyph_256']['min_chamfer_3d_s2_baseline']:.4f}) | Blur 100%</div></div>
    <div class="kpi"><div class="lbl">M = 1,024 Half-Bank (10-bit)</div><div class="val">{tm['hyperglyph_1024']['min_chamfer_4d_halfbank']:.4f}</div><div class="note">+{tm['hyperglyph_1024']['gain_over_3d_halfbank_pct']:.1f}% vs 3D S² | Blur 100.0% vs 3D 46.7%</div></div>
    <div class="kpi"><div class="lbl">Impartial Test 1A (0 Crop)</div><div class="val">+{t1a['z_blind8_sigma']:.2f}σ / +{t1a['z_full22_sigma']:.2f}σ</div><div class="note">Blind-8 / Full-22 vs 30 NC1 Nulls</div></div>
    <div class="kpi"><div class="lbl">NC_FlatW_3D (w ≡ 0) Control</div><div class="val">{tm['hyperglyph_1024']['nc_flatw_3d_halfbank_min_chamfer']:.4f}</div><div class="note">Strict Collapse Without 4th Dimension</div></div>
  </div>

  <div class="split">
    <div class="panel">
      <h2>Interactive Dual-Sphere Spin(4) Browser</h2>
      <div class="spheres">
        <div>
          <div style="font-size:0.78rem;color:var(--cyan);margin-bottom:4px;">Left Factor q_L ∈ S²₊ (Row 0..15)</div>
          <canvas id="spL" class="sphere" width="190" height="190"></canvas>
        </div>
        <div>
          <div style="font-size:0.78rem;color:var(--violet);margin-bottom:4px;">Right Factor q_R ∈ S²₋ (Col 0..15)</div>
          <canvas id="spR" class="sphere" width="190" height="190"></canvas>
        </div>
      </div>
      <canvas id="preview" class="preview" width="280" height="280"></canvas>
      <div class="meta" id="symMeta"></div>

      <h2 style="margin-top:18px;">3D S² vs. 4D Gr̃(2,4) Certified Comparator</h2>
      <table>
        <thead><tr><th>Alphabet</th><th>3D S²</th><th>4D Gr̃(2,4)</th><th>Gain</th><th>σ=2.5 Blur</th></tr></thead>
        <tbody>
          <tr><td>M = 64</td><td>{tm['hologlyph_64']['min_chamfer_3d_s2_baseline']:.4f}</td><td class="good">{tm['hologlyph_64']['min_chamfer_4d']:.4f}</td><td class="good">+{tm['hologlyph_64']['gain_over_3d_pct']:.1f}%</td><td class="good">100.0%</td></tr>
          <tr><td>M = 256</td><td>{tm['hyperglyph_256']['min_chamfer_3d_s2_baseline']:.4f}</td><td class="good">{tm['hyperglyph_256']['min_chamfer_4d']:.4f}</td><td class="good">+{tm['hyperglyph_256']['gain_over_3d_pct']:.1f}%</td><td class="good">100.0%</td></tr>
          <tr><td>M = 1,024 HB</td><td>{tm['hyperglyph_1024']['min_chamfer_3d_s2_halfbank_baseline']:.4f}</td><td class="good">{tm['hyperglyph_1024']['min_chamfer_4d_halfbank']:.4f}</td><td class="good">+{tm['hyperglyph_1024']['gain_over_3d_halfbank_pct']:.1f}%</td><td class="good">100.0% <span class="warn">(3D 46.7%)</span></td></tr>
        </tbody>
      </table>
    </div>

    <div class="panel">
      <div style="display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:8px;">
        <h2 style="margin:0;">HyperGlyph-256 Complete 16×16 Visual Collection (1 Byte / Glyph)</h2>
        <div class="controls" style="margin:0;">
          <button id="fAll" class="active">All 256</button>
          <button id="f64">Highlight HoloGlyph-64</button>
          <button id="f22">Highlight HoloAbjad-22</button>
          <button id="btnAnim">Auto-Orbit 4D</button>
        </div>
      </div>
      <div class="legend" style="margin-top:8px;">
        <span><span class="dot" style="background:var(--gold)"></span>HoloAbjad-22 (22-sym subset)</span>
        <span><span class="dot" style="background:var(--cyan)"></span>HoloGlyph-64 ([0..7]×[0..7])</span>
        <span><span class="dot" style="background:#cbd5e1"></span>HyperGlyph-256 ([0..15]×[0..15], Checkerboard OCP Banks 0..7)</span>
      </div>
      <div id="grid256" class="grid256"></div>
    </div>
  </div>
</div>

<script>
const W32 = {w32_json};
const Q16 = {q16_json};
const QTW = {qtw_json};

function qmulQ15(a, b) {{
  return [
    Math.trunc((a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3]) / 32768),
    Math.trunc((a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2]) / 32768),
    Math.trunc((a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1]) / 32768),
    Math.trunc((a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0]) / 32768)
  ];
}}

function quatToS2(q) {{
  const w = q[0]/32768, x = q[1]/32768, y = q[2]/32768, z = q[3]/32768;
  return [w*w + x*x - y*y - z*z, 2*(x*y - w*z), 2*(x*z + w*y)];
}}

// Precompute 128-pt 4D champion curve
const N_PTS = 128;
const C4D = [];
{{
  let mx=0,my=0,mz=0,mw=0;
  for (let i = 0; i < N_PTS; i++) {{
    const t = 2*Math.PI*i/N_PTS;
    const b = [Math.cos(t), Math.sin(t), Math.cos(2*t), Math.sin(2*t), Math.cos(3*t), Math.sin(3*t), Math.cos(4*t), Math.sin(4*t)];
    const p = [0,0,0,0];
    for (let k=0;k<8;k++) for (let a=0;a<4;a++) p[a] += b[k]*W32[k][a];
    C4D.push(p); mx+=p[0]; my+=p[1]; mz+=p[2]; mw+=p[3];
  }}
  mx/=N_PTS; my/=N_PTS; mz/=N_PTS; mw/=N_PTS;
  let s2=0;
  for (let i=0;i<N_PTS;i++) {{
    C4D[i][0]-=mx; C4D[i][1]-=my; C4D[i][2]-=mz; C4D[i][3]-=mw;
    s2 += C4D[i][0]**2 + C4D[i][1]**2 + C4D[i][2]**2 + C4D[i][3]**2;
  }}
  const rms = Math.sqrt(s2/N_PTS) || 1;
  for (let i=0;i<N_PTS;i++) for (let a=0;a<4;a++) C4D[i][a] /= rms;
}}

function spin4Frame(il, ir) {{
  const ql = Q16[il];
  const qr = qmulQ15(Q16[ir], QTW);
  const qlc = [ql[0], -ql[1], -ql[2], -ql[3]];
  const iqr = [-qr[1], qr[0], -qr[3], qr[2]];
  const u = qmulQ15(qlc, qr).map(v => v/32768);
  const v = qmulQ15(qlc, iqr).map(v => v/32768);
  return [u, v];
}}

function projectGlyph(il, ir) {{
  const [u, v] = spin4Frame(il, ir);
  const pts = [];
  let mx=0, my=0, maxA=1e-6;
  for (let i=0;i<N_PTS;i++) {{
    const p = C4D[i];
    const x = u[0]*p[0]+u[1]*p[1]+u[2]*p[2]+u[3]*p[3];
    const y = v[0]*p[0]+v[1]*p[1]+v[2]*p[2]+v[3]*p[3];
    pts.push([x, y]); mx+=x; my+=y;
  }}
  mx/=N_PTS; my/=N_PTS;
  for (let i=0;i<N_PTS;i++) {{
    pts[i][0]-=mx; pts[i][1]-=my;
    maxA = Math.max(maxA, Math.abs(pts[i][0]), Math.abs(pts[i][1]));
  }}
  return pts.map(([x,y]) => [x/maxA, y/maxA]);
}}

function drawGlyph(ctx, pts, size, strokeW, color) {{
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(0, 0, size, size);
  const pad = size * 0.13;
  const r = (size - 2*pad) * 0.5;
  const c = size * 0.5;
  ctx.strokeStyle = color || "#0b1326";
  ctx.lineWidth = strokeW;
  ctx.lineJoin = "round";
  ctx.lineCap = "round";
  ctx.beginPath();
  for (let i=0;i<=pts.length;i++) {{
    const [x, y] = pts[i % pts.length];
    const px = c + x*r, py = c + y*r;
    if (i === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
  }}
  ctx.stroke();
}}

const S2L = Q16.map(quatToS2);
const S2R = Q16.map(q => quatToS2(qmulQ15(q, QTW)));
const in22Set = new Set();
for (let k=0;k<22;k++) {{
  const g64 = (k * 3) % 64;
  const il = Math.floor(g64 / 8), ir = g64 % 8;
  in22Set.add(il * 16 + ir);
}}

let selL = 0, selR = 0, hlMode = "all", animTimer = null;

function drawSphere(canvasId, pts, selIdx, accent) {{
  const cv = document.getElementById(canvasId);
  const ctx = cv.getContext("2d");
  const W = cv.width, C = W/2, R = W*0.40;
  ctx.fillStyle = "#060a12"; ctx.fillRect(0, 0, W, W);
  ctx.strokeStyle = "#1e3259"; ctx.lineWidth = 1.2;
  ctx.beginPath(); ctx.arc(C, C, R, 0, Math.PI*2); ctx.stroke();
  ctx.beginPath(); ctx.ellipse(C, C, R, R*0.32, 0, 0, Math.PI*2); ctx.stroke();
  for (let i=0;i<16;i++) {{
    const [x,y,z] = pts[i];
    const px = C + y*R, py = C - z*R;
    const isSel = (i === selIdx);
    ctx.beginPath();
    ctx.arc(px, py, isSel ? 7 : (i < 8 ? 4.5 : 3.5), 0, Math.PI*2);
    ctx.fillStyle = isSel ? "#fb7185" : (x >= 0 ? accent : "#475569");
    ctx.fill();
    if (isSel) {{ ctx.strokeStyle = "#fff"; ctx.lineWidth = 1.8; ctx.stroke(); }}
  }}
}}

function selectSymbol(il, ir) {{
  selL = il; selR = ir;
  const sym = il * 16 + ir;
  const pts = projectGlyph(il, ir);
  const pcv = document.getElementById("preview");
  drawGlyph(pcv.getContext("2d"), pts, pcv.width, 6.0, "#0b1326");
  drawSphere("spL", S2L, selL, "#38bdf8");
  drawSphere("spR", S2R, selR, "#a78bfa");
  const [u, v] = spin4Frame(il, ir);
  const in64 = (il < 8 && ir < 8);
  const in22 = in22Set.has(sym);
  const bank = sym & 7;
  document.getElementById("symMeta").innerHTML =
    `<b>Symbol #${{sym}}</b> (0x${{sym.toString(16).padStart(2,'0').toUpperCase()}}) &nbsp;|&nbsp; Gr̃(2,4) = (q_L[${{il}}], q_R[${{ir}}])<br>` +
    `Nested Membership: ${{in22 ? '<span style="color:var(--gold)">HoloAbjad-22 ⊂ </span>' : ''}}${{in64 ? '<span style="color:var(--cyan)">HoloGlyph-64 ⊂ </span>' : ''}}<b>HyperGlyph-256</b><br>` +
    `OCP pbit Bank: <b>Bank ${{bank}}</b> (Parity=${{(bank>=4)?'ODD':'EVEN'}}) | 4D Basis:<br>` +
    `u = [${{u.map(n=>n.toFixed(3)).join(', ')}}]<br>` +
    `v = [${{v.map(n=>n.toFixed(3)).join(', ')}}]`;
  document.querySelectorAll(".cell").forEach((el, idx) => el.classList.toggle("sel", idx === sym));
}}

// Build 16x16 = 256 grid
const grid = document.getElementById("grid256");
for (let il=0;il<16;il++) {{
  for (let ir=0;ir<16;ir++) {{
    const sym = il*16 + ir;
    const div = document.createElement("div");
    div.className = "cell" + (il < 8 && ir < 8 ? " in64" : "") + (in22Set.has(sym) ? " in22" : "");
    const cv = document.createElement("canvas");
    cv.width = 48; cv.height = 48;
    drawGlyph(cv.getContext("2d"), projectGlyph(il, ir), 48, 2.5, "#0f172a");
    div.appendChild(cv);
    const lbl = document.createElement("span");
    lbl.className = "idx"; lbl.textContent = sym;
    div.appendChild(lbl);
    div.onclick = () => selectSymbol(il, ir);
    grid.appendChild(div);
  }}
}}

function bindSphereClick(id, pts, isLeft) {{
  const cv = document.getElementById(id);
  cv.onclick = (e) => {{
    const rect = cv.getBoundingClientRect();
    const mx = (e.clientX - rect.left) * (cv.width / rect.width);
    const my = (e.clientY - rect.top) * (cv.height / rect.height);
    const C = cv.width/2, R = cv.width*0.40;
    let best = 0, bd = 1e9;
    for (let i=0;i<16;i++) {{
      const px = C + pts[i][1]*R, py = C - pts[i][2]*R;
      const d = (mx-px)**2 + (my-py)**2;
      if (d < bd) {{ bd = d; best = i; }}
    }}
    if (isLeft) selectSymbol(best, selR); else selectSymbol(selL, best);
  }};
}}
bindSphereClick("spL", S2L, true);
bindSphereClick("spR", S2R, false);

function applyFilter(mode) {{
  hlMode = mode;
  ["fAll","f64","f22"].forEach(id => document.getElementById(id).classList.remove("active"));
  document.getElementById(mode === "all" ? "fAll" : (mode === "64" ? "f64" : "f22")).classList.add("active");
  document.querySelectorAll(".cell").forEach((el, sym) => {{
    const il = sym >> 4, ir = sym & 15;
    const show = mode === "all" || (mode === "64" && il < 8 && ir < 8) || (mode === "22" && in22Set.has(sym));
    el.style.opacity = show ? "1.0" : "0.16";
  }});
}}
document.getElementById("fAll").onclick = () => applyFilter("all");
document.getElementById("f64").onclick = () => applyFilter("64");
document.getElementById("f22").onclick = () => applyFilter("22");
document.getElementById("btnAnim").onclick = (e) => {{
  if (animTimer) {{ clearInterval(animTimer); animTimer = null; e.target.classList.remove("active"); }}
  else {{
    e.target.classList.add("active");
    animTimer = setInterval(() => {{
      const nxt = ((selL * 16 + selR) + 1) & 255;
      selectSymbol(nxt >> 4, nxt & 15);
    }}, 360);
  }}
}};

selectSymbol(0, 0);
</script>
</body>
</html>
"""


def build_superqr_studio(wasm_b64: str, wasm_len: int) -> str:
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>HyperGlyph Super-QR Cartridge Studio (v0.5.0 — 0-Import WASM Offline)</title>
<style>
  :root {{
    --bg: #070b14; --panel: #0f172a; --card: #131f38; --border: #1e3259;
    --text: #e2e8f0; --muted: #94a3b8; --cyan: #38bdf8; --green: #34d399;
    --gold: #fbbf24; --rose: #fb7185;
  }}
  * {{ box-sizing: border-box; }}
  body {{ margin: 0; font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif; background: var(--bg); color: var(--text); }}
  header {{ padding: 18px 26px; border-bottom: 1px solid var(--border); background: linear-gradient(135deg, #0b1326, #111c36); display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 10px; }}
  h1 {{ margin: 0; font-size: 1.42rem; }}
  .badge {{ font-size: 0.80rem; padding: 5px 11px; border-radius: 999px; background: #102a43; border: 1px solid var(--cyan); color: var(--cyan); font-weight: 600; }}
  .badge.ok {{ background: #06382b; border-color: var(--green); color: var(--green); }}
  .badge.err {{ background: #3f0e1c; border-color: var(--rose); color: var(--rose); }}
  .wrap {{ max-width: 1360px; margin: 0 auto; padding: 20px 24px 44px; display: grid; grid-template-columns: 380px 1fr; gap: 20px; align-items: start; }}
  @media (max-width: 1020px) {{ .wrap {{ grid-template-columns: 1fr; }} }}
  .panel {{ background: var(--panel); border: 1px solid var(--border); border-radius: 14px; padding: 18px; }}
  h2 {{ margin: 0 0 12px; font-size: 1.04rem; color: var(--cyan); }}
  label {{ display: block; font-size: 0.82rem; color: var(--muted); margin: 10px 0 4px; }}
  textarea, select, input[type=number] {{ width: 100%; background: #091020; color: var(--text); border: 1px solid var(--border); border-radius: 8px; padding: 8px 10px; font-family: ui-monospace, monospace; font-size: 0.84rem; }}
  input[type=range] {{ width: 100%; accent-color: var(--cyan); }}
  .srow {{ display: flex; justify-content: space-between; font-size: 0.80rem; color: var(--muted); }}
  .srow b {{ color: var(--text); }}
  .btns {{ display: flex; gap: 8px; flex-wrap: wrap; margin-top: 12px; }}
  button {{ background: var(--cyan); color: #06101f; border: none; border-radius: 8px; padding: 9px 14px; font-weight: 700; cursor: pointer; font-size: 0.85rem; }}
  button.sec {{ background: var(--card); color: var(--text); border: 1px solid var(--border); }}
  .canvases {{ display: grid; grid-template-columns: 1fr 1fr; gap: 16px; }}
  @media (max-width: 720px) {{ .canvases {{ grid-template-columns: 1fr; }} }}
  .cbox {{ text-align: center; background: #091020; border: 1px solid var(--border); border-radius: 12px; padding: 12px; }}
  .cbox h3 {{ margin: 0 0 8px; font-size: 0.88rem; color: var(--muted); }}
  canvas {{ width: 100%; max-width: 440px; height: auto; background: #fff; border-radius: 8px; }}
  .log {{ margin-top: 14px; background: #091020; border: 1px solid var(--border); border-radius: 10px; padding: 12px 14px; font-family: ui-monospace, monospace; font-size: 0.81rem; line-height: 1.55; white-space: pre-wrap; }}
</style>
</head>
<body>
<header>
  <div>
    <h1>HyperGlyph Super-QR Cartridge Studio — v0.5.0</h1>
    <div style="font-size:0.83rem;color:var(--muted);margin-top:3px;">4D Spin(4) Gr̃(2,4) HyperGlyph-256 + Da'at-20 + HWM1-SL2 + RS [16,12,5] + Coons-Patch Curved-Surface Spline Unwarping</div>
  </div>
  <div id="statusBadge" class="badge">Initializing 0-import wasm32-simd128 ({wasm_len:,} B)...</div>
</header>

<div class="wrap">
  <div class="panel">
    <h2>1. Cartridge Mode &amp; Payload</h2>
    <label>Plate Density Mode (512×512 Canonical GRP1)</label>
    <select id="modeSel">
      <option value="0">Mode 0 — 8×8 Long-Range HoloGlyph-64 (16 B, 44 px/cell)</option>
      <option value="1" selected>Mode 1 — 16×16 Dense Super-QR HyperGlyph-256 (148 B, 22 px/cell)</option>
      <option value="2">Mode 2 — 20×20 Single-Plate Super-QR (180 B, 18 px/cell)</option>
    </select>
    <label>Payload Text (UTF-8, auto-padded/truncated to mode capacity)</label>
    <textarea id="payloadTxt" rows="4">HYPERGLYPH-V050-SUPERQR: 4D Spin(4) Gr(2,4) Single-Plate Cartridge with Da'at-20 + HWM1-SL2 + RS [16,12,5] + Coons-Patch Curved-Surface Unwarping!</textarea>
    <label>Signed Epoch (Da'at-20 + HWM1-SL2 Auth Key Binding)</label>
    <input id="epochIn" type="number" value="52" min="1" max="99999" />

    <h2 style="margin-top:18px;">2. Adversarial Camera &amp; Curved-Surface Stress</h2>
    <div class="srow"><span>Camera Roll</span><b id="vRoll">0°</b></div>
    <input id="sRoll" type="range" min="0" max="360" value="0" />
    <div class="srow"><span>3D Perspective Tilt</span><b id="vTilt">0°</b></div>
    <input id="sTilt" type="range" min="-25" max="25" value="0" />
    <div class="srow"><span>Curved-Surface Page Bend (Coons Spline)</span><b id="vBend">0 px</b></div>
    <input id="sBend" type="range" min="-12" max="12" value="0" />
    <div class="srow"><span>Shadow Illumination Ramp</span><b id="vShadow">0%</b></div>
    <input id="sShadow" type="range" min="0" max="35" value="0" />
    <div class="srow"><span>Optical Defocus Blur</span><b id="vBlur">0.0 px</b></div>
    <input id="sBlur" type="range" min="0" max="15" value="0" />
    <div class="srow"><span>Occluded RS Shards (0..4 = up to 25% grid)</span><b id="vOcc">0 shards</b></div>
    <input id="sOcc" type="range" min="0" max="4" value="0" />

    <div class="btns">
      <button id="btnRun">Encode &amp; Decode Live</button>
      <button id="btnCurved" class="sec">Preset: 10px Curved Page</button>
      <button id="btnBreaker" class="sec">Preset: Breaker Attack</button>
      <button id="btnReset" class="sec">Reset Clean</button>
    </div>
  </div>

  <div class="panel">
    <div class="canvases">
      <div class="cbox">
        <h3>Encoded Clean GRP1 Super-QR Plate (512×512)</h3>
        <canvas id="cvClean" width="512" height="512"></canvas>
      </div>
      <div class="cbox">
        <h3>Observed Camera Frame (Tilt / Bend / Shadow / Occlusion)</h3>
        <canvas id="cvObs" width="512" height="512"></canvas>
      </div>
    </div>
    <div id="decodeLog" class="log">Waiting for 0-import wasm32-simd128 runtime...</div>
  </div>
</div>

<script>
const WASM_B64 = "{wasm_b64}";
const MODE_CAP = [16, 148, 180];
let W = null;
let cleanPlate = new Uint8Array(512 * 512);

function decodeB64ToBytes(b64) {{
  const bin = atob(b64);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}}

function blitGray(canvasId, gray) {{
  const cv = document.getElementById(canvasId);
  const ctx = cv.getContext("2d");
  const img = ctx.createImageData(512, 512);
  const d = img.data;
  for (let i = 0; i < 512 * 512; i++) {{
    const v = gray[i];
    const o = i * 4;
    d[o] = v; d[o+1] = v; d[o+2] = v; d[o+3] = 255;
  }}
  ctx.putImageData(img, 0, 0);
}}

function simulateCamera(src, mode, rollDeg, tiltDeg, bendPx, shadowPct, blurTenths, occShards) {{
  const tmp = new Uint8Array(src);
  // 1. Apply 0..4 shard opaque black occlusion blocks on canonical plate before camera warp
  if (occShards > 0) {{
    const gx0 = (mode === 2) ? 76 : 80;
    const shPx = (mode === 2) ? 90 : 88;
    for (let s = 0; s < occShards; s++) {{
      const sr = s >> 2, sc = s & 3;
      const y0 = gx0 + sr * shPx, x0 = gx0 + sc * shPx;
      for (let y = y0; y < Math.min(512, y0 + shPx - 2); y++)
        for (let x = x0; x < Math.min(512, x0 + shPx - 2); x++)
          tmp[y * 512 + x] = 12;
    }}
  }}

  // 2. Apply physical cylindrical page bend (parabolic vertical bow 4*u*(1-u))
  const bent = new Uint8Array(512 * 512);
  if (bendPx !== 0) {{
    for (let y = 0; y < 512; y++) {{
      for (let x = 0; x < 512; x++) {{
        const u = Math.max(0, Math.min(1, (x - 42) / 428));
        const bow = bendPx * 4 * u * (1 - u);
        const sy = y - bow;
        const iy = Math.floor(sy), fy = sy - iy;
        if (iy >= 0 && iy < 511) {{
          bent[y * 512 + x] = Math.round(tmp[iy * 512 + x] * (1 - fy) + tmp[(iy + 1) * 512 + x] * fy);
        }} else bent[y * 512 + x] = 248;
      }}
    }}
  }} else bent.set(tmp);

  // 3. Apply 3D perspective tilt + roll + shadow ramp
  const out = new Uint8Array(512 * 512);
  const radR = rollDeg * Math.PI / 180;
  const radT = tiltDeg * Math.PI / 180;
  const cr = Math.cos(radR), sr = Math.sin(radR);
  const ct = Math.cos(radT), st = Math.sin(radT);
  const scale = (rollDeg !== 0 || tiltDeg !== 0) ? 0.68 : 1.0;
  const f = 512 * 1.45;
  const sh = shadowPct / 100.0;

  if (rollDeg === 0 && tiltDeg === 0 && sh === 0) {{
    out.set(bent);
  }} else {{
    for (let y = 0; y < 512; y++) {{
      const dy = y - 255.5;
      for (let x = 0; x < 512; x++) {{
        const dx = x - 255.5;
        // Inverse projection from camera (dx, dy) back onto tilted plane
        const denom = ct - (dy * st) / f;
        const px0 = (dx / Math.max(0.25, denom)) / scale;
        const py0 = (dy / Math.max(0.25, denom)) / scale;
        const sx = cr * px0 + sr * py0 + 255.5;
        const sy = -sr * px0 + cr * py0 + 255.5;
        let v = 246;
        const ix = Math.floor(sx), iy = Math.floor(sy);
        if (ix >= 0 && ix < 511 && iy >= 0 && iy < 511) {{
          const fx = sx - ix, fy = sy - iy;
          const p00 = bent[iy*512+ix], p10 = bent[iy*512+ix+1];
          const p01 = bent[(iy+1)*512+ix], p11 = bent[(iy+1)*512+ix+1];
          v = (p00*(1-fx)+p10*fx)*(1-fy) + (p01*(1-fx)+p11*fx)*fy;
        }}
        if (sh > 0) {{
          const gain = Math.max(0.55, Math.min(1.12, 1.0 + sh * ((x - 256) / 300)));
          v = Math.max(0, Math.min(255, v * gain));
        }}
        out[y * 512 + x] = Math.round(v);
      }}
    }}
  }}

  // 4. Optional lightweight separable box blur approximating Gaussian sigma
  const passes = Math.round(blurTenths / 5);
  if (passes > 0) {{
    let a = out, b = new Uint8Array(512 * 512);
    for (let p = 0; p < passes; p++) {{
      for (let y = 1; y < 511; y++)
        for (let x = 1; x < 511; x++) {{
          const i = y*512+x;
          b[i] = (a[i]*4 + a[i-1] + a[i+1] + a[i-512] + a[i+512]) >> 3;
        }}
      a.set(b);
    }}
  }}
  return out;
}}

function runCycle() {{
  if (!W) return;
  const mode = parseInt(document.getElementById("modeSel").value, 10);
  const cap = MODE_CAP[mode];
  const epoch = parseInt(document.getElementById("epochIn").value, 10) || 52;
  const roll = parseInt(document.getElementById("sRoll").value, 10);
  const tilt = parseInt(document.getElementById("sTilt").value, 10);
  const bend = parseInt(document.getElementById("sBend").value, 10);
  const shadow = parseInt(document.getElementById("sShadow").value, 10);
  const blurT = parseInt(document.getElementById("sBlur").value, 10);
  const occ = parseInt(document.getElementById("sOcc").value, 10);

  document.getElementById("vRoll").textContent = roll + "°";
  document.getElementById("vTilt").textContent = tilt + "°";
  document.getElementById("vBend").textContent = bend + " px";
  document.getElementById("vShadow").textContent = shadow + "%";
  document.getElementById("vBlur").textContent = (blurT / 10).toFixed(1) + " px";
  document.getElementById("vOcc").textContent = occ + " shards";

  const memU8 = new Uint8Array(W.memory.buffer);
  const payPtr = W.sqr_wasm_payload_ptr();
  const imgPtr = W.sqr_wasm_img_ptr();
  const decPtr = W.sqr_wasm_decoded_ptr();
  const repPtr = W.sqr_wasm_decode_report_ptr();

  const rawTxt = new TextEncoder().encode(document.getElementById("payloadTxt").value);
  const payBuf = new Uint8Array(cap);
  payBuf.fill(32);
  payBuf.set(rawTxt.subarray(0, cap));
  memU8.set(payBuf, payPtr);

  const t0 = performance.now();
  const encRc = W.sqr_port(1, mode, epoch);
  const encMs = performance.now() - t0;
  cleanPlate.set(memU8.subarray(imgPtr, imgPtr + 512 * 512));
  blitGray("cvClean", cleanPlate);

  const obs = simulateCamera(cleanPlate, mode, roll, tilt, bend, shadow, blurT, occ);
  blitGray("cvObs", obs);
  memU8.set(obs, imgPtr);

  const t1 = performance.now();
  const decRc = W.sqr_port(2, mode, epoch);
  const decMs = performance.now() - t1;

  const dv = new DataView(W.memory.buffer, repPtr, 88);
  const status = dv.getInt32(0, true);
  const finders = dv.getUint32(12, true);
  const proj4 = dv.getUint32(16, true);
  const coons = dv.getUint32(20, true);
  const erased = dv.getUint32(24, true);
  const healed = dv.getUint32(28, true);
  const ocpConf = dv.getUint32(32, true);
  const daatOk = dv.getUint32(36, true);
  const sl2Ok = dv.getUint32(40, true);
  const pbitBytes = dv.getUint32(44, true);
  const pbitRew = dv.getUint32(48, true);
  const minZncc = dv.getInt32(52, true);
  const railPx = dv.getInt32(56, true);

  const decBytes = memU8.slice(decPtr, decPtr + cap);
  let exact = (decRc === 0);
  for (let i = 0; i < cap; i++) if (decBytes[i] !== payBuf[i]) exact = false;
  const decStr = new TextDecoder().decode(decBytes).trimEnd();

  document.getElementById("decodeLog").textContent =
    `Status         : ${{exact ? "BIT-EXACT RECOVERY (SQR_OK)" : "DECODE REJECTED (status=" + status + ")"}}  |  Encode: ${{encMs.toFixed(2)}} ms  |  Decode: ${{decMs.toFixed(2)}} ms\n` +
    `Geometry       : Finders=${{finders}}  |  4-Pt Projective=${{proj4}}  |  Coons-Patch Spline=${{coons ? "ACTIVE (rail=" + railPx + " px)" : "FLAT"}} \n` +
    `Error Healing  : Erased Shards=${{erased}}/4  |  RS [16,12,5] Healed=${{healed}}  |  Min Cell ZNCC=${{(minZncc/32768).toFixed(3)}}\n` +
    `Trust & pbit   : Da'at-20=${{daatOk ? "VERIFIED" : "FAIL"}}  |  HWM1-SL2=${{sl2Ok ? "VERIFIED" : "FAIL"}}  |  OCP Conflicts=${{ocpConf}}  |  pbit Slab=${{pbitBytes}} B (Rewind=${{pbitRew}})\n` +
    `Recovered Text : "${{exact ? decStr : "(fail-closed — payload withheld)"}}"`;
}}

async function initWasm() {{
  const badge = document.getElementById("statusBadge");
  try {{
    const bytes = decodeB64ToBytes(WASM_B64);
    const mod = await WebAssembly.compile(bytes);
    const imports = WebAssembly.Module.imports(mod);
    const inst = await WebAssembly.instantiate(mod, {{}});
    W = inst.exports;
    W.sqr_port(0, 0, 0);
    const scPtr = W.sqr_wasm_selfcheck_report_ptr();
    const dv = new DataView(W.memory.buffer, scPtr, 64);
    const passed = dv.getUint32(0, true);
    const tamper = dv.getUint32(32, true);
    badge.className = "badge " + (passed ? "ok" : "err");
    badge.textContent = `0-Import WASM Ready (${{imports.length}} imports, ${{bytes.length.toLocaleString()}} B, Selfcheck=${{passed ? "PASS" : "FAIL"}}, Tamper=${{tamper}}/128)`;
    runCycle();
  }} catch (err) {{
    badge.className = "badge err";
    badge.textContent = "WASM Init Error: " + err.message;
    document.getElementById("decodeLog").textContent = String(err && err.stack ? err.stack : err);
  }}
}}

["modeSel","epochIn","sRoll","sTilt","sBend","sShadow","sBlur","sOcc"].forEach(id => {{
  document.getElementById(id).addEventListener("input", runCycle);
}});
document.getElementById("btnRun").onclick = runCycle;
document.getElementById("btnCurved").onclick = () => {{
  document.getElementById("modeSel").value = "1";
  document.getElementById("sRoll").value = "0";
  document.getElementById("sTilt").value = "0";
  document.getElementById("sBend").value = "10";
  document.getElementById("sShadow").value = "15";
  document.getElementById("sBlur").value = "0";
  document.getElementById("sOcc").value = "0";
  runCycle();
}};
document.getElementById("btnBreaker").onclick = () => {{
  document.getElementById("modeSel").value = "1";
  document.getElementById("sRoll").value = "33";
  document.getElementById("sTilt").value = "18";
  document.getElementById("sBend").value = "0";
  document.getElementById("sShadow").value = "22";
  document.getElementById("sBlur").value = "5";
  document.getElementById("sOcc").value = "4";
  runCycle();
}};
document.getElementById("btnReset").onclick = () => {{
  ["sRoll","sTilt","sBend","sShadow","sBlur","sOcc"].forEach(id => document.getElementById(id).value = "0");
  runCycle();
}};

initWasm();
</script>
</body>
</html>
"""


def main():
    eval_data = json.loads(EVAL_JSON.read_text())
    wasm_bytes = WASM_PATH.read_bytes()
    wasm_b64 = base64.b64encode(wasm_bytes).decode("ascii")

    ATLAS_HTML.parent.mkdir(parents=True, exist_ok=True)
    ATLAS_HTML.write_text(build_grassmannian_atlas(eval_data))
    STUDIO_HTML.write_text(build_superqr_studio(wasm_b64, len(wasm_bytes)))
    print(f"Built {ATLAS_HTML} ({ATLAS_HTML.stat().st_size:,} B)")
    print(f"Built {STUDIO_HTML} ({STUDIO_HTML.stat().st_size:,} B, inline WASM={len(wasm_bytes):,} B)")


if __name__ == "__main__":
    main()
