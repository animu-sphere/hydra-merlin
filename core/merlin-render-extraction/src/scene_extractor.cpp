#include <merlin/extraction/scene_extractor.hpp>

#include <merlin/core/mesh_attributes.hpp>
#include <merlin/core/render_world.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace merlin::extraction {
namespace {

std::atomic<std::uint64_t> g_snapshot_source{1};

std::uint64_t StableSortKey(std::uint64_t material_handle,
    std::uint64_t mesh_handle) {
  // Opaque-only MVP: material first, then mesh. The instance handle is used as
  // the final tie breaker when the draw list is built.
  return (material_handle * 0x9e3779b185ebca87ULL) ^ mesh_handle;
}

struct MeshEntry {
  std::uint64_t points_revision{};
  std::uint64_t primvar_revision{};
  std::uint64_t topology_revision{};
  std::uint64_t material_partition_revision{};
  std::uint64_t vertex_revision{};
  std::uint64_t index_revision{};
  std::uint64_t vertex_base_revision{};
  std::uint64_t index_base_revision{};
  std::vector<ElementRange> vertex_ranges;
  std::vector<ElementRange> index_ranges;
  std::shared_ptr<const std::vector<DrawVertex>> vertices;
  std::shared_ptr<const std::vector<std::uint32_t>> indices;
  bool has_normals{};
  bool has_colors{};
  bool has_texcoords{};
  bool generated_normals{};
  std::uint32_t degenerate_normal_count{};
  bool double_sided{};
  bool has_tangents{};
  bool generated_tangents{};
  std::uint32_t degenerate_tangent_count{};
  std::uint32_t unresolved_tangent_count{};
  std::uint32_t tangent_handedness_conflicts{};
  std::optional<MeshPositionBounds> position_bounds;
};

struct GaussianEntry {
  std::uint64_t revision{};
  std::uint64_t positions_revision{};
  std::uint64_t covariance_revision{};
  std::uint64_t opacity_revision{};
  std::uint64_t radiance_revision{};
  std::uint64_t policy_revision{};
  std::uint64_t transform_revision{};
  std::uint64_t visibility_revision{};
  std::uint64_t particle_base_revision{};
  std::vector<ElementRange> particle_ranges;
  std::shared_ptr<const std::vector<Vec3>> positions;
  std::shared_ptr<const std::vector<Covariance3>> covariances;
  std::shared_ptr<const std::vector<float>> opacities;
  std::uint32_t spherical_harmonics_degree{};
  std::shared_ptr<const std::vector<Vec3>> spherical_harmonics_coefficients;
  GaussianProjectionMode projection_mode{GaussianProjectionMode::Perspective};
  GaussianSortingMode sorting_mode{GaussianSortingMode::ZDepth};
  Mat4 transform;
  bool visible{true};
};

struct MaterialEntry {
  std::uint64_t revision{};
  std::uint64_t parameter_revision{};
  std::uint64_t feature_revision{};
  std::uint64_t module_revision{};
  std::uint64_t resource_binding_revision{};
  MaterialDescriptor descriptor;
};

struct TextureEntry {
  std::uint64_t revision{};
  std::uint32_t width{};
  std::uint32_t height{};
  TextureFormat format{TextureFormat::Rgba8Unorm};
  std::shared_ptr<const std::vector<std::uint8_t>> pixels;
};

struct SamplerEntry {
  std::uint64_t revision{};
  SamplerDescriptor descriptor;
};

struct LightEntry {
  std::uint64_t revision{};
  LightDescriptor descriptor;
};

struct InstanceEntry {
  std::uint64_t revision{};
  std::uint64_t transform_revision{};
  std::uint64_t visibility_revision{};
  std::uint64_t material_binding_revision{};
  InstanceDescriptor descriptor;
};

// Contiguous runs of vertices whose packed bytes differ. Both payloads have
// the same size.
std::vector<ElementRange> ChangedVertexRanges(
    const std::vector<DrawVertex>& previous,
    const std::vector<DrawVertex>& current) {
  std::vector<ElementRange> ranges;
  for (std::size_t i = 0; i < current.size(); ++i) {
    if (std::memcmp(&previous[i], &current[i], sizeof(DrawVertex)) == 0) {
      continue;
    }
    if (!ranges.empty() &&
        ranges.back().first + ranges.back().count == i) {
      ++ranges.back().count;
    } else {
      ranges.push_back({static_cast<std::uint32_t>(i), 1U});
    }
  }
  return ranges;
}

ResourceDelta& DeltaFor(SnapshotDelta& delta, ObjectKind kind) {
  switch (kind) {
  case ObjectKind::Mesh:
    return delta.geometries;
  case ObjectKind::Gaussian:
    return delta.gaussians;
  case ObjectKind::Material:
    return delta.materials;
  case ObjectKind::Texture:
    return delta.textures;
  case ObjectKind::Sampler:
    return delta.samplers;
  case ObjectKind::Instance:
    return delta.instances;
  case ObjectKind::Light:
    return delta.lights;
  case ObjectKind::Camera:
  case ObjectKind::RenderSettings:
    break;
  }
  throw std::logic_error("object kind has no resource delta");
}

void SortAndUnique(ResourceDelta& delta) {
  const auto normalize = [](std::vector<std::uint64_t>& values) {
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
  };
  normalize(delta.upserts);
  normalize(delta.removals);
  delta.upserts.erase(
      std::remove_if(delta.upserts.begin(), delta.upserts.end(),
          [&](std::uint64_t handle) {
            return std::binary_search(delta.removals.begin(),
                delta.removals.end(), handle);
          }),
      delta.upserts.end());
}

void Normalize(SnapshotDelta& delta) {
  SortAndUnique(delta.geometries);
  SortAndUnique(delta.gaussians);
  SortAndUnique(delta.textures);
  SortAndUnique(delta.samplers);
  SortAndUnique(delta.materials);
  SortAndUnique(delta.instances);
  SortAndUnique(delta.draws);
  SortAndUnique(delta.lights);
}

void SetUpsertIndices(
    ResourceDelta& delta,
    const std::map<std::uint64_t, std::size_t>& indices) {
  delta.upsert_indices.clear();
  delta.upsert_indices.reserve(delta.upserts.size());
  for (const auto handle : delta.upserts) {
    const auto found = indices.find(handle);
    if (found == indices.end()) {
      throw std::logic_error("snapshot upsert has no dense table index");
    }
    if (found->second > std::numeric_limits<std::uint32_t>::max()) {
      throw std::length_error("snapshot table exceeds 32-bit dense indices");
    }
    delta.upsert_indices.push_back(
        static_cast<std::uint32_t>(found->second));
  }
}

struct DenseTableUpdate {
  std::vector<std::uint64_t> displaced_handles;
};

struct DirtyDraw {
  std::uint64_t instance{};
  std::optional<std::uint64_t> previous_sort_key;
};

template <typename Table, typename Entries, typename HandleOf,
    typename BuildRecord>
DenseTableUpdate UpdateTable(
    Table& table, std::map<std::uint64_t, std::size_t>& indices,
    const Entries& entries, const ResourceDelta& delta, HandleOf handle_of,
    BuildRecord build_record, SnapshotBuildCounters& counters,
    bool initialize) {
  DenseTableUpdate update;
  if (initialize && !entries.empty()) {
    std::vector<typename Table::value_type> records;
    records.reserve(entries.size());
    indices.clear();
    for (const auto& [handle, entry] : entries) {
      ++counters.visited_records;
      ++counters.copied_records;
      indices.emplace_hint(indices.end(), handle, records.size());
      records.push_back(build_record(handle, entry));
    }
    table.assign(std::move(records));
    ++counters.fully_rebuilt_tables;
    return update;
  }

  for (const auto handle : delta.removals) {
    const auto found = indices.find(handle);
    if (found == indices.end()) {
      // A resource created and removed within one commit never existed in the
      // base snapshot, so there is no dense record to erase.
      continue;
    }
    ++counters.visited_records;
    const auto index = found->second;
    const auto last_index = table.size() - 1U;
    const auto displaced = handle_of(table.back());
    table.erase_unordered(index);
    indices.erase(found);
    if (index != last_index) {
      indices.at(displaced) = index;
      update.displaced_handles.push_back(displaced);
    }
  }

  for (const auto handle : delta.upserts) {
    const auto entry = entries.find(handle);
    if (entry == entries.end()) {
      throw std::logic_error("snapshot upsert references an unknown record");
    }
    ++counters.visited_records;
    ++counters.copied_records;
    const auto index = indices.find(handle);
    if (index == indices.end()) {
      indices.emplace(handle, table.size());
      table.push_back(build_record(handle, entry->second));
    } else {
      table.replace(index->second, build_record(handle, entry->second));
    }
  }
  return update;
}

} // namespace

class SceneExtractor::Impl {
public:
  void ApplyMesh(const RenderWorld& world, const Change& change) {
    if (change.change_kind == ChangeKind::Removed) {
      meshes.erase(change.handle);
      return;
    }
    auto& entry = meshes[change.handle];
    entry.vertex_base_revision = entry.vertex_revision;
    entry.index_base_revision = entry.index_revision;
    const auto& descriptor = world.Get(MeshHandle::FromValue(change.handle));
    if (descriptor.positions.size() >
            static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()) ||
        descriptor.indices.size() >
            std::numeric_limits<std::uint32_t>::max()) {
      throw std::length_error("mesh exceeds 32-bit draw limits");
    }
    const bool created = change.change_kind == ChangeKind::Created;
    const bool has_vertex_aspect =
        change.HasAspect(ChangeAspect::Points) ||
        change.HasAspect(ChangeAspect::Primvars) ||
        change.HasAspect(ChangeAspect::VertexLayout);
    if (created || change.HasAspect(ChangeAspect::Points)) {
      entry.points_revision = change.resource_revision;
      entry.position_bounds.reset();
      if (!descriptor.positions.empty()) {
        MeshPositionBounds bounds{descriptor.positions.front(), descriptor.positions.front()};
        bool finite = true;
        for (const auto& p : descriptor.positions) {
          if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
            finite = false;
            break;
          }
          bounds.minimum = {std::min(bounds.minimum.x, p.x),
              std::min(bounds.minimum.y, p.y), std::min(bounds.minimum.z, p.z)};
          bounds.maximum = {std::max(bounds.maximum.x, p.x),
              std::max(bounds.maximum.y, p.y), std::max(bounds.maximum.z, p.z)};
        }
        if (finite) {
          entry.position_bounds = bounds;
        }
      }
    }
    if (created || change.HasAspect(ChangeAspect::Primvars)) {
      entry.primvar_revision = change.resource_revision;
    }
    // Generated normals and tangents also follow topology, so an index edit
    // rebuilds them.
    const bool derived_normals_changed =
        (descriptor.normals.empty() ||
            (descriptor.tangents.empty() && !descriptor.texcoords.empty())) &&
        change.HasAspect(ChangeAspect::Topology);
    if (created || derived_normals_changed ||
        (has_vertex_aspect &&
            (!change.vertex_ranges_known || !change.vertex_ranges.empty()))) {
      // Shared preparation fills missing normals and repairs degenerate ones
      // with the same priority Hydra uses, instead of shading with +Z.
      const auto normals = PrepareVertexNormals(descriptor.positions,
          descriptor.indices, descriptor.normals);
      const auto tangents = PrepareVertexTangents(descriptor.positions,
          descriptor.indices, normals.normals, descriptor.texcoords,
          descriptor.tangents);
      auto vertices = std::make_shared<std::vector<DrawVertex>>();
      vertices->reserve(descriptor.positions.size());
      for (std::size_t i = 0; i < descriptor.positions.size(); ++i) {
        DrawVertex vertex;
        vertex.position = descriptor.positions[i];
        vertex.normal = normals.normals[i];
        if (!descriptor.colors.empty()) {
          vertex.color = descriptor.colors[i];
        }
        if (!descriptor.texcoords.empty()) {
          vertex.texcoord = descriptor.texcoords[i];
        }
        vertex.tangent = tangents.tangents[i];
        vertices->push_back(vertex);
      }
      // A derived normal depends on neighboring positions and topology, so
      // the caller's authored ranges do not bound it. When the caller bounds
      // its edit (known ranges, or a topology-only edit), diff against the
      // resident payload instead: only vertices whose packed value changed
      // are uploaded, and an edit that changes none keeps the payload. An
      // unbounded vertex edit keeps the full-payload contract.
      const bool derived = normals.generated ||
                           normals.degenerate_count != 0U ||
                           tangents.generated ||
                           tangents.degenerate_count != 0U;
      const bool bounded = !has_vertex_aspect || change.vertex_ranges_known;
      std::optional<std::vector<ElementRange>> derived_ranges;
      if (derived && bounded && !created && entry.vertices &&
          entry.vertices->size() == vertices->size()) {
        derived_ranges = ChangedVertexRanges(*entry.vertices, *vertices);
      }
      if (!derived_ranges || !derived_ranges->empty()) {
        entry.vertices = std::move(vertices);
        entry.vertex_revision = change.resource_revision;
        entry.vertex_ranges = derived_ranges ? std::move(*derived_ranges)
                              : derived      ? std::vector<ElementRange>{}
                                             : change.vertex_ranges;
      }
      entry.has_normals = !descriptor.normals.empty();
      entry.generated_normals = normals.generated;
      entry.degenerate_normal_count =
          static_cast<std::uint32_t>(normals.degenerate_count);
      entry.has_colors = !descriptor.colors.empty();
      entry.has_texcoords = !descriptor.texcoords.empty();
      entry.has_tangents = !descriptor.tangents.empty();
      entry.generated_tangents = tangents.generated;
      entry.degenerate_tangent_count =
          static_cast<std::uint32_t>(tangents.degenerate_count);
      entry.unresolved_tangent_count =
          static_cast<std::uint32_t>(tangents.unresolved_count);
      entry.tangent_handedness_conflicts =
          static_cast<std::uint32_t>(tangents.handedness_conflicts);
    }
    entry.double_sided = descriptor.double_sided;
    if (created || change.HasAspect(ChangeAspect::Topology)) {
      entry.topology_revision = change.resource_revision;
    }
    if (created ||
        (change.HasAspect(ChangeAspect::Topology) &&
            (!change.index_ranges_known || !change.index_ranges.empty()))) {
      entry.indices = std::make_shared<const std::vector<std::uint32_t>>(
          descriptor.indices);
      entry.index_revision = change.resource_revision;
      entry.index_ranges = change.index_ranges;
    }
    if (created ||
        change.HasAspect(ChangeAspect::MaterialPartition)) {
      entry.material_partition_revision = change.resource_revision;
    }
  }

  void ApplyGaussian(const RenderWorld& world, const Change& change) {
    if (change.change_kind == ChangeKind::Removed) {
      gaussians.erase(change.handle);
      return;
    }
    auto& entry = gaussians[change.handle];
    entry.particle_base_revision = entry.revision;
    entry.revision = change.resource_revision;
    entry.particle_ranges = change.particle_ranges;
    const auto& descriptor =
        world.Get(GaussianHandle::FromValue(change.handle));
    const bool created = change.change_kind == ChangeKind::Created;
    if (created || change.HasAspect(ChangeAspect::GaussianPositions)) {
      entry.positions_revision = change.resource_revision;
      entry.positions = std::make_shared<const std::vector<Vec3>>(
          descriptor.positions);
    }
    if (created || change.HasAspect(ChangeAspect::GaussianCovariance)) {
      entry.covariance_revision = change.resource_revision;
      entry.covariances =
          std::make_shared<const std::vector<Covariance3>>(
              descriptor.covariances);
    }
    if (created || change.HasAspect(ChangeAspect::GaussianOpacity)) {
      entry.opacity_revision = change.resource_revision;
      entry.opacities = std::make_shared<const std::vector<float>>(
          descriptor.opacities);
    }
    if (created || change.HasAspect(ChangeAspect::GaussianRadiance)) {
      entry.radiance_revision = change.resource_revision;
      entry.spherical_harmonics_degree =
          descriptor.spherical_harmonics_degree;
      entry.spherical_harmonics_coefficients =
          std::make_shared<const std::vector<Vec3>>(
              descriptor.spherical_harmonics_coefficients);
    }
    if (created || change.HasAspect(ChangeAspect::GaussianPolicy)) {
      entry.policy_revision = change.resource_revision;
      entry.projection_mode = descriptor.projection_mode;
      entry.sorting_mode = descriptor.sorting_mode;
    }
    if (created || change.HasAspect(ChangeAspect::Transform)) {
      entry.transform_revision = change.resource_revision;
      entry.transform = descriptor.transform;
    }
    if (created || change.HasAspect(ChangeAspect::Visibility)) {
      entry.visibility_revision = change.resource_revision;
      entry.visible = descriptor.visible;
    }
  }

  MaterialRecord BuildMaterial(
      std::uint64_t handle, const MaterialEntry& entry,
      std::uint64_t record_revision,
      std::vector<MaterialFallbackRecord>& fallbacks) const {
    const auto& material = entry.descriptor;
    MaterialRecord record;
    record.material = handle;
    record.revision = std::max(entry.revision, record_revision);
    record.parameter_revision = entry.parameter_revision;
    record.feature_revision = entry.feature_revision;
    record.module_revision = entry.module_revision;
    record.resource_binding_revision = entry.resource_binding_revision;
    record.parameters = material.parameters;
    record.alpha_mode = material.alpha_mode;
    record.double_sided = material.double_sided;
    record.features = material.features;
    record.module = material.module;
    record.generated_parameters = material.generated_parameters;
    record.generated_resources = material.generated_resources;
    if (record.alpha_mode == AlphaMode::Blended) {
      record.alpha_mode = AlphaMode::Opaque;
      fallbacks.push_back(
          {handle, MaterialFallbackCode::UnsupportedAlphaBlend,
              "alpha blend is unsupported; using opaque fallback"});
    }
    if (material.base_color_texture &&
        HasMaterialFeature(record.features,
            MaterialFeature::BaseColorTexture)) {
      const auto texture =
          texture_indices.find(material.base_color_texture->texture.value());
      const auto sampler =
          sampler_indices.find(material.base_color_texture->sampler.value());
      if (texture == texture_indices.end()) {
        record.features = static_cast<MaterialFeature>(
            static_cast<std::uint32_t>(record.features) &
            ~static_cast<std::uint32_t>(MaterialFeature::BaseColorTexture));
        fallbacks.push_back(
            {handle, MaterialFallbackCode::MissingTexture,
                "base-color texture is unavailable; using constant color"});
      } else if (sampler == sampler_indices.end()) {
        record.features = static_cast<MaterialFeature>(
            static_cast<std::uint32_t>(record.features) &
            ~static_cast<std::uint32_t>(MaterialFeature::BaseColorTexture));
        fallbacks.push_back(
            {handle, MaterialFallbackCode::MissingSampler,
                "base-color sampler is unavailable; using constant color"});
      } else {
        record.base_color_texture = TextureBindingRecord{
            static_cast<std::uint32_t>(texture->second),
            static_cast<std::uint32_t>(sampler->second),
            material.base_color_texture->texcoord_set};
      }
    }
    if (material.normal_texture &&
        HasMaterialFeature(record.features, MaterialFeature::NormalTexture)) {
      const auto texture =
          texture_indices.find(material.normal_texture->texture.value());
      const auto sampler =
          sampler_indices.find(material.normal_texture->sampler.value());
      if (texture == texture_indices.end() ||
          sampler == sampler_indices.end()) {
        record.features = static_cast<MaterialFeature>(
            static_cast<std::uint32_t>(record.features) &
            ~static_cast<std::uint32_t>(MaterialFeature::NormalTexture));
        const bool missing_texture = texture == texture_indices.end();
        fallbacks.push_back({handle,
            missing_texture ? MaterialFallbackCode::MissingTexture
                            : MaterialFallbackCode::MissingSampler,
            missing_texture
                ? "normal texture is unavailable; normal mapping is disabled"
                : "normal sampler is unavailable; normal mapping is "
                  "disabled"});
      } else {
        record.normal_texture = TextureBindingRecord{
            static_cast<std::uint32_t>(texture->second),
            static_cast<std::uint32_t>(sampler->second),
            material.normal_texture->texcoord_set};
      }
    }
    const auto resolve_texture = [&](const auto& binding, MaterialFeature feature,
                                     const char* input, const char* fallback)
        -> std::optional<TextureBindingRecord> {
      if (!binding || !HasMaterialFeature(record.features, feature)) {
        return std::nullopt;
      }
      const auto texture = texture_indices.find(binding->texture.value());
      const auto sampler = sampler_indices.find(binding->sampler.value());
      const bool missing_texture = texture == texture_indices.end();
      if (missing_texture || sampler == sampler_indices.end()) {
        record.features = static_cast<MaterialFeature>(
            static_cast<std::uint32_t>(record.features) &
            ~static_cast<std::uint32_t>(feature));
        fallbacks.push_back({handle,
            missing_texture ? MaterialFallbackCode::MissingTexture
                            : MaterialFallbackCode::MissingSampler,
            std::string(input) +
                (missing_texture ? " texture" : " sampler") +
                " is unavailable; " + fallback});
        return std::nullopt;
      }
      return TextureBindingRecord{static_cast<std::uint32_t>(texture->second),
          static_cast<std::uint32_t>(sampler->second), binding->texcoord_set};
    };
    record.metallic_texture = resolve_texture(material.metallic_texture,
        MaterialFeature::MetallicTexture, "metallic", "using the constant");
    record.roughness_texture = resolve_texture(material.roughness_texture,
        MaterialFeature::RoughnessTexture, "roughness", "using the constant");
    record.emissive_texture = resolve_texture(material.emissive_texture,
        MaterialFeature::EmissiveTexture, "emissive", "disabling emission");
    if (HasMaterialFeature(material.features, MaterialFeature::EmissiveTexture) &&
        !record.emissive_texture) {
      record.parameters.emissive_radiance = {};
    }
    record.opacity_texture = resolve_texture(material.opacity_texture,
        MaterialFeature::OpacityTexture, "opacity", "using the existing alpha");
    return record;
  }

  void EraseMaterialFallbacks(FrameSnapshot& next,
      std::uint64_t handle) const {
    const auto fallback_index = next.material_fallbacks.lower_bound_index(
        handle,
        [](const MaterialFallbackRecord& candidate, std::uint64_t value) {
          return candidate.material < value;
        });
    auto fallback = next.material_fallbacks.begin() +
                    static_cast<std::ptrdiff_t>(fallback_index);
    while (fallback != next.material_fallbacks.end() &&
           fallback->material == handle) {
      fallback = next.material_fallbacks.erase(fallback);
    }
  }

  void InsertMaterialFallbacks(
      FrameSnapshot& next,
      std::vector<MaterialFallbackRecord> fallbacks) const {
    for (auto& replacement : fallbacks) {
      const auto key = std::tie(replacement.material, replacement.code);
      const auto position_index = next.material_fallbacks.lower_bound_index(
          key, [](const MaterialFallbackRecord& candidate, const auto& key) {
            return std::tie(candidate.material, candidate.code) < key;
          });
      const auto position = next.material_fallbacks.begin() +
                            static_cast<std::ptrdiff_t>(position_index);
      next.material_fallbacks.insert(position, std::move(replacement));
      ++next.build_counters.copied_records;
    }
  }

  DenseTableUpdate UpdateMaterials(FrameSnapshot& next,
      const SnapshotDelta& delta,
      bool initialize) {
    auto& counters = next.build_counters;
    DenseTableUpdate update;
    if (initialize && !materials.empty()) {
      std::vector<MaterialRecord> records;
      std::vector<MaterialFallbackRecord> fallbacks;
      records.reserve(materials.size());
      material_indices.clear();
      for (const auto& [handle, entry] : materials) {
        ++counters.visited_records;
        ++counters.copied_records;
        material_indices.emplace_hint(material_indices.end(), handle,
            records.size());
        records.push_back(
            BuildMaterial(handle, entry, next.revision, fallbacks));
      }
      std::stable_sort(
          fallbacks.begin(), fallbacks.end(),
          [](const MaterialFallbackRecord& lhs,
              const MaterialFallbackRecord& rhs) {
            return std::tie(lhs.material, lhs.code) <
                   std::tie(rhs.material, rhs.code);
          });
      counters.copied_records += fallbacks.size();
      next.materials.assign(std::move(records));
      next.material_fallbacks.assign(std::move(fallbacks));
      ++counters.fully_rebuilt_tables;
      return update;
    }

    for (const auto handle : delta.materials.removals) {
      const auto found = material_indices.find(handle);
      if (found == material_indices.end()) {
        continue;
      }
      ++counters.visited_records;
      EraseMaterialFallbacks(next, handle);
      const auto index = found->second;
      const auto last_index = next.materials.size() - 1U;
      const auto displaced = next.materials.back().material;
      next.materials.erase_unordered(index);
      material_indices.erase(found);
      if (index != last_index) {
        material_indices.at(displaced) = index;
        update.displaced_handles.push_back(displaced);
      }
    }

    for (const auto handle : delta.materials.upserts) {
      const auto found = materials.find(handle);
      if (found == materials.end()) {
        throw std::logic_error(
            "snapshot upsert references an unknown material");
      }
      std::vector<MaterialFallbackRecord> fallbacks;
      auto record =
          BuildMaterial(handle, found->second, next.revision, fallbacks);
      ++counters.visited_records;
      ++counters.copied_records;
      const auto index = material_indices.find(handle);
      if (index == material_indices.end()) {
        material_indices.emplace(handle, next.materials.size());
        next.materials.push_back(std::move(record));
      } else {
        next.materials.replace(index->second, std::move(record));
      }
      EraseMaterialFallbacks(next, handle);
      InsertMaterialFallbacks(next, std::move(fallbacks));
    }
    return update;
  }

  std::optional<DrawRecord> BuildDraw(
      const InstanceRecord& instance,
      std::uint64_t draw_revision,
      std::optional<std::size_t> known_instance_index = std::nullopt) const {
    if (!instance.visible) {
      return std::nullopt;
    }
    const auto geometry = geometry_indices.find(instance.mesh);
    const auto material = material_indices.find(instance.material);
    if (geometry == geometry_indices.end() ||
        material == material_indices.end()) {
      return std::nullopt;
    }
    std::size_t instance_index{};
    if (known_instance_index) {
      instance_index = *known_instance_index;
    } else {
      const auto found = instance_indices.find(instance.instance);
      if (found == instance_indices.end()) {
        throw std::logic_error("draw references an unknown instance");
      }
      instance_index = found->second;
    }
    const auto draw = draw_ids.find(instance.instance);
    if (draw == draw_ids.end()) {
      throw std::logic_error("draw references an instance without identity");
    }
    return DrawRecord{static_cast<std::uint32_t>(geometry->second),
        static_cast<std::uint32_t>(material->second),
        static_cast<std::uint32_t>(instance_index),
        StableSortKey(instance.material, instance.mesh),
        instance.instance,
        draw->second,
        draw_revision};
  }

  using DrawOrderKey = std::tuple<std::uint64_t, std::uint64_t>;

  static DrawOrderKey OrderKey(const DrawRecord& draw) {
    return {draw.sort_key, draw.instance};
  }

  static void SetDrawUpsertIndices(
      FrameSnapshot& next,
      const std::map<std::uint64_t, DrawOrderKey>& upsert_keys) {
    auto& delta = next.delta->draws;
    delta.upsert_indices.clear();
    delta.upsert_indices.reserve(delta.upserts.size());
    if (delta.upserts.size() == next.draws.size()) {
      std::unordered_map<std::uint64_t, std::uint32_t> indices;
      indices.reserve(next.draws.size());
      for (std::size_t index = 0; index < next.draws.size(); ++index) {
        if (index > std::numeric_limits<std::uint32_t>::max()) {
          throw std::length_error(
              "snapshot draw table exceeds 32-bit indices");
        }
        indices.emplace(next.draws[index].draw,
            static_cast<std::uint32_t>(index));
      }
      for (const auto draw : delta.upserts) {
        const auto index = indices.find(draw);
        if (index == indices.end()) {
          throw std::logic_error(
              "draw upsert has no matching snapshot record");
        }
        delta.upsert_indices.push_back(index->second);
      }
      return;
    }
    for (const auto draw : delta.upserts) {
      const auto key = upsert_keys.find(draw);
      if (key == upsert_keys.end()) {
        throw std::logic_error("draw upsert has no final order key");
      }
      const auto index = next.draws.lower_bound_index(
          key->second,
          [](const DrawRecord& candidate, const DrawOrderKey& value) {
            return OrderKey(candidate) < value;
          });
      if (index == next.draws.size() || next.draws[index].draw != draw) {
        throw std::logic_error("draw upsert has no matching snapshot record");
      }
      if (index > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("snapshot draw table exceeds 32-bit indices");
      }
      delta.upsert_indices.push_back(static_cast<std::uint32_t>(index));
    }
  }

  void UpdateDraws(FrameSnapshot& next, bool initialize,
      std::vector<DirtyDraw> dirty_instances) const {
    auto& counters = next.build_counters;
    std::map<std::uint64_t, DrawOrderKey> upsert_keys;
    std::stable_sort(
        dirty_instances.begin(), dirty_instances.end(),
        [](const DirtyDraw& lhs, const DirtyDraw& rhs) {
          return lhs.instance < rhs.instance;
        });
    dirty_instances.erase(
        std::unique(dirty_instances.begin(), dirty_instances.end(),
            [](const DirtyDraw& lhs, const DirtyDraw& rhs) {
              return lhs.instance == rhs.instance;
            }),
        dirty_instances.end());
    if (initialize) {
      std::vector<DrawRecord> draws;
      draws.reserve(next.instances.size());
      std::size_t instance_index{};
      for (const auto& instance : next.instances) {
        ++counters.visited_records;
        if (auto draw = BuildDraw(instance, next.revision, instance_index)) {
          next.delta->draws.upserts.push_back(draw->draw);
          draws.push_back(std::move(*draw));
        }
        ++instance_index;
      }
      std::stable_sort(draws.begin(), draws.end(),
          [](const DrawRecord& lhs, const DrawRecord& rhs) {
            return std::tie(lhs.sort_key, lhs.instance) <
                   std::tie(rhs.sort_key, rhs.instance);
          });
      counters.rebuilt_draws = draws.size();
      next.draws.assign(std::move(draws));
      SortAndUnique(next.delta->draws);
      SetDrawUpsertIndices(next, upsert_keys);
      ++counters.fully_rebuilt_tables;
      return;
    }

    for (const auto& dirty : dirty_instances) {
      std::optional<std::uint64_t> previous_draw;
      if (dirty.previous_sort_key) {
        const auto key = std::tuple{*dirty.previous_sort_key, dirty.instance};
        const auto draw_index = next.draws.lower_bound_index(
            key,
            [](const DrawRecord& candidate, const auto& value) {
              return std::tie(candidate.sort_key, candidate.instance) < value;
            });
        if (draw_index != next.draws.size() &&
            next.draws[draw_index].instance == dirty.instance) {
          previous_draw = next.draws[draw_index].draw;
          next.draws.erase(next.draws.begin() +
                           static_cast<std::ptrdiff_t>(draw_index));
        }
      }

      std::optional<std::uint64_t> replacement_draw;
      const auto instance = instance_indices.find(dirty.instance);
      if (instance != instance_indices.end()) {
        if (auto replacement =
                BuildDraw(next.instances[instance->second], next.revision)) {
          replacement_draw = replacement->draw;
          upsert_keys.insert_or_assign(replacement->draw,
              OrderKey(*replacement));
          const auto key =
              std::tie(replacement->sort_key, replacement->instance);
          const auto position_index = next.draws.lower_bound_index(
              key,
              [](const DrawRecord& candidate, const auto& value) {
                return std::tie(candidate.sort_key, candidate.instance) < value;
              });
          const auto position = next.draws.begin() +
                                static_cast<std::ptrdiff_t>(position_index);
          next.draws.insert(position, std::move(*replacement));
        }
      }
      if (previous_draw && previous_draw != replacement_draw) {
        next.delta->draws.removals.push_back(*previous_draw);
      }
      if (replacement_draw) {
        next.delta->draws.upserts.push_back(*replacement_draw);
      }
      ++counters.rebuilt_draws;
    }
    SortAndUnique(next.delta->draws);
    SetDrawUpsertIndices(next, upsert_keys);
  }

  using DependencyIndex =
      std::map<std::uint64_t, std::set<std::uint64_t>>;

  static void AddDependency(DependencyIndex& dependencies,
      std::uint64_t resource,
      std::uint64_t dependent) {
    auto& dependents = dependencies[resource];
    dependents.insert(dependents.end(), dependent);
  }

  static void RemoveDependency(DependencyIndex& dependencies,
      std::uint64_t resource,
      std::uint64_t dependent) {
    const auto found = dependencies.find(resource);
    if (found == dependencies.end()) {
      return;
    }
    found->second.erase(dependent);
    if (found->second.empty()) {
      dependencies.erase(found);
    }
  }

  void AddMaterialDependencies(std::uint64_t handle,
      const MaterialDescriptor& descriptor) {
    for (const auto& binding :
        {descriptor.base_color_texture, descriptor.normal_texture,
            descriptor.metallic_texture, descriptor.roughness_texture,
            descriptor.emissive_texture, descriptor.opacity_texture}) {
      if (binding) {
        AddDependency(texture_materials, binding->texture.value(), handle);
        AddDependency(sampler_materials, binding->sampler.value(), handle);
      }
    }
    for (const auto& entry : descriptor.generated_resources.entries) {
      for (const auto& value : entry.values) {
        if (value.texture.valid()) {
          AddDependency(texture_materials, value.texture.value(), handle);
        }
        if (value.sampler.valid()) {
          AddDependency(sampler_materials, value.sampler.value(), handle);
        }
      }
    }
  }

  void RemoveMaterialDependencies(std::uint64_t handle,
      const MaterialDescriptor& descriptor) {
    for (const auto& binding :
        {descriptor.base_color_texture, descriptor.normal_texture,
            descriptor.metallic_texture, descriptor.roughness_texture,
            descriptor.emissive_texture, descriptor.opacity_texture}) {
      if (binding) {
        RemoveDependency(texture_materials, binding->texture.value(), handle);
        RemoveDependency(sampler_materials, binding->sampler.value(), handle);
      }
    }
    for (const auto& entry : descriptor.generated_resources.entries) {
      for (const auto& value : entry.values) {
        if (value.texture.valid()) {
          RemoveDependency(texture_materials, value.texture.value(), handle);
        }
        if (value.sampler.valid()) {
          RemoveDependency(sampler_materials, value.sampler.value(), handle);
        }
      }
    }
  }

  void AddInstanceDependencies(std::uint64_t handle,
      const InstanceDescriptor& descriptor) {
    AddDependency(mesh_instances, descriptor.mesh.value(), handle);
    AddDependency(material_instances, descriptor.material.value(), handle);
  }

  void RemoveInstanceDependencies(std::uint64_t handle,
      const InstanceDescriptor& descriptor) {
    RemoveDependency(mesh_instances, descriptor.mesh.value(), handle);
    RemoveDependency(material_instances, descriptor.material.value(), handle);
  }

  void AppendDependentMaterials(ResourceDelta& material_delta,
      const DependencyIndex& dependencies,
      const std::vector<std::uint64_t>& resources)
      const {
    for (const auto resource : resources) {
      const auto found = dependencies.find(resource);
      if (found == dependencies.end()) {
        continue;
      }
      for (const auto material : found->second) {
        if (materials.contains(material)) {
          material_delta.upserts.push_back(material);
        }
      }
    }
  }

  void AppendDirtyDraw(std::vector<DirtyDraw>& dirty_draws,
      std::uint64_t handle) const {
    const auto found = instances.find(handle);
    if (found == instances.end()) {
      return;
    }
    const auto& descriptor = found->second.descriptor;
    dirty_draws.push_back(
        {handle, StableSortKey(descriptor.material.value(),
                     descriptor.mesh.value())});
  }

  void AppendDependentDraws(std::vector<DirtyDraw>& dirty_draws,
      const DependencyIndex& dependencies,
      const std::vector<std::uint64_t>& resources) const {
    for (const auto resource : resources) {
      const auto found = dependencies.find(resource);
      if (found == dependencies.end()) {
        continue;
      }
      for (const auto instance : found->second) {
        AppendDirtyDraw(dirty_draws, instance);
      }
    }
  }

  void RebuildSnapshot(SnapshotDelta delta,
      std::vector<DirtyDraw> dirty_instances = {}) {
    const auto previous = snapshot;
    auto next = std::make_shared<FrameSnapshot>(*previous);
    next->source_id = source_id;
    next->revision = revision;
    const bool initialize = previous->source_id != source_id;
    Normalize(delta);
    next->delta = std::move(delta);
    next->build_counters = {};
    std::map<std::uint64_t, std::pair<std::uint64_t, std::uint64_t>>
        previous_geometry_versions;
    for (const auto handle : next->delta->geometries.upserts) {
      const auto index = geometry_indices.find(handle);
      if (index != geometry_indices.end()) {
        const auto& record = next->geometries[index->second];
        previous_geometry_versions.emplace(
            handle,
            std::pair{record.vertex_revision, record.index_revision});
      }
    }
    const auto geometry_update = UpdateTable(
        next->geometries, geometry_indices, meshes,
        next->delta->geometries,
        [](const GeometryRecord& record) { return record.mesh; },
        [](std::uint64_t handle, const MeshEntry& entry) {
          return GeometryRecord{
              handle,
              entry.points_revision,
              entry.primvar_revision,
              entry.topology_revision,
              entry.material_partition_revision,
              entry.vertex_revision,
              entry.index_revision,
              entry.vertex_base_revision,
              entry.index_base_revision,
              entry.vertex_ranges,
              entry.index_ranges,
              entry.vertices,
              entry.indices,
              entry.has_normals,
              entry.has_colors,
              entry.has_texcoords,
              entry.generated_normals,
              entry.degenerate_normal_count,
              entry.double_sided,
              entry.has_tangents,
              entry.generated_tangents,
              entry.degenerate_tangent_count,
              entry.unresolved_tangent_count,
              entry.tangent_handedness_conflicts,
              entry.position_bounds};
        },
        next->build_counters, initialize);
    std::vector<std::uint64_t> changed_geometry_records;
    changed_geometry_records.reserve(next->delta->geometries.upserts.size());
    for (const auto handle : next->delta->geometries.upserts) {
      const auto index = geometry_indices.find(handle);
      if (index == geometry_indices.end()) {
        continue;
      }
      const auto& record = next->geometries[index->second];
      const auto previous_version = previous_geometry_versions.find(handle);
      if (previous_version == previous_geometry_versions.end() ||
          previous_version->second !=
              std::pair{record.vertex_revision, record.index_revision}) {
        changed_geometry_records.push_back(handle);
      }
    }
    next->delta->geometries.upserts.insert(
        next->delta->geometries.upserts.end(),
        geometry_update.displaced_handles.begin(),
        geometry_update.displaced_handles.end());
    SortAndUnique(next->delta->geometries);
    const auto gaussian_update = UpdateTable(
        next->gaussians, gaussian_indices, gaussians,
        next->delta->gaussians,
        [](const GaussianRecord& record) { return record.gaussian; },
        [](std::uint64_t handle, const GaussianEntry& entry) {
          return GaussianRecord{
              handle,
              entry.revision,
              entry.positions_revision,
              entry.covariance_revision,
              entry.opacity_revision,
              entry.radiance_revision,
              entry.policy_revision,
              entry.transform_revision,
              entry.visibility_revision,
              entry.particle_base_revision,
              entry.particle_ranges,
              entry.positions,
              entry.covariances,
              entry.opacities,
              entry.spherical_harmonics_degree,
              entry.spherical_harmonics_coefficients,
              entry.projection_mode,
              entry.sorting_mode,
              entry.transform,
              entry.visible};
        },
        next->build_counters, initialize);
    next->delta->gaussians.upserts.insert(
        next->delta->gaussians.upserts.end(),
        gaussian_update.displaced_handles.begin(),
        gaussian_update.displaced_handles.end());
    SortAndUnique(next->delta->gaussians);
    const auto texture_update = UpdateTable(
        next->textures, texture_indices, textures, next->delta->textures,
        [](const TextureRecord& record) { return record.texture; },
        [](std::uint64_t handle, const TextureEntry& entry) {
          return TextureRecord{handle, entry.revision, entry.width,
              entry.height, entry.format, entry.pixels};
        },
        next->build_counters, initialize);
    next->delta->textures.upserts.insert(
        next->delta->textures.upserts.end(),
        texture_update.displaced_handles.begin(),
        texture_update.displaced_handles.end());
    SortAndUnique(next->delta->textures);
    const auto sampler_update = UpdateTable(
        next->samplers, sampler_indices, samplers, next->delta->samplers,
        [](const SamplerRecord& record) { return record.sampler; },
        [](std::uint64_t handle, const SamplerEntry& entry) {
          const auto& sampler = entry.descriptor;
          return SamplerRecord{handle, entry.revision, sampler.min_filter,
              sampler.mag_filter, sampler.address_u,
              sampler.address_v};
        },
        next->build_counters, initialize);
    next->delta->samplers.upserts.insert(
        next->delta->samplers.upserts.end(),
        sampler_update.displaced_handles.begin(),
        sampler_update.displaced_handles.end());
    SortAndUnique(next->delta->samplers);

    AppendDependentMaterials(next->delta->materials, texture_materials,
        next->delta->textures.removals);
    AppendDependentMaterials(next->delta->materials, texture_materials,
        texture_update.displaced_handles);
    AppendDependentMaterials(next->delta->materials, sampler_materials,
        next->delta->samplers.removals);
    AppendDependentMaterials(next->delta->materials, sampler_materials,
        sampler_update.displaced_handles);
    SortAndUnique(next->delta->materials);
    const auto changed_material_records = next->delta->materials.upserts;
    const auto material_update =
        UpdateMaterials(*next, *next->delta, initialize);
    next->delta->materials.upserts.insert(
        next->delta->materials.upserts.end(),
        material_update.displaced_handles.begin(),
        material_update.displaced_handles.end());
    SortAndUnique(next->delta->materials);
    const auto instance_update = UpdateTable(
        next->instances, instance_indices, instances,
        next->delta->instances,
        [](const InstanceRecord& record) { return record.instance; },
        [](std::uint64_t handle, const InstanceEntry& entry) {
          const auto& instance = entry.descriptor;
          return InstanceRecord{handle,
              entry.revision,
              entry.transform_revision,
              entry.visibility_revision,
              entry.material_binding_revision,
              instance.mesh.value(),
              instance.material.value(),
              instance.transform,
              instance.visible,
              IsTransformMirrored(instance.transform)};
        },
        next->build_counters, initialize);
    next->delta->instances.upserts.insert(
        next->delta->instances.upserts.end(),
        instance_update.displaced_handles.begin(),
        instance_update.displaced_handles.end());
    SortAndUnique(next->delta->instances);

    AppendDependentDraws(dirty_instances, mesh_instances,
        next->delta->geometries.removals);
    AppendDependentDraws(dirty_instances, mesh_instances,
        changed_geometry_records);
    AppendDependentDraws(dirty_instances, mesh_instances,
        geometry_update.displaced_handles);
    AppendDependentDraws(dirty_instances, material_instances,
        next->delta->materials.removals);
    AppendDependentDraws(dirty_instances, material_instances,
        changed_material_records);
    AppendDependentDraws(dirty_instances, material_instances,
        material_update.displaced_handles);
    for (const auto handle : instance_update.displaced_handles) {
      AppendDirtyDraw(dirty_instances, handle);
    }
    UpdateDraws(*next, initialize, std::move(dirty_instances));

    next->view = {};
    next->projection = {};
    next->front_face = FrontFaceWinding::Clockwise;
    next->instance_orientation_revision = instance_orientation_revision;
    if (active_camera.valid()) {
      const auto camera = cameras.find(active_camera.value());
      if (camera != cameras.end()) {
        next->view = camera->second.view;
        next->projection = camera->second.projection;
        next->front_face = camera->second.front_face;
      }
    }
    const auto light_update = UpdateTable(
        next->lights, light_indices, lights, next->delta->lights,
        [](const LightRecord& record) { return record.light; },
        [](std::uint64_t handle, const LightEntry& entry) {
          const auto& light = entry.descriptor;
          return LightRecord{handle, entry.revision, light.type, light.color,
              light.intensity, light.transform, light.spot_cone, light.shadow_enabled};
        },
        next->build_counters, initialize);
    next->delta->lights.upserts.insert(
        next->delta->lights.upserts.end(),
        light_update.displaced_handles.begin(),
        light_update.displaced_handles.end());
    SortAndUnique(next->delta->lights);
    SetUpsertIndices(next->delta->geometries, geometry_indices);
    SetUpsertIndices(next->delta->gaussians, gaussian_indices);
    SetUpsertIndices(next->delta->textures, texture_indices);
    SetUpsertIndices(next->delta->samplers, sampler_indices);
    SetUpsertIndices(next->delta->materials, material_indices);
    SetUpsertIndices(next->delta->instances, instance_indices);
    SetUpsertIndices(next->delta->lights, light_indices);
    snapshot = std::move(next);
  }

  std::map<std::uint64_t, MeshEntry> meshes;
  std::map<std::uint64_t, GaussianEntry> gaussians;
  std::map<std::uint64_t, MaterialEntry> materials;
  std::map<std::uint64_t, TextureEntry> textures;
  std::map<std::uint64_t, SamplerEntry> samplers;
  std::map<std::uint64_t, InstanceEntry> instances;
  std::uint64_t instance_orientation_revision{};
  std::map<std::uint64_t, CameraDescriptor> cameras;
  std::map<std::uint64_t, LightEntry> lights;
  std::map<std::uint64_t, std::size_t> geometry_indices;
  std::map<std::uint64_t, std::size_t> gaussian_indices;
  std::map<std::uint64_t, std::size_t> texture_indices;
  std::map<std::uint64_t, std::size_t> sampler_indices;
  std::map<std::uint64_t, std::size_t> material_indices;
  std::map<std::uint64_t, std::size_t> instance_indices;
  std::map<std::uint64_t, std::size_t> light_indices;
  std::map<std::uint64_t, std::uint64_t> draw_ids;
  DependencyIndex texture_materials;
  DependencyIndex sampler_materials;
  DependencyIndex mesh_instances;
  DependencyIndex material_instances;
  CameraHandle active_camera;
  std::uint64_t source_id{g_snapshot_source.fetch_add(
      1, std::memory_order_relaxed)};
  std::uint64_t revision{};
  std::uint64_t next_draw_id{1};
  std::shared_ptr<const FrameSnapshot> snapshot{
      std::make_shared<FrameSnapshot>()};
};

SceneExtractor::SceneExtractor() : impl_(std::make_unique<Impl>()) {
}
SceneExtractor::~SceneExtractor() = default;
SceneExtractor::SceneExtractor(SceneExtractor&&) noexcept = default;
SceneExtractor& SceneExtractor::operator=(SceneExtractor&&) noexcept = default;

void SceneExtractor::Apply(const RenderWorld& world, const ChangeSet& changes) {
  if (changes.revision < impl_->revision) {
    throw std::invalid_argument("cannot apply an older RenderWorld revision");
  }
  if (changes.empty()) {
    if (changes.revision != impl_->revision) {
      throw std::invalid_argument("empty ChangeSet skips an extraction revision");
    }
    return;
  }
  if (changes.revision != impl_->revision + 1U) {
    throw std::invalid_argument("ChangeSet revisions must be applied in order");
  }

  SnapshotDelta delta;
  delta.base_revision = impl_->revision;
  std::vector<DirtyDraw> dirty_draw_instances;

  for (const auto& change : changes.changes) {
    const auto erase = change.change_kind == ChangeKind::Removed;
    if (change.object_kind == ObjectKind::Camera) {
      delta.camera_changed = true;
    } else if (change.object_kind == ObjectKind::RenderSettings) {
      delta.render_settings_changed = true;
    } else {
      auto& resources = DeltaFor(delta, change.object_kind);
      (erase ? resources.removals : resources.upserts)
          .push_back(change.handle);
    }
    if (change.object_kind == ObjectKind::Instance) {
      std::optional<std::uint64_t> previous_sort_key;
      const auto found = impl_->instances.find(change.handle);
      if (found != impl_->instances.end()) {
        const auto& descriptor = found->second.descriptor;
        previous_sort_key = StableSortKey(descriptor.material.value(),
            descriptor.mesh.value());
      }
      dirty_draw_instances.push_back({change.handle, previous_sort_key});
    }
    switch (change.object_kind) {
    case ObjectKind::Mesh:
      impl_->ApplyMesh(world, change);
      break;
    case ObjectKind::Gaussian:
      impl_->ApplyGaussian(world, change);
      break;
    case ObjectKind::Material:
      if (erase) {
        const auto found = impl_->materials.find(change.handle);
        if (found != impl_->materials.end()) {
          impl_->RemoveMaterialDependencies(change.handle,
              found->second.descriptor);
        }
        impl_->materials.erase(change.handle);
      } else {
        auto found = impl_->materials.find(change.handle);
        MaterialEntry entry;
        if (found != impl_->materials.end()) {
          entry = found->second;
          impl_->RemoveMaterialDependencies(change.handle,
              found->second.descriptor);
        }
        entry.revision = change.resource_revision;
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::MaterialParameters)) {
          entry.parameter_revision = change.resource_revision;
        }
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::MaterialFeatures)) {
          entry.feature_revision = change.resource_revision;
        }
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::MaterialModule)) {
          entry.module_revision = change.resource_revision;
        }
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::MaterialResources)) {
          entry.resource_binding_revision = change.resource_revision;
        }
        entry.descriptor =
            world.Get(MaterialHandle::FromValue(change.handle));
        impl_->AddMaterialDependencies(change.handle, entry.descriptor);
        impl_->materials.insert_or_assign(impl_->materials.end(),
            change.handle, std::move(entry));
      }
      break;
    case ObjectKind::Texture:
      if (erase) {
        impl_->textures.erase(change.handle);
      } else {
        const auto& texture =
            world.Get(TextureHandle::FromValue(change.handle));
        impl_->textures.insert_or_assign(
            impl_->textures.end(), change.handle,
            TextureEntry{change.resource_revision, texture.width,
                texture.height, texture.format,
                std::make_shared<const std::vector<std::uint8_t>>(
                    texture.pixels)});
      }
      break;
    case ObjectKind::Sampler:
      if (erase) {
        impl_->samplers.erase(change.handle);
      } else {
        impl_->samplers.insert_or_assign(
            impl_->samplers.end(), change.handle,
            SamplerEntry{change.resource_revision,
                world.Get(SamplerHandle::FromValue(change.handle))});
      }
      break;
    case ObjectKind::Instance:
      if (erase) {
        const auto found = impl_->instances.find(change.handle);
        if (found != impl_->instances.end()) {
          impl_->RemoveInstanceDependencies(change.handle,
              found->second.descriptor);
        }
        if (found != impl_->instances.end() &&
            IsTransformMirrored(found->second.descriptor.transform)) {
          ++impl_->instance_orientation_revision;
        }
        impl_->instances.erase(change.handle);
        impl_->draw_ids.erase(change.handle);
      } else {
        auto found = impl_->instances.find(change.handle);
        InstanceEntry entry;
        if (found != impl_->instances.end()) {
          entry = found->second;
          impl_->RemoveInstanceDependencies(change.handle,
              found->second.descriptor);
        }
        entry.revision = change.resource_revision;
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::Transform)) {
          entry.transform_revision = change.resource_revision;
        }
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::Visibility)) {
          entry.visibility_revision = change.resource_revision;
        }
        if (change.change_kind == ChangeKind::Created ||
            change.HasAspect(ChangeAspect::MaterialBinding)) {
          entry.material_binding_revision = change.resource_revision;
        }
        const bool was_mirrored = found != impl_->instances.end() &&
            IsTransformMirrored(found->second.descriptor.transform);
        entry.descriptor =
            world.Get(InstanceHandle::FromValue(change.handle));
        if (IsTransformMirrored(entry.descriptor.transform) != was_mirrored) {
          ++impl_->instance_orientation_revision;
        }
        impl_->AddInstanceDependencies(change.handle, entry.descriptor);
        impl_->instances.insert_or_assign(
            impl_->instances.end(), change.handle, std::move(entry));
        if (!impl_->draw_ids.contains(change.handle)) {
          if (impl_->next_draw_id == 0) {
            throw std::length_error("SceneExtractor draw identity exhausted");
          }
          impl_->draw_ids.emplace(change.handle, impl_->next_draw_id++);
        }
      }
      break;
    case ObjectKind::Camera:
      if (erase) {
        impl_->cameras.erase(change.handle);
      } else {
        impl_->cameras.insert_or_assign(
            impl_->cameras.end(), change.handle,
            world.Get(CameraHandle::FromValue(change.handle)));
      }
      break;
    case ObjectKind::Light:
      if (erase) {
        impl_->lights.erase(change.handle);
      } else {
        impl_->lights.insert_or_assign(
            impl_->lights.end(), change.handle,
            LightEntry{change.resource_revision,
                world.Get(LightHandle::FromValue(change.handle))});
      }
      break;
    case ObjectKind::RenderSettings:
      // Render settings are frame/host state and are consumed outside the
      // extracted draw model until render requests are introduced.
      break;
    }
  }

  impl_->revision = changes.revision;
  impl_->RebuildSnapshot(std::move(delta), std::move(dirty_draw_instances));
}

void SceneExtractor::SetActiveCamera(CameraHandle camera) {
  if (impl_->active_camera == camera) {
    return;
  }
  impl_->active_camera = camera;
  SnapshotDelta delta;
  delta.base_revision = impl_->revision;
  delta.camera_changed = true;
  impl_->RebuildSnapshot(std::move(delta));
}

std::shared_ptr<const FrameSnapshot> SceneExtractor::snapshot() const noexcept {
  return impl_->snapshot;
}

} // namespace merlin::extraction
