#include <merlin/vulkan/shader_abi.hpp>

#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

std::string Read(const std::filesystem::path& path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    throw std::runtime_error("cannot read shader contract input: " +
                             path.string());
  }
  return {std::istreambuf_iterator<char>(stream),
      std::istreambuf_iterator<char>()};
}

std::string CompactJson(std::string_view text) {
  std::string compact;
  compact.reserve(text.size());
  bool in_string{};
  bool escaped{};
  for (const char character : text) {
    if (in_string) {
      compact.push_back(character);
      if (escaped) {
        escaped = false;
      } else if (character == '\\') {
        escaped = true;
      } else if (character == '"') {
        in_string = false;
      }
    } else if (character == '"') {
      in_string = true;
      compact.push_back(character);
    } else if (!std::isspace(static_cast<unsigned char>(character))) {
      compact.push_back(character);
    }
  }
  return compact;
}

void Require(bool condition, std::string_view message) {
  if (!condition) {
    throw std::runtime_error(std::string(message));
  }
}

void RequireContains(std::string_view text, std::string_view expected,
    std::string_view diagnostic) {
  Require(text.find(expected) != std::string_view::npos, diagnostic);
}

void RequireField(std::string_view json, std::string_view name,
    std::size_t offset, std::size_t size, std::size_t max_field_length = 700) {
  const std::string field = "\"name\":\"" + std::string(name) + "\"";
  const std::string binding =
      "\"binding\":{\"kind\":\"uniform\",\"offset\":" +
      std::to_string(offset) + ",\"size\":" + std::to_string(size);
  auto position = json.find(field);
  while (position != std::string_view::npos) {
    const auto binding_position = json.find(binding, position);
    if (binding_position != std::string_view::npos &&
        binding_position - position < max_field_length) {
      return;
    }
    position = json.find(field, position + field.size());
  }
  throw std::runtime_error("Slang reflection mismatch for field " +
                           std::string(name) + " at offset " +
                           std::to_string(offset));
}

void RequireCommonAbi(std::string_view json) {
  RequireContains(json, "\"name\":\"DrawConstants\"",
      "DrawConstants is absent from Slang reflection");
  RequireContains(json,
      "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}",
      "DrawConstants is not a push constant buffer");
  RequireField(json, "model_view_projection", 0, 64);
  RequireField(json, "normal_matrix_column0", 64, 16);
  RequireField(json, "normal_matrix_column1", 80, 16);
  RequireField(json, "normal_matrix_column2", 96, 16);
  RequireField(json, "feature_mask", 112, 4);
  RequireField(json, "prim_id", 116, 4);
  RequireField(json, "instance_id", 120, 4);
  RequireField(json, "texture_index", 124, 4);
  RequireField(json, "base_color", 0, 16);
  RequireField(json, "light_direction_intensity", 16, 16);
  RequireField(json, "light_color_alpha_cutoff", 32, 16);
  RequireField(json, "diffuse_environment", 48, 144);
  RequireField(json, "output_transform", 192, 16);
  RequireField(json, "surface_policy", 208, 16);
  RequireField(json, "normal_map", 224, 16);
  RequireField(json, "normal_map_resource", 240, 16);
  RequireField(json, "surface_factors", 560, 16);
  RequireField(json, "scalar_texture_resources", 576, 16);
  RequireField(json, "clip_to_view_direction", 592, 48);
  RequireField(json, "specular_environment_scale", 640, 16);
  RequireField(json, "emissive_radiance", 656, 16);
  RequireField(json, "emissive_opacity_texture_resources", 672, 16);
  RequireField(json, "specular_factors", 688, 16);
  RequireField(json, "transmission_factors", 704, 16);
  RequireField(json, "clip_to_world", 720, 64);
  RequireField(json, "spot_light_cones", 784, 128);
  RequireField(json, "spot_light_inner_angles", 912, 32);
  RequireField(json, "world_to_shadow", 944, 64);
  RequireField(json, "shadow_parameters", 1008, 16);
  RequireField(json, "area_lights", 1024, 384, 1000);
  RequireField(json, "half_width", 0, 16);
  RequireField(json, "half_height", 16, 16);
  RequireField(json, "emission_normal", 32, 16);
  RequireField(json, "light_policy", 256, 16);
  RequireField(json, "additional_light_directions", 272, 112);
  RequireField(json, "additional_light_colors", 384, 112);
  RequireField(json, "world_to_environment", 496, 64);
}

void RequireBinding(std::string_view json, std::string_view name,
    std::string_view binding) {
  const auto parameter =
      json.find("\"name\":\"" + std::string(name) + "\"");
  Require(parameter != std::string_view::npos,
      "resource is absent from Slang reflection");
  const auto reflected = json.find(binding, parameter);
  Require(reflected != std::string_view::npos && reflected - parameter < 180,
      "Slang resource set/binding mismatch");
}

// Every manifest reference is resolved relative to the package directory, so a
// value carrying a separator or a drive letter means a build path leaked.
void RequireBareFilenames(const std::string& json, std::string_view field) {
  const std::string key = "\"" + std::string(field) + "\":\"";
  std::size_t position = json.find(key);
  std::size_t seen{};
  while (position != std::string::npos) {
    const auto start = position + key.size();
    const auto end = json.find('"', start);
    Require(end != std::string::npos, "manifest JSON is truncated");
    const auto value = json.substr(start, end - start);
    Require(value.find('/') == std::string::npos &&
                value.find('\\') == std::string::npos &&
                value.find(':') == std::string::npos,
        "manifest field " + std::string(field) +
            " is not a bare filename: " + value);
    ++seen;
    position = json.find(key, end);
  }
  Require(seen > 0, "manifest has no \"" + std::string(field) + "\" field");
}

std::size_t CountRegex(const std::string& text, const std::regex& pattern) {
  return static_cast<std::size_t>(
      std::distance(std::sregex_iterator(text.begin(), text.end(), pattern),
          std::sregex_iterator()));
}

} // namespace

int main(int argc, char** argv) {
  try {
    if (argc != 31) {
      throw std::runtime_error(
          "usage: shader-abi-test conventional.vert.json conventional.frag.json "
          "bindless.vert.json bindless.frag.json gpu-scene.vert.json "
          "gpu-scene.frag.json gpu-driven.comp.json gpu-driven.vert.json "
          "gpu-driven.frag.json gaussian-prepare.comp.json "
          "gaussian-sort-keys.comp.json gaussian-sort-histogram.comp.json "
          "gaussian-sort-scan.comp.json gaussian-sort-scan-add.comp.json "
          "gaussian-sort-scatter.comp.json gaussian-sort-verify.comp.json "
          "gaussian-raster-gather.comp.json gaussian-tile-count.comp.json "
          "gaussian-tile-emit.comp.json gaussian-tile-ranges.comp.json "
          "gaussian-tile-verify.comp.json "
          "gaussian-tile-raster-select.comp.json "
          "gaussian-tile-raster.comp.json gaussian.vert.json "
          "gaussian-id.vert.json gaussian.frag.json gaussian-id.frag.json "
          "metal.vert.json "
          "metal.frag.json manifest.json");
    }

    const auto conventional_vertex = CompactJson(Read(argv[1]));
    const auto conventional_fragment = CompactJson(Read(argv[2]));
    const auto bindless_vertex = CompactJson(Read(argv[3]));
    const auto bindless_fragment = CompactJson(Read(argv[4]));
    const auto gpu_scene_vertex = CompactJson(Read(argv[5]));
    const auto gpu_scene_fragment = CompactJson(Read(argv[6]));
    const auto gpu_driven_compute = CompactJson(Read(argv[7]));
    const auto gpu_driven_vertex = CompactJson(Read(argv[8]));
    const auto gpu_driven_fragment = CompactJson(Read(argv[9]));
    const auto gaussian_prepare_compute = CompactJson(Read(argv[10]));
    // Entry point order matches the argv order above.
    const std::array<const char*, 6> gaussian_sort_entries{
        "gaussian_sort_keys",
        "gaussian_sort_histogram",
        "gaussian_sort_scan_blocks",
        "gaussian_sort_scan_add",
        "gaussian_sort_scatter",
        "gaussian_sort_verify",
    };
    std::array<std::string, gaussian_sort_entries.size()> gaussian_sort;
    for (std::size_t i = 0; i < gaussian_sort.size(); ++i) {
      gaussian_sort[i] = CompactJson(Read(argv[11 + i]));
    }
    const auto gaussian_raster_gather = CompactJson(Read(argv[17]));
    const std::array<const char*, 4> gaussian_tile_entries{
        "gaussian_tile_count",
        "gaussian_tile_emit",
        "gaussian_tile_ranges",
        "gaussian_tile_verify",
    };
    std::array<std::string, gaussian_tile_entries.size()> gaussian_tile;
    for (std::size_t i = 0; i < gaussian_tile.size(); ++i) {
      gaussian_tile[i] = CompactJson(Read(argv[18 + i]));
    }
    const std::array<const char*, 2> gaussian_tile_raster_entries{
        "gaussian_tile_raster_select",
        "gaussian_tile_raster",
    };
    std::array<std::string, gaussian_tile_raster_entries.size()>
        gaussian_tile_raster;
    for (std::size_t i = 0; i < gaussian_tile_raster.size(); ++i) {
      gaussian_tile_raster[i] = CompactJson(Read(argv[22 + i]));
    }
    const auto gaussian_vertex = CompactJson(Read(argv[24]));
    const auto gaussian_id_vertex = CompactJson(Read(argv[25]));
    const auto gaussian_fragment = CompactJson(Read(argv[26]));
    const auto gaussian_id_fragment = CompactJson(Read(argv[27]));
    const auto metal_vertex = CompactJson(Read(argv[28]));
    const auto metal_fragment = CompactJson(Read(argv[29]));
    const auto manifest = CompactJson(Read(argv[30]));

    RequireCommonAbi(conventional_vertex);
    RequireCommonAbi(conventional_fragment);
    RequireCommonAbi(bindless_vertex);
    RequireCommonAbi(bindless_fragment);

    RequireContains(gpu_scene_vertex, "\"name\":\"GpuSceneDrawConstants\"",
        "GPU Scene draw constants are absent from reflection");
    RequireContains(
        gpu_scene_vertex,
        "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}",
        "GPU Scene draw constants are not a push constant buffer");
    RequireField(gpu_scene_vertex, "view_projection", 0, 64);
    RequireField(gpu_scene_vertex, "draw_slot", 64, 4);

    RequireBinding(conventional_fragment, "base_color_texture",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":0}");
    RequireContains(conventional_fragment, "\"combined\":true",
        "base color texture is not a combined image sampler");
    RequireBinding(conventional_fragment, "normal_texture",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":1}");
    RequireBinding(conventional_fragment, "metallic_texture",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":2}");
    RequireBinding(conventional_fragment, "roughness_texture",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":3}");
    RequireBinding(conventional_fragment, "emissive_texture",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":4}");
    RequireBinding(conventional_fragment, "opacity_texture",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":5}");
    RequireBinding(conventional_fragment, "material_constants",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":31}");
    RequireBinding(conventional_fragment, "specular_environment",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":0}");
    RequireBinding(conventional_fragment, "opaque_scene_color",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":1}");
    RequireBinding(conventional_fragment, "opaque_scene_depth",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":2}");
    RequireBinding(conventional_fragment, "forward_shadow_depth",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":3}");
    for (const auto* fragment : {&bindless_fragment, &gpu_scene_fragment, &gpu_driven_fragment}) {
      RequireBinding(*fragment, "specular_environment",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":0}");
      RequireBinding(*fragment, "opaque_scene_color",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":1}");
      RequireBinding(*fragment, "opaque_scene_depth",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":2}");
      RequireBinding(*fragment, "forward_shadow_depth",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":3}");
    }
    RequireBinding(bindless_fragment, "bindless_samplers",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":0}");
    RequireBinding(bindless_fragment, "bindless_textures",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":1}");
    RequireBinding(bindless_fragment, "material_constants",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":0}");
    RequireBinding(gpu_scene_vertex, "gpu_geometries",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":1}");
    RequireBinding(gpu_scene_vertex, "gpu_instances",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":2}");
    RequireBinding(gpu_scene_vertex, "gpu_materials",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":3}");
    RequireBinding(gpu_scene_vertex, "gpu_draws",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":4}");
    RequireBinding(gpu_scene_fragment, "bindless_textures",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":1}");
    RequireContains(gpu_driven_compute,
        "\"name\":\"GpuDrivenIndexedConstants\"",
        "GPU-driven indexed constants are absent from reflection");
    RequireContains(
        gpu_driven_compute,
        "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}",
        "GPU-driven indexed constants are not a push constant buffer");
    RequireField(gpu_driven_compute, "view_projection", 0, 64);
    RequireField(gpu_driven_compute, "visibility_mask", 64, 4);
    RequireField(gpu_driven_compute, "candidate_count", 68, 4);
    RequireField(gpu_driven_compute, "flags", 72, 4);
    RequireField(gpu_driven_compute, "vertex_stride", 76, 4);
    RequireBinding(gpu_driven_compute, "gpu_geometries",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":1}");
    RequireBinding(gpu_driven_compute, "gpu_instances",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":2}");
    RequireBinding(gpu_driven_compute, "gpu_draws",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":4}");
    RequireBinding(gpu_driven_compute, "candidate_draw_slots",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":0}");
    RequireBinding(gpu_driven_compute, "candidate_results",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":1}");
    RequireBinding(gpu_driven_compute, "indirect_commands",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":2}");
    RequireBinding(gpu_driven_compute, "dispatch_counters",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":2,\"index\":3}");
    RequireField(gpu_driven_compute, "index_count", 0, 4);
    RequireField(gpu_driven_compute, "instance_count", 4, 4);
    RequireField(gpu_driven_compute, "first_index", 8, 4);
    RequireField(gpu_driven_compute, "vertex_offset", 12, 4);
    RequireField(gpu_driven_compute, "first_instance", 16, 4);
    RequireField(gpu_driven_compute, "visibility_mask_culled_count", 8, 4);
    RequireField(gpu_driven_compute, "frustum_culled_count", 12, 4);
    RequireContains(gpu_driven_vertex,
        "\"name\":\"GpuDrivenForwardConstants\"",
        "GPU-driven Forward constants are absent");
    RequireField(gpu_driven_vertex, "view_projection", 0, 64);
    RequireContains(gpu_driven_vertex,
        "\"semanticName\":\"SV_INSTANCEID\"",
        "GPU-driven Forward does not consume the local instance ID");
    RequireContains(gpu_driven_vertex,
        "\"semanticName\":\"SV_STARTINSTANCELOCATION\"",
        "GPU-driven Forward does not consume firstInstance");
    RequireBinding(gpu_driven_vertex, "gpu_geometries",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":1}");
    RequireBinding(gpu_driven_vertex, "gpu_instances",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":2}");
    RequireBinding(gpu_driven_fragment, "gpu_materials",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":3}");
    RequireBinding(gpu_driven_fragment, "gpu_draws",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":1,\"index\":4}");
    RequireContains(bindless_fragment, "\"elementCount\":0",
        "bindless descriptors are not reflected as runtime arrays");

    RequireContains(conventional_vertex,
        "\"name\":\"forward_vertex\",\"stage\":\"vertex\"",
        "conventional vertex entry point mismatch");
    RequireContains(conventional_fragment,
        "\"name\":\"forward_fragment\",\"stage\":\"fragment\"",
        "conventional fragment entry point mismatch");
    RequireContains(bindless_vertex,
        "\"name\":\"forward_bindless_vertex\",\"stage\":\"vertex\"",
        "bindless vertex entry point mismatch");
    RequireContains(bindless_fragment,
        "\"name\":\"forward_bindless_fragment\",\"stage\":\"fragment\"",
        "bindless fragment entry point mismatch");
    RequireContains(gpu_scene_vertex,
        "\"name\":\"forward_gpu_scene_vertex\",\"stage\":\"vertex\"",
        "GPU Scene vertex entry point mismatch");
    RequireContains(gpu_scene_fragment,
        "\"name\":\"forward_gpu_scene_fragment\",\"stage\":\"fragment\"",
        "GPU Scene fragment entry point mismatch");
    RequireContains(gpu_driven_compute,
        "\"name\":\"gpu_driven_indexed_compact\",\"stage\":\"compute\"",
        "GPU-driven indexed compute entry point mismatch");
    RequireContains(gpu_driven_compute, "\"threadGroupSize\":[64,1,1]",
        "GPU-driven compute workgroup size is incorrect");
    RequireContains(gaussian_prepare_compute,
        "\"name\":\"GaussianPrepareConstants\"",
        "Gaussian prepare constants are absent from reflection");
    RequireBinding(gaussian_prepare_compute, "gaussian_prepare_constants",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":7}");
    RequireField(gaussian_prepare_compute, "local_to_camera", 0, 64);
    RequireField(gaussian_prepare_compute, "projection", 64, 64);
    RequireField(gaussian_prepare_compute, "viewport_size", 128, 8);
    RequireField(gaussian_prepare_compute, "sigma_extent", 136, 4);
    RequireField(gaussian_prepare_compute, "resource_id_low", 144, 4);
    RequireField(gaussian_prepare_compute, "particle_count", 152, 4);
    RequireField(gaussian_prepare_compute, "spherical_harmonics_degree", 160,
        4);
    RequireField(gaussian_prepare_compute, "sorting_mode", 168, 4);
    RequireField(gaussian_prepare_compute, "adaptive_bounds", 172, 4);
    RequireField(gaussian_prepare_compute, "prim_id", 176, 4);
    RequireContains(gaussian_prepare_compute,
        "\"name\":\"GaussianPreparedRecord\"",
        "Gaussian prepared record is absent from reflection");
    RequireField(gaussian_prepare_compute, "center_pixels", 0, 8);
    RequireField(gaussian_prepare_compute, "inverse_conic", 16, 12);
    RequireField(gaussian_prepare_compute, "radiance", 32, 12);
    RequireField(gaussian_prepare_compute, "resource_id_low", 48, 4);
    RequireField(gaussian_prepare_compute, "particle_id", 56, 4);
    RequireField(gaussian_prepare_compute, "prim_id", 60, 4);
    RequireContains(gaussian_prepare_compute,
        "\"name\":\"GaussianPrepareDispatchCounters\"",
        "Gaussian prepare counters are absent from reflection");
    RequireField(gaussian_prepare_compute, "invalid_culled_count", 16, 4);
    RequireField(gaussian_prepare_compute, "contribution_culled_count", 20, 4);
    RequireBinding(gaussian_prepare_compute, "gaussian_positions",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":0}");
    RequireBinding(gaussian_prepare_compute, "gaussian_covariances",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":1}");
    RequireBinding(gaussian_prepare_compute, "gaussian_opacities",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":2}");
    RequireBinding(gaussian_prepare_compute, "gaussian_radiance",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":3}");
    RequireBinding(gaussian_prepare_compute, "gaussian_candidate_results",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":4}");
    RequireBinding(gaussian_prepare_compute, "gaussian_prepared_records",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":5}");
    RequireBinding(gaussian_prepare_compute, "gaussian_prepare_counters",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"space\":3,\"index\":6}");
    RequireContains(
        gaussian_prepare_compute,
        "\"name\":\"gaussian_prepare_compact\",\"stage\":\"compute\"",
        "Gaussian prepare compute entry point mismatch");
    RequireContains(gaussian_prepare_compute,
        "\"threadGroupSize\":[64,1,1]",
        "Gaussian prepare workgroup size is incorrect");
    for (std::size_t i = 0; i < gaussian_sort.size(); ++i) {
      const auto& sort = gaussian_sort[i];
      RequireContains(sort,
          "\"name\":\"" + std::string(gaussian_sort_entries[i]) +
              "\",\"stage\":\"compute\"",
          "Gaussian sort compute entry point mismatch");
      RequireContains(sort, "\"threadGroupSize\":[256,1,1]",
          "Gaussian sort workgroup size is incorrect");
      RequireBinding(sort, "gaussian_sort_constants",
          "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}");
      RequireContains(sort, "\"name\":\"GaussianSortConstants\"",
          "Gaussian sort constants are absent from reflection");
      RequireField(sort, "element_count", 0, 4);
      RequireField(sort, "digit_shift", 8, 4);
      RequireField(sort, "scan_offset", 16, 4);
      RequireField(sort, "scan_sums_offset", 24, 4);
      RequireField(sort, "candidate_base", 28, 4);
      RequireField(sort, "visible_count_offset", 36, 4);
      RequireField(sort, "count_word", 40, 4);
      RequireField(sort, "flags", 44, 4);
      RequireContains(sort, "\"name\":\"GaussianSortElement\"",
          "Gaussian sort element is absent from reflection");
      RequireField(sort, "key_low", 0, 4);
      RequireField(sort, "key_high", 4, 4);
      RequireField(sort, "value", 8, 4);
      // The sort indexes the same prepared records the preparation writes.
      RequireField(sort, "center_pixels", 0, 8);
      RequireField(sort, "inverse_conic", 16, 12);
      RequireField(sort, "sort_key", 44, 4);
      RequireField(sort, "resource_id_low", 48, 4);
      RequireField(sort, "particle_id", 56, 4);
      RequireBinding(sort, "gaussian_sort_source",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":0}");
      RequireBinding(sort, "gaussian_sort_destination",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":1}");
      RequireBinding(sort, "gaussian_sort_scan",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":2}");
      RequireBinding(sort, "gaussian_sort_prepared_records",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":3}");
    }
    for (std::size_t i = 0; i < gaussian_tile.size(); ++i) {
      const auto& tile = gaussian_tile[i];
      RequireContains(tile,
          "\"name\":\"" + std::string(gaussian_tile_entries[i]) +
              "\",\"stage\":\"compute\"",
          "Gaussian tile compute entry point mismatch");
      RequireContains(tile, "\"threadGroupSize\":[256,1,1]",
          "Gaussian tile workgroup size is incorrect");
      RequireBinding(tile, "gaussian_tile_constants",
          "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}");
      RequireContains(tile, "\"name\":\"GaussianTileConstants\"",
          "Gaussian tile constants are absent from reflection");
      RequireField(tile, "record_bound", 0, 4);
      RequireField(tile, "pair_capacity", 4, 4);
      RequireField(tile, "tile_count_x", 8, 4);
      RequireField(tile, "viewport_width", 16, 4);
      RequireField(tile, "offsets_offset", 24, 4);
      RequireField(tile, "ranges_offset", 28, 4);
      RequireField(tile, "record_pair_limit", 32, 4);
      RequireField(tile, "adaptive_bounds", 36, 4);
      // Tile pairs use the sort element layout, and the records are the
      // gathered copies of the preparation's records.
      RequireContains(tile, "\"name\":\"GaussianSortElement\"",
          "Gaussian tile pairs do not use the sort element layout");
      RequireField(tile, "key_low", 0, 4);
      RequireField(tile, "value", 8, 4);
      RequireField(tile, "center_pixels", 0, 8);
      RequireField(tile, "radius_pixels", 8, 4);
      RequireBinding(tile, "gaussian_tile_control",
          "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":2}");
    }
    // Each kernel reflects only the buffers it uses.
    RequireBinding(gaussian_tile[0], "gaussian_tile_records",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":3}");
    RequireBinding(gaussian_tile[1], "gaussian_tile_destination",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":1}");
    RequireBinding(gaussian_tile[2], "gaussian_tile_source",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":0}");
    RequireBinding(gaussian_tile[3], "gaussian_tile_source",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":0}");
    RequireBinding(gaussian_tile[3], "gaussian_tile_records",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":3}");
    // Both tile raster kernels share one set layout, so each reflects every
    // binding the layout declares.
    static constexpr std::array<const char*, 8> gaussian_tile_raster_bindings{
        "gaussian_tile_raster_pairs",
        "gaussian_tile_raster_control",
        "gaussian_tile_raster_records",
        "gaussian_tile_raster_draw",
        "gaussian_tile_raster_color",
        "gaussian_tile_raster_prim_id",
        "gaussian_tile_raster_instance_id",
        "gaussian_tile_raster_depth",
    };
    for (std::size_t i = 0; i < gaussian_tile_raster.size(); ++i) {
      const auto& raster = gaussian_tile_raster[i];
      RequireContains(raster,
          "\"name\":\"" + std::string(gaussian_tile_raster_entries[i]) +
              "\",\"stage\":\"compute\"",
          "Gaussian tile raster compute entry point mismatch");
      RequireBinding(raster, "gaussian_tile_raster_constants",
          "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}");
      RequireContains(raster, "\"name\":\"GaussianTileRasterConstants\"",
          "Gaussian tile raster constants are absent from reflection");
      RequireField(raster, "tile_count_x", 0, 4);
      RequireField(raster, "viewport_width", 8, 4);
      RequireField(raster, "ranges_offset", 16, 4);
      RequireField(raster, "pair_capacity", 20, 4);
      for (std::size_t binding = 0;
          binding < gaussian_tile_raster_bindings.size(); ++binding) {
        RequireBinding(raster, gaussian_tile_raster_bindings[binding],
            "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":" +
                std::to_string(binding) + "}");
      }
      // Pairs use the sort element layout and records the preparation's.
      RequireContains(raster, "\"name\":\"GaussianSortElement\"",
          "Gaussian tile raster pairs do not use the sort element layout");
      RequireField(raster, "value", 8, 4);
      RequireField(raster, "center_pixels", 0, 8);
      RequireField(raster, "particle_id", 56, 4);
    }
    RequireContains(gaussian_tile_raster[0], "\"threadGroupSize\":[1,1,1]",
        "Gaussian tile raster selection is not a single thread");
    RequireContains(gaussian_tile_raster[1], "\"threadGroupSize\":[16,16,1]",
        "Gaussian tile raster workgroup is not one 16x16 tile");
    RequireContains(gaussian_raster_gather,
        "\"name\":\"gaussian_raster_gather\",\"stage\":\"compute\"",
        "Gaussian raster gather entry point mismatch");
    RequireContains(gaussian_raster_gather, "\"threadGroupSize\":[256,1,1]",
        "Gaussian raster gather workgroup size is incorrect");
    RequireBinding(gaussian_raster_gather, "gaussian_raster_gather_constants",
        "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}");
    RequireContains(gaussian_raster_gather,
        "\"name\":\"GaussianRasterGatherConstants\"",
        "Gaussian raster gather constants are absent from reflection");
    RequireField(gaussian_raster_gather, "element_count", 0, 4);
    // The gather reads the sort's elements and copies the preparation's
    // records verbatim, which the Gaussian vertex input then consumes.
    RequireField(gaussian_raster_gather, "value", 8, 4);
    RequireField(gaussian_raster_gather, "center_pixels", 0, 8);
    RequireField(gaussian_raster_gather, "radius_pixels", 8, 4);
    RequireField(gaussian_raster_gather, "depth", 12, 4);
    RequireField(gaussian_raster_gather, "inverse_conic", 16, 12);
    RequireField(gaussian_raster_gather, "opacity", 28, 4);
    RequireField(gaussian_raster_gather, "radiance", 32, 12);
    RequireField(gaussian_raster_gather, "resource_id_low", 48, 4);
    RequireField(gaussian_raster_gather, "particle_id", 56, 4);
    RequireBinding(gaussian_raster_gather, "gaussian_raster_sorted",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":0}");
    RequireBinding(gaussian_raster_gather, "gaussian_raster_prepared_records",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":1}");
    RequireBinding(gaussian_raster_gather, "gaussian_raster_records",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":2}");
    RequireBinding(gaussian_raster_gather, "gaussian_raster_draw",
        "\"binding\":{\"kind\":\"descriptorTableSlot\",\"index\":3}");
    RequireContains(gaussian_vertex,
        "\"name\":\"gaussian_vertex\",\"stage\":\"vertex\"",
        "Gaussian vertex entry point mismatch");
    RequireContains(gaussian_fragment,
        "\"name\":\"gaussian_fragment\",\"stage\":\"fragment\"",
        "Gaussian fragment entry point mismatch");
    RequireContains(
        gaussian_id_vertex,
        "\"name\":\"gaussian_id_vertex\",\"stage\":\"vertex\"",
        "Gaussian ID vertex entry point mismatch");
    RequireContains(
        gaussian_id_fragment,
        "\"name\":\"gaussian_id_fragment\",\"stage\":\"fragment\"",
        "Gaussian ID fragment entry point mismatch");
    RequireContains(gaussian_vertex, "\"name\":\"GaussianConstants\"",
        "Gaussian push constants are absent from reflection");
    RequireContains(
        gaussian_vertex,
        "\"binding\":{\"kind\":\"pushConstantBuffer\",\"index\":0}",
        "Gaussian constants are not a push constant buffer");
    RequireField(gaussian_vertex, "inverse_viewport_size", 0, 8);
    RequireContains(metal_vertex,
        "\"name\":\"forward_vertex\",\"stage\":\"vertex\"",
        "Metal vertex compile gate reflection mismatch");
    RequireContains(metal_fragment,
        "\"name\":\"forward_fragment\",\"stage\":\"fragment\"",
        "Metal fragment compile gate reflection mismatch");

    RequireContains(manifest, "\"schema_version\":2",
        "shader artifact manifest schema mismatch");
    RequireContains(manifest,
        "\"shader_abi_version\":" + std::to_string(merlin::vulkan::shader_abi::kVersion),
        "shader ABI manifest version mismatch");
    RequireContains(manifest, "\"required_series\":\"2026.8\"",
        "Slang toolchain series is not pinned");
    RequireContains(
        manifest,
        "\"environment\":{\"path\":\"environment.hdr\",\"sha256\":\"4897697c757edc524dc9b7bcc692e8e05a7f02dbede3e30d2291dc0831dece17\",\"representation\":\"diffuse-sh-l2\"}",
        "environment artifact identity is absent");
    RequireContains(manifest,
        "\"feature\":\"non_uniform_resource_indexing\"",
        "Metal unsupported feature diagnostic is absent");
    RequireContains(manifest, "\"fallback\":\"forward-conventional\"",
        "Metal fallback declaration is absent");
    RequireContains(manifest, "\"path\":\"forward-blended.frag.spv\"",
        "conventional blended Forward artifact is absent");
    RequireContains(manifest, "\"path\":\"forward-blended-bindless.frag.spv\"",
        "bindless blended Forward artifact is absent");
    // merlin-shader-artifact-key recomputes these; here they only have to be
    // present, canonical, and one per artifact.
    Require(CountRegex(manifest, std::regex(
                                     "\\\"artifact_key\\\":\\\"sha256:[0-9a-f]{64}\\\"")) == 36,
        "manifest does not contain one deterministic key per artifact");
    RequireBareFilenames(manifest, "path");
    RequireBareFilenames(manifest, "reflection");
    RequireBareFilenames(manifest, "source");

    using namespace merlin::vulkan::shader_abi;
    static_assert(kVersion == 32);
    static_assert(kArtifactSchemaVersion == 2);
    static_assert(kConventionalBaseColorTexture.set == 0);
    static_assert(kConventionalBaseColorTexture.binding == 0);
    static_assert(kConventionalNormalTexture.set == 0);
    static_assert(kConventionalNormalTexture.binding == 1);
    static_assert(kConventionalMaterialConstants.binding == 31);
    static_assert(kBindlessSamplers.binding == 0);
    static_assert(kBindlessTextures.binding == 1);
    static_assert(kBindlessMaterialConstants.set == 1);
    static_assert(kBindlessMaterialConstants.binding == 0);
    static_assert(kGpuSceneGeometries.binding == 1);
    static_assert(kGpuSceneInstances.binding == 2);
    static_assert(kGpuSceneMaterials.binding == 3);
    static_assert(kGpuSceneDraws.binding == 4);
    static_assert(kGpuDrivenCandidateDrawSlots.set == 2);
    static_assert(kGpuDrivenCandidateDrawSlots.binding == 0);
    static_assert(kGpuDrivenCandidateResults.binding == 1);
    static_assert(kGpuDrivenIndirectCommands.binding == 2);
    static_assert(kGpuDrivenDispatchCounters.binding == 3);
    static_assert(kGaussianPositions.set == 3);
    static_assert(kGaussianPositions.binding == 0);
    static_assert(kGaussianPreparedRecords.binding == 5);
    static_assert(kGaussianPrepareCounters.binding == 6);
    static_assert(kGaussianPrepareConstants.set == 3);
    static_assert(kGaussianPrepareConstants.binding == 7);
    static_assert(kGaussianPrepareConstants.resource_class ==
                  ResourceClass::UniformBuffer);
    static_assert(GaussianPrepareWorkgroupCount(0) == 0);
    static_assert(GaussianPrepareWorkgroupCount(1) == 1);
    static_assert(GaussianPrepareWorkgroupCount(64) == 1);
    static_assert(GaussianPrepareWorkgroupCount(65) == 2);
    static_assert(kGaussianSortSource.set == 0);
    static_assert(kGaussianSortSource.binding == 0);
    static_assert(kGaussianSortDestination.binding == 1);
    static_assert(kGaussianSortScan.binding == 2);
    static_assert(kGaussianSortPreparedRecords.binding == 3);
    // The gather binds the sort's set layout, so its slots stay in range.
    static_assert(kGaussianRasterSorted.set == kGaussianSortSource.set);
    static_assert(kGaussianRasterSorted.binding == 0);
    static_assert(kGaussianRasterPreparedRecords.binding == 1);
    static_assert(kGaussianRasterRecords.binding == 2);
    static_assert(kGaussianRasterDraw.binding == 3);
    // Tile kernels bind the sort's descriptor sets with the same roles.
    static_assert(kGaussianTileSource.set == kGaussianSortSource.set);
    static_assert(kGaussianTileSource.binding ==
                  kGaussianSortSource.binding);
    static_assert(kGaussianTileDestination.binding ==
                  kGaussianSortDestination.binding);
    static_assert(kGaussianTileControl.binding == kGaussianSortScan.binding);
    static_assert(kGaussianTileRecords.binding ==
                  kGaussianSortPreparedRecords.binding);
    // Tile raster binds its own set: four storage buffers, three storage
    // images, and one sampled image.
    static_assert(kGaussianTileRasterPairs.binding == 0);
    static_assert(kGaussianTileRasterControl.binding == 1);
    static_assert(kGaussianTileRasterRecords.binding == 2);
    static_assert(kGaussianTileRasterDraw.binding == 3);
    static_assert(kGaussianTileRasterColor.binding == 4 &&
                  kGaussianTileRasterColor.resource_class ==
                      ResourceClass::StorageImage);
    static_assert(kGaussianTileRasterPrimId.binding == 5 &&
                  kGaussianTileRasterPrimId.resource_class ==
                      ResourceClass::StorageImage);
    static_assert(kGaussianTileRasterInstanceId.binding == 6 &&
                  kGaussianTileRasterInstanceId.resource_class ==
                      ResourceClass::StorageImage);
    static_assert(kGaussianTileRasterDepth.binding == 7 &&
                  kGaussianTileRasterDepth.resource_class ==
                      ResourceClass::SampledImage);
    static_assert(kGaussianTileRasterWorkgroupSize == 256);
    static_assert(offsetof(GaussianTileVerification, early_terminated_tile_count) +
                      sizeof(std::uint32_t) ==
                  kGaussianTileControlWordCount * sizeof(std::uint32_t));
    static_assert(GaussianTileGridSize(0) == 0);
    static_assert(GaussianTileGridSize(1) == 1);
    static_assert(GaussianTileGridSize(16) == 1);
    static_assert(GaussianTileGridSize(17) == 2);
    static_assert(GaussianTilePairHash(1, 0) != GaussianTilePairHash(0, 1));
    static_assert(GaussianTilePairHash(1, 0) != GaussianTilePairHash(2, 0));
    {
      // Bounds cover the tiles of the pixels whose centers lie inside the
      // conservative square, clamped to the viewport.
      GaussianTileRect rect;
      Require(GaussianTileBounds({8.0F, 8.0F}, 1.0F, 64, 64, rect) &&
                  rect.x0 == 0 && rect.x1 == 0 && rect.y0 == 0 &&
                  rect.y1 == 0,
          "a small square left its tile");
      Require(GaussianTileBounds({16.0F, 16.0F}, 1.0F, 64, 64, rect) &&
                  rect.x0 == 0 && rect.x1 == 1 && rect.y0 == 0 &&
                  rect.y1 == 1,
          "a square on a tile corner did not cover four tiles");
      // Pixel 15's center is 15.5; a square ending at 15.5 still covers it.
      Require(GaussianTileBounds({14.5F, 20.0F}, 1.0F, 64, 64, rect) &&
                  rect.x0 == 0 && rect.x1 == 0 && rect.y0 == 1 &&
                  rect.y1 == 1,
          "a square touching a pixel center missed or overran its tile");
      Require(GaussianTileBounds({-10.0F, 70.0F}, 20.0F, 64, 64, rect) &&
                  rect.x0 == 0 && rect.x1 == 0 && rect.y0 == 3 &&
                  rect.y1 == 3,
          "a partially visible square was not clamped to the viewport");
      Require(!GaussianTileBounds({-10.0F, 8.0F}, 5.0F, 64, 64, rect),
          "an off-screen square produced tiles");
      Require(!GaussianTileBounds({8.2F, 8.2F}, 0.1F, 64, 64, rect),
          "a square covering no pixel center produced tiles");
      Require(!GaussianTileBounds({8.0F, 8.0F}, 0.0F, 64, 64, rect) &&
                  !GaussianTileBounds({8.0F, 8.0F},
                      std::numeric_limits<float>::quiet_NaN(), 64, 64, rect),
          "a degenerate radius produced tiles");

      constexpr merlin::Vec2 center{56.5F, 40.5F};
      constexpr merlin::Vec3 conic{0.01F, -0.02F, 0.2F};
      const auto extent = GaussianContributionExtent(center, 32.0F, conic, 0.02F);
      Require(GaussianTileBounds(center, extent, 96, 80, rect) &&
                  rect.x0 == 2 && rect.x1 == 4 && rect.y0 == 2 && rect.y1 == 2,
          "adaptive bounds missed the anisotropic footprint");
      Require(GaussianContributionExtent(center, 32.0F, conic, 0.003F).x == 0.0F &&
                  GaussianContributionExtent(center, 32.0F, conic, 1.0F / 255.0F).x > 0.0F,
          "adaptive bounds culled the raster alpha boundary incorrectly");
      const auto fallback = GaussianContributionExtent(
          center, 32.0F, {0.1F, 0.1F, 0.1F}, 0.003F);
      Require(fallback.x == 32.0F && fallback.y == 32.0F,
          "adaptive bounds did not keep the Exact square for a singular conic");
    }
    static_assert(GaussianSortWorkgroupCount(0) == 0);
    static_assert(GaussianSortWorkgroupCount(256) == 1);
    static_assert(GaussianSortWorkgroupCount(257) == 2);
    static_assert(GaussianSortScanWorkgroupCount(1024) == 1);
    static_assert(GaussianSortScanWorkgroupCount(1025) == 2);
    // Only bytes a candidate index can occupy take a low-word pass.
    static_assert(GaussianSortLowWordPassCount(0) == 0);
    static_assert(GaussianSortLowWordPassCount(1) == 0);
    static_assert(GaussianSortLowWordPassCount(2) == 1);
    static_assert(GaussianSortLowWordPassCount(256) == 1);
    static_assert(GaussianSortLowWordPassCount(257) == 2);
    static_assert(GaussianSortLowWordPassCount(std::uint64_t{1} << 32U) == 4);
    // Back-to-front order: larger keys, including infinite ones, map to
    // smaller high words, and signed zeros compare equal.
    static_assert(GaussianSortKeyHigh(2.0F) < GaussianSortKeyHigh(1.0F));
    static_assert(GaussianSortKeyHigh(1.0F) < GaussianSortKeyHigh(0.0F));
    static_assert(GaussianSortKeyHigh(0.0F) == GaussianSortKeyHigh(-0.0F));
    static_assert(GaussianSortKeyHigh(-0.0F) < GaussianSortKeyHigh(-1.0F));
    static_assert(GaussianSortKeyHigh(-1.0F) < GaussianSortKeyHigh(-2.0F));
    static_assert(GaussianSortKeyHigh(std::numeric_limits<float>::infinity()) <
                  GaussianSortKeyHigh(std::numeric_limits<float>::max()));
    // A finite or infinite key never collides with the all-ones sentinel.
    static_assert(GaussianSortKeyHigh(
                      -std::numeric_limits<float>::infinity()) !=
                  kGaussianSortInvalidValue);
    static_assert(GaussianSortIdentityHash(1, 0, 0) !=
                  GaussianSortIdentityHash(1, 0, 1));
    static_assert(GaussianSortIdentityHash(1, 0, 0) !=
                  GaussianSortIdentityHash(2, 0, 0));
    static_assert(GaussianSortIdentityHash(1, 0, 0) !=
                  GaussianSortIdentityHash(1, 1, 0));
    static_assert(GpuDrivenIndexedWorkgroupCount(0) == 0);
    static_assert(GpuDrivenIndexedWorkgroupCount(1) == 1);
    static_assert(GpuDrivenIndexedWorkgroupCount(64) == 1);
    static_assert(GpuDrivenIndexedWorkgroupCount(65) == 2);
  } catch (const std::exception& error) {
    std::cerr << "shader ABI contract failure: " << error.what() << '\n';
    return 1;
  }
}
