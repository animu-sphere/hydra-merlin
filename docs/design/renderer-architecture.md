# Renderer architecture

**Last reviewed:** 2026-10-12

hdMerlin is a lightweight, host-neutral raster renderer with independent
Vulkan and Metal backends. It is not a
DCC plugin by itself: the product is the composition of a renderer core,
independently optimized GPU backends, a renderer-owned extraction layer, an
independent material compiler, and thin Hydra/DCC adapters. The accepted
Vulkan/Metal, Slang, MaterialX, native viewport, and host-bridge boundaries are
in the [multi-backend strategy](multibackend-slang-materialx.md) and the
[Hgi host presentation policy](hgi-host-presentation.md).

## Dependency boundary

```text
DCC / usdview / headless / native viewport source
            │
            ▼
Hydra, headless, or viewport adapter
            │  normalize host data
            ▼
Scene model: RenderWorld
            │  commit / immutable snapshot
            ▼
Draw model: GPU Scene + DrawItem / DrawPacket
            │  frame plan
            ▼
Backend-neutral execution contract
            │  factory selection / submit / resolve / presentation
            ▼
Execution model: selected backend
            │
            ▼
Offscreen RenderProduct or native presentation
```

Required rules:

- Core public APIs do not expose `pxr::`, Vulkan, Metal, GLFW, Qt, Houdini, Maya, or
  other DCC SDK types.
- Hydra dirty bits, topology, and primvar interpolation are normalized in the
  adapter before entering the scene model.
- The adapter owns the persistent Hydra path-to-Merlin handle map, scene-index
  locator state, source descriptors, and host-value caches.
- DCC discovery, UI, environment, and package metadata belong to integration
  packages rather than Core.
- Core and backend-neutral execution own no native window or presentation
  object. The GLFW adapter supplies Vulkan instance requirements and surface
  creation; Vulkan owns the resulting surface, swapchain, images, and sync.
- Tier 0 CPU readback remains the correctness reference when lower-copy host
  presentation is added.
- HgiVulkan and HgiMetal are Hydra-adapter integrations. They share host
  transfer semantics, but no Hgi type enters Core or a backend public API and
  no backend surrenders native resource ownership to the host.
- Dependencies point from adapters/integrations toward Core and backend, never
  from Core toward a host SDK.

## Backend implementation units

The private backend implementation owns one completion/lifetime state. Its
entry unit coordinates device setup, submission, completion and public error
translation; internal modules define out-of-line operations against that state.
No private implementation header or native type becomes a Core public contract.

Both backends separate Forward encoding/material preparation, Gaussian
execution, GPU Scene updates, pipeline creation, resource allocation/residency,
readback and presentation. Vulkan additionally separates device negotiation,
render targets and Gaussian preparation/sort/raster/tile stages. Pipeline
modules create shader functions, layouts and pipeline objects; resource modules
allocate, reconcile and retire scene/frame resources. Gaussian residency and
scratch leases retain their completion-based owners rather than moving into
pipeline creation. Splitting a translation unit does not introduce a second
resource owner, queue or synchronization boundary.

Core owns Forward transforms, inverse-transpose normal matrices, light
selection, material-value packing and the shared Slang Forward policy. Backend
shader wrappers adapt native bindings and stage transport to that policy;
material/geometry feature selection for GPU Scene draws is also shared. The
[Forward design](forward-lighting.md) defines the rendered meaning, while the
[multi-backend strategy](multibackend-slang-materialx.md#slang-shader-foundation)
defines artifact compilation and target compatibility.

## Four models

| Model | Responsibility | Must not own |
| --- | --- | --- |
| Scene | `RenderWorld`, handles, resource revisions, change contract | GPU allocations or Hydra state |
| Draw | Immutable frame snapshot, draw items, batches, GPU Scene | Host callbacks or DCC types |
| Material | Host-neutral `MaterialIR`, parameters, texture bindings | Raw MaterialX/Hydra networks |
| Execution | Frame plan, submission, completion, resource lifetime | Mutations to the scene model |

## Backend contract and native viewport

`Merlin::RenderBackend` contains only renderer meanings: backend selection,
capabilities and limits, immutable snapshot requests, requested AOV/readback,
logical presentation and completion handles, submit/resolve, common timings and
counters, and structured errors. Vulkan-specific diagnostics and every native
object remain in `Merlin::Vulkan`.

Host configuration uses the exact-version `RendererSettings` contract. Its
backend, presentation, render-path, AOV, lighting, exposure/tone-mapping, alpha,
debug-view, validation, and telemetry vocabulary plus capability-rejection
rules are defined in [versioned renderer settings](renderer-settings.md).

`merlin-viewport` is the permanent native host. GLFW owns window/input event
delivery, the application owns camera, picking, screenshots, resize, title and
benchmark behavior, and the selected backend owns presentation execution. The
Vulkan adapter acquires a swapchain image and performs a GPU color blit from the
same offscreen attachment used for reference output. Normal frames allocate no
readback buffer and transfer no image data to the CPU; screenshots, picking,
and differential checks opt into selected AOV readback.

The development UI is hidden behind the viewport's `DeveloperUi` host
abstraction. Its Dear ImGui implementation consumes only backend-neutral
selection, capability, timing, telemetry, and material-diagnostic snapshots.
For composition, the Vulkan presentation adapter supplies an optional opaque
overlay callback: Vulkan still owns the swapchain images, image views,
framebuffers, render pass, and command buffers, and invokes the callback only
inside a load-preserving presentation render pass. Core and Hydra public
boundaries remain free of Vulkan, GLFW, and Dear ImGui types.

The target scene-to-GPU path is:

```text
mutable RenderWorld
    ↓ Commit()
immutable FrameSnapshot
    ↓ revision comparison / compilation
persistent GPU Scene + DrawPackets
    ↓ execution
backend-owned commands
```

## Incremental change contract

RenderWorld changes identify independent topology, points, primvar,
material-partition, vertex-layout, instance, transform, visibility, material,
texture, sampler, camera, and render-setting aspects. Extraction preserves the
corresponding revisions instead of collapsing them into one mesh or instance
revision.

Mesh changes may carry normalized vertex/index element ranges. A known empty
range means the source revision advanced but the derived payload is unchanged;
an unknown range requests a full safe update. Extraction retains the previous
payload and derived revision for known-empty changes. Vulkan applies a partial
upload only when the resident revision matches the range's base revision and
the allocation size is unchanged, otherwise it falls back to a complete
upload. Hydra dirty bits and locators never cross this boundary.

Unsupported or lossy inputs use the host-neutral `merlin-diagnostic/v1`
contract: schema version, stable code, severity, disposition, source, message,
and named recovery. Host adapters decide how to present the record; the Hydra
adapter forwards it through OpenUSD diagnostics and telemetry.

## Mesh and Gaussian boundary

hdMerlin consumes standard OpenUSD scene data through Hydra; it does not define
a renderer-specific Gaussian USD schema, prim type, or attribute convention.
PLY, SPLAT, compressed Gaussian, and similar external formats are converted by
separate FileFormat plugins or importers into the existing OpenUSD Gaussian
representation. The Hydra adapter maps that representation into host-neutral
`GaussianResource` data just as it maps mesh data into Core resources.

```text
OpenUSD Stage
    ↓ Hydra Scene Index / Data Source
hdMerlin adapter
    ↓ normalized Mesh/Gaussian changes
Persistent RenderWorld
    ├─ shared transforms, instances, materials, visibility, and lifetime
    ├─ Mesh resources      → Mesh render pipeline
    └─ Gaussian resources → Gaussian render pipeline
```

The pipelines share the camera, allocator, upload ring, synchronization, render
targets, profiling, selection IDs, and dirty-update machinery. Mesh keeps
vertex/index processing, draw packets, indirect drawing, and mesh culling;
Gaussian keeps covariance, screen-space projection, splat generation, depth
sorting/tile binning, alpha compositing, spherical harmonics, and Gaussian LOD.
Appearance likewise remains explicit: MaterialIR/MaterialX surface shading and
Gaussian spherical-harmonic/opacity evaluation may share resources without
forcing Gaussian appearance into a mesh BSDF.

OpenUSD 26.05 already supplies the concrete
`ParticleField3DGaussianSplat`, the `usdVolImaging` adapter, and Hydra's
`particleField` Rprim token. The accepted attribute, fallback, invalidation,
and compatibility boundary is recorded in the
[Gaussian ingestion through Hydra](gaussian-hydra-ingestion.md).
The GPU-driven, temporal, LOD, and streaming dependencies are in the
[Gaussian rendering design](gaussian-rendering.md).

The Mesh pipeline evolves behind this boundary in measured stages: bindless
resource tables, a persistent GPU Scene, GPU-driven indexed Forward, an opaque
Visibility Buffer path, static meshlets rendered through indexed indirect, and
an optional Mesh Shader backend. Visibility is not a universal primitive
format: transparent Mesh, unsupported materials, Gaussian primitives, and
overlays retain specialized paths, while conventional Forward remains the
correctness and fallback reference. The complete dependency order, common GPU
ABI, visibility encoding, fallback policy, and meshlet invalidation contract are
defined in the [GPU-driven rendering policy](gpu-driven-rendering.md).

The snapshot is the ownership boundary between host updates, renderer work, and
GPU frame latency. Request, submission, completion token, and resolve are
separate backend operations; frame targets and readback buffers remain owned by
their frame context until the single-use token resolves. See the
[execution lifetime contract](execution-lifetime.md).

## Vulkan baseline

- Vulkan 1.4 loader, headers, and a Vulkan 1.4 physical device with a graphics
  queue are the minimum backend requirements.
- Forward shader compilation uses pinned Slang 2026.8.x from the Vulkan SDK.
  Vulkan consumes versioned SPIR-V artifacts; the same conventional entries
  must also pass Metal source generation, and reflection is checked against the
  C++ upload/resource-binding ABI.
- The backend uses persistent frame contexts and completion-based resource
  retirement.
- When a distinct transfer family and timeline semaphores are available,
  geometry and texture uploads run on that queue. Geometry arena buffers are
  concurrent across the two families; sampled images use matched release and
  acquire ownership/layout barriers. Graphics waits on the upload timeline,
  while the existing frame timeline remains the resource-retirement boundary.
- `VK_EXT_memory_budget` is enabled when exposed. Every renderer allocation is
  tracked by heap, device-local current/peak bytes are reported separately from
  driver-wide usage, and `RendererOptions::vram_limit_bytes` can impose a hard
  cap. A zero cap follows the driver budget; proactive denial and Vulkan OOM are
  reported as `resource-exhausted`.
- Descriptor indexing, fragment-shader barycentrics, and Mesh Shader features
  are separately probed optional capabilities. A Vulkan 1.4 device is not
  assumed to support every future fast path with the required limits or driver
  quality.
- Validation/performance messages are renderer quality signals. Unrelated
  general loader/host diagnostics remain observable but are not counted as
  renderer validation failures.
- Missing devices, validation layers, or optional capabilities have explicit
  capability/skip semantics in tests.
- Native presentation selects FIFO for vsync and prefers Immediate then Mailbox
  when vsync is off, recreates on extent/out-of-date changes, and uses one
  render-finished semaphore per swapchain image.

## Material and shader variants

The implemented basic host-neutral material boundary and accepted
generated-material direction are:

```text
MaterialX document -> merlin-materialx -> canonical description
                                           |-> generated material module
                                           `-> instance semantics --------┐
Hydra material network -> Hydra adapter -> instance semantics ------------┼-> MaterialIR
Headless/future material source ------------------------------------------┘

MaterialIR + generated/built-in material module -> renderer pass module
                                                   |-> SPIR-V / Vulkan
                                                   `-> Metal target / Metal
```

- `MaterialIR` contains host-neutral parameters, texture/sampler bindings,
  alpha/double-sided state, and feature flags; resource handles supply stable
  identity and independent revisions.
- Shader variant keys contain vertex-color, texture, directional-light,
  alpha-mask, and double-sided feature classes. Per-material values use
  per-frame uniform buffers while per-draw transforms, normal matrices, feature
  masks, and IDs use push constants, so a value-only edit does not rebuild the
  pipeline.
- Textures and samplers are revisioned scene resources. The Vulkan backend
  uploads changed images, caches sampler objects, updates per-frame descriptors,
  and retires replaced GPU objects only after their last submission completes.
- The Hydra adapter translates a deliberate `UsdPreviewSurface`/`UsdUVTexture`
  subset into `MaterialIR`; headless scenes author the same Core resources
  directly.
- MaterialX compilation happens before draw time, produces a generated Slang
  material-evaluation module, and emits version-aware backend artifacts,
  reflection, and cache metadata; raw source graphs do not enter Core.
- The generated-module contract uses host-neutral identity, parameter/resource
  layouts, feature requirements, ABI version, and revision. Core does not store
  a MaterialX node path, Vulkan descriptor binding, Metal argument-buffer
  offset, or native shader handle.
- Graph topology identifies a reusable module, compiler/target policy identifies
  an artifact, values remain material instance state, and texture assignment
  remains resource binding state.
- Missing or stale texture and sampler bindings produce structured extraction
  fallbacks. Forward uses the shared
  [transparency contract](forward-lighting.md#forward-transparency-and-gaussian-composition)
  for alpha-blended meshes and Gaussian splats.

The generated-material contract is documented in the
[MaterialXGenSlang material boundary](materialxgenslang-boundary.md).

## Performance contract

The representative user-facing measures are:

1. time to first frame;
2. steady-state frame time;
3. scene edit to visible pixel latency.

CPU and GPU timelines are recorded separately. Baselines include median, P95,
P99, maximum, and frame-spike count where timing is stable enough to compare.
Structural counters are preferred in normal CI: draw and triangle count,
upload/readback bytes, allocation/buffer/image/descriptor/pipeline count, cache
hit rate, CPU/VRAM use, and temporary allocations.

Versioned benchmark fixtures should cover empty, triangle, indexed cube, 10,000
small objects, a 1,000,000-triangle mesh, resource-specific edits, many
instances/materials/textures, repeated resize, 4K offscreen rendering, a
long-running static scene, and usdview first frame/navigation.

Optimization follows measurement. In particular, lower-copy presentation is
not selected until usdview timings separate Hydra Sync, snapshot and GPU scene
work, command recording/submission, GPU execution, renderer completion, bridge
copy/wait, RenderBuffer resolve/map, Hgi upload, host composite, and host
consumption. Tier 0 CPU readback remains the reference path after any faster
presentation adapter is added; GPU copy is the initial bridge path and direct
sharing is a separately verified capability.

## Permanent validation gates

- Debug/Release, Vulkan ON/OFF, and Core-only builds.
- Forbidden-dependency scan and warning-free compilation.
- Deterministic extraction and headless rendering.
- Clean Vulkan validation on a supported GPU runner.
- Empty scene, indexed mesh, multiple frames, resize, and resource removal.
- NaN/Inf, row pitch, origin, color space, depth, and completion validation.
- Detection of unnecessary static-scene upload/allocation/pipeline creation.
- Build-tree and install-tree execution.
- Hydra discovery, delegate/RenderBuffer lifetime, first frame, camera,
  transform, visibility, resize, multiple mesh, and repeated-edit coverage.

## Non-goals for the foundation releases

- A CPU renderer fallback, OpenGL backend, or simultaneous support for every GPU
  API. Metal follows the same contract, shader, and validation gates as Vulkan.
- Full USD Imaging parity.
- Arbitrary OSL/custom MaterialX code nodes.
- Complete volume, hair, subdivision, motion-blur, or advanced-transparency
  support.
- Activating bindless, multi-draw indirect, Visibility, meshlet, or Mesh Shader
  paths without capability, correctness, fallback, and benchmark evidence.
- DCC-specific workarounds in Core.
