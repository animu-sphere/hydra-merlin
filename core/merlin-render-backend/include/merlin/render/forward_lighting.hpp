#pragma once

#include <merlin/extraction/frame_snapshot.hpp>
#include <merlin/render/output_transform.hpp>

namespace merlin::render {

struct ForwardLightingSettings;
struct ForwardDomeLight;
inline constexpr std::size_t kForwardAdditionalLightCount = 7;
inline constexpr std::size_t kForwardDirectLightCount = kForwardAdditionalLightCount + 1;
inline constexpr std::uint32_t kForwardShadowMapSize = 2048;

struct alignas(16) DomeDrawConstants {
  Mat4 clip_to_environment;
  Vec4 radiance_scale;
};
static_assert(sizeof(DomeDrawConstants) == 80);

[[nodiscard]] DomeDrawConstants PackDomeDrawConstants(const ForwardDomeLight& dome);

// The current Forward profile evaluates one directional light. Select by
// stable identity, never by the dense table slot, which can move on removal.
// With no directional input, retain the unit +Z diagnostic light.
struct ForwardDirectionalLighting {
  Vec4 direction_intensity{0.0F, 0.0F, 1.0F, 1.0F};
  Vec3 color{1.0F, 1.0F, 1.0F};
  std::uint64_t light{};
};

// Directional lights emit along local -Z; the surface-to-source vector is
// transformed +Z. Translation and camera matrices do not affect it. A zero or
// non-finite axis uses +Z. Non-finite/negative color or intensity is rejected.
[[nodiscard]] ForwardDirectionalLighting ExtractForwardDirectionalLighting(
    const extraction::FrameSnapshot& snapshot);

struct ForwardDirectionalShadow {
  Mat4 world_to_shadow;
  // X is the one-based light slot. Y/Z are the texel size in world/depth units.
  Vec4 parameters;
  std::vector<std::size_t> casters;
};

struct alignas(16) ForwardAreaLight {
  Vec4 half_width;  // World-space half axis; w is the integrated Lambert response.
  Vec4 half_height; // World-space half axis; w is the integrated GGX radiance.
  Vec4 emission_normal; // Unit normal; w is 0 for inactive, 1 for rectangle, 2 for disk.
};
static_assert(sizeof(ForwardAreaLight) == 48);

[[nodiscard]] std::optional<ForwardAreaLight> PackForwardRectLight(
    const Mat4& transform, const RectLightShape& shape, float intensity);
[[nodiscard]] std::optional<ForwardAreaLight> PackForwardDiskLight(
    const Mat4& transform, const DiskLightShape& shape, float intensity);

struct ForwardLighting {
  // Direct light XYZ is a direction or a position as indicated by the
  // positional light mask in policy.w.
  ForwardDirectionalLighting primary;
  std::array<Vec4, kForwardAdditionalLightCount> additional_directions{};
  std::array<Vec4, kForwardAdditionalLightCount> additional_colors{};
  std::array<Vec4, 9> environment{};
  Mat4 world_to_environment;
  std::array<Vec4, 3> clip_to_view_direction{};
  Vec4 policy{0.15F, 0.85F, 0.0F, 0.0F};
  TextureHandle specular_texture;
  Vec4 specular_environment_scale;
  Mat4 clip_to_world;
  // XYZ is the axis toward the source. W is the outer angle in radians,
  // or -1 for a point light. Only read for positional lights.
  std::array<Vec4, kForwardDirectLightCount> spot_light_cones{};
  std::array<float, kForwardDirectLightCount> spot_light_inner_angles{};
  std::array<ForwardAreaLight, kForwardDirectLightCount> area_lights{};
  std::optional<ForwardDirectionalShadow> shadow;
};

[[nodiscard]] ForwardLighting PrepareForwardLighting(
    const extraction::FrameSnapshot& snapshot,
    const std::array<Vec4, 9>& default_environment,
    const ForwardLightingSettings& settings, bool prepare_shadows = true);

// Column-major draw transforms and inverse-transpose normals. Singular
// transforms retain the diagnostic identity normal basis.
[[nodiscard]] Mat4 MultiplyForwardMatrices(const Mat4& lhs, const Mat4& rhs);
[[nodiscard]] std::array<Vec4, 3> ForwardNormalMatrix(const Mat4& transform);

// Per-frame values packed into every Forward material constant block: the
// output transform and the surface policy (Ng orientation and debug view).
struct ForwardFramePolicy {
  Vec4 output_transform;
  Vec4 surface_policy{1.0F, 0.0F, 0.0F, 0.0F};
};

enum class ForwardMeshPass { DepthWriting, RefractionCapture, Blended };

// Snapshot draw indices in back-to-front view-space order for source-over.
[[nodiscard]] std::vector<std::size_t> PrepareForwardBlendedDraws(
    const extraction::FrameSnapshot& snapshot);

[[nodiscard]] inline bool IsForwardTransmissiveMaterial(
    const extraction::MaterialRecord& material, bool has_texcoords) noexcept {
  return material.parameters.transmission_weight > 0.0F &&
      HasMaterialFeature(material.features, MaterialFeature::DirectionalLight) &&
      HasMaterialFeature(material.features, MaterialFeature::ForwardSpecular) &&
      (material.parameters.metallic < 1.0F ||
          (material.metallic_texture && has_texcoords));
}

[[nodiscard]] inline Vec4 PackForwardSpecularFactors(const MaterialParameterBlock& material) {
  const double ior = material.specular_ior;
  const double fresnel = (ior - 1.0) / (ior + 1.0);
  const auto color = material.specular_color;
  const auto weight = material.specular_weight;
  return {color.x * weight, color.y * weight, color.z * weight,
      static_cast<float>(fresnel * fresnel)};
}

[[nodiscard]] inline Vec4 PackForwardTransmissionFactors(const MaterialParameterBlock& material) {
  const auto color = material.transmission_color;
  return {color.x, color.y, color.z, material.transmission_weight};
}

// Backends supply their ABI type and selected environment; policy packing is
// shared without coupling Core to either native binding layout.
template <typename Constants>
[[nodiscard]] Constants MakeForwardMaterialConstants(
    const extraction::MaterialRecord& material,
    const ForwardLighting& lighting,
    const ForwardFramePolicy& frame) {
  Constants result{};
  result.base_color = material.parameters.base_color;
  result.light_direction_intensity = lighting.primary.direction_intensity;
  result.light_color_alpha_cutoff = {lighting.primary.color.x,
      lighting.primary.color.y, lighting.primary.color.z,
      material.parameters.alpha_cutoff};
  result.diffuse_environment = lighting.environment;
  result.output_transform = frame.output_transform;
  result.surface_policy = frame.surface_policy;
  result.normal_map = {material.parameters.normal_scale,
      material.parameters.normal_flip_green ? -1.0F : 1.0F, 0.0F, 0.0F};
  result.light_policy = lighting.policy;
  result.additional_light_directions = lighting.additional_directions;
  result.additional_light_colors = lighting.additional_colors;
  result.world_to_environment = lighting.world_to_environment;
  result.surface_factors = {material.parameters.metallic,
      material.parameters.roughness, 0.0F, 1.0F / material.parameters.specular_ior};
  result.clip_to_view_direction = lighting.clip_to_view_direction;
  result.specular_environment_scale = lighting.specular_environment_scale;
  const auto emission = material.parameters.emissive_radiance;
  result.emissive_radiance = {emission.x, emission.y, emission.z,
      HasMaterialFeature(material.features, MaterialFeature::EmissiveTexture)
          ? 1.0F : 0.0F};
  result.specular_factors = PackForwardSpecularFactors(material.parameters);
  result.transmission_factors = PackForwardTransmissionFactors(material.parameters);
  result.clip_to_world = lighting.clip_to_world;
  result.spot_light_cones = lighting.spot_light_cones;
  result.spot_light_inner_angles = lighting.spot_light_inner_angles;
  result.area_lights = lighting.area_lights;
  if (lighting.shadow) {
    result.world_to_shadow = lighting.shadow->world_to_shadow;
    result.shadow_parameters = lighting.shadow->parameters;
  }
  return result;
}

} // namespace merlin::render
