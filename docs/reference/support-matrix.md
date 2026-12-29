# Support matrix

**Last reviewed:** 2026-12-06

This is the canonical answer to "what works now?". It separates a required
contract from a configuration actually exercised by project CI or local
capability validation. An unlisted platform may work, but is not claimed as
supported evidence. Other documents link here instead of restating support;
planned work is in the [roadmap](../roadmap/README.md), not in this matrix.

Status terms (Supported, Validated, Experimental, Unsupported, Not yet
validated) are defined in the
[documentation guide](../README.md#support-vocabulary).

## Toolchain and platform coverage

| Platform | Core | Vulkan/headless | Vulkan viewport | Hydra 2 | Evidence level |
| --- | --- | --- | --- | --- | --- |
| Windows x64, Visual Studio 2022 | Debug/Release | Debug/Release with Vulkan 1.4 | Debug/Release with GLFW; Release with Hydra USD loading | Release with OpenUSD 26.05 and 26.08 | Core and GPU-free Hydra hosted CI plus local Vulkan/MaterialX, native viewport, Hydra host-presentation, and Gaussian corpus validation; capability workflow retains the hardware evidence |
| Linux x64, hosted runner with Ninja | Debug/Release | Not continuously exercised | Not continuously exercised | Not continuously exercised | Core hosted CI |
| Linux x64, Ubuntu 26.04 / WSL2 with GCC 15.2 and Ninja | Debug/Release | Debug/Release with Mesa 26.0.3 lavapipe, Vulkan 1.4.335 and SDK 1.4.350.1 | X11 under Xvfb, including reference images and resize | Not exercised | Local Debug/Release 42/42 CTest, no skips; production SPIR-V validation and installed consumers/runtime; the hosted Linux Vulkan workflow runs the same checks |
| Apple Silicon macOS, deployment target 14.0 | Debug/Release | Native Metal offscreen Debug/Release | Native Metal `CAMetalLayer` viewport | Release with OpenUSD 26.08 and Metal | Hosted macOS 15 compile/package coverage and local Apple M3 runtime validation, including native presentation and Hydra fixtures |

A repository-scoped Windows x64 GPU runner is enrolled with the `vulkan-1.4`
label. The manual capability workflow exercises Vulkan Debug/Release and Hydra
Release on demand; it is capability evidence rather than a per-commit required
check.

The `Linux Vulkan CI` workflow runs Debug/Release compilation, production
SPIR-V validation, Mesa lavapipe headless and Xvfb/X11 runtime checks on Ubuntu
26.04. It records the installed Mesa version and actual renderer capabilities,
and rejects skipped required cases, a different driver, an API below Vulkan 1.4
or unavailable Khronos validation. Both configurations passed all 42 tests in
[Linux Vulkan CI run 37229280702](https://github.com/animu-sphere/hydra-merlin/actions/runs/37229280702).
The local WSL2 captures above are separate from these hosted-run results.
Linux real-GPU, native Wayland and Hydra execution
remain unverified; lavapipe has no hardware timing acceptance threshold.
Required hosted and SDK-release tests keep shader/ABI and installed package
linking independent of GPU execution. The weekly/manual Metal capability
workflow runs Debug/Release runtime tests and retains skips as missing
capability. Hardware timings remain separate evidence. Linux lavapipe software
execution is covered by the separate Linux Vulkan workflow described above.

The hosted workflow also defines GPU-free MaterialX generation and installed
consumer checks on Windows 2022 and Ubuntu 24.04, in Debug and Release. This
Tier 1 configuration explicitly disables `slangc` target artifacts; it checks
graph generation, the Core material ABI/diagnostics, and package linking.
All four configurations passed in [Core CI run 36710851814](https://github.com/animu-sphere/hydra-merlin/actions/runs/36710851814)
on 2026-09-30. This evidence does not expand the Vulkan, Metal-target, or Hydra
runtime claims above.

The independent `Hydra compilation CI` workflow defines Windows 2022 Release
builds against pinned OpenUSD 26.05/26.08 Vulkan SDK artifacts. This hosted
gate builds the native HgiVulkan bridge, runs CPU
RenderBuffer/settings/bridge/standard-Gaussian ingestion contracts and shader
ABI checks, links installed Core/Vulkan consumers, and loads the installed plugin from
its staged resource directory without rendering. It rejects missing/skipped
cases and test selection containing the exact `gpu`, `runtime` or `host-smoke`
labels. Artifact verification and SDK materialization do not call OpenStrata's
device/render validation in this gate, and `MERLIN_GENERATE_RENDERER_REPORT=OFF`
disables post-link renderer execution. These SDKs contain Release libraries
only, so Debug is excluded to preserve the MSVC runtime/iterator ABI.
The workflow pins Python 3.13.14 because the 26.05 package requires that exact
patch. Imported OpenUSD targets use the validated consumer Python headers,
replacing producer Python directories without modifying the verified SDK files.
Hosted CPU/package tests use the pinned LunarG 1.4.350.0 loader DLL from a
verified runtime ZIP, without installing a driver or probing a device.
Local v143 builds pass 36/36 selected tests for each SDK, including with Vulkan
ICD discovery disabled; details are in the
[delivery history](../reports/delivery-history.md#hosted-hydra-compilation-gate--local-validation-2026-10-10).
Both hosted SDK configurations passed 36/36 cases without skips in
[Hydra compilation CI run 37973871651](https://github.com/animu-sphere/hydra-merlin/actions/runs/37973871651)
on 2026-10-10 (JST), for main commit `5b7754d`. Hosted compilation/package
coverage does not establish host/device execution. The device capability
workflow separately uses the viewer-capable OpenUSD 26.08 Vulkan Lookdev
artifact and the runner's matching Python 3.13.14 x64 interpreter. The official
testusdview launcher is checksum-pinned, and executed Forward/AOV/install
coverage is required without missing tests or skips.

## Dependency contract

| Dependency | Minimum or validated version | Required by |
| --- | --- | --- |
| CMake | 3.24 | All builds |
| C++ compiler | C++20 | All builds |
| OpenStrata CLI | 0.23.8 | Managed build/test/validation, renderer viewport intents, producer-bound renderer evidence, redacted diagnostics, runtime provenance and resilient OCI pull, and capability CI |
| Vulkan headers/loader/device | 1.4 | Vulkan/headless and Vulkan-backed Hydra |
| `slangc` (standalone or Vulkan SDK) | Slang 2026.8.x; Vulkan SDK 1.4.350.0 in capability workflow | Shader build and SPIR-V/Metal compile gates |
| GLFW | 3.4; pinned commit fallback recorded in release metadata | `merlin-viewport` window/input plus Vulkan and Cocoa/Metal presentation adapters |
| Dear ImGui | 1.92.8 at pinned revision `8936b58fe26e8c3da834b8f60b06511d537b4c63` | Private `merlin-viewport` development UI |
| OpenUSD | 26.05 and 26.08 currently validated | Hydra 2 only |
| MaterialX | 1.39.6 prototype pin at `38368ee04da84ce1f8837ecba7322dd6d81291f8`; source builds require CMake 3.26+ | Optional `Merlin::MaterialX` compiler |
| Metal | macOS system framework; Xcode Metal offline compiler and Slang 2026.8.x required to build; Metal argument-buffer tier 2 negotiated at runtime | Optional `Merlin::Metal` backend |
| Python + `testusdview` | Matching the OpenUSD runtime | Install-tree Hydra host test |

Hydra configuration verifies an accepted OpenUSD header version and the shared
library target layout. On MSVC it rejects a Debug hdMerlin build when the SDK
does not export Debug libraries. Plugin discovery and the install-tree usdview
test then load the runtime from that SDK root. Compiler/toolset ABI differences
between separately produced OpenUSD SDKs remain the operator's responsibility.

## Product and feature coverage

| Capability | Status | Scope and evidence |
| --- | --- | --- |
| Host-neutral scene model and draw extraction | Supported | Core public API |
| Host-neutral MaterialIR and revisioned texture/sampler resources | Supported | Core public API |
| Backend-neutral renderer contract | Supported | `Merlin::RenderBackend` provides factory/selection, renderer capabilities and limits, logical presentation/completion handles, submit/resolve, common telemetry, and errors without concrete GPU/window types |
| Native Vulkan viewport | Supported | `merlin-viewport` provides GLFW window/input, a Dear ImGui capability/timing/residency/AOV/material diagnostic surface, usdview-style tumble/track/dolly/frame-all navigation with Y/Z `upAxis`, resize, click-triggered ID picking, screenshots, benchmark mode, vsync selection, and optional Hydra USD loading |
| Vulkan swapchain presentation | Supported | GPU-only offscreen-to-swapchain blit with per-image completion, out-of-date/resize recovery, zero CPU readback by default, and exact offscreen product parity evidence |
| Basic Vulkan material shading | Validated | Base/vertex color, display opacity, normals, UV RGBA8 textures, directional light, opaque/alpha-mask, and double-sided state are available. Vulkan/Metal share stable-handle single-directional selection and normalization. Hydra distant radiance is converted using angle, normalize, exposure and diffuse. Focused local RTX A5000/OpenUSD 26.08 color/white fixtures cover Camera Light ON/OFF, rotated/returned cameras, native/Tier 0 center values, Tier 0/HgiVulkan images and host linear/sRGB output; native Vulkan handwritten/generated prototype images agree. A bounded 30-degree camera sweep also checks 256 immediate frames per host against settled poses and compares 393 Tier 0/HgiVulkan images. Opt-in Kitchen_set Qt navigation covers 1,788 meshes, three relative starting viewpoints and 288 immediate frames per path, with 649 Tier 0/HgiVulkan images within existing tolerances; stored-PNG saturation is recorded separately from displayed-color clipping. See [known limitations](#known-limitations) and the [Forward lighting design](../design/forward-lighting.md) |
| Lit Forward output transform | Validated | Per-frame EV and None/Reinhard share Core packing and Slang policy. RTX A5000 native conventional/bindless/GPU Scene/GPU-driven oracle, repeat/restore and rejection gates pass in Debug and Release, including MaterialX-generated Forward builds; Apple M3 native Metal Debug/Release execute the same shared oracle. OpenUSD 26.08 Tier 0/HgiVulkan and Tier 0/HgiMetal captures cover both modes, EV edits and host linear/sRGB encoding; all 41 default/output comparison images match exactly per backend, and independent Vulkan/Metal comparisons agree exactly on all 16 output centers in each presentation mode. Defaults preserve 0 EV/Reinhard. See the [v0.16.4 release record](../releases/v0.16.4.md) and the [output contract](../design/forward-lighting.md#output-transform) for scope and color-management limits. |
| Vulkan color/depth/primId/instanceId rendering and CPU readback | Supported | Available for Mesh and the CPU-sorted Gaussian MVP; Gaussian `primId` is the resource handle and `instanceId` is the zero-based particle index of the nearest contributing splat in front of opaque depth |
| Metal Forward lighting evidence | Validated | Apple M3/OpenUSD 26.08 execution covers all eight combinations of the usdview light switches and independent dome camera visibility. Tier 0 and HgiMetal match all 51 focused lighting/output pairs; all 12 compared native/Tier 0 centers agree. Kitchen_set interior coverage and its limits are recorded below. |
| usdview Mesh display modes | Validated | OpenUSD 26.08 exercises smooth, flat, geometry, wireframe (including overlay and hidden-surface), and points representations on Windows Vulkan and Apple M3 Metal. The polygon probe covers material toggles, display colors, authored edges and rear-edge occlusion. See [Subdivision](#subdivision) for the separate refinement probe. |
| Explicit submit/completion/timeout-aware resolve | Supported | Backend-neutral contract implemented by Vulkan and Metal |
| Per-request AOV request and CPU readback selection | Supported | CPU transfer is selectable for color, depth, primId, and instanceId; the current fixed pass may still write unrequested attachments |
| Hydra `normal` AOV | Supported | Forward meshes expose the final world-space shading normal as signed float XYZ with zero background. HgiVulkan decodes and normalizes the 8-bit channels of the normal debug view directly into a Float32Vec4 GPU texture for a single normal consumer. Map downloads the result on demand. Other paths, including HgiMetal, retain CPU decoding. Requesting normals alongside color adds a separate pass. Frames without a normal binding incur no additional pass or readback. Gaussian splats and wire overlays are excluded. |
| PNG/EXR expected/actual/diff regression artifacts | Supported | Exact comparison is available for color, depth, primId, and instanceId |
| Deterministic benchmark and comparison JSON | Supported | v3 CPU/GPU stage distributions, bindless/geometry/transfer/VRAM residency telemetry, fixed scale/AOV/4K fixtures, structural regression gates, and opt-in controlled-hardware timing thresholds are available |
| Hydra/host performance evidence | Validated | Versioned phase summaries plus raw OpenUSD Chrome traces cover delegate, scene-index, renderer, CPU-to-Hgi upload, composite, and presentation scopes. Local same-runtime 40-sample Tier 0/HgiVulkan comparisons cover six CPU/sorted/tiled static/motion phases for the 8,192-particle corpus and deterministic 1M scene, exact cross-host images and the historical 25% readback reduction (four AOVs to three). Native HgiVulkan now copies all four images to Hgi targets and normal unselected frames perform zero image readback; Map downloads depth/IDs on demand, with separate bridge count/bytes/time telemetry. Exact current-frame AOV checks cover motion, resize, removal and Tier 0 recovery; usdview selection exercises ID Map with validation. Diagnostic image tests still request depth coverage. HgiMetal now also copies all four supported AOVs and downloads non-color targets only on Map, with exact motion/resize/removal/Tier 0 checks and validated usdview selection on Apple M3/OpenUSD 26.08. Real Qt mouse clicks verify hit/miss selection, movement/resize and visible axis overlays; bridge-disabled Tier 0 and HgiMetal match exactly in all 21 compared Mesh phases. Refreshed RTX A5000/OpenUSD 26.08 Vulkan Lookdev execution also passes the Qt click regressions: all 21 Tier 0/HgiVulkan Mesh images match exactly. See the [v0.16.2 closure record](../reports/delivery-history.md#v0162-independent-backend-validation-and-closure--2026-10-12). Host copy/present scopes are CPU trace durations, not GPU-copy timestamps or display latency. The corpus also has reference-image smokes and a 300-frame native viewport capture |
| Installed CMake targets | Supported | `Merlin::RenderWorld`, `Merlin::RenderExtraction`, `Merlin::RenderBackend`, optional `Merlin::Vulkan`, optional `Merlin::Metal`, and optional `Merlin::MaterialX` are available |
| Versioned dependency and package metadata | Supported | Available as installed JSON |
| Tag-driven SDK release automation | Supported | Available for stable SemVer tags: Windows/Linux Core and macOS Apple Silicon Core + Metal, with metadata sidecars and SHA-256 checksums |
| Hydra 2 implicit surfaces | Supported | The Merlin renderer plugin uses OpenUSD's scene index to convert Sphere, Cube, Cone, Cylinder, Capsule and Plane prims to meshes. |
| Hydra 2 indexed/face-varying mesh primvars and robust triangulation | Supported | Available with persistent per-path source caches, semantic revisions, and changed-range upload; OpenUSD 26.05 may emit a coarse `primvars` locator, which is value-compared before rebuild/upload |
| Hydra material and light translation | Supported (subset) | Authored bindings, distant lights, point-mode USD `SphereLight` with optional spot shaping, uniform `RectLight` and `DiskLight`, Radiance HDR, OpenEXR and textureless `DomeLight`, basic `UsdPreviewSurface`/`UsdUVTexture`, and selected MaterialX Standard Surface constants and direct UV0 images. The subset includes specular dome reflections, emission, opacity masks, and screen-space dielectric transmission. OpenUSD needs MaterialX file-format support for external `.mtlx` references. See [Forward lighting and output](#forward-lighting-and-output) and the [Open Chess Set gate](../guides/forward-validation.md#open-chess-set). |
| Slang shader source and Metal compile gate | Supported | Slang is the Forward source of truth; conventional and bindless SPIR-V plus conventional Metal/reflection artifacts are packaged under `shaders/v2`, with Metal non-uniform bindless access explicitly falling back to conventional Forward |
| Shader module and target-artifact identity | Supported | Available: one host-neutral contract keys generated and handwritten Slang. Module identity covers source and include content, recovered from the compiler's own depfile; a separate artifact key adds compiler, target, profile, capability, layout, optimization, debug, and target-option policy. The build writes both into the shader manifest and a test recomputes every one of them through the contract |
| MaterialXGenSlang material functions | Experimental | Optional `Merlin::MaterialX` emits deterministic graph-only Slang for the [opaque Standard Surface, glTF PBR and OpenPBR subsets](../design/materialxgenslang-boundary.md#bounded-feature-contract). Registered artifacts execute in conventional Vulkan and native Metal Forward with structured fallback telemetry. All four fixtures pass SPIR-V and Metal-target compilation and reflection checks. Windows Vulkan and Apple M3 Metal image gates cover sRGB albedo, packed channels, tangent-space normal mapping, refraction, and pipeline reuse after edits. The Metal gate also checks missing-texture and missing-UV0 recovery. See the [Forward validation guide](../guides/forward-validation.md#native-gates) and [Apple M3 Release verification](../reports/delivery-history.md#v0184-metal-materialx-verification--2026-12-06). |
| Generated Standard Surface in Hydra | Experimental | Vulkan and Metal Hydra can opt in to a packaged profile for opaque, non-transmissive Standard Surface. It requires direct UV0 base-color, metalness and roughness images and a direct tangent-space normal map. The base color image is opaque and emission is constant. Unsupported graphs and missing resources select handwritten Forward with a diagnostic. OpenUSD 26.08 Open Chess Set runs exercised 25 generated draws and exact Tier 0 versus Hgi GPU-copy parity on each backend. See the [Windows RTX A5000 Vulkan evidence](../reports/delivery-history.md#generated-standard-surface-in-vulkan-hydra--2026-12-06) and [Apple M3 Metal evidence](../reports/delivery-history.md#v0184-metal-materialx-verification--2026-12-06). |
| Generated glTF PBR in Hydra | Experimental | The opt-in opaque profile accepts constant factors or UV0 base-color, packed G/B roughness/metallic, and tangent-space normal maps, with optional R-channel occlusion and sRGB emissive maps. Rejected graphs and missing images use the authored UsdPreviewSurface fallback. The installed fixture exercises edits and recovery on Windows Vulkan and Apple M3 Metal with OpenUSD 26.08. `BoomBox.gltf` has exact Tier 0 versus Hgi GPU-copy image parity on each backend. The Metal sample requires a larger scene heap and was validated at 256 MiB. See the [BoomBox evidence](../reports/delivery-history.md#boombox-in-generated-forward--2026-12-07). |
| Material ABI agreement | Supported | `merlin.material-abi/v1` is available in Core. Consumers declare the result fields they read and geometry inputs they can build. The compiler checks pass neutrality and the test suite compares SPIR-V and Metal reflection against each generated module by name, type and array size. Regression cases cover dropped, retyped and undeclared parameters. |
| Native Metal backend and residency | Validated | Available for offscreen Mesh Forward: native device/queue, build-time Slang artifacts with reflection/checksums and embedded metallibs, buffers/textures/samplers, heap residency, generation-checked argument-buffer tables with conventional fallback, frames-in-flight retirement, basic material/opacity mask, color/depth/primId/instanceId AOVs, CPU readback, capacity diagnostics, and Metal-specific telemetry. Backend/shader refactoring preserves the established images and execution contract; see the [v0.16.3 release record](../releases/v0.16.3.md) |
| Native Metal Forward lighting evidence | Validated | Local Apple M3 Debug/Release color/white fixtures validate stable-handle directional selection, compaction, camera-only and camera-light motion, exact repeated/restored AOVs, zero energy, extreme/degenerate axes and invalid-energy rejection/recovery. All 44 analytic center samples, including three normal-only SH directions per patch, have zero observed error under the packaged SH/Reinhard profile. Debug/Release each pass 33/33 without skips; PPM images and reports match exactly, with white OFF headroom, zero steady-state uploads/allocations/pipeline creation and clean API/shader validation. Independent RTX A5000 Vulkan/Apple M3 Metal native comparisons pass all 20 pairs in both Debug and Release, with at most 1/255 channel error (see the [Forward lighting design](../design/forward-lighting.md)) |
| Metal Gaussian rendering | Validated (CPU reference); Experimental (opt-in GPU) | Available: shared CPU reference and opt-in GPU projection/covariance/SH, compaction, frame-wide radix sort, gather and indirect ellipse raster. Renderer-owned immutable attributes and completion-safe scratch avoid CPU particle traversal, sorting and prepared-stream uploads on GPU camera frames. Partial edits, source/handle identity, in-flight frames, resize, opaque Mesh composition, RGBA8 (2 channel units), exact depth/IDs, budget fallback and installed execution have local Apple GPU tests. SortedStream and Tiled support `prefer` and `require` on the tested Apple M3; unsupported tile allocation selects GPU SortedStream in `prefer` and reports Unsupported in `require`. Pair overflow keeps the complete sorted draw on the GPU. Resource/address limits fall back to CPU in `prefer` and report errors in `require`. Per-resource telemetry is read after completion; Metal statistics expose separate residency/scratch live bytes and dispatch/device-copy counts. CPU Disabled mode remains the default/reference. Synthetic 64K/1M local captures show camera/edit improvements but static GPU recomputation can cost more than CPU cached streams. Local 5.8M-particle SH-degree-3 Garden display was checked in the native viewport and usdview/HgiMetal GPU copy, including preferred tiled fallback; Hydra environment variables and viewport CLI options expose the pool budgets. Controlled Apple M3 HgiMetal comparisons cover the public 8,192-particle corpus and deterministic 1M scene, static/camera images, per-sample upload checks and device stage timestamps where supported. The 1M GPU sorted path removes the 52 MB moving-frame prepared upload. CPU/GPU sorted streams and tiles now accumulate in RGBA32F, convert once to RGBA8 and evaluate ellipse coverage at pixel centers; an analytic low-opacity fixture anchors the corrected reference. The retained working target costs 16 bytes/pixel and Gaussian raster timestamps include conversion. Offscreen 65K/1M comparisons pass the unchanged two-step color bound and exact depth/IDs; the current scale capture has zero color difference, and forced overflow matches the sorted image. Current API-validated 40-sample HgiMetal static/motion captures have at most 1/255 sorted and 6/255 tiled differences on the public corpus and exact framed 1M images. Native viewport tile captures at both sizes have at most 1/255 difference and report actual tile selection without overflow or CPU fallback. Offscreen/AOV tests separately pass Metal shader validation. Total GPU and raster costs are recorded separately; clocks/power remain unpinned and broader hardware performance claims remain open. Earlier CPU raster was checked with the 5.8M-particle stage in native viewport and usdview/HgiMetal; the Slang CPU path was manually checked in HgiMetal. |
| Native Metal viewport presentation | Validated | Available: adapter-owned `CAMetalLayer`, renderer-owned drawable encoding, GPU-only offscreen-to-drawable presentation, resize/frames-in-flight safety, sRGB/Display P3 SDR policy with HDR explicitly rejected, vsync/drawable-count pacing, Dear ImGui integration, presentation telemetry, and exact offscreen reference parity |
| HgiVulkan host presentation bridge | Validated | Available: public-driver discovery, Hgi-owned color/depth/ID targets, Tier 0 upload fallback, and selected AOV GPU copy on validated OpenUSD 26.05/26.08 packages when their imported `hgiVulkan` target is present. Merlin borrows the Hgi Vulkan 1.3 device/graphics queue for its conventional renderer path, exports the bound supported images, copies them with explicit barriers, and releases each lease from Hgi command-buffer completion. Depth composition consumes the GPU depth texture; non-color Map downloads and caches the current target on demand. Multiple or mixed consumers retain eager CPU products. Runtime comparison evidence covers image parity and no color Map/upload or coarse wait through resize. Merlin-owned Vulkan remains 1.4. Direct sharing reports `public-texture-import-unavailable` because public Hgi cannot import a Merlin-owned `VkImage`, so GPU copy remains selected. |
| HgiMetal host presentation bridge | Validated | Available on validated OpenUSD 26.05/26.08 packages: Hgi-owned color/depth/ID targets receive same-device Metal GPU copies from leased renderer AOVs with completion-safe resize retirement and Tier 0 fallback. Depth composition remains on the GPU; non-color Map downloads and caches the current target with separate bridge telemetry. Renderer unsigned ID bits are preserved in signed Hgi targets through private GPU transfer buffers. Native AOV and usdview selection tests pass on Apple M3/OpenUSD 26.08; Mesh winding follows projection Y reflection. Direct sharing remains rejected because the public host texture-import contract is unavailable. |
| Hydra native and nested instancing | Supported | Available through the Hydra adapter |
| Bindless texture/sampler residency | Supported | Finite generation-checked tables, reserved fallback images, dirty Vulkan descriptor writes, deduplicated samplers, completion-safe replacement, and telemetry are available on negotiated devices |
| Bindless Forward and common GPU Scene ABI | Supported | Non-uniform-indexed Forward is automatically selected after feature/limit negotiation and has exact conventional-path image parity coverage. Persistent geometry/material/instance/draw tables are consumed by Vulkan and Metal; Gaussian identity shares the generation-checked slot boundary and Vulkan retains persistent source-attribute ranges. Conventional Forward remains the fallback |
| Asynchronous resource upload | Supported | A dedicated transfer family is selected when timeline semaphores are available; geometry uses cross-family concurrent buffers, sampled images use explicit ownership/layout transitions, and a single-queue path remains the fallback |
| VRAM budget and exhaustion | Supported | `VK_EXT_memory_budget` capacity/budget/usage is probed when available; all renderer device-local allocations have current/peak telemetry, an optional hard byte limit, and actionable `resource-exhausted` failure |
| GPU-driven indexed Mesh submission | Experimental | Opt-in Vulkan execution: the backend-neutral CPU oracle validates persistent candidates, visibility/frustum culling, stable compaction identity, arena-block-safe indirect command batches, and exact counters. Renderer settings v2 exposes disabled, preferred-with-fallback, and required selection plus culling controls. The Vulkan runtime retains candidates per frame context, uses frame-shared buffers across arena/pipeline batches, compacts device-local indirect commands, and executes indirect-count draws. Metal rejects required selection and reports preferred fallback. Local RTX A5000 1k/10k/100k static/motion evidence covers basic and textured materials with 2/4/8/16 vertex arena blocks, zero preparation draw visits/uploads and exact four-AOV Forward parity; recording grows with batch count. Generated artifacts retain conventional submission with explicit rejection/fallback, cached unique-variant preflight and completed-context descriptors; their recording remains linear. Cross-device/host timing and generated bindless execution are not claimed |
| Opaque Visibility Buffer, meshlet rendering, Mesh Shader, and Hi-Z | Unsupported | Unavailable |
| Structured render errors | Supported | The common boundary exposes stable invalid-request/token, resource-busy/exhausted, timeout, device-lost, unsupported, backend-unavailable, and backend-failure classes; Vulkan maps native failures into it |
| Host-neutral diagnostic sink | Supported | `merlin-diagnostic/v1` is available with stable codes, dispositions, source paths, and named recovery; Hydra forwards records to OpenUSD diagnostics and telemetry |
| Material diagnostic and fallback contract | Supported | `merlin.material-diagnostic/v1` is available in Core with stable per-category codes, material/element/node/input/document/target and generator/compiler context, the declared simplification, basic-material, and error-material ladder under host policy, and an evidence aggregate reporting the worst fallback reached. Records flatten onto `merlin-diagnostic/v1`, and Vulkan Forward exposes the aggregate through frame telemetry and the renderer capability report. |
| Standard OpenUSD Gaussian ingestion and rendering | Validated (CPU reference); Experimental (opt-in GPU) | Available on Vulkan: OpenUSD 26.05/26.08 `ParticleField3DGaussianSplat` through Hydra `particleField`, deterministic CPU preparation and sorting, procedural ellipse rasterization, mixed Mesh composition, IDs/picking, generation-checked persistent device-local position/covariance/opacity/SH ranges, zero-work static reuse, and range-only edits. Opt-in GPU preparation, frame-wide radix sorting, and sorted-stream indirect raster produce the image without a CPU-prepared upload and match the CPU-sorted reference image. Opt-in GPU tile binning produces verified per-tile pair ranges with bounded overflow, and opt-in compute tile raster composites them front to back with early termination, matching the CPU-sorted reference's depth and primId exactly and its color within a few rounding steps; an overflowing frame keeps the sorted-stream draws on the device. GPU-sorted frames skip the CPU preparation and sort unless validation against the CPU reference is requested; the CPU-sorted raster path remains the reference and fallback. Hosts select GPU execution through renderer settings `gpu_driven_gaussian`; Hydra hosts such as usdview use the `merlin:gpuDrivenGaussian:enabled` and `merlin:gpuDrivenGaussian:tiled` flag render settings, or the unlisted `merlin:gpuDrivenGaussian:mode` and `merlin:gpuDrivenGaussian:raster` names. Separate GPU preparation/sort/tile/raster timestamps and warmed static/motion 1M/5M/10M comparisons are available. Local RTX A5000 captures have exact sorted-stream four-AOV parity at all tiers. After the v0.16.0 quality fix, Vulkan CPU/GPU sorted-stream and tiled execution use an RGBA32F working attachment and one final RGBA8 conversion, with pixel-center ellipse evaluation. Current RTX A5000 1M/5M/10M static/motion captures pass the unchanged six-step tiled color bound; the prior 10M 8/10-step failing captures are retained as historical evidence. Float blend/blit support is negotiated and reported by `gaussian_float_color_frame_count`; tiled additionally requires float storage-image support, with required rejection/preferred sorted-stream fallback when unavailable. Gaussian reference images remove legacy per-splat quantization error. Depth/primId remain exact; depth-tied instanceId differences stay within the established 1% allowance. These local timings have unpinned clocks/power and are not universal gates. |
| Adaptive Gaussian tile bounds | Experimental | Enable per frame with `merlin:gpuDrivenGaussian:adaptiveBounds` or `--gaussian-adaptive-bounds`. Exact is the default. Apple M3 and Vulkan RTX A5000 passed offscreen image, identity and overflow checks. In usdview, Adaptive matched Exact RGBA8 at 120 camera poses across three M3 scenes and 80 poses across two RTX A5000 scenes. Telemetry reports pre-sort rejections, pair savings, saturation and early termination. GPU stage costs and total time vary by scene. [Sequence and offscreen evidence](../reports/delivery-history.md#v0170-paired-gaussian-sequences-and-quality-thresholds--2026-11-23) |
| High-resolution Metal Gaussian tiles | Experimental | Opt-in direct child lists at 7680×4320 with a 16,000,000-pair effective budget. Apple M3 HgiMetal captures matched flat viewport RGBA8 in both bounds modes. The selected schedule and GPU overflow reason are reported per frame. [Settings and fallback](../design/gaussian-rendering.md#high-resolution-hierarchical-tiles) |
| CPU Catmull–Clark (OpenSubdiv) | Experimental | Uniform CPU refinement, enabled by default for Hydra and opt-in for standalone builds. See [Subdivision](#subdivision). |
| GPU subdivision | Unsupported | Unavailable on Vulkan and Metal. |
| Directional Forward shadows | Experimental | One enabled directional light with opaque Mesh casters on Vulkan and Metal. Apple M3 passes the native shadow edge and exact camera depth and ID checks. OpenUSD 26.08 usdview Tier 0 and HgiMetal match all nine shadow captures, camera-depth checksums and receiver/caster picks. The initial shadow profile passed all four native Windows Vulkan Forward modes and matched the nine Tier 0 and HgiVulkan captures. See [Directional shadows](../design/forward-lighting.md#directional-shadows). |
| Forward alpha blending | Supported (subset) | Vulkan and Metal blend ordered Mesh draws after Gaussian composition and preserve the underlying depth and picking IDs. Native fixtures on RTX A5000 and Apple M3 cover CPU-sorted, GPU-sorted, and tiled Gaussians. See the [Forward composition contract](../design/forward-lighting.md#forward-transparency-and-gaussian-composition) and [validation](../reports/delivery-history.md#forward-transparency-and-metal-scene-switching--2026-11-30). |
| Production culling | Unsupported | See experimental GPU-driven indexed Mesh submission. |
| Vulkan/Hgi low-copy host presentation | Validated (GPU copy); Unsupported (direct sharing) | Selected color/depth/ID GPU copy is available with the validated HgiVulkan packages; CPU readback/upload remains the universal fallback. Non-color RenderBuffer Map downloads the current Hgi target only when a CPU consumer requests it. Same-device direct sharing is explicitly rejected as `public-texture-import-unavailable` on OpenUSD 26.05/26.08, and other external interop is unsupported. |
| Houdini, Husk, Hydra 1, and Maya integration packages | Unsupported | Unavailable |

Capability selection and fallback rules are in the
[GPU-driven rendering policy](../design/gpu-driven-rendering.md); the material
ownership and acceptance contract is the
[MaterialXGenSlang material boundary](../design/materialxgenslang-boundary.md).
Unsupported inputs must produce an actionable diagnostic or explicit fallback;
they are not implied to work by the availability of the surrounding adapter.

## Known limitations

### Forward lighting and output

- The native diagnostic profile uses one unshadowed directional source and
  the packaged diffuse SH environment. Explicit Forward uses up to eight
  directional, point, spot, rectangle and disk sources in stable handle order.
  Hydra accepts point-mode `SphereLight`, including `ShapingAPI` cone angle
  and softness, and selects one Radiance HDR, OpenEXR or textureless dome in
  scene-path order. Rectangle and disk lights use a fixed 16-sample integration with independent
  diffuse and GGX weights. Rectangles, disks, and domes support LightAPI color
  temperature. Very close receivers and near-mirror highlights can
  show sampling error. Both shapes pass native image checks on all four
  Windows Vulkan Forward paths. OpenUSD 26.08 usdview Tier 0 and HgiVulkan
  matched the area and dome captures on RTX A5000, including live radius edits
  and OpenEXR/Radiance image equivalence. On Apple M3, native Metal passes the
  rectangle and disk image checks. OpenUSD 26.08 usdview Tier 0 and HgiMetal
  match all 111 lighting captures, including area and dome light edits,
  OpenEXR/Radiance equivalence, and color temperature.
  Textured area emitters, sphere and cylinder area lights,
  area shadows, focus and IES shaping, other dome projections, and multiple-dome
  lighting remain unsupported. Spot lighting passes image checks on all four Windows
  Vulkan Forward paths and in usdview Tier 0 and HgiVulkan. Apple M3 passes the
  native spot fixture with Metal API and shader validation and the usdview
  light fixture in Tier 0 and HgiMetal. See the
  [direct light contract](../design/forward-lighting.md#explicit-direct-lights).
- Lit Forward exposes EV in `[-32, 32]` and None/Reinhard, with default 0 EV
  and Reinhard. Output evidence is from RTX A5000 Vulkan and Apple M3 Metal
  analytic fixtures and host center/image comparisons; representative-scene
  exposure quality is not yet validated. Gaussian, clear color and unlit
  diagnostic colors retain their existing policies. None clips at the RGBA8 AOV; ACES and HDR output remain
  unsupported. Display encoding follows the linear AOV in the host or native
  presentation path (SDR sRGB, and Display P3 on native Metal). There is no
  OCIO/ICC working-space conversion, gamut mapping or complete color management.
  See the [output contract](../design/forward-lighting.md#output-transform).
- usdview's Scene Lights, Default Camera Light, and Default Dome Light feed
  independent inputs to the Hydra renderer. The default dome supplies diffuse
  lighting, specular IBL for metallic-roughness Forward surfaces, and the
  OpenUSD Stinson Beach HDR background. Camera visibility
  controls the background independently of illumination. Windows Vulkan and
  Apple M3 Metal exercise these controls in Tier 0 and native Hgi presentation
  with OpenUSD 26.08. See the
  [Storm comparison](../reports/delivery-history.md#usdview-light-switches-and-kitchen-interior-views--2026-11-23)
  for the measured surface and background differences.
- The opaque MaterialX Standard Surface subset shades direct metalness and
  roughness constants or linear scalar textures with the same shared GGX lobe
  under the camera light, distant lights and specular dome illumination. The
  [specular constants](../design/forward-lighting.md#metallic-roughness-surfaces)
  control both direct and dome reflections. The
  [Open Chess Set gate](../guides/forward-validation.md#open-chess-set) uses
  controlled highlight probes alongside the scene. The original metalness
  and roughness probes ran on Windows Vulkan and Apple M3 Metal with
  OpenUSD 26.08. The specular constant probes produced matching center samples
  in Vulkan Tier 0 and HgiVulkan. See the
  [Vulkan verification](../reports/delivery-history.md#vulkan-open-chess-set-and-forward-host-verification--2026-11-24)
  and [Metal verification](../releases/v0.16.8.md#verification-evidence).
- Direct MaterialX [constant nodes](../design/forward-lighting.md#materialx-constant-nodes)
  supply Standard Surface base weight and color, metalness, specular roughness,
  specular weight, tint and IOR, emission weight and color, and transmission
  weight and tint. The Open Chess
  Set gate checks matching results for directly authored values and live node
  edits on Windows Vulkan with OpenUSD 26.08.
- Forward adds Standard Surface emission before the output transform.
  A direct UV0 color image can modulate the constant weight. Unsupported
  inputs and draws without the required UV0 use zero emission and report a
  fallback. See the [emission contract](../design/forward-lighting.md#emissive-radiance).
- Direct MaterialX images can name the Mesh `st` primvar through a vector2
  `geompropvalue` connection. A CPU-only Hydra regression covers UV0 binding,
  rejection of other primvar names and recovery after an input edit. See
  [MaterialX image coordinates](../design/forward-lighting.md#materialx-image-coordinates).
- Standard Surface opacity images use the Forward [opacity mask](../design/forward-lighting.md#opacity-masks).
  The CPU Hydra test covers binding and fallback. Native Vulkan conventional,
  bindless, GPU Scene and GPU-driven fixtures check color, depth and ID
  coverage. Windows usdview with OpenUSD 26.08 produced identical opacity
  images with Tier 0 readback and HgiVulkan GPU copy. The native Metal fixture
  verifies color, depth and ID coverage with Metal API and shader validation.
- Standard Surface [dielectric transmission](../design/forward-lighting.md#dielectric-transmission)
  uses the selected dome on a scene miss. Windows Vulkan validates screen-space
  refraction of opaque Mesh radiance in conventional, bindless, GPU Scene and
  GPU-driven Forward. Open Chess Set captures show the board through the pawn
  heads and match between Tier 0 and HgiVulkan on OpenUSD 26.08. Apple M3
  validates HDR refraction in native Metal direct and GPU Scene draws. The
  OpenUSD 26.08 Tier 0 and HgiMetal captures match across all 87 Open Chess
  Set image pairs, including 475 pawn pixels that respond to board emission.
  See the [Metal evidence](../reports/delivery-history.md#metal-forward-scene-refraction--2026-11-29).
  Thin-walled transmission and volumetric transport remain outside this profile.
- Cross-backend Forward lighting evidence compares center samples. Full-image
  Vulkan/Metal parity remains unverified, including with custom HDR environments.
- The Vulkan/Hydra and Metal/Hydra external gates cover two Kitchen_set
  interior views through bounded tumble, truck and zoom, with Camera Light
  ON/OFF and linear/sRGB output. The local scene has display colors and no
  material bindings. The native Metal viewport also presents the frame-all
  view in a 120-frame run. Broader scenes and unrestricted interactive
  navigation remain unvalidated. Motion and navigation gates measure first-frame
  correctness. A Vulkan usdview run measured generated Forward on a Kitchen_set
  cabinet material override. The generated image regression uses Open Chess Set.
  [Vulkan timing evidence](../reports/delivery-history.md#generated-forward-timing-in-two-additional-vulkan-host-scenes--2026-12-06)
- A Metal Kitchen_set session layer exercises PPM base-color texture
  sampling with the camera light and default dome. The diffuse-only Forward
  profile does not use roughness or metallic to shade these surfaces.
  OpenUSD 26.08 rejected the test RGBA8 sRGB PNG through the current
  `UsdUVTexture` decoder and Merlin selected the constant-material fallback.
  See the [material probe](../reports/delivery-history.md#v0167-metal-forward-validation--2026-11-23).
- Forward evidence is from RTX A5000 and Apple M3 with OpenUSD 26.08 host
  runtimes; other hardware and OpenUSD 26.05 device-host execution are not yet
  validated.

### Surface geometry and normals

The [surface geometry contract](../design/surface-geometry.md) defines the
semantics. Normals, tangent frames and tangent-space normal mapping are
implemented:

- Hydra accepts authored normals in all five interpolations, with optional
  indices. Missing normals on `catmullClark` and `loop` cages are generated
  smooth from the original polygons. Other Hydra polygon meshes generate
  triangle normals. Native meshes generate smooth, area-weighted normals per
  shared vertex. Authored values are renormalized. Zero-length or non-finite
  Hydra normals fall back to the triangle `Ng` with a `mesh.normals.degenerate`
  diagnostic. Native geometry records count degenerate normals. Malformed
  primvars reject the prim.
- Every Vulkan and Metal Forward entry, including generated material wrappers,
  builds one Slang surface context: `Ng` from screen derivatives of the
  object-space position, `Ns_base` from the inverse-transpose normal matrix,
  facing from the rasterizer and `Ns` after the hemisphere rule.
- Negative-determinant instances reverse the effective winding per draw
  (Vulkan pipeline variants and GPU-driven batches, Metal encoder state).
  `leftHanded` reverses winding before generation. Mesh `doubleSided` is
  ingested from Hydra and native descriptors and, like a double-sided material,
  disables culling; back faces flip `Ng` and `Ns_base`.
- `geometric-normal`, `shading-normal-base`, `normal` (final `Ns`) and
  `front-facing` debug views execute through renderer settings, render
  requests, the Hydra `merlin:debugView` setting and the native viewport.
  Color, depth and ID debug views remain rejected.
- Local Apple M3 evidence: 13 analytic image cases (interpolation, uniform,
  non-uniform, negative and nested transforms, reversed winding and
  double-sided material/Mesh) pass the native Metal conventional and GPU Scene
  paths with at most 1/255 channel error. The OpenUSD 26.08 usdview fixture
  (flat, `faceVarying`, `leftHanded`, negative scale, double-sided and culled
  back faces) passes on Tier 0 and HgiMetal with identical centers. On RTX
  A5000 (GPU capability CI, Debug/Release) the analytic gate passes Vulkan
  conventional, bindless, GPU Scene and GPU-driven Forward with the same
  1/255 bound, and the usdview fixture passes Tier 0 and HgiVulkan with an
  exact center comparison; lavapipe CI runs the native gate as well. All 24
  usdview normals centers agree between RTX A5000 Vulkan and Apple M3 Metal
  within 1/255 in both presentation modes. The MaterialX-generated Forward
  build passes the same gates and the generated material comparison in Debug
  and Release after shader ABI 12.
- Representative-scene evidence (Apple M3, Tier 0 and HgiMetal): Kitchen_set
  (1,788 meshes without authored normals, 363 `doubleSided`) changes by at
  most 5 of 120,701 pixels from v0.16.4 across the three gate viewpoints,
  linear/sRGB and Camera Light ON/OFF, comparable to 0–2 pixels between
  repeated runs of one build; no back face of a `doubleSided` Mesh is visible
  from those viewpoints. An X-mirrored Kitchen_set, culled from the wrong side
  in v0.16.4, has a front-facing view identical to the flipped original and
  X-negated world normals except 32 pixels on sub-pixel-thin geometry; lit
  differences come from the world-fixed SH environment. Native producers in
  this repository either author normals or are planar `+Z` meshes, whose
  generated normals equal the previous `+Z` fallback.
- Shared Mesh attribute preparation applies authored -> generated tangents
  for native and Hydra meshes. Hydra accepts a float3/float4 `tangents`
  primvar with every interpolation; generation uses texture coordinate set 0
  with MikkTSpace conventions and splits mirrored UV islands and seams. Native
  vertices shared by opposite UV handedness carry no vertex frame and are
  counted (`GeometryRecord::tangent_handedness_conflicts`).
- Every Vulkan and Metal Forward entry builds the tangent frame in the shared
  Slang surface context: vertex tangents transformed by `M3` with transform
  handedness, Gram–Schmidt against `Ns_base`, the screen-space derivative
  frame when a triangle has no consistent vertex frame, and `T`/`T.w` negated
  on double-sided back faces. Linear normal textures decode as `2t - 1` with a
  material green flip and xy scale and apply through that frame before the
  hemisphere rule. Conventional Vulkan binds the normal texture at set 0
  binding 1 and native Metal at texture/sampler 1; bindless, argument-table
  and GPU Scene paths read its table slots from the material.
- UsdPreviewSurface `emissiveColor` accepts finite nonnegative scene-linear RGB
  constants before the output transform. Connections and invalid values produce
  `hydra.material.emission` and use zero emission.
- UsdPreviewSurface `normal` <- `UsdUVTexture` is ingested when its
  scale/bias express the `2t - 1` decode (optionally with a negated green
  channel or scaled xy); identity scale/bias decodes as `2t - 1` with a
  `hydra.material.normal-map` diagnostic, other encodings disable the map.
  Normal maps on geometry without texture coordinates are disabled per draw
  and reported (`surface.normal-map.disabled`).
- `tangent` and `bitangent` debug views join the surface views.
- Local Apple M3 evidence: the analytic fixture's 21 cases, including
  generated and authored tangents, a 4x exaggerated green-flipped map, a
  tilted non-uniformly scaled frame, a mirrored instance, a double-sided back
  face, a mirror-seam derivative frame and a map without texture coordinates,
  pass the native Metal conventional and GPU Scene paths with at most 1/255
  channel error in all six debug views. The usdview normals fixture adds
  generated, green-flipped, mirrored and authored-tangent normal-map probes;
  all 60 Tier 0 and HgiMetal centers match the oracle exactly and agree
  between the presentation modes. On RTX A5000 (GPU capability CI
  [39101630195](https://github.com/animu-sphere/hydra-merlin/actions/runs/39101630195),
  Debug/Release) the 21 analytic cases pass Vulkan conventional, bindless,
  GPU Scene and GPU-driven Forward within the same 1/255 bound, and the
  MaterialX-generated Forward build passes after shader ABI 13. The usdview
  normals fixture
  ([39102861812](https://github.com/animu-sphere/hydra-merlin/actions/runs/39102861812))
  passes Tier 0 and HgiVulkan with identical centers; all 60 centers,
  including normal-map sign, flip, mirroring and authored tangents, agree
  with Apple M3 Metal within 1/255.
- Representative-scene evidence (Apple M3, Tier 0 and HgiMetal): Kitchen_set
  (1,788 meshes with texture coordinates, no authored tangents or normal
  maps) generates tangents for every Mesh; its lit images change by at most 3
  of 120,701 pixels from v0.16.5, within the 0–4 pixel variation between
  repeated runs. Pixels without a tangent frame lie on faces with zero UV
  area (82,792 of 275,656).
- The Open Chess Set gate validates direct MaterialX `normalmap` image
  connections on OpenUSD 26.08 with Tier 0 and HgiVulkan on Windows and
  Tier 0 and HgiMetal on Apple M3. They use the shared Forward tangent frame
  and texture decode. On Windows, all 87 images from the handwritten
  Open Chess Set gate match between Tier 0 and HgiVulkan. The generated
  Standard Surface fixture validates the same facing and hemisphere rules
  through the Vulkan tangent frame, including degenerate and missing UV0.
  See the [Open Chess Set gate](../guides/forward-validation.md#open-chess-set).

### Subdivision

- **Schemes and levels.** Explicit and default USD `catmullClark` support
  uniform levels 1–3. usdview maps Medium through Very High to these levels.
  Hydra selects the highest level at or below the request that fits the
  estimated 128 MiB working-memory limit per mesh. Low, `none`, hull and
  points use the polygon cage. Unsupported schemes such as `loop` and
  `bilinear` fall back to the cage.
- **Surface attributes.** Boundary and face-varying rules, holes, creases,
  corners and indexed UV seams are supported. Refined UVs, display color and
  opacity feed the triangle stream. Refined normals and tangent frames are
  generated by shared surface preparation.
- **Evidence.** Core positions and UVs pass comparison with OpenSubdiv Far at
  matching levels. Windows Vulkan usdview exercises the authored fixture,
  points, topology and sharpness edits, complexity changes and zero-work
  static frames. Open Chess Set changes at every Complexity step in both
  Storm and Merlin. Returning to Low restores the initial image in each
  renderer. The installed native Vulkan consumer renders Teapot and
  the indexed-UV seam fixture. Teapot and Kitchen_set compare level 1
  with the polygon cage in Windows Vulkan usdview. Both reuse the plan
  for a points-only edit. See the
  [scene measurements](../reports/delivery-history.md#cpu-catmullclark-scene-verification--2026-11-25).
  Apple M3/OpenUSD 26.08 passed the same usdview fixture in Tier 0 and
  HgiMetal. With aligned screenshot crops, the surface debug views and
  indexed UV seam captures match Windows Vulkan within 1/255 per channel.
  Refined-wire rendering has backend-dependent pixel coverage. An
  installed native Metal consumer rendered Teapot and the indexed-UV strip
  with the same triangle counts as the Vulkan baseline. Teapot and
  Kitchen_set reuse their refinement plans for points-only edits on Metal.
  The backend uploads the edited mesh in full. See the
  [Metal validation](../reports/delivery-history.md#metal-subdivision-validation--2026-11-28).
  The native USD viewport keeps its level-zero policy.

### Gaussian rendering

- The CPU-sorted stream cache checks the same preparation inputs on Vulkan
  and Metal. Vulkan can reuse a compatible CPU stream after GPU-only frames.
  See the [temporal reuse contract](../design/gaussian-rendering.md#temporal-gaussian-reuse).
- The Vulkan 1M fixture at 4K has exact CPU and GPU sorted-stream color, depth
  and ID parity in static and moving comparisons on RTX A5000. All six image
  comparisons pass, including flat Exact and Adaptive. See the
  [4K validation](../reports/delivery-history.md#vulkan-4k-gaussian-id-parity--2026-11-28).
- At 8K, flat tile raster exceeds the default pair budget and uses the GPU
  sorted stream. The 8K fixture passed native image comparisons on RTX A5000
  with a larger pair budget. See the
  [resolution measurements](../reports/delivery-history.md#vulkan-flat-gaussian-tiles-at-4k-and-8k--2026-11-28).

### Other

- Metal builds do not produce `merlin-headless` or `merlin-benchmark`.
- Linux real-GPU, native Wayland and Linux Hydra-host execution are not yet
  validated; lavapipe has no hardware timing threshold.
- Hardware timings use unpinned clocks/power and are not universal gates.
