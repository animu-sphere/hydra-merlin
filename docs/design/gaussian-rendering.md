# Gaussian rendering design

**Primary backend:** Vulkan first; Metal parity follows
**Scene interface:** Hydra 2 and the standard OpenUSD Gaussian representation

The [Metal execution plan](metal-gaussian-execution.md) records the proposed
Slang migration, GPU implementation order and validation gates for Metal. This
document remains the shared pipeline contract.

## Radiance color space

Merlin treats the RGB result of spherical harmonic evaluation as linear by
default. The OpenUSD coefficients alone do not identify the training color
space. For captures trained on sRGB photographs, enable **Gaussian sRGB
radiance** in usdview, set `merlin:gaussianSrgbRadiance` to `true` in Hydra,
or use `--gaussian-srgb-radiance` in the viewport. Native clients set
`gpu_driven_gaussian.srgb_radiance`. This applies to all splats in the frame,
including CPU-sorted draws. Leave it off for linear input.

With this setting, Merlin blends the evaluated colors and opacities into a
transparent RGBA32F layer using the mesh depth test. Sorted draws, tile
compute and overflow fallback share one resolve. For accumulated premultiplied
RGB `C` and remaining transmittance `T`, the result is
`inverse_sRGB(C) + T * linear_background`. Alpha remains
`(1 - T) + T * background_alpha`. This preserves training against black and
keeps uncovered meshes, depth and picking unchanged. It costs one additional
16-byte-per-pixel target and a compute pass. Vulkan requires RGBA32F blending,
sampling and storage.

For example, `0.5 + 0.28209479 * DC = (0.9, 0.2, 0.1)` at opacity 0.8 over
black gives about `(122, 6, 2)` in the linear RGBA8 AOV. With one host sRGB
encoding, zero exposure adjustment and `merlin:toneMapping` set to `none`,
the display is close to `(184, 41, 20)` subject to 8-bit rounding.

## Principles

Gaussian rendering consumes Hydra primitives, attributes, transforms,
visibility, and dirty state into backend-neutral Gaussian resources. It never
parses PLY, SPLAT, or other external source formats; importers and FileFormat
plugins convert those into standard USD before Hydra.

Mesh and Gaussian paths share camera state, frame scheduling, resource-lifetime
rules, AOV/presentation infrastructure, stable GPU Scene identity, diagnostics,
and backend synchronization conventions. Projection/culling, sorting/binning,
blending/early termination, quality controls, and telemetry remain specialized.

Every advanced path retains a selectable conservative reference. `Reference`
uses CPU sorting or conservative GPU execution for validation; `Exact` permits
only mathematically safe rejection; `Balanced` is the interactive default;
`Aggressive` declares stronger quality trade-offs; and `Auto` selects only
capability- and benchmark-proven variants. No approximation becomes the only
path merely because an API exposes an optimization.

## Pipeline and dependencies

Generation-checked persistent position, covariance, opacity, and
spherical-harmonic ranges share the GPU Scene identity and completion rules.
Transform and visibility revisions update resident metadata without copying
unchanged attributes; exact particle edits copy only affected aspects and
ranges. CPU preparation and sorting remain the deterministic image reference.

The GPU path follows this dependency order:

```text
candidates -> projection -> conservative culling -> compaction -> depth key and bounds
           -> frame-wide GPU radix sort -> Gaussian-tile pairs -> stable tile grouping
           -> tile ranges -> indirect raster
           -> front-to-back accumulation and early termination
```

The path uses deterministic keys, benchmark-selected tile sizes, bounded GPU
submissions, and independently switchable stages. CPU sorting, GPU projection
plus CPU sort, GPU-sorted stream raster, and conservative flat tiling remain
diagnostic fallbacks.
Validation requires reference-tolerance parity, timestamp ranges and observable
candidate/visible/rejected/sorted/pair counts, with no CPU full traversal or
sort during camera movement. A frame drawn from the GPU-sorted stream prepares
the CPU reference only when validation is requested: the GPU stages verify
their own order, keys, pairs, and ranges on the device, the CPU stream adds
only the divergence comparison, and the particle counters come from the GPU
preparation's partition. Frames that draw the CPU-sorted stream prepare it
or reuse a compatible stream under the
[temporal reuse rules](#temporal-gaussian-reuse).

Projection/compaction reads the tightly packed attribute ranges, evaluates
the selected projection and radiance, and retains a sort key with stable
resource/particle identity. A kernel is clipped by its center against the
camera's near plane, as the 3DGS reference and Mesh geometry are. Its
footprint is evaluated at the center, so a kernel between the eye and the near
plane would otherwise cover the view. The far plane keeps a conservative
three-sigma bound. The perspective Jacobian clamps the center to the reference
1.3x guard band in normalized device coordinates, which bounds the footprint
of close off-axis kernels. Reusable frame contexts own the output and
counter-readback resources; completion validates candidate and rejection
partitions before publishing telemetry.

Sort every prepared record of the frame once, before tile pairing. The 64-bit
key is the order-inverted authored sort key in the high
word and a frame-global candidate index in the low word. Resources receive
their index ranges in ascending identity, so the result reproduces the CPU
reference's back-to-front, resource, particle order and never depends on
atomic compaction order. Padding sentinels sort last. The sort is a portable
8-bit LSD radix sort: a digit-major histogram whose single exclusive scan
yields every workgroup's scatter base, a multi-level block scan, and a stable
scatter that ranks equal digits within its workgroup. It uses no subgroup
operations, bindless resources, or forward-progress assumptions, and stays
within four storage-buffer bindings. Passes are skipped only for low-word
bytes the frame's candidate count cannot occupy. A verification kernel checks
strict key order and each key against its record, and accumulates an
order-sensitive identity checksum compared with the CPU reference.
Vulkan timestamps bracket the selected GPU sort, from key generation through
verification and counter readback. The separate sort duration is zero for
fallback or devices without timestamp queries.

Before tile stages exist, the verified order is rasterized directly. A gather
kernel copies the 64-byte prepared record each sorted element names into
raster order, and the thread holding the last real element writes the instance
count of one indirect draw; sentinels sort last, so no atomics are involved.
The procedural color and ID draws read those records with the same shaders and
blend state as the CPU-sorted stream, so the frame uploads no prepared stream
and the image matches the CPU reference whenever the orders match. Resolve
rejects a draw whose instance count differs from the verified sorted count.

Tile pairing sorts only by tile identity with a stable sort, which preserves
the verified depth order within every tile without widening the key. Tiles
are 16x16 pixels. A record covers the tiles of every pixel whose center lies
inside its conservative square, clamped to the viewport; the CPU and GPU
evaluate the same float expressions. Counts become pair offsets through the
sort's block scan, and emission writes record-major pairs whose value is the
record's sorted position, so the unsorted list is already back to front. The
sort's histogram, scan, and stable scatter kernels then run only the passes
the tile grid's index bits need, bounding their input by a device-written
element count instead of sentinel padding. A ranges pass writes each tile's
`[begin, end)` span, cleared to empty beforehand. Pairs live in a fixed
capacity; emission stops at it, so overflow drops the record-major tail and
is reported, never written out of bounds. A per-record limit, the tile count
or less, keeps every pair offset within uint32. Verification checks strict
(tile, record) order, each pair against its record's bounds and limit, and
range membership, and an order-sensitive checksum is compared with a CPU
replay of the same binning and truncation. The CPU-sorted path remains the
image reference, and sorted-stream raster the GPU fallback, when tile stages
are unavailable.

Tile raster runs in compute after the render pass, one 16x16 workgroup per
tile and one thread per pixel, compositing the tile's range front to back:
`C + T * destination` equals the back-to-front "over" blend, and the first
contributing record is the nearest one, which the ID AOVs keep. Batches of
up to 256 records are staged in workgroup memory, within the guaranteed
16 KiB, from the front of the range, and a tile stops once every pixel's
transmittance falls below 1/1024, so what remains changes color by less
than a quarter step. Each record is evaluated with the procedural fragment
stage's cutoffs and the fixed-function state around it: the conservative
square, the three-sigma ellipse, the one-UNorm-step alpha floor, clamping
to [0, 1] before blending, and the LESS_OR_EQUAL Mesh depth test with
clipping to [0, 1]. The color and ID targets become storage images and
depth a sampled image only for requests that may select tile raster.

`gaussian_gpu_tile_saturated_count` counts occupied tiles where every
in-viewport pixel reached the transmittance floor. Its subset
`gaussian_gpu_tile_early_terminated_count` counts tiles that also skipped
at least one remaining batch. Both counters are zero when tile raster
falls back to the sorted stream.

A lost pair would drop a splat from the image, so a single-thread selection
kernel decides on the device after binning: when every requested pair was
stored and no record was clamped, it zeroes the sorted-stream draw's
instance count and publishes the frame for tile raster; otherwise the draws
rasterize the whole sorted stream and the raster dispatch exits. Resolve
fails the frame if that choice disagrees with the binning counts, and
counts overflow fallbacks. Reference parity is a tolerance, not bit equality.
Vulkan CPU/GPU sorted-stream and compute tiles accumulate color in an RGBA32F
working attachment and convert once to the public RGBA8 image. The
[Forward transparency contract](forward-lighting.md#forward-transparency-and-gaussian-composition)
places blended Mesh draws after either Gaussian raster path and before that
conversion. Fragment ellipse evaluation subtracts the flat prepared center
from `SV_Position.xy`, matching
compute's pixel-center evaluation instead of interpolating offsets from
subpixel-snapped quad corners. The old per-splat UNorm blend could stop changing
at low opacity and differed from float tile composition by more than the
six-step bound on dense stacks. The reference image therefore changes to remove
that accumulated quantization error; it is checked against a closed-form
low-opacity composite as well as GPU execution. Early termination and
arithmetic precision still require image tolerances. Depth and primId stay
exact, and the existing bounded particle-ID rim policy remains in force.

CPU and GPU preparation multiply the projected covariance adjugate by one
rounded reciprocal of its determinant. They divide the components directly
when the reciprocal would be subnormal. Sharing the reciprocal reduces
rounding differences at the ellipse cutoff, where a coverage change can
select a different particle ID at the same depth.

The Vulkan working attachment belongs to the frame target and follows its
completion/export-lease, resize, allocation-budget and retirement rules.
Export, host GPU copy, CPU readback and native presentation consume the converted
RGBA8 image. Its final transfer-source layout is published only after the
conversion; Gaussian raster timestamps include this cost. Mesh-only requests
retain the RGBA8 attachment. Float Gaussian selection is cached from RGBA32F
attachment/blend/blit-source and RGBA8 blit-destination format support and is
reported by `gaussian_float_color_frame_count`. If unsupported, CPU and GPU
sorted-stream retain the legacy UNorm target. Tile raster additionally requires
float storage-image support, so required tiled requests reject this condition
and preferred requests fall back to the sorted stream.

Metal now also accumulates CPU/GPU sorted streams and compute tiles in an
RGBA32F working target and converts once to the public RGBA8 AOV. Fragment
ellipse evaluation reconstructs the pixel center with the same coordinate
convention as tiles; radiance remains clamped as in the UNorm reference.
The frame retains the extra 16-byte/pixel target through completion and export
leases. Mesh-only disabled requests retain RGBA8; Gaussian-enabled empty frames
still select the float pipeline so indirect draws and removal remain compatible.
Metal reports float selection and includes final conversion in raster timestamps.
Independent Apple M3 tests cover a closed-form low-opacity composite, exact
offscreen depth/IDs, and separate host/native viewport image policies. Support
status lives in the [support matrix](../reference/support-matrix.md).

### Contribution-aware culling and adaptive bounds

GPU tiled execution offers an opt-in contribution bound. `Exact` uses the original
three-sigma square for each sorted record. Adaptive binning uses the raster
cutoffs to bound the contributing ellipse. For center opacity `o`, alpha
floor `f = 1/255` and inverse covariance `Q = [[a, b], [b, c]]`, the maximum
squared Mahalanobis distance is `min(9, 2 log(o/f))`. Minimizing the quadratic
over the other coordinate gives axis coefficients `a - b²/c` and `c - b²/a`.
The shader lowers the diagonal coefficients, raises the cross-term magnitude,
and relaxes the alpha/ellipse cutoffs to bound floating-point rounding. A
one-pixel margin covers coordinate arithmetic. Coefficients or footprints
outside the numeric guard use the original square. A record below the guarded
alpha floor emits no pairs when its guarded conic is positive definite.

Adaptive preparation uses the same conic guard with an extra pixel of radius
to cover sorted-raster precision. Projected records that satisfy the guard
and fall below the guarded alpha floor skip radiance evaluation and
compaction. `gaussian_gpu_pre_sort_culled_count` reports these records. They
contribute nothing to either raster path, including the sorted-stream
overflow fallback. Radix dispatches still use candidate-based padding.

Count, emit and verification share the bounds on both GPU backends. Vulkan
also replays the bounds on the CPU when reference validation is requested.
`gaussian_gpu_tile_rejected_pair_count` compares adaptive and Exact requested
pairs over records that reached binning, with the same per-record limit and
before capacity truncation.
`gaussian_gpu_tile_culled_record_count` counts records that would have emitted
pairs in Exact and emit none in adaptive mode. The tile raster evaluates the
same alpha, depth and picking rules in both modes. The sorted stream retains
every potential contributor for overflow fallback.

Further measurements can track processed pairs per pixel and early-termination depth.
Selectable quality thresholds require declared image, alpha/transmittance,
PSNR, SSIM, maximum error and temporal-flicker tolerances.

### High-resolution hierarchical tiles

Metal GPU tile raster can opt into direct child lists for a 7680×4320 render
target and a 16,000,000-pair capacity after 256-pair alignment. Flat scheduling
is the default and handles other profiles or unavailable direct pipelines or
scratch. Both schedules use the requested Exact or Adaptive bounds.

Direct scheduling bins the GPU-sorted records into 32×32 coarse bins. The
stable radix sort uses the bin ID as its key and preserves depth order.
Each coarse pair carries a mask for its four 16×16 children. One SIMD group
per child compacts that child's record indices in stable order into the
inactive radix buffer. The same 16×16 raster code composites the child list.
At 8K the coarse grid needs two tile-ID radix passes and the flat grid needs three.
[HgiMetal timing and image evidence](../reports/delivery-history.md#hgimetal-8k-gaussian-tile-scheduling-selector--2026-11-29)

Frame telemetry reports `gaussian_gpu_tile_schedule` (`none`, `flat`, or
`direct-child-lists`) and `gaussian_gpu_tile_overflow_reason`. The latter is
`none` when the budget fits, `flat-pairs` or `coarse-pairs` when the schedule
exceeds its pair or per-record limit, `padded-spans` when four reserved child
slots per coarse pair would exceed the inactive buffer's three slots per
allocated pair, or `child-pairs` when the logical child entries exceed the
pair budget. These checks run in that order. Requested and rejected pair
counters refer to the selected grid. The logical child count is reported
separately when compaction runs. Overflow bypasses tile raster on the GPU
and preserves the full indirect draw from the GPU-sorted stream.

### Temporal Gaussian reuse

`PreprocessOnly` reuses intermediate Gaussian data. Each frame still rasterizes
against its current Mesh depth and produces the requested outputs. Reuse must
match fresh preparation exactly in color, depth, primId, and instanceId under
the same raster path.

CPU-sorted streams on Vulkan and Metal share one compatibility rule. Reuse
requires the same immutable Gaussian table, bitwise-identical view and
projection matrices, the same target width and height, identical preparation
constants, and equal Gaussian prim-ID overrides. The cache retains the table
itself, which keeps its identity valid for as long as the stream is cached.
Edits to Gaussian membership, attributes, transforms, visibility, or authored
projection and sorting policies create a new table and require fresh
preparation. Mesh, lighting, clear color, and readback requests can change while
keeping the stream compatible. A frame that skips CPU preparation leaves the
stream associated with the inputs that produced it. The next CPU consumer
checks those saved inputs before reusing it.

The Windows Release test `merlin-vulkan-gaussian-raster` passed on NVIDIA
RTX A5000 (Vulkan 1.4.329) and AMD Radeon(TM) Graphics (1.4.315) at
`ad029b0`. After GPU-only frames including a camera edit, returning to the
original view hit the CPU cache with zero preparation time. Color, depth,
primId, and instanceId matched the original CPU-sorted frame exactly on
each device. Switching back to the edited view forced fresh preparation.

#### Vulkan sorted-stream experiment

Set `RenderRequest::reuse_gaussian_gpu_stream` on the native Vulkan request
to opt in. Preparation, sort and raster must all be `Require`, with tile
binning, tile raster and CPU reference validation disabled. The default
remains off. Each frame slot retains its own gathered records, indirect
command and verification readbacks. No additional GPU stream is allocated.
The key retains the immutable Gaussian table until the slot is repurposed.

Only a successful resolve makes a slot eligible. Outstanding submissions
and exported targets cannot supply another frame's stream. In addition to
the CPU key above, shader paths and adaptive bounds must match. A miss or
ineligible request invalidates the key before changing stage resources.
A hit increments `FrameCounters::gaussian_gpu_stream_reuse_count`, skips
preparation, radix sort and gather, and draws again with current frame
state. Visible and sorted counts describe the retained data. Dispatch
counts and device times for skipped stages are zero.

Run `ctest --test-dir <build> -V -R merlin-vulkan-gaussian-raster` for
exact color, depth, primId and instanceId comparisons with fresh GPU draws.
The test changes the scene, camera, extent, adaptive bounds and picking IDs,
changes clear color on a hit, exercises two outstanding submissions and
checks recovery after a missing sort shader.

Local Windows Release results with MSVC 19.51, Vulkan SDK 1.4.350.0,
Slang 2026.8 and validation enabled. Each row reports independent median
GPU timestamps in microseconds over 21 cycles of forced rebuild, cache fill
and hit for 3,200 splats at 64 × 64 with four AOV readbacks.

| Device | Fresh preparation | Fresh sort | Fresh GPU total | Hit GPU total |
| --- | ---: | ---: | ---: | ---: |
| NVIDIA RTX A5000 | 10.464 | 87.296 | 146.336 | 35.584 |
| AMD Radeon(TM) Graphics | 33.280 | 204.720 | 386.840 | 85.760 |

Hits eliminated two preparation dispatches, 33 sort dispatches and one
gather. Clocks and power were unpinned. This small static fixture measures
GPU execution only. End-to-end savings and hit rates on moving production
scenes remain unmeasured.

Camera-motion predictors
may guide work only when expanded bounds and periodic comparison with fresh
preparation establish conservative coverage. Selective color-tile reuse
requires explicit temporal-error limits and measured savings.

### LOD, compression, and residency preparation

Introduce chunk bounds, deterministic discrete LOD, versioned compressed
attribute formats with full-precision fallback, and stable residency records.
LOD decisions use projected error, distance, motion, quality budget, VRAM, and
frame budget. Report compression ratios/decode cost and ensure temporal caches
invalidate LOD and residency changes safely.

### Streaming and out-of-core Gaussian rendering

Add prioritized chunk requests, decoding/upload queues, completion-safe
residency, budgeted eviction/prefetch, and temporal residency hysteresis. Only
resident chunks enter individual Gaussian work; missing data retains a coarser
resident LOD or bounded proxy and never exposes uninitialized memory. The goal
is bounded VRAM, hitches, and degradation rather than a universal FPS number.

### Cross-backend optimization and hardening

Bring Vulkan and Metal to shared Gaussian resource ABI, quality modes, sort-key
meaning, AOV/picking semantics, telemetry names, and reference tolerances while
allowing native kernels. Add capability-gated backend optimizations,
overflow/allocation/device-loss handling, cache persistence, reproducible
benchmarks, DCC-host presentation validation, and conservative fallback modes.

## Required evidence

Fixtures cover 100k–100M Gaussians, 1080p through 8K and nonstandard Hydra
viewports, sparse/dense/overdraw-heavy/imbalanced/mixed/instanced scenes,
animation and partial edits, camera navigation, and over-VRAM cases. Metrics
separate Hydra sync, dirty processing, uploads, projection, culling,
compaction, sorting, pair generation, classification, raster, temporal work,
streaming, CPU/GPU frame distributions, memory, quality, and temporal flicker.

Every advanced feature passes correctness, capability, performance, and product
gates: deterministic reference comparison, safe fallback and diagnostics,
repeatable hardware evidence including p95/p99, and versioned settings and
benchmark artifacts.
