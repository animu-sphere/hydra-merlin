# Hydra test fixtures

## Dome lighting

The `dome-rgb-half.exr` and `dome-rgba-float.exr` fixtures are synthetic 16×8
panoramas. The upper-left quadrant uses red radiance of 4 and the remaining
pixels have blue radiance of 2. Green is 0.5 throughout. The other color
channel is negative, and the float fixture has zero alpha.
`dome-rgbe-reference.hdr` encodes the same RGB after clamping negatives to zero.
The asymmetric pattern detects flips and the values above one detect clipping.

## Gaussian

`leica-sofort-top8192.usdc` is a flattened OpenUSD crate containing one
standard `ParticleField3DGaussianSplat` with 8,192 particles and degree-3
spherical-harmonic appearance. It is the repository-owned integration corpus
for Gaussian schema ingestion, usdview/Hydra rendering, reference-image, and
performance evidence.

The asset was created by the project maintainer and is dedicated to the public
domain under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
Its SHA-256 digest is
`0c08344de31d159c82a2011ef3716c86cb93932c36ef70e44c7a2cbc54661ca4`.

`leica-sofort-top8192-reference.png` is the 597×540 Tier 0 usdview capture
generated from that stage with hdMerlin's v0.14.1 CPU-sorted Vulkan reference
path. Its SHA-256 digest is
`af70da6de81fb9f8fc8fba09fd6e3a0680be0b51b736f6766d43a33bc0a227f6`.
The host smoke compares later captures against it with a small
cross-driver tolerance rather than treating PNG byte identity as the rendering
contract.

`leica-sofort-top8192-reference-vulkan-float.png` is the 597×540 Tier 0
CPU-sorted Vulkan capture from 2026-10-04, with RGBA32F accumulation, one final
RGBA8 conversion and pixel-center ellipse evaluation. It was captured on an
RTX A5000 with driver 597.16, Vulkan SDK 1.4.350.0 and OpenUSD 26.08; HgiVulkan
color copy produced the same PNG bytes. Its SHA-256 digest is
`dec8deec02136c53ab0e89624bb31ba89cd6ce234bd1263c204a953731f8eb73`.
It is the Vulkan float-composite host baseline. The earlier reference remains
available for the legacy UNorm path and Metal; host tolerances are unchanged.

## Subdivision

`subdivision-cages.usda` is a self-contained stage for Storm and CPU
OpenSubdiv comparisons. All Mesh prims are under `/Subdivision`.

| Mesh | Comparison |
| --- | --- |
| `DefaultCage` | Closed quad cage with an unauthored scheme. The UsdGeomMesh schema resolves it to `catmullClark`. |
| `SharpCage` | The same cage with explicit `catmullClark`, a semi-sharp crease and a fully sharp corner. |
| `PolygonCage` | The same cage with `subdivisionScheme = "none"` as a polygon regression control. |
| `OpenEdgeAndCorner`, `OpenEdgeOnly` | Identical three-quad strips with different boundary rules. Indexed `primvars:st` splits the first shared edge and stays continuous across the second. |

Compare cage geometry in object space to account for the display translations.
For subdivision updates, edit `points`, topology and sharpness independently
in a session layer. Use the host complexity control to exercise level changes
with the authored topology held fixed. Compare refined positions and UVs at
matching uniform levels against OpenSubdiv. Use Storm for boundary, crease,
corner and seam behavior in usdview. Inspect `primvars:st` directly or bind a
UV-debug material in a session layer to visualize the seam.

With `MERLIN_ENABLE_OPENSUBDIV=ON`, the `merlin-hydra2-usdview-subdivision`
test references this stage and exercises complexity changes, static frames
and live cage updates. It also isolates `OpenEdgeAndCorner` at Medium and
captures shading normals, tangents and bitangents. With a checker material
bound, it joins the first UV seam by editing only the `st` indices and checks
that the image changes while the pixel coverage counters stay the same.
For cross-backend capture instructions, see the
[build guide](../../../../docs/guides/build-and-install.md#cpu-subdivision).
The [CPU design](../../../../docs/design/subdivision-refinement.md)
defines the rendering contract and the
[UsdGeomMesh schema](https://openusd.org/release/api/class_usd_geom_mesh.html)
defines the authored attributes.
