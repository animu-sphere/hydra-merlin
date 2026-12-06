# MaterialXGenSlang material boundary

**Date:** 2026-07-18

## Decision

This decision defines a shader-generation boundary, not production-wide
MaterialX support. A deliberately small subset generates a deterministic Slang material-evaluation module,
flow through the existing host-neutral material model, and execute in Vulkan
Forward while the same source passes SPIR-V and Metal-target compile and
reflection gates.

The governing rule is: **keep the feature slice small and make the boundary
production-quality**.

MaterialX documents, node graphs, and SDK types never become the persistent
Core scene representation. MaterialXGenSlang never generates or owns a Merlin
render pass.

## Repository mapping

The policy maps onto the current repository as follows:

| Layer | Repository location | Policy ownership |
| --- | --- | --- |
| Host-neutral scene and material semantics | `core/merlin-render-world` | `MaterialIR`, typed parameter state, logical texture/sampler bindings, exact input-space requirements, alpha policy, generated-module identity, and revisions |
| Immutable draw-facing extraction | `core/merlin-render-extraction` | Backend-neutral snapshot records and logical resource identity |
| MaterialX integration | `material/merlin-materialx` / `Merlin::MaterialX` | Document and library handling, validation, canonicalization, MaterialXGenSlang invocation, logical reflection, module keys, and source diagnostics |
| Slang target compilation | Existing Slang build/test pipeline, reusable without MaterialX-specific assumptions | Compiler invocation, target/profile options, target reflection, artifact keys, and compiler diagnostics |
| Vulkan execution | `backend/merlin-vulkan` | SPIR-V modules, descriptors, residency, pipelines, synchronization, Forward pass integration, and fallback rendering |
| Host translation | `adapters/*` | Source identity, MaterialX or Hydra input selection, diagnostic routing, and authored fallback policy |

`Merlin::MaterialX` is optional. A build with `MERLIN_ENABLE_MATERIALX=OFF`
must continue to build and exercise Core and the existing Vulkan material path.
The integration target privately depends on MaterialX; its public API exposes no
MaterialX SDK type. Core does not depend on MaterialX, Slang compiler APIs,
OpenUSD, Hydra, Vulkan, or Metal.

The existing repository does not need a speculative general runtime shader
service for this boundary. Target compilation may reuse or extract the existing
`slangc` build/test machinery, but its input, reflection, diagnostic, and cache
contracts must also work for handwritten Slang modules and must not be named or
shaped exclusively around MaterialX.

## Data flow and ownership

```text
MaterialX document
    -> material/merlin-materialx
    -> canonical material description
       |-> MaterialIR instance semantics
       `-> generated material module + logical reflection
    -> backend target artifact
    -> renderer-owned pipeline and pass
```

Hydra networks, the existing basic `UsdPreviewSurface` adapter, handwritten
materials, and future material sources normalize at the same `MaterialIR`
boundary. A raw MaterialX graph is input provenance, not a `RenderWorld`
resource.

MaterialXGenSlang owns:

- supported graph evaluation and node implementations;
- texture-sampling expressions and material-specific parameter interpretation;
- generation of a material-evaluation Slang module; and
- source-level logical input and resource reflection.

hdMerlin owns:

- geometry transforms and construction of shading inputs;
- normals, tangent frames, UVs, and other primvars;
- lights and environment lighting;
- alpha, depth, culling, and capability policy;
- AOV and picking output;
- render-pass composition; and
- backend resources, bindings, pipelines, synchronization, and lifetime.

This division lets Forward, a later Visibility resolve, and future passes reuse
the same generated material semantics without asking MaterialX to generate each
pass.

## Material function ABI

The semantic contract is equivalent to:

```slang
MaterialResult evaluateMaterial(
    MaterialInputs inputs,
    MaterialParameters parameters,
    MaterialResources resources);
```

MaterialXGenSlang may emit reflected global parameter or resource blocks, and a
renderer wrapper may adapt those blocks to this contract. The stable part is
the meaning, not whether every argument appears literally in the generated
function signature.

The boundary fixes the following logical ABI:

- the material-evaluation entry contract;
- required geometry inputs and their semantics;
- the minimum material result (`base_color`, `metalness`,
  `specular_roughness`, and a shading normal);
- optional glTF PBR results for occlusion and scene-linear emission;
- parameter and logical texture/sampler layout metadata;
- module and target-artifact identity;
- material feature requirements;
- ABI and reflection schema versions; and
- structured diagnostic classes.

Core types use renderer-neutral names such as `MaterialModule`,
`MaterialModuleKey`, `MaterialParameterLayout`, `MaterialResourceLayout`,
`MaterialFeatureRequirements`, and `MaterialDiagnostic`. These are logical
contracts, not a requirement to introduce every example as a separate C++ type.

The following remain backend-owned or deliberately extensible:

- Vulkan descriptor sets and bindings;
- Metal argument-buffer indices and offsets;
- pipeline layouts and native shader handles;
- Forward lighting data or Visibility-specific records;
- the complete Standard Surface field set; and
- MaterialX document paths and node-specific C++ types.

The current compiler returns raw supported graph outputs or a renderer-owned
minimum `MaterialResult` from `evaluateMaterial(MaterialInputs)`. Surface
evaluation reads the accepted upstream graph slice. The renderer applies its
own lighting to the result. Typed parameter/resource state and the Core
module reference cross the host-neutral boundary separately. Registered
parameter-only and resource-bearing SPIR-V artifacts execute through Vulkan
Forward after the
backend checks the consumer ABI and target reflection and packs typed instance
values into concrete target offsets. Generated texture/sampler composition
derives backend-owned descriptor layouts from the logical resource contract,
and the accepted SPIR-V/Metal artifacts and reflection are retained as
installed build evidence.

Generated UV0 uses a `vector2` from the renderer's Mesh texture coordinates.
The compiler reports an unsupported input for other reflected UV sets or
widths. MaterialXGenSlang evaluates `place2d` with the upstream pivot, scale,
rotation, offset, and operation order. These inputs are instance parameters
when authored as literals. A Vulkan draw missing the required UV0 uses
handwritten Forward and emits a material diagnostic naming `texcoord_0`.
Meshes with valid UV0 can use the same material's generated pipeline in that
frame.

A module with a direct `normalmap` reflects a `TangentFrame` requirement and
defines `MERLIN_MATERIAL_INPUT_TANGENT_FRAME` for the composing shader.
The renderer supplies `normalWorld`, `tangentWorld`, and `bitangentWorld`
from the shared surface frame. The tangent and bitangent are unit vectors
with the renderer's handedness and facing already applied. Zero axes signal
an unusable frame, so the map uses the base shading normal. Forward applies
its hemisphere rule to the evaluated result.

`merlin/core/material_abi.hpp` owns the agreement itself, in Core and without a
MaterialX, Slang, or backend type. It separates the two questions a consumer of
a generated module has to ask. Whether the consumer can use the module is
answered against a `MaterialAbiExpectation`, which is the renderer's own half of
the ABI: a module producing only a base color is correct for a pass that reads
only a base color and unusable for one that shades, and stating the consumer's
side explicitly is what lets one module pass for Forward and fail for a later
pass without changing the module. Whether the compiler produced what the module
declared is answered against a `MaterialTargetReflection`, restated from the
compiler's own reflection by whichever layer invoked it, because Core reads no
compiler's reflection format. That agreement is semantic and not positional:
SPIR-V reports a descriptor slot where Metal reports a buffer index for one
parameter, and neither spelling is part of what is being checked. Two targets
that agree with one module therefore agree with each other, so there is no
separate cross-target check.

The same header owns the pass-neutrality rule. A generated module that declares
an entry point, binds a system value, names a binding slot or a pass mode,
allocates group-shared storage, or discards a fragment has taken over part of
the pass, so `Merlin::MaterialX` applies the rule to its own output and refuses
such a module at generation rather than leaving it for whoever composes it. The
rule rejects whole families rather than the members of one seen so far — any
`[[vk::...]]` attribute is a binding decision, and a material function needs
none of them — because the cost of rejecting a harmless one is a generator fix
while the cost of missing one is a renderer that silently lost part of its pass.
For the same reason the scan fails closed on malformed text: an unbalanced quote
costs the rest of its line rather than the rest of the module, which would
otherwise leave the scan finding nothing and reporting a contaminated module as
clean. What the rule proves is structural: the module declares no pass. It does
not prove the module's arithmetic is free of lighting, which no scan of the text
can show and which stays the generator's own contract. The compiled artifacts
are checked for the same property, since a material that reached an artifact as
one of its entry points was not composed into the renderer's pass but became
one.

## Bounded feature contract

Required node and data coverage is intentionally narrow:

- constant and color values;
- image, texcoord, and normal inputs;
- multiply, add, mix, and channel `extract` for packed textures.

An explicit surface node, a surface graph output, or a `surfacematerial`
with a single surface connection can select one of these input sets. Surface
base weight, where present, multiplies the evaluated base color.

| MaterialX surface | Base weight | Base color | Metalness | Roughness | World-space normal |
| --- | --- | --- | --- | --- | --- |
| `standard_surface` | `base` | `base_color` | `metalness` | `specular_roughness` | `normal` |
| `gltf_pbr` | Implicit 1 | `base_color` | `metallic` | `roughness` | `normal` |
| `open_pbr_surface` | `base_weight` | `base_color` | `base_metalness` | `specular_roughness` | `geometry_normal` |

An authored literal on a stock surface may restate its standard-library
default for an input outside the subset. The compiler uses the default from
the resolved library nodedef, including the Standard Surface version selected
by the document. An empty `displacementshader` slot on `surfacematerial` is
equivalent to an omitted slot. Connected displacement and connections or
non-default values on surface inputs outside the subset report an
unsupported-input diagnostic that the host can route to its fallback.

`convert` may be supported as an implementation helper without expanding the
public coverage claim. A surface normal input accepts an already constructed
world-space normal or a direct MaterialX library `normalmap` using the
renderer-provided frame and scalar or vector2 scale. Use linear texture data
for normal maps, such as an `image` of type `vector3` bound as UNORM.
The [surface geometry contract](surface-geometry.md) owns the tangent frame
and facing rules.

The opaque glTF PBR profile also accepts the library's `gltf_colorimage`,
`gltf_image`, `gltf_normalmap`, and vector3 `separate3` nodes used by
BoomBox. Named outputs retain their selected channels. OPAQUE mode ignores
the alpha branch. Static controls for disabled lobes may be authored, as in
the glTF Default example. MASK and BLEND use the host's fallback.

Forward applies evaluated occlusion to diffuse and specular environment
lighting and adds direct light and emission independently. The texture
binder uses sRGB views for authored sRGB base-color and emissive images and
linear views for packed channels and normal maps.

The following are outside the bounded feature contract:

- full surface-model lighting closures, arbitrary documents, or broad procedural nodes;
- coat, transmission, subsurface, sheen, anisotropy, displacement, or volume;
- multiple-UV-set completeness, advanced color management, or production IBL;
- height-based `bump`, authored `normalmap` frame overrides, generated MASK or
  BLEND coverage, emission outside glTF PBR, or UV transforms beyond `place2d`;
- asynchronous compilation, prewarming, or pipeline libraries;
- Visibility Buffer integration;
- DCC-specific search-path compatibility; or
- faithful rendering of the complete OpenChess Set.

Unsupported features must be diagnosed; they must not silently produce a
plausible but incorrect result.

## Module, artifact, and instance identity

The contract keeps three identities separate:

```text
canonical graph topology -> material module key
parameter values          -> material instance state
texture assignments       -> resource binding state
```

The target-neutral material module key includes:

- canonical graph topology and compile-time specializations;
- MaterialX and standard-library version or fingerprint;
- MaterialXGenSlang version and pinned compatibility revision;
- generator options;
- material ABI and enabled feature set; and
- transitive include/library dependency fingerprints.

A target-artifact key adds:

- the material module/source identity;
- Slang compiler version;
- backend target, profile, and capability set;
- matrix/scalar layout and optimization/debug policy; and
- any target-specific generation options.

Runtime parameter values do not enter either shader key unless a documented
specialization changes topology, generated source, or the ABI. Texture content
or assignment does not enter the shader key unless it changes the declared
resource interface.

The compiler hashes generated source, its logical interface, ABI/reflection
versions, generator version/revision, fixed generator options, loaded standard-
library documents, and transitive generator-source includes into a target-
neutral module key. Reflected uniform defaults and resource defaults produce
separate instance and resource-state keys, so parameter-only and texture-
assignment edits keep the module key and source unchanged.

`merlin/core/shader_artifact.hpp` adds the target-artifact key as a Core
contract with no MaterialX, Slang, or backend types in it. A module identity
covers source and include content; the artifact key adds compiler and version,
target, profile, capability set, matrix layout, optimization and debug policy,
target-specific options, ABI version, permutation, and feature set. Handwritten
Slang supplies the fingerprint of its own sources and generated material
supplies its module key; nothing else about the two paths differs. A handwritten
module's include closure is recovered from the depfile the compiler emitted, not
declared by the build system, so an added include reaches the module identity
without anyone restating it. The shader manifest records both identities
together with the sources and policy fields they were computed from, and
`merlin-shader-artifact-key` recomputes every key in the emitted manifest
through the header, so the build system and the contract cannot drift apart.

Core stores typed generated-parameter values and resolved logical resource
bindings separately from the module definition. MaterialX filename defaults
remain integration-side identifiers until a host adapter resolves them to
RenderWorld texture/sampler handles. Extraction carries both states and their
independent revisions without consulting the source graph.

## Diagnostics and fallback

The MaterialX integration reports structured categories for at least:

- unsupported node, Standard Surface input, or type conversion;
- missing texture, include, or MaterialX library;
- shader-generation or Slang compile failure;
- reflection or ABI mismatch;
- backend target failure; and
- corrupt or incompatible cache data.

Where available, records include material identity, element path, node
category, input name, source document, backend target, generator/compiler
version, and the selected recovery. Integration-local diagnostics bridge into
the existing host-neutral `merlin-diagnostic/v1` sink before reaching Hydra or
another host.

A field is filled only where the producer can attribute the failure that
precisely. A failure detected against reflected interface rather than against a
document element can name the renderable and the input but no authored node, so
it leaves the node category empty instead of naming a node that did not fail.
No record carries a host-absolute path: a diagnostic that names one is not
reproducible between machines, so documents are identified logically and an
unresolvable dependency is reported by filename.

The categories, context, and ladder are owned by Core as
`merlin.material-diagnostic/v1` in `merlin/core/material_diagnostic.hpp`, not by
the MaterialX integration, so a MaterialX document, a Hydra network, and a
future material source classify the same failure identically. Each producer
keeps its own local diagnostic shape and bridges onto that contract;
`merlin/materialx/diagnostic_bridge.hpp` is the MaterialX side.

Fallback keeps rendering alive in this order when the declared policy permits:

1. evaluate a diagnosed supported simplification;
2. use the existing constant-base-color basic material; or
3. use the explicit error material.

The chosen fallback is visible in diagnostics, capability evidence, and
telemetry. A fallback is never reported as successful MaterialX coverage.

That last rule constrains the contract, not just its reporting: what a category
*permits* and what a producer *performed* are separate questions. A producer
that rejected a document outright simplified nothing, so it reports the
basic-material fallback even for a category whose failure could in principle
have been simplified. Claiming the simplification would record coverage that
was never generated.

The converse holds as well: only a failure costs a material. A warning against a
material that still generated substituted nothing, so it takes no rung, is
reported to the host as an ignored record rather than a rejection, and is not
counted as a substitution in fallback evidence.

Within the bounded subset an image resource must carry an authored filename at
generation time. Instance-time texture binding against a resource the document
left unnamed is out of scope, so such a document is rejected at generation
rather than producing a module carrying a resource identifier no host could
resolve.

## Backend integration

Forward retains its geometry, lighting, attachment, residency, and
synchronization structure. The backend composes the generated material function
into its renderer-owned fragment module:

```text
renderer geometry/lighting/pass module
                +
generated material-evaluation module
                =
backend Forward fragment pipeline
```

`backend/merlin-vulkan` owns every Vulkan handle and concrete layout. Neither
Core nor `material/merlin-materialx` stores a Vulkan object or binding number.

The accepted execution slice supports registered parameter blocks and
texture/sampler resources under conventional descriptors. When Forward
specular is enabled, the surface wrapper supplies evaluated metalness and
roughness to the same lighting policy as handwritten Forward. A missing/corrupt
artifact or resource, ABI/reflection/concrete-layout mismatch, or bindless
selection falls back to the basic material with a structured diagnostic and
frame evidence rather than being rendered through an incompatible layout.

The compile gate requires the same canonical module and ABI version to produce
SPIR-V and Metal-target output with semantically matching parameter and resource
reflection. Each backend derives its native layout from that reflection.

Metal registers the Forward and opaque-capture libraries by module key through
`metal::BackendOptions::generated_material_artifacts`. Their material buffers,
texture slots, and sampler slots share one reflected layout. The backend uses
the conventional Forward vertex function, binds current material state for
each draw, and caches libraries and pipelines by module and attachment layout.
When the frame needs an opaque capture, the backend prepares both pipelines
before drawing the generated material into either pass. An unavailable library
or required pipeline selects handwritten Forward for both passes and records
the recovery with the draw's material diagnostics.

The Hydra adapter can map a normalized Standard Surface profile to a
packaged module. It shares the handwritten path's resolved UV0 textures and
samplers and keeps the handwritten descriptor available for fallback. It
uses the compiler's logical module and defaults, and registers the concrete
layout from the composed backend fragments. Vulkan uses conventional descriptors
for this profile and selects opaque capture through the Forward specialization
constant. The host records a fallback when
an input cannot be represented by the profile. Edits to the bound values
and resources keep the packaged module identity.

## Validation

Unit and generation tests cover:

- deterministic graph canonicalization and keys;
- topology versus instance-parameter separation;
- include dependency tracking;
- supported and unsupported node diagnostics;
- diagnostic classification, record context, the fallback ladder under each
  host policy, and the flattening onto `merlin-diagnostic/v1`;
- logical reflection serialization and ABI mismatch detection;
- identical generated Slang for identical canonical input;
- SPIR-V and Metal-target compilation from the same module; and
- absence of renderer entry points, lighting, AOV, or pass-owned declarations
  in generated material source.

Small image fixtures cover constant dielectric, constant metal, textured
dielectric, add/multiply, mix, normal input, multiple material assignments, and
unsupported-node fallback. OpenChess Set may provide representative integration
smoke materials; complete visual fidelity is not a release gate.

## Contract validation

The boundary is validated when all of the following hold:

1. A MaterialX document deterministically produces a material-evaluation Slang
   module.
2. Vulkan Forward invokes the generated function.
3. The required small node/Standard Surface slice passes image tests.
4. The same module source produces SPIR-V and Metal-target artifacts.
5. Logical and target reflection agree with the versioned material ABI.
6. No MaterialX SDK type appears in a Core public API.
7. No Vulkan type or handle appears in the MaterialX integration boundary.
8. Graph topology, instance parameters, and resource binding state are
   separately identified.
9. Unsupported inputs produce a structured diagnostic and explicit fallback.
10. Core and the existing Vulkan material path build and run with MaterialX
    disabled.
11. Reuse of an identical graph performs no unnecessary regeneration.
12. Complete OpenChess Set reproduction remains outside this contract.

## Extension boundary

Broader Standard Surface, UV transforms, height-based bump maps, opacity and
emissive behavior, environment lighting, asynchronous compilation, prewarming,
texture/sampler residency, runtime parameter-only updates, shader sharing, mip
and gradient quality, and Forward/Visibility parity extend this boundary without
changing its ownership rules. Their delivery belongs in the
[backlog](../roadmap/backlog.md).

Metal consumes the common module/reflection contract but owns Metal residency
and pipeline layout. Persistent draw records carry material and module IDs, not
MaterialX graphs. Visibility resolve reuses the material-evaluation contract.
Gaussian appearance may share resource infrastructure but is not forced into a
MaterialX mesh BSDF.
