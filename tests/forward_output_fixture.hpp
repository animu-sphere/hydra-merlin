#pragma once

#include <merlin/core/render_world.hpp>
#include <merlin/extraction/scene_extractor.hpp>
#include <merlin/render/output_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace merlin::tests {

const auto& ForwardCounters(const auto& frame) {
  if constexpr (requires { frame.telemetry; })
    return frame.telemetry;
  else
    return frame.counters;
}

template <typename Render>
void VerifyForwardGaussianComposition(Render render) {
  RenderWorld world;
  extraction::SceneExtractor extractor;
  CameraDescriptor camera;
  camera.projection.values[10] = -1.0F;
  extractor.SetActiveCamera(world.CreateCamera(camera));
  MeshDescriptor quad;
  quad.positions = {{-0.8F, -0.8F, 0}, {0.8F, -0.8F, 0},
      {0.8F, 0.8F, 0}, {-0.8F, 0.8F, 0}};
  quad.indices = {0, 1, 2, 0, 2, 3};
  quad.double_sided = true;
  InstanceDescriptor mesh;
  mesh.mesh = world.CreateMesh(quad);
  MaterialDescriptor unlit;
  unlit.features = MaterialFeature::None;
  unlit.parameters.base_color = {0, 0, 1, 1};
  mesh.material = world.CreateMaterial(unlit);
  mesh.transform.values[0] = 0.5F;
  mesh.transform.values[12] = 0.5F;
  mesh.transform.values[14] = -0.25F;
  world.CreateInstance(mesh);
  const auto frame = [&] {
    extractor.Apply(world, world.Commit());
    return render(extractor.snapshot());
  };
  const auto baseline = frame();
  mesh.transform = {};
  unlit.alpha_mode = AlphaMode::Blended;
  // Author the near layer first to exercise sorting independently of creation order.
  unlit.parameters.base_color = {0, 1, 0, 0.5F};
  mesh.material = world.CreateMaterial(unlit);
  mesh.transform.values[14] = -0.45F;
  const auto near = world.CreateInstance(mesh);
  unlit.parameters.base_color = {1, 0, 0, 0.5F};
  mesh.material = world.CreateMaterial(unlit);
  mesh.transform.values[14] = -0.65F;
  const auto far = world.CreateInstance(mesh);
  const auto covered = [](const auto& result, int x, int channel) {
    return int(result.color.pixels[32 * result.color.row_pitch_bytes + 4 * x + channel]);
  };
  const auto check = [&](const auto& result, const auto& background, int red, int green) {
    if (std::abs(covered(result, 24, 0) - red) > 1 ||
        std::abs(covered(result, 24, 1) - green) > 1 ||
        std::abs(covered(result, 24, 2) - covered(background, 24, 2) * 0.25) > 1 ||
        std::abs(covered(result, 24, 3) - (255 * 0.75 + covered(background, 24, 3) * 0.25)) > 1 ||
        covered(result, 48, 0) != 0 || covered(result, 48, 1) != 0 ||
        covered(result, 48, 2) != 255 ||
        result.depth.pixels != background.depth.pixels ||
        result.prim_id.pixels != background.prim_id.pixels ||
        result.instance_id.pixels != background.instance_id.pixels) {
      throw std::runtime_error("blended Mesh order, depth rejection or underlying AOVs changed");
    }
  };
  check(frame(), baseline, 64, 128);
  mesh.transform.values[14] = -0.35F;
  world.UpdateInstance(far, mesh, ChangeAspect::Transform);
  check(frame(), baseline, 128, 64);
  mesh.transform.values[14] = -0.45F;
  world.UpdateInstance(far, mesh, ChangeAspect::Transform);
  check(frame(), baseline, 128, 64);
  mesh.transform.values[14] = -0.65F;
  world.UpdateInstance(far, mesh, ChangeAspect::Transform);

  GaussianDescriptor splat;
  splat.positions = {{-0.25F, 0, -0.3F}};
  splat.covariances = {{0.01F, 0, 0, 0.01F, 0, 0.0001F}};
  splat.opacities = {0.8F};
  constexpr float sh = 0.2820947918F;
  splat.spherical_harmonics_coefficients = {{-0.5F / sh, -0.5F / sh, 0.5F / sh}};
  const auto gaussian = world.CreateGaussian(splat);
  const auto blended = frame();
  world.Remove(near);
  world.Remove(far);
  const auto gaussian_only = frame();
  const auto pixel = 32 * gaussian_only.prim_id.row_pitch_bytes / 4 + 24;
  if (covered(gaussian_only, 24, 2) < 180 ||
      gaussian_only.prim_id.pixels[pixel] != static_cast<std::uint32_t>(gaussian.value())) {
    throw std::runtime_error("Gaussian did not contribute in front of the blended Mesh");
  }
  check(blended, gaussian_only, 64, 128);
}

template <typename Render>
void VerifyForwardDirectionalShadows(Render render, bool ndc_y_up) {
  RenderWorld world;
  extraction::SceneExtractor extractor;
  MeshDescriptor quad;
  quad.positions = {{-0.8F, -0.8F, 0.5F}, {0.8F, -0.8F, 0.5F},
      {0.8F, 0.8F, 0.5F}, {-0.8F, 0.8F, 0.5F}};
  quad.normals.assign(4, {0, 0, 1});
  quad.indices = {0, 1, 2, 0, 2, 3};
  quad.double_sided = true;
  MaterialDescriptor surface;
  surface.features = MaterialFeature::DirectionalLight;
  surface.parameters.base_color = {0.75F, 0.5F, 0.25F, 1.0F};
  const auto mesh = world.CreateMesh(quad);
  InstanceDescriptor receiver;
  receiver.mesh = mesh;
  receiver.material = world.CreateMaterial(surface);
  const auto receiver_handle = world.CreateInstance(receiver);
  InstanceDescriptor caster = receiver;
  caster.material = world.CreateMaterial(surface);
  // The caster is behind the receiver from the camera's viewpoint. Its
  // asymmetric footprint also checks the backend's shadow texture Y axis.
  caster.transform.values[0] = caster.transform.values[5] = 0.25F;
  caster.transform.values[12] = 0.3F;
  caster.transform.values[13] = 0.36F;
  caster.transform.values[14] = 0.3F;
  const auto caster_handle = world.CreateInstance(caster);
  LightDescriptor fill;
  fill.color = {0, 1, 0};
  world.CreateLight(fill);
  LightDescriptor sun;
  sun.color = {1, 0, 0};
  const auto sun_handle = world.CreateLight(sun);
  const auto frame = [&] {
    extractor.Apply(world, world.Commit());
    return render(extractor.snapshot());
  };
  const auto unshadowed = frame();
  sun.shadow_enabled = true;
  world.UpdateLight(sun_handle, sun, ChangeAspect::LightParameters);
  const auto shadowed = frame();
  const auto covered_y = ndc_y_up ? 20U : 43U;
  const auto rgb = [](const auto& result, unsigned x, unsigned y) {
    const auto pixel = y * result.color.row_pitch_bytes + x * 4;
    return std::array{result.color.pixels[pixel], result.color.pixels[pixel + 1],
        result.color.pixels[pixel + 2]};
  };
  const auto check_camera_aovs = [](const auto& result, const auto& reference) {
    if (result.depth.pixels != reference.depth.pixels ||
        result.prim_id.pixels != reference.prim_id.pixels ||
        result.instance_id.pixels != reference.instance_id.pixels) {
      throw std::runtime_error("directional shadow changed camera depth or IDs");
    }
  };
  const auto covered = rgb(shadowed, 41, covered_y);
  const auto lit = rgb(unshadowed, 41, covered_y);
  if (lit[0] < 180 || lit[1] < 120 || covered[0] > 1 || covered[1] != lit[1] ||
      covered[2] != lit[2] || rgb(shadowed, 41, 63 - covered_y) != lit) {
    throw std::runtime_error("directional shadow did not isolate its light on the receiver");
  }
  check_camera_aovs(shadowed, unshadowed);
  if (frame().color.pixels != shadowed.color.pixels) {
    throw std::runtime_error("directional shadow changed on a repeated frame");
  }
  caster.transform.values[12] = -0.3F;
  world.UpdateInstance(caster_handle, caster, ChangeAspect::Transform);
  const auto moved = frame();
  if (rgb(moved, 41, covered_y) != lit || rgb(moved, 22, covered_y) != covered) {
    throw std::runtime_error("directional shadow did not follow the caster transform");
  }
  check_camera_aovs(moved, unshadowed);
  surface.alpha_mode = AlphaMode::Masked;
  world.UpdateMaterial(caster.material, surface, ChangeAspect::MaterialFeatures);
  if (frame().color.pixels != unshadowed.color.pixels) {
    throw std::runtime_error("masked caster was written into the opaque shadow map");
  }
  surface.alpha_mode = AlphaMode::Opaque;
  world.UpdateMaterial(caster.material, surface, ChangeAspect::MaterialFeatures);
  if (frame().color.pixels != moved.color.pixels) {
    throw std::runtime_error("opaque caster did not return to the shadow map");
  }
  sun.shadow_enabled = false;
  world.UpdateLight(sun_handle, sun, ChangeAspect::LightParameters);
  if (frame().color.pixels != unshadowed.color.pixels) {
    throw std::runtime_error("disabling the shadow did not restore the unshadowed image");
  }
  sun.transform.values[8] = 0.6F;
  sun.transform.values[10] = 0.8F;
  world.UpdateLight(sun_handle, sun, ChangeAspect::Transform);
  const auto angled_unshadowed = frame();
  sun.shadow_enabled = true;
  world.UpdateLight(sun_handle, sun, ChangeAspect::LightParameters);
  const auto angled = frame();
  if (rgb(angled, 15, covered_y) != covered) {
    throw std::runtime_error("directional shadow did not follow the light transform");
  }
  check_camera_aovs(angled, unshadowed);
  for (unsigned y = 12; y < 52; ++y) {
    for (unsigned x = 30; x < 52; ++x) {
      if (rgb(angled, x, y) != rgb(angled_unshadowed, x, y)) {
        throw std::runtime_error("angled shadow map darkened an unoccluded receiver");
      }
    }
  }

  // Stretch the receiver beyond the camera to expose shadow texel steps at
  // the caster's right edge (world X = -0.1). The caster keeps its own scale.
  receiver.transform.values[5] = 80.0F;
  world.UpdateInstance(receiver_handle, receiver, ChangeAspect::Transform);
  sun.transform = {};
  sun.shadow_enabled = false;
  world.UpdateLight(sun_handle, sun, ChangeAspect::Transform | ChangeAspect::LightParameters);
  const auto wide_unshadowed = frame();
  sun.shadow_enabled = true;
  world.UpdateLight(sun_handle, sun, ChangeAspect::LightParameters);
  const auto wide_shadowed = frame();
  check_camera_aovs(wide_shadowed, wide_unshadowed);
  if (rgb(wide_shadowed, 25, covered_y) != covered ||
      rgb(wide_shadowed, 30, covered_y) != lit) {
    throw std::runtime_error("directional shadow edge spread too far across the wide receiver");
  }
  auto previous = covered[0];
  for (unsigned x = 26; x <= 29; ++x) {
    const auto edge = rgb(wide_shadowed, x, covered_y);
    if (edge[0] <= previous || edge[0] >= lit[0] || edge[1] != lit[1] || edge[2] != lit[2]) {
      throw std::runtime_error("directional shadow edge did not blend between texels");
    }
    previous = edge[0];
  }
}

// Render a 64x64 linear patch on Z=0.5 with explicit lighting and no dome.
template <typename Render>
void VerifyForwardSpotLights(RenderWorld& world, Render render, Vec4 albedo) {
  const auto unlit = render();
  LightDescriptor spot;
  spot.type = LightType::Spot;
  spot.color = {1, 0, 0};
  spot.transform.values[14] = 1.5F;
  spot.spot_cone = {20, 0};
  auto handle = world.CreateLight(spot);
  const auto check = [&](double softness) {
    auto frame = render();
    const auto& counters = ForwardCounters(frame);
    if (counters.upload_bytes != counters.gpu_scene_upload_bytes ||
        counters.pipeline_creation_count != 0 ||
        frame.depth.pixels != unlit.depth.pixels ||
        frame.prim_id.pixels != unlit.prim_id.pixels ||
        frame.instance_id.pixels != unlit.instance_id.pixels) {
      throw std::runtime_error("spot-light edits changed resources, depth or IDs");
    }
    for (const auto x : {16, 24, 32, 47}) {
      const double x_world = (2.0 * x + 1) / 64 - 1;
      const double offset = std::hypot(x_world, 1.0 / 64);
      const double angle = std::atan(offset) * 180 / std::numbers::pi;
      const double inner = 20 * (1 - softness);
      const double t = softness == 0 ? double(angle > 20)
          : std::clamp((angle - inner) / (20 - inner), 0.0, 1.0);
      const double attenuation = 1 - t * t * (3 - 2 * t);
      const double response = attenuation / std::pow(1 + offset * offset, 1.5);
      const auto pixel = 32 * frame.color.row_pitch_bytes + x * 4;
      const auto expected = std::lround(255 * std::min(albedo.x * response, 1.0));
      if (std::abs(int(frame.color.pixels[pixel]) - expected) > 1 ||
          frame.color.pixels[pixel + 1] != 0 || frame.color.pixels[pixel + 2] != 0 ||
          frame.color.pixels[pixel + 3] != unlit.color.pixels[pixel + 3]) {
        throw std::runtime_error("spot-light response disagrees with the angular falloff oracle");
      }
    }
    return frame.color.pixels;
  };
  (void)check(0);
  spot.spot_cone.softness = 0.5F;
  world.UpdateLight(handle, spot, ChangeAspect::LightParameters);
  const auto soft = check(0.5);

  LightDescriptor dark;
  dark.intensity = 0.0F;
  std::array<LightHandle, 4> fills;
  for (auto& fill : fills)
    fill = world.CreateLight(dark);
  world.Remove(handle);
  handle = world.CreateLight(spot);
  if (handle.value() <= std::ranges::max(fills, {}, &LightHandle::value).value() ||
      check(0.5) != soft) {
    throw std::runtime_error("spot light changed in the fifth direct-light slot");
  }
  spot.transform.values[0] = spot.transform.values[10] = -1.0F;
  world.UpdateLight(handle, spot, ChangeAspect::Transform);
  if (render().color.pixels != unlit.color.pixels)
    throw std::runtime_error("a spot light facing away still contributed energy");
  world.Remove(handle);
  for (const auto fill : fills)
    world.Remove(fill);
  if (render().color.pixels != unlit.color.pixels)
    throw std::runtime_error("removing direct lights did not restore the unlit image");
}

// Measure the 64x64 +Z patch against a dense midpoint integral over the emitter.
template <typename Render>
void VerifyForwardAreaLights(RenderWorld& world, Render render, float red_albedo, LightType type) {
  const auto unlit = render();
  const bool disk = type == LightType::Disk;
  LightDescriptor light;
  light.type = type;
  light.color = {1, 0, 0};
  light.transform.values[14] = 1.5F;
  light.rect_shape = {1.0F, 0.5F};
  if (disk)
    light.transform.values[5] = 0.5F;
  auto handle = world.CreateLight(light);
  const auto check = [&](double width, double height, bool normalize) {
    const auto frame = render();
    const auto& counters = ForwardCounters(frame);
    if (counters.upload_bytes != counters.gpu_scene_upload_bytes ||
        counters.pipeline_creation_count != 0 ||
        frame.depth.pixels != unlit.depth.pixels ||
        frame.prim_id.pixels != unlit.prim_id.pixels ||
        frame.instance_id.pixels != unlit.instance_id.pixels) {
      throw std::runtime_error("area light edits changed resources, depth or IDs");
    }
    constexpr int subdivisions = 128;
    for (const auto x : {16, 24, 32, 47}) {
      const auto world_x = (2.0 * x + 1) / 64 - 1;
      double integral = 0.0;
      for (int i = 0; i < subdivisions; ++i) {
        const double u = (i + 0.5) / subdivisions;
        for (int j = 0; j < subdivisions; ++j) {
          const double v = (j + 0.5) / subdivisions;
          const double theta = 2.0 * std::numbers::pi * v;
          const double sample_x = disk ? 0.5 * std::sqrt(u) * std::cos(theta) : u - 0.5;
          const double sample_y = disk ? 0.5 * std::sqrt(u) * std::sin(theta) : v - 0.5;
          const double dx = width * sample_x - world_x;
          const double dy = height * sample_y - 1.0 / 64;
          const double distance_squared = 1.0 + dx * dx + dy * dy;
          // One emitter cosine, one receiver cosine, and inverse square.
          integral += 1.0 / (distance_squared * distance_squared);
        }
      }
      const double area = width * height * (disk ? std::numbers::pi / 4.0 : 1.0);
      const double response = integral / (subdivisions * subdivisions) *
          (normalize ? 1.0 : area);
      const auto expected = std::lround(255 * red_albedo * response);
      const auto pixel = 32 * frame.color.row_pitch_bytes + x * 4;
      if (std::abs(int(frame.color.pixels[pixel]) - expected) > 1 ||
          frame.color.pixels[pixel + 1] != 0 || frame.color.pixels[pixel + 2] != 0) {
        throw std::runtime_error("area light disagrees with the diffuse integral");
      }
    }
    return frame.color.pixels;
  };
  const auto original = check(1, 0.5, false);
  light.transform.values[0] = 1.5F;
  world.UpdateLight(handle, light, ChangeAspect::Transform);
  const auto larger = check(1.5, 0.5, false);
  light.rect_shape.normalize = true;
  light.disk_shape.normalize = true;
  world.UpdateLight(handle, light, ChangeAspect::LightParameters);
  const auto normalized = check(1.5, 0.5, true);
  if (original == larger || larger == normalized)
    throw std::runtime_error("emitter area or normalization did not change the image");

  LightDescriptor dark;
  dark.intensity = 0;
  auto fill = world.CreateLight(dark);
  // Other fixtures can recycle either slot, so place the emitter at the
  // larger stable handle even when index and generation order differ.
  if (handle.value() < fill.value()) {
    world.UpdateLight(handle, dark, ChangeAspect::Transform | ChangeAspect::LightParameters);
    world.UpdateLight(fill, light, ChangeAspect::Transform | ChangeAspect::LightParameters);
    std::swap(handle, fill);
  }
  if (check(1.5, 0.5, true) != normalized)
    throw std::runtime_error("area light changed in the second direct-light slot");
  light.transform.values[0] = -1.5F;
  light.transform.values[10] = -1.0F;
  world.UpdateLight(handle, light, ChangeAspect::Transform);
  if (render().color.pixels != unlit.color.pixels)
    throw std::runtime_error("an area light facing away still contributed energy");
  world.Remove(handle);
  world.Remove(fill);
}

template <typename Render>
void VerifyForwardAreaSpecular(RenderWorld& world, Render render, LightType type) {
  const auto unlit = render();
  LightDescriptor light;
  light.type = type;
  light.color = {1, 0, 0};
  light.transform.values[14] = 1.5F;
  light.rect_shape = {1, 1, true, 0, 1};
  light.disk_shape = {0.5F, true, 0, 1};
  const auto handle = world.CreateLight(light);
  const auto reflection = render();
  const auto center = 32 * reflection.color.row_pitch_bytes + 32 * 4;
  if (reflection.color.pixels[center] <= unlit.color.pixels[center] + 4 ||
      reflection.color.pixels[center + 1] != unlit.color.pixels[center + 1] ||
      reflection.color.pixels[center + 2] != unlit.color.pixels[center + 2]) {
    throw std::runtime_error("area light did not contribute isolated GGX reflection");
  }
  light.rect_shape.specular = 0;
  light.disk_shape.specular = 0;
  world.UpdateLight(handle, light, ChangeAspect::LightParameters);
  if (render().color.pixels != unlit.color.pixels)
    throw std::runtime_error("zero area light diffuse and specular still contributed energy");
  world.Remove(handle);
}

// Shared native image gate, with an independent double-precision oracle.
// Caller supplies a lit +Z patch, no authored light, and a warmed backend.
template <typename Render>
void VerifyForwardOutputTransforms(Render render, Vec4 albedo) {
  using namespace merlin::render;
  const auto require = [](bool condition, const char* message) {
    if (!condition)
      throw std::runtime_error(message);
  };
  const auto same = [](const auto& a, const auto& b) {
    return a.color.pixels == b.color.pixels && a.depth.pixels == b.depth.pixels &&
           a.prim_id.pixels == b.prim_id.pixels &&
           a.instance_id.pixels == b.instance_id.pixels;
  };
  const auto stable = [&](const auto& frame) {
    const auto& counters = ForwardCounters(frame);
    require(counters.upload_bytes == 0 && counters.pipeline_creation_count == 0 &&
                counters.allocation_count == 0,
        "output edit recreated GPU resources");
  };
  // Warm all frame contexts, including lazily allocated IDs/depth/readbacks.
  for (int i = 0; i < 6; ++i)
    (void)render(OutputTransformSettings{});
  const auto baseline = render(OutputTransformSettings{});
  const std::array<double, 3> environment{
      0.947761416 * 0.2820947918 + 0.325469345 * 0.4886025119 -
          0.0461782999 * 0.6307831306,
      1.00647175 * 0.2820947918 + 0.341748059 * 0.4886025119 -
          0.0449634455 * 0.6307831306,
      1.12809479 * 0.2820947918 + 0.369059116 * 0.4886025119 -
          0.0430846624 * 0.6307831306};
  const std::array<double, 3> base{albedo.x, albedo.y, albedo.z};
  for (const auto mode : {ToneMapping::None, ToneMapping::Reinhard}) {
    for (const auto ev : {-32.0F, -2.0F, 0.0F, 1.0F, 4.0F, 32.0F}) {
      const OutputTransformSettings settings{ev, mode};
      const auto frame = render(settings);
      stable(frame);
      require(frame.depth.pixels == baseline.depth.pixels &&
                  frame.prim_id.pixels == baseline.prim_id.pixels &&
                  frame.instance_id.pixels == baseline.instance_id.pixels,
          "output transform changed depth or identity");
      const auto pixel = (frame.color.product.height / 2) * frame.color.row_pitch_bytes +
                         (frame.color.product.width / 2) * 4;
      for (std::size_t channel = 0; channel < 3; ++channel) {
        const double exposed = base[channel] * (0.15 * environment[channel] + 0.85) *
                               std::exp2(static_cast<double>(ev));
        const double transformed = mode == ToneMapping::None ? exposed : exposed / (1 + exposed);
        const auto expected = std::lround(255 * std::clamp(transformed, 0.0, 1.0));
        require(std::abs(static_cast<long>(frame.color.pixels[pixel + channel]) - expected) <= 1,
            "Forward output differs from exposure/tone-mapping oracle");
      }
      require(frame.color.pixels[pixel + 3] == baseline.color.pixels[pixel + 3],
          "output transform changed alpha");
      const auto repeated = render(settings);
      stable(repeated);
      require(same(frame, repeated), "output transform repeated frame differs");
    }
  }
  require(same(baseline, render(OutputTransformSettings{})),
      "restoring output settings did not restore the exact image");
}

// Render with explicit lighting and no lights, so the expected RGB depends
// only on emissive radiance and the output transform.
template <typename Render, typename SetEmission>
void VerifyForwardEmission(Render render, SetEmission set_emission) {
  using namespace merlin::render;
  const auto baseline = render(OutputTransformSettings{});
  set_emission(Vec3{0.125F, 0.5F, 2.0F});
  for (const auto mode : {ToneMapping::None, ToneMapping::Reinhard}) {
    const auto frame = render(OutputTransformSettings{1.0F, mode});
    const auto& counters = ForwardCounters(frame);
    if (counters.upload_bytes != counters.gpu_scene_upload_bytes ||
        counters.pipeline_creation_count != 0)
      throw std::runtime_error("emission edit uploaded non-table resources or created a pipeline");
    const auto pixel = (frame.color.product.height / 2) * frame.color.row_pitch_bytes +
                       (frame.color.product.width / 2) * 4;
    const std::array<double, 3> exposed{0.25, 1.0, 4.0};
    for (std::size_t channel = 0; channel < exposed.size(); ++channel) {
      const auto mapped = mode == ToneMapping::None
          ? exposed[channel]
          : exposed[channel] / (1.0 + exposed[channel]);
      const auto expected = std::lround(255 * std::min(mapped, 1.0));
      if (baseline.color.pixels[pixel + channel] != 0 ||
          std::abs(static_cast<long>(frame.color.pixels[pixel + channel]) - expected) > 1) {
        throw std::runtime_error("Forward emission differs from the scene-linear oracle");
      }
    }
    if (frame.color.pixels[pixel + 3] != baseline.color.pixels[pixel + 3] ||
        frame.depth.pixels != baseline.depth.pixels ||
        frame.prim_id.pixels != baseline.prim_id.pixels ||
        frame.instance_id.pixels != baseline.instance_id.pixels) {
      throw std::runtime_error("Forward emission changed alpha, depth or identity");
    }
  }
  set_emission(Vec3{});
  if (render(OutputTransformSettings{}).color.pixels != baseline.color.pixels)
    throw std::runtime_error("clearing Forward emission did not restore the image");
}

inline TextureDescriptor ForwardEmissiveTexture() {
  TextureDescriptor texture;
  texture.format = TextureFormat::Rgba8Srgb;
  texture.width = 2;
  texture.height = 1;
  texture.pixels = {255, 0, 0, 0, 0, 128, 255, 127};
  return texture;
}

template <typename Render, typename SetEmissiveTexture>
void VerifyForwardEmissiveTexture(Render render, SetEmissiveTexture set_texture) {
  using namespace merlin::render;
  const OutputTransformSettings settings{0.0F, ToneMapping::None};
  const auto baseline = render(settings);
  for (const auto intensity : {0.5F, 0.25F}) {
    set_texture(true, intensity);
    const auto frame = render(settings);
    const auto& counters = ForwardCounters(frame);
    if (intensity == 0.25F &&
        (counters.upload_bytes != counters.gpu_scene_upload_bytes ||
            counters.pipeline_creation_count != 0)) {
      throw std::runtime_error("emissive intensity edit rebuilt GPU resources");
    }
    constexpr double encoded_green = 128.0 / 255.0;
    const double green = std::pow((encoded_green + 0.055) / 1.055, 2.4);
    const std::array expected{std::array{1.0, 0.0, 0.0}, std::array{0.0, green, 1.0}};
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto pixel = (frame.color.product.height / 2) * frame.color.row_pitch_bytes +
                         frame.color.product.width * (3 + 2 * i) / 8 * 4;
      for (std::size_t channel = 0; channel < 3; ++channel) {
        const auto value = std::lround(255 * intensity * expected[i][channel]);
        if (std::abs(static_cast<long>(frame.color.pixels[pixel + channel]) - value) > 1)
          throw std::runtime_error("Forward emissive image differs from the UV0/sRGB oracle");
      }
      if (frame.color.pixels[pixel + 3] != baseline.color.pixels[pixel + 3])
        throw std::runtime_error("Forward emissive image changed alpha");
    }
    if (frame.depth.pixels != baseline.depth.pixels ||
        frame.prim_id.pixels != baseline.prim_id.pixels ||
        frame.instance_id.pixels != baseline.instance_id.pixels) {
      throw std::runtime_error("Forward emissive image changed depth or identity");
    }
  }
  set_texture(false, 0.0F);
  if (render(settings).color.pixels != baseline.color.pixels)
    throw std::runtime_error("disconnecting the emissive image did not restore the image");
}

inline TextureDescriptor ForwardOpacityTexture() {
  TextureDescriptor texture;
  texture.format = TextureFormat::Rgba8Srgb;
  texture.width = 2;
  texture.height = 1;
  // Red disappears, green remains at the default cutoff. File alpha is ignored.
  texture.pixels = {255, 0, 0, 255, 0, 250, 0, 0};
  return texture;
}

template <typename Render, typename SetOpacityTexture>
void VerifyForwardOpacityTexture(Render render, SetOpacityTexture set_texture) {
  using namespace merlin::render;
  const OutputTransformSettings settings{0.0F, ToneMapping::None};
  const auto baseline = render(settings);
  const auto width = baseline.color.product.width;
  const auto row = baseline.color.product.height / 2;
  const auto empty = row * width;
  const auto rejected = row * width + width * 3 / 8;
  const auto visible = row * width + width * 5 / 8;
  const auto alpha = row * baseline.color.row_pitch_bytes + (visible % width) * 4 + 3;
  set_texture(true, 0.5F);
  const auto masked = render(settings);
  // 0.69 lies between the raw and decoded green luminance for this texel.
  set_texture(true, baseline.color.pixels[alpha] / 255.0F * 0.69F);
  const auto higher_cutoff = render(settings);
  const auto& counters = ForwardCounters(higher_cutoff);
  if (counters.upload_bytes != counters.gpu_scene_upload_bytes ||
      counters.pipeline_creation_count != 0) {
    throw std::runtime_error("opacity cutoff edit rebuilt GPU resources");
  }

  const auto matches = [width](const auto& frame, auto pixel,
                           const auto& reference, auto reference_pixel, std::size_t channels) {
    const auto color = frame.color.pixels.begin() +
        (pixel / width) * frame.color.row_pitch_bytes + (pixel % width) * 4;
    const auto reference_color = reference.color.pixels.begin() +
        (reference_pixel / width) * reference.color.row_pitch_bytes +
        (reference_pixel % width) * 4;
    return std::equal(color, color + channels, reference_color) &&
           frame.depth.pixels[pixel] == reference.depth.pixels[reference_pixel] &&
           frame.prim_id.pixels[pixel] == reference.prim_id.pixels[reference_pixel] &&
           frame.instance_id.pixels[pixel] == reference.instance_id.pixels[reference_pixel];
  };
  if (baseline.depth.pixels[rejected] >= baseline.depth.pixels[empty] ||
      baseline.depth.pixels[visible] >= baseline.depth.pixels[empty] ||
      !matches(masked, rejected, baseline, empty, 4) ||
      !matches(masked, visible, baseline, visible, 3) ||
      masked.color.pixels[alpha] != 255) {
    throw std::runtime_error("Forward opacity mask disagrees across color, depth or IDs");
  }
  if (!matches(higher_cutoff, visible, baseline, empty, 4))
    throw std::runtime_error("Forward opacity mask did not use linear RGB luminance");

  set_texture(false, 0.5F);
  const auto restored = render(settings);
  if (restored.color.pixels != baseline.color.pixels || restored.depth.pixels != baseline.depth.pixels ||
      restored.prim_id.pixels != baseline.prim_id.pixels ||
      restored.instance_id.pixels != baseline.instance_id.pixels) {
    throw std::runtime_error("disconnecting the opacity image did not restore coverage");
  }
}

} // namespace merlin::tests
