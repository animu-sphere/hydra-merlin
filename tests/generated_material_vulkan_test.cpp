// Executes a MaterialXGenSlang module through renderer-owned Vulkan Forward.
// Requires a Vulkan device and exits 77 when the backend is unavailable.

#include <merlin/core/render_world.hpp>
#include <merlin/extraction/scene_extractor.hpp>
#include <merlin/materialx/compiler.hpp>
#include <merlin/vulkan/renderer.hpp>
#include "forward_image_fixture.hpp"
#include "surface_geometry_fixture.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

std::string ReadFile(const char* path) {
  std::ifstream stream(path, std::ios::binary);
  assert(stream);
  return {std::istreambuf_iterator<char>(stream),
      std::istreambuf_iterator<char>()};
}

std::uint8_t CenterChannel(const merlin::vulkan::RenderResult& result,
    std::uint32_t channel) {
  const auto x = result.color.product.width / 2U;
  const auto y = result.color.product.height / 2U;
  const auto index = static_cast<std::size_t>(y) * result.color.row_pitch_bytes +
                     static_cast<std::size_t>(x) * 4U + channel;
  return result.color.pixels[index];
}

bool Near(std::uint8_t value, std::uint8_t expected,
    std::uint8_t tolerance = 2) {
  const auto difference =
      value > expected ? value - expected : expected - value;
  return difference <= tolerance;
}

void Require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

bool MatchingForwardImages(const merlin::vulkan::RenderResult& actual,
    const merlin::vulkan::RenderResult& expected, std::uint8_t color_tolerance = 2) {
  return actual.depth.pixels == expected.depth.pixels &&
         actual.prim_id.pixels == expected.prim_id.pixels &&
         actual.instance_id.pixels == expected.instance_id.pixels &&
         std::equal(actual.color.pixels.begin(), actual.color.pixels.end(),
             expected.color.pixels.begin(), expected.color.pixels.end(),
             [color_tolerance](auto channel, auto wanted) {
               return Near(channel, wanted, color_tolerance);
             });
}

bool ReusedGeneratedPipeline(const merlin::vulkan::RenderResult& result) {
  return result.counters.pipeline_creation_count == 0 &&
         result.counters.shader_module_cache_misses == 0 &&
         result.counters.generated_material_draw_count == 1 &&
         result.counters.generated_material_fallback_count == 0 &&
         result.material_diagnostics.empty();
}

void ReportForwardTimings(std::string_view fixture, merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::RenderResult& first, const auto& render) {
  Require(first.counters.pipeline_creation_count > 0 &&
              first.counters.shader_module_cache_misses > 0 &&
              first.counters.generated_material_draw_count == 1 &&
              first.material_diagnostics.empty(),
      "first measured frame did not load and create its generated pipeline");
  for (std::uint32_t frame = 0; frame < renderer.statistics().frame_context_count; ++frame) {
    (void)render();
  }
  std::array<std::uint64_t, 9> backend_times{};
  std::array<std::uint64_t, 9> gpu_times{};
  for (std::size_t index = 0; index < backend_times.size(); ++index) {
    const auto warmed = render();
    Require(ReusedGeneratedPipeline(warmed) && MatchingForwardImages(warmed, first, 0),
        "repeated frame changed its AOVs or missed the generated pipeline/module cache");
    backend_times[index] = warmed.cpu_timings.backend_total_ns;
    gpu_times[index] = warmed.cpu_timings.gpu_execution_ns;
  }
  std::ranges::sort(backend_times);
  std::ranges::sort(gpu_times);
  std::cout << fixture << " Forward (64x64, color/depth/ID readback): "
            << "first_backend_ns=" << first.cpu_timings.backend_total_ns
            << " warm_median_backend_ns=" << backend_times[backend_times.size() / 2]
            << " first_gpu_ns=" << first.cpu_timings.gpu_execution_ns
            << " warm_median_gpu_ns=" << gpu_times[gpu_times.size() / 2] << '\n';
}

enum class PbrSurface { Gltf, OpenPbr };

void VerifyGeneratedRefraction(merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::ShaderPaths& shaders, merlin::MeshDescriptor mesh,
    const merlin::materialx::MaterialFunctionModule& module) {
  using namespace merlin;
  RenderWorld world;
  extraction::SceneExtractor extractor;
  CameraDescriptor camera;
  camera.projection.values[10] = -1.0F;
  camera.projection.values[14] = 1.0F;
  extractor.SetActiveCamera(world.CreateCamera(camera));
  for (auto& position : mesh.positions) {
    position.z = 0.5F;
  }

  const auto backdrop_mesh = world.CreateMesh(mesh);
  mesh.texcoords.clear();
  const auto glass_mesh = world.CreateMesh(mesh);
  TextureDescriptor albedo;
  albedo.width = albedo.height = 1;
  albedo.pixels = {255, 255, 255, 255};
  const auto texture = world.CreateTexture(albedo);
  const auto sampler = world.CreateSampler({});

  MaterialDescriptor glass;
  glass.features = MaterialFeature::DirectionalLight | MaterialFeature::ForwardSpecular;
  glass.parameters.transmission_weight = 1.0F;
  glass.parameters.transmission_color = {0.25F, 0.5F, 1.0F};
  const auto glass_material = world.CreateMaterial(glass);
  InstanceDescriptor front;
  front.mesh = glass_mesh;
  front.material = glass_material;
  world.CreateInstance(front);

  MaterialDescriptor emission;
  emission.features = MaterialFeature::DirectionalLight;
  emission.parameters.emissive_radiance = {4.0F, 0.5F, 0.0F};
  const auto backdrop_material = world.CreateMaterial(emission);
  InstanceDescriptor backdrop;
  backdrop.mesh = backdrop_mesh;
  backdrop.material = backdrop_material;
  backdrop.transform.values[14] = -0.25F;
  world.CreateInstance(backdrop);

  vulkan::RenderRequest request;
  request.width = request.height = 64;
  request.shaders = shaders;
  request.forward_lighting.explicit_lights = true;
  request.output_transform = {-1.0F, render::ToneMapping::Reinhard};
  request.products = {{Aov::Color, true}, {Aov::Depth, true},
      {Aov::PrimId, true}, {Aov::InstanceId, true}};
  const auto draw = [&] {
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    return renderer.Resolve(renderer.Submit(request));
  };
  const auto reference = draw();
  Require(Near(CenterChannel(reference, 0), 83) &&
              Near(CenterChannel(reference, 1), 27) &&
              CenterChannel(reference, 2) == 0,
      "handwritten refraction missed the HDR backdrop");

  auto generated_backdrop = emission;
  generated_backdrop.module = module.logical_module;
  generated_backdrop.generated_parameters = module.parameter_defaults;
  generated_backdrop.generated_resources = {module.resource_key,
      {{"albedo_file", MaterialValueType::CombinedTextureSampler, {{texture, sampler}}}}};
  world.UpdateMaterial(backdrop_material, generated_backdrop);
  const auto generated = draw();
  Require(generated.counters.generated_material_draw_count == 1 &&
              generated.counters.generated_material_fallback_count == 0 &&
              generated.material_diagnostics.empty(),
      "the opaque backdrop did not use generated Forward");
  Require(MatchingForwardImages(generated, reference),
      "the generated backdrop changed HDR refraction or its geometry AOVs");

  auto generated_glass = glass;
  generated_glass.module = generated_backdrop.module;
  generated_glass.generated_parameters = generated_backdrop.generated_parameters;
  generated_glass.generated_resources = generated_backdrop.generated_resources;
  world.UpdateMaterial(glass_material, generated_glass);
  const auto fallback = draw();
  Require(fallback.counters.generated_material_draw_count == 1 &&
              fallback.counters.generated_material_fallback_count == 1 &&
              fallback.material_diagnostics.size() == 1 &&
              fallback.material_diagnostics.front().context.input_name == "texcoord_0",
      "the glass draw did not report handwritten fallback for missing UV0");
  Require(MatchingForwardImages(fallback, generated, 0),
      "missing UV0 did not preserve handwritten refraction in the mixed frame");

  world.UpdateMaterial(glass_material, glass);
  const auto restored = draw();
  Require(ReusedGeneratedPipeline(restored) && MatchingForwardImages(restored, generated, 0),
      "restoring the original glass material did not reuse the generated backdrop");
}

merlin::vulkan::GeneratedMaterialArtifact PbrArtifact(PbrSurface surface,
    const merlin::materialx::MaterialFunctionModule& module, const char* path) {
  using Type = merlin::MaterialValueType;
  merlin::vulkan::GeneratedMaterialArtifact artifact;
  artifact.module_key = module.module_key;
  artifact.fragment = path;
  artifact.fragment_entry_point = "merlin_materialx_standard_surface_forward_fragment";
  artifact.reflection = {"spirv", {artifact.fragment_entry_point},
      module.logical_module.parameters, module.logical_module.resources};
  const auto parameter = [&](std::string name, Type type, std::uint32_t offset) {
    artifact.parameter_bindings.push_back({std::move(name), type, 1, offset, 0});
  };
  // Offsets and descriptor indices are from the Vulkan Forward fixture reflection.
  const auto image = [&](const std::string& name, std::uint32_t layer,
                         std::uint32_t defaults, std::uint32_t binding) {
    parameter(name + "_layer", Type::Integer, layer);
    parameter(name + "_default", Type::Float3, defaults);
    parameter(name + "_uaddressmode", Type::Integer, defaults + 12);
    parameter(name + "_vaddressmode", Type::Integer, defaults + 16);
    parameter(name + "_filtertype", Type::Integer, defaults + 20);
    parameter(name + "_framerange", Type::Integer, defaults + 24);
    parameter(name + "_frameoffset", Type::Integer, defaults + 28);
    parameter(name + "_frameendaction", Type::Integer, defaults + 32);
    parameter(name + "_uv_scale", Type::Float2, defaults + 40);
    parameter(name + "_uv_offset", Type::Float2, defaults + 48);
    artifact.resource_bindings.push_back(
        {name + "_file", Type::CombinedTextureSampler, 1, binding, binding + 1});
  };
  if (surface == PbrSurface::Gltf) {
    artifact.parameter_buffer_size = 176;
    parameter("uv_index", Type::Integer, 0);
    image("albedo", 4, 16, 1);
    image("metallic_roughness", 72, 80, 3);
    parameter("tinted_albedo_in2", Type::Float3, 144);
    parameter("metallic_channel_index", Type::Integer, 156);
    parameter("roughness_channel_index", Type::Integer, 160);
  } else {
    artifact.parameter_buffer_size = 96;
    parameter("base_weight", Type::Float, 0);
    parameter("base_metalness", Type::Float, 4);
    parameter("specular_roughness", Type::Float, 8);
    parameter("uv_index", Type::Integer, 12);
    image("albedo", 16, 32, 1);
  }
  return artifact;
}

void VerifyPbrForward(merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::ShaderPaths& shaders, const merlin::MeshDescriptor& mesh,
    const merlin::materialx::MaterialFunctionModule& module, PbrSurface surface) {
  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  merlin::TextureDescriptor albedo;
  albedo.width = albedo.height = 1;
  albedo.format = merlin::TextureFormat::Rgba8Srgb;
  albedo.pixels = {128, 64, 192, 255};
  const auto albedo_handle = world.CreateTexture(albedo);
  const auto sampler = world.CreateSampler({});
  merlin::MaterialDescriptor reference;
  reference.features = merlin::MaterialFeature::DirectionalLight |
      merlin::MaterialFeature::ForwardSpecular;
  const bool gltf = surface == PbrSurface::Gltf;
  // All three test channels are above the linear segment of the sRGB curve.
  const auto decode_srgb = [](std::uint8_t channel) {
    return std::pow((channel / 255.0F + 0.055F) / 1.055F, 2.4F);
  };
  reference.parameters.base_color = {decode_srgb(128) * 0.8F,
      decode_srgb(64) * (gltf ? 0.6F : 0.8F),
      decode_srgb(192) * (gltf ? 0.4F : 0.8F), 1.0F};
  reference.parameters.metallic = gltf ? 192.0F / 255 : 0.6F;
  reference.parameters.roughness = gltf ? 96.0F / 255 : 0.4F;
  auto generated = reference;
  generated.module = module.logical_module;
  generated.generated_parameters = module.parameter_defaults;
  generated.generated_resources.key = module.resource_key;
  generated.generated_resources.entries = {{"albedo_file",
      merlin::MaterialValueType::CombinedTextureSampler, {{albedo_handle, sampler}}}};
  merlin::TextureDescriptor packed = albedo;
  packed.format = merlin::TextureFormat::Rgba8Unorm;
  packed.pixels = {255, 96, 192, 255};
  merlin::TextureHandle packed_handle;
  if (gltf) {
    packed_handle = world.CreateTexture(packed);
    generated.generated_resources.entries.push_back({"metallic_roughness_file",
        merlin::MaterialValueType::CombinedTextureSampler, {{packed_handle, sampler}}});
  }

  // The generated draw must read the factors from its own graph.
  generated.parameters.base_color = {1.0F, 0.0F, 1.0F, 1.0F};
  generated.parameters.metallic = 1.0F;
  generated.parameters.roughness = 0.9F;
  const auto material = world.CreateMaterial(generated);
  merlin::InstanceDescriptor instance;
  instance.mesh = world.CreateMesh(mesh);
  instance.material = material;
  world.CreateInstance(instance);
  extractor.SetActiveCamera(world.CreateCamera({}));
  merlin::LightDescriptor light;
  light.intensity = 0.6F;
  world.CreateLight(light);
  const auto render = [&] {
    extractor.Apply(world, world.Commit());
    return renderer.Render(*extractor.snapshot(), 64, 64, shaders);
  };
  const auto compare = [&](const merlin::vulkan::RenderResult& result) {
    Require(result.counters.generated_material_draw_count == 1 &&
                result.counters.generated_material_fallback_count == 0 &&
                result.material_diagnostics.empty(),
        "PBR surface did not execute the generated Vulkan pipeline");
    world.UpdateMaterial(material, reference);
    const auto expected = render();
    Require(MatchingForwardImages(result, expected),
        "generated PBR surface disagrees with handwritten Forward");
    world.UpdateMaterial(material, generated);
  };
  const auto first = render();
  ReportForwardTimings(gltf ? "glTF PBR lit" : "OpenPBR lit", renderer, first, render);
  compare(first);

  if (gltf) {
    packed.pixels = {255, 200, 0, 255};
    world.UpdateTexture(packed_handle, packed);
    reference.parameters.roughness = 200.0F / 255;
  } else {
    for (auto& entry : generated.generated_parameters.entries) {
      if (entry.name == "base_metalness") {
        entry.values.at(0) = 0.0F;
      } else if (entry.name == "specular_roughness") {
        entry.values.at(0) = 0.75F;
      }
    }
    generated.generated_parameters.key = "sha256:edited-open-pbr-parameters";
    world.UpdateMaterial(material, generated, merlin::ChangeAspect::MaterialParameters);
    reference.parameters.roughness = 0.75F;
  }
  reference.parameters.metallic = 0.0F;
  const auto changed = render();
  Require(ReusedGeneratedPipeline(changed) && changed.color.pixels != first.color.pixels,
      "PBR edit did not change the image on the cached generated pipeline and shader module");
  compare(changed);
}

merlin::vulkan::GeneratedMaterialArtifact NormalMapArtifact(
    const merlin::materialx::MaterialFunctionModule& module, const char* path) {
  using Type = merlin::MaterialValueType;
  merlin::vulkan::GeneratedMaterialArtifact artifact;
  artifact.module_key = module.module_key;
  artifact.fragment = path;
  artifact.fragment_entry_point = "merlin_materialx_standard_surface_forward_fragment";
  artifact.reflection = {"spirv", {artifact.fragment_entry_point},
      module.logical_module.parameters, module.logical_module.resources};
  // Offsets and bindings from the Vulkan Forward fixture reflection.
  artifact.parameter_buffer_size = 112;
  artifact.parameter_bindings = {
      {"base", Type::Float, 1, 0, 0},
      {"base_color", Type::Float3, 1, 16, 0},
      {"metalness", Type::Float, 1, 28, 0},
      {"specular_roughness", Type::Float, 1, 32, 0},
      {"uv_index", Type::Integer, 1, 36, 0},
      {"normal_texture_layer", Type::Integer, 1, 40, 0},
      {"normal_texture_default", Type::Float3, 1, 48, 0},
      {"normal_texture_uaddressmode", Type::Integer, 1, 60, 0},
      {"normal_texture_vaddressmode", Type::Integer, 1, 64, 0},
      {"normal_texture_filtertype", Type::Integer, 1, 68, 0},
      {"normal_texture_framerange", Type::Integer, 1, 72, 0},
      {"normal_texture_frameoffset", Type::Integer, 1, 76, 0},
      {"normal_texture_frameendaction", Type::Integer, 1, 80, 0},
      {"normal_texture_uv_scale", Type::Float2, 1, 88, 0},
      {"normal_texture_uv_offset", Type::Float2, 1, 96, 0},
      {"mapped_normal_scale", Type::Float2, 1, 104, 0},
  };
  artifact.resource_bindings = {
      {"normal_texture_file", Type::CombinedTextureSampler, 1, 1, 2},
  };
  return artifact;
}

void VerifyNormalMapForward(merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::ShaderPaths& shaders,
    const merlin::materialx::MaterialFunctionModule& module) {
  auto cases = merlin::tests::surface_fixture::Cases();
  auto degenerate = *std::ranges::find(cases, "normal-map-generated",
      &merlin::tests::surface_fixture::Case::name);
  degenerate.name = "normal-map-degenerate-texcoords";
  degenerate.mesh.texcoords.assign(degenerate.mesh.positions.size(), {0.25F, 0.25F});
  cases.push_back(std::move(degenerate));
  for (const auto& test : cases) {
    if (!test.normal_map) {
      continue;
    }
    const auto& map = *test.normal_map;
    merlin::RenderWorld world;
    merlin::extraction::SceneExtractor extractor;
    merlin::TextureDescriptor texture;
    texture.width = texture.height = 1;
    texture.format = merlin::TextureFormat::Rgba8Unorm;
    texture.pixels.assign(map.texel.begin(), map.texel.end());
    const auto texture_handle = world.CreateTexture(texture);
    const auto sampler = world.CreateSampler({});
    merlin::MaterialDescriptor generated;
    generated.features = merlin::MaterialFeature::DirectionalLight |
        merlin::MaterialFeature::ForwardSpecular;
    generated.double_sided = test.material_double_sided;
    generated.parameters.base_color = {0.8F, 0.6F, 0.4F, 1.0F};
    generated.parameters.roughness = 0.4F;
    generated.parameters.normal_scale = map.scale;
    auto reference = generated;
    reference.features |= merlin::MaterialFeature::NormalTexture;
    reference.normal_texture = merlin::TextureBinding{texture_handle, sampler, 0};
    reference.parameters.normal_flip_green = map.flip_green;
    generated.module = module.logical_module;
    generated.generated_parameters = module.parameter_defaults;
    generated.generated_resources = {module.resource_key,
        {{"normal_texture_file", merlin::MaterialValueType::CombinedTextureSampler,
            {{texture_handle, sampler}}}}};
    auto scale = std::ranges::find(generated.generated_parameters.entries,
        "mapped_normal_scale", &merlin::MaterialParameterValueEntry::name);
    Require(scale != generated.generated_parameters.entries.end(),
        "normalmap scale is missing from the generated parameters");
    const merlin::Vec2 authored_scale{map.scale, map.flip_green ? -map.scale : map.scale};
    scale->values.at(0) = authored_scale;
    const auto material = world.CreateMaterial(generated);
    merlin::InstanceDescriptor instance;
    instance.mesh = world.CreateMesh(test.mesh);
    instance.material = material;
    instance.transform = test.transform;
    world.CreateInstance(instance);
    extractor.SetActiveCamera(world.CreateCamera({}));
    merlin::LightDescriptor light;
    light.intensity = 0.6F;
    world.CreateLight(light);
    merlin::vulkan::RenderRequest request;
    request.width = request.height = 64;
    request.shaders = shaders;
    request.products = {{merlin::Aov::Color, true}, {merlin::Aov::Depth, true},
        {merlin::Aov::PrimId, true}, {merlin::Aov::InstanceId, true}};
    const auto render = [&](merlin::render::DebugView view) {
      extractor.Apply(world, world.Commit());
      request.snapshot = extractor.snapshot();
      request.debug_view = view;
      return renderer.Resolve(renderer.Submit(request));
    };
    const auto compare = [&](const merlin::vulkan::RenderResult& result,
                             merlin::render::DebugView view) {
      const bool has_uv0 = !test.mesh.texcoords.empty();
      Require(result.counters.generated_material_draw_count == (has_uv0 ? 1U : 0U) &&
                  result.counters.generated_material_fallback_count == (has_uv0 ? 0U : 1U),
          "normalmap selected the wrong Forward path");
      if (has_uv0) {
        Require(result.material_diagnostics.empty(), "normalmap emitted an unexpected diagnostic");
      } else {
        Require(result.material_diagnostics.size() == 1 &&
                    result.material_diagnostics.front().context.input_name == "texcoord_0",
            "missing normalmap UV0 had no diagnostic");
      }
      world.UpdateMaterial(material, reference);
      const auto expected = render(view);
      const auto& sample = test.samples.front();
      const auto pixel = sample.row * request.width + sample.column;
      if (!(expected.depth.pixels.at(pixel) < 1.0F) ||
          !MatchingForwardImages(result, expected)) {
        throw std::runtime_error("generated normalmap differs from handwritten Forward: " +
            test.name);
      }
      world.UpdateMaterial(material, generated);
    };
    const auto view = merlin::render::DebugView::Normal;
    const auto first = render(view);
    if (test.name != "normal-map-generated") {
      compare(first, view);
      compare(render(merlin::render::DebugView::None), merlin::render::DebugView::None);
      continue;
    }

    ReportForwardTimings("Standard Surface normal view", renderer, first, [&] { return render(view); });
    compare(first, view);
    compare(render(merlin::render::DebugView::None), merlin::render::DebugView::None);

    scale->values.at(0) = merlin::Vec2{0.5F, 0.5F};
    generated.generated_parameters.key = "sha256:edited-normal-scale";
    reference.parameters.normal_scale = 0.5F;
    world.UpdateMaterial(material, generated, merlin::ChangeAspect::MaterialParameters);
    const auto scaled = render(view);
    Require(scaled.color.pixels != first.color.pixels && ReusedGeneratedPipeline(scaled),
        "normalmap scale edit did not change the result on the cached pipeline");
    compare(scaled, view);
    texture.pixels = {100, 165, 240, 255};
    world.UpdateTexture(texture_handle, texture);
    const auto changed_texture = render(view);
    Require(changed_texture.color.pixels != scaled.color.pixels &&
                ReusedGeneratedPipeline(changed_texture),
        "normalmap texture edit did not change the result on the cached pipeline");
    compare(changed_texture, view);
    texture.pixels.assign(map.texel.begin(), map.texel.end());
    world.UpdateTexture(texture_handle, texture);
    scale->values.at(0) = authored_scale;
    generated.generated_parameters.key = module.instance_key;
    world.UpdateMaterial(material, generated, merlin::ChangeAspect::MaterialParameters);
    const auto restored = render(view);
    Require(MatchingForwardImages(restored, first, 0) && ReusedGeneratedPipeline(restored),
        "restoring normalmap inputs did not recover the original image");
  }
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 15) {
    std::cerr << "usage: generated_material_vulkan_test "
                 "SHADER_DIR DOCUMENT DATA_ROOT ARTIFACT_SPV "
                 "STANDARD_DOCUMENT STANDARD_ARTIFACT_SPV ENVIRONMENT IMAGE_DIR "
                 "GLTF_DOCUMENT GLTF_SPV OPENPBR_DOCUMENT OPENPBR_SPV "
                 "NORMALMAP_DOCUMENT NORMALMAP_SPV\n";
    return 1;
  }

  merlin::materialx::CompileOptions compile_options;
  const auto compile_fixture = [](const char* document_path,
                                   const merlin::materialx::CompileOptions& options) {
    const auto document = ReadFile(document_path);
    const auto start = std::chrono::steady_clock::now();
    auto result = merlin::materialx::CompileMaterialFunction(document, options);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << options.source_document << " materialx_generation_ns="
              << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()
              << '\n';
    return result;
  };
  compile_options.renderable_path = "NG_prototype/out";
  compile_options.library_search_paths.emplace_back(argv[3]);
  compile_options.source_document = "prototype.mtlx";
  const auto compiled = compile_fixture(argv[2], compile_options);
  assert(compiled);
  assert(compiled.diagnostics.empty());
  merlin::materialx::CompileOptions standard_options;
  standard_options.renderable_path = "NG_standard_surface/surface";
  standard_options.library_search_paths.emplace_back(argv[3]);
  standard_options.source_document = "standard-surface.mtlx";
  const auto standard = compile_fixture(argv[5], standard_options);
  assert(standard);
  assert(standard.diagnostics.empty());
  auto pbr_options = standard_options;
  pbr_options.renderable_path = "material";
  pbr_options.source_document = "gltf-pbr.mtlx";
  const auto gltf = compile_fixture(argv[9], pbr_options);
  pbr_options.source_document = "open-pbr.mtlx";
  const auto open_pbr = compile_fixture(argv[11], pbr_options);
  Require(gltf && open_pbr, "PBR fixture compilation failed");
  pbr_options.source_document = "standard-surface-normalmap.mtlx";
  const auto normal_map = compile_fixture(argv[13], pbr_options);
  Require(static_cast<bool>(normal_map), "normalmap fixture compilation failed");

  merlin::vulkan::GeneratedMaterialArtifact artifact;
  artifact.module_key = compiled.module->module_key;
  artifact.fragment = argv[4];
  artifact.fragment_entry_point = "merlin_materialx_forward_fragment";
  artifact.parameter_buffer_size = 32;
  artifact.parameter_bindings = {
      {"tint_in1", merlin::MaterialValueType::Float3, 1, 0, 0},
      {"tint_in2", merlin::MaterialValueType::Float3, 1, 16, 0},
  };
  artifact.reflection.target = "spirv";
  artifact.reflection.entry_points = {
      "merlin_materialx_forward_fragment"};
  artifact.reflection.parameters =
      compiled.module->logical_module.parameters;

  merlin::vulkan::GeneratedMaterialArtifact standard_artifact;
  standard_artifact.module_key = standard.module->module_key;
  standard_artifact.fragment = argv[6];
  standard_artifact.fragment_entry_point =
      "merlin_materialx_standard_surface_forward_fragment";
  standard_artifact.parameter_binding = 0;
  standard_artifact.material_constants_binding = 31;
  standard_artifact.parameter_buffer_size = 144;
  standard_artifact.parameter_bindings = {
      {"base", merlin::MaterialValueType::Float, 1, 0, 0},
      {"metalness", merlin::MaterialValueType::Float, 1, 4, 0},
      {"specular_roughness", merlin::MaterialValueType::Float, 1, 8, 0},
      {"uv_index", merlin::MaterialValueType::Integer, 1, 12, 0},
      {"placement_pivot", merlin::MaterialValueType::Float2, 1, 16, 0},
      {"placement_scale", merlin::MaterialValueType::Float2, 1, 24, 0},
      {"placement_rotate", merlin::MaterialValueType::Float, 1, 32, 0},
      {"placement_offset", merlin::MaterialValueType::Float2, 1, 40, 0},
      {"placement_operationorder", merlin::MaterialValueType::Integer, 1, 48, 0},
      {"albedo_layer", merlin::MaterialValueType::Integer, 1, 52, 0},
      {"albedo_default", merlin::MaterialValueType::Float3, 1, 64, 0},
      {"albedo_uaddressmode", merlin::MaterialValueType::Integer, 1, 76, 0},
      {"albedo_vaddressmode", merlin::MaterialValueType::Integer, 1, 80, 0},
      {"albedo_filtertype", merlin::MaterialValueType::Integer, 1, 84, 0},
      {"albedo_framerange", merlin::MaterialValueType::Integer, 1, 88, 0},
      {"albedo_frameoffset", merlin::MaterialValueType::Integer, 1, 92, 0},
      {"albedo_frameendaction", merlin::MaterialValueType::Integer, 1, 96, 0},
      {"albedo_uv_scale", merlin::MaterialValueType::Float2, 1, 104, 0},
      {"albedo_uv_offset", merlin::MaterialValueType::Float2, 1, 112, 0},
      {"tinted_albedo_in2", merlin::MaterialValueType::Float3, 1, 128, 0},
  };
  standard_artifact.resource_bindings = {
      {"albedo_file", merlin::MaterialValueType::CombinedTextureSampler,
          1, 1, 2},
  };
  standard_artifact.reflection.target = "spirv";
  standard_artifact.reflection.entry_points = {
      standard_artifact.fragment_entry_point};
  standard_artifact.reflection.parameters =
      standard.module->logical_module.parameters;
  standard_artifact.reflection.resources =
      standard.module->logical_module.resources;

  merlin::vulkan::RendererOptions renderer_options;
  renderer_options.enable_validation = true;
  renderer_options.descriptor_backend =
      merlin::vulkan::DescriptorBackendRequest::Conventional;
  renderer_options.generated_material_artifacts.push_back(artifact);
  renderer_options.generated_material_artifacts.push_back(standard_artifact);
  renderer_options.generated_material_artifacts.push_back(
      PbrArtifact(PbrSurface::Gltf, *gltf.module, argv[10]));
  renderer_options.generated_material_artifacts.push_back(
      PbrArtifact(PbrSurface::OpenPbr, *open_pbr.module, argv[12]));
  renderer_options.generated_material_artifacts.push_back(
      NormalMapArtifact(*normal_map.module, argv[14]));
  std::optional<merlin::vulkan::Renderer> renderer;
  try {
    renderer.emplace(std::move(renderer_options));
  } catch (const std::exception& error) {
    std::cerr << "skip: Vulkan renderer unavailable: " << error.what() << '\n';
    return 77;
  }
  assert(renderer->capabilities().generated_materials);

  const std::filesystem::path shader_dir = argv[1];
  const merlin::vulkan::ShaderPaths shaders{
      shader_dir / "triangle.vert.spv", shader_dir / "triangle.frag.spv",
      shader_dir / "triangle.bindless.vert.spv",
      shader_dir / "triangle.bindless.frag.spv", argv[7]};

  merlin::RenderWorld world;
  merlin::extraction::SceneExtractor extractor;
  merlin::MeshDescriptor mesh;
  mesh.label = "generated-material-quad";
  mesh.positions = {{-0.8F, -0.8F, 0.2F}, {0.8F, -0.8F, 0.2F},
      {0.8F, 0.8F, 0.2F}, {-0.8F, 0.8F, 0.2F}};
  mesh.normals.assign(4, {0.0F, 0.0F, 1.0F});
  mesh.texcoords.assign(4, {0.25F, 0.25F});
  mesh.indices = {0, 1, 2, 0, 2, 3};
  const auto mesh_handle = world.CreateMesh(mesh);

  merlin::MaterialDescriptor material;
  material.label = "generated-prototype";
  material.features = merlin::MaterialFeature::None;
  material.module = compiled.module->logical_module;
  material.generated_parameters = compiled.module->parameter_defaults;
  material.generated_resources.key = compiled.module->resource_key;
  const auto material_handle = world.CreateMaterial(material);
  merlin::InstanceDescriptor instance;
  instance.mesh = mesh_handle;
  instance.material = material_handle;
  const auto instance_handle = world.CreateInstance(instance);

  const auto render = [&] {
    extractor.Apply(world, world.Commit());
    return renderer->Render(*extractor.snapshot(), 64, 64, shaders);
  };

  const auto first = render();
  assert(first.counters.generated_material_draw_count == 1);
  assert(first.counters.generated_material_fallback_count == 0);
  assert(!first.counters.material_fallbacks.fallback_taken());
  assert(first.material_diagnostics.empty());
  // (0.8, 0.25, 0.1) * (0.5, 0.75, 1.0), converted to RGBA8.
  assert(Near(CenterChannel(first, 0), 102));
  assert(Near(CenterChannel(first, 1), 48));
  assert(Near(CenterChannel(first, 2), 26));

  const auto require_static_reuse = [&] {
    for (std::uint32_t frame = 0; frame < renderer->statistics().frame_context_count + 1U; ++frame) {
      const auto result = render();
      if (frame == renderer->statistics().frame_context_count) {
        Require(result.counters.mesh_cpu_draw_visit_count == 0,
            "warmed generated material traversed CPU draws");
        Require(result.counters.descriptor_allocation_count == 0 &&
                    result.counters.descriptor_update_count == 0,
            "warmed generated material rewrote descriptors");
        Require(result.counters.generated_material_draw_count == 1 &&
                    result.counters.generated_material_fallback_count == 0,
            "warmed generated material fell back");
      }
    }
  };
  require_static_reuse();

  auto& tint =
      material.generated_parameters.entries.at(1).values.at(0);
  tint = merlin::Vec3{0.25F, 0.5F, 0.5F};
  material.generated_parameters.key = "sha256:edited-parameter-state";
  world.UpdateMaterial(material_handle, material,
      merlin::ChangeAspect::MaterialParameters);
  const auto edited = render();
  assert(edited.counters.pipeline_creation_count == 0);
  assert(edited.counters.generated_material_draw_count == 1);
  assert(Near(CenterChannel(edited, 0), 51));
  assert(Near(CenterChannel(edited, 1), 32));
  assert(Near(CenterChannel(edited, 2), 13));
  require_static_reuse();

  const auto render_with_artifact =
      [&](merlin::vulkan::GeneratedMaterialArtifact candidate) {
        merlin::vulkan::RendererOptions options;
        options.descriptor_backend =
            merlin::vulkan::DescriptorBackendRequest::Conventional;
        options.generated_material_artifacts.push_back(std::move(candidate));
        merlin::vulkan::Renderer candidate_renderer(std::move(options));
        return candidate_renderer.Render(*extractor.snapshot(), 64, 64,
            shaders);
      };

  auto invalid_layout_artifact = artifact;
  invalid_layout_artifact.parameter_bindings.front().offset =
      invalid_layout_artifact.parameter_buffer_size;
  const auto invalid_layout =
      render_with_artifact(std::move(invalid_layout_artifact));
  Require(invalid_layout.counters.generated_material_draw_count == 0,
      "invalid concrete layout selected a generated pipeline");
  Require(invalid_layout.counters.generated_material_fallback_count == 1,
      "invalid concrete layout did not record a draw fallback");
  Require(invalid_layout.material_diagnostics.size() == 1,
      "invalid concrete layout did not emit one diagnostic");
  Require(invalid_layout.material_diagnostics.front().category ==
              merlin::MaterialDiagnosticCategory::ReflectionMismatch,
      "invalid concrete layout used the wrong diagnostic category");

  const auto corrupt_path =
      std::filesystem::path(argv[4]).parent_path() /
      "materialx-forward-prototype.corrupt.spv";
  {
    const std::array<std::uint32_t, 5> corrupt_code{};
    std::ofstream stream(corrupt_path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(corrupt_code.data()),
        static_cast<std::streamsize>(sizeof(corrupt_code)));
    Require(static_cast<bool>(stream), "could not write corrupt SPIR-V fixture");
  }
  auto corrupt_artifact = artifact;
  corrupt_artifact.fragment = corrupt_path;
  const auto corrupt = render_with_artifact(std::move(corrupt_artifact));
  std::error_code remove_error;
  std::filesystem::remove(corrupt_path, remove_error);
  Require(corrupt.counters.generated_material_draw_count == 0,
      "corrupt SPIR-V selected a generated pipeline");
  Require(corrupt.counters.generated_material_fallback_count == 1,
      "corrupt SPIR-V did not record a draw fallback");
  Require(corrupt.material_diagnostics.size() == 1,
      "corrupt SPIR-V did not emit one diagnostic");
  Require(corrupt.material_diagnostics.front().category ==
              merlin::MaterialDiagnosticCategory::CacheCorrupt,
      "corrupt SPIR-V used the wrong diagnostic category");

  auto incompatible_artifact = artifact;
  incompatible_artifact.fragment_entry_point =
      "missing_generated_material_entry_point";
  const auto incompatible =
      render_with_artifact(std::move(incompatible_artifact));
  Require(incompatible.counters.generated_material_draw_count == 0,
      "incompatible SPIR-V selected a generated pipeline");
  Require(incompatible.counters.generated_material_fallback_count == 1,
      "incompatible SPIR-V did not record a draw fallback");
  Require(incompatible.material_diagnostics.size() == 1,
      "incompatible SPIR-V did not emit one diagnostic");
  Require(incompatible.material_diagnostics.front().category ==
              merlin::MaterialDiagnosticCategory::TargetFailure,
      "incompatible SPIR-V used the wrong diagnostic category");

  merlin::TextureDescriptor generated_texture;
  generated_texture.label = "generated-checker";
  generated_texture.width = 2;
  generated_texture.height = 1;
  generated_texture.pixels = {128, 64, 255, 255, 32, 192, 96, 255};
  const auto generated_texture_handle =
      world.CreateTexture(generated_texture);
  merlin::SamplerDescriptor generated_sampler;
  generated_sampler.label = "generated-nearest";
  generated_sampler.min_filter = merlin::FilterMode::Nearest;
  generated_sampler.mag_filter = merlin::FilterMode::Nearest;
  const auto generated_sampler_handle =
      world.CreateSampler(generated_sampler);
  merlin::MaterialDescriptor standard_material;
  standard_material.label = "generated-standard-surface";
  standard_material.features = merlin::MaterialFeature::None;
  standard_material.parameters.base_color = {0.0F, 1.0F, 0.0F, 1.0F};
  standard_material.module = standard.module->logical_module;
  standard_material.generated_parameters = standard.module->parameter_defaults;
  standard_material.generated_resources.key = standard.module->resource_key;
  standard_material.generated_resources.entries = {
      {"albedo_file", merlin::MaterialValueType::CombinedTextureSampler,
          {{generated_texture_handle, generated_sampler_handle}}},
  };
  const auto standard_material_handle =
      world.CreateMaterial(standard_material);
  instance.material = standard_material_handle;
  world.UpdateInstance(instance_handle, instance,
      merlin::ChangeAspect::MaterialBinding);
  const auto textured = render();
  ReportForwardTimings("Standard Surface unlit", *renderer, textured, render);
  // texture * tint * Standard Surface base:
  // (128/255, 64/255, 1) * (0.8, 0.6, 0.4) * 0.9.
  assert(Near(CenterChannel(textured, 0), 92));
  assert(Near(CenterChannel(textured, 1), 35));
  assert(Near(CenterChannel(textured, 2), 92));

  merlin::MaterialDescriptor standard_reference;
  standard_reference.features = merlin::MaterialFeature::BaseColorTexture;
  standard_reference.parameters.base_color = {0.8F * 0.9F, 0.6F * 0.9F, 0.4F * 0.9F, 1.0F};
  standard_reference.base_color_texture =
      merlin::TextureBinding{generated_texture_handle, generated_sampler_handle, 0};
  world.UpdateMaterial(standard_material_handle, standard_reference);
  Require(MatchingForwardImages(textured, render()),
      "textured Standard Surface disagrees with handwritten Forward");
  world.UpdateMaterial(standard_material_handle, standard_material);
  Require(ReusedGeneratedPipeline(render()),
      "returning from handwritten Forward did not reuse the generated pipeline and shader module");

  const auto set_placement_parameter = [&](std::string_view name,
                                             merlin::MaterialValue value) {
    auto& parameters = standard_material.generated_parameters.entries;
    const auto entry = std::find_if(parameters.begin(), parameters.end(),
        [&](const auto& parameter) { return parameter.name == name; });
    Require(entry != parameters.end(), "expected a reflected place2d parameter");
    entry->values.at(0) = value;
  };
  const auto render_placement_edit = [&](std::string_view parameter_key) {
    standard_material.generated_parameters.key = parameter_key;
    world.UpdateMaterial(standard_material_handle, standard_material,
        merlin::ChangeAspect::MaterialParameters);
    const auto result = render();
    Require(ReusedGeneratedPipeline(result),
        "place2d edit did not reuse the generated pipeline");
    return result;
  };

  set_placement_parameter("placement_pivot", merlin::Vec2{0.5F, 0.5F});
  set_placement_parameter("placement_scale", merlin::Vec2{2.0F, 1.0F});
  set_placement_parameter("placement_rotate", 90.0F);
  set_placement_parameter("placement_offset", merlin::Vec2{-0.35F, 0.2F});
  // SRT maps (0.25, 0.25) to (0.6, 0.425), on the second texel.
  const auto srt = render_placement_edit("sha256:placement-srt");
  Require(Near(CenterChannel(srt, 0), 23) && Near(CenterChannel(srt, 1), 104) &&
              Near(CenterChannel(srt, 2), 35),
      "place2d scale/rotate/translate did not sample the second texel");

  // TRS maps the same point to (0.275, 0.4), back on the first texel.
  set_placement_parameter("placement_operationorder", std::int32_t{1});
  const auto trs = render_placement_edit("sha256:placement-trs");
  Require(trs.color.pixels == textured.color.pixels,
      "place2d translate/rotate/scale did not sample the first texel");

  standard_material.generated_parameters = standard.module->parameter_defaults;
  const auto restored_placement =
      render_placement_edit(standard.module->instance_key);
  Require(restored_placement.color.pixels == textured.color.pixels,
      "restoring place2d defaults did not restore the original image");

  generated_texture.pixels = {255, 128, 64, 255, 32, 192, 96, 255};
  world.UpdateTexture(generated_texture_handle, generated_texture);
  const auto texture_edited = render();
  Require(ReusedGeneratedPipeline(texture_edited),
      "editing texture pixels did not reuse the generated pipeline and shader module");
  assert(Near(CenterChannel(texture_edited, 0), 184));
  assert(Near(CenterChannel(texture_edited, 1), 69));
  assert(Near(CenterChannel(texture_edited, 2), 23));
  require_static_reuse();

  world.Remove(generated_texture_handle);
  const auto missing_resource = render();
  assert(missing_resource.counters.generated_material_draw_count == 0);
  assert(missing_resource.counters.generated_material_fallback_count == 1);
  assert(missing_resource.counters.material_fallbacks.effective_fallback ==
         merlin::MaterialFallback::BasicMaterial);
  assert(missing_resource.material_diagnostics.size() == 1);
  assert(missing_resource.material_diagnostics.front().category ==
         merlin::MaterialDiagnosticCategory::MissingTexture);

  // Restore the asset with the same bytes in an sRGB texture. The Vulkan
  // resource decodes RGB before the generated material applies the tint.
  generated_texture.format = merlin::TextureFormat::Rgba8Srgb;
  standard_material.generated_resources.entries.front().values.front().texture =
      world.CreateTexture(generated_texture);
  standard_material.generated_resources.key = "sha256:rebound-srgb-texture";
  world.UpdateMaterial(standard_material_handle, standard_material,
      merlin::ChangeAspect::MaterialResources);
  const auto recovered = render();
  Require(ReusedGeneratedPipeline(recovered),
      "rebinding the image did not recover the cached generated pipeline");
  Require(Near(CenterChannel(recovered, 0), 184) &&
              Near(CenterChannel(recovered, 1), 30) &&
              Near(CenterChannel(recovered, 2), 5),
      "generated material treated an sRGB texture as linear data");

  auto mesh_without_uv = mesh;
  mesh_without_uv.label = "generated-material-no-uv";
  mesh_without_uv.texcoords.clear();
  for (auto& position : mesh_without_uv.positions) {
    position.x *= 0.5F;
    position.y *= 0.5F;
    position.z = 0.1F;
  }
  const auto mesh_without_uv_handle = world.CreateMesh(mesh_without_uv);
  auto instance_without_uv = instance;
  instance_without_uv.mesh = mesh_without_uv_handle;
  const auto instance_without_uv_handle = world.CreateInstance(instance_without_uv);
  const auto mixed_geometry = render();
  Require(mixed_geometry.counters.generated_material_draw_count == 1 &&
              mixed_geometry.counters.generated_material_fallback_count == 1 &&
              mixed_geometry.material_diagnostics.size() == 1,
      "missing UV0 must fall back only for the draw without coordinates");
  const auto& missing_uv = mixed_geometry.material_diagnostics.front();
  Require(missing_uv.category == merlin::MaterialDiagnosticCategory::UnsupportedInput &&
              missing_uv.context.input_name == "texcoord_0" &&
              missing_uv.fallback == merlin::MaterialFallback::BasicMaterial,
      "missing UV0 did not report the expected material fallback");
  Require(Near(CenterChannel(mixed_geometry, 0), 0) &&
              Near(CenterChannel(mixed_geometry, 1), 255) &&
              Near(CenterChannel(mixed_geometry, 2), 0),
      "the draw without UV0 did not use handwritten Forward");

  mesh_without_uv.texcoords = mesh.texcoords;
  world.UpdateMesh(mesh_without_uv_handle, mesh_without_uv);
  const auto restored_uv = render();
  Require(restored_uv.counters.generated_material_draw_count == 2 &&
              restored_uv.counters.generated_material_fallback_count == 0 &&
              restored_uv.counters.pipeline_creation_count == 0 &&
              restored_uv.material_diagnostics.empty() &&
              restored_uv.color.pixels == recovered.color.pixels,
      "restoring UV0 did not recover the original generated result");
  world.Remove(instance_without_uv_handle);
  world.Remove(mesh_without_uv_handle);

  instance.material = material_handle;
  world.UpdateInstance(instance_handle, instance,
      merlin::ChangeAspect::MaterialBinding);
  material.module->key = "sha256:missing-vulkan-artifact";
  world.UpdateMaterial(material_handle, material,
      merlin::ChangeAspect::MaterialModule);
  const auto fallback = render();
  assert(fallback.counters.generated_material_draw_count == 0);
  assert(fallback.counters.generated_material_fallback_count == 1);
  assert(fallback.counters.material_fallbacks.fallback_taken());
  assert(fallback.counters.material_fallbacks.effective_fallback ==
         merlin::MaterialFallback::BasicMaterial);
  assert(fallback.material_diagnostics.size() == 1);
  assert(fallback.material_diagnostics.front().category ==
         merlin::MaterialDiagnosticCategory::CacheIncompatible);

  merlin::MaterialDescriptor image_material;
  image_material.parameters.base_color = {0.4F, 0.1875F, 0.1F, 1};
  image_material.module = compiled.module->logical_module;
  image_material.generated_parameters = compiled.module->parameter_defaults;
  image_material.generated_resources.key = compiled.module->resource_key;
  merlin::tests::RunForwardImageFixture(*renderer, shaders, image_material,
      std::filesystem::path(argv[8]) / "color");
  image_material.parameters.base_color = {1, 1, 1, 1};
  for (auto& parameter : image_material.generated_parameters.entries) {
    parameter.values.at(0) = merlin::Vec3{1, 1, 1};
  }
  image_material.generated_parameters.key = "sha256:forward-image-white";
  merlin::tests::RunForwardImageFixture(*renderer, shaders, image_material,
      std::filesystem::path(argv[8]) / "white");
  VerifyPbrForward(*renderer, shaders, mesh, *gltf.module, PbrSurface::Gltf);
  VerifyPbrForward(*renderer, shaders, mesh, *open_pbr.module, PbrSurface::OpenPbr);
  try {
    VerifyNormalMapForward(*renderer, shaders, *normal_map.module);
    VerifyGeneratedRefraction(*renderer, shaders, mesh, *standard.module);
  } catch (const std::exception& error) {
    std::cerr << "generated MaterialX Forward: " << error.what() << '\n';
    return 1;
  }
  assert(renderer->statistics().validation_messages == 0);
  return 0;
}
