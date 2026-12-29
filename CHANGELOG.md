# Changelog

All notable changes to hdMerlin will be documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project intends to follow [Semantic Versioning](https://semver.org/)
after its public API and release process are established.

## [Unreleased]

## [0.18.10] - 2026-12-29

### Fixed

- The Merlin Hydra plugin now converts Sphere, Cube, Cone, Cylinder, Capsule
  and Plane prims to meshes so they appear alongside authored meshes (#239).

## [0.18.9] - 2026-12-28

### Fixed

- Captures trained on sRGB images can now use `merlin:gaussianSrgbRadiance`
  to decode the blended Gaussian layer before composition with linear meshes.
  The default preserves linear input. Sorted and tiled paths share this
  behavior on Vulkan and Metal (#237).

## [0.18.8] - 2026-12-28

### Fixed

- HgiVulkan now converts the Hydra `normal` AOV on the GPU, avoiding a CPU
  readback and upload on every displayed frame. CPU decoding remains available
  when GPU copy is unavailable (#235).

## [0.18.7] - 2026-12-28

### Added

- Hydra hosts can request the final world-space shading normal as the
  `normal` AOV, alone or alongside color, without changing `merlin:debugView`
  (#233).

## [0.18.6] - 2026-12-27

### Fixed

- HgiVulkan picking and selection highlighting now prefer host-cached memory
  when reading depth and ID buffers, avoiding slow CPU reads from upload
  memory (#231).

## [0.18.5] - 2026-12-27

### Added

- Hydra hosts can read the latest frame number, CPU completion wait and
  available GPU execution time through `GetRenderStats()` (#228).

## [0.18.4] - 2026-12-26

### Added

- Hydra hosts can query Hgi transfer modes, fallback reasons, transfer counts
  and byte totals through `GetRenderStats()` without enabling regression logging.
- The [glTF host session](formations/gltf-host-session/README.md) opens
  `.gltf` and `.glb` directly in usdview with Merlin using the pinned
  usd-gltf-plugins v0.18.0 Lookdev package on Windows.
- MaterialXGenSlang evaluates Standard Surface image UV placement through
  `place2d`, including both transform orders. Editing placement values reuses
  the generated module and its Vulkan Forward pipeline.
- The Standard Surface compiler accepts stock color and float `tiledimage`
  nodes. The calibration and reduced Wood fixtures check target reflection,
  clamped and repeated sampling, and pipeline reuse on native Metal.
- MaterialXGenSlang evaluates the opaque metallic-roughness subset of glTF PBR
  and OpenPBR, including channel extraction for packed textures. Registered
  Vulkan Forward modules use the evaluated metalness and roughness with the
  shared Forward lighting policy.
- Generated MaterialX surfaces accept a direct `normalmap` with scalar or
  per-axis scale. Vulkan Forward supplies the shared world-space tangent frame
  and keeps the base shading normal when a fragment has no usable frame.
- GPU-free validation compiles the generated MaterialX surface fixtures
  into Metal Forward and opaque capture shaders and checks their reflected
  bindings. The Vulkan image gate reports MaterialX generation, first-use and
  warm timings and verifies reuse of generated pipelines and shader modules
  after material edits.
- The native Metal API accepts registered generated MaterialX Forward and
  opaque-capture libraries. The backend binds reflected material parameters
  and textures, reuses pipelines after edits, and reports handwritten Forward
  fallback when a draw cannot use the registered material.
- Vulkan and Metal Hydra builds can package an opt-in generated Standard
  Surface profile for opaque materials with direct UV0 base color, metalness,
  roughness, and normal maps. Hydra reports the reason for selecting
  handwritten Forward when an input or image falls outside the profile.
- The opt-in Hydra glTF PBR profile evaluates opaque UV0 base-color images,
  linear packed roughness and metallic channels, and tangent-space normal
  maps. Factor and texture edits reuse the generated pipeline. A missing
  image selects UsdPreviewSurface until the image binding is restored.
- Generated opaque glTF PBR evaluates the BoomBox graph's named outputs,
  R-channel occlusion for indirect light, and sRGB emissive textures.
  Authored alpha connections are ignored in OPAQUE mode.

- Native Vulkan callers can opt into experimental reuse of completed
  Gaussian GPU streams with `RenderRequest::reuse_gaussian_gpu_stream`.
  Compatible sorted-stream frames skip GPU preparation, radix sort and
  gather while drawing against the current Mesh depth. The
  [design](docs/design/gaussian-rendering.md#temporal-gaussian-reuse)
  describes the eligibility rules and local measurements.

### Changed

- Vulkan retains its CPU-sorted Gaussian preparation across GPU-only frames.
  Returning to compatible Gaussian data, camera, target extent and picking
  IDs reuses the prepared stream and skips the CPU sort.

### Fixed

- Static views now converge once the first HgiVulkan copy into the current
  target completes, even when later submissions remain in flight.
- Hydra preserves constant UsdPreviewSurface `emissiveColor` in scene-linear
  RGB and reports unsupported connections or invalid values.
- The MaterialX artifact generator resolves relative XIncludes from the
  input document's directory. An explicitly selected Chess Set material can
  compile when its unsupported subsurface lobe has zero weight.
- The MaterialX compiler accepts explicit Standard Surface library defaults
  and empty `surfacematerial` displacement slots in the opaque generated
  subset. Connected displacement and unsupported non-default inputs retain
  structured diagnostics.
- Vulkan Forward uses the handwritten material for draws that lack the UV0
  required by a generated material and reports the missing input. Draws with
  UV0 can use the same material's generated pipeline in the same frame.
- Vulkan includes a generated backdrop in the opaque capture for refraction
  even when a transmissive draw uses handwritten Forward because UV0 is
  missing. Generated opaque capture pipelines use the same diagnostic and
  fallback policy as the main Forward pass.

## [0.18.3] - 2026-12-05

### Added

- Explicit Forward shades USD `RectLight` on Vulkan and Metal with one-sided
  diffuse and GGX integration, world-space area normalization, and independent
  diffuse and specular weights.
- A USD `DomeLight` with no texture supplies uniform colored diffuse light,
  specular reflections, off-screen refraction radiance, and a background with
  independent camera visibility.
- Explicit Forward shades USD `DiskLight` on Vulkan and Metal with one-sided
  diffuse and GGX integration, including scaled ellipses and area normalization.
- USD `DomeLight` accepts scene-linear OpenEXR lat-long textures for diffuse
  and specular lighting, off-screen refraction radiance, and the background.
- USD `RectLight`, `DiskLight`, and `DomeLight` apply enabled color temperature
  to their authored color, with a neutral 6500 K default and live edits.

### Changed

- Updated the backend contract to 22 and the Forward shader ABI to 32.

## [0.18.2] - 2026-12-01

### Added

- Vulkan and Metal Forward composite back-to-front alpha-blended Mesh draws
  over the Gaussian result while preserving the underlying depth and picking
  IDs. Hydra enables blending for the supported constant opacity inputs.
- Blended transmissive surfaces shade against the opaque and masked Mesh
  refraction capture and apply their fractional opacity to the composited result.

### Fixed

- Metal refreshes Mesh, texture, and sampler resources when switching between
  scenes that reuse the same resource handles and revisions.
- Forward reconstructs scene depth locally at subpixel refraction hits and
  filters radiance across depth-consistent samples, reducing speckling on
  refractive surfaces such as the Open Chess Set pawns.

## [0.18.1] - 2026-11-30

### Added

- Vulkan and Metal Forward render shadows from one enabled directional light
  using opaque mesh casters. Hydra reads USD `DistantLight` with
  `ShadowAPI` and `inputs:shadow:enable`. The shadow attenuates that light's
  direct diffuse and specular terms and preserves camera depth and picking.

### Changed

- Directional shadow maps have twice the linear resolution and smoother
  edges from subtexel filtering.
- Forward shadow data and host AOV identifiers change the backend contract
  to 20 and the shader ABI to 30. Rebuild SDK consumers and shader artifacts
  together.

### Fixed

- usdview picks the correct mesh after live stage edits. The Hydra adapter
  emits Hydra primitive IDs and converts camera clip depth before rasterization
  so usdview can reconstruct the hit position from depth.

## [0.18.0] - 2026-11-29

### Added

- Metal GPU tile raster offers opt-in direct child lists at 7680×4320 with
  an effective 16,000,000-pair capacity. Hydra exposes
  `merlin:gpuDrivenGaussian:highResolutionTiles`. The backend defaults to
  flat scheduling and reports the selected schedule and overflow reason.
  Overflow preserves the complete GPU sorted-stream draw.
- Hydra scripts can set `merlin:gpuDrivenGaussian:tilePairCapacity` to share
  a fixed Gaussian tile budget across timing runs or exercise overflow.
- Explicit Forward lighting supports unshadowed point lights alongside distant
  lights. Hydra reads USD `SphereLight` with `treatAsPoint` enabled and applies
  inverse-square falloff from the authored world position.
- Point-mode USD `SphereLight` supports `ShapingAPI` cone angle and softness
  for unshadowed spot illumination. Cone and transform edits reuse the Forward
  pipeline.
- Forward MaterialX Standard Surface metals reflect the selected HDR dome on
  Vulkan and Metal. Specular roughness controls reflection blur, and hiding the
  dome backdrop retains its illumination.
- Hydra Forward supports constant MaterialX Standard Surface `emission` and
  a constant or direct UV0 image for `emission_color`. Emission remains visible
  with all lights off and passes through the scene exposure and tone mapping.
- Forward uses authored MaterialX Standard Surface `specular`, `specular_color`,
  and `specular_IOR` constants under directional and HDR dome lighting. Editing
  these values reuses the existing pipeline.
- Hydra Forward accepts direct MaterialX `constant` nodes for Standard Surface
  base weight and color, metalness, specular roughness, specular weight, tint
  and IOR, and emission and transmission weights and colors.
- Hydra Forward accepts a MaterialX `geompropvalue` vector2 connection naming
  `st` as the UV0 source for supported Standard Surface images.
- Hydra Forward can cut out MaterialX Standard Surface meshes with a direct
  UV0 opacity image. Rejected fragments write neither depth nor picking IDs.
- Vulkan and Metal Forward refract opaque Mesh radiance through tinted
  MaterialX Standard Surface transmission and sample the HDR dome on a miss.
  Constant weight and tint edits reuse the pipeline. The Open Chess Set gate
  checks that the board is visible through both pawn head materials.
- Hydra builds enable OpenSubdiv by default. usdview Complexity requests the
  same levels as Storm. Large meshes use the highest requested refinement
  that fits the CPU working-memory budget.
- `merlin-benchmark` accepts a Gaussian tile pair capacity for high-resolution
  captures and reports the pair counts when tile raster falls back on overflow.

### Changed

- Backend contract 19, shader ABI 28 and GPU Scene ABI 8 carry the Forward
  dielectric transmission parameters, specular factors, and emissive and
  opacity texture bindings. The Forward shader ABI adds Vulkan opaque scene
  and Metal opaque scene color and depth bindings, a clip-to-world matrix
  for positional lighting, and spot cone constants. Renderer settings schema
  5 carries the Metal tile scheduling opt-in. The backend and shader ABIs
  carry the selected schedule, overflow reason, and Metal child-list data.
  Rebuild SDK consumers and shader artifacts.

### Fixed

- Hydra Smooth Shaded generates smooth vertex normals for subdivision cages
  without authored normals at Low complexity and after refinement falls back
  to the cage.
- Gaussian CPU and GPU preparation use the same projected covariance inversion
  order, fixing three differing particle IDs in the static Vulkan 4K fixture.

## [0.17.0] - 2026-11-25

### Added

- Opt-in contribution-aware Gaussian tile bounds for Metal and Vulkan. Adaptive
  bounds use the projected conic and raster alpha floor to reject whole
  Gaussians before sorting and reduce Gaussian-tile pairs. Exact remains the
  default. Telemetry reports pre-sort rejections, tile pair savings, saturation
  and tile early termination.
- Experimental CPU Catmull–Clark refinement for native Mesh and Hydra,
  enabled with `MERLIN_ENABLE_OPENSUBDIV=ON`. Uniform levels 1–3 preserve
  authored subdivision tags and indexed UV seams. Points-only edits reuse
  the refinement plan, and unsupported inputs fall back to the polygon cage.

### Changed

- Renderer settings schema 4 carries the adaptive bounds setting. Backend
  contract 10 and shader ABI 17 carry the preparation and raster counters.
  Rebuild SDK consumers and shader artifacts.

## [0.16.8] - 2026-11-23

### Added

- Hydra Forward reads the direct MaterialX Standard Surface base-color and
  tangent-space normal image connections used by Open Chess Set. Vulkan and
  Metal sample tagged sRGB textures in linear space, and Hydra decodes 8-bit
  JPEG and PNG channel layouts through Hio.
- Hydra Forward evaluates MaterialX Standard Surface metalness and specular
  roughness from constants or direct linear UV0 images. Camera and distant
  lights use shared GGX highlights with diffuse dome lighting available.
- The Open Chess Set usdview gate checks all four material inputs on the board
  and both sets of pieces. Controlled probes measure reflection and highlight
  width with camera and distant lights, each with the dome on and off.

### Changed

- Hydra shares resolved textures and equivalent sampler states across materials,
  reducing scene heap and sampler-slot usage for repeated USD references.
- Backend contract 8, shader ABI 15 and GPU Scene ABI 3 carry the new scalar
  texture bindings and view-direction constants. Rebuild SDK consumers and
  shader artifacts.

## [0.16.7] - 2026-11-23

### Added

- An OpenStrata Hydra build intent and a Gaussian PLY host-session smoke test
  for the `gaussian-ply` importer and the Merlin render delegate.
- Configurable world-space cameras for the external Forward navigation test,
  with two Kitchen_set interior views.

### Changed

- Hydra Forward responds independently to usdview's Scene Lights, Default
  Camera Light and Default Dome Light. The default dome uses OpenUSD's
  Stinson Beach HDR for diffuse lighting and the viewport background.
- The Merlin delegate follows usdview's smooth, flat, geometry-only, wireframe
  and points display modes on Vulkan and Metal. Geometry-only uses display
  color, and wireframe-on-surface hides occluded edges.
- Backend contract 7 and shader ABI 14 carry explicit host lights and the
  dome background. Rebuild consumers and shader artifacts with the renderer.

## [0.16.6] - 2026-10-18

### Added

- The tangent-frame and normal-mapping part of the surface geometry contract.
  Core prepares Mesh tangents with an authored -> generated -> derivative
  priority: generation follows MikkTSpace conventions and welds corners by
  point, texture coordinate, normal and handedness, so mirrored UV islands and
  seams are not averaged. Hydra reads a float3/float4 `tangents` primvar.
  Every Vulkan and Metal Forward entry builds the tangent frame in the shared
  Slang surface context, falls back to the screen-space derivative frame, and
  decodes and applies linear tangent-space normal textures through it.
  UsdPreviewSurface `normal` connected to `UsdUVTexture` becomes the material
  normal texture, with its scale/bias mapped to the normal scale and green
  channel flip. Normal maps on geometry without texture coordinates are
  disabled per draw and reported. `tangent` and `bitangent` debug views join
  the surface views.
- Tangent-frame and normal-map cases in the analytic surface geometry image
  fixture and in the usdview normals fixture.

### Changed

- Backend contract 6, shader ABI 13 and GPU Scene ABI 2: `DrawVertex` gains a
  tangent (64-byte stride), `MaterialConstants` the normal-map policy and
  table indices, `GpuMaterial` the normal texture, and the conventional Vulkan
  material set a normal texture at binding 1. Rebuild consumers, shader
  artifacts and binaries.

## [0.16.5] - 2026-10-18

### Added

- The Mesh normal part of the surface geometry contract. Core prepares
  normals for native and Hydra meshes with one authored -> generated -> `Ng`
  priority; degenerate authored normals fall back to `Ng` with diagnostics.
  Every Vulkan and Metal Forward entry builds one shared Slang surface context
  with `Ng`, `Ns_base`, `Ns` and facing. Mirrored instances reverse winding,
  Hydra Mesh `doubleSided` is ingested, and double-sided back faces flip their
  normals. `geometric-normal`, `shading-normal-base`, `normal` and
  `front-facing` debug views run through renderer settings, the Hydra
  `merlin:debugView` setting and the native viewport.
- Analytic surface geometry image fixtures for native Vulkan/Metal Forward
  paths and a usdview normals fixture for Tier 0 and native Hgi presentation.
  The external Forward scene gate raises the Metal scene heap to 1 GiB by
  default so Kitchen_set runs on Metal.

### Changed

- Native meshes without normals now use generated smooth normals instead of
  `+Z`. Backend contract 5 and shader ABI 12 (`MaterialConstants`
  `surface_policy` and the object-position interstage value) require rebuilt
  consumers, artifacts and binaries.

## [0.16.4] - 2026-10-18

### Added

- Lit Forward exposure in EV and selectable None/Reinhard tone mapping through
  per-frame Core requests, Vulkan/Metal, Hydra render settings and the native
  viewport. Default 0 EV/Reinhard preserves the previous output; invalid EV,
  unknown modes and unavailable ACES are rejected. Alpha, depth and IDs retain
  their existing semantics. Gaussian, clear color and unlit diagnostics retain
  their output policy. Backend contract 4 and shader ABI 11 require rebuilt
  consumers, artifacts and binaries.
- The GPU capability workflow requires executed native Vulkan output gates and
  a MaterialX-enabled Debug/Release generated Forward build, and the offline
  backend comparator accepts host exposure/tone-mapping reports.

## [0.16.3] - 2026-10-13

### Changed

- Vulkan and Metal backend implementations are split into execution,
  Forward, Gaussian, GPU Scene, pipeline, resource, readback and presentation
  units. Core owns shared Forward draw transforms, material packing and Slang
  shading/table policy. Native Metal Forward, GPU Scene, color conversion and
  presentation now use build-time Slang artifacts with reflection, checksums
  and embedded metallibs, including installed SDK consumers, instead of an
  inline MSL library compiled at backend creation. Rendering semantics and
  supported material/backend coverage are preserved.

- Documentation now follows explicit ownership rules: the README is a short
  entry point, the support matrix owns current support with a
  Supported/Validated/Experimental/Unsupported status per capability and a
  known-limitations section, `docs/roadmap/current.md` tracks the v0.16.x
  Forward stabilization series, and the Forward lighting design defines the
  contract while run procedures move to new viewport and Forward validation
  guides. Core CI checks repository-relative Markdown links and rejects
  completed tasks in the current roadmap.

## [0.16.2] - 2026-10-12

### Added

- Shared GPU-independent diffuse-environment loading and Lambert SH projection,
  with embedded packaged coefficients verified against the source HDR and
  installed Core consumption. Native Forward fixtures isolate three environment
  directions; an offline Vulkan/Metal comparator checks independent native and
  linear/sRGB host center evidence and rejects stale or incomplete reports.
  Independent RTX A5000 Vulkan/Apple M3 Metal comparisons pass all 20 native
  pairs per Debug/Release configuration within 1/255 and all 24 host pairs
  per Tier 0/Hgi mode with zero observed error.

- Metal Forward host fixtures now compare native/Tier 0 center RGB and
  Tier 0/HgiMetal images for Camera Light ON/OFF and linear/sRGB output.
  Independent camera-sweep and Qt navigation comparisons retain first-frame
  replay checks, resource counters and host traces. Refreshed SH/Reinhard
  captures retain white OFF headroom in both output modes; all 851 host image
  pairs match exactly. Independent Vulkan/Metal host centers also match exactly.
- Native Metal Forward image fixtures cover color/white patches, camera-light
  ON/OFF inputs, world-space light independence from camera motion, rotated and
  returned cameras, zero energy, stable-handle selection through table compaction,
  extreme/degenerate axes, invalid-energy rejection and recovery. PPM images
  and analytic center comparisons accompany exact repeated/restored AOV checks
  and zero steady-state uploads, allocations and pipeline creation. Local Apple
  M3 Debug/Release validation passes all 44 analytic centers under the updated
  SH/Reinhard profile; independent Vulkan/Metal native centers agree within 1/255.
- Opt-in external multi-mesh USD Forward navigation fixtures, configured with
  `MERLIN_FORWARD_SCENE`, preserve authored geometry/materials and exercise
  Camera Light ON/OFF and linear/sRGB output through Qt tumble/truck/zoom.
  Immediate/settled replay and restored images must match exactly without
  geometry fetch/upload or new pipelines; Tier 0/HgiVulkan comparison retains
  independent images, scene identity, clipping observations, counters and traces.
  Three independent frame-all-relative starting views now exercise 288 immediate
  captures per presentation path and 649 Tier 0/HgiVulkan comparisons, with
  version-2 scene evidence recording view recipes and starting camera matrices.
- Independent Forward first-frame camera sweeps cover color/white patches,
  linear/sRGB output and Camera Light ON/OFF. Each immediate moving frame must
  render once and exactly match its settled pose, including the return leg,
  without geometry fetch/upload or pipeline creation. Optional Tier 0/HgiVulkan
  comparison retains all references and moving images, counters and traces in
  the GPU capability workflow. General interactive navigation, Kitchen, other
  SDKs and unrestricted interactive timing remain separate quality gates.
- Focused Forward image fixtures for Camera Light ON/OFF, rotated/returned
  cameras, color/white patches, explicit zero energy, and handwritten/generated
  Vulkan material parity. Independent usdview CTest gates check linear/sRGB
  output, native/Tier 0 center samples and optional Tier 0/HgiVulkan images,
  retaining images, counters and traces. OFF explicitly tests the current
  no-source diagnostic fallback. Kitchen/navigation and Metal parity remain
  separate quality gates.
- Independent hosted Windows Hydra compilation CI for the pinned OpenUSD 26.05
  and 26.08 shared Release SDKs. The gate builds the native HgiVulkan bridge,
  checks CPU adapter contracts and shader ABI, links installed Core/Vulkan consumers,
  and loads the installed plugin without rendering. Missing/skipped required
  cases and accidental host/device test selection fail the evidence check.
  SDK provisioning verifies artifacts and VMA without a preinstalled toolchain;
  OpenUSD device/render validation remains in the separate capability workflow.

### Fixed

- Hydra indexed primvar caches now handle OpenUSD's `primvars/name:indices`
  dirty locators. Authored face-varying normals, colors and UVs follow handedness
  edits; an indices-only normal edit and exact image restoration avoid points/
  topology refetch and triangulation.
- Vulkan host capability CI now uses the digest-pinned OpenUSD 26.08 Vulkan
  Lookdev artifact, a checksum-pinned official testusdview launcher and the
  runner's matching Python 3.13.14 x64 interpreter/library/headers. Missing or
  skipped required Forward/AOV/install tests fail the gate instead of allowing
  a no-test success; SDK-only 26.05/26.08 compilation stays separate.
- Metal Forward now evaluates the packaged SH ambient fill and applies the same
  Reinhard compression as Vulkan before the linear RGBA8 color AOV. Its
  conventional, argument-buffer and GPU Scene paths share this shading function.
  White Camera Light OFF now requires color headroom in native and host fixtures;
  the former uncompressed saturation exception is removed. Vulkan's configurable
  HDR environment remains available. Refreshed Apple M3 Debug/Release
  compilation/runtime and Tier 0/HgiMetal host gates pass. Independent backend
  comparisons establish bounded default-output center parity.

- Metal Mesh/Gaussian composition regression now independently captures the
  opaque Forward response and Gaussian alpha, then checks their composite
  within one RGBA8 step. Depth, picking, green occlusion and CPU/GPU
  differential gates remain intact under the compressed Mesh output.
- Metal Forward Tier 0 fixtures now disable the HgiMetal bridge at delegate
  creation through `MERLIN_HYDRA2_DISABLE_HGI_METAL_BRIDGE=1`, ensuring the
  reference actually uses CPU readback. Separate HgiMetal cases require GPU
  copy and fail on fallback. Metal host runs enable API validation; native
  Metal gates retain shader validation separately.
- Forward directional lighting now selects the smallest stable light handle
  rather than the first dense table slot, preventing unrelated light removal
  from changing the rendered illumination. Vulkan and Metal share normalization,
  including a +Z recovery for degenerate axes and finite extreme-scale handling;
  invalid selected color/intensity is rejected. Zero intensity and the existing
  no-directional-light diagnostic fallback remain explicit. CPU/install and
  Vulkan/Metal image regressions and independent native/host center comparisons
  cover the shared default-output contract.
- Hydra distant lights now convert UsdLux radiance, angle, normalize, exposure
  and diffuse to a face-on Lambert response. Hdx's 15000/0.53-degree camera
  light becomes approximately 0.321 rather than a 15000 shading multiplier,
  without changing global exposure. Authored distant-light images also change;
  native Core intensity keeps its direct-response meaning. Invalid input,
  overflow and angles above the current 180-degree approximation limit report
  `hydra.light.invalid-parameters` and retain the previous light atomically
  (or omit an invalid initial light). CPU integration and actual Sprim transport
  regressions are required in the hosted Hydra compilation gate.
- Hosted Hydra CPU/package tests now provision the pinned Vulkan loader DLL
  separately from the copy-only development SDK, without installing a driver.
- Shader manifest generation now initializes CMake script policies, enabling
  its `IN_LIST` checks on supported CMake 3.x versions as well as CMake 4.x.
- Hydra SDK consumption now rebinds producer Python header directories on
  imported OpenUSD targets to the validated consumer Python includes. Hosted
  Hydra CI pins Python 3.13.14 to satisfy the 26.05 SDK's exact patch requirement.
- The Vulkan offscreen smoke now has `gpu`/`runtime` CTest labels, keeping it
  out of hosted compilation and SDK package checks that exclude device execution.
  Unfiltered local and Linux lavapipe validation still run it.

## [0.16.1] - 2026-10-05

### Added

- Linux Vulkan CI now builds Debug/Release with pinned Vulkan SDK 1.4.350.1
  and Slang 2026.8, validates production SPIR-V, and runs Mesa lavapipe
  headless, Gaussian, resource-lifetime/update, X11 viewport and install-tree
  consumer checks. Required runtime skips, a wrong driver/API and missing
  validation fail the evidence gate. Software execution has no timing threshold;
  native Wayland, Linux Hydra and other GPU evidence remain separate follow-ups.
- usdview regressions now send Qt mouse clicks through the host pick task,
  checking prim selection, background deselection, movement/resize, selection
  highlighting and visible axis overlays. Apple M3/OpenUSD 26.08 Tier 0 and
  HgiMetal images match exactly across all 21 compared phases.
- Hosted PR and SDK release checks now run GPU-free source, shader/ABI and
  install-tree consumers. Installed Vulkan/Metal execution has separate GPU
  tests with CTest fixtures; Metal runtime/capability checks run weekly or on
  manual dispatch in Debug/Release, retaining explicit capability skips.

- Native HgiVulkan presentation now copies depth, primId and instanceId into
  retained Hgi targets alongside color. Depth composition uses the GPU texture;
  selection and CPU consumers download non-color AOVs only on RenderBuffer Map,
  once per current target version. Normal unselected usdview frames avoid all
  image readback. Exact depth/ID checks cover motion, resize, removal and Tier 0
  recovery; host selection and existing image comparisons retain validation.
  Bridge download count/bytes/time are reported separately from renderer
  readback.

- HgiMetal now copies all four supported AOVs into retained Hgi targets too.
  Depth composition stays on the GPU; depth/ID Map downloads and caches the
  current target on demand. Exact AOV tests cover motion, odd-sized resize,
  removal, repeated Map and Tier 0 recovery. usdview selection exercises ID
  downloads, while normal Gaussian host frames perform zero image readback.
  Metal download count/bytes/time are reported separately from renderer counters.

### Fixed

- Vulkan lifetime tests size their exhaustion limit from the constructor's
  retained allocations, preserving the same render-time denial on dedicated
  and unified-memory devices such as lavapipe.
- The Vulkan/Metal viewport's GLFW input and presentation adapters no longer
  require OpenGL development headers on minimal Linux build environments.
- Linux Vulkan SDK metadata now reads the version above the architecture
  directory instead of reporting `x86_64` as the SDK version.
- HgiMetal host projection correction now follows the render driver even when
  the Metal copy bridge is disabled, fixing upside-down Tier 0 output and
  incorrect click picking. Diagnostic depth readback also preserves the native
  depth texture used by Hdx composition, fixing missing/incorrect axis overlays
  when GPU color and CPU coverage diagnostics are used together.

- Vulkan image readback now orders writes to reused staging buffers. HgiVulkan
  Map downloads likewise order staging reuse, and native Hgi color targets
  declare attachment usage for Hdx selection highlighting.

- Vulkan Gaussian CPU/GPU sorted-stream and tiled execution now blend into an
  RGBA32F working target where blend/blit support is available, then convert
  once to the public RGBA8 color AOV. This fixes low-opacity blend stagnation
  and dense-stack rounding differences. Fragment ellipse evaluation uses the
  pixel center rather than interpolated quad offsets. RTX A5000 1M/5M/10M
  static/motion comparisons retain the six-step tiled bound; the historical
  v0.16.0 failing reports remain available. Legacy sorted-stream rendering
  remains the format fallback; tiled execution requires the float target.
  `gaussian_float_color_frame_count` reports selection, and Gaussian raster
  timestamps include final color conversion. Gaussian reference images change
  to remove accumulated quantization error; SDK consumers must rebuild for the
  added telemetry field.

- Metal Gaussian CPU/GPU sorted streams and tiles now use an RGBA32F working
  target and one final RGBA8 conversion, with pixel-center ellipse evaluation.
  A closed-form low-opacity composite anchors the corrected reference. Apple M3
  host tile comparisons reduce the public 8,192-particle color tail from 15 to
  6/255; the properly framed 1M host images match exactly. Native viewport
  comparisons at both sizes differ by at most 1/255. Offscreen depth/ID parity
  and the two-step color bound remain unchanged. Raster timestamps include
  conversion; the extra retained working target costs 16 bytes/pixel.
- HgiMetal projection Y reflection now flips Mesh front-face winding once per
  reflection change, fixing the macOS usdview movement assertion.
- The Metal native viewport builds with ARC-compatible Cocoa dialog parenting,
  distinguishes Gaussian counter readback from image readback, and reports
  actual tiled/float/fallback frame counts. Generated Gaussian benchmark scenes
  now author conservative extents so usdview frames the full particle field.

## [0.16.0] - 2026-09-30

### Fixed

- Vulkan Gaussian tile control initialization now orders its transfer clear
  before copying the gathered particle count into the same word. HgiVulkan
  synchronization validation exposed the overlapping writes; the host Gaussian
  benchmark now exercises this path with validation and GPU color copy.

- Vulkan generated-material preparation caches unique pipeline variants instead
  of traversing every draw on static/camera frames. Completed conventional frame
  contexts retain descriptor sets while source/native-resource generation,
  immutable resource roots and selected artifacts stay compatible. Resource
  changes and failed preparation invalidate caches before mutation; parameter
  and lighting uniforms continue to refresh. Generated submission remains
  conventional. MaterialX Forward test wrappers now pass the shared draw constants.

- Hydra Mesh triangulation now honors USD `leftHanded` orientation, preserving
  authored corner/primvar correspondence and normals while correcting generated
  normals and winding. This fixes inward lighting on OpenChessSet's board and
  non-Pawn pieces. usdview image tests cover both handedness conventions,
  generated/authored normals, indexed face-varying colors/UVs and orientation edits.

- Metal Mesh shader constant padding now matches the host byte layout, and
  bindless samplers are created with argument-buffer support. This fixes Metal
  API validation failures for conventional/GPU Scene draws and textured meshes.

- Shared GPU Gaussian preparation now applies the inverse local-to-camera
  matrix when evaluating directional SH. The previous inverse-transpose
  calculation changed radiance under rotation and nonuniform scale; a Metal
  compute regression compares transformed degree-three SH with the CPU path.
- Zooming into a Gaussian scene no longer floods the view with a single
  color in usdview or the development viewport. CPU and GPU preparation
  cull a kernel whose center lies in front of the camera's near plane, as
  Mesh geometry is clipped. Previously a linearized depth bound kept every
  kernel between the eye and the near plane, and its footprint grew as 1/w.
  The perspective Jacobian also clamps the center to the 3DGS 1.3x guard
  band, so close off-axis kernels no longer stretch across the view. The
  far-plane bound stays conservative.
- Direct `merlin-headless` runs label their renderer report producer as
  `renderer-harness` with a per-process session ID. They previously claimed a
  `managed` producer with a stale project target.

### Added

- Metal Gaussian tiled requests now run frame-wide GPU pair count, scan, emit,
  stable tile sort, range verification and compute raster in the production
  renderer. The device selects the complete sorted-stream draw when pair
  capacity overflows. Apple M3 offscreen tests compare color/depth/IDs at 65K
  and 1M particles; separate tile and compute-raster GPU timestamps and pair
  telemetry expose the cost and selection. Other Apple GPUs remain unverified.

- Metal Gaussian frames now report device timestamps for preparation, sort and
  raster on supported Apple GPUs. The opt-in HgiMetal benchmark compares CPU,
  GPU sorted-stream and preferred tiled fallback on the same scene and camera
  sequence; local 8,192-particle and 1M captures include image and per-sample
  upload evidence. Metal tile binning and compute raster shaders are packaged
  and pass a small Apple GPU color/ID fixture.

- Gaussian benchmarks now compare warmed static and identical camera-motion
  sequences across CPU, GPU sorted-stream and GPU tiled execution, retain
  four-AOV image differences, and check every GPU sample for uploads, CPU
  preparation and fallback. GPU preparation has a separate device timestamp
  in renderer and Hydra reports. Failed image tolerances preserve the report
  while returning failure. Opt-in usdview captures compare Tier 0 with HgiVulkan
  GPU copy on the same SDK, including image parity, readback bytes and host
  scopes; local 10M tiled color acceptance remains open.

- Opt-in textured, 2/4/8/16 vertex-arena, and generated-material ABI Mesh scaling
  fixtures cover 1k/10k/100k draws, static/camera motion, actual parity/rejection
  evidence and edit/fallback recovery. Eight configurations validate zero warmed
  preparation traversal/uploads/descriptor writes, with independent Forward
  references for textured/arena scenes and exact color/depth/IDs. Local 30-sample
  captures separate draw scaling from arena/pipeline batch cost. Generated
  artifacts are measured on their conventional path, with explicit required
  rejection/preferred fallback, not claimed as GPU-driven generated execution.

- Metal Gaussian GPU execution now connects persistent attributes, shared Slang
  preparation/SH/culling, frame-wide radix sort, gather and indirect raster to
  renderer frame contexts. SortedStream supports `prefer` and `require`;
  unsupported tile allocation falls back to GPU SortedStream in `prefer` and
  rejects `require`. CPU reference rendering remains the default and capacity fallback.
  Camera frames avoid CPU particle preparation, prepared-stream uploads and
  warmed GPU allocation; localized edits stage only changed attribute ranges.
  Separate configurable live-byte budgets, completion-safe immutable versions
  and scratch leases, upload-failure invalidation, and exception-safe abandoned
  command cleanup preserve frame lifetime. Frame counters and Metal pool/
  dispatch/copy statistics expose actual execution. Local Apple GPU renderer
  tests compare color/depth/IDs through motion, edits, resize, opaque meshes,
  frames in flight, AOV leases and budget recovery; installed consumers execute
  the GPU path. An optional 64K/1M fixture captures cold/static/motion/edit costs.
  Hydra environment variables and native viewport CLI options expose both
  Gaussian budgets. Local Garden GPU display was checked in the native viewport
  and usdview/HgiMetal, including preferred tiled fallback. Subsequent native
  tile raster integration and its validated scope are recorded above; broader
  hardware performance checks remain open.

- Metal Gaussian reference rasterization now uses shared Slang ellipse/alpha
  math with Vulkan. Slang 2026.8.x and Xcode compile an embedded metallib during
  the build; installed consumers do not compile Gaussian shaders at runtime.
  MSL/reflection/identity manifests and the metallib/checksum are installed under
  `bin/shaders/v2/metal`, with ABI, package and Apple GPU image tests.
  Core-only builds retain no Slang or Metal compiler dependency.

- Metal Gaussian splat rendering shares the CPU projection, covariance, SH
  evaluation and sorting reference with Vulkan, and adds native ellipse
  rasterization, alpha blending, opaque-mesh depth tests and picking IDs.
  Immutable prepared streams are reused across static frames and retained
  safely across in-flight camera/scene edits; this remains the CPU reference
  when GPU Gaussian execution is disabled.
- Metal Gaussian image tests cover orientation, anisotropy, compositing,
  AOVs, camera/resize changes, visibility and in-flight stream lifetime.
  The CPU Gaussian preparation suite now also runs without Vulkan.
- Native viewport regression logging requests depth readback before measuring
  coverage, avoiding an empty-buffer crash when capturing color on Metal.



- The opt-in `gpu-driven-diverse-objects` benchmark extends Mesh submission
  evidence to 16 triangle/quad meshes and eight basic materials at 1k/10k/100k
  instances. Static and camera-motion phases require zero CPU draw visits,
  uploads, allocations, and descriptor changes, bounded multi-batch submission,
  and exact conventional Forward color/depth/ID parity. A separate CMake script
  validates both GPU-driven fixtures and their JSON reports on capable hardware;
  the newer textured/arena and generated-ABI fixtures extend this evidence.
- Vulkan GPU-driven Mesh submission reuses CPU draw summaries and per-frame
  arena/pipeline batches across static and camera-only frames. The cache checks
  immutable draw, geometry, and material tables, physical draw slots, winding,
  and geometry residency; replacement batches become reusable only after a
  successful submission. Camera-only GPU Scene updates also retain the slot
  map without cloning all four resident mappings. The benchmark now checks
  zero `mesh_cpu_draw_visit_count` and zero uploads during static and moving
  camera phases, with exact Forward color/depth/ID parity. A local RTX A5000
  capture at 256x256 reduces the 100,000-draw steady Mesh preparation median
  from 705 microseconds to about 5 microseconds. This one-geometry/material
  fixture does not establish bounded cost for arbitrary pipeline or material
  diversity; conventional and generated-material submission remain available.
- Vulkan AOV readback buffers prefer host-cached, coherent memory, falling back
  to the first compatible coherent type when cached memory is unavailable.
  Upload and device-local allocations keep their existing selection. This
  removes the uncached CPU-copy bottleneck without changing AOV requests,
  completion waits, or image contents. On an RTX A5000 at 597x540 with one
  million Gaussians and all four AOVs, a 40-frame camera-motion comparison
  reduced median CPU readback from 19.06 ms to 0.92 ms and GPU sorted-stream
  total frame time from 26.51 ms to 6.00 ms. These are local headless measurements,
  not a usdview or cross-device performance guarantee. Memory-selection tests
  cover cached preference, compatibility masks, coherent fallback, and
  rejection of cached noncoherent memory.
- Hydra hosts such as usdview can select the renderer settings v3 Gaussian
  execution policy without the development viewport. The render delegate
  lists two flag render settings, which usdview shows as Hydra Settings menu
  checkboxes: `merlin:gpuDrivenGaussian:enabled` selects `prefer` (and keeps
  `require`) and `merlin:gpuDrivenGaussian:tiled` selects the tile raster
  path. The unlisted string settings `merlin:gpuDrivenGaussian:mode`
  (`disabled`, `prefer`, `require`) and `merlin:gpuDrivenGaussian:raster`
  (`sorted-stream`, `tiled`) edit the same policy; listing only flags keeps
  usdview's settings dialog, which re-sends stale values, out of the way.
  Values are checked with `ValidateRendererSettings` against the selected
  backend: immediately once it exists, otherwise before the first frame. A
  rejected value reports a `renderer-settings.*` diagnostic, keeps the applied
  policy, and is not reported back by `GetRenderSetting`; settings passed at
  delegate creation and `SetGpuDrivenGaussianSettings` take the same path.
  The Hydra regression log records the applied policy and the GPU Gaussian
  counters. New usdview smokes check the listed flags, select `require` by
  name and each raster path by flag on the bundled 8192-Gaussian sample,
  check that the GPU
  stages replaced CPU preparation without fallback, and compare the image with
  the CPU-sorted reference; tile raster is allowed the same 6-step rounding
  bound as the renderer tile raster test. They also trace a camera-motion CPU
  phase and a GPU phase for the Hydra performance report. Without validation
  layers on the development GPU, the GPU-sorted frame's median render pass is
  20.5 ms against 21.1 ms on the CPU path: GPU sort and raster take 0.13 ms in
  place of 1.1 ms of CPU preparation, but CPU readback of the four 597x540
  AOVs takes 19.3 ms, while RenderBuffer resolve and map, the HgiGL upload,
  host composition, and presentation take 0.35 ms together.
- Vulkan frames drawn from the GPU-sorted Gaussian stream no longer run the
  CPU reference preparation and sort unless
  `RenderRequest::gaussian_cpu_reference_validation` asks to compare the GPU
  order and tile binning with it, so camera motion does no per-Gaussian CPU
  work. Particle counters then come from the GPU preparation, hidden and
  sorting-policy totals are counted per resource, divergence counters are
  evaluated only against a prepared reference, and
  `gaussian_cpu_preparation_skipped_count` reports the skip. A later
  CPU-sorted frame prepares again instead of reusing a stale stream. The
  Gaussian scale benchmarks add `camera-motion-cpu`,
  `camera-motion-gpu-sorted-stream`, and `camera-motion-gpu-tiled` baselines
  that move the camera every frame; on the development GPU the one-million
  fixture's median frame falls from 147 ms on the CPU path to 29 ms and 26 ms
  on the GPU sorted-stream and tiled paths, including 15 ms of full AOV
  readback.
- Renderer settings schema v3 and backend contract v3 add
  `gpu_driven_gaussian`: one host-neutral policy (`disabled`, `prefer`,
  `require`) that selects GPU Gaussian preparation, sorting, and raster, and
  a raster path (`sorted-stream`, `tiled`) that draws the GPU-sorted stream or
  composites screen tiles in compute. `RendererCapabilities` reports
  `gpu_driven_gaussian`; `require` is rejected when it is unavailable and
  `prefer` counts per-stage fallbacks. Frame telemetry reports the GPU-sorted
  count, GPU raster instances, tile raster and overflow-fallback frames, and
  Gaussian stage fallbacks. The Vulkan backend maps the policy onto its stage
  modes, Metal selects its validated sorted-stream/tiled implementations with
  explicit capability and resource fallback, and the Hydra render delegate forwards it through
  `HdMerlinRenderDelegate::SetGpuDrivenGaussianSettings`. The development
  viewport exposes it in the renderer settings panel and through
  `--gaussian-gpu` and `--gaussian-raster`, and shows the selected Gaussian
  raster path.
- Vulkan GPU tile raster composites the verified tile ranges front to back in
  compute, one 16x16 workgroup per tile and one thread per pixel, instead of
  the sorted-stream draws. Each batch of up to 256 records is staged in
  workgroup memory from the front of the tile's back-to-front range, and a
  tile stops once every pixel's transmittance falls below 1/1024. Records are
  evaluated with the procedural fragment stage's cutoffs and fixed-function
  state: the three-sigma square and ellipse, the one-UNorm-step alpha floor,
  clamping before blending, and the LESS_OR_EQUAL Mesh depth test with
  clipping. The first contributing record writes the ID AOVs. A single-thread
  selection kernel runs after binning and, when every requested pair was
  stored and no record was clamped, zeroes the sorted-stream draw's instance
  count; otherwise the device keeps the draws, so an overflowing frame never
  loses a splat and reports `gaussian_gpu_tile_raster_overflow_fallback_count`.
  Resolve fails the frame if the device's choice disagrees with the binning
  counts. Tile raster is selected through
  `RenderRequest::gpu_driven_gaussian_tile_raster` and requires tile binning
  for the same frame; Prefer falls back and Require rejects explicitly, and a
  missing artifact falls back independently of the binning. Requesting it
  creates the color and ID targets with storage usage and depth with sampled
  usage, when the device supports those formats; AOV export reports the added
  usage. Against the CPU-sorted reference, depth and primId are exact; color
  moves by a few rounding steps because it blends once in float instead of
  once per UNorm draw, and rare pixels on a splat's cutoff rim may keep a
  depth-tied neighbor's instanceId because the procedural quads interpolate
  from subpixel-snapped corners. Vulkan timestamps include the compute
  raster in `gaussian_raster_ns`, and the benchmark JSON reports dispatch,
  frame, overflow-fallback, and fallback counters. Shader ABI v10
  reflection-checks and packages the two tile raster kernels, adds a
  device-written selection word to the tile control buffer, and adds a
  storage-image resource class.
- Vulkan GPU tile binning groups the gathered sorted Gaussian stream into
  16x16-pixel tiles. A count kernel sizes each record's conservative square in
  tiles, the sort's block scan turns the counts into pair offsets, and an emit
  kernel writes record-major (tile, record) pairs. The sort's histogram, scan,
  and stable scatter kernels then order the pairs by tile index alone, using
  only the radix passes the tile grid needs, so every tile keeps the verified
  back-to-front order. A ranges kernel records each tile's pair span, and a
  verification kernel checks pair order, each pair against its record's tile
  bounds, and range membership; resolve fails the frame on any violation or
  lost pair. Pairs live in a fixed-capacity buffer, by default eight per
  padded record and at least 65,536: pairs past it are dropped and reported as
  overflow, never written out of bounds. A per-record pair limit keeps the pair
  offsets within uint32. An order-sensitive checksum is compared with a CPU
  replay of the same binning over the CPU-sorted stream and reported as
  `gaussian_gpu_tile_reference_divergence_count`. Binning is selected through
  `RenderRequest::gpu_driven_gaussian_tiles`, requires sorted-stream raster
  for the same frame, and does not change the image yet; Prefer falls back and
  Require rejects explicitly, and a missing tile artifact falls back
  independently of the raster. Its dispatch count is fixed by the padded
  record count, pair capacity, and tile grid. Vulkan timestamps report it as
  `gaussian_gpu_tile_ns`, and the benchmark JSON reports dispatch, pass, tile,
  occupancy, pair, capacity, overflow, divergence, and fallback counters.
  Shader ABI v9 reflection-checks and packages the four tile kernels and adds a
  device-written element count to the sort constants.
- Vulkan sorted-stream Gaussian raster draws the verified GPU sort output
  instead of the CPU-sorted upload. A gather kernel copies each sorted
  element's 64-byte prepared record into raster order and writes the instance
  count of one `vkCmdDrawIndirect` command. The procedural color and ID
  subpasses read those records through a stride-64 variant of the existing
  Gaussian pipelines, so the frame uploads no prepared stream. Resolve reads
  back the device-written draw arguments and fails the frame unless they cover
  exactly the verified sorted records. The raster is selected through
  `RenderRequest::gpu_driven_gaussian_raster` and requires the GPU sort for
  the same frame; Prefer keeps the CPU-sorted draws, Require rejects
  explicitly, and a missing gather artifact falls back independently of the
  sort. Runtime coverage compares color, depth, primId, and instanceId with
  the CPU-sorted reference on a mixed Mesh/Gaussian frame and a 3,200-splat
  fixture with depth ties across resources; both match exactly on the
  validation device. Static frames allocate and upload nothing. Shader ABI v8
  reflection-checks and packages the gather kernel, and the benchmark JSON
  reports gather dispatch, instance, indirect-draw, and fallback counters.
- Hosted Windows/Linux Debug and Release CI jobs for GPU-free MaterialX graph
  generation, Core material ABI/diagnostics, and installed package consumers,
  retaining CTest/JUnit logs and generated Slang sources. MaterialX install-tree
  linking now runs even when optional Slang target artifacts are disabled, and
  a missing expected MaterialX export fails the test.
- A deterministic Vulkan GPU radix sort now orders every GPU-prepared Gaussian
  record of a frame. A 64-bit key places a larger authored sort key first and
  breaks ties by a frame-global candidate index assigned in ascending
  resource/particle order, so atomic compaction order never reaches the result
  and the sorted order matches the CPU reference exactly. Six portable Slang
  kernels (key generation, 8-bit digit-major histogram, block scan, scan add,
  stable scatter, and verification) use no subgroup operations and bind four
  storage buffers, the Vulkan guaranteed minimum. The sort skips low-word
  passes the candidate count cannot occupy. Its dispatch count is fixed by the
  candidate count and resource count. A GPU verification pass checks strict
  key order, sentinel placement, and every key against its prepared record, and
  resolve fails the frame on any violation or lost record. An
  order-sensitive identity checksum is compared with the CPU reference stream
  and reported as `gaussian_gpu_sort_reference_divergence_count`. Shader ABI
  v7 fixes the sort constants, element, and descriptor layouts through SPIR-V
  reflection and packages the six artifacts. The sort is selected
  independently of preparation through
  `RenderRequest::gpu_driven_gaussian_sort`, falls back or fails explicitly
  when preparation or its artifacts are unavailable, and reports dispatch,
  pass, key, sorted, divergence, and fallback counters in the benchmark JSON.
- The first Vulkan GPU-driven Gaussian preparation contract reads the existing
  tightly packed position, covariance, opacity, and spherical-harmonic arena
  ranges directly in a 64-thread compute kernel. It projects covariance,
  conservatively classifies and atomically compacts visible particles, evaluates
  authored degree 0–3 radiance, and emits stable resource/particle identity plus
  sort keys and structured counters for later radix-sort/tile stages. Shader ABI
  v6 fixes the C++/Slang uniform-backed constants, prepared-record, counter,
  and descriptor layouts through SPIR-V reflection and packages the compute
  artifact. Vulkan can now opt into one native dispatch per visible resident
  Gaussian resource, with frame-owned output/uniform storage, aligned arena
  bindings, completion-safe counter readback, partition validation, and
  explicit preferred/required selection. Selection preflights the device
  storage-buffer descriptor limits, every dispatch keys its records with the
  one frame-wide sorting policy the CPU reference selects, and an omitted
  compute artifact resolves beside the effective Gaussian vertex artifact. The
  CPU-sorted raster path remains the image-producing fallback until GPU sort,
  tiling, and indirect raster land.
- Renderer settings schema v2 and backend contract v2 now expose GPU-driven
  indexed Forward as a submission policy independent of render-path selection.
  Disabled, preferred-with-explicit-fallback, and required modes plus the
  visibility mask and both culling switches travel through the backend-neutral
  request. Vulkan maps the public policy to its native runtime, Metal rejects
  required execution and records preferred fallback, and the native and Hydra
  development viewport expose the live selection with revisioned validation.
- A Vulkan GPU-driven indexed compute and opt-in renderer
  execution contract that consumes
  persistent GPU Scene tables and native arena-batch candidate slots, mirrors
  the CPU oracle's visibility-mask and conservative frustum culling, and emits
  compact Vulkan-compatible indexed-indirect commands plus structured culling
  results and counters. Shader ABI v5 now reflection-checks and packages the
  compute artifact, resource bindings, push constants, command layout, and
  counter layout. The first single-arena/pipeline runtime slice writes
  device-local indirect/count buffers, executes them through
  `vkCmdDrawIndexedIndirectCount`, and resolves the stable physical draw slot
  from `firstInstance` in dedicated Forward stages. Vulkan device creation and
  borrowed-host negotiation now explicitly enable and report
  `drawIndirectFirstInstance`, `drawIndirectCount`, and
  `shaderDrawParameters`. Runtime coverage validates visible color/ID output,
  visibility-mask culling to a zero draw count, async-transfer synchronization,
  structured counters, and explicit preferred/required fallback boundaries.
  Reusable frame contexts now retain unchanged candidate draw-slot sequences,
  making camera/culling-only frames zero-upload while preserving exact
  candidate-count and replacement-upload telemetry. The runtime now partitions
  consecutive draws across multiple vertex/index arena and raster-pipeline
  batches, addresses aligned per-batch ranges in five frame-shared buffers and
  one descriptor pool, combines changed candidate lists into one staging
  reservation, and validates then aggregates per-batch culling telemetry.
  Validation-backed mixed-pipeline and 32-batch alternating-state coverage keep
  `Require` on the GPU-driven path without draw-group-proportional native memory
  allocations. Candidate classification and visible-command compaction now run
  in 64-thread compute workgroups with atomic counter and command-slot
  reservation; validation-backed coverage exercises 130 candidates across
  multiple workgroups with mixed visible and visibility-mask-culled results.
  Batch selection rejects or falls back before dispatch when the required
  group count exceeds the device's `maxComputeWorkGroupCount[0]` limit.

### Changed

- OpenStrata CI and the documented operational baseline move to `ost` 0.23.8.
  Hydra capability CI pulls the repinned OpenUSD 26.05 and 26.08 Windows Vulkan
  runtime packages with the native resilient `ost artifact pull`. The pull
  requires the approved `cy2026/windows/x86_64/vulkan` OpenUSD cell and exact
  version, plus SBOM and provenance, before import. This replaces the
  ORAS/curl download workaround. The headless lifecycle step runs `ost test`
  before `ost validate`, so install-tree evidence is bound to the managed test
  producer.

### Known limitations

- GPU execution is opt-in. Vulkan GPU-driven Mesh covers basic/textured
  materials; generated materials and Metal Mesh keep conventional submission.
- Vulkan 10M tiled Gaussian output exceeds the six-unit color bound and fails
  acceptance; sorted-stream passes 1M/5M/10M, and tiled passes 1M/5M.
- Metal tiled evidence is limited to Apple M3: 65K/1M offscreen and the
  8,192-particle HgiMetal host corpus. The host capture has a sparse 15/255
  color tail; larger host captures, native viewport tile captures and other
  Apple GPUs remain unverified. Tiling is not universally faster.
- A pre-existing macOS Mesh usdview movement assertion remains unresolved.
  See [v0.16.0](docs/releases/v0.16.0.md) for compatibility and validation scope.

## [0.15.0] - 2026-08-11

### Added

- Generation-checked persistent Gaussian GPU Scene identity plus Vulkan
  device-local position, covariance, opacity, and spherical-harmonic attribute
  ranges. Static snapshots perform no allocation or transfer; exact particle
  edits upload only the affected source aspect and range, while transform and
  visibility revisions advance record generations without re-uploading
  attributes. Benchmark and viewport telemetry now separate CPU preparation,
  raw-attribute sync, prepared-stream sync, and GPU raster time, and opt-in
  1M/5M/10M deterministic Gaussian fixtures complete the v0.15.0 measurement
  boundary.
- Vulkan basic bindless Forward now consumes the persistent ABI-v1 geometry,
  instance, material, and draw tables. CPU indexed submission pushes only the
  immutable dense-draw to physical-slot dispatch identity plus frame view
  state; the shader resolves transforms, IDs, material factors, and bindless
  resource indices from the resident tables. Shader reflection covers the new
  storage-buffer and push-constant ABI, frame telemetry reports table-backed
  draws, and runtime coverage verifies packed object/instance AOV identity on
  both the first uploaded frame and a zero-upload static frame. Generated
  materials and non-bindless devices retain conventional Forward fallback.
- Optional Metal private ABI-v1 GPU Scene tables with completion-safe,
  per-frame shared staging buffers. Metal now validates the same packed
  geometry, instance, material, and draw revision boundary as Vulkan and
  records one blit per contiguous dirty range, with exact capacity, payload,
  range, staging reservation, and growth telemetry. Rejected updates do not
  advance native continuity, and unchanged snapshots allocate and upload
  nothing; renderer consumption remains a separate slice.
- Optional Vulkan device-local ABI-v1 GPU Scene tables and a dedicated
  persistently mapped upload ring. Caller-supplied packed geometry, instance,
  material, and draw ranges are checked against their snapshot plans and fixed
  capacities, staged once per contiguous dirty range, synchronized for native
  graphics/compute reads on single-queue and asynchronous-transfer devices,
  and reported with exact payload, range, capacity, reservation, and growth
  telemetry. Vulkan basic bindless Forward now consumes these tables; Metal
  renderer consumption remains a separate slice.
- Common GPU Scene ABI-v1 record packing for persistent geometry, instance,
  material, and draw upserts. Packing resolves current physical resource slots,
  emits ordered contiguous dirty-copy ranges, preserves stable 64-bit draw
  identity, reports exact copy bytes, and rejects stale plans, missing
  residency, invalid payloads, and values that cannot fit the 32-bit ABI rather
  than truncating them. Geometry, instance, material, and draw packing is
  transactional: rejected updates preserve the complete prior slot state and
  remain retryable, while stale owner/generation plans cannot reach native copy
  ranges. Static snapshots emit no packed records or copy work.
- Versioned persistent GPU Scene residency for geometry, instance, and
  material tables. Exact snapshot deltas now preserve unchanged physical
  slots, changed in-flight records move to fresh completion-safe generations,
  malformed or discontinuous deltas reconcile safely, and upserts produce
  coalesced dirty-slot ranges for bounded native buffer copies. Draw update
  plans expose the same dirty-range contract, and resource-record changes now
  reissue only their dependent draws so fresh physical resource slots cannot
  leave current draw records pointing at retired generations.
- Source-local stable draw IDs and incremental draw upsert/removal deltas in
  immutable frame snapshots. Draw identity now survives transform,
  visibility, material-binding, and dense resource-table movement while
  removal and recreation never reuse an ID, establishing the first v0.15.0
  persistent GPU Scene identity boundary.
- Interactive Color, Depth, Prim ID, and Instance ID inspection in the native
  and Hydra development viewport. The opt-in inspector requests CPU readback
  only for its selected AOV, shows a bounded diagnostic preview with value
  ranges, and reports exact sampled values on hover.
- Interactive development-viewport renderer settings for clear color and
  continuous color CPU readback, shared by native and Hydra scene paths. The
  host validates each request and reports an explicit applied revision or a
  rejection reason in the UI.
- Saved in-session viewport benchmark baselines with live CPU/GPU percentage
  comparison over independent measurement intervals, adjustable regression and
  hitch thresholds, and red hitch markers over the rolling host/GPU timing
  plots. Hydra viewport benchmark JSON now retains GPU totals and averages as
  well.
- The development viewport diagnostics now expose native and Hydra camera
  position, target, navigation mode, orientation, projection, clipping, and
  viewport aspect state alongside the relevant controls.
- Native platform USD file selection in the Hydra development viewport,
  including initial-stage selection, UTF-8 paths, Windows and macOS system
  dialogs, and XDG Desktop Portal on Linux. Windows Hydra developer builds also
  generate a launcher with the configured OpenUSD runtime path.
- Rolling frame-time plots, expanded resource and structured material
  diagnostics, and a dedicated Gaussian panel covering particle/SH policy,
  projection, sorting, culling, cache, upload, and fallback evidence.

## [0.14.1] - 2026-08-02

### Added

- The first v0.14.1 Gaussian MVP slice: standard Hydra `particleField`
  ingestion, float-over-half attribute selection, host-neutral normalized
  resources, covariance evaluation, per-aspect revisions, changed-particle
  ranges, immutable snapshot sharing, and structured fallback/rejection
  diagnostics.
- Optional OpenUSD Gaussian fixture and usdview host-smoke coverage through
  `MERLIN_GAUSSIAN_SAMPLE`, with an independently selectable
  `MERLIN_GAUSSIAN_REFERENCE_IMAGE`; the bundled 8192-particle, degree-3
  SOG-authored standard USD stage automatically selects its matching golden.
- Hardened the Gaussian Hydra boundary after review: canonical primvar reads
  now accept float or half payloads, scene-index locators drive semantic
  revisions and changed-particle ranges, rejected payloads cannot reappear from
  stale descriptors, covariance overflow is rejected diagnostically, and
  unavailable OpenUSD policy hints produce explicit fallbacks.
- Deterministic CPU Gaussian preparation and Vulkan procedural rasterization:
  perspective/tangential covariance projection, conservative culling, degree
  0–3 spherical-harmonic appearance, stable back-to-front sorting, elliptical
  falloff, mixed Mesh/Gaussian composition, cache/upload/draw telemetry, and
  validation-backed image coverage.
- Changed-range prepared-stream uploads for localized particle edits, plus
  Gaussian picking where `primId` identifies the Gaussian resource and
  `instanceId` identifies its stable zero-based particle index.
- A repository-owned CC0 8,192-particle degree-3 OpenUSD corpus, a visible
  usdview reference image with tolerance-gated Tier 0/HgiVulkan host smokes,
  and native Vulkan viewport performance evidence.

### Known limitations

- The Gaussian MVP is Vulkan and CPU-sorted. Persistent device-local Gaussian
  tables, Metal parity, GPU projection/sorting/tiling, LOD, compression, and
  streaming remain post-MVP work.

## [0.14.0] - 2026-08-02

### Added

- HgiMetal host presentation for validated OpenUSD 26.05 and 26.08 packages:
  Hgi-owned color targets receive same-device Metal GPU copies from leased
  Merlin color AOVs, while Tier 0 CPU RenderBuffers remain the universal
  fallback.
- Structured HgiMetal capability, fallback, transfer, direct-share evaluation,
  target-lifetime, copy, upload, and completion telemetry, including
  completion-safe target retirement across resize and driver changes.
- A direct-share gate that requires compatible Metal device, texture storage,
  usage, pixel format, command queue, completion retention, resize retirement,
  public texture import, and an available direct implementation.

### Changed

- Forward lighting now keeps the camera-light contribution and signed normal
  handling stable, preventing the Hydra path from washing frames toward white
  while preserving the Vulkan projection convention.

## [0.13.1] - 2026-08-01

### Added

- A testable HgiVulkan direct-share capability contract covering physical and
  logical device identity, queue ownership, API/extensions, format/usage,
  sample count, tiling, memory constraints, public host import/consumption,
  completion retention, resize retirement, and implementation availability.
- Stable direct-share rejection codes and evaluation telemetry in Hydra
  regression evidence, plus explicit Vulkan AOV usage, tiling, memory, and
  sharing-mode export metadata.

### Changed

- Vulkan color AOV images now include sampled-image usage as a direct-host
  prerequisite. OpenUSD 26.05 and 26.08 continue to select GPU copy because
  their public Hgi APIs cannot import a Merlin-owned `VkImage`; the bridge
  reports `public-texture-import-unavailable` instead of attempting private
  Hgi ownership or lifetime workarounds.

## [0.13.0] - 2026-08-01

### Added

- HgiVulkan host presentation through Hgi-owned color targets and selected-AOV
  GPU copy on the validated OpenUSD 26.05 and 26.08 packages, while retaining
  Tier 0 CPU RenderBuffers as the universal reference and fallback.
- Borrowed Vulkan-context execution and move-only exported-image leases with
  explicit layout, queue-family, completion, resize, and retirement metadata;
  depth, `primId`, and `instanceId` remain available through CPU readback.
- A 13-phase Tier 0/HgiVulkan image and performance comparison covering scene,
  camera, material, diagnostic, lifetime, and resize changes, with structured
  copy/readback/upload timing and byte evidence.

### Changed

- Hydra presentation selection now reports structured capability, fallback,
  target, transfer, and coarse-wait telemetry; supported HgiVulkan color frames
  avoid color Map/upload and release renderer image leases from Hgi command
  completion without a device- or queue-idle wait.
- Self-hosted GPU CI now records the current renderer benchmark and the current
  Tier 0/HgiVulkan path comparison instead of rebuilding and comparing the
  historical v0.7.0 benchmark.
- OpenStrata CI and renderer integration are pinned to 0.21.0, including
  package-backed OpenUSD runtime provenance and verification.

## [0.12.0] - 2026-07-27

### Added

- Native Metal presentation for `merlin-viewport` through an adapter-owned
  `CAMetalLayer`, completion-safe drawables, a renderer-owned GPU presentation
  pass, vsync/frame-pacing policy, resize handling, presentation timing/copy
  telemetry, and explicit SDR color-space plus future HDR extension contracts.
- Dear ImGui Metal rendering in the existing development viewport UI, with the
  same camera, input, AOV, screenshot, benchmark, picking, and diagnostic
  behavior as the Vulkan viewport.
- Metal-only viewport builds and an Apple GPU smoke test covering hidden
  compositor-backed presentation, resize, zero-readback frames, and exact
  offscreen reference-product parity.
- Hydra USD loading through the Metal viewport, including configurable Metal
  scene-heap capacity and OpenUSD 26.08 shared-SDK compatibility alongside the
  existing 26.05 contract.

### Changed

- `merlin-viewport --backend automatic` now selects native Metal presentation
  on Apple platforms while explicit Vulkan selection retains the existing GLFW
  surface path.
- Hydra viewport projection conversion now follows the selected native backend,
  preserving Vulkan's reflected Y convention without inverting Metal scenes.

## [0.11.0] - 2026-07-27

### Added

- Optional native `Merlin::Metal` backend and installed CMake component for
  Apple platforms, using the same backend-neutral `FrameSnapshot`,
  submission/completion, render-product, diagnostic, and telemetry contracts
  as Vulkan.
- Metal device/queue setup, runtime-compiled renderer-owned Forward shaders,
  heap-backed Mesh and texture residency, samplers, camera transforms, depth,
  opacity masks, offscreen color/depth/primId/instanceId AOVs, and selectable
  CPU readback.
- Tier-2 argument-buffer texture/sampler tables with conventional Forward
  fallback, finite generation-checked slots, completion-protected retirement,
  per-frame dirty-only encoding, capacity errors, and Metal-specific heap,
  table, allocation, and update telemetry.
- Apple Silicon runtime evidence for textured rendering, depth and picking IDs,
  alpha-mask discard, resource replacement, stable slots, and zero steady-state
  target allocation or argument-table update, plus hosted macOS Debug/Release
  compile/package coverage and an isolated `Merlin::Metal` install consumer.

### Changed

- Automatic backend selection now has a production Metal factory to select on
  Apple platforms; Core-only and Vulkan configurations retain their existing
  dependency and fast-path boundaries.
- Release metadata now records the optional Metal configuration and exported
  target.

## [0.10.0] - 2026-07-27

### Added

- OpenStrata 0.19.0 integration: CI pinning, a declared `viewport-usd` build
  intent, documented USD viewport launch, redacted diagnostics, and
  producer-session-bound renderer evidence.
- Optional `Merlin::MaterialX` package and install target using the official
  pinned MaterialXGenSlang generator without exposing MaterialX SDK types in
  its public API or adding MaterialX to Core.
- Deterministic graph-only `evaluateMaterial` source generation, logical
  input/uniform reflection, topology-only SHA-256 module identity, separate
  parameter/resource-state identities, and structured local diagnostics for
  the initial constant and add/multiply/mix prototype.
- A versioned, host-neutral generated-material contract in Core covering module
  identity/revision, typed parameter state, logical texture/sampler bindings,
  exact object/world/UV0 input requirements, and independent extraction
  revisions without MaterialX or backend-native types.
- SPIR-V and Metal-target compile wrappers and reflection evidence generated
  from the same MaterialX-produced Slang module when `slangc` is available.
- Image, UV0, world-normal, and minimum Standard Surface material-result
  generation for `base`, `base_color`, `metalness`, `specular_roughness`, and
  `normal`, with out-of-scope Standard Surface inputs diagnosed explicitly.
- Portable SHA-256 evidence for loaded MaterialX standard-library documents
  and transitive generator source includes, included in topology-only module
  identity without host-specific absolute paths.
- A host-neutral shader module identity and target-artifact key in Core that
  key MaterialX-generated and handwritten Slang identically, covering source
  and include content separately from compiler, target, profile, capability,
  layout, optimization, debug, target-option, ABI, permutation, and feature
  policy.
- `shaders/v2` artifact packages recording module sources, module identity, and
  artifact key per artifact, plus a test that recomputes every recorded
  identity through the Core contract so the build system cannot drift from it.
- A host-neutral material diagnostic and fallback contract in Core covering the
  required document, unsupported-node/input/conversion, missing
  library/include/texture, generation, compile, target, reflection, ABI, and
  cache failure categories; the material/element/node/input/document/target and
  generator/compiler context each record carries; the declared
  simplification, basic-material, and error-material fallback ladder with its
  host policy; and an evidence aggregate that summarizes the worst fallback
  reached. The contract belongs to Core, so a MaterialX document, a Hydra
  network, and a future material source classify the same failure identically.
  A record fills a context field only where it can attribute the failure that
  precisely, so a host is never pointed at an element or node that did not fail.
- `Merlin::MaterialX` diagnostics for unsupported type conversions, missing
  generator includes, and image resources the document left without a filename,
  plus the authored node category and input name on every record that is
  attributable to one.
- A host-neutral material ABI contract in Core covering what a consumer of a
  generated module declares it can supply and will read, whether a module
  satisfies it, whether a compiled artifact's reflected interface agrees with
  the module's logical one, and whether generated source declared any part of a
  render pass. Agreement between a module and a target is semantic rather than
  positional, so SPIR-V and Metal describe one material through their own native
  bindings; two targets that agree with one module therefore agree with each
  other. A consumer states its own half of the ABI, so the same module can be
  usable by a pass that reads only a base color and rejected by one that shades.
  A name the module itself declared twice is reported against the module rather
  than as a target disagreeing with whichever declaration was listed last.
- Cross-target ABI evidence recomputed from the reflection the Slang compiler
  emitted for every generated-material artifact: SPIR-V and Metal reflection for
  both the graph-only prototype and the minimum Standard Surface module is
  restated in the Core vocabulary and checked back against the module they were
  built from, together with the negative cases that prove a dropped, retyped, or
  undeclared parameter is caught.
- A `Merlin::MaterialX` bridge that classifies integration-local diagnostics
  against the Core contract and flattens them onto the existing host-neutral
  `merlin-diagnostic/v1` sink, so hosts keep one diagnostic stream while
  evidence consumers keep the structure. A rejected document reports the
  basic-material fallback rather than a simplification it never generated, and
  a warning against a material that still generated takes no rung at all: it
  reaches the host as an ignored record and is not counted as a substitution in
  fallback evidence.
- Vulkan Forward execution for registered parameter-only generated-material
  artifacts. The backend verifies the Core consumer ABI and target reflection,
  packs typed instance values into target-specific uniform offsets, reuses the
  module pipeline across value-only edits, and retains renderer ownership of
  lighting, depth, picking, AOV writes, and the render pass.
- Runtime generated-material capability, draw, fallback, and worst-rung
  telemetry on both the Vulkan-native and backend-neutral result contracts,
  together with structured diagnostics for missing/corrupt artifacts,
  ABI/reflection disagreement, and unsupported bindless composition.
- Vulkan Forward texture/sampler execution for generated MaterialX modules,
  with per-module concrete descriptor and pipeline layouts, logical-resource
  validation, reuse of existing texture/sampler residency, and explicit
  missing-resource fallback.
- GPU image evidence for the MaterialX image, multiply, world-normal, and
  minimum Standard Surface path, including texture-content edits that reuse
  the generated pipeline.
- Retained and installed MaterialX prototype and Standard Surface Slang,
  SPIR-V, Metal-target, and reflection artifacts under
  `shaders/v2/materialx`.
- Generated-material draw/fallback/worst-rung evidence in benchmark, headless
  renderer-report, native viewport benchmark, and Hydra regression
  serialization.

### Changed

- Module, parameter, resource, and artifact identities now share one
  length-prefixed record encoding and SHA-256 implementation in Core rather
  than a MaterialX-local copy. Field names are length-prefixed alongside field
  values, so no name or value can imitate a record separator.
- Shader packages moved from `shaders/v1` to `shaders/v2`. Each artifact now
  records `module_sources` and `module_identity` in place of
  `dependency_sha256`, and `artifact_key` in place of `cache_key`; the package
  `sources` inventory and every module's include closure are recovered from the
  depfile the compiler emitted rather than declared by the build system.
- The Forward shader ABI is version 3: conventional material constants moved
  to descriptor binding 31, reserving bindings 1 through 30 for generated
  material resources while keeping renderer-owned vertex and fragment stages
  on one layout.
- Shader debug policy is a compile input that reaches both the `slangc`
  invocation and the artifact key, rather than a value the manifest asserted.
- A reflected value whose MaterialX type has no MaterialIR equivalent, or whose
  authored default cannot be read as its declared type, is diagnosed as an
  unsupported conversion rather than an unsupported input. The graph is
  supported in those cases; only the boundary crossing is not. A generator
  include or standard-library document that cannot be read, or that resolves
  outside every registered data root, is likewise diagnosed as a missing
  include rather than a generic generation failure.
- An image node the document left without a filename is now rejected at
  generation instead of producing a module carrying a resource identifier no
  host could resolve.
- `Merlin::MaterialX` checks its own generated source against the Core
  pass-neutrality rule and rejects a module that declared an entry point, bound
  a system value, named a binding slot or a pass mode, allocated group-shared
  storage, or discarded a fragment. hdMerlin owns the render pass, so such a
  module would take part of it over once a renderer composed it; it is now
  refused at generation rather than noticed by whoever composed it. Whole
  families are rejected rather than their members seen so far, so any
  `[[vk::...]]` attribute counts. A struct field merely *named* after a system
  value is left alone, a `:` that closes a conditional expression binds nothing,
  and a construct named in a comment or a string literal is not one that was
  declared.
- Forward lighting now accepts renderer-composed surface color and shading
  normal inputs through a pass-owned helper; the existing handwritten
  base-color/texture path remains an adapter over that same function.
- `CompileOptions` accepts a logical `source_document` identifier, and
  `CompileResult` echoes it alongside the MaterialX and generator versions, so
  a failed compile still reports where it came from and which versions produced
  it without a host-absolute path entering a diagnostic. A dependency that
  cannot be read or resolved is likewise reported by filename rather than by its
  resolved host path, and a bridged version names what it is a version of, so a
  host never has to guess whether it is reading the MaterialX library version or
  the shader generator's.

### Removed

- `MaterialFunctionModule::cache_key`, the transitional alias for
  `module_key`. A compiled artifact's identity is now a distinct key built by
  `merlin::MakeShaderArtifactKey`, so one field named after "cache" no longer
  stands for two different questions.

## [0.9.0] - 2026-07-18

### Added

- `Merlin::RenderBackend`, a backend-neutral factory, selection, capability,
  limit, submission, completion, presentation-target, telemetry, and structured
  error contract used by Vulkan and Hydra without native GPU/window types.
- `merlin-viewport`, a GLFW-hosted Vulkan application with resize, camera,
  picking, screenshots, benchmark output, vsync control, and optional OpenUSD
  stage loading through Hydra with bounds-based initial camera framing.
- Vulkan swapchain presentation with GPU-only offscreen-to-present blits,
  out-of-date/resize recovery, per-image completion semaphores, validation
  coverage, and FIFO or vsync-off present-mode selection.
- Boundary, install-consumer, viewport/headless parity, zero-readback,
  resize, Vulkan validation, and non-background Hydra USD viewport tests.

### Changed

- Hydra render execution now consumes the backend-neutral renderer contract;
  normal native viewport frames omit CPU AOV readback while usdview retains its
  RenderBuffer compatibility path.
- Hydra USD viewport framing and navigation now follow usdview's free-camera
  defaults and gestures, honor Y/Z `upAxis`, and preserve front-face culling
  while correcting Vulkan framebuffer Y orientation.
- Release metadata now records the viewport product and pinned GLFW 3.4
  fallback commit.

## [0.8.0] - 2026-07-17

### Added

- A backend-neutral shader capability/permutation contract and stable Forward
  shader ABI with reflected C++/Slang size, offset, entry-point, resource-class,
  descriptor set, and binding validation.
- Versioned `shaders/v1` packages containing Slang-generated SPIR-V, Metal
  compile-gate source, target reflection, and a deterministic SHA-256 manifest
  with compiler, profile, capability, dependency, generator, permutation, and
  cache-compatibility provenance.
- An explicit Metal conventional-Forward fallback declaration for the
  unsupported non-uniform bindless resource-indexing feature.
- Self-hosted Release capability evidence that builds the `v0.7.0` tag on the
  same GPU and retains matching raw benchmark and comparison JSON reports.

### Changed

- Vulkan conventional and bindless Forward now compile from shared Slang
  modules with pinned Slang 2026.8.x instead of the removed GLSL runtime source.
- Build-tree, Hydra-plugin, and install-tree shader packaging now tracks each
  generated artifact incrementally and preserves the versioned manifest and
  reflection files.
- Reference comparison artifacts now cover exact `instanceId` output alongside
  color, depth, and `primId`.

## [0.7.0] - 2026-07-16

### Added

- SceneExtractor snapshot provenance and resource deltas with explicit base
  revisions, per-kind upsert/removal queues, and geometry/texture/sampler
  reconciliation counters in benchmark and Hydra performance evidence.
- Structurally shared `FrameSnapshot` resource and draw tables with copy-on-
  write record replacement, immutable older revisions, and machine-readable
  visited/copied record, rebuilt-draw, and full-rebuild fallback counters.
- Vulkan-facing bindless sampled-image and deduplicated-sampler residency with
  finite generation-checked slots, materialized white/black/flat-normal/error
  images, dirty-only descriptor writes, completion-safe replacement, and
  current/peak/capacity/retirement telemetry in benchmark evidence.
- A non-uniform-indexed bindless Forward shader path with one global resource
  set and one persistent dynamic-material set per frame context, plus exact
  color/depth/primId/instanceId parity coverage against conventional Forward.
- Persistent vertex/index arena and mapped geometry-upload-ring telemetry for
  capacity, resident/free/retiring bytes, free-span fragmentation, range reuse,
  growth, wrap, and completion collection, with per-frame vertex/index/texture
  staged-byte evidence.
- Dedicated transfer-queue uploads with timeline synchronization and sampled-
  image ownership transitions, plus a validated single-queue fallback.
- `VK_EXT_memory_budget` heap evidence and renderer-owned device-local
  current/peak tracking, configurable hard VRAM limits, and structured
  `resource-exhausted` failure before overcommit.
- One-million-prim localized texture/sampler scaling evidence that visits one
  changed resource without copying dependent instances or rebuilding draws.
- Headless capability controls and workflow artifacts for automatic versus
  forced-conventional descriptor selection and actionable bindless-table
  capacity exhaustion.
- Validation image artifacts now compare forced-conventional output with the
  automatically selected bindless path for color, depth, and primId.

### Changed

- Localized geometry, material, instance, and light upserts now copy only the
  changed extraction records. Transform-only edits retain every draw record;
  visibility and material-binding edits rebuild only the dependent draw.
- Vulkan command recording caches dense resource-index and draw views by
  persistent-table identity, retaining constant-time hot-path lookup without
  rebuilding the views on static frames.
- Vulkan Mesh and image/sampler residency now skips table traversal for static
  snapshots, reconciles only dirty resources for continuous revisions, and
  falls back to full reconciliation for foreign, manually constructed, or
  revision-skipping snapshots.
- Pending texture upload commit/abandon handling now visits only textures
  touched by the submission instead of every resident texture.
- Descriptor-indexing-capable devices automatically select bindless Forward;
  configuration, feature, or limit failures retain conventional Forward with a
  machine-readable fallback reason.

## [0.6.0] - 2026-07-15

### Added

- `merlin-benchmark/v3` CPU/GPU stage distributions with queue timestamps,
  median/p95/p99/maximum and hitch summaries, expanded AOV/descriptor/map/wait/
  allocation counters, and fixed reference, million-triangle, 10,000-mesh,
  1,000-instance, AOV-combination, and 4K fixtures.
- Structural benchmark comparison reports with opt-in controlled-hardware
  timing thresholds and limiting-stage identification.
- Versioned Hydra performance JSON and raw OpenUSD Chrome traces separating
  delegate Sync, scene-index work, RenderWorld/extraction, Vulkan execution,
  readback, RenderBuffer map/resolve, CPU-to-Hgi upload, host composite, and
  presentation scopes.
- Host-neutral `merlin-diagnostic/v1` records with stable codes, source paths,
  dispositions, and named recovery actions, bridged to Hydra diagnostics and
  telemetry.
- A documented OpenUSD 26.05 Gaussian ingestion boundary using the standard
  `ParticleField3DGaussianSplat` and Hydra `particleField` representation,
  without a custom USD schema or direct PLY/SPLAT parser.

### Changed

- Capability CI now runs and retains comparable benchmark and Hydra
  performance evidence. Camera-only and static usdview phases enforce zero
  irrelevant geometry fetch/upload, allocation, shader, and pipeline work.
- Consolidated the bindless, GPU Scene, Visibility Buffer, and meshlet direction
  into one staged design and aligned the architecture, roadmap, benchmark
  contracts, support claims, capability fallbacks, and project overview with
  indexed-indirect-first delivery.
- Hydra mesh Sync now retains per-path topology, points, primvar, normalized
  payload, triangulation, and material state; transform, visibility, camera,
  and material-parameter edits avoid unrelated mesh work.
- RenderWorld, extraction, and Vulkan residency now preserve per-aspect
  revisions and changed ranges, allowing exact partial vertex/index uploads
  with safe full-upload fallback when the resident base revision differs.
- Hydra regression event schema v4 reports triangulation/packing rebuilds,
  changed vertices, coarse primvar invalidation, and diagnostics, and validates
  localized points, topology, primvar, transform, visibility, camera, and
  material-parameter phases.
- Hydra configuration now requires the validated OpenUSD 26.05 shared SDK,
  records the detected version, and rejects MSVC Debug builds when only Release
  OpenUSD libraries are available.

## [0.5.0] - 2026-07-14

### Added

- Host-neutral `MaterialIR` parameter blocks, feature masks, alpha/cutoff and
  double-sided state, revisioned RGBA8 textures and samplers, deterministic
  extraction records, and structured material fallback reporting.
- Vulkan image/sampler residency with completion-safe retirement, shader-module,
  descriptor-layout, and feature-keyed pipeline caches, plus base/vertex color,
  normals, UV image textures, directional lighting, and alpha-mask shading.
- Basic Hydra `UsdPreviewSurface`, `UsdUVTexture`, and distant-light translation
  into the same renderer path, covered by an install-tree textured usdview
  regression and a GPU material-resource lifecycle test.

### Changed

- The headless reference scene now exercises textured, directional-lit shading
  while preserving expected/actual/diff artifact generation.
- Rebased the forward roadmap around performance observability, incremental
  Hydra synchronization, a shared persistent Mesh/Gaussian resource model, a
  native Vulkan viewport, and standard OpenUSD Gaussian ingestion without a
  renderer-specific USD schema.
- Updated the capability workflow to OST 0.17.0 and documented the managed
  `ost renderer view` lifecycle separately from the external/prebuilt
  `--build-dir` escape hatch.

## [0.4.0] - 2026-07-14

### Added

- Explicit Vulkan `RenderRequest` → `Submit` → renderer-specific
  `CompletionToken` → timeout-aware `Resolve` execution, with frame-owned
  targets/readback lifetime and generation-safe geometry updates while older
  submissions remain in flight.
- Per-request color, depth, primId, and instanceId selection with independent
  Tier 0 CPU readback, structured invalid-request/resource-busy/timeout/
  device-lost/unsupported/backend error classification, and single-use token
  validation.
- Dependency-free RGBA PNG and float/uint OpenEXR sinks plus deterministic
  color/depth/primId expected/actual/diff artifact sets retained by Vulkan
  capability CI.
- OpenStrata 0.16 renderer-project manifests, logical target composition,
  machine-readable renderer evidence, and the `ost renderer view` development
  path for the co-built Hydra adapter, with a v0.17.0 dogfooding handoff covering
  build correctness, renderer adoption, evidence composition, and DCC hosts.

### Changed

- Capability CI now pins OST 0.16.0 and exercises `ost build` plus
  `ost validate`; release preparation keeps the OpenStrata project version in
  sync with `VERSION`.

## [0.3.0] - 2026-07-13

### Added

- Practical Hydra mesh normalization for normals, display color/opacity, UVs,
  indexed primvars, and constant/uniform/vertex/varying/face-varying
  interpolation. Primvar-only edits replace only the packed vertex payload.
- Deterministic ear-clipping triangulation for concave polygons, with holes and
  actionable malformed, out-of-range, degenerate, and self-intersecting
  topology diagnostics.
- Native Hydra PointInstancer transforms, including nested instancers and
  instance translate/rotate/scale/matrix primvars, flattened to shared Merlin
  geometry with independently keyed instances.
- `primId` and `instanceId` Vulkan attachments, CPU readback products, and
  Hydra `HdFormatInt32` RenderBuffer delivery alongside color and depth.
- Regression gates covering authored material binding, indexed face-varying
  primvars, concave polygons, native instancing, one million triangles, 10,000
  small meshes, and 256 repeated primvar edits.
- A root `VERSION` source of truth and `prepare-release` command that finalizes
  Unreleased changelog notes, dates the release, and updates comparison links.

### Changed

- Bumped the project and installed package metadata version to 0.3.0.
- Reduced mandatory release bookkeeping to `VERSION` and `CHANGELOG.md`;
  detailed records and product documentation now change only when their
  content changes.

## [0.2.0] - 2026-07-13

### Changed

- Replaced the monolithic `ExtractedScene` with an immutable, resource-granular
  `FrameSnapshot` split into geometry, material, instance, and draw records.
  Records are keyed by serialized handle (slot index plus generation) and
  resource revision; geometry payloads carry independent points/topology
  revisions and are shared across snapshots and instances. This is a breaking
  API change for extraction and Vulkan backend consumers.
- Reworked Vulkan geometry residency: per-mesh vertex/index ranges are
  suballocated from device-local arenas with first-fit free lists, staged
  through a persistently mapped ring buffer, uploaded only for the sub-resource
  whose revision changed (in place when the aligned range size is unchanged),
  and retired deterministically once the last frame that could reference them
  completes.
- Bumped the benchmark schema to `merlin-benchmark/v2`: a shared-geometry
  fixture (two meshes, two materials, three instances) and per-aspect edit
  baselines (`edit-transform`, `edit-visibility`, `edit-material`,
  `edit-points`, `remove-mesh`) replace the single `scene-edit` baseline, with
  geometry cache and suballocation churn counters in every baseline.

### Added

- `merlin-vulkan-resource-update` GPU test enforcing the v0.2.0 exit criteria:
  zero steady-state upload/allocation/pipeline work, zero geometry bytes for
  transform-, visibility-, and material-only edits, in-place dirty-range
  points updates, geometry sharing across instances, deterministic retirement
  of removed resources, and generation-safe handle reuse.
- `FrameCounters` fields `geometry_cache_hits`, `geometry_cache_misses`,
  `buffer_suballocation_count`, and `buffer_range_release_count`, and
  `RendererStatistics` fields `geometry_range_retirements`,
  `pending_geometry_retirements`, and `geometry_arena_blocks`.

## [0.1.0] - 2026-07-12

### Added

- Host-neutral `RenderWorld` and deterministic draw extraction libraries.
- Persistent Vulkan 1.4 offscreen rendering with color/depth CPU readback.
- Opt-in Hydra 2 adapter and install-tree usdview stable-update validation.
- Versioned CMake package exports for Core and optional Vulkan consumers.
- Windows/Linux Core CI and manually dispatched Vulkan/Hydra capability CI.
- Machine-readable Vulkan runtime provenance and retained validation artifacts.
- Deterministic `merlin-benchmark` JSON reports with environment metadata,
  per-stage CPU timings, structural counters, and first-frame, steady-state,
  and scene-edit baselines.
- Public contribution, security, build/install, package, support, architecture,
  roadmap, and delivery-history documentation.
- Versioned installed JSON metadata describing dependencies, configured layers,
  exported targets, and runtime-only products.
- Stable SemVer tag-driven Windows/Linux Core SDK releases with project-version
  validation and SHA-256 checksum assets.

Granular pre-release progress is retained in the
[delivery history](docs/reports/delivery-history.md).

[Unreleased]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.10...main
[0.18.10]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.9...v0.18.10
[0.18.9]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.8...v0.18.9
[0.18.8]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.7...v0.18.8
[0.18.7]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.6...v0.18.7
[0.18.6]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.5...v0.18.6
[0.18.5]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.4...v0.18.5
[0.18.4]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.3...v0.18.4
[0.18.3]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.2...v0.18.3
[0.18.2]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.1...v0.18.2
[0.18.1]: https://github.com/animu-sphere/hydra-merlin/compare/v0.18.0...v0.18.1
[0.18.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.17.0...v0.18.0
[0.17.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.8...v0.17.0
[0.16.8]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.7...v0.16.8
[0.16.7]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.6...v0.16.7
[0.16.6]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.5...v0.16.6
[0.16.5]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.4...v0.16.5
[0.16.4]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.3...v0.16.4
[0.16.3]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.2...v0.16.3
[0.16.2]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.1...v0.16.2
[0.16.1]: https://github.com/animu-sphere/hydra-merlin/compare/v0.16.0...v0.16.1
[0.16.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.15.0...v0.16.0
[0.15.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.14.1...v0.15.0
[0.14.1]: https://github.com/animu-sphere/hydra-merlin/compare/v0.14.0...v0.14.1
[0.14.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.13.1...v0.14.0
[0.13.1]: https://github.com/animu-sphere/hydra-merlin/compare/v0.13.0...v0.13.1
[0.13.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.12.0...v0.13.0
[0.12.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.11.0...v0.12.0
[0.11.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.10.0...v0.11.0
[0.10.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.8.0...v0.9.0
[0.8.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.7.0...v0.8.0
[0.7.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.6.0...v0.7.0
[0.6.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/animu-sphere/hydra-merlin/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/animu-sphere/hydra-merlin/releases/tag/v0.1.0
