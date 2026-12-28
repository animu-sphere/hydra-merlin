#include "gaussian_adaptive_fixture.hpp"
#include "forward_output_fixture.hpp"

// Exercises the Vulkan Gaussian path end to end: GPU projection/culling
// dispatch, the verified GPU radix sort, sorted-stream indirect raster and its
// image parity with the CPU-sorted reference raster, verified tile binning
// and its bounded pair overflow, compute tile raster and its parity with the
// CPU-sorted reference, device-side overflow fallback, counter readback,
// prepared-stream upload, procedural ellipse rasterization, alpha compositing,
// Mesh depth composition, ID output, and steady-state frame-local reuse.

#include <merlin/core/render_world.hpp>
#include <merlin/extraction/scene_extractor.hpp>
#include <merlin/vulkan/renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace {

void Require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

std::uint8_t Channel(const merlin::vulkan::RenderResult& result,
    std::uint32_t x, std::uint32_t y,
    std::uint32_t channel) {
  const auto index = static_cast<std::size_t>(y) *
                         result.color.row_pitch_bytes +
                     static_cast<std::size_t>(x) * 4U + channel;
  return result.color.pixels.at(index);
}

std::size_t PixelIndex(const merlin::vulkan::RenderResult& result,
    std::uint32_t x, std::uint32_t y) {
  return static_cast<std::size_t>(y) *
             (result.depth.row_pitch_bytes / sizeof(float)) +
         x;
}

bool ThrowsRendererError(const std::function<void()>& action,
    merlin::vulkan::RendererErrorCode code) {
  try {
    action();
  } catch (const merlin::vulkan::RendererError& error) {
    return error.code() == code;
  }
  return false;
}

// The GPU sort must produce the CPU reference order, verify its own keys,
// and retain every visible prepared record exactly once.
void RequireVerifiedSort(const merlin::vulkan::RenderResult& result,
    const char* message) {
  Require(result.counters.gaussian_gpu_sorted_count ==
                  result.counters.gaussian_gpu_preparation_visible_count &&
              result.counters.gaussian_gpu_sorted_count ==
                  result.counters.gaussian_visible_count &&
              result.counters.gaussian_gpu_sort_reference_divergence_count ==
                  0 &&
              result.counters.gaussian_gpu_sort_fallback_count == 0,
      message);
}

// Tile binning must verify its own grouping, store every requested pair up
// to its capacity, and reproduce the CPU reference replay of the same stream.
void RequireVerifiedTiles(const merlin::vulkan::RenderResult& result,
    const char* message) {
  const auto& counters = result.counters;
  Require(counters.gaussian_gpu_tile_fallback_count == 0 &&
              counters.gaussian_gpu_tile_reference_divergence_count == 0 &&
              counters.gaussian_gpu_tile_pair_count +
                      counters.gaussian_gpu_tile_pair_overflow_count ==
                  counters.gaussian_gpu_tile_requested_pair_count &&
              counters.gaussian_gpu_tile_pair_count <=
                  counters.gaussian_gpu_tile_pair_capacity &&
              counters.gaussian_gpu_tile_occupied_count <=
                  counters.gaussian_gpu_tile_count &&
              counters.gaussian_gpu_tile_max_pair_count <=
                  counters.gaussian_gpu_tile_pair_count &&
              counters.gaussian_gpu_tile_clamped_record_count == 0,
      message);
}

struct ImageDifference {
  std::uint32_t max_color_channel{};
  std::size_t color_pixels{};
  std::size_t depth_pixels{};
  std::size_t prim_id_pixels{};
  std::size_t instance_id_pixels{};
};

// Pixel-wise comparison against the CPU-sorted reference. Both frames share
// the viewport, so the readback pitches match.
ImageDifference Compare(const merlin::vulkan::RenderResult& reference,
    const merlin::vulkan::RenderResult& candidate) {
  Require(reference.color.pixels.size() == candidate.color.pixels.size() &&
              reference.depth.pixels.size() ==
                  candidate.depth.pixels.size() &&
              reference.prim_id.pixels.size() ==
                  candidate.prim_id.pixels.size() &&
              reference.instance_id.pixels.size() ==
                  candidate.instance_id.pixels.size(),
      "compared Gaussian frames do not share a readback shape");
  ImageDifference difference;
  for (std::size_t i = 0; i < reference.color.pixels.size(); i += 4U) {
    std::uint32_t pixel_max{};
    for (std::size_t channel = 0; channel < 4U; ++channel) {
      const auto lhs = reference.color.pixels[i + channel];
      const auto rhs = candidate.color.pixels[i + channel];
      pixel_max = std::max<std::uint32_t>(pixel_max,
          lhs > rhs ? lhs - rhs : rhs - lhs);
    }
    difference.max_color_channel =
        std::max(difference.max_color_channel, pixel_max);
    difference.color_pixels += pixel_max != 0U ? 1U : 0U;
  }
  for (std::size_t i = 0; i < reference.depth.pixels.size(); ++i) {
    difference.depth_pixels +=
        reference.depth.pixels[i] != candidate.depth.pixels[i] ? 1U : 0U;
    difference.prim_id_pixels +=
        reference.prim_id.pixels[i] != candidate.prim_id.pixels[i] ? 1U : 0U;
    difference.instance_id_pixels +=
        reference.instance_id.pixels[i] != candidate.instance_id.pixels[i]
            ? 1U
            : 0U;
  }
  return difference;
}

void Report(const char* label, const ImageDifference& difference) {
  std::cout << label << ": max color channel delta "
            << difference.max_color_channel << " over "
            << difference.color_pixels << " pixels; depth "
            << difference.depth_pixels << ", primId "
            << difference.prim_id_pixels << ", instanceId "
            << difference.instance_id_pixels << " differing pixels\n";
}

void CheckStreamReuse(merlin::vulkan::Renderer& renderer,
    merlin::vulkan::RenderRequest request,
    const std::shared_ptr<const merlin::extraction::FrameSnapshot>& small_scene,
    std::uint64_t resource) {
  request.gaussian_cpu_reference_validation = false;
  const auto draw = [&](bool reuse) {
    request.reuse_gaussian_gpu_stream = reuse;
    return renderer.Resolve(renderer.Submit(request));
  };
  const auto equal = [](const auto& fresh, const auto& hit) {
    const auto diff = Compare(fresh, hit);
    Require(!diff.color_pixels && !diff.depth_pixels &&
                !diff.prim_id_pixels && !diff.instance_id_pixels,
        "reused GPU stream changed an AOV");
    const auto& counters = hit.counters;
    Require(counters.gaussian_gpu_stream_reuse_count == 1 &&
                counters.gaussian_gpu_preparation_dispatch_count == 0 &&
                counters.gaussian_gpu_sort_dispatch_count == 0 &&
                counters.gaussian_gpu_raster_dispatch_count == 0 &&
                counters.gaussian_gpu_raster_indirect_draw_count == 2 &&
                counters.gaussian_gpu_sorted_count == fresh.counters.gaussian_gpu_sorted_count &&
                hit.cpu_timings.gaussian_gpu_preparation_ns == 0 &&
                hit.cpu_timings.gaussian_gpu_sort_ns == 0,
        "GPU stream hit reran work or lost sorted records");
  };
  const auto miss = [&] {
    auto result = draw(true);
    Require(result.counters.gaussian_gpu_stream_reuse_count == 0 &&
                result.counters.gaussian_gpu_preparation_dispatch_count > 0 &&
                result.counters.gaussian_gpu_sort_dispatch_count > 0 &&
                result.counters.gaussian_gpu_raster_dispatch_count == 1,
        "incompatible GPU stream reused");
    return result;
  };

  // Alternate a forced rebuild, a cache fill and a hit. Device timestamps
  // are diagnostic only and include the normal validation/readback path.
  std::vector<std::uint64_t> prepare, sort, full, reused;
  for (int i = 0; i < 21; ++i) {
    const auto fresh = draw(false);
    Require(fresh.counters.gaussian_gpu_sort_dispatch_count == 33,
        "disabled reuse skipped the scaled sort");
    (void)miss();
    const auto hit = draw(true);
    equal(fresh, hit);
    prepare.push_back(fresh.cpu_timings.gaussian_gpu_preparation_ns);
    sort.push_back(fresh.cpu_timings.gaussian_gpu_sort_ns);
    full.push_back(fresh.cpu_timings.gpu_execution_ns);
    reused.push_back(hit.cpu_timings.gpu_execution_ns);
  }
  const auto median = [](auto& values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
  };
  std::cout << "3200 splats, median ns (21 samples): prepare " << median(prepare)
            << ", sort " << median(sort) << ", full " << median(full)
            << ", reused " << median(reused) << '\n';

  // Keep the first slot outstanding. The second must build its own stream.
  const auto pending = renderer.Submit(request);
  const auto other = miss();
  equal(other, renderer.Resolve(pending));

  const auto original = draw(true);
  request.clear_color = {0.14F, 0.31F, 0.62F, 1.0F};
  const auto cleared = draw(true);
  Require(Compare(original, cleared).color_pixels > 0,
      "stream reuse returned a stale framebuffer");
  equal(draw(false), cleared);

  const auto check_edit = [&] {
    const auto rebuilt = miss();
    const auto hit = draw(true);
    equal(rebuilt, hit);
    equal(draw(false), hit);
    (void)miss();
  };
  check_edit();
  auto moved = std::make_shared<merlin::extraction::FrameSnapshot>(*request.snapshot);
  moved->view.values[12] = -0.25F;
  request.snapshot = moved;
  check_edit();
  request.width = 83;
  request.height = 57;
  check_edit();
  request.gaussian_adaptive_tile_bounds = true;
  check_edit();
  request.gaussian_prim_ids[resource] = 12345U;
  check_edit();
  const auto valid_shaders = request.shaders;
  request.shaders.gaussian_sort_directory =
      request.shaders.gaussian_vertex.parent_path() / "missing-gaussian-sort";
  Require(ThrowsRendererError(
              [&] { (void)renderer.Submit(request); },
              merlin::vulkan::RendererErrorCode::InvalidRequest),
      "stream reuse masked a missing sort shader");
  request.shaders = valid_shaders;
  check_edit();

  auto changed = std::make_shared<merlin::extraction::FrameSnapshot>(*small_scene);
  changed->view = moved->view;
  changed->projection = moved->projection;
  request.snapshot = changed;
  check_edit();
  request.gaussian_cpu_reference_validation = true;
  (void)miss();
  request.gaussian_cpu_reference_validation = false;
  (void)miss();
}

void CheckAdaptiveTileBounds(merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::ShaderPaths& shaders) {
  using namespace merlin;
  RenderWorld world;
  extraction::SceneExtractor extractor;
  world.CreateGaussian(test::AdaptiveGaussianFixture());
  extractor.Apply(world, world.Commit());
  vulkan::RenderRequest request;
  request.width = test::kAdaptiveWidth;
  request.height = test::kAdaptiveHeight;
  request.shaders = shaders;
  request.products = {{Aov::Color, true}, {Aov::Depth, true},
      {Aov::PrimId, true}, {Aov::InstanceId, true}};
  request.gpu_driven_gaussian_preparation = vulkan::GpuDrivenGaussianPreparationMode::Require;
  request.gpu_driven_gaussian_sort = vulkan::GpuDrivenGaussianSortMode::Require;
  request.gpu_driven_gaussian_raster = vulkan::GpuDrivenGaussianRasterMode::Require;
  request.gpu_driven_gaussian_tiles = vulkan::GpuDrivenGaussianTileMode::Require;
  request.gpu_driven_gaussian_tile_raster = vulkan::GpuDrivenGaussianTileRasterMode::Require;
  request.gaussian_cpu_reference_validation = true;
  for (int step = -test::kAdaptiveCameraSteps; step <= test::kAdaptiveCameraSteps; ++step) {
    request.snapshot = test::AdaptiveCameraFrame(*extractor.snapshot(), step);
    request.gaussian_adaptive_tile_bounds = false;
    const auto exact = renderer.Resolve(renderer.Submit(request));
    request.gaussian_adaptive_tile_bounds = true;
    const auto adaptive = renderer.Resolve(renderer.Submit(request));
    RequireVerifiedTiles(adaptive, "adaptive tile bins diverged from the CPU replay");
    const auto& counters = adaptive.counters;
    Require(exact.counters.gaussian_gpu_tile_raster_frame_count == 1 &&
                exact.counters.gaussian_gpu_pre_sort_culled_count == 0 &&
                exact.counters.gaussian_gpu_tile_rejected_pair_count == 0 &&
                counters.gaussian_gpu_tile_raster_frame_count == 1 &&
                counters.gaussian_gpu_tile_rejected_pair_count > 0 &&
                counters.gaussian_gpu_tile_culled_record_count == 0 &&
                counters.gaussian_gpu_pre_sort_culled_count == 1 &&
                counters.gaussian_gpu_sorted_count + 1 == exact.counters.gaussian_gpu_sorted_count &&
                counters.gaussian_gpu_sort_reference_divergence_count == 0 &&
                counters.gaussian_gpu_tile_requested_pair_count +
                        counters.gaussian_gpu_tile_rejected_pair_count <
                    exact.counters.gaussian_gpu_tile_requested_pair_count,
        "adaptive preparation and binning did not reject the expected record and pairs");
    const auto difference = Compare(exact, adaptive);
    Require(difference.color_pixels == 0 && difference.depth_pixels == 0 &&
                difference.prim_id_pixels == 0 && difference.instance_id_pixels == 0,
        "adaptive tile bounds changed a camera frame");
  }

  RenderWorld dense_world;
  extraction::SceneExtractor dense_extractor;
  dense_world.CreateGaussian(test::SaturatingGaussianFixture(300));
  dense_extractor.Apply(dense_world, dense_world.Commit());
  request.snapshot = dense_extractor.snapshot();
  request.width = request.height = 17;
  const auto dense = renderer.Resolve(renderer.Submit(request));
  RequireVerifiedTiles(dense, "saturating tile bins diverged from the CPU replay");
  Require(dense.counters.gaussian_gpu_tile_raster_frame_count == 1 &&
              dense.counters.gaussian_gpu_tile_saturated_count == 4 &&
              dense.counters.gaussian_gpu_tile_early_terminated_count == 4,
      "tile raster did not saturate and skip batches, including at viewport edges");

  request.gaussian_tile_pair_capacity = 256;
  request.gaussian_adaptive_tile_bounds = false;
  const auto overflow_exact = renderer.Resolve(renderer.Submit(request));
  request.gaussian_adaptive_tile_bounds = true;
  const auto overflow_adaptive = renderer.Resolve(renderer.Submit(request));
  Require(overflow_adaptive.counters.gaussian_gpu_tile_raster_overflow_fallback_count == 1 &&
              overflow_adaptive.counters.gaussian_gpu_raster_instance_count == 299 &&
              overflow_adaptive.counters.gaussian_gpu_tile_saturated_count == 0 &&
              overflow_adaptive.counters.gaussian_gpu_tile_early_terminated_count == 0,
      "tile overflow did not draw the sorted contributors or clear raster counters");
  const auto overflow_difference = Compare(overflow_exact, overflow_adaptive);
  Require(overflow_difference.color_pixels == 0 && overflow_difference.depth_pixels == 0 &&
              overflow_difference.prim_id_pixels == 0 && overflow_difference.instance_id_pixels == 0,
      "adaptive culling changed the GPU sorted overflow image");
}

void CheckSrgbRadiance(merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::ShaderPaths& shaders) {
  merlin::RenderWorld world;
  merlin::GaussianDescriptor gaussian;
  gaussian.label = "trained-srgb";
  gaussian.positions = {{0.015625F, 0.015625F, 0.5F}};
  gaussian.covariances = {{0.01F, 0.0F, 0.0F, 0.01F, 0.0F, 0.01F}};
  gaussian.opacities = {0.8F};
  gaussian.spherical_harmonics_coefficients = {{1.4179631F, -1.0634723F, -1.4179631F}};
  (void)world.CreateGaussian(std::move(gaussian));
  merlin::extraction::SceneExtractor extractor;
  extractor.Apply(world, world.Commit());
  merlin::vulkan::RenderRequest request;
  request.snapshot = extractor.snapshot();
  request.width = request.height = 64;
  request.shaders = shaders;
  request.clear_color = {};
  request.products = {{merlin::Aov::Color, true}};
  const auto check = [&](std::array<int, 4> expected) {
    const auto frame = renderer.Resolve(renderer.Submit(request));
    for (std::uint32_t c = 0; c < 4; ++c)
      Require(std::abs(Channel(frame, 32, 32, c) - expected[c]) <= 1,
          "Gaussian center differs from the expected linear AOV (#237)");
  };
  check({184, 41, 20, 204});
  request.gaussian_srgb_radiance = true;
  // Inverse sRGB of (0.72, 0.16, 0.08), rounded to UNorm8.
  check({122, 6, 2, 204});
  request.gpu_driven_gaussian_preparation =
      merlin::vulkan::GpuDrivenGaussianPreparationMode::Require;
  request.gpu_driven_gaussian_sort = merlin::vulkan::GpuDrivenGaussianSortMode::Require;
  request.gpu_driven_gaussian_raster = merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
  check({122, 6, 2, 204});
  request.gpu_driven_gaussian_tiles = merlin::vulkan::GpuDrivenGaussianTileMode::Require;
  request.gpu_driven_gaussian_tile_raster =
      merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
  check({122, 6, 2, 204});
}

void CheckLowOpacityTiles(merlin::vulkan::Renderer& renderer,
    const merlin::vulkan::ShaderPaths& shaders) {
  // A dense stack with weak contributions reproduces the 10M color defect
  // without the memory/time cost of the scale benchmark. More than two batches
  // and a nonopaque background exercise both RGB and alpha accumulation.
  for (const float opacity : {0.01F, 0.02F, 0.05F, 0.7F}) {
    merlin::RenderWorld world;
    merlin::GaussianDescriptor gaussian;
    gaussian.label = "low-opacity-overlap";
    constexpr std::size_t count = 513;
    gaussian.positions.assign(count, {0.015625F, 0.015625F, 0.5F});
    gaussian.covariances.assign(count,
        {0.01F, 0.0F, 0.0F, 0.01F, 0.0F, 0.0001F});
    gaussian.opacities.assign(count, opacity);
    gaussian.spherical_harmonics_coefficients.assign(count,
        {0.35F, 0.55F, 0.8F});
    const auto handle = world.CreateGaussian(std::move(gaussian));
    (void)handle;
    merlin::extraction::SceneExtractor extractor;
    extractor.Apply(world, world.Commit());
    merlin::vulkan::RenderRequest request;
    request.snapshot = extractor.snapshot();
    request.width = 64;
    request.height = 64;
    request.shaders = shaders;
    request.clear_color = {0.08F, 0.17F, 0.31F, 0.25F};
    request.products = {{merlin::Aov::Color, true},
        {merlin::Aov::Depth, true}, {merlin::Aov::PrimId, true},
        {merlin::Aov::InstanceId, true}};
    const auto cpu_request = request;
    const auto reference = renderer.Resolve(renderer.Submit(request));
    Require(reference.counters.gaussian_float_color_frame_count == 1,
        "CPU Gaussian reference did not use floating-point color");
    // The center is exactly pixel (32,32). A closed-form over composite catches
    // RGBA8 blend stagnation even if both execution paths regress together.
    const float transmittance = std::pow(1.0F - opacity, static_cast<float>(count));
    const std::array radiance{0.5F + 0.2820947918F * 0.35F,
        0.5F + 0.2820947918F * 0.55F, 0.5F + 0.2820947918F * 0.8F, 1.0F};
    const std::array background{0.08F, 0.17F, 0.31F, 0.25F};
    for (std::uint32_t channel = 0; channel < 4; ++channel) {
      const auto expected = std::lround(255.0F *
          (radiance[channel] * (1.0F - transmittance) +
              background[channel] * transmittance));
      Require(std::abs(static_cast<long>(Channel(reference, 32, 32, channel)) -
                  expected) <= 1,
          "Gaussian reference accumulated low-opacity quantization error");
    }
    request.gpu_driven_gaussian_preparation =
        merlin::vulkan::GpuDrivenGaussianPreparationMode::Require;
    request.gpu_driven_gaussian_sort =
        merlin::vulkan::GpuDrivenGaussianSortMode::Require;
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
    const auto sorted = renderer.Resolve(renderer.Submit(request));
    Require(Compare(reference, sorted).color_pixels == 0,
        "low-opacity sorted stream changed the reference color");
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Require;
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
    const auto tiled = renderer.Resolve(renderer.Submit(request));
    Require(tiled.counters.gaussian_gpu_tile_raster_frame_count == 1 &&
                tiled.counters.gaussian_float_color_frame_count == 1,
        "low-opacity fixture did not execute floating-point tile raster");
    const auto difference = Compare(reference, tiled);
    std::cout << "opacity " << opacity << " center reference/tiled ";
    for (std::uint32_t channel = 0; channel < 4; ++channel) {
      std::cout << static_cast<unsigned>(Channel(reference, 32, 32, channel))
                << '/' << static_cast<unsigned>(Channel(tiled, 32, 32, channel))
                << ' ';
    }
    std::cout << '\n';
    Report("low opacity tiles", difference);
    Require(difference.max_color_channel <= 2 && difference.depth_pixels == 0 &&
                difference.prim_id_pixels == 0 && difference.instance_id_pixels == 0,
        "low-opacity tile composite diverged from the CPU reference");

    auto trained = cpu_request;
    trained.gaussian_srgb_radiance = true;
    const auto layer = renderer.Resolve(renderer.Submit(trained));
    for (std::uint32_t c = 0; c < 3; ++c) {
      const float encoded = radiance[c] * (1.0F - transmittance);
      const float linear = std::pow((encoded + 0.055F) / 1.055F, 2.4F);
      const auto expected = std::lround(255.0F * (linear + background[c] * transmittance));
      Require(std::abs(Channel(layer, 32, 32, c) - expected) <= 1,
          "overlapping Gaussians must be decoded after accumulation");
    }
    request.gaussian_srgb_radiance = true;
    const auto trained_tiles = renderer.Resolve(renderer.Submit(request));
    Require(Compare(layer, trained_tiles).max_color_channel <= 2,
        "sRGB layer changed between sorted and tiled raster");
    request.gaussian_tile_pair_capacity = 256;
    const auto fallback = renderer.Resolve(renderer.Submit(request));
    Require(fallback.counters.gaussian_gpu_tile_raster_overflow_fallback_count == 1 &&
                Compare(layer, fallback).max_color_channel <= 1,
        "tile overflow changed sRGB layer composition");
  }
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "usage: gaussian_raster_test SHADER_DIR ENVIRONMENT_HDR\n";
    return 1;
  }
  const std::filesystem::path shader_dir = argv[1];
  const merlin::vulkan::ShaderPaths shaders{
      shader_dir / "triangle.vert.spv",
      shader_dir / "triangle.frag.spv",
      shader_dir / "triangle.bindless.vert.spv",
      shader_dir / "triangle.bindless.frag.spv",
      argv[2],
      shader_dir / "gaussian.vert.spv",
      shader_dir / "gaussian.frag.spv",
      shader_dir / "gaussian-id.frag.spv",
  };

  std::optional<merlin::vulkan::Renderer> renderer;
  try {
    merlin::vulkan::RendererOptions options;
    options.frames_in_flight = 2;
    options.enable_validation = true;
    options.descriptor_backend =
        merlin::vulkan::DescriptorBackendRequest::Conventional;
    renderer.emplace(options);
  } catch (const std::exception& error) {
    std::cerr << "skip: Vulkan renderer unavailable: " << error.what()
              << '\n';
    return 77;
  }

  try {
    CheckSrgbRadiance(*renderer, shaders);
    CheckLowOpacityTiles(*renderer, shaders);
    CheckAdaptiveTileBounds(*renderer, shaders);
    merlin::RenderWorld world;
    merlin::MeshDescriptor mesh;
    mesh.label = "background-quad";
    mesh.positions = {{-0.8F, -0.8F, 0.8F}, {0.8F, -0.8F, 0.8F},
        {0.8F, 0.8F, 0.8F}, {-0.8F, 0.8F, 0.8F}};
    mesh.normals.assign(4, {0.0F, 0.0F, 1.0F});
    mesh.indices = {0, 1, 2, 0, 2, 3};
    const auto mesh_handle = world.CreateMesh(std::move(mesh));
    merlin::MaterialDescriptor material;
    material.parameters.base_color = {0.02F, 0.05F, 0.8F, 1.0F};
    material.double_sided = true;
    const auto material_handle = world.CreateMaterial(std::move(material));
    merlin::InstanceDescriptor instance;
    instance.mesh = mesh_handle;
    instance.material = material_handle;
    const auto instance_handle = world.CreateInstance(instance);

    merlin::GaussianDescriptor gaussian;
    gaussian.label = "red-splat";
    gaussian.positions = {{0.0F, 0.0F, 0.5F}, {0.55F, 0.55F, 0.6F}};
    gaussian.covariances = {
        {0.01F, 0.0F, 0.0F, 0.01F, 0.0F, 0.0001F},
        {0.001F, 0.0F, 0.0F, 0.001F, 0.0F, 0.0001F}};
    gaussian.opacities = {0.9F, 0.8F};
    gaussian.spherical_harmonics_coefficients = {
        {1.5F, -1.7F, -1.7F}, {0.0F, 0.0F, 1.0F}};
    const auto gaussian_handle = world.CreateGaussian(std::move(gaussian));

    merlin::extraction::SceneExtractor extractor;
    extractor.Apply(world, world.Commit());
    merlin::vulkan::RenderRequest request;
    request.snapshot = extractor.snapshot();
    request.width = 64;
    request.height = 64;
    request.shaders = shaders;
    request.products = {{merlin::Aov::Color, true},
        {merlin::Aov::Depth, true},
        {merlin::Aov::PrimId, true},
        {merlin::Aov::InstanceId, true}};
    request.gpu_driven_gaussian_preparation =
        merlin::vulkan::GpuDrivenGaussianPreparationMode::Require;
    request.gpu_driven_gaussian_sort =
        merlin::vulkan::GpuDrivenGaussianSortMode::Require;
    // These checks compare the GPU stages with the CPU reference, so the
    // GPU-sorted frames keep preparing it for validation.
    request.gaussian_cpu_reference_validation = true;

    const auto first = renderer->Resolve(renderer->Submit(request));
    Require(first.counters.gaussian_visible_count == 2,
        "prepared stream did not retain the visible Gaussians");
    Require(first.counters.gaussian_gpu_preparation_dispatch_count == 1,
        "GPU Gaussian preparation did not dispatch per resource");
    Require(first.counters.gaussian_gpu_preparation_candidate_count == 2 &&
                first.counters.gaussian_gpu_preparation_visible_count == 2,
        "GPU Gaussian preparation counters lost visible particles");
    Require(
        first.counters.gaussian_gpu_preparation_opacity_culled_count == 0 &&
            first.counters.gaussian_gpu_preparation_frustum_culled_count == 0 &&
            first.counters.gaussian_gpu_preparation_invalid_culled_count == 0,
        "GPU Gaussian preparation unexpectedly rejected a visible particle");
    RequireVerifiedSort(first, "GPU Gaussian sort diverged from the reference");
    // Two candidates need one low-word and four high-word passes over one
    // padded workgroup: keys, then histogram/scan/scatter per pass, then
    // verification.
    Require(first.counters.gaussian_gpu_sort_key_count == 256 &&
                first.counters.gaussian_gpu_sort_pass_count == 5 &&
                first.counters.gaussian_gpu_sort_dispatch_count == 17,
        "GPU Gaussian sort did not follow its bounded dispatch plan");
    if (renderer->capabilities().timestamp_queries) {
      Require(first.cpu_timings.gaussian_gpu_sort_ns != 0,
          "GPU Gaussian sort did not publish device timing");
    }
    Require(first.counters.gaussian_draw_count == 2,
        "Gaussian color and ID streams were not submitted as two draws");
    Require(first.counters.gaussian_upload_bytes == 104,
        "Gaussian GPU instance upload size drifted");
    Require(first.counters.gaussian_attribute_upload_bytes == 104,
        "persistent Gaussian attribute upload size drifted");
    Require(first.counters.gaussian_attribute_copy_range_count == 4,
        "initial Gaussian attributes were not split by source aspect");
    Require(first.counters.gaussian_attribute_generation_count == 1,
        "initial Gaussian residency generation was not published");
    Require(first.counters.upload_bytes >=
                first.counters.gaussian_upload_bytes,
        "Gaussian upload was not included in total upload telemetry");

    const auto center = PixelIndex(first, 32, 32);
    Require(Channel(first, 32, 32, 0) > 140,
        "Gaussian radiance did not reach the color AOV");
    Require(Channel(first, 32, 32, 0) > Channel(first, 32, 32, 2),
        "Gaussian alpha composition did not dominate the blue mesh");
    Require(Channel(first, 48, 32, 2) > Channel(first, 48, 32, 0),
        "Gaussian conservative quad leaked outside the ellipse");
    Require(first.depth.pixels.at(center) < 0.81F &&
                first.depth.pixels.at(center) > 0.79F,
        "transparent Gaussian unexpectedly replaced Mesh depth");
    Require(first.prim_id.pixels.at(center) ==
                static_cast<std::uint32_t>(gaussian_handle.value()),
        "Gaussian coverage did not write its resource prim ID");
    Require(first.instance_id.pixels.at(center) == 0,
        "Gaussian coverage did not write its particle index");
    const auto mesh_only = PixelIndex(first, 48, 32);
    Require(first.prim_id.pixels.at(mesh_only) ==
                static_cast<std::uint32_t>(mesh_handle.value()),
        "Gaussian ID writes escaped the contributing ellipse");
    Require(first.instance_id.pixels.at(mesh_only) ==
                static_cast<std::uint32_t>(instance_handle.value()),
        "Gaussian particle IDs replaced uncovered Mesh identity");

    const auto steady = renderer->Resolve(renderer->Submit(request));
    Require(steady.counters.gaussian_preparation_cache_hits == 1,
        "static Gaussian frame missed the CPU preparation cache");
    Require(steady.counters.gaussian_upload_bytes == 0,
        "static Gaussian frame re-uploaded its prepared stream");
    Require(steady.counters.gaussian_attribute_upload_bytes == 0,
        "static Gaussian frame re-uploaded persistent attributes");
    Require(steady.counters.gaussian_attribute_copy_range_count == 0,
        "static Gaussian frame recorded an attribute copy");
    Require(steady.counters.gaussian_attribute_generation_count == 0,
        "static Gaussian frame published a new residency generation");
    Require(steady.counters.allocation_count == 0,
        "static Gaussian frame allocated a native resource");
    Require(steady.counters.gaussian_draw_count == 2,
        "static Gaussian frame lost a procedural draw");
    Require(steady.counters.gaussian_gpu_preparation_dispatch_count == 1 &&
                steady.counters.gaussian_gpu_preparation_visible_count == 2,
        "static Gaussian frame lost GPU preparation evidence");
    RequireVerifiedSort(steady, "static Gaussian frame lost its GPU sort");

    auto trained_request = request;
    trained_request.gaussian_srgb_radiance = true;
    const auto trained = renderer->Resolve(renderer->Submit(trained_request));
    const auto delta = Compare(first, trained);
    Require(delta.depth_pixels == 0 && delta.prim_id_pixels == 0 &&
                delta.instance_id_pixels == 0 &&
                Channel(trained, 32, 32, 0) < Channel(first, 32, 32, 0),
        "sRGB setting must change only the splat color");
    for (std::uint32_t c = 0; c < 4; ++c)
      Require(Channel(trained, 48, 32, c) == Channel(first, 48, 32, c),
          "sRGB setting changed uncovered mesh color");

    // Sorted-stream raster draws the verified GPU order indirectly. It has to
    // reproduce the CPU-sorted reference image above and upload no prepared
    // stream from the CPU.
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
    const auto gpu_raster = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedSort(gpu_raster, "GPU raster frame lost its GPU sort");
    if (renderer->capabilities().timestamp_queries) {
      Require(gpu_raster.cpu_timings.gaussian_gpu_preparation_ns > 0 &&
                  gpu_raster.cpu_timings.gaussian_gpu_sort_ns > 0 &&
                  gpu_raster.cpu_timings.gaussian_raster_ns > 0,
          "selected GPU Gaussian stages did not retain timestamp spans");
    }
    Require(gpu_raster.counters.gaussian_gpu_raster_dispatch_count == 1 &&
                gpu_raster.counters.gaussian_gpu_raster_instance_count == 2 &&
                gpu_raster.counters.gaussian_gpu_raster_indirect_draw_count ==
                    2 &&
                gpu_raster.counters.gaussian_gpu_raster_fallback_count == 0,
        "GPU Gaussian raster did not draw the sorted stream indirectly");
    Require(gpu_raster.counters.gaussian_draw_count == 2,
        "GPU Gaussian raster lost the color or ID draw");
    Require(gpu_raster.counters.gaussian_upload_bytes == 0,
        "GPU Gaussian raster uploaded a CPU-prepared stream");
    const auto gpu_difference = Compare(first, gpu_raster);
    Report("sorted-stream raster vs CPU reference", gpu_difference);
    Require(gpu_difference.max_color_channel <= 1U,
        "GPU Gaussian raster color diverged from the CPU reference");
    Require(gpu_difference.depth_pixels == 0 &&
                gpu_difference.prim_id_pixels == 0 &&
                gpu_difference.instance_id_pixels == 0,
        "GPU Gaussian raster depth or IDs diverged from the CPU reference");
    const auto gpu_steady = renderer->Resolve(renderer->Submit(request));
    Require(gpu_steady.counters.allocation_count == 0 &&
                gpu_steady.counters.upload_bytes == 0,
        "static GPU Gaussian raster frame allocated or uploaded");
    Require(gpu_steady.counters.gaussian_gpu_raster_instance_count == 2,
        "static GPU Gaussian raster frame lost its instances");
    const auto steady_difference = Compare(gpu_raster, gpu_steady);
    Require(steady_difference.color_pixels == 0 &&
                steady_difference.prim_id_pixels == 0 &&
                steady_difference.instance_id_pixels == 0,
        "static GPU Gaussian raster frames are not deterministic");

    // Without validation a GPU-sorted frame skips the CPU reference
    // preparation and sort entirely and takes its counters from the GPU.
    request.gaussian_cpu_reference_validation = false;
    const auto unvalidated = renderer->Resolve(renderer->Submit(request));
    Require(unvalidated.counters.gaussian_cpu_preparation_skipped_count ==
                    1 &&
                unvalidated.counters.gaussian_preparation_cache_hits == 0 &&
                unvalidated.counters.gaussian_preparation_cache_misses == 0 &&
                unvalidated.cpu_timings.gaussian_preparation_ns == 0,
        "unvalidated GPU-sorted frame ran the CPU reference preparation");
    Require(unvalidated.counters.gaussian_candidate_count == 2 &&
                unvalidated.counters.gaussian_visible_count == 2 &&
                unvalidated.counters.gaussian_sorted_count == 2 &&
                unvalidated.counters.gaussian_gpu_sorted_count == 2 &&
                unvalidated.counters.gaussian_gpu_sort_reference_divergence_count ==
                    0,
        "unvalidated GPU-sorted frame lost its GPU particle counters");
    const auto unvalidated_difference = Compare(gpu_raster, unvalidated);
    Require(unvalidated_difference.color_pixels == 0 &&
                unvalidated_difference.prim_id_pixels == 0 &&
                unvalidated_difference.instance_id_pixels == 0,
        "skipping the CPU reference changed the GPU-sorted image");
    const auto original_snapshot = request.snapshot;
    auto moved_snapshot = std::make_shared<merlin::extraction::FrameSnapshot>(*original_snapshot);
    moved_snapshot->view.values[12] = -0.25F;
    request.snapshot = moved_snapshot;
    const auto moved_gpu = renderer->Resolve(renderer->Submit(request));
    Require(moved_gpu.counters.gaussian_cpu_preparation_skipped_count == 1 &&
                Compare(unvalidated, moved_gpu).color_pixels != 0,
        "unvalidated GPU frame did not draw the changed camera view");

    // A skipped GPU frame leaves the previous CPU cache keyed to its own
    // inputs. Returning to those inputs still hits, even after a GPU-only edit.
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Disabled;
    request.snapshot = original_snapshot;
    const auto cpu_again = renderer->Resolve(renderer->Submit(request));
    Require(cpu_again.counters.gaussian_preparation_cache_hits == 1 &&
                cpu_again.counters.gaussian_cpu_preparation_skipped_count == 0 &&
                cpu_again.cpu_timings.gaussian_preparation_ns == 0,
        "CPU-sorted frame did not reuse the matching reference stream");
    const auto cpu_difference = Compare(first, cpu_again);
    Require(cpu_difference.color_pixels == 0 && cpu_difference.depth_pixels == 0 &&
                cpu_difference.prim_id_pixels == 0 && cpu_difference.instance_id_pixels == 0,
        "CPU preparation reuse after skipped frames changed an AOV");

    request.snapshot = moved_snapshot;
    const auto moved_cpu = renderer->Resolve(renderer->Submit(request));
    Require(moved_cpu.counters.gaussian_preparation_cache_misses == 1 &&
                Compare(cpu_again, moved_cpu).color_pixels != 0,
        "CPU-sorted frame reused a stale stream after the camera edit");
    request.snapshot = original_snapshot;
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
    request.gaussian_cpu_reference_validation = true;

    // Tile binning groups the gathered stream into 16x16-pixel tiles and
    // verifies the grouping on the device. The sorted-stream draws still
    // produce the image, so every AOV must stay unchanged.
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Require;
    const auto tiled = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedSort(tiled, "tiled frame lost its GPU sort");
    RequireVerifiedTiles(tiled, "Gaussian tile binning failed verification");
    // A 64x64 viewport is a 4x4 grid, so one radix pass orders the tile
    // index. 256 padded records scan in one level and the 65536-pair default
    // capacity in two: count, scan, emit, then histogram, two scans, one
    // add, and scatter, then ranges and verification.
    Require(tiled.counters.gaussian_gpu_tile_count == 16 &&
                tiled.counters.gaussian_gpu_tile_pair_capacity == 65536 &&
                tiled.counters.gaussian_gpu_tile_sort_pass_count == 1 &&
                tiled.counters.gaussian_gpu_tile_dispatch_count == 10,
        "Gaussian tile binning did not follow its bounded dispatch plan");
    Require(tiled.counters.gaussian_gpu_tile_pair_count >= 2 &&
                tiled.counters.gaussian_gpu_tile_pair_overflow_count == 0 &&
                tiled.counters.gaussian_gpu_tile_occupied_count >= 1,
        "Gaussian tile binning lost the visible splats");
    if (renderer->capabilities().timestamp_queries) {
      Require(tiled.cpu_timings.gaussian_gpu_tile_ns != 0,
          "Gaussian tile binning did not publish device timing");
    }
    const auto tiled_difference = Compare(gpu_raster, tiled);
    Require(tiled_difference.color_pixels == 0 &&
                tiled_difference.depth_pixels == 0 &&
                tiled_difference.prim_id_pixels == 0 &&
                tiled_difference.instance_id_pixels == 0,
        "Gaussian tile binning changed the sorted-stream image");
    const auto tiled_steady = renderer->Resolve(renderer->Submit(request));
    Require(tiled_steady.counters.allocation_count == 0 &&
                tiled_steady.counters.upload_bytes == 0,
        "static tiled Gaussian frame allocated or uploaded");
    RequireVerifiedTiles(tiled_steady,
        "static tiled Gaussian frame failed verification");
    Require(tiled_steady.counters.gaussian_gpu_tile_pair_count ==
                tiled.counters.gaussian_gpu_tile_pair_count,
        "static tiled Gaussian frames are not deterministic");

    // Tile raster composites the verified ranges front to back in compute
    // and replaces the sorted-stream draws on the device. Blending once in
    // float instead of once per UNorm draw may move a channel by a rounding
    // step; depth and IDs must match the CPU reference exactly.
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
    const auto tile_raster = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedSort(tile_raster, "tile raster frame lost its GPU sort");
    RequireVerifiedTiles(tile_raster,
        "tile raster frame failed binning verification");
    // One selection thread, then one workgroup per tile after the render
    // pass.
    Require(tile_raster.counters.gaussian_gpu_tile_raster_dispatch_count ==
                    2 &&
                tile_raster.counters.gaussian_gpu_tile_raster_frame_count ==
                    1 &&
                tile_raster.counters
                        .gaussian_gpu_tile_raster_overflow_fallback_count ==
                    0 &&
                tile_raster.counters.gaussian_gpu_tile_raster_fallback_count ==
                    0 &&
                tile_raster.counters.gaussian_gpu_raster_instance_count == 2,
        "Gaussian tile raster did not replace the sorted-stream draws");
    const auto tile_raster_difference = Compare(first, tile_raster);
    Report("tile raster vs CPU reference", tile_raster_difference);
    Require(tile_raster_difference.max_color_channel <= 1U,
        "Gaussian tile raster color diverged from the CPU reference");
    Require(tile_raster_difference.depth_pixels == 0 &&
                tile_raster_difference.prim_id_pixels == 0 &&
                tile_raster_difference.instance_id_pixels == 0,
        "Gaussian tile raster depth or IDs diverged from the CPU reference");
    if (renderer->capabilities().timestamp_queries) {
      Require(tile_raster.cpu_timings.gaussian_raster_ns != 0,
          "Gaussian tile raster did not publish device timing");
    }
    const auto tile_raster_steady =
        renderer->Resolve(renderer->Submit(request));
    Require(tile_raster_steady.counters.allocation_count == 0 &&
                tile_raster_steady.counters.upload_bytes == 0,
        "static tile raster frame allocated or uploaded");
    const auto tile_raster_steady_difference =
        Compare(tile_raster, tile_raster_steady);
    Require(tile_raster_steady_difference.color_pixels == 0 &&
                tile_raster_steady_difference.prim_id_pixels == 0 &&
                tile_raster_steady_difference.instance_id_pixels == 0,
        "static tile raster frames are not deterministic");

    // Tile raster composites the tile ranges, so it falls back to the
    // sorted-stream draws without binning when preferred and cannot be
    // required alone.
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Disabled;
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Prefer;
    const auto tile_raster_fallback =
        renderer->Resolve(renderer->Submit(request));
    Require(tile_raster_fallback.counters
                        .gaussian_gpu_tile_raster_fallback_count == 1 &&
                tile_raster_fallback.counters
                        .gaussian_gpu_tile_raster_dispatch_count == 0 &&
                tile_raster_fallback.counters
                        .gaussian_gpu_tile_raster_frame_count == 0,
        "preferred Gaussian tile raster ran without tile binning");
    const auto tile_raster_fallback_difference =
        Compare(gpu_raster, tile_raster_fallback);
    Require(tile_raster_fallback_difference.color_pixels == 0 &&
                tile_raster_fallback_difference.prim_id_pixels == 0 &&
                tile_raster_fallback_difference.instance_id_pixels == 0,
        "Gaussian tile raster fallback changed the sorted-stream image");
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::Unsupported),
        "required Gaussian tile raster accepted an unbinned frame");
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Require;

    // Missing tile raster artifacts keep the binning and fall back only the
    // raster when preferred, and fail the frame when required.
    request.shaders.gaussian_tile_raster_directory =
        shader_dir / "missing-tile-raster";
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::InvalidRequest),
        "required Gaussian tile raster accepted missing artifacts");
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Prefer;
    const auto tile_raster_artifact_fallback =
        renderer->Resolve(renderer->Submit(request));
    RequireVerifiedTiles(tile_raster_artifact_fallback,
        "missing tile raster artifacts disturbed tile binning");
    Require(tile_raster_artifact_fallback.counters
                        .gaussian_gpu_tile_raster_fallback_count == 1 &&
                tile_raster_artifact_fallback.counters
                        .gaussian_gpu_tile_raster_dispatch_count == 0 &&
                tile_raster_artifact_fallback.counters
                        .gaussian_gpu_tile_dispatch_count == 10,
        "missing Gaussian tile raster artifacts did not fall back "
        "independently");
    Require(Compare(gpu_raster, tile_raster_artifact_fallback).color_pixels ==
                0,
        "missing tile raster artifacts changed the sorted-stream image");
    request.shaders.gaussian_tile_raster_directory.clear();
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Disabled;

    // Tile binning consumes the gathered stream, so it falls back without
    // sorted-stream raster when preferred and cannot be required alone.
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Disabled;
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Prefer;
    const auto tile_fallback = renderer->Resolve(renderer->Submit(request));
    Require(tile_fallback.counters.gaussian_gpu_tile_fallback_count == 1 &&
                tile_fallback.counters.gaussian_gpu_tile_dispatch_count == 0,
        "preferred Gaussian tile binning ran without sorted-stream raster");
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Require;
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::Unsupported),
        "required Gaussian tile binning accepted a CPU-sorted frame");
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Require;

    // Missing tile artifacts keep sorted-stream raster and fall back only
    // the binning when preferred, and fail the frame when required.
    request.shaders.gaussian_tile_directory = shader_dir / "missing-tiles";
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::InvalidRequest),
        "required Gaussian tile binning accepted missing artifacts");
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Prefer;
    const auto artifact_fallback =
        renderer->Resolve(renderer->Submit(request));
    Require(artifact_fallback.counters.gaussian_gpu_tile_fallback_count ==
                    1 &&
                artifact_fallback.counters.gaussian_gpu_tile_dispatch_count ==
                    0 &&
                artifact_fallback.counters
                        .gaussian_gpu_raster_instance_count == 2,
        "missing Gaussian tile artifacts did not fall back independently");
    request.shaders.gaussian_tile_directory.clear();
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Disabled;

    // The raster consumes the GPU-sorted stream, so it falls back without the
    // sort when preferred and cannot be required alone.
    request.gpu_driven_gaussian_sort =
        merlin::vulkan::GpuDrivenGaussianSortMode::Disabled;
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Prefer;
    const auto raster_fallback = renderer->Resolve(renderer->Submit(request));
    Require(raster_fallback.counters.gaussian_gpu_raster_fallback_count == 1 &&
                raster_fallback.counters.gaussian_gpu_raster_dispatch_count ==
                    0 &&
                raster_fallback.counters
                        .gaussian_gpu_raster_indirect_draw_count == 0 &&
                raster_fallback.counters.gaussian_draw_count == 2,
        "preferred GPU Gaussian raster did not retain the CPU-sorted draws");
    Require(Compare(first, raster_fallback).color_pixels == 0,
        "GPU Gaussian raster fallback changed the reference image");
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::Unsupported),
        "required Gaussian raster accepted a CPU-sorted frame");
    request.gpu_driven_gaussian_sort =
        merlin::vulkan::GpuDrivenGaussianSortMode::Require;

    // A missing gather artifact keeps the sort and falls back only the raster
    // when preferred, and fails the frame when required.
    request.shaders.gaussian_raster_gather_compute =
        shader_dir / "missing-gaussian-raster-gather.comp.spv";
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::InvalidRequest),
        "required Gaussian raster accepted a missing gather artifact");
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Prefer;
    const auto gather_fallback = renderer->Resolve(renderer->Submit(request));
    Require(gather_fallback.counters.gaussian_gpu_raster_fallback_count == 1 &&
                gather_fallback.counters.gaussian_gpu_raster_dispatch_count ==
                    0 &&
                gather_fallback.counters.gaussian_draw_count == 2,
        "missing Gaussian raster gather did not fall back independently");
    RequireVerifiedSort(gather_fallback,
        "missing Gaussian raster gather disturbed the GPU sort");
    request.shaders.gaussian_raster_gather_compute.clear();
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Disabled;

    request.gpu_driven_gaussian_preparation =
        merlin::vulkan::GpuDrivenGaussianPreparationMode::Prefer;
    request.gpu_driven_gaussian_sort =
        merlin::vulkan::GpuDrivenGaussianSortMode::Prefer;
    request.shaders.gaussian_prepare_compute =
        shader_dir / "missing-gaussian-prepare.comp.spv";
    const auto fallback = renderer->Resolve(renderer->Submit(request));
    Require(fallback.counters.gaussian_gpu_preparation_fallback_count == 1 &&
                fallback.counters.gaussian_gpu_preparation_dispatch_count == 0,
        "preferred GPU Gaussian preparation did not retain CPU fallback");
    Require(fallback.counters.gaussian_gpu_sort_fallback_count == 1 &&
                fallback.counters.gaussian_gpu_sort_dispatch_count == 0 &&
                fallback.cpu_timings.gaussian_gpu_sort_ns == 0,
        "preferred GPU Gaussian sort ran without GPU preparation");
    Require(fallback.counters.gaussian_visible_count == 2 &&
                fallback.counters.gaussian_draw_count == 2,
        "GPU Gaussian preparation fallback lost the reference raster");
    request.shaders.gaussian_prepare_compute.clear();
    request.gpu_driven_gaussian_preparation =
        merlin::vulkan::GpuDrivenGaussianPreparationMode::Require;

    // A missing sort artifact keeps GPU preparation and falls back only the
    // sort when preferred, and fails the frame when required.
    request.shaders.gaussian_sort_directory =
        shader_dir / "missing-gaussian-sort";
    const auto sort_fallback = renderer->Resolve(renderer->Submit(request));
    Require(sort_fallback.counters.gaussian_gpu_sort_fallback_count == 1 &&
                sort_fallback.counters.gaussian_gpu_sort_dispatch_count == 0 &&
                sort_fallback.counters.gaussian_gpu_preparation_dispatch_count ==
                    1,
        "missing Gaussian sort artifacts did not fall back independently");
    Require(sort_fallback.cpu_timings.gaussian_gpu_sort_ns == 0,
        "missing GPU Gaussian sort artifacts retained a device timing");
    request.gpu_driven_gaussian_sort =
        merlin::vulkan::GpuDrivenGaussianSortMode::Require;
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::InvalidRequest),
        "required Gaussian sort accepted missing artifacts");
    request.shaders.gaussian_sort_directory.clear();
    // The sort consumes GPU-prepared records, so it cannot be required alone.
    request.gpu_driven_gaussian_preparation =
        merlin::vulkan::GpuDrivenGaussianPreparationMode::Disabled;
    Require(ThrowsRendererError(
                [&] { (void)renderer->Submit(request); },
                merlin::vulkan::RendererErrorCode::Unsupported),
        "required Gaussian sort accepted a CPU-prepared frame");
    request.gpu_driven_gaussian_preparation =
        merlin::vulkan::GpuDrivenGaussianPreparationMode::Require;

    // The Gaussian vertex artifact is itself optional, so an omitted compute
    // artifact must resolve beside the packaged artifact that vertex path
    // resolves to rather than beside an empty path.
    const auto authored_gaussian_vertex = request.shaders.gaussian_vertex;
    request.shaders.gaussian_vertex.clear();
    const auto resolved = renderer->Resolve(renderer->Submit(request));
    Require(resolved.counters.gaussian_gpu_preparation_dispatch_count == 1 &&
                resolved.counters.gaussian_gpu_preparation_fallback_count == 0,
        "omitted Gaussian artifacts did not resolve the packaged compute "
        "artifact");
    RequireVerifiedSort(resolved,
        "omitted Gaussian artifacts did not resolve the "
        "packaged sort kernels");
    request.shaders.gaussian_vertex = authored_gaussian_vertex;

    // Z depth and camera distance are incomparable key domains, so a frame
    // authoring both re-keys every visible resource to Z depth. The GPU
    // dispatch has to adopt that same frame-wide policy: per-record authored
    // modes would feed the later global sort two different key domains.
    auto distance_descriptor = world.Get(gaussian_handle);
    distance_descriptor.label = "distance-sorted-splat";
    distance_descriptor.sorting_mode =
        merlin::GaussianSortingMode::CameraDistance;
    const auto distance_gaussian =
        world.CreateGaussian(std::move(distance_descriptor));
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto mixed_sorting = renderer->Resolve(renderer->Submit(request));
    Require(mixed_sorting.counters.gaussian_sorting_policy_fallback_count == 2,
        "mixed authored sorting policy was not diagnosed per resource");
    Require(mixed_sorting.counters.gaussian_gpu_preparation_dispatch_count == 2,
        "mixed sorting policy suppressed a GPU preparation dispatch");
    Require(mixed_sorting.counters.gaussian_gpu_preparation_visible_count ==
                mixed_sorting.counters.gaussian_visible_count,
        "mixed sorting policy diverged from the CPU reference partition");
    // Both resources share key domains and tie on depth; ascending resource
    // identity has to break those ties exactly as the CPU reference does.
    RequireVerifiedSort(mixed_sorting,
        "mixed sorting policy diverged from the reference "
        "order");
    world.Remove(distance_gaussian);
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();

    auto secondary_descriptor = world.Get(gaussian_handle);
    secondary_descriptor.label = "fully-culled-splat";
    secondary_descriptor.positions.resize(1);
    secondary_descriptor.covariances.resize(1);
    secondary_descriptor.opacities = {0.0F};
    secondary_descriptor.spherical_harmonics_coefficients.resize(1);
    const auto secondary_gaussian =
        world.CreateGaussian(std::move(secondary_descriptor));
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto multiple_resources =
        renderer->Resolve(renderer->Submit(request));
    Require(
        multiple_resources.counters.gaussian_gpu_preparation_dispatch_count ==
                2 &&
            multiple_resources.counters
                    .gaussian_gpu_preparation_candidate_count == 3 &&
            multiple_resources.counters.gaussian_gpu_preparation_visible_count ==
                2 &&
            multiple_resources.counters
                    .gaussian_gpu_preparation_opacity_culled_count == 1,
        "per-resource GPU Gaussian dispatch did not preserve partitions");
    RequireVerifiedSort(multiple_resources,
        "a fully culled resource disturbed the GPU sort");
    world.Remove(secondary_gaussian);
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();

    auto edited = world.Get(gaussian_handle);
    edited.spherical_harmonics_coefficients[1] = {0.0F, 1.0F, 0.0F};
    world.UpdateGaussian(
        gaussian_handle, std::move(edited),
        merlin::ChangeAspect::GaussianRadiance,
        std::vector<merlin::ElementRange>{{1, 1}});
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto partial = renderer->Resolve(renderer->Submit(request));
    Require(partial.counters.gaussian_upload_bytes == 52,
        "single-particle edit did not use a changed-range GPU upload");
    Require(partial.counters.gaussian_attribute_upload_bytes == 12,
        "single-particle SH edit did not retain raw range-only upload");
    Require(partial.counters.gaussian_attribute_copy_range_count == 1,
        "single-particle SH edit recorded more than one raw range");
    Require(partial.counters.gaussian_attribute_generation_count == 1,
        "single-particle edit did not advance residency generation");
    Require(partial.counters.gaussian_draw_count == 2,
        "partially updated Gaussian stream lost a procedural draw");

    edited = world.Get(gaussian_handle);
    edited.opacities[0] = 0.7F;
    world.UpdateGaussian(
        gaussian_handle, std::move(edited),
        merlin::ChangeAspect::GaussianOpacity,
        std::vector<merlin::ElementRange>{{0, 1}});
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto opacity = renderer->Resolve(renderer->Submit(request));
    Require(opacity.counters.gaussian_attribute_upload_bytes == sizeof(float),
        "single-particle opacity edit did not upload one raw scalar");
    Require(opacity.counters.gaussian_attribute_copy_range_count == 1,
        "single-particle opacity edit recorded extra raw ranges");

    edited = world.Get(gaussian_handle);
    edited.transform.values[12] = 0.05F;
    world.UpdateGaussian(gaussian_handle, std::move(edited),
        merlin::ChangeAspect::Transform);
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto transformed = renderer->Resolve(renderer->Submit(request));
    Require(transformed.counters.gaussian_attribute_upload_bytes == 0,
        "transform-only Gaussian edit re-uploaded source attributes");
    Require(transformed.counters.gaussian_attribute_generation_count == 1,
        "transform-only Gaussian edit did not advance record generation");

    edited = world.Get(gaussian_handle);
    edited.visible = false;
    world.UpdateGaussian(gaussian_handle, std::move(edited),
        merlin::ChangeAspect::Visibility);
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto hidden = renderer->Resolve(renderer->Submit(request));
    Require(hidden.counters.gaussian_visible_count == 0,
        "hidden Gaussian resource still reached the prepared stream");
    Require(hidden.counters.gaussian_gpu_preparation_dispatch_count == 0 &&
                hidden.counters.gaussian_gpu_preparation_candidate_count == 0,
        "hidden Gaussian resource still reached GPU preparation");
    Require(hidden.counters.gaussian_attribute_upload_bytes == 0,
        "visibility-only Gaussian edit re-uploaded source attributes");
    Require(hidden.counters.gaussian_attribute_generation_count == 1,
        "visibility-only Gaussian edit did not advance record generation");
    // Enough candidates for several sort workgroups, a two-level scan, and
    // two low-word passes. Three shared depths per resource make most keys
    // tie, so the order also proves the resource/particle tie break. This
    // runs last because it replaces the frame's prepared instance stream.
    std::vector<merlin::GaussianHandle> scale_gaussians;
    for (const std::uint32_t count : {2500U, 700U}) {
      merlin::GaussianDescriptor scale;
      scale.label = "sort-scale-splats";
      for (std::uint32_t particle = 0; particle < count; ++particle) {
        const auto column = static_cast<float>(particle % 50U);
        const auto row = static_cast<float>((particle / 50U) % 50U);
        scale.positions.push_back({-0.6F + column * 0.024F,
            -0.6F + row * 0.024F,
            0.3F + 0.2F * static_cast<float>(
                              (particle * 7U) % 3U)});
        scale.covariances.push_back(
            {0.0001F, 0.0F, 0.0F, 0.0001F, 0.0F, 0.0001F});
        scale.opacities.push_back(0.5F);
        scale.spherical_harmonics_coefficients.push_back(
            {0.2F, 0.4F, 0.6F});
      }
      scale_gaussians.push_back(world.CreateGaussian(std::move(scale)));
    }
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();
    const auto scaled = renderer->Resolve(renderer->Submit(request));
    Require(scaled.counters.gaussian_gpu_preparation_visible_count == 3200,
        "sort-scale fixture lost visible Gaussians");
    RequireVerifiedSort(scaled, "multi-workgroup GPU sort diverged");
    // 3200 candidates pad to 3328 keys: 13 workgroups, a two-level scan, and
    // two low-word passes. Each of six passes records histogram, two scans,
    // one add, and scatter between two key segments and one verification.
    Require(scaled.counters.gaussian_gpu_sort_key_count == 3328 &&
                scaled.counters.gaussian_gpu_sort_pass_count == 6 &&
                scaled.counters.gaussian_gpu_sort_dispatch_count == 33,
        "multi-workgroup GPU sort did not follow its dispatch plan");
    // Thousands of overlapping splats that tie on depth make the composite
    // order-sensitive, so the indirect raster must follow the reference order
    // across workgroups, resources, and ties.
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
    const auto scaled_raster = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedSort(scaled_raster, "scaled GPU raster lost its GPU sort");
    Require(scaled_raster.counters.gaussian_gpu_raster_instance_count ==
                    3200 &&
                scaled_raster.counters.gaussian_upload_bytes == 0,
        "scaled GPU raster did not draw every sorted record");
    const auto scaled_difference = Compare(scaled, scaled_raster);
    Report("scaled sorted-stream raster vs CPU reference", scaled_difference);
    Require(scaled_difference.max_color_channel <= 1U,
        "scaled GPU raster color diverged from the CPU reference");
    Require(scaled_difference.depth_pixels == 0 &&
                scaled_difference.prim_id_pixels == 0 &&
                scaled_difference.instance_id_pixels == 0,
        "scaled GPU raster depth or IDs diverged from the CPU reference");

    CheckStreamReuse(*renderer, request, original_snapshot, scale_gaussians.front().value());

    // Thousands of overlapping splats spread pairs over every tile. 3328
    // padded records scan in two levels, which adds one scan and one add to
    // the small-fixture plan.
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Require;
    const auto scaled_tiles = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedTiles(scaled_tiles, "scaled tile binning failed");
    Require(scaled_tiles.counters.gaussian_gpu_tile_dispatch_count == 12 &&
                scaled_tiles.counters.gaussian_gpu_tile_pair_overflow_count ==
                    0 &&
                scaled_tiles.counters.gaussian_gpu_tile_max_pair_count > 1,
        "scaled tile binning did not group overlapping splats");
    Require(Compare(scaled_raster, scaled_tiles).color_pixels == 0,
        "scaled tile binning changed the sorted-stream image");
    std::cout << "scaled tile binning: "
              << scaled_tiles.counters.gaussian_gpu_tile_pair_count
              << " pairs over "
              << scaled_tiles.counters.gaussian_gpu_tile_occupied_count
              << " tiles, at most "
              << scaled_tiles.counters.gaussian_gpu_tile_max_pair_count
              << " per tile\n";

    // Hundreds of overlapping, depth-tied splats per tile make the composite
    // order-sensitive and span several workgroup batches. Front-to-back
    // accumulation rounds once instead of once per layer, and early
    // termination drops what is left below a quarter step, so color may move
    // by a few rounding steps. The procedural quads interpolate offsets from
    // subpixel-snapped corners while compute evaluates the exact offset, so a
    // pixel on a splat's cutoff rim may keep a depth-tied neighbor's particle
    // index; depth and primId stay exact and rim flips stay rare. On the
    // development GPU the scaled and wide deltas are symmetric rounding noise
    // with a maximum of 2 and 4 steps; 6 leaves room for other rasterizers.
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
    const auto scaled_tile_raster =
        renderer->Resolve(renderer->Submit(request));
    RequireVerifiedTiles(scaled_tile_raster, "scaled tile raster binning failed");
    Require(scaled_tile_raster.counters.gaussian_gpu_tile_raster_frame_count ==
                    1 &&
                scaled_tile_raster.counters
                        .gaussian_gpu_tile_raster_dispatch_count == 2,
        "scaled tile raster did not replace the sorted-stream draws");
    const auto scaled_tile_raster_difference =
        Compare(scaled, scaled_tile_raster);
    Report("scaled tile raster vs CPU reference",
        scaled_tile_raster_difference);
    Require(scaled_tile_raster_difference.max_color_channel <= 6U,
        "scaled tile raster color diverged from the CPU reference");
    Require(scaled_tile_raster_difference.depth_pixels == 0 &&
                scaled_tile_raster_difference.prim_id_pixels == 0 &&
                scaled_tile_raster_difference.instance_id_pixels * 100U <=
                    scaled.instance_id.pixels.size(),
        "scaled tile raster depth or IDs diverged from the CPU reference");

    // A capacity below the requested pairs stores the record-major prefix,
    // reports the rest as overflow, and still verifies against the reference
    // replay of the same truncation. Tile raster then leaves the frame to the
    // sorted-stream draws on the device, so no splat leaves the image.
    request.gaussian_tile_pair_capacity = 256;
    const auto overflowed = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedTiles(overflowed, "overflowing tile binning failed");
    Require(overflowed.counters
                        .gaussian_gpu_tile_raster_overflow_fallback_count ==
                    1 &&
                overflowed.counters.gaussian_gpu_tile_raster_frame_count == 0,
        "overflowing tile binning did not keep the sorted-stream draws");
    Require(overflowed.counters.gaussian_gpu_tile_pair_capacity == 256 &&
                overflowed.counters.gaussian_gpu_tile_pair_count == 256 &&
                overflowed.counters.gaussian_gpu_tile_requested_pair_count ==
                    scaled_tiles.counters
                        .gaussian_gpu_tile_requested_pair_count &&
                overflowed.counters.gaussian_gpu_tile_pair_overflow_count ==
                    scaled_tiles.counters.gaussian_gpu_tile_pair_count - 256,
        "tile pair overflow was not bounded and reported");
    const auto overflow_difference = Compare(scaled_raster, overflowed);
    Require(overflow_difference.color_pixels == 0 &&
                overflow_difference.prim_id_pixels == 0 &&
                overflow_difference.instance_id_pixels == 0,
        "tile pair overflow changed the sorted-stream image");
    request.gaussian_tile_pair_capacity = 0;

    // 320x240 is a 20x15 grid whose tile indices need two radix passes, and
    // whose sorted-stream image is the reference for tile raster there.
    request.width = 320;
    request.height = 240;
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Disabled;
    const auto wide_tiles = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedSort(wide_tiles, "wide tiled frame lost its GPU sort");
    RequireVerifiedTiles(wide_tiles, "multi-pass tile binning failed");
    Require(wide_tiles.counters.gaussian_gpu_tile_count == 300 &&
                wide_tiles.counters.gaussian_gpu_tile_sort_pass_count == 2 &&
                wide_tiles.counters.gaussian_gpu_tile_dispatch_count == 17 &&
                wide_tiles.counters.gaussian_gpu_tile_occupied_count > 16,
        "multi-pass tile binning did not follow its dispatch plan");
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
    const auto wide_tile_raster = renderer->Resolve(renderer->Submit(request));
    RequireVerifiedTiles(wide_tile_raster, "wide tile raster binning failed");
    Require(wide_tile_raster.counters.gaussian_gpu_tile_raster_frame_count ==
                1,
        "wide tile raster did not replace the sorted-stream draws");
    const auto wide_tile_raster_difference =
        Compare(wide_tiles, wide_tile_raster);
    Report("wide tile raster vs sorted-stream raster",
        wide_tile_raster_difference);
    Require(wide_tile_raster_difference.max_color_channel <= 6U &&
                wide_tile_raster_difference.depth_pixels == 0 &&
                wide_tile_raster_difference.prim_id_pixels == 0 &&
                wide_tile_raster_difference.instance_id_pixels * 100U <=
                    wide_tiles.instance_id.pixels.size(),
        "wide tile raster diverged from the sorted-stream raster");
    request.gpu_driven_gaussian_tile_raster =
        merlin::vulkan::GpuDrivenGaussianTileRasterMode::Disabled;
    request.width = 64;
    request.height = 64;
    request.gpu_driven_gaussian_tiles =
        merlin::vulkan::GpuDrivenGaussianTileMode::Disabled;
    request.gpu_driven_gaussian_raster =
        merlin::vulkan::GpuDrivenGaussianRasterMode::Disabled;
    for (const auto handle : scale_gaussians) {
      world.Remove(handle);
    }
    extractor.Apply(world, world.Commit());
    request.snapshot = extractor.snapshot();

    enum class Raster { Cpu, Sorted, Tiled };
    for (const auto raster : {Raster::Cpu, Raster::Sorted, Raster::Tiled}) {
      merlin::tests::VerifyForwardGaussianComposition([&](auto snapshot) {
        merlin::vulkan::RenderRequest mixed;
        mixed.snapshot = std::move(snapshot);
        mixed.width = mixed.height = 64;
        mixed.shaders = shaders;
        mixed.clear_color = {0, 0, 0, 0};
        mixed.products = request.products;
        const bool gpu = raster != Raster::Cpu && !mixed.snapshot->gaussians.empty();
        if (gpu) {
          mixed.gpu_driven_gaussian_preparation = merlin::vulkan::GpuDrivenGaussianPreparationMode::Require;
          mixed.gpu_driven_gaussian_sort = merlin::vulkan::GpuDrivenGaussianSortMode::Require;
          mixed.gpu_driven_gaussian_raster = merlin::vulkan::GpuDrivenGaussianRasterMode::Require;
        }
        if (gpu && raster == Raster::Tiled) {
          mixed.gpu_driven_gaussian_tiles = merlin::vulkan::GpuDrivenGaussianTileMode::Require;
          mixed.gpu_driven_gaussian_tile_raster = merlin::vulkan::GpuDrivenGaussianTileRasterMode::Require;
        }
        auto image = renderer->Resolve(renderer->Submit(mixed));
        Require(!gpu || (raster == Raster::Tiled
                    ? image.counters.gaussian_gpu_tile_raster_frame_count == 1
                    : image.counters.gaussian_gpu_raster_indirect_draw_count == 2),
            "Gaussian transparency fixture did not select the requested raster path");
        return image;
      });
    }
    Require(renderer->statistics().validation_messages == 0,
        "Gaussian rasterization produced Vulkan validation diagnostics");
  } catch (const std::exception& error) {
    std::cerr << "failure: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
