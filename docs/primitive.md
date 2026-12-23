# hologlyph mark primitive

the hologlyph mark is two orthogonal projection planes framed by four ring apertures. every edge is a circle or an arc of an axis-aligned ellipse.

## construction

coordinates in this section run with y upward from the centre.

- a 2-plane `p` in `r^4` meets the image plane `e` at principal angles `θ1 = π/8` and `θ2 = 3π/8`; with principal vectors `v_i = cos θ_i e_i + sin θ_i e_(i+2)`, the unit circle of `p` projects onto `e` as the ellipse `(cos θ1 cos φ, cos θ2 sin φ)`
- the orthogonal complement `p⊥` is spanned by `w_i = -sin θ_i e_i + cos θ_i e_(i+2)`, so its unit circle projects as `(sin θ1 cos ψ, sin θ2 sin ψ)`
- since `θ2 = π/2 - θ1`, the two projections are the same ellipse turned a quarter turn, with aspect `cot(π/8) = 1 + √2`
- at scale `156` the horizontal projection has semi-axes `144.125` and `59.699`, the vertical one `59.699` and `144.125`, and the two cross at `(±55.154, ±55.154)`
- each projection is a band `32` wide, the region between its ellipse with both semi-axes moved out by `16` and in by `16`
- at the four crossings the bands alternate: the horizontal band passes over at the upper right and lower left, the vertical band at the upper left and lower right
- the lower band stops on the upper band's ellipse with both semi-axes moved by `16 + 32.371` outside and `16 + 39.679` inside; these offsets keep the gap to the upper band's edge at least `32` along the whole cut
- the four apertures are rings of outer radius `52.5` and inner radius `20.5` centred on `(±136, ±136)`, so ring and band share the width `32` and the apertures clear both bands by `32.217`
- the centres `256 ± 136` land on pixel centres of the 32 px rendering, so each aperture opens a whole pixel there

## readings

- `uqr_spin_frame_q15` in `swarmchamber/omniglyph_ultraqr_core.c` builds an orthonormal 2-frame `(u, v)` in `r^4` from two unit quaternions, and `uqr_init` projects a 4-harmonic curve onto the plane of that frame to draw each template, so every glyph is a projection onto a point of `gr(2, 4)`, whose dimension `grassmannDim 2 4 = 4` is fixed in `proofs/lean/omniglyph_nd.lean`
- the apertures stand for the ring finders of the `512 x 512` plate at `(42, 42)`, `(470, 42)` and `(42, 470)` with radii `27`, `18`, `11`; the plate's south-east finder at `(470, 470)`, radii `25`, `17`, `7`, breaks the quarter-turn symmetry to fix orientation
- the mark keeps four equal apertures, so a quarter turn maps it to itself as it exchanges `p` and `p⊥`

## frame

- viewbox `0 0 512 512`, one `<path id="mark">` with `fill-rule="evenodd"`, fill `#000000` in `assets/mark.svg` and `#ffffff` in `assets/mark-dark.svg`
- ink box `377 x 377`, centred on `(256, 256)`
- twelve closed subpaths in lowercase relative commands: four band pieces, each bounded by four elliptic arcs, and four rings, each an outer circle with its hole wound in reverse

## checks

- resvg renders the mark at 512, 64 and 32 px on `#ffffff` and `#000000`
- evenodd and nonzero renders match pixel for pixel
- every gap holds open at 32 px along its midline: the interlace cuts, the aperture holes and the clearance around each aperture read `255` on white and `0` on black
- the dark file differs from the light file in its fill value alone
