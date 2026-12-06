# Delivery history (pre-release roadmap detail)

This is the granular delivery log for work completed toward hdMerlin foundation
releases. It
is **historical evidence**, not a description of current behavior (see
[design](../design/)) or planned work (see [roadmap](../roadmap/)). Once a
version ships, its stable summary belongs in the
[changelog](../../CHANGELOG.md).

Legend: ✅ done

---

## Standard Surface texture graphs and Look assignments — 2026-12-07

MaterialX 1.39.6 generated the original Greysphere Calibration on its own
and when selected from the Wood and Brass Look documents via XInclude. The
original Wood and Brass materials reached the unsupported `specular` input.
Probe copies with specular weight and anisotropy omitted then reported the
authored `coat` input as unsupported.
Explicit selection generated `M_Chessboard` and `M_Bishop_B` with distinct
image bindings after pruning the inputs of their disabled subsurface lobes.
`M_King_W` reported its active subsurface lobe as unsupported.

All 72 Core + Metal Release tests passed on Apple M3 with macOS 15.7.9,
Xcode 16.4, and Slang 2026.8. The calibration and reduced Wood graphs matched
SPIR-V and Metal reflection, including the composed Metal Forward and opaque
capture bindings. Slang also compiled Vulkan Forward SPIR-V for both fixtures,
the original calibration material, and the two selected Chess Set materials.
The three original materials also compiled to Metal Forward and opaque
capture with matching material bindings between the passes.
The native Metal images matched handwritten Forward within 2/255 per channel,
with exact depth and picking IDs. Changing the calibration sampler or Wood
tiling reused the pipeline and library. Restoring the inputs reproduced the
original image exactly.

The two fixture generations took 39.8 and 40.6 ms in the native harness.
Standalone Slang targets took 0.29–0.31 s and Metal Forward and opaque capture
took 0.63–0.71 s in the parallel CTest run. Metal 64 × 64 frames with color,
depth and picking readback took 1.15 and 1.24 ms on first use, including scene
work. The medians over nine warm frames were 0.47 and 0.36 ms, with GPU times
of 0.062 and 0.060 ms. Native Vulkan execution requires a Vulkan 1.4 loader.
The loader on this host reports 1.3.236.

OpenUSD 26.08 collapsed the original Wood, Brass and Chess Set `geom`-only
Looks to a direct binding. Temporary copies with explicit collection bindings
resolved the expected materials per mesh and left the unassigned probe mesh
unbound. All nine selected Hydra tests passed. The installed USD Open Chess
Set on Metal matched all 87 handwritten and 92 generated capture pairs
exactly between Tier 0 and HgiMetal GPU copy.
[Forward validation](../guides/forward-validation.md#standard-surface-texture-graphs-and-look-bindings)

## BoomBox in generated Forward — 2026-12-07

The original MaterialX BoomBox and glTF Default documents generate Slang with
the pinned MaterialX 1.39.6 library. The Default material preserves its
authored `occlusion=0`. The reduced BoomBox fixture checks named outputs,
texture filename prefixes, and the generated result and binding layouts.
The 33 selected Debug tests passed, including the native Vulkan generated
materials suite. Slang 2026.8 compiled the Hydra profiles for Metal Forward
and opaque capture, with matching reflected layouts per profile.

On Windows with an RTX A5000 (driver 597.16), OpenUSD 26.08 and
usdGltfFileFormat 0.18.0, `BoomBox.gltf` used generated Forward for its
single draw. The 401 × 301 Tier 0 and HgiVulkan GPU-copy RGBA captures matched
exactly, with 39,595 covered pixels in each mode. The next tagged frame
created no pipelines or shader modules on either path. The installed fixture
checked direct and indirect occlusion behavior, sRGB emissive decoding, and
Preview fallback and recovery after removing normal and emissive images.
All 13 selected Hydra, lighting, and install tests passed.

At `c9b37df` on Apple M3 with macOS 15.7.9 and Xcode 16.4, all 64 Core +
Metal Release CTests and all nine selected Hydra, lighting, and install tests
passed without skips. With OpenUSD 26.08, the installed glTF PBR fixture
passed in Tier 0 and HgiMetal GPU copy, and all 20 RGBA captures matched
exactly across the two paths. The fixture covered factor and texture edits,
occlusion, emissive color decoding, and fallback and recovery. The host runs
used Metal API validation.

The original `BoomBox.gltf` ran with usdGltfFileFormat 0.18.0 built against
that OpenUSD runtime. Its four 2048 × 2048 maps exhausted the default 64 MiB
Metal scene heap. With `MERLIN_METAL_HEAP_MIB=256`, both presentation paths
used generated Forward for the single draw with zero fallbacks and produced
identical 401 × 301 RGBA captures with 39,595 covered pixels. Repeated tagged
frames created no pipelines or shader modules.
[Forward validation](../guides/forward-validation.md#gltf-pbr-host-gate)

## Textured glTF PBR in Vulkan Hydra — 2026-12-07

The textured-profile changes based on `c5c3dc5` ran in Release on Windows with
an RTX A5000 (driver 597.16), Vulkan SDK 1.4.350, Slang 2026.8, MaterialX
1.39.6, OpenUSD 26.08, and usdGltfFileFormat 0.18.0. The installed-plugin
fixture used generated Forward for the factor and texture edits, used
Preview with a missing normal image, and reproduced the original image after
restoration. Edits and recovery created no pipelines or shader modules.
All 11 selected Hydra, renderer, and install tests and all 27 MaterialX
tests passed. The textured profile also compiled to Metal Forward and opaque
capture with matching material binding layouts.

`Avocado.gltf` from the Khronos sample corpus used generated Forward for its
single draw. The 401 × 301 Tier 0 and HgiVulkan GPU-copy captures matched
exactly in RGBA, with 28,372 covered pixels in each mode. The first tagged
frame took 20.67 ms on Tier 0 and 24.89 ms on HgiVulkan in the backend. The
next frame took 0.90 and 0.79 ms, respectively, with no pipeline or shader
module creation. Each mode ran once. See the
[glTF PBR host gate](../guides/forward-validation.md#gltf-pbr-host-gate).

## v0.18.4 Metal MaterialX verification — 2026-12-06

At `af9d0af`, Core + Metal Release passed all 60 CTests on Apple M3 with
macOS 15.7.9, Xcode 16.4, Slang 2026.8, and MaterialX 1.39.6. The suite
covered graph generation, SPIR-V and Metal reflection, all four generated
native Forward image fixtures, and the installed CMake consumer and Metal
runtime.

The OpenUSD 26.08 Release build passed all 12 selected Hydra and install-tree
CTests. With the installed plugin at 801 × 601, Tier 0 and HgiMetal GPU copy
matched exactly in all 87 handwritten and 92 generated Open Chess Set image
pairs. Both modes ran 25 of 49 draws with generated Forward in the opt-in
configuration. A base-weight edit reused the pipeline, and unsupported coat
and a missing base-color image each switched the board to handwritten Forward.
Restoring the inputs recovered the original generated image. The Hydra
build emitted compiler and linker warnings. See the
[Open Chess Set gate](../guides/forward-validation.md#open-chess-set).

The Vulkan runs at `9a495ad` cover the same source and build configuration
files. [Vulkan validation and host timing](#generated-forward-timing-in-two-additional-vulkan-host-scenes--2026-12-06)

## Generated Forward timing in two additional Vulkan host scenes — 2026-12-06

Release builds at `9a495ad` ran on Windows with a Ryzen 9 7950X, an NVIDIA
RTX A5000 (driver 597.16), Vulkan SDK 1.4.350, Slang 2026.8, MaterialX 1.39.6,
and OpenUSD 26.08. usdview loaded the installed plugin with Vulkan validation
enabled and compared handwritten Forward with the packaged generated profile.

For each scene, both modes shared a USD overlay that bound the Open Chess Set
board's four-map MaterialX to each UV-bearing mesh under `shader_ball` in
Standard Shader Ball and `Kitchen_1/Geom/Cabinets` in Kitchen_set. Both modes
used the authored shader ball camera or the
[Kitchen_set sink recipe](../../adapters/merlin-hydra2/tests/fixtures/kitchen-interior-views.json).
Generated Forward executed 4 of 12 and 65 of 1,788 draws, respectively.

Each cell summarizes three fresh usdview processes per mode and presentation
path. The first renderer frame was 601 × 466. Warm results are the median of
the three per-process medians, each measured over 40 static frames at 597 × 540
after eight warmup frames. Driver cache state, clocks, and power were unpinned.
Times are backend wall time / GPU execution time in milliseconds.

| Scene | Presentation | First handwritten | First generated | Warm handwritten | Warm generated |
| --- | --- | ---: | ---: | ---: | ---: |
| Standard Shader Ball | Tier 0 | 59.60 / 0.57 | 59.12 / 0.57 | 2.15 / 0.67 | 2.20 / 0.66 |
| Standard Shader Ball | HgiVulkan GPU copy | 59.31 / 3.85 | 60.12 / 3.10 | 1.32 / 0.50 | 1.40 / 0.50 |
| Kitchen_set | Tier 0 | 138.33 / 0.54 | 127.96 / 0.53 | 11.21 / 0.59 | 10.73 / 0.58 |
| Kitchen_set | HgiVulkan GPU copy | 135.49 / 7.71 | 135.22 / 8.17 | 12.89 / 0.45 | 12.67 / 0.44 |

Every generated run added one first-frame shader module miss and had the same
pipeline creation count as its handwritten counterpart. All 960 warm frames
had zero upload bytes, pipeline creations, or shader module misses. In
Kitchen_set, warm command recording took 8.9–11.4 ms across the four
configurations. For first use, the main-thread `HdRenderIndex::SyncAll` trace
medians were 129–135 ms in Shader Ball and 222–227 ms in Kitchen_set across
both modes. Shader Ball first-frame backend times ranged from 56 to 363 ms
across individual runs.

Prioritize profiling first-use scene and resource work. In Kitchen_set, the
first-frame GPU Scene update went from 45–49 ms handwritten to 60–62 ms
generated, while command recording went from 59–63 ms to 40–46 ms. The GPU
Scene update scope includes generated pipeline preflight and resource
synchronization. Measure those costs independently before estimating gains
from asynchronous compilation, a persistent pipeline cache, or changed
resource residency. The shared material exercises reuse of one generated
module. MaterialX generation and Slang compilation ran at build time for these
packaged artifacts.

Shader Ball generated captures differed from handwritten by at most two 8-bit
RGB levels over 12–13 pixels per pair. Kitchen_set varied by up to 119 levels in
repeat captures with the same material mode and presentation path. Across
pixels that remained stable in all repeats within each material mode, the
generated and handwritten Kitchen_set captures differed by at most one level.
The Kitchen_set runs provide timing evidence, with image regression coverage
supplied by the [Open Chess Set gate](../guides/forward-validation.md#open-chess-set).

The rebuilt Vulkan configurations passed all 27 MaterialX-labeled tests, six
native Forward output and installed-package tests, and nine Hydra, presentation,
and install-tree tests. The generated Open Chess Set run matched all 92 Tier 0
and HgiVulkan image pairs exactly. Metal-target compilation and reflection ran
in the MaterialX group. Native Metal execution requires an Apple host.

## Generated Standard Surface in Vulkan Hydra — 2026-12-06

The Vulkan Hydra changes on `20e8ccf` ran in Release on Windows with an
NVIDIA RTX A5000 (driver 597.16), Vulkan SDK 1.4.350, Slang 2026.8, and
OpenUSD 26.08. The installed usdview plugin loaded the Standard Surface
SPIR-V generated with the MaterialX 1.39.6 compiler.

At 801 × 601, 25 of 49 Open Chess Set draws used generated Forward. All 92
generated image pairs matched exactly between Tier 0 and HgiVulkan GPU copy.
Each generated baseline differed from its handwritten run at one pixel, by
at most two 8-bit channel levels. A base-weight edit reused the pipeline.
Unsupported coat and a missing base color image each selected handwritten
Forward for the board and logged a reason. Restoring the inputs recovered
the generated draw and its original image.

| Presentation | First generated frame backend / GPU | Warm median backend / GPU |
| --- | --- | --- |
| Tier 0 | 774.8 ms / 1.12 ms | 4.35 ms / 1.43 ms |
| HgiVulkan GPU copy | 484.2 ms / 33.93 ms | 3.27 ms / 1.21 ms |

Each warm median covers 18 frames. The first frames recorded seven pipeline
creations and three shader module cache misses across the scene. GPU Scene
updates took 347–363 ms in those frames. Warm frames, the weight edit, and
restoration reused the pipelines and shader modules. See the
[validation procedure](../guides/forward-validation.md#open-chess-set).

## Generated Standard Surface in Metal Hydra — 2026-12-06

The local changes on `3234bd4` ran in Release on Apple M3, macOS 15.7.9,
Xcode 16.4, Slang 2026.8, and OpenUSD 26.08. The installed usdview plugin
loaded generated libraries built with the pinned MaterialX 1.39.6 compiler.
Open Chess Set renders at 801 × 601 used generated Forward for 25 of 49
draws, including the authored board. All 92 image pairs matched exactly
between Tier 0 and HgiMetal GPU copy. The board also matched its
handwritten reference exactly. A base-weight edit kept the generated
pipeline. An unsupported coat input and a missing base color image both
selected handwritten Forward with a diagnostic. Restoring the inputs
restored the generated draw and image.

| Presentation | First generated frame backend / GPU | Warm median backend / GPU |
| --- | --- | --- |
| Tier 0 | 158.3 ms / 13.0 ms | 21.2 ms / 18.5 ms |
| HgiMetal GPU copy | 216.2 ms / 17.9 ms | 20.0 ms / 17.8 ms |

Each warm median covers 18 frames. The first frame in each run recorded two
pipeline creations and two library cache misses. Warm frames and recovery
reused both pipelines. The backend totals include scene work and frame
completion. See the [validation procedure](../guides/forward-validation.md#open-chess-set).

## Forward transparency and Metal scene switching — 2026-11-30

On Windows with an RTX A5000, Vulkan SDK 1.4.350, and OpenUSD 26.08,
all 19 focused tests passed for `790d53d`. The four Forward modes exercised
opaque-only refraction capture. The three Gaussian raster paths exercised
source-over ordering, opaque depth rejection, and Gaussian picking.
[Vulkan implementation and validation](https://github.com/animu-sphere/hydra-merlin/pull/192)

On Apple M3 with macOS 15.7.9, Xcode 16.4, and Slang 2026.8, Core + Metal
Release passed 38 of 38 tests on `f773e65` with the Metal scene-switch fix.
Native composition covered CPU-sorted, GPU-sorted, and tiled Gaussians.
The Forward fixture checked opaque-only refraction capture in direct and GPU
Scene draws. The scene-switch test verified texture and sampler rebinding while
an earlier frame was pending, then restored the first scene.

With OpenUSD 26.08 on the same Mac, all 10 focused tests passed, including
Hydra MaterialX opacity translation, installed plugin discovery, native HgiMetal
AOVs, and the usdview Tier 0 and HgiMetal Forward comparisons.

## HgiMetal 8K Gaussian tile scheduling selector — 2026-11-29

A Release prototype on `6011770` used Apple M3 with 24 GB of unified memory,
macOS 15.7.9, Xcode 16.4, Slang 2026.8, and OpenUSD 26.08. The experimental
selector chose direct child lists at 7680×4320 with an effective capacity of
16,000,000 pairs and supported Metal pipelines. It preserved the requested
Exact or Adaptive bounds. Flat was the default. The 16×16 flat grid has
129,600 tile IDs at this extent and needs three radix passes. The 32×32
coarse grid has 32,400 bin IDs and needs two. The passes dispatch work over
the allocated pair budget, so the evaluation held that budget constant
between policies in each run.

usdview used HgiMetal GPU copy. All four policy and bounds combinations ran
in the same process and replayed the same framed free camera. Over each block
of four samples, every policy occupied each position and preceded each other
policy once within a sample. Each policy warmed eight frames and measured
200 samples in each of the static and moving phases. The motion phase swept
30 degrees of yaw and 10 degrees of pitch. Timing used GPU execution
timestamps with validation disabled and unpinned clocks and power. Viewport
captures ran outside the timing samples.

GPU p95 / p99 reductions relative to flat with the same bounds. Ranges use
the comparisons from the two runs of each scene.

| Scene | Camera | Exact | Adaptive |
| --- | --- | ---: | ---: |
| Leica | Static | 16.3–17.9% / 12.3–19.3% | 15.3–17.6% / 14.4–19.1% |
| Leica | Motion | 18.2–18.4% / 14.1–17.3% | 17.4–18.3% / 16.3–19.5% |
| 1M grid | Static | 11.0–12.1% / 11.6–12.3% | 10.8–12.9% / 12.3–12.5% |
| 1M grid | Motion | 14.0% / 13.9–14.6% | 13.5–14.2% / 12.9–13.3% |

An additional run used the 65,520-splat Horned Lizard sample with degree-3
spherical harmonics. Across its bounds and camera phases, GPU p95 fell by
13.5–16.7% and p99 by 14.6–17.0%. All five 8K timing runs retained tiled
raster for every sample and matched viewport RGBA8 at all 15 sampled poses.

In the first moving Exact run on the 1M grid, binning p95 fell from 76.89
to 43.10 ms, raster p95 rose from 62.62 to 67.61 ms, and total GPU p95 fell
from 181.40 to 155.94 ms. Leica requested up to 161,397 flat pairs and the
grid up to 5,725,592 in their first moving Exact runs, spanning about 1%
to 36% of the common budget.

Runs with missing usdview redraws were discarded. The runner verifies that
each measured draw writes exactly one matching frame record and retries
unrecorded draws at the same pose. The two original timing runs were checked
against the full policy order and camera revisions.

The dispatch controls selected flat at 4K even with 16,000,000 pairs, and at
8K with Leica's 262,144-pair budget and the grid's default 8,001,536-pair
budget. A request of 15,999,999 pairs rounded up to 16,000,000 and selected
direct at 8K. All four controls retained byte-identical viewport RGBA8.

With Metal API validation, three separate 256-pair HgiMetal runs forced
coarse-pair, logical child-list, and padded-span overflow in the direct
path. Every overflow frame drew the full visible count from the sorted GPU
stream. At three poses per case, both bounds modes matched the GPU sorted
stream RGBA8 byte for byte. Timed and overflow samples had zero renderer
image readbacks and zero bridge downloads.

With Metal API and shader validation, the native tests matched color,
depth, `primId`, and `instanceId` on all three overflow conditions and on
the 17-pose sparse camera sequence. All eight focused CTest cases passed,
including HgiMetal AOVs, Hydra settings, Metal Gaussian image, compute,
residency, shader compilation and ABI, and the Metal shader artifact key.

The reproduction patch, capture scripts, raw phase reports and images are
local under `build/v018-hgimetal-selector/`. Apply `prototype-selector.patch`
to `6011770` and build Release with Metal, Hydra, and the HgiMetal bridge
against OpenUSD 26.08. With `MERLIN_PXR_ROOT` and `MERLIN_PYTHON` set,
`run-suite.sh` accepts `controls`, `timing`, `holdout`, and `native`. It uses
the install-tree benchmark runner and scene fixtures from the previous
[HgiMetal validation](#hgimetal-direct-gaussian-child-list-validation--2026-11-29).

The integrated Hydra setting passed the install-tree selector check on Apple
M3. Leica selected direct at 8K when 15,999,999 pairs rounded up to 16,000,000
and stayed flat at 4K with 16,000,000 pairs or 8K with 262,144 pairs. The 1M
grid stayed flat at its default 8K budget, and the Horned Lizard sample
selected direct at 8K with 16,000,000 pairs. Default and opt-in viewport
RGBA8 matched at three poses per capture in each bounds mode. Metal API and
shader validation also confirmed all three direct overflow reasons, the
preserved sorted draw, and flat scratch reuse after a direct allocation
exceeded the budget. The install-tree runner accepts
`MERLIN_GAUSSIAN_EXPECT_TILE_SCHEDULE` for the selector check.
[Host verification runner](../../tests/run_gaussian_host_benchmark.cmake)

## HgiMetal direct Gaussian child-list validation — 2026-11-29

The Release capture used `5951064` with the direct child-list prototype and
benchmark instrumentation on Apple M3 with 24 GB of unified memory, macOS
15.7.9, Xcode 16.4, Slang 2026.8 and OpenUSD 26.08. usdview used HgiMetal GPU
copy. All four policies ran in one process, rotating their order per sample
on the same framed free camera. After eight warmup frames per policy, each
policy measured 40 static frames and 40 frames of a 30-degree yaw sweep
with a 10-degree pitch range. Validation was disabled for timing and GPU
clocks and power were unpinned. The nearest-rank p99 is the maximum of 40
samples. Viewport images were captured at three poses outside the timed
samples.

### Common-budget comparison

GPU execution p95 / p99 in milliseconds. The 8K profiles used 16,000,000
pairs. The 4K, 1440p and 1080p profiles used 8,001,536. Ranges cover two
runs each for Leica and the grid at 8K and 4K. The other profiles ran once.
The Horned Lizard sample retains every twelfth particle, or 65,520 splats,
with its full degree-3 spherical harmonics coefficients.

| Scene | Extent | Camera | Flat Exact | Flat Adaptive | Direct Exact | Direct Adaptive |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Leica | 1920×1080 | Static | 8.47 / 9.27 | 9.07 / 9.49 | 9.15 / 9.69 | 9.33 / 9.45 |
| Leica | 1920×1080 | Motion | 8.39 / 8.47 | 8.27 / 9.16 | 8.46 / 9.41 | 8.31 / 9.12 |
| 1M grid | 1920×1080 | Static | 31.02 / 31.60 | 30.90 / 31.52 | 30.90 / 31.60 | 30.78 / 31.28 |
| 1M grid | 1920×1080 | Motion | 38.08 / 38.59 | 38.19 / 38.38 | 37.38 / 37.56 | 37.31 / 38.03 |
| Leica | 2560×1440 | Static | 12.51 / 12.75 | 12.62 / 13.76 | 12.79 / 13.03 | 12.62 / 12.93 |
| Leica | 2560×1440 | Motion | 13.72 / 14.69 | 13.76 / 13.95 | 13.67 / 14.48 | 14.01 / 14.29 |
| 1M grid | 2560×1440 | Static | 37.62 / 38.79 | 37.35 / 38.32 | 37.31 / 37.81 | 36.93 / 37.64 |
| 1M grid | 2560×1440 | Motion | 42.27 / 42.58 | 41.99 / 42.29 | 41.26 / 41.81 | 41.31 / 41.72 |
| Leica | 3840×2160 | Static | 20.78–21.24 / 22.30–22.44 | 20.60–20.77 / 21.00–22.66 | 20.27–20.91 / 21.02–21.32 | 20.41–20.50 / 20.71–20.89 |
| Leica | 3840×2160 | Motion | 19.36–19.53 / 19.62–20.73 | 18.52–19.45 / 19.00–20.36 | 18.51–20.01 / 18.84–21.11 | 18.32–19.42 / 19.38–20.84 |
| 1M grid | 3840×2160 | Static | 46.74–47.24 / 47.83–49.04 | 46.39–47.31 / 47.55–49.92 | 45.29–45.88 / 48.42–48.81 | 45.21–46.32 / 46.70–46.78 |
| 1M grid | 3840×2160 | Motion | 55.54–55.99 / 57.22–59.46 | 55.54–56.21 / 55.88–57.33 | 54.04–54.05 / 56.04–56.27 | 53.61–54.23 / 53.96–55.46 |
| Leica | 7680×4320 | Static | 87.15–90.38 / 92.83–94.87 | 84.37–88.08 / 87.88–89.87 | 67.73–70.45 / 68.06–76.63 | 74.08–75.38 / 74.87–77.93 |
| Leica | 7680×4320 | Motion | 86.16–90.47 / 89.24–92.15 | 83.09–84.79 / 85.10–92.59 | 67.81–69.62 / 69.37–72.41 | 73.34–74.54 / 76.90–77.44 |
| 1M grid | 7680×4320 | Static | 121.46–122.77 / 123.67–125.35 | 121.43–122.34 / 122.83–124.87 | 107.26–108.25 / 108.13–110.38 | 108.45–111.35 / 108.62–112.33 |
| 1M grid | 7680×4320 | Motion | 144.72–145.84 / 146.13–150.98 | 145.25–145.80 / 147.07–148.30 | 127.02–127.17 / 128.00–128.18 | 126.78–127.12 / 127.87–132.54 |
| Horned Lizard sample | 7680×4320 | Static | 137.63 / 152.01 | 113.82 / 144.47 | 96.39 / 120.15 | 107.53 / 126.56 |
| Horned Lizard sample | 7680×4320 | Motion | 108.85 / 113.76 | 105.29 / 106.37 | 85.98 / 90.38 | 91.92 / 97.27 |

With a common budget of 16,000,000 pairs at 8K, Direct Exact reduced both
tail percentiles against Flat Exact and Flat Adaptive in both runs on
Leica and the 1M grid, and in the single Horned Lizard run. The Horned
Lizard sample peaked at 536,082 flat pairs under that common budget. On
the grid, the first moving run reduced binning p95 from 63.62 ms in Flat
Exact to 37.54 ms in Direct Exact. Raster p95 rose from 43.66 to 51.90 ms
and total GPU p95 fell from 144.72 to 127.17 ms. At 4K, Direct Adaptive
reduced both percentiles on the grid in both runs. The equivalent Leica
comparison regressed moving p99 in both runs. At 1080p and 1440p,
improvements on the grid and regressions on Leica varied by policy and
camera phase.

### 8K pair-budget sensitivity

Leica requested up to 161,352 flat pairs at 8K, about 1% of the original
budget. A common budget of 262,144 kept every measured frame tiled. With
the smaller budget, Direct Exact regressed moving p95 and p99 against Flat
Adaptive in both runs. Direct Adaptive also had a 62.24 ms moving p99
against 56.19 ms for Flat Adaptive in the first run. The second run's
static p99 varied from 126.34 to 216.05 ms across the four policies while
their p95 ranged from 75.20 to 83.92 ms.

The 1M grid's default 8,001,536-pair budget retained the Direct Adaptive
advantage against Flat Adaptive. Across both poses and runs, p95 fell by
6.9–12.3% and p99 by 1.6–26.4%. Direct Exact raised static p99 from
172.49 to 185.24 ms against Flat Exact in the second run.

| Scene | Pair capacity | Camera | Flat Exact | Flat Adaptive | Direct Exact | Direct Adaptive |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Leica | 262,144 | Static | 58.49–83.92 / 59.04–182.86 | 58.82–79.23 / 60.86–126.34 | 60.42–75.20 / 61.41–139.87 | 57.39–81.79 / 59.39–216.05 |
| Leica | 262,144 | Motion | 59.19–72.93 / 60.60–78.95 | 56.09–72.06 / 56.19–77.58 | 58.41–77.47 / 61.44–90.68 | 57.47–70.51 / 62.24–76.61 |
| 1M grid | 8,001,536 | Static | 109.11–135.10 / 109.22–172.49 | 109.25–142.05 / 110.38–209.36 | 100.67–132.25 / 102.84–185.24 | 101.71–124.63 / 108.57–154.03 |
| 1M grid | 8,001,536 | Motion | 157.23–164.18 / 162.36–169.77 | 151.19–169.70 / 163.53–172.99 | 136.16–148.04 / 143.57–151.93 | 140.12–150.21 / 144.30–155.71 |

Keep flat as the default. Any later automatic selection needs evidence
across workloads and budgets, even at a fixed 7680×4320 extent.

### Overflow and reproduction

Every timed frame across the 17 timing runs used tiled raster and HgiMetal
GPU copy with zero renderer image readbacks and zero bridge downloads.
The four policies matched viewport RGBA8 at all 51 sampled poses.

Separate HgiMetal runs with Metal API validation exercised the three
capacity checks. Leica at 512×512 and 256 pairs overflowed the coarse
budget. At 11,264 pairs, the padded-span check rejected all Direct Adaptive
frames and all but one Direct Exact frame, which exceeded the coarse budget
first. The 32×32 fixture with 128 splats generated 128 coarse pairs and 512
logical child pairs, isolating the child-list overflow at 256 pairs.
Another 32×32 fixture generated 200 coarse and 200 logical child pairs.
Those logical counts fit a 256-pair budget, while the padded spans needed
800 index slots and only 768 fit. A 512-pair run confirmed both counts
and selected tiled raster.
Exact and Adaptive produced the same viewport RGBA8 captures as the complete
GPU sorted stream at every sampled overflow pose. The three native overflow
cases and the sparse 17-pose case passed color, depth, `primId` and
`instanceId` comparisons with Metal API and shader validation. Seven
focused CTest cases passed, including HgiMetal AOVs, Hydra settings, and
Metal Gaussian shader, ABI, image, compute and residency tests.

The raw phase reports, viewport captures, build logs and reproduction patch
are local under `build/v018-hgimetal-child-lists/`. Apply
`prototype-hgimetal.patch` to `5951064` and build Release with Hydra and
the HgiMetal bridge against the local OpenUSD 26.08 SDK. The local
`run-host.sh` uses the [install-tree benchmark runner](../guides/benchmarking.md#metal-hgimetal-host-comparison)
to compare the four policies, and the capture provenance records the SDK
configuration, renderer library and scene hashes.

## High-resolution HgiVulkan Gaussian baseline — 2026-11-29

The Windows Release build used `29f0ade` with the Hydra tile pair capacity
and render extent reporting changes, MSVC 19.51, Vulkan SDK 1.4.350.0, and
OpenUSD 26.08 from the capability workflow's lookdev artifact
`sha256:03c5a8edcf9f362bebf9d84afd53f4e8e84b24edfa333ad375b0871a1feae463`.
The RTX A5000 ran driver 597.16. usdview used HgiVulkan GPU copy with
validation disabled and unpinned clocks and power.

Flat Exact and Flat Adaptive alternated on the same framed free camera
and yaw/pitch sequence. Each phase measured 40 frames with a common pair
capacity of 8,001,536 through 4K and 16,000,000 at 8K. GPU execution p95 and
p99 are in milliseconds. With 40 samples, p99 is the maximum.

| Scene | Extent | Static Exact | Static Adaptive | Motion Exact | Motion Adaptive |
| --- | --- | ---: | ---: | ---: | ---: |
| 1M grid | 1920×1080 | 5.87 / 6.05 | 6.03 / 6.18 | 6.69 / 7.78 | 6.79 / 6.85 |
| 1M grid | 2560×1440 | 6.02 / 6.33 | 6.08 / 6.29 | 6.90 / 7.11 | 6.94 / 7.08 |
| 1M grid | 3840×2160 | 6.54 / 6.56 | 6.62 / 7.28 | 8.23 / 8.25 | 8.06 / 8.20 |
| 1M grid | 7680×4320 | 12.60 / 12.76 | 12.68 / 12.74 | 16.35 / 16.61 | 16.51 / 16.59 |
| Leica 8,192 | 7680×4320 | 7.13 / 7.55 | 6.98 / 7.20 | 7.07 / 7.18 | 6.56 / 6.98 |

Every measured frame used tiled raster. At each extent, the three
out-of-band viewport RGBA8 captures matched byte for byte. A separate
512×512 Leica run requested 1,048,575 pairs and reported 1,048,576 after
alignment. With a 256-pair budget, all 12 measured frames used GPU sorted
overflow fallback and the two viewport image pairs still matched. Strict
timing rejected that overflow run and retained the phase counts.

The local captures, regression logs, and reports are in
`build/v018-gaussian-host/`. Use the
[paired host sequence settings](../guides/benchmarking.md#paired-exact-and-adaptive-host-sequences)
with `MERLIN_GAUSSIAN_BENCHMARK_IMAGE_FRAMES=3` to reproduce the timing runs.

## Metal compact Gaussian child lists — 2026-11-29

Two Release prototypes based on `a73e800` ran on Apple M3 with macOS 15.7.9,
Xcode 16.4, and Slang 2026.8. Both group 16×16 raster tiles into 32×32
bins, radix-sort the coarse pairs in stable record order, and write
32-bit indices into the inactive radix buffer. The queued variant emits
compact lists for bins with at least 32 coarse pairs and filters shorter
lists during raster. The direct variant compacts each occupied bin in one
pass into fixed-stride child spans and dispatches raster in screen order.
The direct variant checks that the padded spans fit in the inactive buffer.
Both variants check the logical pair budget before selecting tile raster
and retain the complete sorted draw if either stage overflows.

For each variant, two runs repeat the
[previous two-level evaluation](#metal-two-level-gaussian-tile-evaluation--2026-11-29)
on the same deterministic 1M-particle grid and static and sine-translation
cameras. Each phase warms eight frames and measures forty with the policy
order rotated. All four policies use 8,001,536 pairs through 4K and
16,000,000 at 8K. GPU timestamps exclude image readback, which runs after
each phase at the static and final moving poses. Timing runs disable
validation and use unpinned clocks and power. The reported p99 is the
maximum of forty samples.

### Queued child lists

GPU p95 / p99 in milliseconds, with ranges across the two runs.

| Resolution | Camera | Flat Exact | Flat Adaptive | Queued Exact | Queued Adaptive |
| --- | --- | ---: | ---: | ---: | ---: |
| 1920×1080 | Static | 41.7–42.1 / 42.3–42.5 | 40.3–40.5 / 40.8–43.4 | 44.5–45.1 / 44.7–45.6 | 43.2–43.6 / 44.1–46.7 |
| 1920×1080 | Motion | 41.6–41.7 / 41.8–43.2 | 40.3–40.7 / 40.4–41.3 | 44.5–44.6 / 44.7–45.3 | 43.1–43.3 / 43.4–44.3 |
| 2560×1440 | Static | 48.1–48.3 / 48.4–48.7 | 45.8 / 45.9–46.5 | 48.0 / 48.7–49.6 | 46.0–46.2 / 46.3–46.7 |
| 2560×1440 | Motion | 48.0–48.2 / 48.0–48.6 | 45.6–45.7 / 46.0–46.2 | 47.9–48.2 / 48.0–49.1 | 46.0–46.2 / 46.3–46.4 |
| 3840×2160 | Static | 65.6–66.3 / 66.5–68.4 | 60.7–61.3 / 60.9–63.2 | 63.9–64.9 / 64.7–67.0 | 60.5–61.1 / 61.6–63.8 |
| 3840×2160 | Motion | 65.7–66.5 / 66.8–67.4 | 61.3–61.8 / 61.7–62.9 | 64.1–64.6 / 64.6–66.2 | 60.8–61.9 / 61.5–62.8 |
| 7680×4320 | Static | 194.4–198.4 / 194.6–203.3 | 163.0–168.4 / 165.3–170.4 | 165.0–170.2 / 165.5–171.1 | 141.9–146.5 / 142.1–147.5 |
| 7680×4320 | Motion | 193.8–194.2 / 194.7–195.8 | 162.8–163.0 / 163.1–166.0 | 164.6–165.0 / 165.3 | 141.7–142.0 / 141.9–144.0 |

Queued Adaptive improved 8K GPU p95 and p99 by 13–14% against Flat
Adaptive across both phases and runs. In the first static 8K run, binning
p95 went from 53.6 ms to 25.0 ms, and raster p95 went from 88.1 ms to
93.2 ms. The previous bitmap variant measured 142.3 ms raster p95 on the
same profile. The queued variant regressed at 1080p and did not show
consistent gains over Flat Adaptive at 1440p or 4K.

### Direct child lists

GPU p95 / p99 in milliseconds across the first two runs. Absolute times
shifted in the second run across all four policies, so the percentage
comparisons use the flat path from the same run and camera phase.

| Resolution | Camera | Flat Exact | Flat Adaptive | Direct Exact | Direct Adaptive |
| --- | --- | ---: | ---: | ---: | ---: |
| 1920×1080 | Static | 41.2–90.2 / 41.5–95.8 | 39.9–79.2 / 40.0–93.1 | 39.4–77.2 / 39.5–90.1 | 38.5–80.6 / 39.0–90.4 |
| 1920×1080 | Motion | 41.2–88.1 / 41.4–93.3 | 40.7–81.7 / 42.0–83.5 | 39.4–80.2 / 39.6–80.6 | 38.5–78.1 / 38.7–79.0 |
| 2560×1440 | Static | 48.8–88.1 / 50.0–101.5 | 45.9–87.1 / 47.4–95.7 | 46.0–84.9 / 46.9–89.8 | 43.6–79.0 / 44.8–85.5 |
| 2560×1440 | Motion | 47.7–69.7 / 48.0–71.4 | 45.4–66.7 / 45.6–66.9 | 45.3–65.5 / 46.7–66.6 | 43.1–62.8 / 44.5–63.3 |
| 3840×2160 | Static | 65.0–87.3 / 65.1–88.8 | 60.4–81.2 / 61.0–81.3 | 60.3–79.9 / 60.8–80.0 | 56.4–75.4 / 56.5–77.0 |
| 3840×2160 | Motion | 65.1–81.5 / 65.5–86.4 | 60.4–75.6 / 60.5–83.9 | 59.5–74.6 / 60.5–76.3 | 56.4–70.1 / 57.8–73.9 |
| 7680×4320 | Static | 196.2–269.5 / 197.7–322.1 | 166.0–236.7 / 169.8–270.9 | 157.2–219.1 / 159.5–247.3 | 137.8–177.5 / 139.3–194.0 |
| 7680×4320 | Motion | 200.8–253.2 / 202.3–260.8 | 168.2–208.2 / 169.3–214.3 | 160.1–199.2 / 160.8–209.6 | 140.0–174.2 / 142.3–181.5 |

On the 1M grid, Direct Adaptive reduced p95 by 6.6–7.3% and p99 by
4.4–11.9% at 4K. At 8K, it reduced p95 by 16.3–25.0% and p99 by
15.3–28.4%. In the first static 8K run, binning p95 went from 52.6 ms
to 24.8 ms, and raster p95 was 86.8 ms for Flat Adaptive and 86.6 ms for
Direct Adaptive. At 1440p, Direct Adaptive improved both percentiles in
each run. At 1080p, the second run's static p95 regressed by 1.8%.
A third run measured 40.61 / 40.90 ms for static Flat Adaptive and
38.95 / 39.78 ms for Direct Adaptive. In motion it measured
40.06 / 41.25 ms and 38.55 / 38.75 ms, respectively.

The direct prototype also ran a 65,536-particle anisotropic strip with
mixed opacities and one quarter of the covariance used by the existing
`--adaptive-tile-scale` fixture. It used the same pair budgets and camera
sequence as the 1M grid. GPU p95 / p99 in milliseconds across two 40-sample
runs per resolution follow.

| Resolution | Camera | Flat Exact | Flat Adaptive | Direct Exact | Direct Adaptive |
| --- | --- | ---: | ---: | ---: | ---: |
| 3840×2160 | Static | 23.39–23.62 / 23.81–25.06 | 14.62–15.39 / 15.43–16.95 | 21.04–21.36 / 22.17–22.74 | 14.41–14.92 / 15.83–15.93 |
| 3840×2160 | Motion | 22.59–22.64 / 22.71–22.79 | 14.36–14.42 / 14.36–15.04 | 20.78–20.86 / 20.79–20.95 | 14.07–14.08 / 14.16–14.21 |
| 7680×4320 | Static | 76.92–78.25 / 78.16–79.28 | 44.31–44.50 / 44.71–48.47 | 60.57–60.99 / 61.79–62.61 | 36.67–37.24 / 37.24–38.22 |
| 7680×4320 | Motion | 77.58–78.58 / 79.06–80.85 | 44.33–44.49 / 45.35–46.16 | 60.97–62.38 / 62.19–63.31 | 37.40–37.84 / 39.66–41.84 |

On the strip, Direct Adaptive reduced 8K p95 by 14.6–17.6% and p99 by
9.4–23.2% against Flat Adaptive. At 4K it reduced p95 by 1.4–3.0%.
The second static 4K p99 increased from 15.43 ms to 15.83 ms.

Two 200-sample 4K runs on the strip also gave mixed static p99 results.
GPU p95 / p99 in milliseconds follow.

| Camera | Run | Flat Adaptive | Direct Adaptive |
| --- | ---: | ---: | ---: |
| Static | 1 | 14.53 / 14.80 | 14.24 / 15.01 |
| Motion | 1 | 15.83 / 17.07 | 15.46 / 16.72 |
| Static | 2 | 21.32 / 22.72 | 21.22 / 22.05 |
| Motion | 2 | 21.94 / 23.57 | 21.29 / 22.87 |

Direct Adaptive met the 8K p95 and p99 criteria on both offscreen
workloads. The static strip results leave the 4K p99 criterion open.

### Correctness and reproduction

In timed profiles the separate readbacks matched color, depth, `primId`,
and `instanceId` byte for byte across the four policies. Each prototype
passed Metal Gaussian ABI, image, compute, and residency CTest cases with
Metal API and shader validation. Separate validated runs matched all four
AOVs for the sparse anisotropic fixture's 17 camera poses and the odd
597×541 viewport. The 256-pair cases forced both coarse-pair and child-list
overflow with Exact and Adaptive bounds, and both paths matched the complete
GPU sorted stream. The direct prototype also passed a padded-span overflow
case where coarse and logical child counts each fit the 256-pair budget.

The source patches, per-frame CSVs, summaries, and validation logs are local
in `build/v018-metal-compact-children/`. Apply `prototype-queued.patch` or
`prototype-direct.patch` to `a73e800` and build
`merlin-metal-gaussian-tests`. Run `--compact-tile-scale WIDTH HEIGHT 40`
for timing, and run `--hierarchical-overflow`, `--compact-child-overflow`,
and `--compact-sparse` with Metal API and shader validation. The direct
prototype adds `--compact-span-overflow` and
`--compact-tile-scale-anisotropic WIDTH HEIGHT SAMPLES`. The direct
prototype's shader artifact key test also passed.

## Metal Forward scene refraction — 2026-11-29

Apple M3 ran a Release build of `9a40d8c` on macOS 15.7.9, with Xcode 16.4,
Slang 2026.8 and OpenUSD 26.08. The native Metal gate passed the HDR emissive
backdrop hit and miss checks, the framebuffer Y refraction direction and
the depth and picking checks for both direct draws and GPU Scene. Native
execution enabled Metal API and shader validation.

The installed Open Chess Set fixture passed in usdview with Tier 0 readback
and HgiMetal GPU copy. All 87 image pairs matched pixel for pixel. The board
emission changed 475 pixels through the pawn heads in each path, and removing
the session-layer edits restored the exact authored image. The host gates
enabled Metal API validation. The four CTest cases passed. The local JUnit
report is `build/v018-metal-refraction.xml`. The captures and comparisons
are beside the Hydra adapter in `build/v0168-hydra-metal/`.

## Metal two-level Gaussian tile evaluation — 2026-11-29

A Release prototype on the same Apple M3 grouped each 2×2 block of 16×16
raster tiles into a 32×32 bin. It radix-sorted the coarse pairs in stable
record order and queued occupied bins on the GPU. Light bins shared the
ordered coarse range across their children. Heavy bins used a bounded
workgroup bitmap to filter each batch to the child tile. At 8K the smaller
grid removed one radix pass. The capacity test forced a 256-pair budget,
kept the complete GPU sorted draw, and matched its four AOVs for both Exact
and Adaptive bounds with Metal API and shader validation enabled.

Each profile used the deterministic 1M grid and the same static camera and
sine translation sequence across the four policies. The two runs each warmed
eight frames and sampled forty per policy and phase in rotating submission
order. Every policy used a capacity of 8,001,536 pairs through 4K and
16,000,000 at 8K. Timing used GPU timestamps with validation and image
readback disabled. Separate readbacks matched color, depth, `primId` and
`instanceId` byte for byte across all policies at the static and last moving
camera of every profile. GPU clocks and power were unpinned.

GPU p95 and p99 are in milliseconds, with ranges across the two runs. With
forty samples, p99 is the maximum.

| Resolution | Camera | Flat Exact p95 / p99 | Flat Adaptive p95 / p99 | Two-level Exact p95 / p99 | Two-level Adaptive p95 / p99 |
| --- | --- | ---: | ---: | ---: | ---: |
| 1920×1080 | Static | 42.0–42.4 / 42.4–43.0 | 41.1–41.3 / 41.3 | 54.6–54.7 / 55.0–55.4 | 53.1 / 53.1–54.0 |
| 1920×1080 | Motion | 42.7–42.8 / 43.5–43.8 | 41.4 / 41.8–42.1 | 54.6–54.7 / 55.3–55.7 | 53.0–53.2 / 53.2–53.9 |
| 2560×1440 | Static | 49.1–49.5 / 49.4–52.5 | 47.0–47.2 / 47.4–47.5 | 63.3–65.1 / 63.6–65.5 | 60.0–60.6 / 60.5–63.9 |
| 2560×1440 | Motion | 49.0–49.9 / 49.1–50.6 | 46.7–48.3 / 46.9–49.3 | 63.2–64.9 / 63.8–65.4 | 59.8–61.6 / 62.1 |
| 3840×2160 | Static | 66.9–68.7 / 67.5–70.3 | 61.9–64.3 / 62.1–66.3 | 84.9–87.7 / 87.1–88.2 | 79.4–82.0 / 79.5–82.4 |
| 3840×2160 | Motion | 66.6–66.7 / 66.8–66.9 | 61.8–61.9 / 62.0–62.4 | 84.9–85.0 / 85.2–86.5 | 79.3–79.4 / 79.6 |
| 7680×4320 | Static | 197.0–197.9 / 197.0–203.4 | 165.5–165.7 / 166.1–172.0 | 224.1–224.4 / 224.6–224.9 | 190.1–191.1 / 193.4–193.5 |
| 7680×4320 | Motion | 197.0 / 197.3–198.8 | 165.3–165.5 / 165.6–165.7 | 223.4–224.1 / 224.0–224.6 | 189.6–190.3 / 191.2–195.5 |

The larger bins cut binning time and pair traffic, while traversing their
coarse lists increased raster time. In the static 8K Adaptive comparison,
requested pairs fell from 10,298,032 to 4,452,688. The first run's binning p95
fell from 60.7 ms to 32.2 ms, and raster p95 increased from 88.5 ms to
142.3 ms. This prototype failed the 4K and 8K tail-latency criteria and
showed the same regression at 1080p and 1440p. The source patch and sample
CSVs are local in `build/v018-metal-hierarchical/`. The patch applies to
`9a40d8c`. Build
`merlin-metal-gaussian-tests`, run `--hierarchical-overflow` with Metal
API and shader validation, and use `--hierarchical-tile-scale WIDTH HEIGHT 40`
for each timing profile.

## Vulkan 4K Gaussian ID parity — 2026-11-28

Windows Release builds used MSVC 19.51, Vulkan SDK 1.4.350.0 and an NVIDIA
RTX A5000 with driver 597.16 and Vulkan API 1.4.329. Each build ran the
1M-particle fixture at 3840×2160 with three static and three moving samples
per path, all four AOVs, and zero Vulkan validation messages. The baseline
reproduced three mismatched `instanceId` pixels in the static CPU/GPU
sorted-stream comparison. [Baseline run](https://github.com/animu-sphere/hydra-merlin/actions/runs/46132254685)

In `48de9e3`, CPU and GPU preparation form the inverse conic with one rounded
reciprocal per particle. All six comparisons passed. CPU and GPU sorted-stream
color, depth, `primId` and `instanceId` matched exactly in both views. The
moving flat Exact frame differed from the CPU reference by at most 1/255 in
color. Exact and Adaptive matched all four AOVs in both views. The shared code
also passed the Core preparation test and the Metal image, compute and
residency tests with API and shader validation on Apple M3.
[Corrected run](https://github.com/animu-sphere/hydra-merlin/actions/runs/46132727758) ·
[4K workflow and artifact](../guides/benchmarking.md#gaussian-comparisons)

## Vulkan flat Gaussian tiles at 4K and 8K — 2026-11-28

Windows Release build of `8dad694` with the benchmark capacity override,
MSVC 19.51, Vulkan SDK 1.4.350.0, Vulkan API 1.4.329, and NVIDIA RTX A5000
(driver 597.16). The 1M-particle synthetic grid used all four readback AOVs
and the benchmark's fixed static and camera-motion sequences. Vulkan
validation was enabled for the three-sample diagnostic runs and disabled for
the forty-sample timing runs. GPU clocks and power were unpinned.

- At 3840×2160, the static GPU sorted stream differed from the CPU reference
  at three `instanceId` pixels. The two particles had the same depth at each
  pixel, and the CPU-selected particle was on its ellipse cutoff rim. The
  moving comparison passed, and depth and `primId` matched in both phases.
  The exact sorted-stream ID gate reported failure and retained the full JSON.
- At 7680×4320, flat Exact requested 14,619,152 pairs in the static frame.
  The default capacity was 8,001,536 and the renderer fell back to the GPU
  sorted stream. A 16,000,000-pair budget selected tile raster in both modes.
  Static Adaptive requested 10,298,032 pairs, 29.6% fewer than Exact. With
  the override the three-sample run passed all six image comparisons with
  zero renderer validation messages.

The timing runs used the default 8,001,536-pair capacity through 4K, and the
16,000,000-pair override at 8K. Both modes used the same capacity at each
resolution. Times are milliseconds. With 40 samples, p99 is the maximum.

| Resolution | Camera | GPU Exact p95 / p99 | GPU Adaptive p95 / p99 | Frame Exact p95 / p99 | Frame Adaptive p95 / p99 |
| --- | --- | ---: | ---: | ---: | ---: |
| 1920×1080 | Static | 7.91 / 8.42 | 7.96 / 8.12 | 15.95 / 16.51 | 14.92 / 17.54 |
| 1920×1080 | Motion | 7.82 / 8.11 | 7.87 / 7.91 | 16.24 / 18.04 | 15.89 / 17.48 |
| 2560×1440 | Static | 10.30 / 10.64 | 9.81 / 9.99 | 22.54 / 23.32 | 21.40 / 21.59 |
| 2560×1440 | Motion | 10.30 / 10.90 | 9.37 / 9.66 | 25.72 / 26.24 | 23.82 / 24.58 |
| 3840×2160 | Static | 16.46 / 16.89 | 17.55 / 19.18 | 54.36 / 56.02 | 52.25 / 52.50 |
| 3840×2160 | Motion | 19.07 / 19.62 | 20.46 / 21.17 | 64.38 / 65.45 | 73.76 / 75.36 |
| 7680×4320 | Static | 50.83 / 51.18 | 48.71 / 48.97 | 155.44 / 155.55 | 152.17 / 166.51 |
| 7680×4320 | Motion | 50.36 / 50.64 | 61.83 / 63.51 | 182.33 / 193.49 | 203.06 / 213.06 |

Exact and Adaptive matched all four AOVs in all eight static and final
motion comparisons. The 4K static sorted-stream comparison was the sole
image-gate failure in the timing runs. The lower 8K pair count coincided
with lower static GPU p95/p99 and higher moving GPU p95/p99 in this capture.
The raw captures are local in `build/v018-gaussian-resolution/`. See the
[benchmark guide](../guides/benchmarking.md#gaussian-comparisons) for commands.

## Metal subdivision validation — 2026-11-28

Apple M3 with 24 GiB RAM ran a Release Metal/Hydra build of `ffd091c` on
macOS 15.7.9 with OpenUSD 26.08 and OpenSubdiv 3.6.1. The Core Far comparison
and the installed usdview fixture passed. Tier 0 CPU readback and HgiMetal
GPU copy produced 15 byte-identical PNG pairs, including shading normals,
tangents and bitangents. Joining the first indexed UV seam rebuilt one
plan and changed the checker image while preserving all three coverage
counters. Host runs used Metal API validation, with shader instrumentation
disabled as in the existing host gate.

The [Windows Vulkan GPU run](https://github.com/animu-sphere/hydra-merlin/actions/runs/46038904158)
passed all three subdivision tests on `d5ad945`, which uses the same renderer
source. Its Tier 0 and HgiVulkan captures were byte-identical across all
15 phases. On the Apple M3, Qt reports a 402×302 framebuffer for the
401×301 viewport at device pixel ratio 2. The default screenshot includes
the extra top row. Recapturing with the rectangle cropped from the lower
left aligned the full 401×301 images. Across backends, 14 phases match all
three coverage counters and differ by at most 1/255 per channel. These
include the shading-normal, tangent, bitangent and both checker captures.
The refined-wire phase differs by more than 1/255 at 386 of 120,701 pixels,
with a maximum channel difference of 62/255 and a coverage difference of
50 pixels. Vulkan and Metal use their respective native line rasterization.

An installed native Metal consumer rendered Teapot and the indexed-UV strip
with API and shader validation. It submitted 2,472 and 9,888 Teapot triangles
and 6 and 24 strip triangles for `none` and level 1, matching the counts in
the [Windows Vulkan baseline](#vulkan-subdivision-comparison-baseline--2026-11-27).
Each policy produced distinct shading-normal, tangent and bitangent images.
All four AOV readbacks stayed byte-identical over 24 unchanged frames after
a points-only edit, with zero upload bytes.

The scene measurements used HgiMetal GPU copy, a 513×385 target, a fixed
camera per scene, separate usdview processes and unpinned clocks and power.
Each value comes from one capture per policy. The session-layer control sets
the meshes to `none`, and both policies transition from Low to Medium.
Working set is macOS process RSS before and after that transition. The points
edit moved the first control point of Teapot's `Geometry` or Kitchen_set's
`pCube251`. Warm render-pass time is the median of the last sample in each
of 24 captured phases.

| usdview scene | Initial CPU refinement, ms | Medium transition upload, MB | RSS growth, MiB | Points edit CPU refinement, ms | Points edit upload, bytes | Warm median render-pass time, ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Teapot, `none` → level 1 | 0 → 3.94 | 0 → 2.02 | 0.08 → 10.95 | 0 → 1.93 | 504,288 → 2,017,152 | 0.65 → 0.82 |
| Kitchen_set, `none` → level 1 | 0 → 1,414.57 | 0 → 420.74 | 25.20 → 2,248.50 | 0 → 0.224 | 45,696 → 182,784 | 24.82 → 25.21 |

The Medium upload totals match the recorded Vulkan sizes. Metal uploads a
full mesh for each points-only change. The Vulkan baseline used partial uploads.
Both refined scenes reused their plans for the edit. Each run's 24
warm captures had identical color with zero evaluations and zero uploads.
Kitchen_set refined 1,787 of 1,788 meshes and used the polygon fallback for
the non-manifold stool. Windows and macOS timing and RSS samples use different
hardware, cameras and memory accounting.

Local captures, raw logs, scene summaries, per-phase cross-backend comparisons
and the installed native probe are under `build/subdivision-metal`.

---

## Vulkan subdivision comparison baseline — 2026-11-27

Windows Release testing used `b689403` with the expanded usdview fixture,
OpenUSD 26.08, Vulkan SDK 1.4.350.0 and an RTX A5000 with driver 597.16.
Tier 0 CPU readback and HgiVulkan GPU copy produced 15 byte-identical PNG
pairs. The captures include shading normals, tangents and bitangents on
`OpenEdgeAndCorner`. Joining the first seam by editing only `st` indices
rebuilt one refinement plan and changed the checker image with the same
pixel coverage counters. The installed native Vulkan probe drew 2,472 and
9,888 Teapot triangles and 6 and 24 strip triangles for `none` and level 1.
Within each policy, color readbacks matched across 24 unchanged frames
after a points-only edit.

The scene measurements used Vulkan validation, a 513×385 target, separate
usdview processes and unpinned clocks and power. Each value comes from one
local capture per policy. See the
[November 25 procedure](#cpu-catmullclark-scene-verification--2026-11-25).

| usdview scene | Initial CPU refinement, ms | Medium transition upload, MB | Working set growth, MiB | Points edit CPU refinement, ms | Points edit upload, bytes | Warm median render-pass time, ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Teapot, `none` → level 1 | 0 → 28.34 | 0 → 2.02 | 3.38 → 17.32 | 0 → 17.09 | 1,344 → 9,024 | 1.40 → 1.46 |
| Kitchen_set, `none` → level 1 | 0 → 9,691 | 0 → 420.74 | 63.42 → 2,406 | 0 → 9.72 | 1,600 → 18,048 | 17.41 → 19.86 |

Both refined scenes reused their plan for the points-only edit. All 24
warm frames per run showed zero subdivision evaluations and zero uploads.
Kitchen_set again recorded one fallback among its 1,788 meshes. Captures,
frame logs and timing summaries are in `build/subdivision-parity-evidence`.

---

## CPU Catmull–Clark scene verification — 2026-11-25

Windows Release testing used renderer `5bfad2d`, OpenUSD 26.08, Vulkan SDK
1.4.350.0 and an RTX A5000 with driver 597.16. usdview used HgiVulkan GPU
copy, a 513×385 target and Vulkan validation. The two policies ran in
separate usdview processes. Both started on the polygon cage at Low and
switched to Medium, with a session-layer `none` override for the control.
Each run sampled one transition, one points-only edit and 24 warm static
frames. The timing summaries use unpinned clocks and power.

| usdview scene | Initial CPU refinement, ms | Medium transition upload, MB | Points edit CPU refinement, ms | Points edit upload, bytes | Warm median render-pass time, ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Teapot, polygon → level 1 | 0 → 5.85 | 0 → 2.02 | 0 → 3.43 | 1,344 → 9,024 | 0.661 → 0.617 |
| Kitchen_set, polygon → level 1 | 0 → 2,870 | 0 → 420.74 | 0 → 2.07 | 1,600 → 18,048 | 25.05 → 26.50 |

During the same Low-to-Medium transition, process working set grew by
7.45 → 19.16 MiB for Teapot and 54.48 → 2,419 MiB for Kitchen_set. Those
samples include the USD host, driver and geometry allocations. Initial
polygon uploads occurred at Low before the measured transition. The 1,788
Kitchen_set cages included 1,787 successful refinements and one diagnosed
fallback for non-manifold stool geometry. Each refined asset reused its
plan for the points-only edit. Warm frames performed zero subdivision
evaluations and zero uploads. The three Teapot surface debug modes for
shading normals, tangents and bitangents produced distinct captures.

An installed native Vulkan consumer rendered the same Teapot cage and the
fixture's `OpenEdgeAndCorner` cage with indexed UVs. Level 1 increased the
triangle count from 2,472 to 9,888 for Teapot and from 6 to 24 for the
fixture. Both rendered distinct normal, tangent and bitangent views and
repeated identical color readbacks for 24 unchanged frames after a
points-only edit. Teapot's native median GPU time was 0.075 → 0.076 ms.
The native probe submitted full mesh updates. usdview used the adapter's
partial geometry uploads measured above.

The local captures, probes and summaries are in `build/v017-release-evidence`.

---

## CPU Catmull–Clark fixture verification — 2026-11-25

The vendored OpenSubdiv 3.6.1 build compared expanded positions and indexed
UVs against OpenSubdiv Far's level-by-level primvar interpolation with a
`2e-5` object-space and UV tolerance. The cases cover a closed crease and
corner cage and an open strip with a UV seam, boundary rules, a hole and
left-handed winding. Native Core submitted the resulting mesh to RenderWorld.
The installed CMake consumer refined a quad using the installed RenderWorld
archive. A native Vulkan probe linked against the same install refined an
open quad at level 2 and submitted its 32 triangles. At 128 × 128, the
polygon cage covered 8,100 pixels and the refined mesh covered 5,588.
The repeated refined depth image matched exactly.

On Windows with OpenUSD 26.08, NVIDIA RTX A5000 driver 597.16 and Vulkan SDK
1.4.350.0, usdview exercised the checked-in fixture from Low through Very
High. Medium refined four cages and produced 144 triangles. The first
Medium capture recorded 0.91 ms in CPU subdivision and 29,376 bytes of
backend upload. A points-only edit evaluated one mesh in 0.020 ms without
rebuilding its plan and uploaded 8,896 bytes. Sharpness and topology edits
each rebuilt one plan. The repeated static capture evaluated zero meshes
and uploaded zero bytes. These single-fixture samples do not establish
performance thresholds.

The Windows host run also passed the polygon shading and wireframe probe,
Tier 0 and HgiVulkan smoke and image comparison, and the Vulkan install
runtime test. The ten subdivision captures were byte-identical under Tier 0
and HgiVulkan GPU copy. See the [subdivision design](../design/subdivision-refinement.md)
and [support matrix](../reference/support-matrix.md#subdivision).

---

## Vulkan Open Chess Set and Forward host verification — 2026-11-24

The Release build of `fa3fde9` ran on Windows with NVIDIA RTX A5000 driver
597.16, Vulkan SDK 1.4.350.0, Slang 2026.8 and OpenUSD 26.08 usdview.
The focused CTest run passed all 11 cases without skips, including the
native Vulkan lighting reference and its Tier 0 host comparison. Vulkan
validation was enabled for the host captures and reported zero messages.
The installed CMake consumer and Vulkan runtime tests also passed.

Tier 0 CPU readback and HgiVulkan GPU copy agreed pixel-for-pixel on all
31 Open Chess Set, 51 lighting/output and 61 surface-normal image pairs.
The Open Chess Set gate used the original stage. All 12 session-layer
input edits changed the rendered image, covering base color, normal maps,
metalness and specular roughness on the board and both sets of pieces.
In the controlled fully metallic probe, raising roughness from 0.4 to 0.6
expanded the half-maximum highlight from 159 to 485 pixels under the
camera light and from 159 to 483 under the distant light. Turning the
diffuse dome on or off left those widths unchanged.

JUnit and the three presentation comparison JSON files are retained under
`build/forward-local-verification`. See the
[Forward validation guide](../guides/forward-validation.md#open-chess-set)
for the gate and the [v0.16.8 release record](../releases/v0.16.8.md) for the
independent Metal measurements.

## v0.17.0 paired Gaussian sequences and quality thresholds — 2026-11-23

Release renderer `3ed3440` ran with OpenUSD 26.08 usdview on Apple M3 with
macOS 15.7.9, Xcode 16.4 and Slang 2026.8. The HgiMetal GPU-copy captures used
512×512 targets, 40 warmed static and 40 warmed moving samples per policy,
alternating submission order. API and shader validation were disabled for
timing. Clocks and power were unpinned. Garden and Horned Lizard used 4 GiB
each for the Metal residency and scratch budgets. All 120 paired moving
viewport images were byte-identical. All timed frames selected tiled raster.

| M3 camera phase | Particles | Median requested pairs, Exact → adaptive | Median GPU ms | p95 GPU ms | p99 GPU ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Leica | 8,192 | 13,888 → 12,404 | 1.94 → 2.27 | 4.66 → 4.12 | 4.81 → 4.24 |
| Horned Lizard | 786,233 | 2,464,372 → 2,464,327 | 94.64 → 94.55 | 97.45 → 98.30 | 98.23 → 99.89 |
| Garden | 5,834,784 | 7,308,685 → 6,897,508 | 333.57 → 317.60 | 339.97 → 331.94 | 348.80 → 352.21 |

Garden's median preparation, sort, binning and raster times were 28.15 →
27.16, 75.88 → 75.07, 58.36 → 57.08 and 170.09 → 157.13 ms. Adaptive
culled 308,600 records before sorting. The median numbers of saturated tiles
and tiles that skipped at least one batch were both five in each mode. Static
and moving stage distributions are retained in `build/v017-quality`.

The [Vulkan sequence run](https://github.com/animu-sphere/hydra-merlin/actions/runs/45166288166)
used the same 512×512 camera sweep and sample counts on the Windows RTX A5000
runner, through OpenUSD 26.08 usdview and HgiVulkan GPU copy. All 80 paired
moving viewport images were byte-identical, and all timed frames selected
tiled raster. The same runner's [PR #155 capability run](https://github.com/animu-sphere/hydra-merlin/actions/runs/45139478922)
recorded driver 597.16 and executed the Vulkan Gaussian raster regression,
including the offscreen adaptive and overflow checks. Clock and power settings
were unpinned for the sequence timings.

| RTX A5000 camera phase | Particles | Median requested pairs, Exact → adaptive | Median GPU ms | p95 GPU ms | p99 GPU ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Leica | 8,192 | 13,888 → 12,404 | 0.554 → 0.541 | 0.596 → 0.589 | 0.598 → 1.013 |
| Synthetic grid | 1,000,000 | 1,086,692 → 1,086,692 | 5.474 → 5.459 | 6.155 → 6.481 | 6.362 → 6.992 |

The moving synthetic grid's median preparation, sort, binning and raster
times were 0.212 → 0.213, 1.995 → 2.023, 1.847 → 1.854 and 1.083 →
1.079 ms. Both policies had median counts of 387 saturated tiles and 114
tiles that skipped at least one batch. The thin, uniform-opacity grid
yielded zero contribution rejections. The run retains raw stage and counter
data for both phases.

Isolated Metal shader builds raised the adaptive contribution floor to `2/255`
and `4/255`. Both experiments kept the renderer's per-pixel alpha test at
`1/255`. Each compared 17 distinct camera poses per scene against `Exact`
in the same build.

| Candidate | Scene with changed frames | Identical frames | Max RGB error (8-bit steps) | Min RGB PSNR (dB) | Min 8×8 luminance SSIM | Max temporal RGB error (8-bit steps) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `2/255` | Garden | 0/17 | 9 | 84.78 | 0.99999944 | 9 |
| `4/255` | Leica | 0/17 | 15 | 76.43 | 0.99998131 | 15 |
| `4/255` | Garden | 0/17 | 11 | 67.44 | 0.99997176 | 11 |

The other candidate/scene combinations matched all 17 frames. With a
transparent offscreen clear and 32 overlapping low-opacity particles, the
`2/255` candidate changed composited alpha by up to 43/255 and picking IDs
at 52 pixels. The `4/255` candidate reached 80/255 and 148 pixels. The
conservative floor matched alpha, depth and IDs. Both Metal validators were
enabled for this probe. The candidate builds and probe remain under
`build/v017-quality`.

Keep `Exact` as the default and conservative Adaptive as opt-in. The tested
higher floors changed transmittance and picking. Conservative Adaptive
reduced Garden's median cost, and its effect on total GPU time depends on
the scene and the portion of the frame spent in Gaussian raster.

## v0.17.0 Gaussian pre-sort rejection and raster telemetry — 2026-11-23

Local Release validation used commit `70a2c56` with the pre-sort and raster
counter changes on Apple M3, macOS 15.7.9, Xcode 16.4 and Slang 2026.8.
Core passed 25/25 and the Metal/Hydra configuration with the native viewport
passed 67/67. The Metal offscreen test ran with API and shader validation.
Exact and adaptive matched RGBA8, depth, primId and instanceId at 17 camera
poses. The dense stack verified saturation and early termination on partial
edge tiles. Its forced-overflow frame used the GPU sorted stream and matched
the Exact image and IDs. Vulkan compiled with 1.4.350 headers and passed
shader ABI reflection. This host lacked a Vulkan 1.4 loader for device tests.

The synthetic `merlin-metal-gaussian-tests --adaptive-tile-scale` capture
compared 40 warmed frames per mode, phase and size at 512×512. All 160 paired
frames selected tile raster and matched the four AOVs. The times are measured
on the same GPU with unpinned clocks and power.

| Particles | Phase | Median records culled before sort, adaptive | Median pairs, Exact → adaptive | Median GPU ms | p95 GPU ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 65,536 | Static | 16,384 | 272,426 → 116,384 | 6.74 → 4.40 | 6.97 → 4.55 |
| 65,536 | Camera | 16,384 | 320,487 → 127,670 | 7.22 → 4.67 | 7.41 → 4.82 |
| 1,048,576 | Static | 262,144 | 4,986,289 → 2,040,816 | 59.74 → 40.32 | 60.60 → 41.16 |
| 1,048,576 | Camera | 262,016 | 5,089,472 → 2,013,746 | 59.63 → 40.10 | 61.80 → 41.09 |

For the 1M camera phase, the median preparation, sort, binning and raster
times were 3.18 → 2.78, 13.54 → 12.88, 19.40 → 12.13 and 23.34 → 12.16 ms,
respectively. The median number of saturated tiles was 961 in both modes.
The median number skipping at least one batch changed from 961 to 871.
The local CSV is `build/v017-metal-contribution-scale.csv`.

The public Leica fixture was tested in OpenUSD 26.08 usdview with HgiMetal
GPU copy, Metal API validation and a 512×512 renderer target. All 17 distinct
camera poses produced byte-identical RGBA8 viewport images. The 51 measured
camera frames per mode selected tile raster with zero overflow, GPU fallback
or validation messages. Median requested pairs changed from 14,153 to 12,609.
This fixture yielded no pre-sort rejections or saturated tiles. Median GPU
time was 2.00 → 2.13 ms and p95 was 4.50 → 4.27 ms. The local capture
script, screenshots and frame log are under `build/v017-contribution-leica`.

## v0.17.0 adaptive Gaussian tile bounds — 2026-11-23

Local Release validation used Apple M3, macOS 15.7.9, Xcode 16.4 and Slang
2026.8 from the `8444e7f` baseline with the adaptive-bounds changes. The
Metal SDK suite passed 37/37. The validated offscreen fixture matched the
Exact RGBA8, depth, primId and instanceId AOVs at 17 camera poses. Vulkan
compiled with 1.4.350 headers and passed shader ABI reflection. The Vulkan
runtime case skipped on this host.

The native Metal viewport loaded the public 8,192-particle Leica fixture
through Hydra at 512×384. Both modes presented six tiled frames with zero
overflow, fallback or validation messages. The PPM captures were byte
identical. Adaptive bounds reduced requested pairs from 17,818 to 14,590.

`merlin-metal-gaussian-tests --adaptive-tile-scale` compared 40 warmed
static and 40 warmed camera frames per mode and size at 512×512, with mixed
opacity and anisotropic conics. Both modes selected tile raster and every
compared frame produced identical four-AOV output. The table reports median
requested pairs and total GPU time. Clock and power settings were unpinned.

| Particles | Phase | Median pairs, Exact → adaptive | Median GPU ms | p95 GPU ms | p99 GPU ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 65,536 | Static | 272,426 → 116,384 | 5.83 → 4.02 | 6.30 → 4.50 | 6.50 → 4.57 |
| 65,536 | Camera | 320,487 → 127,670 | 6.40 → 4.54 | 7.06 → 5.30 | 7.63 → 5.52 |
| 1,048,576 | Static | 4,986,289 → 2,040,816 | 56.93 → 40.57 | 57.35 → 40.75 | 57.61 → 40.89 |
| 1,048,576 | Camera | 5,089,472 → 2,013,746 | 56.53 → 40.20 | 57.96 → 41.21 | 58.42 → 41.82 |

For the 1M camera phase, median binning time changed from 18.98 to 12.45 ms
and median raster time from 20.97 to 11.25 ms. The local CSV is
`build/v017-metal-adaptive-tile-scale.csv`. The capture uses synthetic scenes
on one GPU.

## v0.16.7 Metal Forward validation — 2026-11-23

Local Release verification started from `b2e4ece` on Apple M3, macOS 15.7.9,
Xcode 16.4, Slang 2026.8 and OpenUSD 26.08. The build directories are
`build/release-v0167-core`, `build/v0167-metal` and `build/v0167-hydra-metal`.
Host tests enable Metal API validation. Native offscreen tests also enable
Metal shader validation.

- Core passes 25/25 and the native Metal SDK build passes 37/37 without
  skips. The Metal/Hydra suite passes 69 cases together and the display-mode
  case separately. A second run of the display-mode probe with the HgiMetal
  bridge disabled passes on Tier 0. The probe samples inside the host image
  after the HgiMetal composite left a border row outside the viewport.
- All 51 focused lighting/output pairs and 12 native/Tier 0 lighting centers
  agree exactly. Independently captured Tier 0 and HgiMetal pairs for the
  first-frame motion, Qt navigation and normals fixtures also match exactly.
- Kitchen_set contains 1,788 meshes and uses display colors. The sink and
  cabinet recipes each exercise tumble, truck and zoom in linear and sRGB
  with the camera light enabled and disabled. All 192 immediate frames in
  each presentation mode match the independently settled poses exactly,
  with zero camera-frame geometry uploads, pipeline creations and
  diagnostics. Across 433 image pairs the maximum changed-pixel count is
  two of 120,701 (0.00166%) and the maximum mean 8-bit channel difference
  is 0.000565. The root layer SHA-256 is
  `8f5cd40029d7bbb57b745a181b92e08515829236f9da4c9b2181851c7af5859b`.
- The native Metal viewport presents 120 frames from the frame-all view
  with 1 GiB of scene heap and zero validation messages, and writes a PPM
  screenshot. The capture and counters live in `build/v0167-scene-evidence`.
- A local session layer binds a `UsdPreviewSurface` material to Kitchen_set
  and tests both poses with a PPM checker through `UsdUVTexture`. Each
  Metal path shows a texture response and a camera-light response with
  the default dome enabled. Switching to sRGB changes the image, and
  re-enabling Camera Light restores it exactly. The measured 393×293
  regions have zero saturated RGB pixels in the textured linear, sRGB,
  and dome-only captures. At most 515 pixels of the measured region differ
  across Tier 0 and HgiMetal in a textured capture. Roughness (0.85 to 0.15)
  and metallic (0 to 1) edits leave the diffuse-profile images unchanged.
  A four-channel sRGB PNG produced Hio's `Image format mismatch` and
  selected constant-material fallback. The local probe, captures and
  counters are under `build/v0167-scene-evidence`.

## usdview light switches and Kitchen interior views — 2026-11-23

Local Windows x86_64 Release validation used an NVIDIA RTX A5000, driver
597.16, Vulkan SDK 1.4.350.0, Slang 2026.8, and an OpenUSD 26.08 usdview
host. The checkout starts at `5eaf929` with the changes described here.

The lighting gate exercises all eight combinations of authored scene lights,
the Hdx camera light and the Hdx dome. It also toggles dome camera visibility
and compares independently captured Tier 0 and HgiVulkan images. All 51
lighting, output and toggle image pairs agree exactly, as do the 12 explicit
lighting centers compared with native Vulkan. The broader Forward selection
passes 23/23, including the two dome entry points in the Metal source and
reflection gate. A separate Storm usdview capture uses the same camera and
light combinations. Both render
black at the probe center with all lights disabled, respond to the red scene
light and add light when the camera and dome sources are switched on. With
only the default dome enabled, the mean absolute RGB difference across the
sampled background region is 0.28 on the 8-bit scale. The probe center is
`[58, 62, 69]` in Storm and `[39, 42, 47]` in Merlin. With only the camera light
enabled, the centers are `[153, 153, 153]` and `[35, 35, 35]`, respectively.
The measurements cover the controls and panorama in this setup. Each renderer
retains its surface shading and output response.

The [external scene gate](../guides/forward-validation.md#external-scene)
accepts the checked-in Kitchen_set sink and cabinet camera recipes. The final
Vulkan/Hydra run covered 192 immediate frames per presentation path and 433
image pairs. Both paths matched all immediate frames to their own settled
captures. The maximum changed-pixel fraction between paths was 0.0174% and
maximum mean 8-bit channel difference 0.00083. The baseline three-view setup
also passed an independent 649-image comparison before the light-control
update. This evidence covers bounded navigation from the configured poses in
the local 1,788-mesh Kitchen_set asset.

## v0.16.6 tangent-frame validation and closure — 2026-10-18

Release preparation starts from merge commit `1765888`, containing the
tangent-frame and normal-map contract from `9605a1e` and `3cdec23` and the
RTX A5000 evidence from
[capability run 39101630195](https://github.com/animu-sphere/hydra-merlin/actions/runs/39101630195)
and [run 39102861812](https://github.com/animu-sphere/hydra-merlin/actions/runs/39102861812)
recorded in the support matrix.

Representative-scene evidence was captured locally on Apple M3 (macOS 15.7.9,
Xcode 16.4, OpenUSD 26.08) with a Metal/Hydra Release build of `1765888`, under
Metal API validation, in Tier 0 and HgiMetal, using the v0.16.5 capture script
extended with `tangent` and `bitangent` views. The v0.16.5 baseline is the
`ff8dfe3` capture under `build/v0165-scene-evidence`. Evidence, scripts and the
comparison report are under `build/v0166-scene-evidence`.

| Change | Control | Result |
| --- | --- | --- |
| Generated tangents and the 64-byte vertex layout | Kitchen_set (1,788 meshes, all with `st`, none with authored tangents or normal maps); the same build repeated | v0.16.5 to `1765888`: at most 3 changed pixels of 120,701 per lit image across the three viewpoints, linear/sRGB and Camera Light ON/OFF; same build repeated: up to 4. `geometric-normal`, `shading-normal-base` and `normal` change by at most 2 pixels and `front-facing` is identical. |
| Tangent frame coverage | `tangent`/`bitangent` views against the covered area of the `normal` view | 4–7% of covered pixels show the mid-grey no-frame value, on tile grout, window frames and thin trim. Kitchen_set has 82,792 of 275,656 faces (in 733 meshes) with zero UV area, so neither a vertex nor a derivative frame exists there. Tier 0 and HgiMetal agree. |

Release identity is prepared as `0.16.6`, dated 2026-10-18 JST. Fresh local
Release builds pass without skips: Core 25/25 in `build/release-v0166-core`,
native Metal 39/39 in `build/v0166-metal` and Metal/Hydra 69/69 in
`build/v0166-hydra-metal`, the last including the Kitchen_set scene gate,
whose 649 image pairs differ by at most 5 pixels. The
[release record](../releases/v0.16.6.md) summarizes this phase.

## v0.16.5 representative-scene normal evidence — 2026-10-18

Captured locally on Apple M3 (macOS 15.7.9, Xcode 16.4, OpenUSD 26.08) with
Metal/Hydra Release builds of `v0.16.4` and `ff8dfe3`, under Metal API
validation, in Tier 0 and HgiMetal. Each capture renders the Kitchen_set gate's
full, quarter and opposite viewpoints in linear/sRGB with Camera Light ON/OFF
(12 images per mode, 401×301). Evidence, control layers and scripts are under
`build/v0165-scene-evidence`.

| Change | Control | Result |
| --- | --- | --- |
| Generated Hydra normals and `doubleSided` ingestion | Kitchen_set (1,788 meshes, none with authored normals, 363 `doubleSided`); a layer overriding all 363 to single-sided | v0.16.4 to `ff8dfe3`: at most 5 changed pixels per image; same build repeated: 0–2. The single-sided layer differs from both by at most 4 pixels. The `front-facing` view shows at most 1 back-face pixel made visible by `doubleSided`. |
| Mirrored winding | Kitchen_set under `scale (-1, 1, 1)`, compared horizontally flipped against the full view | v0.16.4 culls the wrong side (ceiling and walls removed, 27,000–33,600 pixels beyond a 1-pixel neighborhood). `ff8dfe3`: `front-facing` identical; `geometric-normal`, `shading-normal-base` and `normal` equal the original with X negated except 32 pixels on sub-pixel-thin vertical geometry. Lit images differ by 3,500–7,900 pixels because `0.15 * SH(N)` is evaluated in world space and the environment is not X-symmetric. |
| Generated native normals | Native producers in this repository | `merlin-viewport` and `merlin-headless` author normals; `merlin-benchmark` meshes are planar counter-clockwise `+Z` triangles and quads, whose generated normals equal the previous `+Z` fallback. Non-planar generation is covered by the analytic fixtures. |

The registered Kitchen_set gate previously exhausted the 64 MiB Metal scene
heap and timed out. With `MERLIN_METAL_HEAP_MIB=1024`, now the runner default
for external Metal scenes, Tier 0, HgiMetal and their comparison pass (3/3).
The 649 image pairs differ by at most 5 pixels.

Release identity is prepared as `0.16.5`, dated 2026-10-18 JST. Fresh local
Release builds pass without skips: Core 25/25 in `build/release-v0165-core`,
native Metal 39/39 and Metal/Hydra 69/69, the last including the Kitchen_set
scene gate. The [release record](../releases/v0.16.5.md) summarizes this phase.

## v0.16.4 output-transform validation and closure — 2026-10-18

Release preparation starts from merge commit `36b0470`, containing the shared
exposure/tone-mapping contract from `a4b90f3`; both commits have identical
trees. Branch `release/v0.16.4` adds capability-workflow gates at `02c32c3`
without renderer changes.

[Capability run 39051749745](https://github.com/animu-sphere/hydra-merlin/actions/runs/39051749745)
on `02c32c3` completes successfully on RTX A5000. Native Debug and Release
each pass 29/29 selected cases, now including `merlin-output-transform` and the
conventional/bindless/GPU Scene/GPU-driven `merlin-vulkan-output-*` gates; a
JUnit checker rejects any missing or skipped output case. A separate
MaterialX-enabled build passes 10/10 cases in each Debug/Release
configuration, executing generated and handwritten Forward plus the output
gates. OpenUSD 26.08 discovery/bridge/RenderBuffer/viewport and the
native/host/install selection (17/17) also pass without skips.

Downloaded evidence is under `build/v0164-vulkan-evidence`. Tier 0/HgiVulkan
comparisons contain 41 lighting/output, 393 motion and 433 navigation image
pairs plus 21 Mesh/click pairs, all with zero changed pixels; all 12
native/Tier 0 centers agree.

Metal evidence was captured locally on Apple M3 (macOS 15.7.9, Xcode 16.4,
Slang 2026.8, OpenUSD 26.08) at `a4b90f3` and saved under
`build/pr141-metal-validation`. Metal Debug and Release each pass 36/36 and
Metal/Hydra Release passes 56/56 without skips. Both tone modes at -32, -2, 0,
+1, +4 and +32 EV meet the shared oracle within one RGBA8 step under Metal API
and shader validation, with exact repeat/restore, unchanged alpha/depth/IDs
and zero warmed uploads, allocations and pipeline creation. All 41 Tier
0/HgiMetal lighting/output images match exactly.

The offline comparator now accepts `usdview-first-frame-forward-output.json`
reports. Using the refreshed Vulkan reports and the Apple M3 reports:

| Comparison | Result | Saved report |
| --- | --- | --- |
| Native Debug | 20/20, maximum channel error 1/255 | `backend-native-debug-comparison.json` |
| Native Release | 20/20, maximum channel error 1/255 | `backend-native-release-comparison.json` |
| Tier 0 host and output | 24/24 and 16/16, zero error | `backend-host-tier0-comparison.json` |
| Hgi host and output | 24/24 and 16/16, zero error | `backend-host-hgi-vulkan-comparison.json` |

Release identity is prepared as `0.16.4`, dated 2026-10-18 JST. A fresh Core
Release build in `build/release-v0164-core` passes 24/24 without skips. The
support matrix promotes the lit Forward output transform to Validated on both
backends. The [release record](../releases/v0.16.4.md) summarizes this phase;
the surface geometry contract and its implementation milestones stay in the
roadmap.

## v0.16.3 independent validation and closure — 2026-10-13

Release preparation starts from merge commit `3815552`, containing the backend/
shader refactor from `9499ed5`. The user also reports successful Vulkan operation.
No additional hardware or material support is inferred from that manual check.

[Capability run 38222886388](https://github.com/animu-sphere/hydra-merlin/actions/runs/38222886388)
on `9499ed5` completes successfully. RTX A5000 native Debug and Release each
pass 24/24 selected cases without skips, including conventional/bindless/GPU
Scene Forward, Gaussian, lifetime, validation and installed execution.
OpenUSD 26.08 Vulkan Lookdev discovery/bridge/RenderBuffer/viewport passes 5/5,
and the native/host/install selection passes 17/17. Its JUnit evidence checker
requires all 14 Forward/AOV/install cases to execute without skips. The
Release OpenStrata lifecycle also passes 46/46. Cache-save warnings are
infrastructure observations; execution and artifact upload succeed.

Downloaded evidence is under `build/v0163-vulkan-evidence`. Its Vulkan
Tier 0/Hgi comparisons contain 25 lighting, 393 motion and 433 navigation
image pairs with zero changed pixels, plus 21 exact Mesh/click pairs and
12 exact native/Tier 0 centers. The offline comparator uses these refreshed
Vulkan reports and the independently captured post-refactor Apple M3 reports:

| Comparison | Result | Saved report |
| --- | --- | --- |
| Native Debug | 20/20, maximum channel error 1/255 | `backend-native-debug-comparison.json` |
| Native Release | 20/20, maximum channel error 1/255 | `backend-native-release-comparison.json` |
| Tier 0 host | 24/24, zero error | `backend-host-tier0-comparison.json` |
| Hgi host | 24/24, zero error | `backend-host-hgi-comparison.json` |

All 17 hosted checks succeed on `3815552`, including Core/Metal/MaterialX,
Linux Vulkan/lavapipe Debug/Release and OpenUSD 26.05/26.08 compilation.
Hosted Metal runtime skips supply no additional GPU evidence; the local
Apple M3 Debug/Release and Hydra evidence below remains the device baseline.

The standard capability workflow does not enable MaterialX or select generated
Forward execution. A dedicated validation branch retains the same renderer
source and enables MaterialX generation plus handwritten/generated Vulkan
Forward in both configurations. Its
[run 38270938252](https://github.com/animu-sphere/hydra-merlin/actions/runs/38270938252)
passes 5/5 cases in each Debug/Release configuration without skips after the
user starts the self-hosted runner `DESKTOP-HJD3P8F`. Both configurations execute
MaterialX generation, prototype/Standard Surface Forward SPIR-V compilation,
generated Vulkan material rendering and handwritten material resources. A
separate JUnit gate rejects skipped or absent generated execution. Downloaded
evidence is under `build/v0163-generated-{debug,release}`. This completes the
remaining generated-path architecture gate; no v0.16.3 task remains active.
Independent report checks find exact generated/handwritten agreement in all
20 centers per configuration and generated Vulkan/Metal agreement within 1/255.

Release identity is prepared as `0.16.3`, dated 2026-10-13 JST. A fresh Core
Release build in `build/release-v0163-core` passes 23/23 without skips, including
installed consumption, backend-boundary, release-metadata and tooling checks.
The support matrix replaces the obsolete runtime-MSL description with the
build-time Slang/metallib contract; support scope remains unchanged. The
[release record](../releases/v0.16.3.md) summarizes this phase, and subsequent
exposure/tone-mapping, representative quality and material-parity work stays
in the roadmap.

## v0.16.3 local backend/shader architecture validation — 2026-10-12

Evidence was captured in the working tree based on `2ea1d30`, on Apple M3,
macOS 15.7.9, Apple Clang 17.0.0, Slang 2026.8 and Xcode 16.4's Metal compiler.
OpenUSD host checks use the local 26.08 shared runtime and Python 3.13.
This is pre-release evidence; `VERSION` remains 0.16.2.

| Configuration | Result | Scope |
| --- | --- | --- |
| Core Release | 23/23, no skips | CPU contracts and isolated installed consumption |
| Native Metal Debug | 35/35, no skips | Shader/ABI/cache, Forward, Gaussian compute/residency, GPU Scene, lifetime and installed runtime |
| Native Metal Release | 35/35, no skips | Same native gates |
| Metal/Hydra Release | 55/55 across the 44 remaining and 11 focused Forward cases, no skips | CPU/native/Hgi AOV/discovery/install gates plus usdview lighting, motion and Qt navigation |
| Vulkan Release, macOS compilation | All targets build/link; 31/31 selected GPU-free cases, no skips | Khronos Headers/Loader 1.4.321, shader/reflection/cache and installed Core/Vulkan consumers; GPU/runtime/benchmark cases explicitly excluded |

The native Metal color/white fixtures preserve all 44 pre-refactor PPM images
exactly in both Debug and Release. Comparing the saved host baseline with new
Tier 0/HgiMetal captures also finds exact pixels in all 1,768 images: 25 lighting,
401 motion and 458 navigation captures per presentation path. The independent
Tier 0/HgiMetal gates compare 25 lighting, 393 motion and 433 navigation image
pairs with zero changed pixels or mean-channel error. Existing replay, restored
AOV and warmed resource-counter gates retain their original thresholds.

New ABI checks validate native Slang Forward uploads, vertex attributes,
color/ID outputs, argument-buffer arrays, GPU Scene table strides and
presentation/color-copy bindings. Metal SDK installation verifies both embedded
metallibs, emitted sources/reflection and checksums. Source-boundary checks reject
the previous inline/runtime Metal shader library.

The Vulkan loader-only compilation environment has no Vulkan device. It cannot
establish new Vulkan image, validation-layer or host execution coverage, and
this evidence does not close v0.16.3. Independent Vulkan Debug/Release device and
Hydra runs, followed by refreshed cross-backend comparisons, remain in the
[Forward stabilization baseline](../releases/v0.16.2.md).
Existing support claims and
rendering semantics are unchanged; generated Metal materials and broader
Forward quality remain separate work.

## v0.16.2 independent backend validation and closure — 2026-10-12

Release preparation starts from `fe8de56`. Refreshed Apple M3 captures above
validate the changed Metal profile; independent RTX A5000 captures use the
repository's Windows `vulkan-1.4` runner, MSVC 19.51 and driver 597.16.

The Debug and Release native jobs in
[capability run 38148962635](https://github.com/animu-sphere/hydra-merlin/actions/runs/38148962635)
each pass 24/24 cases without skips. That run's host jobs failed because the
SDK-only artifacts do not contain Usdviewq; the overall workflow is not a
successful host gate. Downloaded native evidence is retained separately in
`build/v0162-vulkan-evidence/native-{debug,release}`. Comparing each configuration
with independently captured Metal reports passes all 20 native centers with
at most one channel unit error.

Device host provisioning now uses the Vulkan Lookdev artifact for OpenUSD 26.08:

- OCI reference: `oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:21cb5fe4c725c9918f6b18fe79b957cfec9d6032e3a40e2e8290ed2dcb70331f`.
- Artifact SHA-256: `03c5a8edcf9f362bebf9d84afd53f4e8e84b24edfa333ad375b0871a1feae463`.
- Official v26.08 testusdview launcher SHA-256: `41c7d691bd2e8c11a70559d27c0d287ddca44e9d7d5fc00a53c806ccfa4ec032`.
- Runner Python: 3.13.14 x64; CMake interpreter, library and includes are pinned
  together. SDK-only 26.05/26.08 hosted compilation remains separate.

The first Lookdev attempt, run `38150143929`, selected Python 3.14 for host
execution against Python 3.13 modules and failed imports. Run `38150687969`
failed setup-python because the runner's Windows PowerShell policy blocked
its installation script. The workflow now validates and selects the existing
Python 3.13.14 installation already used successfully by runtime validation.

[Run 38150958489](https://github.com/animu-sphere/hydra-merlin/actions/runs/38150958489)
passes all 14 required Forward/AOV/install cases with no skips. Its 12 native/
Tier 0 centers and 851 lighting/sweep/navigation image pairs match exactly.
Its generic Mesh smokes fail authored-normal handedness comparison, and their
comparison dependency does not run; the overall workflow is failed. These
failed attempts remain distinct from successful evidence.

That Mesh failure also reproduces locally on Metal. Temporary diagnostics show
`primvars/normals:indices`, while the cache only checked `primvars/normals` and
its child locators. Two corners therefore retained stale normal indices. The
adapter now also handles OpenUSD's name-suffixed index locator for normals,
colors and UVs. The existing exact handedness gate remains unchanged, and an
indices-only edit/restoration additionally requires image change/recovery,
exactly one primvar fetch, zero points/topology fetch and no triangulation.
Local Metal smoke plus distant-light selection passes 2/2 without skips.

[Final host run 38151987793](https://github.com/animu-sphere/hydra-merlin/actions/runs/38151987793)
on `d433da5` passes 17/17 selected cases without skips, including generic Mesh/
click smokes and their comparison. Discovery/bridge/RenderBuffer/viewport and
Lookdev runtime validation also pass. Its 12 native/Tier 0 centers, 851 Forward
images and 21 Mesh/click images match exactly. The JUnit evidence checker
confirms all 14 required Forward/AOV/install cases executed successfully.
Downloaded evidence is in `build/v0162-vulkan-evidence/openusd-26.08-final`.
The lighting comparison JSON omitted by the former upload glob is regenerated
from the retained images with `compare_usdview_smoke.py --forward-lighting-only`;
the workflow now explicitly archives that report too.

After the cache fix, the Metal host selection passes 16/16 again; an independent
bridge-disabled build passes native/lighting/Mesh selection 4/4. Its 12 centers,
851 Forward images and 21 Mesh/click images match the HgiMetal captures exactly.
Independent backend comparison is repeated with the final Windows artifacts:
20 native centers within 1/255 and all 24 host centers per mode with zero error.

Release preparation synchronizes VERSION/OpenStrata/changelog to `0.16.2` with
release date 2026-10-12 JST. A fresh local Core selection passes 23/23 and Metal
release metadata/tooling plus installed consumer/runtime passes 4/4 without
skips. All 16 hosted checks pass on source commit `d433da5`: Windows/Linux/macOS
Core, macOS Metal and Windows/Linux MaterialX Debug/Release, Linux lavapipe
Debug/Release and OpenUSD 26.05/26.08 GPU-free Hydra compilation. These source
and runtime results support the [v0.16.2 release record](../releases/v0.16.2.md).

Independent backend comparisons use the following commands, separately for
Tier 0 and Hgi presentation:

```sh
python3 -B tests/compare_forward_backends.py build/v0162-vulkan-evidence/native-release/build-native/tests/forward-images-handwritten build/metal-forward-lighting/tests/forward-images-metal build/v0162-vulkan-evidence/backend-tier0-comparison.json --vulkan-host build/v0162-vulkan-evidence/openusd-26.08-final/build/adapters/merlin-hydra2/forward-lighting-tier0-install/usdview-first-frame-forward-lighting.json --metal-host build/metal-hydra/adapters/merlin-hydra2/forward-lighting-tier0-install/usdview-first-frame-forward-lighting.json
python3 -B tests/compare_forward_backends.py build/v0162-vulkan-evidence/native-release/build-native/tests/forward-images-handwritten build/metal-forward-lighting/tests/forward-images-metal build/v0162-vulkan-evidence/backend-hgi-vulkan-comparison.json --vulkan-host build/v0162-vulkan-evidence/openusd-26.08-final/build/adapters/merlin-hydra2/forward-lighting-hgi-vulkan-install/usdview-first-frame-forward-lighting.json --metal-host build/metal-hydra/adapters/merlin-hydra2/forward-lighting-hgi-metal-install/usdview-first-frame-forward-lighting.json
```

Both comparisons pass all 20 native centers within 1/255 and all 24 host
centers with zero error. This closes the bounded shared-default-output gate,
not full-image cross-backend rasterization or custom HDR parity. Broader
Kitchen/interior quality, generated Metal materials, unrestricted navigation,
other hardware/SDKs and controlled timing remain in the backlog.

## Refreshed Metal default-output validation — 2026-10-11

Validated `fe8de56` with the Gaussian composition regression correction below
on Apple M3, macOS 15.7.9, AppleClang 17, Slang 2026.8 and OpenUSD 26.08.
These captures use `forward-sh-l2-reinhard/v1`, replacing the pre-alignment
Metal evidence for the current output profile.

```sh
cmake --build build/metal-forward-lighting --parallel 4
cmake --build build/metal-forward-lighting-debug --parallel 4
ctest --test-dir build/metal-forward-lighting --output-on-failure --no-tests=error --output-junit v0162-metal-tests.xml
ctest --test-dir build/metal-forward-lighting-debug --output-on-failure --no-tests=error --output-junit v0162-debug-tests.xml
cmake --build build/metal-hydra --parallel 4
ctest --test-dir build/metal-hydra --output-on-failure --no-tests=error --output-junit v0162-forward-host-tests.xml -R '^merlin-(hydra2-(forward-(lighting|motion|navigation).*|install-discovery|hgi-metal-aov)|metal-forward-lighting|backend-boundaries|install-consumer|metal-install-runtime)$'
cmake --build build/metal-hydra-tier0 --parallel 4
ctest --test-dir build/metal-hydra-tier0 --output-on-failure --no-tests=error --output-junit v0162-tier0-tests.xml -R '^merlin-(hydra2-forward-lighting.*|metal-forward-lighting)$'
```

Debug and Release each pass all 33 tests without skips. All 44 native analytic
centers have zero error; the 44 PPM images and two JSON reports match exactly
between configurations. Repeated/restored four-AOV gates, steady-state resource
counters and API/shader validation pass. White OFF is `[121, 122, 122]` in the
linear native AOV, retaining headroom; ON, rotated ON and zero energy are
`[64, 64, 65]`, `[58, 59, 60]` and `[14, 15, 17]`.

The initial Release run failed the mixed Mesh/Gaussian composition assertion,
which assumed an uncompressed opaque blue channel above 240. The corrected
regression independently captures the opaque Mesh and Gaussian-only alpha,
then checks their expected composite within one channel unit. It preserves
green occlusion, exact depth/picking and CPU/GPU differential checks rather
than lowering the old brightness threshold. The successful full reruns include
this correction; the initial failed log remains in `/tmp`.

The bridge-enabled host selection passes 16/16; the separately bridge-disabled
native/Tier 0 selection passes 3/3, both without skips. All 12 native/Tier 0
linear centers and all 851 Tier 0/HgiMetal images (25 lighting, 393 sweep,
433 Qt navigation) match exactly. White OFF host centers are `[121, 122, 122]`
linear and `[183, 184, 184]` sRGB. Immediate/settled replay and restored-image
checks, zero steady geometry uploads/pipeline creation, installed discovery,
consumer/runtime and native HgiMetal AOV checks pass. Host tests use API
validation; native/AOV tests additionally use shader validation.

JUnit, native images and host PNG/JSON/trace artifacts remain in the build
directories above; `/tmp/merlin-v0162-*` retains build/test logs. Independent
Vulkan/Metal comparison and release checks remain pending. Broader Kitchen,
generated Metal materials, other GPUs/SDKs, unrestricted navigation and timing
remain outside this bounded validation.

## Forward default output alignment — 2026-10-11

Moved the existing Radiance loader and Lambert-convolved l=2 SH projection into
the GPU-independent RenderBackend library. Core consumers can load/evaluate it;
all 27 embedded default RGB coefficients are checked against the packaged HDR
within 1e-6. Vulkan retains its configurable HDR path and native error boundary.
Metal's shared Forward shader now consumes those default coefficients and applies
Vulkan's Reinhard compression before linear RGBA8 output. Its internal host/MSL
material block grows from 48 to 192 bytes with size/offset assertions; the public
Metal options remain unchanged. Custom Vulkan environments are outside the
default-output comparison scope.

Native fixtures add +Y, -Y and +X normal-only environment samples. The Metal
analytic oracle and host fixtures now require white OFF headroom. Dark
environment-only channels may quantize to zero without allowing saturation.
Reports identify `forward-sh-l2-reinhard/v1`; the offline backend comparator
requires 20 native center pairs within 1/255 and optionally 24 same-presentation
host pairs within 2/255. It rejects stale profiles, missing/duplicate phases,
invalid RGB, saturation, uploads and pipeline creation. Four GPU-free boundary
tests cover acceptance/rejection; they are not backend execution evidence.

Base is `89389b6` plus the `codex/forward-output-parity` changes. Windows Release
validation uses MSVC 19.51.36256, NVIDIA RTX A5000/driver 597.16, Vulkan SDK
1.4.350.0, Slang 2026.8 and the existing assembled OpenUSD 26.08 SDK. The optional
Kitchen_set stage contains 1,788 meshes. Commands below run from a VS 2026
developer environment; the existing Vulkan and MaterialX build directories were
rebuilt before their tests.

```powershell
cmake --preset core -B build/release-v0.16.2-core -G "Visual Studio 18 2026" -A x64
cmake --build build/release-v0.16.2-core --config Release --parallel 4
ctest --test-dir build/release-v0.16.2-core -C Release --output-on-failure --no-tests=error --output-junit core-tests.xml

$env:VK_LAYER_PATH='C:/VulkanSDK/1.4.350.0/Bin'
ctest --test-dir build/forward-hgi-ninja -C Release -R '^merlin-(environment-lighting|shader-abi|vulkan-material-resources|hydra2-forward-(lighting|motion|navigation|scene).*|install-consumer|vulkan-install-runtime|hydra2-distant-light|forward-lighting)$' --output-on-failure --no-tests=error --output-junit forward-output-tests.xml
ctest --test-dir build/forward-hgi-ninja -C Release -R '^merlin-(vulkan-material-resources|hydra2-forward-lighting-native-comparison|install-consumer|vulkan-install-runtime|environment-lighting|shader-abi|forward-backend-comparison)$' --output-on-failure --no-tests=error --output-junit forward-output-final-tests.xml
ctest --test-dir build/mesh-materialx-validation -C Release -R '^merlin-vulkan-generated-material$' --output-on-failure --no-tests=error --output-junit forward-output-generated-tests.xml
python -B tests/forward_backend_comparison_test.py
```

Core passes 23/23, the final Vulkan/native/install selection passes 8/8, and
generated MaterialX compilation/runtime passes 4/4; no final tests skip. The
earlier 20-case Vulkan selection passed all 12 lighting/motion/navigation/scene
host cases but failed native material and install-consumer cases, preventing
their two dependent comparisons/runtimes. An old 1.3 validation-layer path
produced a warning; a valid dark environment channel hit the former positive
RGB bound; and install-consumer compilation lacked the VS developer environment.
The final rerun uses the 1.4 layer, the environment-only zero allowance and the
developer environment. Historical failed logs are retained separately from the
successful final JUnit reports.

All 12 native/Tier 0 linear center pairs have zero observed error. Handwritten
and generated Vulkan materials match at all 20 centers, including the new SH
directions. Tier 0/HgiVulkan comparisons match all 25 lighting, 393 sweep and
433 Qt navigation images exactly. The 649 Kitchen images pass unchanged
tolerances: maximum changed-pixel fraction `4.970961301066271e-5` and maximum
mean channel error `0.0015099294951988799`. Each host retains exact settled/replay
and restored-image gates, zero steady geometry uploads/pipeline creation and
clean diagnostics; these bounded capture tests do not measure interactive timing.

The final Metal fixture C++ source also compiles under MSVC, which verifies
portable source syntax only. Metal backend/MSL compilation, Debug/Release Apple
GPU native execution, refreshed Tier 0/HgiMetal lighting/sweep/navigation and
actual independent Vulkan/Metal report comparison remain pending. Earlier
Apple M3 evidence below predates this shader change and cannot satisfy those
gates. No remote Mac operation, version bump, release tag or parity support
claim is part of this change; v0.16.2 remains open.

## Metal Forward host lighting and navigation — 2026-10-11

Extended the existing Forward fixtures to Metal native/Tier 0 center comparison
and independent Tier 0/HgiMetal lighting, first-frame camera sweep and Qt
tumble/truck/zoom image comparison. Base is `8dac646` plus working-tree changes.
Local Release validation uses Apple M3, macOS 15.7.9, AppleClang 17,
Slang 2026.8 and the existing OpenUSD 26.08 package.

The installed plugin now supports
`MERLIN_HYDRA2_DISABLE_HGI_METAL_BRIDGE=1` at delegate creation. Tier 0
fixtures set this explicitly; HgiMetal cases require GPU copy and fail on
fallback. This corrects the previously misleading Metal `tier0` test name
when the bridge was built. Baseline counters prove four CPU AOV readbacks for
Tier 0 and one coverage-depth readback for HgiMetal. Every focused center
requires headroom except white OFF, which must exactly match the current
uncompressed `[255, 255, 255]` diagnostic response in linear and sRGB output.

Validation commands:

```sh
cmake -S . -B build/metal-hydra \
  -DMERLIN_SLANGC_EXECUTABLE=/tmp/merlin-forward-slang/bin/slangc
cmake --build build/metal-hydra --parallel 4
ctest --test-dir build/metal-hydra --output-on-failure --no-tests=error \
  --output-junit forward-host-tests.xml \
  -R '^merlin-(hydra2-(forward-(lighting|motion|navigation).*|install-discovery|hgi-metal-aov)|metal-forward-lighting|backend-boundaries|install-consumer|metal-install-runtime)$'
cmake -S . -B build/metal-hydra-tier0 \
  -DMERLIN_ENABLE_HGI_METAL_BRIDGE=OFF \
  -DMERLIN_SLANGC_EXECUTABLE=/tmp/merlin-forward-slang/bin/slangc
cmake --build build/metal-hydra-tier0 --parallel 4
ctest --test-dir build/metal-hydra-tier0 --output-on-failure --no-tests=error \
  --output-junit forward-host-tests.xml \
  -R '^merlin-(hydra2-forward-lighting.*|metal-forward-lighting)$'
```

The bridge-enabled final selection passes 16/16, including native/AOV,
installed discovery/consumer/runtime and backend boundaries. All 12 native/host
center pairs and all 851 host image pairs (25 lighting, 393 sweep and 433 Qt
navigation) have zero observed channel error. Each presentation path passes
256 immediate sweep and 192 immediate Qt captures with exact settled-reference
and restored-image checks, zero geometry fetch/upload and pipeline creation,
and zero validation messages. The CPU lighting/Hydra/consumer selection passes
6/6. The bridge-disabled build passes its native/Tier 0 lighting selection 3/3;
no final tests are skipped. Negative comparator checks accept a one-step difference and reject
two-step differences, wrong backends and missing phases.

Host runs enable Metal API validation. Enabling shader instrumentation for the
entire usdview process failed OpenUSD display pipeline creation and timed out;
that attempted selection was interrupted. The final host runner explicitly
disables shader instrumentation; native Metal and AOV gates separately retain
shader validation. GPU/window execution requires access outside the restricted
sandbox. Existing aggregate-initializer, Metal deprecation, Hydra switch/unused
and duplicate-library warnings remain; this is not warning-free build evidence.

JUnit remains in each build directory. Host PNG/JSON/log/Chrome-trace artifacts
live under `adapters/merlin-hydra2/forward-*-install`, with comparison reports
alongside them; native PPM/JSON artifacts remain under `tests/forward-images-metal`.
Metal Kitchen, generated Metal material ingestion, unrestricted navigation,
other GPUs/SDKs, cross-backend output alignment and timing remain unverified.

## Native Metal Forward lighting — 2026-10-11

Added the independent `merlin-metal-forward-lighting` GPU gate and archived
its `tests/forward-images-metal` artifacts in scheduled Metal capability CI.
Local validation uses Apple M3 (10 GPU cores), macOS 15.7.9, AppleClang 17,
Xcode 16.4 offline Metal tools and the SHA-256-pinned Slang 2026.8 arm64 archive
(`13949e0fc81f5c0bcde9a195190706740f1cc77af9c558f9f1b598e9bea3c606`).
Base is `75f7186` plus working-tree changes. Both builds disable Vulkan, Hydra,
MaterialX and the viewport; no OpenUSD runtime participates. No release or push
was performed.

Color/white patches each exercise 19 phases with an independent one-step
analytic center tolerance, three exact repeated AOV frames per phase, exact
camera return and fallback recovery, stable-handle selection/table compaction,
retained snapshots, extreme/degenerate axes and six rejected energy/color
inputs. Frame contexts are warmed before the zero-upload/allocation/pipeline
gates. CTest enables `MTL_DEBUG_LAYER=1` and `MTL_SHADER_VALIDATION=1`; native
device execution requires access outside the restricted sandbox.

Validation commands:

```sh
cmake --preset metal -B build/metal-forward-lighting -G Ninja \
  -DMERLIN_SLANGC_EXECUTABLE=/tmp/merlin-forward-slang/bin/slangc \
  -DMERLIN_BUILD_VIEWPORT=OFF
cmake --build build/metal-forward-lighting --parallel 4
ctest --test-dir build/metal-forward-lighting --output-on-failure \
  --no-tests=error --output-junit metal-tests.xml
cmake -S . -B build/metal-forward-lighting-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DMERLIN_ENABLE_VULKAN=OFF \
  -DMERLIN_ENABLE_METAL=ON -DMERLIN_BUILD_VIEWPORT=OFF \
  -DMERLIN_SLANGC_EXECUTABLE=/tmp/merlin-forward-slang/bin/slangc
cmake --build build/metal-forward-lighting-debug --parallel 4 --target \
  merlin-metal-forward-lighting-tests merlin-metal-backend-tests \
  merlin-forward-lighting-tests
ctest --test-dir build/metal-forward-lighting-debug --output-on-failure \
  -R '^merlin-(metal-forward-lighting|metal-backend|forward-lighting)$' \
  --no-tests=error --output-junit forward-lighting-tests.xml
```

Release passes 31/31, including Metal Gaussian/ABI/residency and installed
consumer/runtime regressions. Focused Debug passes 3/3; Core Release separately
passes 21/21. No tests are skipped. All 38 center samples have zero observed
analytic error; all 38 PPM images and both reports match exactly between Debug
and Release. Repeated/restored AOVs are exact, edit/static upload/allocation/
pipeline counters are zero and validation messages are zero. White OFF remains
255 under the existing Metal output profile; ON, rotated ON and zero energy
centers are 108, 98 and 38. This verifies the declared native diagnostic profile,
not host transfer functions, generated Metal materials, Kitchen/navigation,
cross-backend output parity or timing. Existing aggregate-initializer, Metal
`fastMathEnabled` deprecation and generated-MSL warnings remain in build logs;
this is not warning-free build evidence.

Local logs are `/tmp/merlin-forward-metal-{build,ctest}.log` and
`/tmp/merlin-forward-metal-debug-{configure,build,ctest}.log`; JUnit and
PPM/JSON artifacts remain in their build directories. Completed native Metal
selection validation is removed from current work; Vulkan/Metal lighting and
output alignment remains incomplete.

## Forward Kitchen starting viewpoints — 2026-10-11

Expanded the opt-in external scene gate from one frame-all view to three
independently derived free-camera poses: `full`, `quarter` (+45-degree yaw,
-15-degree pitch, 0.8 distance scale), and `opposite` (-45-degree yaw,
+15-degree pitch, 0.65 distance scale). Every pose runs Camera Light ON/OFF,
linear/sRGB and the eight-step Qt tumble/truck/zoom replay. Initial camera
transforms and recipes are recorded in `merlin-usdview-forward-scene/v2`; the
comparison rejects missing/reordered viewpoint captures or mismatched inputs.
The two additional views must visibly differ from each other and the full view.
Camera restoration, one-render exact settled-reference equality, zero geometry
fetch/upload, zero pipeline creation and clean validation retain their gates.

This fixture contains 288 immediate captures per presentation path and 649
Tier 0/HgiVulkan image comparisons. It uses the same locally supplied Kitchen
asset and assembled RTX A5000/OpenUSD 26.08 environment recorded below. Relative
camera offsets do not establish interior coverage, unrestricted navigation rate,
OpenUSD 26.05, Metal or broader lighting quality.

Initial `ctest --test-dir build/forward-hgi-ninja -C Release -R
'^merlin-hydra2-forward-scene' --output-on-failure` passes 3/3. Both paths pass
all 288 exact immediate/settled-reference captures with 1,788 draws, zero geometry
fetch/upload, zero pipeline creation and zero diagnostics/validation messages.
All 649 comparisons pass the existing bounds: maximum changed-pixel fraction
`0.00004970961301066271` (six pixels, about 0.005%), maximum mean-channel error
`0.0018268282781418546`. Tier 0 minimum coverage across the three views is
36,186 pixels. A stored-PNG saturation peak contains 17 pixels, all with alpha
178/255 in the inspected OFF/sRGB opposite-view truck capture. This is not proof
of displayed-color clipping. Large host traces and reports increased validation
overhead; the CMake Hgi gate now extracts each phase once before checking its
stages, retaining all existing transfer and availability assertions.

Final Release validation, including the recorded starting-camera assertion and
phase-local CMake checks, passes 19/19:

```powershell
ctest --test-dir build/forward-hgi-ninja -C Release `
  -R '^merlin-(hydra2-forward-(lighting|motion|navigation|scene).*|install-consumer|vulkan-install-runtime|forward-lighting|hydra2-distant-light|hydra-performance-report)$' `
  --output-on-failure
```

The selection includes the native material fixture, existing lighting/motion/
navigation comparisons, Core/Hydra lighting contracts, performance-report
contracts and installed Core/Vulkan consumers/runtime. Both scene paths again
pass all 288 exact captures. Final scene presentation comparison covers 649
images with maximum changed-pixel fraction `0.00004142467750888559` (five pixels,
about 0.0041%), maximum mean-channel error `0.0019738858832983987` and maximum
individual channel error 169. Sparse differences pass the aggregate bounds;
they do not establish exact presentation parity. The 17-pixel stored-PNG
saturation peak remains unchanged. Incremental Release configure/build, Python
syntax checks and `git diff --check` pass. The final local CTest log is preserved
at `build/forward-viewpoints-final-tests.log`.

## Forward external Kitchen navigation — 2026-10-11

Added opt-in `merlin-hydra2-forward-scene-{tier0,hgi-vulkan,comparison}` gates,
configured with `MERLIN_FORWARD_SCENE`. The stage opens directly; geometry,
materials, transforms, visibility and up axis remain authored. The fixture frames
the whole scene and isolates the host camera light by disabling authored lights.
Qt Alt+mouse tumble/truck/zoom routes reuse the focused navigation contract:
settled references, cloned-state replay, one-render immediate captures and exact
camera/image restoration. Camera Light ON/OFF and linear/sRGB toggles must change
the starting image. Every scene phase after setup forbids geometry fetch/upload
and pipeline creation. Scene identity, coverage, diagnostics, clipping fractions,
images and host traces accompany the independent presentation comparison.

Local validation uses Windows, RTX A5000 (NVIDIA 597.16, device Vulkan 1.4.329),
Release/Ninja, Vulkan SDK 1.4.350.0, Slang 2026.8.x and the assembled OpenUSD 26.08
host used for the focused lighting fixtures.
The locally supplied Pixar `Kitchen_set.usd` has 1,788 meshes, Z up and root-layer
SHA-256 `8f5cd40029d7bbb57b745a181b92e08515829236f9da4c9b2181851c7af5859b`.
That hash does not pin the referenced layers/textures; the asset is not bundled
or downloaded by the test infrastructure.

- The initial independent scene selection passes 3/3. Both presentation paths
  pass 96 immediate captures with exact settled-pose image equality. Captured
  draws remain 1,788; uploads, pipeline creation and validation messages are zero.
  Initial stored-PNG saturated-channel fractions are zero.
- The 217 Tier 0/HgiVulkan image comparisons pass the unchanged 0.25% changed-pixel
  and 0.25 mean-channel bounds. The initial run's maximum changed-pixel fraction
  is `0.000024854806505331357` (about 0.0025%), with maximum mean-channel error
  `0.0010584005103520268`; presentation is within tolerance, not exactly equal.
- HgiVulkan retains GPU copy without color Map or host upload. Baseline readback
  is 482804 bytes versus Tier 0's 1931216 bytes; timing samples are observations.
- Final `ctest --test-dir build/forward-hgi-ninja -C Release -R
  '^merlin-(hydra2-forward-(lighting|motion|navigation|scene).*|install-consumer|vulkan-install-runtime|forward-lighting|hydra2-distant-light)$'
  --output-on-failure` passes 18/18, including the native material fixture.
  The maximum scene changed-pixel fraction is `0.00004970961301066271` (six
  pixels, about 0.005%), maximum mean-channel error is `0.0011578197363733523`,
  and maximum individual channel error is 171. Sparse differences remain within
  the existing aggregate gates; they are not exact presentation parity.
  Both paths still pass all 96 exact first-frame/reference captures.
- The final `clipped_pixel_fraction` reaches `0.000024854806505331357` (three
  stored-PNG pixels), only in Camera Light OFF/sRGB captures. This field counts
  unassociated RGBA8888 RGB equal to 255. The inspected peak pixels are
  `(228,255,255,178)`, `(229,255,255,178)` and `(231,255,255,178)` in RGBA;
  their translucent alpha means this count alone does not establish displayed
  color clipping. Broad image quality remains independently gated.
- Incremental Release build, Python syntax and `git diff --check` pass.

This establishes bounded Kitchen overview navigation on one local host. It does
not establish arbitrary navigation rate, interior/multiple viewpoints, authored
scene-light quality, physically based lighting, OpenUSD 26.05, Metal or generated
material Hydra ingestion. The broader Forward lighting exit remains open.

## Forward Qt mouse navigation — 2026-10-11

Added independent `merlin-hydra2-forward-navigation-{tier0,hgi-vulkan,comparison}`
CTest gates. Qt Alt+left/middle/right mouse events exercise usdview's tumble,
truck and zoom handlers, including button release. Each eight-step route is
captured with settled frames, then replayed from a cloned free-camera state
without event-loop iteration or convergence waits. Both routes must produce
the same camera transforms; every immediate capture must record exactly one
renderer event carrying the camera change and equal its settled image exactly.
Camera restoration must also restore the starting image. The scene declares
a nonzero camera focus distance and a wider lens so pan/dolly are observable.
The Windows GPU workflow selects the gates and archives images, per-frame JSON,
structural counters and host traces. No renderer lighting/output policy changed.

Local evidence uses Windows, RTX A5000, Release/Ninja, Vulkan SDK 1.4.350.0,
Slang 2026.8.x and the same assembled OpenUSD 26.08 SDK/Usdviewq host documented
in the [2026-10-10 first-frame sweep](#forward-first-frame-camera-sweep--2026-10-10).
Both presentation paths complete all 192
immediate captures for color/white, linear/sRGB and Camera Light ON/OFF. Every
capture has exact settled-image equality and color headroom, with zero geometry
fetch/upload, new pipeline creation or Vulkan validation messages.

- `ctest --test-dir build/forward-hgi-ninja -C Release -R
  '^merlin-hydra2-forward-(lighting|motion|navigation)' --output-on-failure`:
  11/11 pass, including the existing lighting/motion gates and native material
  fixture dependency. All 433 navigation comparison images have changed-pixel
  fraction, mean-channel error and maximum-channel error zero.
- HgiVulkan retains GPU copy without color Map or host upload in every captured
  phase. Baseline readback is 482804 bytes versus Tier 0's 1931216 bytes;
  recorded timing samples are observations, not acceptance gates.
- The Release incremental build passes after initializing the MSVC development
  environment and selecting Vulkan SDK 1.4.350.0. The Core lighting, Hydra light
  energy, installed-consumer and installed-runtime selection passes 4/4 after
  that build. Python syntax, workflow actionlint (with the existing custom
  `vulkan-1.4` runner-label warning excluded) and `git diff --check` pass.

These are bounded synchronous Qt event/capture routes, not a frame-rate or
unrestricted user-navigation guarantee. Kitchen, OpenUSD 26.05 host execution,
Metal, generated-material Hydra ingestion and native swapchain output remain
unverified; the broader Forward lighting exit stays open.

## Forward first-frame camera sweep — 2026-10-10

Added independent `merlin-hydra2-forward-motion-{tier0,hgi-vulkan,comparison}`
CTest gates alongside the existing converged lighting fixture. A 17-pose,
0-to-30-degree yaw route advances and returns without idle/convergence frames.
For color/white, linear/sRGB and Camera Light ON/OFF, each framebuffer capture
must record exactly one render carrying the camera edit and exactly equal the
settled image of that pose. The tests retain separate images, per-frame JSON,
structural counters and Chrome traces; the Windows GPU capability workflow
selects and archives them. No renderer lighting or output policy was changed.

- Windows, RTX A5000, Release/Ninja, Vulkan SDK 1.4.350.0 and Slang 2026.8.x.
  This uses the existing OpenUSD 26.08 shared SDK in `build/hydra-ci-check` and
  `build/forward-hgi-ninja`, with a local wrapper importing the matching lookdev
  runtime's Usdviewq host. Hdx/HgiVulkan and renderer dependencies use the shared
  SDK. This assembled host is not an unmodified runtime-package claim.
- `ctest --test-dir build/forward-hgi-ninja -C Release -R
  '^merlin-hydra2-forward-(lighting|motion)' --output-on-failure`: 8/8 pass,
  including the native material fixture dependency and existing lighting gates.
  Both motion hosts pass all 256 immediate captures, including exact first-frame
  versus settled-pose equality and headroom. Geometry fetch/upload, new pipeline
  creation and Vulkan validation messages remain zero throughout the sweep.
- All 393 Tier 0/HgiVulkan images (baseline, 136 settled references, 256 moving
  frames) have changed-pixel fraction, mean-channel error and maximum-channel
  error zero. The bridge checks retain GPU copy without color Map or host upload.
  Baseline CPU readback is 482804 bytes versus Tier 0's 1931216 bytes. Timings are
  observations, not acceptance gates.
- Workflow actionlint and `git diff --check` pass. The custom `vulkan-1.4`
  runner-label warning is excluded from actionlint, as for the existing workflow.

The sweep updates an authored camera between synchronous screenshot operations;
it does not synthesize Qt mouse navigation or prescribe a frame rate. Kitchen,
unrestricted interactive navigation, OpenUSD 26.05 host execution, Metal,
generated-material Hydra ingestion and native swapchain output remain unverified.
The broader Forward lighting exit therefore stays open.

## Forward Camera Light fixtures — 2026-10-10

Moved from the Forward lighting design during the v0.16.x documentation
cleanup; the facts are unchanged.

Local Release validation on RTX A5000/OpenUSD 26.08 passes all five
native/Tier 0/HgiVulkan cases. The 25 presented images (baseline plus 24 fixture
phases) match exactly across Tier 0 and HgiVulkan; all 12 native/host center
comparisons and both color/white generated-material comparisons have zero
observed channel error. The native material run plus its three compilation
fixtures passes 5/5, and the Core lighting/Hydra energy/install-consumer/runtime
selection passes 4/4. These are local fixture results, not Kitchen, OpenUSD 26.05,
Metal, continuous-navigation, or timing guarantees. The separate lookdev SDK's
existing comprehensive smoke fails its authored-normal handedness image check
before reaching any lighting fixture; the independent gate remains usable.

## Forward directional identity and Hydra light energy — 2026-10-10

Implemented the shared single-directional selection/normalization and the
Hydra radiance-to-Lambert conversion described in the
[Forward lighting boundary](../design/forward-lighting.md). Stable light
handles survive dense table compaction. Both backends consume the common
directional result; Metal computes it once per render encoding. The Hydra
adapter converts angle, normalize, exposure and diffuse before committing a
light and rejects an invalid update atomically with named recovery.

- Windows x64, Visual Studio 2026/v143, Release, Vulkan SDK 1.4.350.0 and
  Slang 2026.8: Core passes 21/21 cases, including the shared CPU contract and
  installed consumer. OpenUSD 26.05 and 26.08 each pass all 38 selected
  GPU-free tests without skips, including the new actual Sprim transport
  test, shader/ABI, installed Core/Vulkan consumers and plugin discovery.
- The Vulkan device selection passes 7/7 related cases: shared input,
  shader/GPU Scene ABI, Gaussian raster, resource lifetime/update and material
  images. The light compaction image regression requires exact color/depth/ID
  output, zero geometry upload and no new pipeline. Vulkan material validation
  messages remain zero.
- The Hydra energy test independently integrates radiance over spherical caps
  at 0.53/10/60/180 degrees, checks normalize/exposure/diffuse and delta/zero
  cases, and captures rotation, parameter edits, clean Sync, atomic rejection,
  invalid initial input/retry and removal through the delegate. Both new CPU
  cases are now required by the hosted evidence checker.
- This is local evidence for the new code. The hosted run below predates this
  lighting work. Native Metal compilation/runtime and Camera Light ON/OFF
  Kitchen/host image differentials remain incomplete; the input conversion
  does not establish Vulkan/Metal output parity or the broader Forward exit.

## Hosted Hydra compilation gate — local validation, 2026-10-10

Added an independent Windows 2022 Release workflow for the pinned OpenUSD
26.05/26.08 Vulkan SDK artifacts. Both hosted configurations passed all 36
selected tests without failures or skips in
[run 37973871651](https://github.com/animu-sphere/hydra-merlin/actions/runs/37973871651)
for main commit `5b7754d` on 2026-10-10 (JST). Downloaded JUnit evidence and
successful selection/evidence-check steps confirm the CPU, shader/ABI,
installed consumers and plugin discovery gate. Host/device execution remains
separate. The local implementation history follows.

- Windows x64, Visual Studio 2026 generator with the v143 toolset (MSVC
  19.40.33821), Python 3.13.14, Vulkan SDK 1.4.350.0 and Slang 2026.8:
  both OpenUSD SDKs build Hydra, the native HgiVulkan bridge and shader artifacts.
  Each final GPU-free CTest selection passes 36/36 cases without skips and
  passes the evidence checker. Both selections also pass with Vulkan ICD
  discovery pointed at a nonexistent file. The Core-only configuration passes
  20/20 cases, including installed consumer linking and the Python include
  regression.
- The initial hosted configure failures exposed the 26.05 SDK's exact Python
  3.13.14 requirement and producer Python include directories retained in both
  SDK exports. The workflow now pins that patch; imported target includes are
  rebound after SDK version validation without changing artifact files. A
  configure regression covers an unavailable producer directory. Both SDKs
  build and pass the final selection using a separate consumer header/library
  root; the final hosted rerun also passes both configurations as recorded above.
- The next hosted run reached shader generation and exposed unset script-mode
  policies under CMake 3.31. The manifest script now initializes the project's
  CMake 3.24 policy baseline. CMake 3.31.6 reproduces the original failure and
  regenerates identical manifest contents except for the recorded CMake
  version with the fix.
- Both hosted SDK builds then passed, but CPU/package tests exposed the absent
  Vulkan loader DLL on GPU-free Windows runners. The hosted job now opts into
  a SHA-256-verified LunarG 1.4.350.0 runtime ZIP, adds only its x64 loader path
  and checks DLL loading/entry-point resolution without device creation.
  Capability jobs retain their system loader; no driver is installed.
- Installed plugin discovery uses the package fixture and checks the requested
  resource directory, with ambient plugin discovery paths cleared. Core and
  Vulkan installed consumers link separately from device/render execution.
- The gate disables post-link renderer reports, omits OpenStrata device/render
  validation and excludes the exact `gpu`, `runtime` and `host-smoke` labels.
  The Vulkan offscreen smoke was missing runtime labels; it now has them.
  Nine evidence-checker regressions cover missing/duplicate results, skips,
  failures, accidental device selection and enabled post-link execution.
- Pinned ost 0.23.8 successfully verifies/materializes the cached 26.08 SDK
  without runtime validation. VMA 3.3.0 provisioning works without an existing
  SDK header and rejects a corrupt header cache. Actionlint validates the new
  workflow and the capability workflow (with its existing custom runner label).
  Hardware execution, scheduled Metal capability checks and timing claims
  remain separate from the hosted compilation gate.

## v0.16.x Windows/Linux validation closure

Reactivated the previously deferred Linux Vulkan work and closed the active
follow-up scope on 2026-10-05 with Linux Vulkan coverage,
following the Vulkan 10M color-quality and HgiVulkan readback work below.
The Metal color-tail, macOS Mesh movement, HgiMetal readback and Apple M3 click
coverage have separate accepted records below. Broader GPU/performance and
HgiVulkan Qt click evidence remain incomplete in the next-cycle backlog.
This is a work-scope closure; it does not create a release tag or extend Metal
support claims.

- Ubuntu 26.04 / WSL2 x64, GCC 15.2, Slang 2026.8, LunarG SDK 1.4.350.1,
  Mesa 26.0.3 lavapipe (LLVM 21.1.8), loader 1.4.341 and device API 1.4.335:
  After integrating `b3b1c25`, Debug and Release each pass all 42 CTest cases
  with no skips, including the separate installed Vulkan runtime. Production
  SPIR-V passes `spirv-val --target-env vulkan1.4`. Gaussian CPU/GPU sorted
  and tiled parity, validation, resource lifetime/update, X11 viewport
  reference/resize and build/install consumers all execute on the CPU driver.
- A new hosted Linux Vulkan workflow defines the same Debug/Release checks
  separately from Core/MaterialX generation and hardware capability workflows.
  It records Mesa/driver evidence and rejects missing or skipped required
  runtime cases, a wrong driver/API or disabled validation. A small regression
  suite exercises those false-success cases. Hosted results remain distinct
  from these local captures.
- The first local run exposed a dedicated-memory assumption in the exhaustion
  test: lavapipe counts constructor buffers against its device-local budget.
  The test now leaves one byte beyond measured retained allocations and still
  requires the render-time image denial and unchanged retained memory. The
  adjusted lifetime test and evidence-checker regressions also pass on Windows
  RTX A5000/MSVC Release (2/2 CTest).
- Xvfb initially lacked its shared-library and keyboard-compiler dependencies
  locally. Installing the full distribution packages fixed the environment;
  the final full runs above include successful viewport execution. Existing GCC
  aggregate-initializer warnings are not claimed resolved. Linux native Wayland,
  Hydra hosts, real GPUs and hardware timing gates remain separate work.
- The first hosted build exposed GLFW's default OpenGL header inclusion in
  ImGui's input backend and native presentation. These GLFW includes now use
  `GLFW_INCLUDE_NONE`, so Vulkan/Metal compilation does not require unused
  OpenGL headers. Local final builds deliberately shadow `GL/gl.h` with a
  compile error to catch any residual inclusion. Linux SDK metadata reads
  the version above the architecture directory instead of reporting `x86_64`.

Raw local captures are in `build/lavapipe-debug/`, `build/lavapipe-release/`
and `build/lavapipe-windows-{build,test}.log`; the hosted workflow uploads
JUnit, validation/image artifacts, capabilities and X11 viewport evidence.
## v0.16.x click picking, overlay parity and CI separation

Completed the Apple M3 host and CI-separation slice on 2026-10-05, based on
`ff88c3c` plus the working-tree changes. Linux Vulkan work is deferred at the
user's request. Other Apple GPUs, controlled hardware timing and execution of
the added HgiVulkan click cases remain open; the Windows GPU runner was offline.

- Actual Qt left-button events traverse usdview's narrowed-frustum pick task
  and selection signal. They select `/World/OrientationProbe`, deselect on a
  background click, and select the moved probe after an odd-sized resize.
  Retina logical/physical coordinates are recorded with the selected path.
  Separate assertions prove the selection highlight and real OpenGL axes are
  visible and that deselection restores the unselected image.
- A bridge-disabled Metal build exposed upside-down Tier 0 output and a
  background click hitting an unrelated Mesh. Host projection reflection now
  follows the Hgi render driver independently of native-copy negotiation.
  Both bridge-disabled Tier 0 and HgiMetal pass the complete usdview sequence.
- The regression-only coverage depth readback had suppressed the native depth
  target. HdxAovInputTask returns early when native color is supplied, so it did
  not upload that CPU depth; subsequent OpenGL axis composition lost depth.
  Coverage readback now coexists with all four native AOV exports. Normal
  presentation remains demand-driven; diagnostic tests still read only their
  requested coverage depth. Click/selection phases permit required ID Map but
  continue to reject host upload of native color.
- Apple M3/macOS 15.7.9, AppleClang 17, Slang 2026.8 and OpenUSD 26.08:
  **all 21 Tier 0/HgiMetal Mesh images match exactly**, including prior edits,
  actual click hit/miss, moved/resized selection and visible/hidden axis
  captures. The existing changed-pixel (0.25%) and mean-error (0.25 channel
  units) limits are unchanged. Diagnostic baseline CPU readback remains
  5,158,080/1,289,520 bytes for Tier 0/GPU copy at 597x540; timings are local
  observations, not hardware gates.
- Hosted PR and SDK-release checks exclude only the exact `gpu`, `runtime` and
  `host-smoke` labels, preserving CPU GPU-Scene and GPU-driven contract tests,
  shader/ABI checks, MaterialX generation and package consumers. Installed
  Vulkan/Metal execution now has separate GPU cases with an install fixture.
  The weekly/manual Metal workflow retains Debug/Release runtime JUnit/logs and
  capability skips separately from build support; timings are never universal
  PR gates. Windows manual capability CI includes the installed Vulkan runtime.
- Core CTest passed **17/17**, Metal/Hydra CTest **34/34 without skips**, and
  native viewport/settings CTest **6/6 without skips**. The GPU-free filter is
  also exercised under the filesystem/process sandbox. Explicit SPIR-V
  validation and broader independent Hydra compile coverage remain carry-over
  work rather than newly claimed evidence.

Raw comparison/trace/click reports remain local in
`build/metal-hydra/usdview-metal-comparison.json`,
`build/metal-hydra/adapters/merlin-hydra2/usdview-install/` and the equivalent
`build/metal-hydra-tier0/` tree. Local JUnit results are retained in those build
trees and `build/metal-viewport-followup/` under the report policy.

## v0.16.x Metal quality, host AOVs and native viewport

Completed the locally testable Metal follow-up on 2026-10-05, based on
`589688b` plus the working-tree changes. Apple M3/macOS 15.7.9, OpenUSD 26.08,
Slang 2026.8 and AppleClang 16 were used. This closes the color-tail/larger
capture, Mesh movement and Metal demand-readback implementation items; broader
hardware, controlled timing, actual click picking/overlay coverage and CI
separation remain on the roadmap.

- Metal CPU/GPU sorted streams and tiles now accumulate in RGBA32F and convert
  once to the exported RGBA8 image, with pixel-center ellipse evaluation.
  A closed-form 512-splat low-opacity fixture independently checks the corrected
  reference. Offscreen 65K/1M tests pass the unchanged two-step color and exact
  depth/ID policies; the scale capture has zero color difference. Overflow,
  hidden/removal, mixed Mesh composition, leases and resize also pass.
- API-validated HgiMetal captures use forty warmed samples for each of six
  static/camera CPU/sorted/tiled phases at 597x540. The public 8,192-particle
  corpus has maximum sorted/tiled differences of 1/6 channel units, replacing
  the historical tiled 15-unit tail. The properly framed deterministic 1M scene
  matches exactly in all four final policy comparisons. Every measured GPU
  sample has zero prepared upload/allocation/fallback, zero image readback and
  zero bridge downloads; sorted/tiled control telemetry is 64/108 bytes.
- The generated scale scene lacked extent, so usdview originally displayed a
  small patch. The generator now authors conservative three-sigma bounds; the
  accepted 1M capture covers about 410x410 pixels. Old unframed captures remain
  local as limited evidence. Alternating camera phases end at their common
  reset camera; final images and per-sample counters provide distinct checks.
- Native viewport eight-frame tiled captures at 8,192 and 1M particles have
  maximum 1/255 CPU-reference differences at the physical 1194x1080 Retina
  extent. All eight frames select tile/float rendering, with no overflow or CPU
  fallback. A separate no-capture regression presents eight frames with zero
  image readback and exactly 864 counter bytes. Viewport reports now distinguish
  these bytes and actual path selection; Cocoa dialog parenting builds under ARC.
- HgiMetal copies depth and both ID targets alongside color. Exact current
  non-color Map tests cover motion, odd-sized resize, removal, cache reuse and
  Tier 0 recovery. ID Uint/Sint transfer stays on the GPU; Map owns aligned
  storage. Completion-handler lease release is serialized with backend state.
  Mesh projection reflection now flips front-face winding, and all usdview
  Mesh phases including Hdx selection pass. Regression logging still deliberately
  requests one depth image; normal benchmark frames request none.
- Full Metal/Hydra/native viewport CTest passes **39/39 without skips**, and
  Core CTest passes **17/17**. Offscreen and AOV tests run Metal API and shader
  validation. Large host captures run API validation with shader validation off;
  the shader-instrumented host stalled in Apple OpenGL-driver compilation before
  renderer submission. The failed attempt and stack sample remain local.
- Raster timestamps include final conversion; the retained float attachment
  costs 16 bytes/pixel per frame context. API/shader-instrumented offscreen
  warmed camera GPU medians are sorted/tiled 11.48/7.90 ms at 65K and
  64.77/51.60 ms at 1M; raster medians are 8.45/2.36 and 41.49/11.48 ms.
  These are local observations with unpinned power/clocks and some concurrent
  GPU work, not performance gates or additive stage estimates.

Raw reports/logs remain local in `build/metal-hydra/metal-host-8192-float-api/`,
`build/metal-viewport-followup/metal-host-1m-framed/`, native captures in the latter
build directory, and `docs/reports/2026-10-05-metal-v016-followup.md`.

## v0.16.x HgiVulkan demand-driven depth/ID readback

Completed the Vulkan slice on 2026-10-04, based on `7a85e96` plus the
working-tree change. Bound supported AOVs copy into retained Hgi targets with
completion-owned export leases. Host depth composition consumes its GPU
texture; non-color Map downloads the current target once. New GPU copies and
Tier 0 writes replace that CPU version. Mixed consumers and failed copies
retain eager Tier 0. HgiMetal remains color-only and is still on the roadmap.

- RTX A5000/OpenUSD 26.08/Windows Release/MSVC 19.51: the real HgiVulkan AOV
  test matches current depth/primId/instanceId exactly through motion, resize
  and removal, caches repeated Map, rejects mapped-buffer resize/mutation,
  and exercises Tier 0 writes. Synchronization validation exposed retained
  staging-write hazards; explicit reuse barriers fix both Hgi Map downloads
  and backend image readback. No device-wide waits were added.
- The 8,192-particle host CTest runs four samples per static/motion policy;
  a separate 1M host capture runs forty per policy. CPU sorted-stream, GPU
  sorted-stream and GPU tiled paths keep all four display images on the GPU:
  every measured sample has zero renderer image readback and zero bridge
  downloads. Final 1M policy images match exactly. Clocks/power remain unpinned;
  this is transfer/correctness evidence, not a universal performance gate.
- Mesh usdview still passes its existing image policy, and an added selection
  phase exercises demand-driven ID Map with validation. Its image comparison
  disables only usdview's subsequent OpenGL axis overlay; the original phases
  and thresholds are unchanged. Regression coverage deliberately reads back
  one depth AOV (1,289,520 bytes at 597x540), versus Tier 0's four AOVs
  (5,158,080 bytes). Normal host benchmarks disable that diagnostic coverage.
- A clean rebuild and all 54 CTest cases pass without skips, including
  source/install consumers, shared shader/ABI checks and Vulkan/Hydra fixtures.
  The first incremental run exposed an obsolete render-settings test object
  after the adapter telemetry layout changed; the clean rebuild resolved it.
  Metal runtime execution and broader actual host picking remain unverified.

Raw reports/logs remain local in `build/hydra-aov-*` and the dated
`docs/reports/2026-10-04-hydra-demand-readback.md` report.

## v0.16.x Vulkan Gaussian float composite and 10M quality closure

Completed the Vulkan color-discrepancy follow-up on 2026-10-04, based on
`b0db2b5` plus the working-tree change. CPU/GPU sorted streams and compute tiles
now use an RGBA32F working attachment and one final conversion to the public
RGBA8 AOV. Fragment ellipse evaluation uses the actual pixel center. Per-splat
UNorm quantization and interpolated quad offsets both contributed to the old
discrepancy; a closed-form 513-particle low-opacity RGBA fixture anchors the
corrected reference independently of GPU path comparisons.

- RTX A5000, driver 597.16, Vulkan SDK 1.4.350.0, Windows Release/MSVC 19.51:
  1M/5M/10M captures at 597x540 use forty warmed samples per static/motion path.
  All twelve final-frame comparisons have exact color, depth, primId and
  instanceId parity. The six-step tiled color bound is unchanged. Separate
  four-sample captures at every scale pass with validation enabled and no
  renderer validation messages.
- Gaussian raster timestamps include the final GPU conversion. At 10M,
  static GPU sorted-stream/tiled raster medians are 37.67/1.59 ms, total GPU
  medians 60.31/57.23 ms, and total frame medians 62.12/59.14 ms. The extra
  float target costs 16 bytes/pixel per frame context before allocation
  alignment. Clocks/power are unpinned; these are observations, not hardware
  timing gates, and stage medians are not additive frame estimates.
- Final CTest passes 53/53 with no skips, including shader/ABI, four-AOV
  Gaussian regression and overflow, completion/lease/resize, GPU-only RGBA8
  export, Mesh/Gaussian usdview, HgiVulkan synchronization/copy and installed
  SDK consumers. Tier 0 and HgiVulkan color-copy PNG bytes match. A separate
  float-composite Vulkan PNG records the intentional reference correction;
  the old shared PNG and host image tolerances are retained.
- Raw accepted, failed and rejected diagnostic reports remain local in
  `build/v016x-tile-quality/`, with the dated local
  `docs/reports/2026-10-04-vulkan-gaussian-tile-quality.md` report. The historical
  v0.16.0 10M 8/10-step failure remains untouched. Metal Gaussian execution and
  its host color-tail investigation remain separate incomplete work.

## v0.16.0 Metal Gaussian tile raster and Apple M3 scale check

Connected the tiled request to the native Metal renderer on 2026-09-30. The
same retaining command now performs sorted-record gather, tile pair count and
prefix scan, pair emit, stable tile-key radix sort, ranges and selection. A
successful selection skips the indirect sorted draw and composites into the
opaque Mesh color/ID targets; pair overflow or a clamped record retains the
complete sorted draw without a CPU-visible scheduling dependency. Tiled Prefer
uses GPU sorted-stream fallback if tile allocation is unsupported; Tiled Require
reports Unsupported for that condition. An explicit pair capacity supports
deterministic overflow checks.

- Release/AppleClang 17, Xcode 16.4, Slang 2026.8, macOS 15.7.9 and Apple M3
  were used at 512x512, 65,536 and 1,048,576 deterministic degree-0 particles.
  The source checkout was based on `3d5d015` with these changes uncommitted.
  `merlin-metal-gaussian-tests --tile-scale` captured cold plus five camera
  warmups and five measured camera frames per path with four AOVs requested.
  Every tiled frame selected compute raster. Color differed by at most 2/255
  per RGBA8 channel; depth and both ID
  AOVs matched GPU sorted-stream exactly. The image/overflow renderer test ran
  with Metal validation enabled. A separate 300-particle/256-pair test forced
  overflow and matched every sorted-stream AOV byte exactly.
  Metal API Validation renderer tests also cover tiled opaque Mesh depth,
  visibility/removal, empty and all-rejected frames, plus cold/warm Prefer
  fallback for an unsupported explicit capacity.
- Camera-frame medians (five measured samples, ms) at 65K: sorted GPU execution
  3.93, raster 2.15; tiled GPU execution 4.29, tile work 0.86, compute raster
  0.92. At 1M: sorted GPU execution 28.77, raster 12.56; tiled GPU execution
  35.10, tile work 11.34, compute raster 7.18. The tile raster stage is cheaper
  at both sizes, but binning and sorting outweigh the saving on these scenes.
  These are local samples with unpinned clocks/power, not a universal
  performance claim. Wall medians with
  four-AOV readback were 4.86/5.22 ms at 65K and 30.63/36.64 ms at 1M
  (sorted/tiled). Raw CSV remains local under the [report policy](README.md).
- A subsequent same-day HgiMetal GPU-copy/usdview run on the public
  8,192-particle corpus selected tiled raster
  in every measured frame, with 14,169–14,231 requested pairs below the 65,536
  capacity, zero overflow/fallback and zero warmed uploads/allocations. Four
  samples per static and alternating-camera phase passed the host image policy:
  tiled versus CPU had maximum RGBA8 channel difference 15, with only 0.0183%
  of pixels above the six-unit per-channel threshold and mean channel error
  0.0172. This measured tail exceeds the offscreen degree-0 two-unit bound;
  it remains a quality/tuning target. Camera-phase median GPU execution was
  3.45 ms tiled versus 2.79 ms sorted; tile work took 0.42 ms and compute raster
  1.43 ms. A separate two-sample HgiMetal tile run passed with Metal API and
  GPU order/pair validation enabled. The four timing samples are directional
  evidence only. HgiMetal tiled 1M,
  native viewport captures, other Apple GPU models and scene tuning remain
  open. Earlier HgiMetal comparisons below record the former sorted-stream
  fallback and remain valid historical evidence.

## v0.16.0 Metal Gaussian host validation and stage timestamps

Completed controlled HgiMetal sorted-stream comparisons and device stage
sampling on 2026-09-30. Phase 3 tile raster and broader hardware evidence
remain open; a tiled request in `Prefer` is explicitly counted as a sorted-stream
fallback.

- Release/AppleClang 17, Xcode 16.4, Slang 2026.8, OpenUSD 26.08,
  macOS 15.7.9 and Apple M3 were used with 597x540 HgiMetal GPU-copy output.
  The public 8,192-particle degree-3 corpus has 40 warmed samples per static
  and alternating-camera phase; the generated degree-0 1M scene has 20.
  Each capture records the scene, runtime config and installed renderer hashes,
  policy, image comparison and per-sample counters. Validation was off for
  timing; a separate four-sample HgiMetal host comparison and the Metal GPU
  image, residency and compute tests pass with validation enabled.
- Four GPU-versus-CPU host screenshots per corpus pass: maximum RGBA8 channel
  difference is 1 on 8,192 particles and 0 on 1M, with zero pixels above the
  sorted-stream two-step threshold. Every GPU camera sample has zero CPU
  Gaussian preparation, zero attribute/prepared upload and zero allocation.
  HgiMetal copies color on the GPU and reads back three other AOVs in one map:
  3,868,560 image bytes at this extent, plus 64 bytes of post-completion
  counters on the GPU path. Direct sharing is still unavailable.
- Apple stage-boundary counter samples now report preparation including scratch
  clear/key generation, radix sort including gather, and an isolated Gaussian
  render pass. On the 1M moving phase their medians are 2.30, 12.33 and
  99.86 ms, with 114.81 ms command-buffer GPU execution. The CPU reference
  moving phase spends 66.68 ms in CPU preparation, uploads a 52 MB prepared
  stream and has a 100.96 ms GPU execution median. On this corpus the GPU
  path removes CPU traversal/upload but does not improve device raster cost;
  static CPU cache remains cheaper. The render-pass sample includes its
  load/store overhead, and stage medians are not additive frame estimates.
- The Metal/Hydra CTest run passed 31/32 cases. The remaining Mesh usdview
  smoke fails an image movement assertion in the same way on an isolated
  build of the unmodified `2cabe45` commit; it does not exercise Gaussian
  rendering. This pre-existing host test gap is separate from the passing
  Gaussian host captures.
- The Phase 3 Metal tile shaders compile into the packaged metallib. On Apple
  M3, every tile pipeline is created and a two-tile fixture passes GPU
  count/emit/ranges/verification plus compute raster color/ID checks under
  Metal API validation. Its known prefix and ordered pairs are supplied by
  the test; the renderer's frame-wide scan/sort, GPU overflow choice and
  native tiled mode remain to be connected and compared at scale.

Raw captures remain local under the [report policy](README.md). Reproduce the
same-runtime HgiMetal captures with the [Metal host commands](../guides/benchmarking.md#metal-hgimetal-host-comparison).

## v0.16.0 Vulkan Gaussian and host comparisons

Completed the Vulkan Gaussian/host measurement work on 2026-09-30. The harness
records image failures as failures; the 10M tiled color discrepancy and the
overall v0.16.0 exit criteria remain open.

- Release/MSVC 19.51, RTX A5000 driver 597.16, 597x540 and 40 warmed samples per
  phase cover deterministic degree-0 1M/5M/10M particles. CPU, GPU sorted-stream
  and GPU tiled replay the same camera sequence. GPU preparation, sort, tile
  binning and raster use device timestamps; every measured GPU frame skips CPU
  preparation with zero source/prepared uploads, allocation and stage fallback.
  Compute descriptors still refresh and are reported. Validation is disabled
  for timing; separate 1M/5M validation captures pass.
- Sorted-stream matches all four CPU AOVs exactly at all three tiers. Tiled
  preserves depth/primId exactly and stays within the established 1% depth-tied
  particle-ID allowance. Maximum RGBA8 error is 3 at 1M and 5 at 5M; 10M reaches
  8 static/10 moving against the six-step bound and returns failure with its
  complete report. Its timings are diagnostic, not acceptance evidence.
- Moving CPU preparation medians are 113.93/598.50/1311.91 ms at 1M/5M/10M;
  GPU preparation is 0.267/1.275/2.671 ms on sorted-stream. Sorted-stream total
  frame medians are 5.86/26.17/45.82 ms, including four-AOV CPU readback.
  Static cached CPU can be cheaper than tiled recomputation at 1M. Clocks and
  power are unpinned, so these serialized local observations are not timing gates.
- Paired usdview captures use the same OpenUSD Vulkan runtime for HgiGL Tier 0
  and HgiVulkan GPU copy, the 8,192-particle degree-3 corpus and deterministic
  1M scene, six static/motion policy phases and 40 samples each. All twelve
  cross-host phase images match exactly. Every GPU-copy frame reads/maps three
  depth/ID AOVs instead of four: 3,868,560 versus 5,158,080 bytes, saving
  1,289,520 bytes (25%). Color copy has no coarse wait; at most one lease is
  pending. Direct share remains rejected as `public-texture-import-unavailable`.
  Host camera framing differs from the headless experiment. Host copy/present
  scopes are CPU trace durations, not GPU copy or end-to-end display timings.
- The public artifact is
  `oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev:26.08-vulkan-windows-x86_64`,
  OCI digest `sha256:21cb5fe4c725c9918f6b18fe79b957cfec9d6032e3a40e2e8290ed2dcb70331f`,
  archive digest `sha256:03c5a8edcf9f362bebf9d84afd53f4e8e84b24edfa333ad375b0871a1feae463`.
  OST verifies its SBOM/provenance and installs it into an isolated local SDK;
  hdMerlin is rebuilt against that SDK.
- Hgi synchronization validation exposed overlapping transfer writes to the
  tiled verification record count. An explicit transfer-to-transfer buffer
  dependency fixes it. The new install-tree host benchmark checks all six
  policies with synchronization validation; related Vulkan/Hgi/image/report/
  install-consumer tests pass. Fifteen focused tests also pass on the prior
  GL lookdev SDK.

Raw reports, traces, images and the dated report remain local per the
[report policy](README.md). Reproduce them with the
[Gaussian comparison commands](../guides/benchmarking.md#gaussian-comparisons).
Metal host comparisons and stage timestamps are recorded above; tile raster
remains open. These Vulkan results do not extend their support claim to Metal.

## v0.16.0 Vulkan Mesh scaling validation

Validated the supported Mesh submission and generated-material fallback boundary
on 2026-09-28. This completes the Mesh validation work item; remaining Gaussian
acceptance issues and the overall v0.16.0 exit criteria remain open.

- Eight opt-in configurations cover shared/diverse/textured Mesh, 2/4/8/16
  production vertex-arena blocks, and conventional generated-material execution
  at 1k/10k/100k draws. Diverse fixtures retain 16 triangle/quad resources and
  eight materials; textured fixtures add four images and two samplers.
- Static and camera-motion GPU phases report zero CPU preparation draw visits,
  geometry/texture/GPU Scene uploads, allocations and descriptor writes after
  warming. Per-frame material uniforms still refresh outside the upload counter.
- The correctness gate records 78 exact color/depth/primitive-ID/instance-ID
  comparison sets with rasterized foreground. Textured/arena fixtures also
  compare against an independent Forward renderer without GPU Scene tables.
- Generated artifacts execute conventionally with zero material fallback.
  Required GPU submission rejects; preferred mode records one submission
  fallback. Parameter edits and missing-module/restoration exercise invalidation
  and image recovery. Unique-variant preflight and completed-frame descriptor
  reuse remove warmed preparation traversal and descriptor churn. Conventional
  draw recording remains linear and is excluded from the preparation counter;
  generated bindless/GPU-driven execution remains unsupported.
- All 41 selected source/runtime/install-consumer CTest cases and four actual
  MaterialX compiler/artifact/runtime cases pass. The eight GPU configurations
  pass with validation enabled and zero renderer-owned diagnostic messages.

Local timing used Release/MSVC 19.51, Vulkan SDK 1.4.350.0, an NVIDIA RTX A5000
(driver 597.16), a fixed 256x256 four-AOV target and 30 warmed samples per phase.
Textured static preparation medians were 4.60/5.60/5.45 us at 1k/10k/100k draws;
moving-camera preparation medians were 5.75/5.00/6.20 us. Recording grows with
arena/pipeline batch count (up to 128 batches in the 16-block fixture).

These are serialized, same-device headless observations with clocks and power
unpinned, not universal timing gates, controlled host comparisons, or renderer
before/after measurements. The vertex sweep pads unreferenced vertices while
keeping index geometry in one block; arbitrary index-block packing and growing
material/module counts are outside this evidence. Raw captures remain local per
the [report policy](README.md). Reproduce the correctness gate and timing captures
with the fixtures and commands in the [benchmark guide](../guides/benchmarking.md).

## v0.14.1 Gaussian correctness MVP ✅

- ✅ Added standard Hydra `particleField` ingestion, float/half normalization,
  covariance evaluation, degree-0–3 spherical-harmonic payloads, host-neutral
  revisions, normalized particle ranges, and structured diagnostics without a
  custom USD schema or direct PLY/SPLAT parsing.
- ✅ Added deterministic CPU camera-space preparation, projection, culling,
  stable back-to-front sorting, procedural Vulkan ellipse rasterization,
  authored opacity/SH composition, static cache reuse, and stage telemetry.
- ✅ Added frame-owned packed-stream shadows so localized edits upload only
  changed prepared-instance ranges while reorder/visibility/size changes remain
  correct and completion-safe.
- ✅ Defined Gaussian picking as resource `primId` plus zero-based particle
  `instanceId`; a dedicated ID subpass retains the nearest contributing
  Gaussian without requiring `independentBlend` and preserves uncovered Mesh
  identity.
- ✅ Added the repository-owned CC0 8,192-particle degree-3 USDC corpus and a
  visible 597×540 reference image, with Tier 0 and HgiVulkan usdview comparison
  gates and zero renderer-owned Vulkan validation diagnostics.
- ✅ Captured local native Vulkan viewport evidence for 300 hidden VSync-off
  frames at 597×540: 1,536,743 ns average CPU frame time, 300 presented frames,
  386,856,000 presentation-copy bytes, and zero validation messages.

## v0.14.0 HgiMetal GPU-copy host presentation ✅

- ✅ Added HgiMetal render-driver discovery, Hgi-owned color targets, and
  same-`MTLDevice` GPU copy from leased Merlin color AOVs on validated OpenUSD
  26.05/26.08 packages, while preserving Tier 0 CPU RenderBuffers as the
  universal fallback.
- ✅ Added explicit capability, fallback, target-lifetime, copy, upload,
  completion, and direct-share evaluation telemetry, with completion-safe
  target retirement across resize and driver changes.
- ✅ Kept direct sharing affirmatively gated on device, storage, usage, pixel
  format, queue, completion, retirement, public-import, and implementation
  requirements; validated packages reject unavailable public texture import and
  select GPU copy.
- ✅ Hardened Forward lighting for stable signed normals and camera-light
  contribution without changing the Vulkan projection orientation.

## v0.13.1 HgiVulkan direct-path hardening ✅

- ✅ Added one affirmative direct-share gate covering physical/logical device
  identity, queue ownership, API/extensions, format/usage, sample count,
  tiling, memory constraints, public import and host consumption, completion
  retention, resize retirement, and implementation availability.
- ✅ Added stable per-gate rejection names and evaluation telemetry separately
  from the selected transfer fallback, so rejecting Tier 2 does not misreport a
  supported Tier 1 GPU-copy frame as an operational failure.
- ✅ Added sampled usage plus explicit usage, tiling, device-local memory, and
  exclusive-sharing metadata to exported color images, and made GPU copy
  validate the expanded source contract.
- ✅ Confirmed that OpenUSD 26.05/26.08 public Hgi creates Hgi-owned textures
  and aliases Hgi-owned sources but cannot import a Merlin-owned `VkImage`;
  both packages therefore report `public-texture-import-unavailable` and retain
  GPU copy instead of depending on private Hgi ownership internals.
- ✅ Passed self-hosted GPU capability
  [run 30655056809](https://github.com/animu-sphere/hydra-merlin/actions/runs/30655056809)
  at commit `8a2b4a4`: OpenUSD 26.05/26.08 HgiVulkan, Vulkan 1.4 Debug, and
  Vulkan 1.4 Release all completed successfully, including both 13-phase
  Tier 0/HgiVulkan usdview regressions.

## v0.13.0 HgiVulkan GPU-copy bridge ✅

- ✅ Added public Hydra-driver discovery, Hgi-owned color targets, and selected
  color GPU copy on the validated OpenUSD 26.05 and 26.08 packages while
  retaining Tier 0 CPU RenderBuffers as the universal fallback.
- ✅ Added a borrowed Vulkan 1.3 device/graphics-queue path for HgiVulkan hosts,
  with explicit image layout/ownership metadata and no device- or queue-idle
  wait; Merlin-owned Vulkan remains at the Vulkan 1.4 baseline.
- ✅ Exported selected renderer AOV images through move-only leases that retain
  frame targets through Resolve and return from Hgi command-buffer completion;
  depth and ID AOVs remain on CPU readback.
- ✅ Added structured selection, fallback, copy, byte, completion, and
  coarse-wait telemetry plus fallback coverage for missing, disabled,
  non-Vulkan, swapped, and operationally rejected host paths.
- ✅ Exercised Tier 0 and HgiVulkan through the same 13 scene/camera/material/
  diagnostic/lifetime/resize phases with bounded image differences and
  versioned readback/upload/copy performance evidence.

## v0.12.0 native Metal presentation ✅

- ✅ Added a private Cocoa/GLFW adapter that creates the `CAMetalLayer` while
  `Merlin::Metal` configures its device, pixel format, color space, pacing, and
  drawable pool and retains all command encoding and completion ownership.
- ✅ Added a renderer-owned fullscreen GPU presentation pass from the reference
  RGBA target to BGRA sRGB drawables, including linear sRGB-to-Display P3
  conversion and an explicit rejected boundary for future HDR output.
- ✅ Integrated the official Dear ImGui Metal renderer into the shared
  viewport UI without moving native handles or widget ownership into Core.
- ✅ Added resize-safe drawable extents, frames-in-flight drawable retention,
  vsync and drawable-count policy, presentation timing/copy telemetry, and
  zero-readback normal frames.
- ✅ Made `merlin-viewport` build and package with Metal alone while preserving
  explicit Vulkan selection and Apple automatic Metal preference in combined
  configurations.
- ✅ Exercised hidden compositor-backed Apple GPU presentation, resize,
  validation, exact presented/offscreen reference parity, Metal presentation
  target validation, Display P3 configuration, and explicit HDR rejection in
  Debug and Release test suites.

## v0.11.0 native Metal backend ✅

- ✅ Added the optional `Merlin::Metal` backend with native device/queue,
  renderer-owned runtime MSL compilation, Forward pipelines, depth, offscreen
  targets, and explicit submit/completion/resolve behavior.
- ✅ Consumed the same host-neutral Mesh, instance, camera, texture, sampler,
  basic material, opacity-mask, and render-product records as Vulkan, with
  color, depth, `primId`, and `instanceId` CPU readback.
- ✅ Added heap-backed scene residency, finite generation-checked texture and
  sampler slots, completion-protected reuse, frames-in-flight target/readback
  reuse, argument-buffer tier negotiation, and conventional Forward fallback.
- ✅ Made per-frame argument buffers dirty-only and retained zero target
  allocation and zero table update for a steady snapshot after frame contexts
  are seeded.
- ✅ Added actionable heap/table exhaustion classes and backend-neutral plus
  Metal-specific capacity, residency, allocation, retirement, and argument
  update telemetry.
- ✅ Exercised textured output, depth/picking identity, alpha-mask discard,
  replacement under stable slots, install-tree consumption, and runtime command
  completion on Apple Silicon; hosted macOS Debug/Release jobs retain
  compile/package evidence.

## v0.10.0 MaterialX shader-generation boundary ✅

- ✅ Generated the accepted constants, image/UV0/world-normal,
  add/multiply/mix, and minimum Standard Surface slice as deterministic,
  pass-neutral Slang material functions.
- ✅ Kept topology, parameter state, resource assignments, and target artifacts
  separately identified and verified the common ABI against SPIR-V and Metal
  reflection.
- ✅ Executed parameter and texture/sampler modules in renderer-owned Vulkan
  Forward with per-module descriptor/pipeline layouts, pipeline reuse across
  value and texture-content edits, and structured artifact/resource fallback.
- ✅ Added GPU image evidence for textured Standard Surface execution and
  missing-resource recovery without changing depth, picking, lighting, or AOV
  ownership.
- ✅ Serialized generated draw/fallback evidence through benchmark,
  renderer-report, native viewport, and Hydra regression reports.
- ✅ Retained and installed the accepted generated Slang, SPIR-V, Metal-target,
  and reflection artifacts under `shaders/v2/materialx`.

## Renderer foundation ✅

- ✅ Added the handle-based, host-neutral `RenderWorld` scene model.
- ✅ Added deterministic draw extraction without OpenUSD, Hydra, Vulkan, Qt, or
  DCC SDK types in the Core public API.
- ✅ Added a persistent Vulkan offscreen renderer with color/depth CPU readback,
  multiple frame contexts, revision-based scene upload, and one completion
  value for both render products.
- ✅ Added the opt-in Hydra 2 adapter with mesh topology, transform, visibility,
  camera synchronization, adapter-owned USD-path mapping, CPU RenderBuffers,
  and a Vulkan-backed render pass.
- ✅ Added deterministic Core, RenderBuffer, Vulkan offscreen, validation, and
  install-tree usdview stable-update tests.

## Vulkan 1.4 baseline ✅

- ✅ Made Vulkan 1.4 the minimum source-build, installed-package, loader, and
  physical-device API contract.
- ✅ Required a Vulkan 1.4-capable graphics queue and `glslc` at build time.
- ✅ Kept renderer-owned validation and performance warnings as failures while
  separating unrelated general loader or host diagnostics.
- ✅ Added versioned JSON evidence for SDK/header, loader, selected device,
  driver, API, timeline semaphore, and validation state.
- ✅ Retained the JSON evidence and render logs/images as capability-workflow
  artifacts.

## Reproducible CI and package baseline ✅

- ✅ Added Windows and Linux Core-only Debug and Release CI.
- ✅ Exercised source tests and the isolated install-tree consumer in hosted CI.
- ✅ Split hosted Core, Vulkan/headless, and OpenUSD/Hydra work by required
  capability, with explicit skip semantics for optional capabilities.
- ✅ Added a manually dispatched Windows capability workflow with separate
  headless and Hydra jobs and a `vulkan-1.4` runner-label contract.
- ✅ Pinned GitHub Actions, the LunarG Vulkan SDK download checksum, the
  OpenStrata CLI version, and the Animusphere OpenUSD runtime artifact digest.
- ✅ Kept assertion-based tests active in Release configurations and cancelled
  superseded Core CI runs per ref.
- ✅ Installed versioned CMake package files and exported `Merlin::RenderWorld`,
  `Merlin::RenderExtraction`, and optional `Merlin::Vulkan` targets.
- ✅ Defined Headless, benchmark, and Hydra as runtime-only install products so
  OpenUSD stays out of the exported Core/Vulkan dependency graph.
- ✅ Added versioned JSON dependency/package metadata to configured builds,
  install prefixes, and release archives.
- ✅ Added stable SemVer tag-driven Windows/Linux Core SDK release automation
  with project-version validation and SHA-256 checksum assets.
- ✅ Covered Vulkan/headless Debug and Release configurations in the manually
  dispatched capability workflow.

The capability workflow and its evidence contract are complete. Enrolling a
repository-scoped GPU runner for continuous execution remains in the
[backlog](../roadmap/backlog.md#cross-cutting-planned-work).

## Public project baseline ✅

- ✅ Published the Apache License 2.0 text.
- ✅ Added contribution, security, and changelog policies.
- ✅ Added build/install, CMake package, support-matrix, and renderer
  architecture documentation.
- ✅ Documented the intentionally unavailable MaterialX, advanced viewport, and
  low-copy GPU interop features for v0.1.0.

## Measurement baseline ✅

- ✅ Added `merlin-benchmark` with a versioned, fixed-order JSON schema and
  commit, build type, compiler, OS, GPU/driver, Vulkan API, and resolution
  metadata.
- ✅ Added CPU scopes for scene update, extraction, upload, command recording,
  readback, and total frame time.
- ✅ Added per-frame draw/triangle, transfer byte, allocation, pipeline, and
  scene/pipeline cache counters.
- ✅ Added first-frame, steady-state median, and scene-edit baselines with CI
  assertions for static-scene zero-upload/allocation/pipeline behavior.

## MaterialIR and basic shading ✅

- ✅ Added host-neutral material parameter blocks, texture/sampler bindings,
  feature masks, alpha/cutoff and double-sided state, plus independent resource
  revisions and structured extraction fallback records.
- ✅ Added completion-safe Vulkan texture/sampler residency, descriptor updates,
  and shader-module, descriptor-layout, and feature-keyed pipeline caches.
- ✅ Rendered base/vertex color, display opacity, normals, UV image textures,
  directional light, opaque surfaces, and alpha masks through the common
  renderer path; value-only edits reuse pipelines.
- ✅ Added a textured directional-lit headless reference scene and a basic Hydra
  `UsdPreviewSurface`/`UsdUVTexture`/distant-light translation with install-tree
  usdview evidence.

## Performance observability foundation ✅

- ✅ Split GPU scene update, command recording, queue submission, GPU timestamp
  execution, completion wait, and CPU readback; recorded selected AOVs, bytes,
  maps, resolves, descriptor work, allocation bytes, and visible primitives.
- ✅ Upgraded the renderer benchmark to versioned distribution and hitch
  summaries with static, camera, edit, AOV, million-triangle, 10,000-mesh,
  1,000-instance, and 4K fixtures.
- ✅ Added structural comparison reports with limiting-stage identification and
  optional controlled-hardware timing thresholds.
- ✅ Added Hydra Sync/fetch telemetry and combined it with OpenUSD Chrome trace
  scopes for scene-index processing, CPU-to-Hgi upload, composite, and
  presentation in a versioned install-tree report.
- ✅ Gated static and camera-only paths against irrelevant fetch, upload,
  allocation, shader, pipeline, and geometry-cache work, and retained all
  reports in capability CI.

## Incremental Hydra synchronization ✅

- ✅ Retained per-USD-path Hydra topology, points, primvar descriptors and
  values, normalized/indexed primvars, triangulation, packed geometry, material,
  transform, and visibility state across Sync calls.
- ✅ Added locator-aware points, topology, primvar, transform, visibility,
  camera, and material-parameter fast paths with conservative fallback for
  coarse or unavailable dirty information.
- ✅ Preserved distinct source and derived resource revisions plus normalized
  changed vertex/index ranges through RenderWorld, extraction, and Vulkan
  residency; compatible resident revisions receive exact partial uploads and
  incompatible shapes safely fall back to full upload.
- ✅ Added versioned host-neutral `merlin-diagnostic/v1` records with stable
  codes, source paths, dispositions, and recovery actions, bridged to Hydra
  warnings and telemetry.
- ✅ Validated removal/re-addition, malformed-topology rejection and recovery,
  per-phase cache/fetch/rebuild counts, exact changed-byte upload, and zero
  unrelated work through Core, Vulkan, and install-tree usdview regressions.
- ✅ Required and recorded the OpenUSD 26.05 shared SDK for Hydra builds and
  made Release-only MSVC SDK incompatibility fail with an actionable Debug
  diagnostic.
- ✅ Documented the standard OpenUSD `ParticleField3DGaussianSplat` through
  Hydra `particleField` ingestion boundary for the later Gaussian milestone,
  without adding a custom schema or direct PLY/SPLAT parser.

## Persistent snapshot upsert path ✅

- ✅ Replaced vector-per-revision extraction tables with immutable balanced
  storage that shares unchanged records and subtrees across snapshots.
- ✅ Made geometry, material, instance, and light upserts visit and copy only
  changed records; transform edits retain draws and visibility/material-binding
  edits rebuild only their dependent transient draw.
- ✅ Added snapshot visited/copied record, rebuilt-draw, and full-table fallback
  counters to benchmark JSON and Hydra performance events.
- ✅ Covered old-snapshot immutability and record identity sharing, including a
  localized edit in the 10,000-mesh regression fixture.

## Persistent snapshot structural edits ✅

- ✅ Replaced addition/removal full-table fallback with dense append and
  identity-preserving swap removal, updating only draws that reference removed
  or displaced geometry, material, and instance records.
- ✅ Added texture-to-material, sampler-to-material, mesh-to-instance, and
  material-to-instance reverse dependencies so structural binding invalidation
  scales with dependent records instead of the complete scene.
- ✅ Added validated snapshot-local dense indices to resource upsert deltas and
  retained handle-reconciliation compatibility for older snapshots in the
  Vulkan backend.
- ✅ Covered structural work counters, displaced record identity, immutable old
  snapshots, localized texture/sampler invalidation, and Vulkan resource and
  material regressions.

## Million-prim persistent snapshot scaling ✅

- ✅ Replaced linear free-slot scans and quadratic pending-change compaction in
  `RenderWorld` with explicit free-slot reuse and object-kind/handle indexing,
  keeping one-million-prim initial construction practical.
- ✅ Used ordered insertion hints and known dense indices during initial scene
  extraction so sorted resource, dependency, and draw construction avoids
  redundant logarithmic lookups without changing persistent table identity.
- ✅ Added a one-million-prim regression in which 100 transform edits visit and
  copy exactly 100 instance records, rebuild no draws or tables, and retain all
  unaffected record and draw identities.
- ✅ Added shared texture and sampler edits at the same one-million-prim scale;
  each visits and copies exactly its one resource record, rebuilds no draw or
  table, and retains the million instance/draw identities.
- ✅ Added 50 removals plus 50 additions at the same live prim count, covering
  displaced dense indices, identity-preserving swap removal, immutable prior
  snapshots, and bounded structural counters under the existing scale timeout.

## Descriptor-indexing negotiation ✅

- ✅ Probed every descriptor-indexing feature and sampled-image/sampler limit
  required by the planned bindless Forward path and enabled the feature chain
  only when the negotiated tables can be maintained.
- ✅ Added explicit conventional/bindless selection with versioned capability
  output and machine-readable configuration, feature, and limit fallback
  reasons.
- ✅ Covered exact limits, per-stage resource overhead, retained sampler
  allocation overhead, forced conventional configuration, and missing-feature
  fallback without requiring a GPU.

## Bindless resource-table foundation ✅

- ✅ Added finite texture and sampler slot tables with table identity,
  generation-checked handles, deterministic free-list reuse, actionable
  exhaustion errors, and current/peak/retiring/available telemetry.
- ✅ Reserved stable white, black, flat-normal, and error texture indices and
  deduplicated sampler slots by Vulkan-affecting descriptor values while
  excluding debug labels.
- ✅ Delayed slot reuse and generation advancement until the last completion
  value, coalesced dirty descriptor indices, and recorded allocation, reuse,
  update, retirement, collection, exhaustion, stale-generation, reference, and
  deduplication evidence.

## Vulkan bindless residency foundation ✅

- ✅ Connected revisioned Vulkan textures and samplers to the finite logical
  tables so unchanged resources retain indices and changed resources receive
  distinct completion-safe replacement slots.
- ✅ Materialized white, black, flat-normal, and error RGBA8 images, created a
  partially-bound update-after-bind sampled-image/sampler descriptor set, and
  rewrote only dirty elements.
- ✅ Deduplicated Vulkan sampler objects, rewrote collected descriptors to safe
  fallbacks before destroying replaced objects, and reused a slot only after
  its generation advanced at completion.
- ✅ Added bindless per-frame descriptor counters, benchmark residency evidence,
  and a validation-enabled two-frames-in-flight regression covering stable
  use, replacement, collection, fallback rewrite, reuse, and zero steady work.

## Bindless Forward activation ✅

- ✅ Added non-uniform sampled-image and sampler array shaders that consume the
  resident table indices while retaining conventional Forward as a selectable
  feature/limit/configuration fallback.
- ✅ Replaced per-material image descriptors on the bindless path with one
  global update-after-bind resource set and one persistent dynamic-material set
  per frame context, producing zero warmed static descriptor work.
- ✅ Added configurable automatic/conventional/bindless renderer selection,
  packaged both shader ABIs, and validated exact color, depth, primId, and
  instanceId parity on a textured scene.

## Persistent arena and upload telemetry ✅

- ✅ Exposed separate vertex/index arena capacity, resident/peak/free/retiring
  bytes, active/retiring ranges, block growth, completed release counts, free-
  span counts, and largest-free-span fragmentation evidence.
- ✅ Exposed persistently mapped geometry-upload-ring capacity, reservation,
  in-flight/peak bytes and regions, growth, wrap, and retired-buffer evidence.
- ✅ Split per-frame staged payload into vertex, index, and texture bytes,
  recorded aligned ring reservations and stable range reuse, and covered
  initial growth, localized edits, fragmentation recovery, and in-flight
  replacement through Vulkan and benchmark regressions.

## Asynchronous transfer and VRAM budgets ✅

- ✅ Selects a dedicated transfer family when timeline semaphores are available,
  submits geometry and texture uploads independently, and makes graphics wait
  on a separate upload timeline without changing frame completion tokens.
- ✅ Uses concurrent geometry-buffer sharing across queue families and explicit
  transfer-to-graphics ownership/layout transitions for sampled images, with a
  validated single-queue fallback.
- ✅ Probes `VK_EXT_memory_budget` heap capacity/budget/usage, applies a
  configurable renderer device-local limit before allocation, classifies both
  proactive denials and Vulkan OOM as `resource-exhausted`, and retains
  current/peak/allocation/release/exhaustion evidence.
- ✅ Extends capability and benchmark JSON with queue selection, upload timeline,
  ownership-transfer, and VRAM current/peak/capacity evidence; lifetime tests
  cover deterministic configured-limit exhaustion.
- ✅ Exposes descriptor backend/table capacity, VRAM limit, and transfer
  selection through the headless probe; the GPU capability workflow retains
  automatic/forced-conventional metadata plus an expected actionable
  bindless-capacity exhaustion log for every configured profile.
- ✅ Makes headless validation artifacts compare a forced-conventional render
  against the automatically selected bindless render when available, retaining
  exact color, depth, and primId expected/actual/diff images; capability CI now
  runs the resource-update, material, and bindless lifetime regressions too.

## Slang shader and ABI foundation ✅

- ✅ Replaced the conventional and bindless GLSL Forward sources with shared
  Slang modules while retaining the existing Vulkan descriptor negotiation and
  runtime SPIR-V entry points.
- ✅ Pinned Slang 2026.8.x and added dependency-aware SPIR-V and Metal codegen,
  per-target reflection, versioned build/install packaging, and deterministic
  cache keys with source, compiler, profile, capability, matrix-layout,
  optimization, entry-point, permutation, and generator provenance.
- ✅ Extracted stable C++ Forward push-constant, material-uniform, and resource-
  binding ABI declarations; reflected tests fail with actionable field or
  set/binding diagnostics and Core retains only semantic shader capabilities.
- ✅ Declared Metal non-uniform bindless indexing unsupported and selected the
  conventional Forward compile gate without weakening the Vulkan bindless path.
- ✅ Extended forced-conventional versus automatic-path artifacts to exact
  color, depth, primId, and instanceId comparisons, and removed the superseded
  GLSL runtime path.
- ✅ Confirmed the repository-scoped Windows x64 `vulkan-1.4` runner with a
  green Debug/Release Vulkan and OpenUSD 26.05 Hydra
  [capability run](https://github.com/animu-sphere/hydra-merlin/actions/runs/29508228337).
  Release evidence builds the `v0.7.0` tag on the same GPU: structural
  comparison passes with zero regressions, and the 120-frame steady-state GPU
  median moves from 1,231,700 ns to 1,188,085 ns (-3.5%). Raw reports and a
  non-gating 20% timing observation are retained for review.

## Backend-neutral viewport and Vulkan presentation ✅

- ✅ Added `Merlin::RenderBackend` with backend selection/factories,
  renderer-meaning capabilities and limits, logical presentation and completion
  handles, submit/resolve, common timings/counters, and structured errors.
- ✅ Adapted the existing Vulkan renderer and Hydra delegate to that contract
  while keeping Vulkan, Metal, GLFW, and native surface types out of Core and
  concrete backend/window types out of the Hydra public boundary.
- ✅ Added the permanent GLFW-hosted `merlin-viewport` product with
  usdview-style, `upAxis`-aware framing and tumble/track/dolly controls, resize,
  click-triggered ID readback, screenshots, title timing, backend selection,
  benchmark mode, and optional OpenUSD loading through Hydra.
- ✅ Added Vulkan surface/swapchain ownership, FIFO and vsync-off present-mode
  selection, GPU-only color blit into the acquired image, out-of-date/resize
  recovery, and per-swapchain-image completion semaphores.
- ✅ Retained exact viewport/offscreen color and depth parity, zero CPU readback
  on normal presentation frames, resize recreation, presentation-copy bytes,
  validation message counts, and CPU/GPU timing evidence in CTest and
  `merlin.viewport-benchmark/v1` reports.
- ✅ Added Core-only, installed-package, Vulkan viewport, and OpenUSD/Hydra USD
  viewport coverage plus a forbidden concrete-backend type scan.

## MaterialXGenSlang compiler foundation ✅

- ✅ Added the optional `material/merlin-materialx` component and exported
  `Merlin::MaterialX` target, privately linked to the pinned MaterialX 1.39.6
  MaterialXGenSlang implementation and disabled by default.
- ✅ Kept MaterialX SDK types out of the public compiler API and preserved
  Core/Vulkan builds with `MERLIN_ENABLE_MATERIALX=OFF`.
- ✅ Generated a graph-only `evaluateMaterial(MaterialInputs)` Slang function
  without a vertex stage, renderer entry point, AOV output, or lighting block
  for the initial constant, convert, add, multiply, and mix-capable slice.
- ✅ Retained generator/MaterialX provenance, logical input and uniform
  reflection, deterministic generated source, and a SHA-256 identity over the
  canonical input and source.
- ✅ Added actionable invalid-document, missing-library, renderable-selection,
  unsupported-node/output, and generation diagnostics at the integration
  boundary.
- ✅ Compiled one generated module through direct SPIR-V and Metal-target test
  wrappers with target reflection when `slangc` is available, and verified the
  optional installed-package consumer.
- ✅ Added image/UV0/world-normal generation and a renderer-owned minimum
  Standard Surface result for `base`, `base_color`, `metalness`,
  `specular_roughness`, and `normal`, while rejecting explicitly authored
  out-of-scope Standard Surface inputs.
- ✅ Kept topology, parameter, and texture-default identities separate across
  the Standard Surface slice and included portable loaded-library and
  transitive generator-source fingerprints in the module key.
- ✅ Compiled the textured Standard Surface result wrapper from one generated
  source through both SPIR-V and Metal targets without allowing resources to
  leak from the constant-buffer binding.
- ✅ Composed compiler, target, profile, capability, layout, optimization,
  debug, and target-option policy into a Core target-artifact key that keys
  generated and handwritten Slang identically, and made the `shaders/v2`
  manifest record the module sources, module identity, and artifact key that a
  test recomputes through that contract. Handwritten module sources come from
  the depfile the compiler emitted, so an added include cannot slip past the
  key.

This is the foundation stage of the boundary rather than the whole of it. The
common diagnostic/fallback contract, Vulkan Forward execution, and image
evidence that completed it are recorded in the v0.10.0 section above and
released in [v0.10.0](../releases/v0.10.0.md); the accepted
[MaterialXGenSlang policy](../design/materialxgenslang-boundary.md) remains the
authoritative ownership contract.
