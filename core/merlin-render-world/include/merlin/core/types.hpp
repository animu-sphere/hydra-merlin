#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace merlin {

namespace detail {
struct HandleFactory;
}

struct Vec2 {
  float x{};
  float y{};
};

struct Vec3 {
  float x{};
  float y{};
  float z{};
};

struct Vec4 {
  float x{};
  float y{};
  float z{};
  float w{};
};

// Host-neutral quaternion matching OpenUSD's real + imaginary component
// convention. Gaussian ingestion normalizes authored values before using them
// to derive covariance.
struct Quaternion {
  float real{1.0F};
  Vec3 imaginary{};
};

// Symmetric 3x3 covariance stored without redundant lower-triangle values.
struct Covariance3 {
  float xx{};
  float xy{};
  float xz{};
  float yy{};
  float yz{};
  float zz{};
};

struct Mat4 {
  std::array<float, 16> values{
      1.0F, 0.0F, 0.0F, 0.0F,
      0.0F, 1.0F, 0.0F, 0.0F,
      0.0F, 0.0F, 1.0F, 0.0F,
      0.0F, 0.0F, 0.0F, 1.0F};
};

// Color attachment clear value used by every backend and adapter when the
// host does not supply one. Viewport background expectations in tests are
// quantized from these components.
inline constexpr Vec4 kDefaultClearColor{0.018F, 0.025F, 0.028F, 1.0F};

template <typename Tag>
class Handle {
public:
  constexpr Handle() = default;

  // ChangeSet consumers receive serialized handle values. Rehydrating a handle
  // does not make it valid; RenderWorld still performs generation validation.
  [[nodiscard]] static constexpr Handle FromValue(std::uint64_t value) noexcept {
    return Handle(value);
  }

  [[nodiscard]] constexpr bool valid() const noexcept {
    return value_ != 0;
  }
  [[nodiscard]] constexpr std::uint64_t value() const noexcept {
    return value_;
  }

  friend constexpr bool operator==(Handle, Handle) = default;

private:
  explicit constexpr Handle(std::uint64_t value) : value_(value) {
  }
  std::uint64_t value_{};

  friend struct detail::HandleFactory;
};

struct MeshTag;
struct GaussianTag;
struct MaterialTag;
struct TextureTag;
struct SamplerTag;
struct InstanceTag;
struct CameraTag;
struct LightTag;
struct RenderSettingsTag;

using MeshHandle = Handle<MeshTag>;
using GaussianHandle = Handle<GaussianTag>;
using MaterialHandle = Handle<MaterialTag>;
using TextureHandle = Handle<TextureTag>;
using SamplerHandle = Handle<SamplerTag>;
using InstanceHandle = Handle<InstanceTag>;
using CameraHandle = Handle<CameraTag>;
using LightHandle = Handle<LightTag>;
using RenderSettingsHandle = Handle<RenderSettingsTag>;

struct MeshDescriptor {
  std::string label;
  // Mesh input adapters normalize interpolation and indexing so every
  // optional primvar has either zero entries or one entry per position.
  std::vector<Vec3> positions;
  std::vector<Vec3> normals;
  std::vector<Vec4> colors;
  std::vector<Vec2> texcoords;
  // Optional tangents: xyz direction of increasing u, w handedness (+/-1) so
  // that B = cross(N, T.xyz) * T.w. An all-zero tangent marks a vertex
  // without a frame. Missing tangents are generated from texcoord set 0 by
  // shared Mesh attribute preparation.
  std::vector<Vec4> tangents;
  std::vector<std::uint32_t> indices;
  // Host Mesh doubleSided state. Like a double-sided material it disables
  // back-face culling, and back-facing fragments flip Ng and Ns_base.
  bool double_sided{};
};

enum class GaussianProjectionMode { Perspective,
  Tangential };
enum class GaussianSortingMode { ZDepth,
  CameraDistance };

// Fully normalized Gaussian data accepted by RenderWorld. Source adapters
// resolve precision preference, fallback arrays, quaternion normalization, and
// covariance before this descriptor crosses into renderer-neutral Core.
struct GaussianDescriptor {
  std::string label;
  std::vector<Vec3> positions;
  std::vector<Covariance3> covariances;
  std::vector<float> opacities;
  std::uint32_t spherical_harmonics_degree{};
  // Particle-major coefficients. Each particle owns (degree + 1)^2 entries.
  std::vector<Vec3> spherical_harmonics_coefficients;
  GaussianProjectionMode projection_mode{GaussianProjectionMode::Perspective};
  GaussianSortingMode sorting_mode{GaussianSortingMode::ZDepth};
  Mat4 transform;
  bool visible{true};
};

enum class AlphaMode { Opaque,
  Masked,
  Blended };

enum class TextureFormat { Rgba8Unorm, Rgba8Srgb };

struct TextureDescriptor {
  std::string label;
  std::uint32_t width{};
  std::uint32_t height{};
  TextureFormat format{TextureFormat::Rgba8Unorm};
  // Tightly packed, top-left RGBA texels. Rgba8Srgb decodes RGB to linear
  // during sampling and leaves alpha linear.
  std::vector<std::uint8_t> pixels;
};

enum class FilterMode { Nearest,
  Linear };
enum class AddressMode { Repeat,
  MirroredRepeat,
  ClampToEdge };

struct SamplerDescriptor {
  std::string label;
  FilterMode min_filter{FilterMode::Linear};
  FilterMode mag_filter{FilterMode::Linear};
  AddressMode address_u{AddressMode::Repeat};
  AddressMode address_v{AddressMode::Repeat};
};

enum class MaterialFeature : std::uint32_t {
  None = 0,
  VertexColor = 1U << 0U,
  BaseColorTexture = 1U << 1U,
  DirectionalLight = 1U << 2U,
  // Tangent-space normal map; requires MaterialIR::normal_texture.
  NormalTexture = 1U << 3U,
  ForwardSpecular = 1U << 4U,
  MetallicTexture = 1U << 5U,
  RoughnessTexture = 1U << 6U,
  EmissiveTexture = 1U << 7U,
  OpacityTexture = 1U << 8U,
};

[[nodiscard]] constexpr MaterialFeature operator|(MaterialFeature lhs,
    MaterialFeature rhs) noexcept {
  return static_cast<MaterialFeature>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr MaterialFeature operator&(MaterialFeature lhs,
    MaterialFeature rhs) noexcept {
  return static_cast<MaterialFeature>(static_cast<std::uint32_t>(lhs) &
                                      static_cast<std::uint32_t>(rhs));
}

constexpr MaterialFeature& operator|=(MaterialFeature& lhs,
    MaterialFeature rhs) noexcept {
  lhs = lhs | rhs;
  return lhs;
}

[[nodiscard]] constexpr bool HasMaterialFeature(MaterialFeature value,
    MaterialFeature feature) noexcept {
  return (value & feature) != MaterialFeature::None;
}

struct MaterialParameterBlock {
  Vec4 base_color{1.0F, 1.0F, 1.0F, 1.0F};
  float metallic{};
  float roughness{0.5F};
  float alpha_cutoff{0.5F};
  // Tangent-space normal map decode: n = 2 * texel - 1, y negated when
  // normal_flip_green (a -Y/DirectX-convention map), xy scaled by
  // normal_scale, then renormalized. The default convention is +Y up.
  float normal_scale{1.0F};
  bool normal_flip_green{};
  // Nonnegative scene-linear RGB added to Forward surface lighting.
  Vec3 emissive_radiance{};
  // Handwritten Forward specular lobe. Tint and weight are in [0, 1].
  Vec3 specular_color{1.0F, 1.0F, 1.0F};
  float specular_weight{1.0F};
  float specular_ior{1.5F};
  // Handwritten Forward dielectric transmission. Both inputs are in [0, 1].
  Vec3 transmission_color{1.0F, 1.0F, 1.0F};
  float transmission_weight{};
};

struct TextureBinding {
  TextureHandle texture;
  SamplerHandle sampler;
  std::uint32_t texcoord_set{};
};

// Versioned, host-neutral contract for generated material functions. Source
// integrations populate this logical metadata; renderer backends derive their
// own native bindings and pipeline layouts from it.
inline constexpr std::uint32_t kMaterialAbiVersion = 1;
inline constexpr std::uint32_t kMaterialReflectionSchemaVersion = 1;

enum class MaterialValueType {
  Float,
  Float2,
  Float3,
  Float4,
  Integer,
  Boolean,
  Texture2D,
  Sampler,
  CombinedTextureSampler,
  Unknown,
};

struct MaterialParameterLayoutEntry {
  std::string name;
  MaterialValueType type{MaterialValueType::Unknown};
  std::uint32_t array_size{1};
};

struct MaterialParameterLayout {
  std::vector<MaterialParameterLayoutEntry> entries;
};

struct MaterialResourceLayoutEntry {
  std::string name;
  MaterialValueType type{MaterialValueType::Unknown};
  std::uint32_t array_size{1};
};

struct MaterialResourceLayout {
  std::vector<MaterialResourceLayoutEntry> entries;
};

enum class MaterialInputRequirement : std::uint32_t {
  None = 0,
  PositionObject = 1U << 0U,
  PositionWorld = 1U << 1U,
  NormalObject = 1U << 2U,
  NormalWorld = 1U << 3U,
  Texcoord0 = 1U << 4U,
  // Oriented world-space tangent and bitangent. Zero axes indicate no frame.
  TangentFrame = 1U << 5U,
};

[[nodiscard]] constexpr MaterialInputRequirement operator|(
    MaterialInputRequirement lhs, MaterialInputRequirement rhs) noexcept {
  return static_cast<MaterialInputRequirement>(
      static_cast<std::uint32_t>(lhs) | static_cast<std::uint32_t>(rhs));
}

constexpr MaterialInputRequirement& operator|=(
    MaterialInputRequirement& lhs, MaterialInputRequirement rhs) noexcept {
  lhs = lhs | rhs;
  return lhs;
}

// Every input the enum defines, folded once and next to the enum so a flag
// added above is added here on the following line.
//
// A checker that walks the flags one at a time static_asserts its own list
// against this, because a hand-written list that silently went stale would make
// the check quietly stop covering the new input rather than fail to build.
inline constexpr MaterialInputRequirement kAllMaterialInputRequirements =
    MaterialInputRequirement::PositionObject |
    MaterialInputRequirement::PositionWorld |
    MaterialInputRequirement::NormalObject |
    MaterialInputRequirement::NormalWorld |
    MaterialInputRequirement::Texcoord0 |
    MaterialInputRequirement::TangentFrame;

enum class MaterialResultField : std::uint32_t {
  None = 0,
  BaseColor = 1U << 0U,
  Metalness = 1U << 1U,
  SpecularRoughness = 1U << 2U,
  ShadingNormal = 1U << 3U,
  Occlusion = 1U << 4U,
  Emissive = 1U << 5U,
};

[[nodiscard]] constexpr MaterialResultField operator|(
    MaterialResultField lhs, MaterialResultField rhs) noexcept {
  return static_cast<MaterialResultField>(static_cast<std::uint32_t>(lhs) |
                                          static_cast<std::uint32_t>(rhs));
}

constexpr MaterialResultField& operator|=(MaterialResultField& lhs,
    MaterialResultField rhs) noexcept {
  lhs = lhs | rhs;
  return lhs;
}

// Every result field the enum defines, for the same reason as
// `kAllMaterialInputRequirements`.
inline constexpr MaterialResultField kAllMaterialResultFields =
    MaterialResultField::BaseColor | MaterialResultField::Metalness |
    MaterialResultField::SpecularRoughness | MaterialResultField::ShadingNormal |
    MaterialResultField::Occlusion | MaterialResultField::Emissive;

struct MaterialFeatureRequirements {
  MaterialInputRequirement inputs{MaterialInputRequirement::None};
  MaterialResultField results{MaterialResultField::None};
};

struct MaterialModule {
  std::string key;
  std::string entry_point{"evaluateMaterial"};
  std::uint32_t abi_version{kMaterialAbiVersion};
  std::uint32_t reflection_schema_version{kMaterialReflectionSchemaVersion};
  // Monotonic content revision for replacement under a stable external
  // material identity. Parameter-only edits do not change this revision.
  std::uint64_t revision{1};
  MaterialParameterLayout parameters;
  MaterialResourceLayout resources;
  MaterialFeatureRequirements requirements;
};

using MaterialValue =
    std::variant<float, Vec2, Vec3, Vec4, std::int32_t, bool>;

struct MaterialParameterValueEntry {
  std::string name;
  MaterialValueType type{MaterialValueType::Unknown};
  std::vector<MaterialValue> values;
};

struct MaterialParameterState {
  // Identity of runtime values scoped to a module. It remains separate from
  // the module key so identical graph topology can share generated code.
  std::string key;
  std::vector<MaterialParameterValueEntry> entries;
};

struct MaterialResourceValue {
  TextureHandle texture;
  SamplerHandle sampler;
};

struct MaterialResourceBindingEntry {
  std::string name;
  MaterialValueType type{MaterialValueType::Unknown};
  std::vector<MaterialResourceValue> values;
};

struct MaterialResourceState {
  // Identity of module-scoped logical assignments, independent of texture
  // content revisions.
  std::string key;
  std::vector<MaterialResourceBindingEntry> entries;
};

// MaterialIR is the only material representation accepted by the host-neutral
// scene model. Source graphs (Hydra, MaterialX, or a future DCC adapter) must be
// normalized before they cross this boundary.
struct MaterialIR {
  std::string label;
  MaterialParameterBlock parameters;
  std::optional<TextureBinding> base_color_texture;
  // Sampled as linear, non-color data and applied through the shared
  // surface tangent frame.
  std::optional<TextureBinding> normal_texture;
  AlphaMode alpha_mode{AlphaMode::Opaque};
  bool double_sided{};
  MaterialFeature features{MaterialFeature::VertexColor |
                           MaterialFeature::DirectionalLight};
  // Generated module identity and logical reflection are optional. Existing
  // basic materials continue through the handwritten renderer path.
  std::optional<MaterialModule> module;
  MaterialParameterState generated_parameters;
  MaterialResourceState generated_resources;
  // Linear scalar images on UV0. Their red channel replaces the corresponding
  // constant while a draw has usable texture coordinates and resources.
  std::optional<TextureBinding> metallic_texture;
  std::optional<TextureBinding> roughness_texture;
  std::optional<TextureBinding> emissive_texture;
  // UV0 cutout coverage from scene-linear RGB luminance.
  std::optional<TextureBinding> opacity_texture;
};

using MaterialDescriptor = MaterialIR;

struct InstanceDescriptor {
  std::string label;
  MeshHandle mesh;
  MaterialHandle material;
  Mat4 transform;
  bool visible{true};
};

// Winding after the camera projection and viewport transform. This is carried
// with the camera because a projection-space axis reflection reverses it.
enum class FrontFaceWinding {
  Clockwise,
  CounterClockwise,
};

struct CameraDescriptor {
  std::string label;
  Mat4 view;
  Mat4 projection;
  FrontFaceWinding front_face{FrontFaceWinding::Clockwise};
};

enum class LightType { Directional,
  Point,
  Spot,
  Dome,
  Rect,
  Disk };

struct SpotLightCone {
  // Outer half-angle off the emission axis. Softness is the fraction of
  // that angle over which intensity falls to zero.
  float angle_degrees{90.0F};
  float softness{};
};

struct RectLightShape {
  // Full extents in local X and Y. The source emits from the local -Z side.
  float width{1.0F};
  float height{1.0F};
  bool normalize{};
  float diffuse{1.0F};
  float specular{1.0F};
};

struct DiskLightShape {
  // Radius in the local XY plane. The source emits from the local -Z side.
  float radius{0.5F};
  bool normalize{};
  float diffuse{1.0F};
  float specular{1.0F};
};

struct LightDescriptor {
  std::string label;
  LightType type{LightType::Directional};
  Vec3 color{1.0F, 1.0F, 1.0F};
  // Directional intensity is the face-on unit-albedo Lambert response, before
  // the renderer's lighting/output policy. Hosts convert source radiance units.
  // Point and spot intensity use the same response at one scene unit, on-axis.
  // Rectangle and disk intensity is radiance divided by pi, before area normalization.
  float intensity{1.0F};
  // Directional lights emit along transformed local -Z; shading uses the
  // opposite transformed +Z vector toward the source.
  // Point and spot lights use the world translation. Spots emit along -Z.
  Mat4 transform;
  SpotLightCone spot_cone;
  // Explicit Forward can select shadow-enabled directional lights.
  bool shadow_enabled{};
  RectLightShape rect_shape;
  DiskLightShape disk_shape;
};

struct RenderSettingsDescriptor {
  std::string label;
  std::uint32_t width{};
  std::uint32_t height{};
  bool color_aov{true};
  bool depth_aov{true};
};

} // namespace merlin
