#include <merlin/core/render_world.hpp>
#include <merlin/extraction/scene_extractor.hpp>
#include <merlin/materialx/compiler.hpp>
#include <merlin/metal/backend.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace {

using namespace merlin;

void Require(bool condition, std::string_view message) {
  if (!condition) {
    throw std::runtime_error(std::string(message));
  }
}

bool SameImage(const render::RenderResult& actual, const render::RenderResult& expected,
    int tolerance = 2) {
  return actual.depth.pixels == expected.depth.pixels &&
         actual.prim_id.pixels == expected.prim_id.pixels &&
         actual.instance_id.pixels == expected.instance_id.pixels &&
         std::ranges::equal(actual.color.pixels, expected.color.pixels,
             [tolerance](int a, int b) { return std::abs(a - b) <= tolerance; });
}

void RequireGenerated(const render::RenderResult& result, bool warm) {
  Require(result.telemetry.generated_material_draw_count == 1 &&
          result.telemetry.generated_material_fallback_count == 0 &&
          result.material_diagnostics.empty(), "expected one generated Metal draw");
  Require(warm ? result.telemetry.pipeline_creation_count == 0 &&
                    result.telemetry.shader_module_cache_misses == 0
               : result.telemetry.pipeline_creation_count == 1 &&
                    result.telemetry.shader_module_cache_misses == 1,
      "unexpected generated Metal pipeline or library cache activity");
}

MeshDescriptor Quad() {
  MeshDescriptor mesh;
  mesh.positions = {{-0.7F, -0.7F, 0.5F}, {0.7F, -0.7F, 0.5F},
      {0.7F, 0.7F, 0.5F}, {-0.7F, 0.7F, 0.5F}};
  mesh.normals.assign(4, {0, 0, 1});
  mesh.texcoords = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  mesh.indices = {0, 1, 2, 0, 2, 3};
  return mesh;
}

struct Scene {
  RenderWorld world;
  extraction::SceneExtractor extractor;
  render::RenderRequest request;

  explicit Scene(const CameraDescriptor& camera = {}) {
    extractor.SetActiveCamera(world.CreateCamera(camera));
    request.width = request.height = 64;
    request.products = {{Aov::Color, true}, {Aov::Depth, true},
        {Aov::PrimId, true}, {Aov::InstanceId, true}};
  }

  render::RenderResult Draw(render::Backend& backend) {
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    return backend.Resolve(backend.Submit(request));
  }
};

TextureDescriptor Texel(TextureFormat format, std::array<std::uint8_t, 4> pixel) {
  TextureDescriptor texture;
  texture.width = texture.height = 1;
  texture.format = format;
  texture.pixels.assign(pixel.begin(), pixel.end());
  return texture;
}

enum class Surface { Standard, Gltf, OpenPbr, NormalMap, Calibration, Wood };

struct Fixture {
  Surface surface;
  std::string_view name;
  materialx::MaterialFunctionModule module;
};

void MeasureWarmFrames(Scene& scene, render::Backend& backend,
    std::string_view fixture, const render::RenderResult& first) {
  std::array<std::uint64_t, 9> warm_backend{};
  std::array<std::uint64_t, 9> warm_gpu{};
  for (std::size_t frame = 0; frame < warm_backend.size(); ++frame) {
    const auto warm = scene.Draw(backend);
    RequireGenerated(warm, true);
    Require(SameImage(warm, first, 0), "warm Metal frame changed output");
    warm_backend[frame] = warm.timings.backend_total_ns;
    warm_gpu[frame] = warm.timings.gpu_execution_ns;
  }
  std::ranges::sort(warm_backend);
  std::ranges::sort(warm_gpu);
  std::cout << fixture << " (64x64, color/depth/ID readback) first_backend_ns="
            << first.timings.backend_total_ns << " warm_median_backend_ns="
            << warm_backend[warm_backend.size() / 2] << " first_gpu_ns="
            << first.timings.gpu_execution_ns << " warm_median_gpu_ns="
            << warm_gpu[warm_gpu.size() / 2] << '\n';
}

metal::GeneratedMaterialArtifact ReadArtifact(const Fixture& fixture,
    const std::filesystem::path& directory) {
  const auto stem = directory / ("materialx-" + std::string(fixture.name));
  metal::GeneratedMaterialArtifact artifact;
  artifact.module_key = fixture.module.module_key;
  artifact.forward_library = directory / ("materialx-forward-" + std::string(fixture.name) + ".metallib");
  artifact.opaque_capture_library = directory / ("materialx-opaque-" + std::string(fixture.name) + ".metallib");
  std::ifstream input(stem.string() + ".bindings");
  std::size_t parameter_count{}, resource_count{};
  Require(static_cast<bool>(input >> artifact.parameter_buffer_size >> parameter_count >> resource_count),
      "could not read reflected Metal material layout");
  for (std::size_t index = 0; index < parameter_count; ++index) {
    metal::GeneratedMaterialParameterBinding binding;
    std::string name;
    Require(static_cast<bool>(input >> name >> binding.offset), "missing Metal parameter offset");
    const auto& entries = fixture.module.logical_module.parameters.entries;
    const auto layout = std::ranges::find(entries, name, &MaterialParameterLayoutEntry::name);
    Require(layout != entries.end() && layout->array_size == 1, "unexpected Metal parameter");
    binding.layout = *layout;
    artifact.parameters.push_back(std::move(binding));
  }
  for (std::size_t index = 0; index < resource_count; ++index) {
    metal::GeneratedMaterialResourceBinding binding;
    std::string name;
    Require(static_cast<bool>(input >> name >> binding.texture_index >> binding.sampler_index),
        "missing Metal texture or sampler index");
    const auto& entries = fixture.module.logical_module.resources.entries;
    const auto layout = std::ranges::find(entries, name, &MaterialResourceLayoutEntry::name);
    Require(layout != entries.end(), "unexpected Metal resource");
    binding.layout = *layout;
    artifact.resources.push_back(std::move(binding));
  }
  return artifact;
}

void VerifyTexturePlacement(render::Backend& backend, const Fixture& fixture) {
  Scene scene;
  const bool calibration = fixture.surface == Surface::Calibration;
  auto mesh = Quad();
  mesh.texcoords.assign(mesh.positions.size(), {0.1F, 0.2F});
  TextureDescriptor albedo;
  albedo.width = albedo.height = 2;
  albedo.format = TextureFormat::Rgba8Srgb;
  albedo.pixels = {192, 64, 32, 255, 64, 192, 32, 255,
                  32, 64, 192, 255, 192, 192, 64, 255};
  const auto albedo_handle = scene.world.CreateTexture(albedo);
  SamplerDescriptor sampler;
  sampler.min_filter = sampler.mag_filter = FilterMode::Nearest;
  const auto repeat = scene.world.CreateSampler(sampler);
  sampler.address_u = sampler.address_v = AddressMode::ClampToEdge;
  const auto clamp = scene.world.CreateSampler(sampler);

  MaterialDescriptor reference;
  reference.features = MaterialFeature::DirectionalLight | MaterialFeature::ForwardSpecular;
  auto generated = reference;
  generated.parameters.base_color = {1, 0, 1, 1};
  generated.module = fixture.module.logical_module;
  generated.generated_parameters = fixture.module.parameter_defaults;
  generated.generated_resources = {fixture.module.resource_key,
      {{"albedo_file", MaterialValueType::CombinedTextureSampler,
          {{albedo_handle, calibration ? clamp : repeat}}}}};
  if (!calibration) {
    auto roughness = albedo;
    roughness.format = TextureFormat::Rgba8Unorm;
    roughness.pixels = {64, 0, 0, 255, 96, 0, 0, 255,
                       192, 0, 0, 255, 224, 0, 0, 255};
    generated.generated_resources.entries.push_back({"roughness_file",
        MaterialValueType::CombinedTextureSampler, {{scene.world.CreateTexture(roughness), repeat}}});
  }
  InstanceDescriptor instance;
  instance.mesh = scene.world.CreateMesh(mesh);
  instance.material = scene.world.CreateMaterial(generated);
  scene.world.CreateInstance(instance);
  LightDescriptor light;
  light.intensity = 0.6F;
  scene.world.CreateLight(light);

  const auto compare = [&](const render::RenderResult& actual, std::size_t texel) {
    const auto channel = [&](std::size_t index) {
      const auto srgb = albedo.pixels.at(4 * texel + index) / 255.0F;
      return std::pow((srgb + 0.055F) / 1.055F, 2.4F);
    };
    reference.parameters.base_color = {channel(0), channel(1), channel(2), 1};
    reference.parameters.roughness = calibration ? 0.7F : (texel == 0 ? 64.0F : 192.0F) / 255;
    scene.world.UpdateMaterial(instance.material, reference);
    const auto expected = scene.Draw(backend);
    Require(expected.depth.pixels.at(32 * 64 + 32) < 1.0F, "placement probe is outside the view");
    Require(SameImage(actual, expected), "generated placement differs from the expected color and roughness");
    scene.world.UpdateMaterial(instance.material, generated);
  };

  const auto initial = generated;
  const auto first = scene.Draw(backend);
  RequireGenerated(first, false);
  // Calibration maps the UV to about (0.255, -0.439). Wood maps it to (0.4, 0.8).
  compare(first, calibration ? 0 : 2);
  MeasureWarmFrames(scene, backend, fixture.name, first);
  if (calibration) {
    generated.generated_resources.entries.front().values.front().sampler = repeat;
    generated.generated_resources.key = "repeat-calibration";
    scene.world.UpdateMaterial(instance.material, generated, ChangeAspect::MaterialResources);
  } else {
    // Each material instance repeats on UV multiples of 1/4.
    mesh.texcoords.assign(mesh.positions.size(), {0.35F, 0.45F});
    scene.world.UpdateMesh(instance.mesh, mesh);
    const auto repeated = scene.Draw(backend);
    RequireGenerated(repeated, true);
    Require(SameImage(repeated, first, 0), "tiled Wood did not repeat every quarter UV");
    mesh.texcoords.assign(mesh.positions.size(), {0.1F, 0.2F});
    scene.world.UpdateMesh(instance.mesh, mesh);
    for (auto& entry : generated.generated_parameters.entries) {
      if (entry.name == "albedo_uvtiling" || entry.name == "roughness_uvtiling") {
        entry.values.front() = Vec2{2, 2};
      }
    }
    generated.generated_parameters.key = "wood-two-tiles";
    scene.world.UpdateMaterial(instance.material, generated, ChangeAspect::MaterialParameters);
  }
  const auto edited = scene.Draw(backend);
  RequireGenerated(edited, true);
  Require(edited.color.pixels != first.color.pixels, "placement edit did not change the image");
  compare(edited, calibration ? 2 : 0);
  scene.world.UpdateMaterial(instance.material, initial);
  const auto restored = scene.Draw(backend);
  RequireGenerated(restored, true);
  Require(SameImage(restored, first, 0), "restoring placement did not recover the original image");
}

void VerifySurface(render::Backend& backend, const Fixture& fixture) {
  Scene scene;
  const bool standard = fixture.surface == Surface::Standard;
  const bool gltf = fixture.surface == Surface::Gltf;
  const bool normal_map = fixture.surface == Surface::NormalMap;
  const auto texel = normal_map ? Texel(TextureFormat::Rgba8Unorm, {200, 112, 224, 255})
                                : Texel(TextureFormat::Rgba8Srgb, {128, 64, 192, 255});
  const auto texture = scene.world.CreateTexture(texel);
  const auto sampler = scene.world.CreateSampler({});
  const auto decode_srgb = [](float channel) {
    return std::pow((channel / 255.0F + 0.055F) / 1.055F, 2.4F);
  };
  const Vec4 tint = fixture.surface == Surface::OpenPbr ? Vec4{1, 1, 1, 1}
                                                       : Vec4{0.8F, 0.6F, 0.4F, 1};
  const float weight = standard ? 0.9F : fixture.surface == Surface::OpenPbr ? 0.8F : 1.0F;
  MaterialDescriptor reference;
  reference.features = MaterialFeature::DirectionalLight | MaterialFeature::ForwardSpecular;
  reference.parameters.base_color = normal_map ? tint : Vec4{
      weight * tint.x * decode_srgb(128), weight * tint.y * decode_srgb(64),
      weight * tint.z * decode_srgb(192), 1.0F};
  reference.parameters.metallic = standard ? 0.35F : gltf ? 192.0F / 255 : 0.6F;
  reference.parameters.roughness = gltf ? 96.0F / 255 : 0.4F;
  if (normal_map) {
    reference.parameters.metallic = 0.0F;
    reference.features |= MaterialFeature::NormalTexture;
    reference.normal_texture = TextureBinding{texture, sampler, 0};
  }
  auto generated = reference;
  generated.features = MaterialFeature::DirectionalLight | MaterialFeature::ForwardSpecular;
  generated.normal_texture.reset();
  generated.parameters.base_color = {1, 0, 1, 1};
  generated.module = fixture.module.logical_module;
  generated.generated_parameters = fixture.module.parameter_defaults;
  generated.generated_resources = {fixture.module.resource_key,
      {{normal_map ? "normal_texture_file" : "albedo_file",
          MaterialValueType::CombinedTextureSampler, {{texture, sampler}}}}};
  auto packed = Texel(TextureFormat::Rgba8Unorm, {255, 96, 192, 255});
  TextureHandle packed_handle;
  if (gltf) {
    packed_handle = scene.world.CreateTexture(packed);
    generated.generated_resources.entries.push_back({"metallic_roughness_file",
        MaterialValueType::CombinedTextureSampler, {{packed_handle, sampler}}});
  }

  auto mesh = Quad();
  InstanceDescriptor instance;
  instance.mesh = scene.world.CreateMesh(mesh);
  instance.material = scene.world.CreateMaterial(generated);
  const auto instance_handle = scene.world.CreateInstance(instance);
  LightDescriptor light;
  light.intensity = 0.6F;
  scene.world.CreateLight(light);
  if (normal_map) {
    scene.request.debug_view = render::DebugView::Normal;
  }
  const auto compare = [&](const render::RenderResult& actual) {
    scene.world.UpdateMaterial(instance.material, reference);
    const auto expected = scene.Draw(backend);
    constexpr std::size_t center = 32 * 64 + 32;
    Require(expected.depth.pixels.at(center) < 1.0F, "handwritten fixture does not cover the center");
    if (!SameImage(actual, expected)) {
      std::cerr << fixture.name << " generated/handwritten center RGB:";
      for (std::size_t channel = 0; channel < 3; ++channel) {
        const auto index = center * 4 + channel;
        std::cerr << ' ' << unsigned(actual.color.pixels.at(index))
                  << '/' << unsigned(expected.color.pixels.at(index));
      }
      std::cerr << '\n';
      throw std::runtime_error(std::string(fixture.name) + " differs from handwritten Forward");
    }
    scene.world.UpdateMaterial(instance.material, generated);
  };

  const auto first = scene.Draw(backend);
  RequireGenerated(first, false);
  compare(first);
  MeasureWarmFrames(scene, backend, fixture.name, first);

  const auto initial_generated = generated;
  const auto initial_reference = reference;
  const auto initial_packed = packed;
  if (gltf) {
    packed.pixels = {255, 200, 0, 255};
    scene.world.UpdateTexture(packed_handle, packed);
    reference.parameters.metallic = 0.0F;
    reference.parameters.roughness = 200.0F / 255;
  } else {
    const auto parameter = normal_map ? "mapped_normal_scale" : standard ? "base" : "base_weight";
    const auto edit = std::ranges::find(generated.generated_parameters.entries,
        parameter, &MaterialParameterValueEntry::name);
    Require(edit != generated.generated_parameters.entries.end(), "fixture parameter is missing");
    edit->values.at(0) = normal_map ? MaterialValue(Vec2{0.5F, 0.5F}) : MaterialValue(weight * 0.5F);
    generated.generated_parameters.key = "edited-parameters";
    scene.world.UpdateMaterial(instance.material, generated, ChangeAspect::MaterialParameters);
    reference.parameters.normal_scale = 0.5F;
    if (!normal_map) {
      reference.parameters.base_color.x *= 0.5F;
      reference.parameters.base_color.y *= 0.5F;
      reference.parameters.base_color.z *= 0.5F;
    }
  }
  const auto changed = scene.Draw(backend);
  RequireGenerated(changed, true);
  Require(changed.color.pixels != first.color.pixels, "material edit did not change the image");
  compare(changed);
  if (gltf) {
    scene.world.UpdateTexture(packed_handle, initial_packed);
  }
  generated = initial_generated;
  reference = initial_reference;
  scene.world.UpdateMaterial(instance.material, generated);
  Require(SameImage(scene.Draw(backend), first, 0), "restored material changed output");

  if (standard) {
    scene.world.Remove(texture);
    const auto fallback = scene.Draw(backend);
    Require(fallback.telemetry.generated_material_draw_count == 0 &&
            fallback.telemetry.generated_material_fallback_count == 1 &&
            fallback.material_diagnostics.size() == 1 &&
            fallback.material_diagnostics.front().category == MaterialDiagnosticCategory::MissingTexture,
        "Metal did not diagnose a missing generated texture");
    generated.generated_resources.entries.front().values.front().texture = scene.world.CreateTexture(texel);
    generated.generated_resources.key = "restored-albedo";
    scene.world.UpdateMaterial(instance.material, generated, ChangeAspect::MaterialResources);
    const auto restored = scene.Draw(backend);
    RequireGenerated(restored, true);
    Require(SameImage(restored, first, 0), "rebinding the missing Metal texture changed output");
  }

  if (normal_map) {
    scene.request.debug_view = render::DebugView::None;
    compare(scene.Draw(backend));
    mesh.texcoords.clear();
    scene.world.UpdateMesh(instance.mesh, mesh);
    const auto fallback = scene.Draw(backend);
    Require(fallback.telemetry.generated_material_draw_count == 0 &&
            fallback.telemetry.generated_material_fallback_count == 1 &&
            fallback.material_diagnostics.size() == 1 &&
            fallback.material_diagnostics.front().context.input_name == "texcoord_0",
        "Metal did not diagnose missing UV0");
    auto handwritten_fallback = generated;
    handwritten_fallback.module.reset();
    handwritten_fallback.generated_parameters = {};
    handwritten_fallback.generated_resources = {};
    scene.world.UpdateMaterial(instance.material, handwritten_fallback);
    Require(SameImage(fallback, scene.Draw(backend), 0), "Metal UV0 fallback changed handwritten output");
    scene.world.UpdateMesh(instance.mesh, Quad());
    scene.world.UpdateMaterial(instance.material, generated);
    scene.request.debug_view = render::DebugView::Normal;
    const auto restored = scene.Draw(backend);
    RequireGenerated(restored, true);
    Require(SameImage(restored, first, 0), "Metal normal map failed to recover after UV0 restoration");

    auto authored = Quad();
    authored.tangents.assign(4, {0, 1, 0, -1});
    auto folded = Quad();
    folded.texcoords[3] = {2, 1};
    auto degenerate = Quad();
    degenerate.texcoords.assign(4, {0.25F, 0.25F});
    for (const auto& variant : {authored, folded, degenerate}) {
      scene.world.UpdateMesh(instance.mesh, variant);
      const auto result = scene.Draw(backend);
      RequireGenerated(result, true);
      Require(result.color.pixels != first.color.pixels, "tangent fixture did not change the normal view");
      compare(result);
    }
    scene.world.UpdateMesh(instance.mesh, Quad());
    instance.transform.values[0] = -1.0F;
    scene.world.UpdateInstance(instance_handle, instance);
    const auto mirrored = scene.Draw(backend);
    RequireGenerated(mirrored, true);
    Require(mirrored.color.pixels != first.color.pixels, "mirrored tangent frame did not change the normal view");
    compare(mirrored);
  }
}

void VerifyRefraction(render::Backend& backend, const materialx::MaterialFunctionModule& module) {
  CameraDescriptor camera;
  camera.projection.values[10] = -1.0F;
  camera.projection.values[14] = 1.0F;
  Scene scene(camera);
  scene.request.forward_lighting.explicit_lights = true;
  scene.request.gpu_driven_gaussian.mode = render::GpuDrivenGaussianMode::Prefer;
  scene.request.output_transform = {-1.0F, render::ToneMapping::Reinhard};
  LightDescriptor light;
  light.intensity = 0.6F;
  scene.world.CreateLight(light);

  auto mesh = Quad();
  MaterialDescriptor backdrop;
  backdrop.features = MaterialFeature::DirectionalLight | MaterialFeature::ForwardSpecular;
  backdrop.parameters.base_color = {0.72F, 0.54F, 0.36F, 1.0F};
  backdrop.parameters.metallic = 0.35F;
  backdrop.parameters.roughness = 0.4F;
  backdrop.parameters.emissive_radiance = {0.4F, 0.05F, 0.0F};
  InstanceDescriptor rear;
  rear.mesh = scene.world.CreateMesh(mesh);
  rear.material = scene.world.CreateMaterial(backdrop);
  rear.transform.values[14] = -0.25F;
  scene.world.CreateInstance(rear);

  mesh.texcoords.clear();
  MaterialDescriptor glass;
  glass.features = MaterialFeature::DirectionalLight | MaterialFeature::ForwardSpecular;
  glass.parameters.transmission_weight = 1.0F;
  glass.parameters.transmission_color = {0.25F, 0.5F, 1.0F};
  InstanceDescriptor front;
  front.mesh = scene.world.CreateMesh(mesh);
  front.material = scene.world.CreateMaterial(glass);
  scene.world.CreateInstance(front);
  const auto expected = scene.Draw(backend);

  auto generated_backdrop = backdrop;
  generated_backdrop.parameters.base_color = {1.0F, 0.0F, 1.0F, 1.0F};
  generated_backdrop.module = module.logical_module;
  generated_backdrop.generated_parameters = module.parameter_defaults;
  const auto white = scene.world.CreateTexture(Texel(TextureFormat::Rgba8Unorm, {255, 255, 255, 255}));
  generated_backdrop.generated_resources = {module.resource_key,
      {{"albedo_file", MaterialValueType::CombinedTextureSampler, {{white, scene.world.CreateSampler({})}}}}};
  scene.world.UpdateMaterial(rear.material, generated_backdrop);
  const auto generated = scene.Draw(backend);
  Require(generated.telemetry.generated_material_draw_count == 1 &&
          generated.telemetry.generated_material_fallback_count == 0 &&
          generated.telemetry.pipeline_creation_count == 2 &&
          generated.telemetry.shader_module_cache_misses == 1 && generated.material_diagnostics.empty(),
      "Metal did not create the float Forward and opaque-capture pipelines");
  Require(SameImage(generated, expected), "generated Metal backdrop changed refraction output");

  auto generated_glass = glass;
  generated_glass.module = generated_backdrop.module;
  generated_glass.generated_parameters = generated_backdrop.generated_parameters;
  generated_glass.generated_resources = generated_backdrop.generated_resources;
  scene.world.UpdateMaterial(front.material, generated_glass);
  const auto fallback = scene.Draw(backend);
  Require(fallback.telemetry.generated_material_draw_count == 1 &&
          fallback.telemetry.generated_material_fallback_count == 1 &&
          fallback.material_diagnostics.size() == 1 &&
          fallback.material_diagnostics.front().context.input_name == "texcoord_0" &&
          SameImage(fallback, generated, 0), "Metal UV0 fallback changed refraction through the glass");
  scene.world.UpdateMaterial(front.material, glass);
  const auto restored = scene.Draw(backend);
  RequireGenerated(restored, true);
  Require(SameImage(restored, generated, 0), "restored glass changed Metal refraction output");
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 9) {
    std::cerr << "usage: generated_material_metal_test ARTIFACT_DIR DATA_ROOT "
                 "STANDARD GLTF OPENPBR NORMALMAP CALIBRATION WOOD\n";
    return 1;
  }
  const auto availability = metal::BackendFactory{}.availability();
  if (!availability.available) {
    std::cout << availability.detail << '\n';
    return 77;
  }
  std::cout << "Metal device: " << availability.detail << '\n';
  try {
    std::array fixtures{
        Fixture{Surface::Standard, "standard-surface", {}}, Fixture{Surface::Gltf, "gltf-pbr", {}},
        Fixture{Surface::OpenPbr, "open-pbr", {}}, Fixture{Surface::NormalMap, "standard-surface-normalmap", {}},
        Fixture{Surface::Calibration, "standard-surface-calibration", {}},
        Fixture{Surface::Wood, "standard-surface-wood", {}}};
    metal::BackendOptions options;
    for (std::size_t index = 0; index < fixtures.size(); ++index) {
      auto& fixture = fixtures[index];
      materialx::CompileOptions compile_options;
      if (fixture.surface == Surface::Standard) {
        compile_options.renderable_path = "NG_standard_surface/surface";
      }
      compile_options.source_document = std::string(fixture.name) + ".mtlx";
      compile_options.library_search_paths.emplace_back(argv[2]);
      std::ifstream file(argv[3 + index]);
      Require(static_cast<bool>(file), "could not open MaterialX fixture");
      const std::string document{std::istreambuf_iterator<char>(file), {}};
      const auto start = std::chrono::steady_clock::now();
      auto compiled = materialx::CompileMaterialFunction(document, compile_options);
      const auto elapsed = std::chrono::steady_clock::now() - start;
      std::cout << fixture.name << " materialx_generation_ns="
                << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count() << '\n';
      Require(compiled && compiled.diagnostics.empty(), "MaterialX fixture generation failed");
      fixture.module = std::move(*compiled.module);
      options.generated_material_artifacts.push_back(ReadArtifact(fixture, argv[1]));
    }
    auto backend = metal::BackendFactory(std::move(options)).Create(
        {render::BackendRequest::Metal, true});
    Require(backend->capabilities().generated_materials, "Metal did not advertise registered artifact support");
    for (const auto& fixture : fixtures) {
      if (fixture.surface == Surface::Calibration || fixture.surface == Surface::Wood) {
        VerifyTexturePlacement(*backend, fixture);
      } else {
        VerifySurface(*backend, fixture);
      }
    }
    VerifyRefraction(*backend, fixtures.front().module);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
