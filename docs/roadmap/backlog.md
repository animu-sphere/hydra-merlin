# Backlog

Deferred work and later milestones, organized by milestone. Active work is in
[current](current.md). Shipped changes are in the [changelog](../../CHANGELOG.md)
and pipeline contracts are in
[design](../design/). When an item becomes active, its actionable detail moves
to `current.md`; when it ships, it is removed here. Version labels may move when
capability, integration, or benchmark evidence changes the dependency order.

## Phase D — GPU scalability and shading quality

### CPU subdivision follow-ups — independent Geometry track

Evaluate `loop`, `bilinear`, broader primvar coverage and further
deforming-Mesh tuning after uniform Catmull–Clark. GPU refinement,
tessellation, adaptive patches, displacement and integration with meshlets,
Visibility or LOD are deferred.

### Experimental opaque Visibility Buffer — independent Mesh track

**Goal:** Add selectable opaque indexed-triangle ID raster and basic-PBR
resolve, with Forward handling transparent or unsupported materials.

**Depends on:** GPU-driven indexed Forward and the common GPU Scene. See the
[GPU-driven design](../design/gpu-driven-rendering.md).

**Exit:** Stable picking/primitive identity, deterministic Forward differential
images, explicit pass barriers and timestamps, and separate raster/resolve
cost evidence.

### Forward material and lighting follow-ups

**Goal:** Add textured area emitters, more light shapes and additional shadow
casters, and evaluate Forward/Visibility material parity. The
[directional shadow contract](../design/forward-lighting.md#directional-shadows)
defines the first profile.

**Depends on:** The
[MaterialX function boundary](../design/materialxgenslang-boundary.md),
[Forward lighting](../design/forward-lighting.md), and
[surface geometry](../design/surface-geometry.md).

**Exit:** Representative material and lighting fixtures and backend
comparisons meet declared tolerances. Unsupported inputs use structured
fallbacks. Static frames and parameter-only edits reuse compiled pipelines.

### MaterialX coverage through representative samples

**Goal:** Extend the generated Forward path from the existing opaque profiles
to textured materials used in Hydra hosts. Use the
[MaterialX example corpus](https://github.com/AcademySoftwareFoundation/MaterialX/tree/main/resources/Materials/Examples)
for opt-in integration checks and small, self-contained fixtures for required
tests. Keep material evaluation in MaterialXGenSlang and lighting, coverage,
passes, and resource ownership in Merlin. See the
[material function boundary](../design/materialxgenslang-boundary.md) and the
[support matrix](../reference/support-matrix.md).

1. **Establish the opaque baseline.** Use Standard Surface Default and Plastic,
   glTF Gold and Plastic, and OpenPBR Default to check equivalent implicit and
   explicitly authored defaults against the pinned library. Cover empty
   displacement slots independently from connected displacement. Keep a
   diagnostic and fallback for unsupported authored values. The glTF Default
   sample authors `occlusion=0`, which requires occlusion semantics even though
   the file is named Default.
2. **Qualify textured glTF PBR in Hydra.** Extend the packaged constant-factor
   profile first with UV0 base color, roughness/metallic from linear G/B
   channels, and tangent-space normal maps. Use a minimal fixture derived from
   BoomBox for this slice, then qualify the original sample with its named
   outputs, R-channel occlusion for indirect light, sRGB emissive input, and
   alpha handling according to the effective mode. Exercise the MaterialX
   document in the compiler and render the USD network from a real glTF asset
   through the
   [glTF host session](../../formations/gltf-host-session/README.md).
   [BoomBox graph](https://github.com/AcademySoftwareFoundation/MaterialX/blob/main/resources/Materials/Examples/GltfPbr/gltf_pbr_boombox.mtlx) ·
   [glTF material semantics](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#materials)
3. **Qualify Standard Surface texture graphs and assignments.** Use
   Greysphere Calibration for `place2d`, `fileprefix`, clamped sampling and
   color space. Use a reduced Wood Tiled graph for UV repetition and nodegraph
   outputs. Use the Wood and Brass Look files and Chess Set to check XInclude,
   explicit material selection, and per-mesh assignment at the host boundary.
   Use the original Wood and Brass materials to track the remaining specular
   and coat work. Run the existing USD Open Chess Set gate for regression
   coverage. [Forward validation](../guides/forward-validation.md#open-chess-set)
4. **Extend lighting and graph coverage with focused fixtures.** Qualify
   Standard Surface specular controls and opaque OpenPBR before selecting
   additional lobes. Use Glass for transmission, Carpaint for coat, and OpenPBR
   Velvet and Soap Bubble for fuzz and thin film. Use Brick, Marble, and Onyx
   to scope procedural graph work. Keep UsdPreviewSurface as the Hydra
   baseline and glTF fallback. Disney Principled and Simple Hair can follow
   when a host requirement and a reference image justify their shading models.

**Exit for each slice:** Exercise document generation, SPIR-V and Metal
compilation and reflection, native Forward, and installed Hydra rendering.
Matching Forward inputs meet the declared image tolerance on Vulkan and Metal.
A host test checks generated draws, the reason for any fallback, recovery
after restoring missing resources, and pipeline reuse after factor or texture
edits. Measure generation, target compilation, first-use and warm rendering
costs before changing the compilation or caching strategy.
[Validation guide](../guides/forward-validation.md)

### v0.19.0 — Static meshlet rendering

The [current roadmap](current.md#v0190--temporal-gaussian-reuse) tracks temporal
Gaussian reuse.

**Goal:** Build material-homogeneous meshlets from standard Hydra mesh data,
with indexed-indirect submission and conventional fallbacks.

**Depends on:** GPU-driven indexed Mesh execution. See the
[GPU-driven design](../design/gpu-driven-rendering.md).

**Exit:** Meshlet build/cache behavior and material partitions are
deterministic, Forward/Visibility images agree within tolerance, and large
static scenes improve without regressing small or dynamic fallbacks.

### v0.19.0 and later — optional GPU subdivision

Consider a separate GPU proposal when CPU refinement or deformation updates
are a measured bottleneck on representative USD scenes, CPU OpenSubdiv/Storm
comparison fixtures are stable, and the indexed GPU-driven Mesh path and GPU
Scene update boundaries are stable. Account for initial construction, updates,
transfers, GPU work, synchronization and memory in the expected gain.

Candidates include GPU stencil evaluation, compute refinement, adaptive
patches and meshlet/indirect integration. Keep the CPU fallback and the shared
geometry contract. Refined-geometry residency, LOD and streaming integration
can follow as those paths mature.

### v0.20.0 — Gaussian LOD/compression; optional Mesh Shader, Hi-Z, mesh LOD

**Goal:** Add deterministic Gaussian chunk LOD and versioned compression with
full-precision fallback. Add benchmark-selected Mesh Shader, conservative
previous-frame Hi-Z, and meshlet LOD behind indexed-indirect fallback.

**Depends on:** Stable Gaussian residency and static indexed meshlets.

**Exit:** Image/temporal evidence covers LOD transitions, invalidation, and
motion; a declared hardware profile shows a repeatable Mesh Shader win, with
correct indexed fallback elsewhere.

## Phase E — Large scenes, hosts, and production readiness

### v0.21.0 — Gaussian streaming and parallel ingestion

**Goal:** Add prioritized chunk requests, asynchronous decode/upload, bounded
VRAM eviction/prefetch, and deterministic parallel Hydra processing and
RenderWorld commits. Other resource streaming remains independently gated.

**Depends on:** Completion-safe Gaussian LOD/residency and stable extraction.

**Exit:** Over-VRAM scenes stream needed chunks with bounded hitches and quality
fallback; large dirty sets scale across CPU cores without nondeterministic
scene output or uninitialized memory.

### v0.22.0 — Gaussian backend parity and production hardening

**Goal:** Align Vulkan/Metal Gaussian ABI, quality, AOV/picking, telemetry, and
reference tolerances while allowing backend-specific kernels.

The [Metal Gaussian execution plan](../design/metal-gaussian-execution.md)
describes the proposed dependency order: shared Slang/reference validation,
persistent attributes and GPU execution through raster, then tile raster and
measured Apple GPU tuning. These steps may land earlier when their gates are
met; the version label does not defer prerequisite correctness work.

**Depends on:** Validated Gaussian optimization and fallback modes.

**Exit:** Comparable backend images and costs, overflow/device-loss diagnostics,
cache recovery, reproducible benchmarks, and host-presentation validation.

### Production host integrations

**Goal:** Integrate Houdini Solaris viewport, then Husk batch, Hydra 1 where
required by a supported host, and Maya Hydra when justified.

**Depends on:** Stable Hydra 2, settings/diagnostics, capability reporting,
package discovery, AOV/picking semantics, and documented material/lighting
boundaries. DCC packages own host metadata and UI; Core has no DCC SDK types.

**Exit:** Each supported host has discoverable packages, runtime compatibility
diagnostics, representative scene smokes, and comparable frame-stage evidence.
The [OpenStrata composition contract](../design/openstrata-project.md) governs
runtime artifact assembly.

### v1.0.0 — Production interactive renderer

**Goal:** Productize native Vulkan and Apple Silicon Metal viewports, stable
Hydra 2 and at least one production DCC integration, production materials and
lighting, standard Gaussian rendering, selection, diagnostics, and packaging.

**Depends on:** Versioned settings, declared capabilities, explicit fallback,
and cross-platform correctness/performance evidence. Visibility, Mesh Shader,
Hi-Z, out-of-core support for every resource, and complete MaterialX graphs
remain optional rather than universal release gates.

**Exit:** Each claimed platform, host, and rendering path has documented AOV,
material, lighting, fallback, compatibility, and performance evidence in the
[support matrix](../reference/support-matrix.md).

## Cross-cutting planned work

- **GPU capability matrix:** Expand validated NVIDIA/AMD and optional Intel
  hardware profiles and add Metal GPU evidence; separate missing-runner evidence
  from product failure. Extend feature/limit reporting before new paths use it.
- **Linux execution evidence:** Add Linux Vulkan real-GPU, native Wayland
  viewport and Hydra-host execution evidence separately from Mesa lavapipe and
  the Xvfb/X11 smoke.
- **OpenUSD compatibility:** Extend validated shared-SDK configurations with
  runtime plugin ABI diagnostics for supported hosts.
- **Build and exported products:** Justify independent options and resolve
  `Merlin::Hydra2`/`Merlin::Headless` packaging without adding OpenUSD as a
  Core/Vulkan transitive dependency.
- **OST template extraction:** Extract only boundaries proven by Merlin and a
  second consumer; retain renderer-specific policies until separately proven.
  Remaining OpenStrata integration asks are recorded in the
  [OST recheck](../reports/ost/13-2026-09-26-v0.23.8-recheck-v0.24.0-asks.md).
- **Advanced Standard Surface transmission:** Define thin-walled
  transmission and multi-interface refraction before adding volumetric
  absorption, scattering or dispersion.
- **Advanced surface detail:** Displacement, parallax and advanced bump
  mapping, anisotropic tangent reconstruction, subdivision-specific tangents,
  and geometry/meshlet normal compression build on the
  [surface geometry contract](../design/surface-geometry.md) without changing
  it.
- **Post-v1 research:** Hierarchical meshlets and virtualized geometry require
  separately approved simplification, crack handling, streaming, paging,
  residency, and recovery evidence; static meshlets do not imply them.
