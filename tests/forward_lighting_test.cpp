#include <merlin/core/render_world.hpp>
#include <merlin/extraction/scene_extractor.hpp>
#include <merlin/render/backend.hpp>
#include <merlin/render/forward_lighting.hpp>

#include <cassert>
#include <cmath>
#include <limits>

namespace {

void Same(const merlin::render::ForwardDirectionalLighting& lhs,
    const merlin::render::ForwardDirectionalLighting& rhs) {
  assert(lhs.light == rhs.light);
  assert(lhs.direction_intensity.x == rhs.direction_intensity.x);
  assert(lhs.direction_intensity.y == rhs.direction_intensity.y);
  assert(lhs.direction_intensity.z == rhs.direction_intensity.z);
  assert(lhs.direction_intensity.w == rhs.direction_intensity.w);
  assert(lhs.color.x == rhs.color.x);
  assert(lhs.color.y == rhs.color.y);
  assert(lhs.color.z == rhs.color.z);
}

void DrawPolicies() {
  // Composition is column-major; translation must be transformed by the
  // parent matrix rather than simply added in the source coordinate system.
  merlin::Mat4 scale;
  scale.values[0] = 2.0F;
  scale.values[5] = 3.0F;
  scale.values[10] = 4.0F;
  merlin::Mat4 translation;
  translation.values[12] = 5.0F;
  translation.values[13] = 6.0F;
  translation.values[14] = 7.0F;
  const auto composed = merlin::render::MultiplyForwardMatrices(scale, translation);
  assert(composed.values[12] == 10.0F);
  assert(composed.values[13] == 18.0F);
  assert(composed.values[14] == 28.0F);
  assert(composed.values[15] == 1.0F);

  // An inverse-transpose normal stays perpendicular to the transformed
  // tangent even under shear, a reflected axis and nonuniform scale.
  scale.values[4] = 1.0F;
  scale.values[10] = -4.0F;
  const auto normal = merlin::render::ForwardNormalMatrix(scale);
  assert(normal[0].x == 0.5F);
  assert(std::abs(normal[0].x + 3.0F * normal[0].y) < 1e-6F);
  assert(normal[2].z == -0.25F);
  scale.values[10] = 0.0F;
  const auto singular = merlin::render::ForwardNormalMatrix(scale);
  assert(singular[0].x == 1.0F && singular[0].y == 0.0F);
  assert(singular[1].y == 1.0F && singular[2].z == 1.0F);

  struct Upload {
    merlin::Vec4 base_color;
    merlin::Vec4 light_direction_intensity;
    merlin::Vec4 light_color_alpha_cutoff;
    std::array<merlin::Vec4, 9> diffuse_environment;
    merlin::Vec4 output_transform;
    merlin::Vec4 surface_policy;
    merlin::Vec4 normal_map;
    merlin::Vec4 light_policy;
    std::array<merlin::Vec4, merlin::render::kForwardAdditionalLightCount> additional_light_directions;
    std::array<merlin::Vec4, merlin::render::kForwardAdditionalLightCount> additional_light_colors;
    merlin::Mat4 world_to_environment;
    merlin::Vec4 surface_factors;
    std::array<merlin::Vec4, 3> clip_to_view_direction;
    merlin::Vec4 specular_environment_scale;
    merlin::Vec4 emissive_radiance;
    merlin::Vec4 specular_factors;
    merlin::Vec4 transmission_factors;
    merlin::Mat4 clip_to_world;
    std::array<merlin::Vec4, merlin::render::kForwardDirectLightCount> spot_light_cones;
    std::array<float, merlin::render::kForwardDirectLightCount> spot_light_inner_angles;
    merlin::Mat4 world_to_shadow;
    merlin::Vec4 shadow_parameters;
    std::array<merlin::render::ForwardAreaLight, merlin::render::kForwardDirectLightCount> area_lights;
  };
  merlin::extraction::MaterialRecord material;
  material.parameters.base_color = {0.1F, 0.2F, 0.3F, 0.4F};
  material.parameters.alpha_cutoff = 0.25F;
  material.parameters.metallic = 0.4F;
  material.parameters.roughness = 0.3F;
  material.parameters.normal_scale = 0.5F;
  material.parameters.normal_flip_green = true;
  material.parameters.emissive_radiance = {0.5F, 1.0F, 2.0F};
  material.parameters.specular_color = {1.0F, 0.5F, 0.0F};
  material.parameters.specular_weight = 0.25F;
  material.parameters.specular_ior = 2.0F;
  material.parameters.transmission_color = {0.25F, 0.5F, 1.0F};
  material.parameters.transmission_weight = 0.75F;
  merlin::render::ForwardLighting lighting;
  lighting.primary.direction_intensity = {0.0F, 1.0F, 0.0F, 0.0F};
  lighting.primary.color = {0.5F, 0.6F, 0.7F};
  lighting.environment[8] = {1.0F, 2.0F, 3.0F, 4.0F};
  lighting.specular_environment_scale = {0.5F, 1.0F, 2.0F, 1.0F};
  const auto upload = merlin::render::MakeForwardMaterialConstants<Upload>(material, lighting,
      {merlin::render::PackForwardOutputTransform({}), {-1.0F, 3.0F, 0.0F, 0.0F}});
  assert(upload.surface_policy.x == -1.0F);
  assert(upload.surface_policy.y == 3.0F);
  assert(upload.output_transform.x == 1.0F);
  assert(upload.output_transform.y == 1.0F);
  assert(upload.output_transform.z == 1.0F);
  assert(upload.base_color.w == 0.4F);
  assert(upload.light_direction_intensity.y == 1.0F);
  assert(upload.light_direction_intensity.w == 0.0F);
  assert(upload.light_color_alpha_cutoff.z == 0.7F);
  assert(upload.light_color_alpha_cutoff.w == 0.25F);
  assert(upload.diffuse_environment[8].z == 3.0F);
  assert(upload.surface_factors.x == 0.4F && upload.surface_factors.y == 0.3F);
  assert(upload.normal_map.x == 0.5F && upload.normal_map.y == -1.0F);
  assert(upload.specular_environment_scale.x == 0.5F &&
         upload.specular_environment_scale.w == 1.0F);
  assert(upload.emissive_radiance.x == 0.5F && upload.emissive_radiance.y == 1.0F &&
         upload.emissive_radiance.z == 2.0F && upload.emissive_radiance.w == 0.0F);
  assert(upload.specular_factors.x == 0.25F && upload.specular_factors.y == 0.125F &&
         upload.specular_factors.z == 0.0F && upload.specular_factors.w == 1.0F / 9.0F);
  assert(upload.surface_factors.w == 0.5F);
  assert(upload.transmission_factors.x == 0.25F && upload.transmission_factors.y == 0.5F &&
         upload.transmission_factors.z == 1.0F && upload.transmission_factors.w == 0.75F);
}

void ViewDirections() {
  merlin::extraction::FrameSnapshot snapshot;
  // A right-handed perspective projection looks toward -Z. A Y flip changes
  // the effect of clip Y without changing the direction at the image center.
  snapshot.projection.values = {2, 0, 0, 0, 0, -3, 0, 0,
      0, 0, -1, -1, 0, 0, -0.1F, 0};
  snapshot.view.values[12] = 10.0F;
  auto rays = merlin::render::PrepareForwardLighting(snapshot, {}, {})
                  .clip_to_view_direction;
  assert(rays[0].x < 0 && rays[1].y > 0 && rays[2].z > 0);
  assert(rays[0].x / rays[2].z == -0.5F);
  assert(rays[1].y / rays[2].z == 1.0F / 3.0F);
  // In orthographic projection the ray is parallel across the image.
  snapshot.projection.values[11] = 0.0F;
  snapshot.projection.values[15] = 1.0F;
  rays = merlin::render::PrepareForwardLighting(snapshot, {}, {})
             .clip_to_view_direction;
  assert(rays[0].x == 0 && rays[1].y == 0 && rays[2].z > 0);
}

void ExplicitPointLights() {
  using namespace merlin::render;
  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  merlin::LightDescriptor light;
  light.type = merlin::LightType::Dome;
  const auto ignored = world.CreateLight(light);
  light.type = merlin::LightType::Point;
  light.transform.values[12] = 3.0F;
  light.transform.values[14] = 2.0F;
  const auto point = world.CreateLight(light);
  const auto directional = world.CreateLight({});
  for (std::size_t i = 0; i < kForwardAdditionalLightCount; ++i) {
    world.CreateLight(light);
  }
  extractor.Apply(world, world.Commit());
  auto snapshot = *extractor.snapshot();
  snapshot.view.values[12] = -5.0F;
  snapshot.projection.values = {2, 0, 0, 0, 0, -3, 0, 0,
      0, 0, -1, -1, 0, 0, -0.25F, 0};
  ForwardLightingSettings explicit_lights;
  explicit_lights.explicit_lights = true;
  const auto prepared = PrepareForwardLighting(snapshot, {}, explicit_lights);
  assert(prepared.primary.light == point.value());
  assert(prepared.primary.direction_intensity.x == 3.0F);
  assert(prepared.primary.direction_intensity.z == 2.0F);
  assert(prepared.additional_directions[0].z == 1.0F);
  assert(prepared.policy.z == 7.0F && prepared.policy.w == 253.0F);
  assert(prepared.spot_light_cones[0].w == -1.0F);
  const auto view_projection = MultiplyForwardMatrices(snapshot.projection, snapshot.view);
  const auto identity = MultiplyForwardMatrices(prepared.clip_to_world, view_projection);
  assert(identity.values == merlin::Mat4{}.values);
  assert(PrepareForwardLighting(snapshot, {}, {}).primary.light == directional.value());

  world.Remove(ignored);
  extractor.Apply(world, world.Commit());
  const auto compacted = PrepareForwardLighting(*extractor.snapshot(), {}, explicit_lights);
  Same(prepared.primary, compacted.primary);
  assert(compacted.policy.z == prepared.policy.z && compacted.policy.w == prepared.policy.w);
  light.transform.values[13] = std::numeric_limits<float>::infinity();
  world.UpdateLight(point, light, merlin::ChangeAspect::Transform);
  extractor.Apply(world, world.Commit());
  bool rejected = false;
  try {
    (void)PrepareForwardLighting(*extractor.snapshot(), {}, explicit_lights);
  } catch (const RendererError& error) {
    rejected = error.code() == RendererErrorCode::InvalidRequest &&
               error.operation() == "extract Forward point lighting";
  }
  assert(rejected);
}

void ExplicitSpotLights() {
  using namespace merlin::render;
  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  world.CreateLight({});
  merlin::LightDescriptor spot;
  spot.type = merlin::LightType::Spot;
  spot.transform.values[8] = 3.0F;
  spot.transform.values[9] = 4.0F;
  spot.transform.values[10] = 0.0F;
  spot.transform.values[14] = 2.0F;
  spot.spot_cone = {60.0F, 0.5F};
  const auto handle = world.CreateLight(spot);
  extractor.Apply(world, world.Commit());
  const auto retained = extractor.snapshot();
  ForwardLightingSettings settings;
  settings.explicit_lights = true;
  const auto prepared = PrepareForwardLighting(*retained, {}, settings);
  assert(prepared.policy.z == 1.0F && prepared.policy.w == 2.0F);
  assert(prepared.additional_directions[0].z == 2.0F);
  assert(prepared.spot_light_cones[1].x == 0.6F);
  assert(prepared.spot_light_cones[1].y == 0.8F);
  assert(std::abs(prepared.spot_light_cones[1].w - 1.04719755F) < 1e-6F);
  assert(prepared.spot_light_inner_angles[1] == prepared.spot_light_cones[1].w * 0.5F);

  spot.spot_cone.softness = 2.0F;
  world.UpdateLight(handle, spot, merlin::ChangeAspect::LightParameters);
  extractor.Apply(world, world.Commit());
  assert(PrepareForwardLighting(*extractor.snapshot(), {}, settings)
             .spot_light_inner_angles[1] == 0.0F);
  assert(retained->lights[1].spot_cone.softness == 0.5F);

  spot.spot_cone.angle_degrees = 181.0F;
  world.UpdateLight(handle, spot, merlin::ChangeAspect::LightParameters);
  extractor.Apply(world, world.Commit());
  bool rejected = false;
  try {
    (void)PrepareForwardLighting(*extractor.snapshot(), {}, settings);
  } catch (const RendererError& error) {
    rejected = error.code() == RendererErrorCode::InvalidRequest &&
               error.operation() == "extract Forward spot lighting";
  }
  assert(rejected);
}

void ExplicitRectLights() {
  using namespace merlin::render;
  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  world.CreateLight({});
  merlin::LightDescriptor rect;
  rect.type = merlin::LightType::Rect;
  rect.transform.values[0] = -2.0F;
  rect.transform.values[4] = 1.0F;
  rect.transform.values[5] = 3.0F;
  rect.transform.values[14] = 2.0F;
  rect.rect_shape = {2, 1, false, 0.5F, 0.25F};
  const auto handle = world.CreateLight(rect);
  extractor.Apply(world, world.Commit());
  const auto retained = extractor.snapshot();
  ForwardLightingSettings settings;
  settings.explicit_lights = true;
  const auto prepare = [&] {
    return PrepareForwardLighting(*extractor.snapshot(), {}, settings);
  };
  const auto prepared = prepare();
  assert(prepared.policy.w == 2.0F && prepared.additional_directions[0].z == 2.0F);
  assert(prepared.area_lights[0].emission_normal.w == 0.0F);
  const auto& shape = prepared.area_lights[1];
  assert(shape.half_width.x == -2.0F && shape.half_width.w == 6.0F);
  assert(shape.half_height.x == 0.5F && shape.half_height.y == 1.5F);
  assert(std::abs(shape.half_height.w - 9.42477796F) < 1.0e-6F);
  assert(shape.emission_normal.z == -1.0F && shape.emission_normal.w == 1.0F);

  rect.rect_shape.normalize = true;
  world.UpdateLight(handle, rect, merlin::ChangeAspect::LightParameters);
  extractor.Apply(world, world.Commit());
  assert(prepare().area_lights[1].half_width.w == 0.5F);
  assert(!retained->lights[1].rect_shape.normalize);

  rect.transform.values[5] = 0.0F;
  world.UpdateLight(handle, rect, merlin::ChangeAspect::Transform);
  extractor.Apply(world, world.Commit());
  bool rejected = false;
  try {
    (void)prepare();
  } catch (const RendererError& error) {
    rejected = error.code() == RendererErrorCode::InvalidRequest &&
               error.operation() == "extract Forward rectangle lighting";
  }
  assert(rejected);
}

void ExplicitDiskLights() {
  using namespace merlin::render;
  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  merlin::LightDescriptor disk;
  disk.type = merlin::LightType::Disk;
  disk.transform.values[0] = -2.0F;
  disk.transform.values[4] = 1.0F;
  disk.transform.values[5] = 3.0F;
  disk.transform.values[14] = 2.0F;
  disk.disk_shape = {0.5F, false, 0.5F, 0.25F};
  const auto handle = world.CreateLight(disk);
  ForwardLightingSettings settings;
  settings.explicit_lights = true;
  const auto prepare = [&] {
    extractor.Apply(world, world.Commit());
    return PrepareForwardLighting(*extractor.snapshot(), {}, settings);
  };
  const auto prepared = prepare();
  const auto& shape = prepared.area_lights[0];
  assert(prepared.policy.w == 1.0F && prepared.primary.direction_intensity.z == 2.0F);
  assert(shape.half_width.x == -1.0F && shape.half_height.x == 0.5F);
  assert(shape.half_height.y == 1.5F);
  assert(std::abs(shape.half_width.w - 2.35619449F) < 1.0e-6F);
  assert(std::abs(shape.half_height.w - 3.70110165F) < 1.0e-6F);
  assert(shape.emission_normal.z == -1.0F && shape.emission_normal.w == 2.0F);

  disk.disk_shape.normalize = true;
  world.UpdateLight(handle, disk, merlin::ChangeAspect::LightParameters);
  assert(prepare().area_lights[0].half_width.w == 0.5F);

  disk.disk_shape.radius = 0.0F;
  world.UpdateLight(handle, disk, merlin::ChangeAspect::LightParameters);
  bool rejected = false;
  try {
    (void)prepare();
  } catch (const RendererError& error) {
    rejected = error.code() == RendererErrorCode::InvalidRequest &&
               error.operation() == "extract Forward disk lighting";
  }
  assert(rejected);
}

} // namespace

int main() {
  DrawPolicies();
  ViewDirections();
  ExplicitPointLights();
  ExplicitSpotLights();
  ExplicitRectLights();
  ExplicitDiskLights();
  using merlin::render::ExtractForwardDirectionalLighting;
  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  const auto extract = [&] {
    extractor.Apply(world, world.Commit());
    return ExtractForwardDirectionalLighting(*extractor.snapshot());
  };
  const auto fallback = extract();
  assert(fallback.light == 0);
  assert(fallback.direction_intensity.z == 1.0F);
  assert(fallback.direction_intensity.w == 1.0F);

  // Removing the first table slot moves the last light ahead of the selected
  // directional input. Stable handles must still select the same source.
  merlin::LightDescriptor point;
  point.type = merlin::LightType::Point;
  const auto point_handle = world.CreateLight(point);
  merlin::LightDescriptor key;
  key.color = {0.2F, 0.4F, 0.8F};
  key.intensity = 2.0F;
  key.transform.values[8] = 0.0F;
  key.transform.values[9] = 3.0F;
  key.transform.values[10] = 4.0F;
  const auto key_handle = world.CreateLight(key);
  const auto fill_handle = world.CreateLight(merlin::LightDescriptor{});
  const auto selected = extract();
  assert(selected.light == key_handle.value());
  assert(std::abs(selected.direction_intensity.y - 0.6F) < 1e-6F);
  assert(std::abs(selected.direction_intensity.z - 0.8F) < 1e-6F);
  assert(selected.direction_intensity.w == 2.0F);
  assert(selected.color.z == 0.8F);
  const auto retained = extractor.snapshot();
  world.Remove(point_handle);
  Same(extract(), selected);
  Same(ExtractForwardDirectionalLighting(*retained), selected);

  // Camera motion and light translation have no effect on a world-space
  // directional source, and a zero intensity stays explicitly disabled.
  merlin::CameraDescriptor camera;
  camera.view.values[0] = -1.0F;
  camera.view.values[12] = 10.0F;
  const auto camera_handle = world.CreateCamera(camera);
  extractor.SetActiveCamera(camera_handle);
  key.transform.values[12] = 123.0F;
  world.UpdateLight(key_handle, key, merlin::ChangeAspect::Transform);
  Same(extract(), selected);
  key.intensity = 0.0F;
  world.UpdateLight(key_handle, key, merlin::ChangeAspect::LightParameters);
  assert(extract().direction_intensity.w == 0.0F);

  // Both very large and very small finite axes normalize without losing the
  // direction. Zero and non-finite axes share the +Z recovery on all backends.
  for (const auto magnitude : {std::numeric_limits<float>::max(),
           std::numeric_limits<float>::min()}) {
    key.transform.values[8] = magnitude;
    key.transform.values[9] = magnitude;
    key.transform.values[10] = 0.0F;
    world.UpdateLight(key_handle, key, merlin::ChangeAspect::Transform);
    const auto normalized = extract();
    assert(std::abs(normalized.direction_intensity.x - 0.70710678F) < 1e-6F);
    assert(std::abs(normalized.direction_intensity.y - 0.70710678F) < 1e-6F);
    assert(normalized.direction_intensity.z == 0.0F);
  }
  for (const auto invalid_axis : {0.0F,
           std::numeric_limits<float>::infinity(),
           std::numeric_limits<float>::quiet_NaN()}) {
    key.transform.values[8] = invalid_axis;
    key.transform.values[9] = 0.0F;
    key.transform.values[10] = 0.0F;
    world.UpdateLight(key_handle, key, merlin::ChangeAspect::Transform);
    const auto recovered = extract();
    assert(recovered.direction_intensity.x == 0.0F);
    assert(recovered.direction_intensity.y == 0.0F);
    assert(recovered.direction_intensity.z == 1.0F);
    assert(recovered.direction_intensity.w == 0.0F);
  }
  for (const bool invalid_color : {false, true}) {
    for (const auto invalid_value : {-1.0F,
             std::numeric_limits<float>::infinity(),
             std::numeric_limits<float>::quiet_NaN()}) {
      auto invalid = key;
      if (invalid_color) {
        invalid.color.y = invalid_value;
      } else {
        invalid.intensity = invalid_value;
      }
      world.UpdateLight(key_handle, invalid,
          merlin::ChangeAspect::LightParameters);
      bool rejected = false;
      try {
        (void)extract();
      } catch (const merlin::render::RendererError& error) {
        rejected = error.code() == merlin::render::RendererErrorCode::InvalidRequest &&
                   error.operation() == "extract Forward directional lighting";
      }
      assert(rejected);
    }
  }
  world.Remove(key_handle);
  assert(extract().light == fill_handle.value());
  world.Remove(fill_handle);
  Same(extract(), fallback);
}
