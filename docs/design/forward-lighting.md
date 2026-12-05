# Forward lighting

**Last reviewed:** 2026-12-05

Forward is the image reference for optional shading paths. This document
defines the Forward lighting contract: direct-light selection, Hydra light
energy conversion, the default output profile, and the validation rules that
compare backends and host presentation paths. It does not define a complete
physically based lighting model. Current implementation limits are listed in
the [support matrix](../reference/support-matrix.md#known-limitations); run
procedures are in the [Forward validation guide](../guides/forward-validation.md).

## Directional selection and coordinates

The native diagnostic profile in `Merlin::RenderBackend` selects the directional
record with the smallest stable light handle. Dense table positions are storage
locations, so deleting an unrelated light or compacting a table cannot change
the selected source. Removing the selected light selects the remaining smallest
handle. Stable-handle values include the generation, so creation order alone
does not determine selection. This is an explicit single-light profile, not
additive multi-light evaluation or special priority for host camera lights.

Lights emit along transformed local -Z. The shader receives the normalized
world-space +Z column, pointing from the surface toward the source. Translation
and camera matrices do not participate in this conversion. Normalization uses
double precision so very large or small finite float axes retain their
direction. A zero or non-finite axis explicitly recovers to +Z. Color and
intensity must be finite and nonnegative; invalid selected inputs produce an
`InvalidRequest` renderer error identifying the light. Zero intensity remains
zero. With no directional input, a unit white +Z diagnostic light is the
fallback. Point, Spot and Dome records are not selected by this profile.

The common conversion runs once per material preparation/render encoding, not
once per draw on Metal. It does not modify snapshots, geometry, material
variants or GPU resource identity.

## Explicit direct lights

Explicit Forward lighting adds up to eight directional, point, spot, rectangle
and disk lights in stable handle order, with a separate slot for the selected dome. Hydra
uses explicit lighting, and native requests can set
`forward_lighting.explicit_lights`. Point and spot positions use their
world-transform translation. Their intensity is the face-on, unit-albedo
Lambert response at one scene unit from the source and on the beam axis.
Each fragment uses the direction toward the source for Lambert and, for
specular Forward materials, GGX. Both terms have inverse-square falloff.
The squared-distance denominator has a floor of `1e-6` scene units squared.
A fragment at the light position receives zero contribution from that light.

A spot emits along transformed local -Z using the same axis normalization
and fallback as a directional light. The outer half-angle is in `[0, 180]`
degrees. Softness is clamped to `[0, 1]` and sets the inner angle to
`outer * (1 - softness)`. A hard cone gives full intensity on and inside the
outer angle. A soft cone fades from full to zero with cubic smoothstep over
the angular interval. The cone attenuation multiplies diffuse and GGX energy.
[OpenUSD ShapingAPI](https://openusd.org/dev/api/class_usd_lux_shaping_a_p_i.html)

The shared shader reconstructs world position from the rasterized clip
position using the inverse view-projection prepared once per frame when a
selected positional light is present. Invalid position, energy or spot cone
parameters, and a non-invertible view-projection, raise `InvalidRequest`.

### Rectangle and disk lights

Hydra translates USD `RectLight` into `LightType::Rect`. Width and height are
local X and Y extents. The world transform places and scales both edges. The
light emits on the side indicated by transformed local -Z, including when a
parent transform mirrors an axis. Surface area is the magnitude of the cross
product of the full transformed edges. `inputs:normalize` divides the emitted
radiance by that area. Color, intensity and exposure specify the emitted
radiance. Native callers provide radiance divided by pi in
`LightDescriptor::intensity` and set the dimensions, normalization, and
independent Lambert and GGX weights through `LightDescriptor::rect_shape`.
Hydra translates USD `DiskLight` into `LightType::Disk`, using `inputs:radius`
and the same lighting controls. With nonuniform scale or shear, the disk
becomes an ellipse in world space. Its area is pi times the magnitude of the
cross product of the transformed radius axes. Native callers set
`LightDescriptor::disk_shape`.
[OpenUSD LightAPI](https://openusd.org/release/api/class_usd_lux_light_a_p_i.html)
[OpenUSD DiskLight schema](https://openusd.org/release/api/class_usd_lux_disk_light.html)

The common Forward shader integrates both lobes using 16 fixed quadrature
samples over either emitter. Rectangles use a tensor-product Gauss–Legendre
rule. Disks use two Gauss–Legendre rings in squared radius with eight azimuths
per ring. Each sample accounts for the emitter cosine, inverse
squared distance and the surface response. The shared distance floor is
`1e-6` scene units squared. Very close receivers and near-mirror highlights
can show quadrature error. Area shadows and shaping are outside this profile.
An authored rectangle texture uses the light's uniform color with a diagnostic.
Hydra keeps the previous valid light when a transform or parameter edit is
invalid. Valid light edits retain resident geometry and material pipelines.

### Color temperature

USD rectangle, disk, and dome lights honor `inputs:enableColorTemperature`.
When enabled, Hydra derives a scene-linear Rec. 709 tint from OpenUSD's
blackbody RGB conversion and multiplies it into `inputs:color`. It normalizes
each channel to the 6500 K white point so the default leaves the authored
color unchanged. The supported range is 1000 to 10000 K, inclusive. Invalid
enabled temperatures retain the previous valid light when present. A disabled
temperature has no effect. The tinted dome radiance feeds diffuse lighting,
reflections, refraction on a screen-space miss, and the background.
[OpenUSD LightAPI](https://openusd.org/release/user_guides/schemas/usdLux/LightAPI.html)

## Directional shadows

Explicit Forward gives the first enabled, nonzero directional light in stable
light order a shadow map. The search covers the same eight direct-light slots
used for shading. Native callers set `LightDescriptor::shadow_enabled` and
`ForwardLightingSettings::explicit_lights`. Hydra reads `inputs:shadow:enable`
on a USD `DistantLight` with `ShadowAPI`. Changing the light attribute updates
its lighting record and preserves resident geometry.

Core fits a square orthographic volume to the light-space bounds of visible
Mesh draws. Bounds follow extracted geometry and instance transforms. The fit
uses the scene rather than the camera frustum, so an occluded or off-camera mesh
can still cast into view. Each backend renders opaque Mesh triangles into a
two-sided 2048 × 2048 depth map (16 MiB of depth texels). The shared Forward
shader performs nine depth comparisons with receiver-plane bias and blends them
with quadratic weights based on the receiver's position within the texel.
Visibility varies continuously across texel boundaries and multiplies the
light's direct Lambert and GGX terms. Environment and emissive lighting use the
existing evaluation. The opaque refraction capture uses the same shaded result.

The pass runs for shaded surfaces ahead of color, depth and ID rendering.
Camera AOVs continue to come from the main raster path. Vulkan uses conventional
indexed submissions for the shadow pass and retains the selected Forward path
for the camera pass. Shadow images are frame-owned and allocated on first use.
Vulkan continues with unshadowed lighting when its depth attachment format
cannot be sampled. The diagnostic profile, other direct lights, masked and
transmissive casters, generated material casters and receivers, Gaussian
shadows, shadow linking, and USD shadow color/distance/falloff are outside this
profile. Large scene bounds can reduce shadow map detail.

## Shared implementation boundary

`Merlin::RenderBackend` owns draw-matrix composition, inverse-transpose normal
matrices (including the singular-transform identity fallback), material-value
packing and environment/light inputs. Backends supply their native upload ABI
and selected environment to the common packing function.

`core/merlin-render-backend/shaders/forward-policy.slang` owns vertex evaluation,
SH lighting, the output transform, alpha-mask rejection and color/ID
outputs. `gpu-scene-forward.slang` owns table-backed material/geometry feature
selection, transforms and material overrides. Conventional, bindless and
GPU-driven Vulkan entries and native Metal entries call these modules.
Bindings, argument-buffer capacity, sampler transport and material placement
across stages remain backend adapters. Metal retains fragment-stage material
multiplication; the Vulkan vertex path retains its existing material placement.
Sharing policy does not change stage interpolation or extend generated-material
support.

## Default output profile

Vulkan and Metal implement one default output profile:

```text
linear = albedo * (0.15 * SH(N) + light_color * 0.85 * max(N ﾂｷ L, 0) * intensity)
output = linear / (1 + linear)          (component-wise Reinhard)
```

`SH(N)` is the packaged diffuse environment evaluated at the shading normal and
`L` the selected directional source. The Reinhard result is written to the
linear UNorm color AOV. Alpha is preserved until the existing mask/attachment
conversion.

`Merlin::RenderBackend` owns the GPU-independent Radiance loader, Lambert SH
projection/evaluation and the embedded packaged coefficients. A CPU gate
compares all embedded coefficients with the source HDR within 1e-6. Embedding
the nine vectors gives Metal SDK consumers the same default without a runtime
asset-path dependency. Vulkan additionally accepts a configurable HDR
environment through its native error boundary; custom environments are outside
the shared profile and carry no cross-backend parity claim.

## Metallic-roughness surfaces

The handwritten Forward profile enables direct specular for the opaque
MaterialX Standard Surface subset. Metalness and perceptual roughness come
from constants or the red channel of a direct linear UV0 float image. A
missing resource or missing UV0 uses the constant. Lighting uses the shared
surface shading normal after tangent-space normal mapping and the hemisphere
rule.

Each supported direct source contributes an isotropic GGX lobe with
correlated Smith visibility and Schlick Fresnel. The view direction comes
from the world-space viewing ray through the fragment for perspective and
orthographic cameras. Roughness is bounded to `[0.045, 1]` in the lobe.
Metalness blends the dielectric and metallic Schlick reflectance and scales
the diffuse term by `1 - metalness`.

Standard Surface `specular` and `specular_color` accept scene-linear constants
in `[0, 1]` and default to 1 and white. `specular_IOR` accepts finite constants
of at least 1 and defaults to 1.5. These inputs accept the same
[constant nodes](#materialx-constant-nodes) as emission. Hydra uses the
corresponding default and reports `hydra.material.materialx-subset` for
unsupported connections or invalid constants. The dielectric lobe uses
`((IOR - 1) / (IOR + 1))²` as its face-on
reflectance and scales the entire reflection by the weight and tint. An IOR
of 1 removes the dielectric reflection. The metallic lobe uses base color
as its face-on reflectance and applies weight times tint to the Schlick grazing
term as an approximation of MaterialX conductor edge tint. Direct lights and
dome IBL share both reflectance endpoints. Parameter edits update the material
data and reuse the existing shader and pipeline.
[MaterialX Standard Surface node definition](https://github.com/AcademySoftwareFoundation/MaterialX/blob/main/libraries/bxdf/standard_surface.mtlx)

The selected HDR dome supplies specular image-based lighting. Hydra builds a
512 × 544 RGBA8 atlas once per resolved environment image. It stores a
sharp 512 × 256 lat-long level, progressively filtered GGX roughness levels
and a 64 × 64 integrated Smith-GGX/Schlick BRDF table. RGBE preserves HDR
radiance in the panorama levels. Filtering and
interpolation operate on decoded linear radiance. The shader samples around
the shading normal's world-space view reflection, using the same dome
orientation as the panorama. It applies the dome color and energy before
the Forward output transform. Native callers can pass an atlas built by
`BuildSpecularEnvironment` through `ForwardDomeLight::specular_texture`.
The method uses the [GGX split-sum approximation](https://de45xmedrsdbp.cloudfront.net/Resources/files/2013SiggraphPresentationsNotes-26915738.pdf).

The material bindings travel through the conventional, bindless and GPU Scene
paths. Alpha mask, color conversion and ID output use the same shared policy.
Generated shaders that use the diffuse wrapper keep their existing lighting
contract. The [support matrix](../reference/support-matrix.md#forward-lighting-and-output)
lists the validated host configurations and remaining limits.

## Dome textures

Textured domes accept `automatic` or `latlong` mapping of Radiance HDR or
OpenEXR images. OpenEXR decoding uses OpenUSD Hio and accepts scene-linear
Rec. 709 half- or full-float RGB and RGBA. The loader ignores alpha, clamps
negative RGB to zero and encodes radiance as RGBE for the shared Forward
paths. Out-of-range radiance or unreadable assets produce a diagnostic and
retain the previous valid dome if present. Resolved assets share their
panorama, diffuse coefficients, and specular atlas across domes in the scene.

A USD `DomeLight` with an empty `inputs:texture:file` supplies uniform
radiance. Hydra shares one white RGBE texel and its specular atlas between
textureless domes in a scene. The analytic diffuse projection has only an
l=0 SH coefficient and gives unit irradiance divided by pi in every direction
before applying the light's color, intensity and exposure. Those values also
scale specular IBL, the off-screen refraction fallback, and the background.
The background can be hidden without changing the incident light.

Hydra selects the first valid dome in scene-path order. Unsupported mappings
use the same diagnostic and retain the previous valid dome if present.

## MaterialX image coordinates

Hydra uses the Mesh `st` primvar as UV0. Direct MaterialX images can use
implicit UV0, `texcoord` with index 0, or a vector2 `geompropvalue` naming
`st`. The loader keeps the MaterialX lower-left image origin for all three.
Other primvar names, connected property names and custom `geompropvalue`
defaults use the input's existing fallback and diagnostic.

## MaterialX constant nodes

Hydra accepts a direct standard `constant` node with a literal `value` for
Standard Surface base, specular, emission and transmission controls.
Use `ND_constant_float` for `base`, `metalness`, `specular_roughness`,
`specular`, `specular_IOR`, `emission` and `transmission`. Use
`ND_constant_color3` for `base_color`, `specular_color`, `emission_color` and
`transmission_color`. The node's default is zero or black when `value` is omitted.
RGB values use the scene-linear working space. Metalness and roughness
use the same `[0, 1]` clamp as inline values. The base weight multiplies
either the base color constant or the base color image sample.
Invalid connections on `base`, `base_color`, `metalness` or `specular_roughness`
fall back to the authored inline value when valid or the Standard Surface
default. Hydra translates valid node edits to material parameters.
[MaterialX standard nodes](https://github.com/AcademySoftwareFoundation/MaterialX/blob/main/documents/Specification/MaterialX.StandardNodes.md#procedural-nodes)

## Emissive radiance

Hydra multiplies the finite nonnegative Standard Surface `emission` weight
by `emission_color` in scene-linear RGB. Their defaults are zero weight and
white color. The color accepts a constant or a direct UV0 `image` of type
`color3`, with the same color-space, addressing, and filter rules as the
base-color image. Both inputs accept [constant nodes](#materialx-constant-nodes).
Tagged sRGB images are decoded before multiplication. Unsupported
connections, unreadable images, and invalid constants give zero emission and
report `hydra.material.materialx-subset` with the input name. Draws without UV0
report `surface.emissive-map.disabled` and suppress textured emission.
Native materials can supply `MaterialParameterBlock::emissive_radiance`
and multiply it by a sampled RGB value with `MaterialFeature::EmissiveTexture`
and `MaterialDescriptor::emissive_texture`.

Lit Forward adds emissive radiance to the reflected lighting before exposure
and tone mapping, including when every light is disabled. The emissive term
affects only the shaded surface's RGB. Editing the weight or a constant color
updates material parameters and reuses the existing shader and pipeline.

## Opacity masks

Hydra accepts a direct UV0 `image` of type `color3` for Standard Surface
`opacity`. It uses the same image loader, UV rules, color-space conversion and
sampler settings as base color. MaterialX Standard Surface reduces color
opacity to luminance. Forward uses Rec. 709 luminance in its linear RGB
working space and multiplies the existing surface alpha by that value. The
image's alpha channel is ignored.
[MaterialX Standard Surface node definition](https://github.com/AcademySoftwareFoundation/MaterialX/blob/main/libraries/bxdf/standard_surface.mtlx)

Hydra selects the masked path with a cutoff of 0.5 for a valid connection.
Only surviving fragments write color, depth, primId and instanceId. They use
the ordinary Forward shading and depth rules and write an alpha of 1.
Unsupported connections and unreadable images use the opaque fallback and
report `hydra.material.materialx-subset` with the input name. Draws without UV0
use their existing surface alpha and report `surface.opacity-map.disabled`.

Native callers can bind `MaterialDescriptor::opacity_texture` with
`MaterialFeature::OpacityTexture` and `AlphaMode::Masked`. The handwritten
Forward path uses the material's existing `alpha_cutoff` parameter. A
cutoff-only edit reuses the pipeline.

## Forward transparency and Gaussian composition

Vulkan and Metal execute these Forward passes in order.

1. When a transmissive draw and an eligible background draw are present, capture
   non-transmissive opaque and alpha-masked Mesh radiance and depth for refraction.
2. Draw the clear color or camera-visible dome, then the depth-writing Mesh
   surfaces and mesh display geometry. Opaque and masked transmissive surfaces
   write the depth and IDs of the visible interface.
3. Composite Gaussian splats against that Mesh depth. The nearest contributing
   splat supplies both picking IDs. The Depth AOV retains Mesh depth in both
   sorted and tiled execution.
4. Composite alpha-blended Mesh draws over the result in back-to-front order.
   These draws test against the depth from step 2 with less-or-equal comparison
   and write only color. Depth, primId and instanceId continue to describe the
   underlying Mesh or Gaussian result. Publish the final Color AOV after this pass.

The sort key is the view-space Z of the transformed local position-bounds
center, ascending for a camera looking down −Z. Use the local origin if bounds
are unavailable, and the stable instance identity to break depth ties. This
sort operates per draw. Intersecting draws, triangles within a draw and Gaussian
samples at different depths are composited using the fixed pass order. In
particular, a blended Mesh can cover a Gaussian that is closer to the camera.

Blended Mesh draws use straight source color with source-over blending. Alpha
is the clamped product of the authored base alpha and any enabled vertex,
base-color texture and opacity texture contributions. The pass blends the
shaded RGB after the existing Forward output transform. When Gaussian
composition uses a float working attachment, blended Mesh draws also use
that attachment before conversion to RGBA8. The mesh display modes that
override surface materials use their depth-writing diagnostic surfaces.

Blending is selected per material. Hydra uses it for constant
`UsdPreviewSurface` opacity below 1 with zero opacity threshold and for
grayscale Standard Surface opacity below 1 from an inline value or a
`constant` color3 node. Direct Standard Surface UV0 opacity images retain the
alpha-mask profile.

Coverage and transmission remain independent. A blended transmissive draw
shades using the same opaque capture or dome fallback as a depth-writing
transmissive draw, then applies its fractional coverage in step 4. Neither
Gaussian samples nor blended Mesh draws populate the refraction snapshot.
Blended draws use ordered CPU indexed submission. Generated materials on
these draws use the handwritten Forward fallback.

## Dielectric transmission

The handwritten Forward profile accepts constant `transmission` and
`transmission_color` in `[0, 1]`. The defaults are zero weight and white tint.
Open Chess Set uses full transmission with different tints on the black and
white pawn tops, along with shared roughness and normal maps. The active
transmission lobe scales down dielectric diffuse by `1 - transmission`.
Specular highlights keep the existing direct and dome lighting.

The visible interface bends the camera ray from air into the dielectric using
`specular_IOR` and the shading normal. The transmitted radiance uses the
scene-linear tint, the complement of the dielectric Schlick reflection, and
the dielectric fraction `1 - metalness`. It enters RGB before exposure and
tone mapping. A depth-writing interface supplies depth and picking IDs at any
transmission weight. Blended interfaces use the
[color-only coverage policy](#forward-transparency-and-gaussian-composition).
[MaterialX PBR specification](https://github.com/AcademySoftwareFoundation/MaterialX/blob/main/documents/Specification/MaterialX.PBRSpec.md)

Vulkan and Metal Forward capture the nearest eligible opaque and alpha-masked
Mesh surfaces into frame-owned scene-linear floating-point color and device
depth when a transmissive draw is present. Capture requires
renderable, sampleable `RGBA32F` and `D32F` images. The opaque pass applies
each surface's lighting and alpha test and bypasses the output transform. The main
pass searches along the projected refracted ray and accepts intersections
behind the visible interface. It refines depth crossings and samples the
opaque radiance at a verified hit. Missing and off-screen hits sample the
prefiltered dome at the material's roughness, including when the panorama is
hidden. The screen-space approximation has a bounded search and can miss
thin or occluded geometry. It resolves one interface against the opaque Mesh
snapshot. Metal converts NDC +Y to decreasing framebuffer row indices before
walking the same ray as Vulkan.

Unsupported weight or tint inputs (including textures) and active
`thin_walled`, depth, scatter, dispersion or extra roughness use zero
transmission and report `hydra.material.materialx-subset`. Constant edits
update material values. Each frame context allocates its capture targets on
the first mixed opaque/transmissive submission and reuses them at the same
extent. Metal creates the capture pipelines with its other Forward pipelines
and uses dome-only transmission if capture textures cannot be allocated.
The generated Vulkan material prototype continues to supply its diffuse
Forward profile for opaque draws.

## Output transform

Lit Forward surfaces use one renderer-neutral output contract:

```text
scene-linear lighting RGB
  -> exposure: multiply by 2^exposure_ev
  -> tone mapping: None or component-wise Reinhard
  -> display-referred linear RGB in the UNorm Color AOV
  -> host/display encoding (for example sRGB)
```

Exposure is compensation in stops: +1 EV doubles scene-linear energy; -1 EV
halves it. Finite values in `[-32, 32]` are accepted. The default is 0 EV and
Reinhard, preserving the previous lit Forward output. `None` bypasses tone
mapping; it does not bypass exposure or UNorm attachment clamping. Values above
one clip when written to RGBA8, so this mode is not an HDR output. Reinhard is
`exposed / (1 + exposed)`; shaders evaluate the equivalent
`scene_linear / (2^-exposure_ev + scene_linear)` to avoid overflowing finite HDR
inputs when applying positive exposure. Alpha, mask rejection, depth and IDs are
independent of the output transform. Clear color is already an AOV value and
is not transformed. Unlit diagnostic materials and Gaussian compositing retain
their existing output policy; this is not a transform over the final mixed image.

`OutputTransformSettings` travels with each `RenderRequest`; it never edits
scene, light or material revisions. Core validates settings and packs the same
constants for conventional, bindless, GPU Scene, GPU-driven and generated Vulkan
Forward, and native Metal Forward. `RendererSettings` uses the same defaults
and validator. ACES, unknown modes and invalid EV reject before submission;
Hydra setting rejection retains the previously applied value and revision.
Output-only edits update frame constants without geometry upload or new shader
variants/pipelines. The material constant ABI appends a 16-byte output record;
shader ABI 11 artifacts and their consuming binaries must be rebuilt together.
Backend contract version 4 identifies the extended Core request; static SDK
consumers must also rebuild against the updated public headers.

Hydra exposes `merlin:exposureEv` (float/double EV) and `merlin:toneMapping`
(`none` or `reinhard`, string/token). The native development viewport exposes
the same EV and tone-mapping controls. Hydra light `exposure` remains a separate
per-light input-energy control (see below); no host camera-light heuristic
participates in renderer exposure.

This contract does not perform working-space conversion, white balance,
chromatic adaptation, gamut mapping, OCIO/ICC transforms or HDR display output.
Host sRGB encoding follows the linear AOV and is owned by the host or native
presentation path. Reinhard is a bounded component-wise curve, not a complete
color-management system; its linear result is not itself sRGB encoded.

## Hydra distant-light energy

Hydra ingests `distantLight` color, intensity, exposure, diffuse, angle,
normalize and transform. OpenUSD's Hdx task controller chooses `distantLight`
for camera lights when `simpleLight` is unavailable, and supplies intensity
15000 with angle 0.53. See the pinned
[OpenUSD 26.08 task controller source](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/taskController.cpp).

The adapter converts that radiance into the face-on unit-albedo Lambert
response stored as Core intensity. For angular diameter `a` in `(0, 180]`
degrees, unnormalized input yields
`intensity * 2^exposure * diffuse * sin(a*pi/360)^2`.
Normalized input yields `intensity * 2^exposure * diffuse / pi`, independent
of angular size. The zero-angle delta case uses the UsdLux size-factor-1
convention and also divides by pi. These formulas follow the
[UsdLux normalization definition](https://www.forum.openusd.org/release/api/class_usd_lux_light_a_p_i.html).
For Hdx's intensity 15000, angle 0.53, exposure 0 and diffuse 1, the result
is approximately 0.321, rather than a Lambert multiplier of 15000. No
host-name/path heuristic or global exposure override participates.

Forward evaluates that amplitude at the light's center direction. The angular
diameter affects the energy conversion and the shadow map uses the same center
direction. Diameters above 180 degrees require a broader
illumination model and are rejected. Missing parameters use UsdLux defaults:
white, intensity/diffuse 1, exposure 0, angle 0.53 and normalize false.
Malformed values, non-finite/negative energy and unrepresentable output produce
`hydra.light.invalid-parameters`; rejection retains the entire previous light,
including its transform, or omits an invalid initial source. Zero energy stays
zero and clean Sync does not revise the light. The conversion applies equally
to authored Hydra distant lights; native Core-authored intensity remains a
directly specified Lambert response.

### Hydra point and spot lights

Hydra ingests USD `SphereLight` with `treatAsPoint` enabled. The adapter
multiplies intensity by `2^exposure`
and `diffuse`, then divides by pi for the unit-distance Lambert response.
Radius and `normalize` leave the zero-size conversion unchanged. A sphere
without the point hint is omitted with `hydra.light.unsupported-sphere`.
Cone angle and softness from `ShapingAPI` turn the point source into a spot
with the same on-axis energy. Active focus and IES settings report
`hydra.light.unsupported-shaping` and use the supported shape. Invalid energy,
position or cone values use `hydra.light.invalid-parameters` and retain the
previous valid light when one exists. A later edit retries the full light.
[OpenUSD SphereLight schema](https://openusd.org/release/user_guides/schemas/usdLux/SphereLight.html)

### usdview light controls

Hydra requests explicit lighting. **Enable Scene Lights** controls the authored
lights supplied by Hydra. **Enable Default Camera Light** controls the Hdx
camera source and contributes alongside supported authored lights.
**Enable Default Dome Light** controls the Hdx dome, which supplies diffuse SH
lighting, specular reflections on metallic-roughness surfaces, and the OpenUSD
Stinson Beach panorama. With all three disabled, lit
surfaces receive zero lighting. Native diagnostic requests retain the fill and
fallback defined above.

Both backends draw the dome before geometry, using the inverse projection,
camera rotation and dome orientation to sample the HDR panorama. Camera
translation does not move the panorama. The background is opaque, with clear
depth and background IDs, and receives the host display encoding. The standard
`domeLightCameraVisibility` setting hides the panorama while retaining diffuse
and specular illumination. The lit-surface exposure and tone-mapping contract applies to
surface lighting. See the [OpenUSD 26.08 light data source](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/taskControllerSceneIndex.cpp)
and the [support matrix](../reference/support-matrix.md#forward-lighting-and-output).

## Validation contract

These rules define what the Forward gates accept. They apply to each backend
and presentation path that registers the gate.

### Image and resource invariants

- Repeated native frames and returned camera poses require exact
  color/depth/primId/instanceId equality.
- Generated versus handwritten material color allows one RGBA8 step, with
  exact depth/IDs.
- Native versus Tier 0 compares interior center RGB within one step; different
  native/host projections preclude full-image equality. Host sRGB centers allow
  two steps after the independently evaluated transfer function.
- Tier 0/Hgi full-image comparison allows at most 0.25% changed pixels and 0.25
  mean-channel error.
- Camera, light and output edits require zero geometry fetch/upload and zero
  pipeline creation after setup; static frames additionally require zero
  uploads and allocations after all frame contexts are warmed.
- Illuminated color/white centers require headroom in linear and sRGB output.
  Explicit-light OFF probes with no authored light or dome require black.
- Renderer validation messages must be zero. Native Metal gates enable API and
  shader validation; Metal host gates enable API validation only, because host
  shader instrumentation fails OpenUSD display pipeline creation.

### Native fixtures

The native fixtures render color and white patches through Core-authored
inputs, including the converted Hdx camera-light amplitude, without a Hydra
host. Phases cover Camera Light ON/OFF, camera-only motion with a world-space
source, rotated and restored camera/light poses, explicit zero energy, colored
stable-handle selection through table compaction, retained snapshots, light
translation, extreme/degenerate axes, selected-source removal and no-source
recovery. Invalid energy/color inputs must reject and recover to an exact valid
image. Three normal-only phases (+Y, -Y, +X shading normals, no direct term)
isolate the SH environment.

An independent analytic oracle checks each center against the default output
profile within one RGBA8 step. Dark normal-only channels may quantize to zero;
they still require the declared tolerance and reject saturation. Each phase
repeats three times and returned views must match exactly.

The Vulkan material regression additionally renders differently colored
directional inputs, removes an unselected Point record that moves the last table
slot, and requires exact four-AOV parity with zero geometry upload and no
pipeline creation. Native Forward compares handwritten and generated MaterialX
prototype evaluation; this does not cover generated-material Hydra ingestion.

The Vulkan output fixture checks point-light cosine and inverse-square
falloff across the surface and GGX highlights at two distances. It also checks
mixed directional and point contributions, exact recovery after light motion
or removal, unchanged depth and IDs, and zero geometry uploads or pipeline
creation during light edits. The usdview lighting fixture checks authored
point-light motion, exposure edits, area-light fallback, and the Scene Lights
switch. Presentation comparisons include these captures.

The shared native spot fixture checks hard and soft edges against an angular
falloff oracle, including a spot in the fifth direct-light slot. The usdview
fixture checks authored softness, rotation, invalid-angle recovery and Scene
Lights, and includes those captures in the presentation comparison.

The Vulkan output fixture also lights a metallic patch with a small HDR
emitter in an otherwise black dome. All four Forward paths check the mirror
RGB, roughness blur, dome rotation, radiance scale, hidden background and
exact depth/ID restoration.

The CPU contract test exercises RenderWorld/extractor table compaction,
retained snapshots, camera changes, light translation, zero intensity,
extreme/degenerate axes, invalid energy and selected-light removal; installed
Core consumers compile and link the same helper. The GPU-free Hydra energy
regression integrates a spherical light cap at four angles and checks
normalized size invariance, exposure and diffuse scaling, zero/delta lights,
overflow, underflow and malformed inputs. An injected backend captures the
Sprim-to-snapshot path, including rotation, parameter-only edits, unchanged
revisions, atomic rejection, initial rejection/retry and removal. These tests
verify input energy; output quality requires image evidence.

### Output-transform fixtures

A GPU-free oracle checks None/Reinhard, black and HDR values, exposure endpoints,
invalid EV and reserved/unknown modes. A shared native image fixture uses an
independent double-precision lighting/exposure oracle at -32, -2, 0, +1, +4 and
+32 EV for each mode. Color agrees within one RGBA8 step; repeated/restored
images, alpha, depth and IDs are exact. Warmed output edits require zero uploads,
allocations and pipeline creation. Native Vulkan gates require each of
conventional, bindless, GPU Scene and GPU-driven paths to execute, with rejected
settings causing no submission. Handwritten/generated and native Metal lighting
fixtures run the same transform checks when those configurations are enabled.

Hydra output fixtures exercise the actual render settings, both tone modes and
-2, 0, +1 and +4 EV in linear and host sRGB output. They compare center colors
against the independent lighting/transform oracle within one/two steps,
respectively, and require repeated/restored images and zero geometry fetch,
upload or pipeline creation. Tier 0/Hgi comparison includes all 16 transform
images in addition to the default-profile lighting phases. MSL generation and
reflection are separate from Metal device execution evidence.

### Host lighting fixtures

usdview host fixtures use the supported UsdPreviewSurface subset, switch the
real Camera Light checkbox, and compare disabled color correction with the host
sRGB transfer function. Each fixture runs in `tier0` and, when the native bridge
is built and the host provides the matching Hgi driver, in the Hgi mode
(`hgi-vulkan` or `hgi-metal`). The Hgi mode requires GPU-copy telemetry rather
than accepting fallback. Native/host comparison checks linear center pairs
within one step and rejects mismatched backend reports; Tier 0/Hgi comparison
requires every lighting phase in order and checks baseline transfer evidence as
well as image tolerances.

### First-frame motion gate

A sweep moves through 17 poses from 0 to 30 degrees of yaw and back in
1.875-degree steps. Each color/white, linear/sRGB and Camera Light ON/OFF
combination first records converged references, then captures 32 successive
camera edits without processing the event loop or waiting for convergence. The
synchronous framebuffer grab must produce exactly one renderer event per
capture, with the camera change present. Every immediate image must equal its
independently captured settled pose exactly, including the return leg. Moving
frames retain color headroom, zero geometry fetch/upload, zero pipeline
creation and zero validation messages. Tier 0/Hgi comparison covers the
baseline, references and moving frames with the full-image tolerances.

### Qt navigation gate

Qt Alt+mouse press/move/release events drive usdview's StageView through
tumble, truck and zoom. A focused patch camera has a five-unit focus distance
and a wider lens so all three gestures change visible geometry. Each eight-step
excursion/return route is first captured with settled frames, then replayed
from a cloned free-camera state without processing the event loop or waiting
for convergence. Every immediate frame requires one renderer event carrying the
camera edit, the same replayed camera transform and exact settled-image
equality. Restoring the initial camera must restore its exact image after each
gesture; zoom's multiplicative out/back steps are not assumed to undo each
other. Camera Light ON/OFF, color/white, linear/sRGB, center headroom and the
resource invariants remain gates.

### External scene gate

An opt-in gate opens a local multi-mesh USD stage directly, preserving authored
geometry, transforms, materials and up axis. The default starting views derive
from usdview's frame-all free camera and use the stage-up-axis convention.
An optional camera recipe supplies a world-space eye, target and vertical field
of view for each starting pose. The [validation guide](../guides/forward-validation.md#external-scene)
shows how to select the Kitchen interior recipes. Each view reuses the Qt
navigation routes for Camera Light ON/OFF and linear/sRGB output, and starting
views must have distinct images with the camera source enabled. Authored scene
lights and the default dome are disabled to isolate the camera source.
Immediate frames must render once, match their settled
reference and replayed camera, preserve draw counts, and avoid geometry
fetch/upload or pipeline creation. Camera-light and output toggles must
visibly change the starting image at every viewpoint with illumination.

The `merlin-usdview-forward-scene/v2` report records the view recipe and
initial camera matrix, source/root-layer SHA-256, mesh count, coverage,
diagnostics and full-frame stored-PNG RGB saturation fractions
(`clipped_pixel_fraction`). These count any RGB channel equal to 255, including
unassociated translucent samples, and do not establish displayed-color
clipping. They are observations without a universal threshold for arbitrary
assets. Root-layer identity alone does not pin referenced layers or textures.
The asset is supplied locally; it is neither bundled nor downloaded.

### Scope of the motion gates

The motion, navigation and external scene gates edit an authored camera or
synchronously dispatch Qt events between captures. Framebuffer capture adds
readback and disk I/O, so these gates are neither timing gates nor evidence for
the absence of flicker at an unrestricted navigation rate. Scene coverage is
limited to the configured camera routes and the geometry visible along them.

### Cross-backend comparison

An offline comparator checks independently captured Vulkan and Metal reports
without requiring either machine to run the other backend. It requires 20
native center pairs covering the seven light/camera phases and three normal-only
environment phases within one RGBA8 step, and 24 host center pairs covering
linear/sRGB, color/white, ON/OFF and static/moving/restored poses within two
steps, per presentation mode. It rejects stale output profiles,
duplicate/missing phases, saturation, uploads and pipeline creation. Center
parity does not establish full-image backend rasterization parity, broader
scene or material parity, or custom-environment parity. The comparator's
GPU-free boundary tests are not backend execution evidence.

## Evidence

Evidence captured for these gates is available in the
[v0.16.2 release record](../releases/v0.16.2.md) and in the delivery history:
[independent backend validation and closure](../reports/delivery-history.md#v0162-independent-backend-validation-and-closure--2026-10-12),
[refreshed Metal default output](../reports/delivery-history.md#refreshed-metal-default-output-validation--2026-10-11),
[default output alignment](../reports/delivery-history.md#forward-default-output-alignment--2026-10-11),
[Metal host lighting and navigation](../reports/delivery-history.md#metal-forward-host-lighting-and-navigation--2026-10-11),
[native Metal lighting](../reports/delivery-history.md#native-metal-forward-lighting--2026-10-11),
[Kitchen starting viewpoints](../reports/delivery-history.md#forward-kitchen-starting-viewpoints--2026-10-11),
[external Kitchen navigation](../reports/delivery-history.md#forward-external-kitchen-navigation--2026-10-11),
[Qt mouse navigation](../reports/delivery-history.md#forward-qt-mouse-navigation--2026-10-11),
[first-frame camera sweep](../reports/delivery-history.md#forward-first-frame-camera-sweep--2026-10-10),
[Camera Light fixtures](../reports/delivery-history.md#forward-camera-light-fixtures--2026-10-10) and
[directional identity and Hydra light energy](../reports/delivery-history.md#forward-directional-identity-and-hydra-light-energy--2026-10-10).
