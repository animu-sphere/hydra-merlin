# Forward validation

This guide runs the Forward lighting gates and compares backends. The
[Forward lighting design](../design/forward-lighting.md#validation-contract)
defines what each gate checks and its tolerances; the
[support matrix](../reference/support-matrix.md) records what the resulting
evidence establishes.

Host gates need an available GPU, a window service, and an OpenUSD runtime that
includes usdview (an SDK-only package does not). CTest reports an unavailable
device or capability as a skip; review the output rather than treating a skip
as exercised coverage.

## Exposure and tone mapping

Native/API clients set `RenderRequest::output_transform` to
`{exposure_ev, ToneMapping::None}` or `{exposure_ev, ToneMapping::Reinhard}`.
Default construction selects 0 EV/Reinhard. The development viewport exposes
Forward exposure and tone mapping under renderer settings; use Apply to commit
the draft. Hydra hosts set `merlin:exposureEv` (float/double) and
`merlin:toneMapping` (`none`/`reinhard` string/token). These affect lit Forward;
Gaussian, clear color and unlit diagnostic colors keep their existing policy.
None can clip at the RGBA8 AOV and does not provide HDR output.

Run the CPU and Vulkan output gates:

```powershell
ctest --test-dir build/vulkan -C Release `
  -R 'merlin-(output-transform|vulkan-output-|metal-forward-source-abi)' --output-on-failure
```

The Vulkan modes are separate cases so optional-path skips stay visible.
`merlin-metal-forward-source-abi` produces native MSL and checks reflection
without Xcode or device execution. The Metal lighting gate includes the shared
native output fixture. Hydra lighting gates additionally capture
`usdview-first-frame-forward-output.json` and `output-*.png`, with linear/sRGB
oracle comparisons and exact image restoration; Tier 0/Hgi comparison includes
those 16 output images.

## Native gates

Vulkan material and lighting fixtures are part of the Vulkan test suite. The
generated-material comparison runs as `merlin-vulkan-generated-material` when
the optional MaterialX compiler and its Forward artifacts are enabled. Native
output lives under `tests/forward-images-{handwritten,generated}/{color,white}`.

In a Vulkan build with `MERLIN_ENABLE_MATERIALX=ON`, run the generated graph,
target-reflection, and execution checks together:

```sh
ctest --test-dir build/vulkan -C Release -L materialx --output-on-failure
```

The Vulkan fixture compares textured Standard Surface with handwritten Forward,
checks sampled colors for both `place2d` operation orders after parameter edits,
and checks sRGB decoding for a caller-bound sRGB texture. It verifies generated
and UV0 fallback draws sharing one material and checks pipeline and shader
module reuse on UV placement edits, texture changes, and resource restoration.
The glTF PBR and OpenPBR fixtures compare whole Vulkan Forward images with
handwritten materials using the same factors. They cover sRGB base color,
glTF's linear G/B roughness and metallic channels, and OpenPBR base weight.
They require exact depth and IDs, color within 2/255 per channel, and zero
new pipelines after edits to the packed texture or OpenPBR parameters.

The generated Standard Surface normal-map fixture compares lit and normal-view
images against handwritten Forward using the same linear UNORM texture.
It exercises generated and authored tangents, mirrored and double-sided
surfaces, the derivative frame, degenerate UVs, and diagnosed fallback when
UV0 is missing. Depth and picking IDs must match exactly. Scale and texel edits
must change the image on the existing pipeline and shader module, and restoring
both inputs must recover the original image.

The refraction fixture compares an HDR backdrop drawn with generated and
handwritten Forward. It checks the transmitted color and geometry AOVs when
the glass has a generated module but falls back to handwritten Forward because
its mesh has no UV0. Restoring the glass material must reuse the generated
backdrop's shader module and pipelines and reproduce the original image.

The verbose Vulkan CTest output reports the MaterialX compiler call time for
each fixture, including standard-library loading, document parsing and Slang
source generation. The separate `*-forward-compile` cases report Slang target
compilation wall time through CTest. The Vulkan runtime case reports backend
and GPU times for the first frame and the median of nine warm frames for four
64×64 fixtures with color, depth and picking readback. The first frame loads
the precompiled SPIR-V and creates its pipeline. Warm frames require identical
AOVs and zero shader module cache misses or pipeline creations. Use `-V` to
show the timings. To retain the full timing output in JUnit, pass
`--output-junit materialx.xml --test-output-size-passed 4096`.

The GPU-free Metal compilation gate composes the generated surface fixtures
into the Metal Forward fragment and opaque capture pass. The reflection check
matches parameter offsets and texture/sampler bindings against the standalone
Metal-target artifacts and verifies the renderer bindings and attachment types
in the composed shaders. These checks run under `-L materialx` on hosts with
Slang and Python.

In a Metal build with `MERLIN_ENABLE_MATERIALX=ON`, run the generated graph,
reflection, Apple Metal library compilation, and native image gates:

```sh
ctest --test-dir build/metal -C Release -L materialx --output-on-failure
```

`merlin-metal-generated-material` compares the native fixtures with handwritten
Forward on the device. It checks sRGB albedo, linear packed channels, tangent
frames, recovery from a missing texture or UV0, and refraction through a
handwritten draw over a generated backdrop. It requires exact depth and IDs,
color within 2/255 per channel, and library and pipeline reuse after edits.
The image comparison uses Metal API validation. On macOS 15 the shader
instrumentation changed the handwritten argument-buffer normal samples used
as the image reference. Use `-V` for generation time and the first and warm
64×64 backend and GPU timings. See the [support matrix](../reference/support-matrix.md)
for native execution evidence.

Run the native Metal gate in a Metal build:

```sh
ctest --test-dir build/metal -R '^merlin-metal-forward-lighting$' --output-on-failure
```

CTest enables Metal API and shader validation. PPM images, expected/actual
center RGB, resource counters and rejection counts live under
`tests/forward-images-metal/{color,white}`. The same gate, and each
`merlin-vulkan-output-<mode>` case, also runs the analytic
[surface geometry](../design/surface-geometry.md) fixture: 21 single-patch
cases compare the `geometric-normal`, `shading-normal-base`, `normal`,
`front-facing`, `tangent` and `bitangent` views with a double-precision oracle
(at most 1/255 per channel) and require single-sided back faces to stay
uncovered. Eight cases bind a constant tangent-space normal texture and cover
generated and authored tangents, scaled and green-flipped maps, transformed,
mirrored and double-sided frames, the derivative frame and the disabled map
without texture coordinates. The usdview normals fixture adds the same
normal-map probes through UsdPreviewSurface.

The native light fixtures also check a directional shadow cast by an occluded
mesh. They verify per-light attenuation, the opaque caster policy, and
restoration after disabling the shadow. A receiver that extends beyond the
camera checks that the shadow edge stays within a narrow band and that
visibility increases smoothly across that band. Camera depth, primId and
instanceId must remain exactly equal across shadow enable, caster motion and
light rotation.

## Standard Surface texture graphs and Look bindings

The MaterialX tests compile the calibration and reduced Wood graphs to SPIR-V
and Metal and compare their reflected layouts. If the configured MaterialX
data root includes `resources/Materials/Examples/StandardSurface`, the same
compiler test checks the original Greysphere Calibration, Wood and Brass Looks,
and selected Chess Set materials. With a multi-material document, pass an
explicit material name to the generator. The CLI searches the document's
directory for relative XIncludes. An SDK caller compiling XML text can set
`CompileOptions::document_directory` for the same behavior.

The calibration graph uses `place2d` and a clamped sRGB image. The reduced Wood
graph selects the color and roughness through distinct nodegraph outputs and
uses the stock `tiledimage` nodes at 4× UV tiling. Native Metal checks the
expected texel against handwritten Forward with sRGB color and linear
roughness, including sampler and tiling edits, exact image restoration, and
pipeline reuse. The native caller supplies the sampler address mode and texture
format when it binds each resource.

Run the USD composition check and the installed Open Chess Set regression on a
Hydra build with `usdMtlx` available. Configure the Chess Set stage as described
in [Open Chess Set](#open-chess-set).

```sh
ctest --test-dir build/metal-hydra -C Release -V \
  -R '^merlin-hydra2-(materialx-look|forward-chess)'
```

The Look check uses a small two-mesh fixture with XIncludes and collection
bindings. With `MERLIN_HYDRA2_MATERIALX_DATA_ROOT` pointing to the source tree,
it also inspects the original Wood, Brass, and Chess Set Look composition and
checks corresponding bindings on temporary copies with explicit collections.
OpenUSD 26.08 composes the original `geom`-only Looks as a single direct
binding. The installed USD Open Chess Set gate exercises its authored
per-mesh bindings, generated draws, fallback reasons and recovery.

## glTF PBR host gate

Run the installed-plugin check with a Hydra build that packages the
[generated MaterialX profiles](build-and-install.md#generated-materialx-for-hydra).

```sh
ctest --test-dir build/vulkan-hydra -C Release \
  -R '^merlin-hydra2-usdview-gltf-pbr$' --output-on-failure
```

Use `build/metal-hydra` for the same check with a Metal build.

The self-contained fixture checks generated selection, the UV0 row direction,
packed channels, normal perturbation, and pipeline reuse across factor and
file-input edits. It checks R-channel occlusion under separate direct and
indirect lighting configurations and measures sRGB emissive decoding in the
linear Color AOV. Missing normal or emissive images must
select Preview and emit diagnostics. Restoring the bindings must reproduce
the corresponding generated image. CTest
stages the installed plugin and writes the captures and per-frame telemetry to
`adapters/merlin-hydra2/usdview-gltf-pbr-install` in the build tree.

For a glTF file-format smoke, make the installed Merlin plugin and the
[glTF file-format plugin](../../formations/gltf-host-session/README.md)
discoverable in the same OpenUSD runtime. Set
`MERLIN_HYDRA2_GENERATED_MATERIALX=1` and use a sample in the opaque profile,
such as Khronos's `BoomBox.gltf` or `Avocado.gltf`. The
[`gltf_pbr_usdview_test.py` callback](../../adapters/merlin-hydra2/tests/gltf_pbr_usdview_test.py)
also accepts a `.gltf` stage and checks generated draw counts and coverage.
For `BoomBox.gltf` on Metal, set `MERLIN_METAL_HEAP_MIB=256` before starting
usdview. Its textures exceed the default 64 MiB scene heap. To repeat the
capture through Tier 0, also set `MERLIN_HYDRA2_DISABLE_HGI_METAL_BRIDGE=1`.

## Vulkan host gates

Run the focused lighting fixtures in a Vulkan/Hydra build with testusdview
available:

```powershell
ctest --test-dir build/vulkan-hydra -C Release `
  -R '^merlin-hydra2-forward-lighting' --output-on-failure
```

CTest also selects the native material fixture needed by the center
comparison. An SDK exporting `hgiVulkan` adds the Hgi host and full-image
comparison cases. Select the other gates with:

| Gate | CTest selection | Output |
| --- | --- | --- |
| Lighting | `-R '^merlin-hydra2-forward-lighting'` | `adapters/merlin-hydra2/forward-lighting-*-install` |
| First-frame motion | `-R '^merlin-hydra2-forward-motion'` | `adapters/merlin-hydra2/forward-motion-*-install`, `forward-motion-comparison.json` |
| Qt navigation | `-R '^merlin-hydra2-forward-navigation'` | `adapters/merlin-hydra2/forward-navigation-*-install`, `forward-navigation-comparison.json` |
| Surface normals | `-R '^merlin-hydra2-forward-normals'` | `adapters/merlin-hydra2/forward-normals-*-install`, `forward-normals-comparison.json` |
| External scene | `-R '^merlin-hydra2-forward-scene'` | `adapters/merlin-hydra2/forward-scene-*-install`, `forward-scene-comparison.json` |

Each host report retains images, per-frame JSON, structural counters and host
traces.

The lighting gate also exercises all eight combinations of usdview's Scene
Lights, Default Camera Light, and Default Dome Light using a red authored
distant light. It checks the Stinson Beach background and verifies that
`domeLightCameraVisibility` leaves the dome contribution on surfaces intact.
The same gate edits a point-mode `SphereLight` through point and spot phases.
It checks cone softness against the expected center intensity and requires
exact image recovery after a rejected cone edit or a restored orientation.
The `environment-area-*.png` captures cover live rectangle width, disk radius,
rotation edits, recovery after invalid dimensions, and rectangle normalization
combined with exposure. The textureless dome checks cover mixed lighting,
exposure, and independent background visibility.
The OpenEXR checks compare decoded RGB half and RGBA float panoramas against
the corresponding Radiance image and exercise missing-asset recovery.
For rectangles, disks, and an OpenEXR dome, the gate compares temperature
tinting with an equivalent authored RGB color, checks the neutral default
and recovery from an out-of-range temperature, and requires no geometry uploads
or new pipelines during the edits. Dome checks sample both a lit surface and
the background.
The native Forward output fixtures compare rectangle and disk diffuse shading
with dense numerical integrals and check area normalization, GGX, depth and
picking.
The `directional-shadow-*.png` captures exercise a live edit of USD
`inputs:shadow:enable` on an angled red distant light. The receiver loses the
red contribution in shadow and retains green fill. Moving the caster or
rotating the light clears the receiver's center. Restoring each transform
recovers the shadowed image, and disabling shadows recovers the unshadowed
image. The presentation comparison includes all nine shadow captures.
Each capture picks the receiver and caster through usdview and checks their
USD paths and reconstructed world-space depth. The full camera-depth checksum
must match across lighting edits at each caster pose, change when the caster
moves, and match again when the caster returns. The lighting gate writes
`usdview-first-frame-directional-shadow.json` and compares its evidence across
Tier 0 and the native Hgi bridge.

### External scene

Configure an existing Hydra build with a local stage, then run its gate:

```powershell
cmake -S . -B build/vulkan-hydra -DMERLIN_FORWARD_SCENE=C:/assets/Kitchen_set/Kitchen_set.usd
ctest --test-dir build/vulkan-hydra -C Release -R '^merlin-hydra2-forward-scene' --output-on-failure
```

An empty path leaves the scene cases unregistered; an explicitly configured
missing file fails configure. The asset is not provisioned by the GPU
capability workflow. On Metal the runner raises `MERLIN_METAL_HEAP_MIB` to 1024
unless it is already set, because Kitchen_set exceeds the 64 MiB default scene
heap.

Supply the checked-in camera recipes to run the Kitchen_set interior views.

```powershell
$views = (Resolve-Path adapters/merlin-hydra2/tests/fixtures/kitchen-interior-views.json).Path
cmake -S . -B build/vulkan-hydra `
  -DMERLIN_FORWARD_SCENE=C:/assets/Kitchen_set/Kitchen_set.usd `
  "-DMERLIN_FORWARD_SCENE_VIEWS=$views"
ctest --test-dir build/vulkan-hydra -C Release -R '^merlin-hydra2-forward-scene' --output-on-failure
```

Each JSON entry defines a unique lowercase `name`, world-space `eye` and
`target` coordinates in stage units, and `vertical_fov_degrees`. The gate runs
the listed views in order. Set `-DMERLIN_FORWARD_SCENE_VIEWS=` to restore the
default frame-all views. Both configurations use the same artifact directories,
so save the first run's artifacts before running the other if you need both.
The same camera file can be supplied to a Metal/Hydra build.

### Open Chess Set

Use an OpenUSD runtime with the `usdMtlx` file-format plugin and the complete
Open Chess Set asset directory. Point the material gate at the original stage.

```sh
cmake -S . -B build/metal-hydra \
  -DMERLIN_OPEN_CHESS_SET=/path/to/OpenChessSet/chess_set.usda
ctest --test-dir build/metal-hydra -R '^merlin-hydra2-forward-chess' --output-on-failure
```

The gate works with Vulkan/Hydra as well. It checks the board and pieces,
including the point-instanced pawns. Session-layer overrides isolate authored
base color, normal mapping, metalness and roughness on the board and each set
of pieces. A separate surface measures reflection and highlight width under
the camera light and a distant light, with and without the dome. It also
compares smooth and rough metal with only the default dome illuminating the
surface and its panorama hidden. With one light source active at a time, it
checks specular weight, tint and IOR edits under the distant light and dome,
including default fallback for invalid IOR and pipeline reuse. It compares
directly authored base, metallic-roughness, specular and emission values with
equivalent MaterialX `constant` connections and checks live node edits. With
every light disabled, it checks constant emission, UV0 orientation with implicit
coordinates and an explicit `st` connection, sRGB decoding, live intensity
edits, and recovery after unsupported connections or missing assets.
The opacity probe checks that a red/green UV0 image cuts the surface coverage
in half and that missing UVs or a missing image restore the original coverage.
With dome lighting on, the gate disables transmission on the black and white
pawn tops one group at a time and checks that restoring their authored values
restores the image. The native Vulkan Forward output fixtures also compare
transmitted HDR radiance against the expected tint, Fresnel values and ray
direction, and check roughness filtering, depth and picking IDs. The Vulkan
and Metal scene refraction fixtures move an HDR emissive backdrop behind the
surface, check the transformed color at the refracted hit and verify the miss
behavior. The Metal fixture bends the ray along framebuffer Y and checks
both direct draws and GPU Scene. The Open Chess Set gate recolors the board
in the session layer and counts pixels where the board's emission is visible
through the pawn heads. It checks that the authored image restores after the
edit.
Images, input counts and probe measurements are written to
`adapters/merlin-hydra2/forward-chess-*-install` under the build directory. When a native Hgi bridge is available, the test compares its
images with Tier 0. For a manual launch on Metal, set
`MERLIN_METAL_HEAP_MIB=1024` before starting usdview. The test runner uses the
same heap size by default. For a close view, use **Camera → Free Camera
Settings... → Override Near** and set it to `0.02` stage units.

The `merlin-hydra2-materialx-uv` test also checks opacity binding and recovery,
constant-node defaults and fallback, and transitions between constants and
images without a GPU. The native `merlin-vulkan-output-*` and
`merlin-metal-forward-lighting` tests check opacity against the color, depth,
primId and instanceId outputs.

With the [Hydra generated artifacts](build-and-install.md#generated-materialx-for-hydra)
packaged, the `merlin-hydra2-forward-chess-generated-*` cases opt in to
generated Forward in the installed Vulkan or Metal plugin. They check that
the authored board uses the generated pipeline, that a base-weight edit
reuses it, and that an unsupported coat input or missing board image selects
handwritten Forward.
Restoring the authored input must restore the generated draw and its original
image. The JSON evidence includes the channel error against the handwritten
board, the first generated frame, and median warm backend and GPU times. When
the native Hgi bridge is available, CTest also compares the generated captures
between Tier 0 and Hgi GPU copy.

## Metal host gates

Metal/Hydra builds register the lighting, first-frame motion, Qt navigation and
surface normals
fixtures for `tier0` and, when the native bridge is built, `hgi-metal`:

```sh
ctest --test-dir build/metal-hydra --output-on-failure \
  -R '^merlin-hydra2-forward-(lighting|motion|navigation|normals)'
```

Tier 0 sets `MERLIN_HYDRA2_DISABLE_HGI_METAL_BRIDGE=1` before delegate
creation; `hgi-metal` enables the bridge. Selecting `merlin-hydra2-forward-lighting`
also selects the native Metal fixture for the center comparison. Host
artifacts live under
`adapters/merlin-hydra2/forward-{lighting,motion,navigation,normals}-{tier0,hgi-metal}-install`,
with comparison JSON files alongside. Configuring `MERLIN_FORWARD_SCENE`
registers the external scene gate for both presentation modes.

## Comparing backends

After independent native and host runs on each backend, compare the saved
reports without requiring either machine to run the other backend:

```console
python tests/compare_forward_backends.py VULKAN_NATIVE_DIR METAL_NATIVE_DIR comparison.json --vulkan-host VULKAN_HOST_JSON --metal-host METAL_HOST_JSON
```

Native directories contain `color/comparison.json` and `white/comparison.json`.
Host inputs are the `usdview-first-frame-forward-lighting.json` files from the
same presentation mode; run the Tier 0 and Hgi comparisons separately. Add
`--vulkan-output` and `--metal-output` with the matching
`usdview-first-frame-forward-output.json` files to compare the 16 selectable
exposure/tone-mapping centers within the host tolerance.

## Capability workflows

The Windows GPU capability workflow selects and archives the native output,
lighting, motion and navigation gates using the pinned OpenUSD 26.08 Vulkan
Lookdev runtime and its matching Python interpreter, plus a MaterialX-enabled
Debug/Release build that executes generated and handwritten Forward. JUnit
checks reject missing or skipped required cases. Dispatch `suite=hydra` to
refresh only the host gates, or `suite=generated` for only the generated
Forward build. The scheduled Debug/Release Metal capability workflow
selects the native Metal gate and archives its images and reports. GPU-free
hosted Hydra validation excludes these cases through the `host-smoke` and `gpu`
labels; SDK-only compilation does not establish device-host execution.
