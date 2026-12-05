#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <merlin/core/change_set.hpp>
#include <merlin/core/types.hpp>
#include <merlin/extraction/persistent_table.hpp>

namespace merlin::extraction {

struct DrawVertex {
  Vec3 position;
  Vec3 normal{0.0F, 0.0F, 1.0F};
  Vec4 color{1.0F, 1.0F, 1.0F, 1.0F};
  Vec2 texcoord{};
  // Tangent xyz and handedness w (+/-1). A zero tangent has no vertex frame;
  // shading uses the screen-space derivative frame.
  Vec4 tangent{};
};

struct MeshPositionBounds {
  Vec3 minimum;
  Vec3 maximum;
};

// Snapshot records are keyed by the serialized RenderWorld handle value, which
// packs the slot index and generation, plus the resource revision. A reused
// slot therefore never aliases a retired resource, and consumers may cache GPU
// state per (handle, revision) pair without consulting the RenderWorld.

struct GeometryRecord {
  std::uint64_t mesh{};
  // Source aspects retain independent revisions. The packed vertex payload
  // changes when either points_revision or primvar_revision changes.
  std::uint64_t points_revision{};
  std::uint64_t primvar_revision{};
  std::uint64_t topology_revision{};
  std::uint64_t material_partition_revision{};
  std::uint64_t vertex_revision{};
  std::uint64_t index_revision{};
  // Ranges are relative to the matching base revision. A consumer may apply
  // them only when its resident revision equals the base; otherwise it must
  // fall back to the complete immutable payload.
  std::uint64_t vertex_base_revision{};
  std::uint64_t index_base_revision{};
  std::vector<ElementRange> vertex_ranges;
  std::vector<ElementRange> index_ranges;
  std::shared_ptr<const std::vector<DrawVertex>> vertices;
  std::shared_ptr<const std::vector<std::uint32_t>> indices;
  // has_normals reports authored normals. Missing normals are generated
  // smooth by shared Mesh attribute preparation, so every vertex payload
  // carries a usable normal; degenerate authored normals are repaired.
  bool has_normals{};
  bool has_colors{};
  bool has_texcoords{};
  bool generated_normals{};
  std::uint32_t degenerate_normal_count{};
  bool double_sided{};
  // has_tangents reports authored tangents. Missing tangents are generated
  // from texcoord set 0; vertices without a usable frame, including vertices
  // shared by opposite UV handedness (tangent_handedness_conflicts), carry a
  // zero tangent and are counted in unresolved_tangent_count.
  bool has_tangents{};
  bool generated_tangents{};
  std::uint32_t degenerate_tangent_count{};
  std::uint32_t unresolved_tangent_count{};
  std::uint32_t tangent_handedness_conflicts{};
  std::optional<MeshPositionBounds> position_bounds;
};

struct GaussianRecord {
  std::uint64_t gaussian{};
  std::uint64_t revision{};
  std::uint64_t positions_revision{};
  std::uint64_t covariance_revision{};
  std::uint64_t opacity_revision{};
  std::uint64_t radiance_revision{};
  std::uint64_t policy_revision{};
  std::uint64_t transform_revision{};
  std::uint64_t visibility_revision{};
  // Particle ranges cover every payload aspect changed at `revision`. A GPU
  // consumer may use them only when resident at particle_base_revision.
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

struct TextureRecord {
  std::uint64_t texture{};
  std::uint64_t revision{};
  std::uint32_t width{};
  std::uint32_t height{};
  TextureFormat format{TextureFormat::Rgba8Unorm};
  std::shared_ptr<const std::vector<std::uint8_t>> pixels;
};

struct SamplerRecord {
  std::uint64_t sampler{};
  std::uint64_t revision{};
  FilterMode min_filter{FilterMode::Linear};
  FilterMode mag_filter{FilterMode::Linear};
  AddressMode address_u{AddressMode::Repeat};
  AddressMode address_v{AddressMode::Repeat};
};

struct TextureBindingRecord {
  std::uint32_t texture_index{};
  std::uint32_t sampler_index{};
  std::uint32_t texcoord_set{};
};

struct MaterialRecord {
  std::uint64_t material{};
  std::uint64_t revision{};
  std::uint64_t parameter_revision{};
  std::uint64_t feature_revision{};
  std::uint64_t module_revision{};
  std::uint64_t resource_binding_revision{};
  MaterialParameterBlock parameters;
  std::optional<TextureBindingRecord> base_color_texture;
  std::optional<TextureBindingRecord> normal_texture;
  std::optional<TextureBindingRecord> metallic_texture;
  std::optional<TextureBindingRecord> roughness_texture;
  std::optional<TextureBindingRecord> emissive_texture;
  std::optional<TextureBindingRecord> opacity_texture;
  AlphaMode alpha_mode{AlphaMode::Opaque};
  bool double_sided{};
  MaterialFeature features{MaterialFeature::None};
  std::optional<MaterialModule> module;
  MaterialParameterState generated_parameters;
  MaterialResourceState generated_resources;
};

enum class MaterialFallbackCode {
  MissingTexture,
  MissingSampler,
  UnsupportedAlphaBlend,
};

struct MaterialFallbackRecord {
  std::uint64_t material{};
  MaterialFallbackCode code{};
  std::string message;
};

struct InstanceRecord {
  std::uint64_t instance{};
  std::uint64_t revision{};
  std::uint64_t transform_revision{};
  std::uint64_t visibility_revision{};
  std::uint64_t material_binding_revision{};
  std::uint64_t mesh{};
  std::uint64_t material{};
  Mat4 transform;
  bool visible{true};
  // det(upper 3x3 of transform) < 0; the draw's effective winding reverses.
  bool mirrored{};
};

struct DrawRecord {
  std::uint32_t geometry_index{};
  std::uint32_t material_index{};
  std::uint32_t instance_index{};
  std::uint64_t sort_key{};
  // SceneExtractor-produced draws retain the serialized instance handle so a
  // localized visibility or binding edit can replace only its dependent draw.
  std::uint64_t instance{};
  // Stable within one SceneExtractor source. This identity is independent of
  // the draw's sorted table position and survives transform, visibility,
  // material-binding, and dense resource-table index changes. IDs are never
  // reused by a source, so a removed and recreated logical draw cannot alias
  // completion-delayed GPU residency.
  std::uint64_t draw{};
  // Snapshot revision at which the draw record or one of its referenced GPU
  // Scene records last changed. Resource content remains in its own record,
  // but a fresh completion-safe resource slot must also replace dependent draw
  // records so their physical table references stay current.
  std::uint64_t revision{};
};

struct LightRecord {
  std::uint64_t light{};
  std::uint64_t revision{};
  LightType type{LightType::Directional};
  Vec3 color{1.0F, 1.0F, 1.0F};
  float intensity{1.0F};
  Mat4 transform;
  SpotLightCone spot_cone;
  bool shadow_enabled{};
  RectLightShape rect_shape;
  DiskLightShape disk_shape;
};

// Incremental resource changes between two snapshots from the same
// SceneExtractor. Upserts name records present in the new snapshot; removals
// name handles that are no longer present. Consumers must use the delta only
// when both source_id and base_revision match their resident snapshot. A
// missing delta, a different source, or a revision gap requires full
// reconciliation.
struct ResourceDelta {
  std::vector<std::uint64_t> upserts;
  std::vector<std::uint64_t> removals;
  // Dense table index for each matching upsert. Indices are snapshot-local and
  // may change when a removal displaces the final record. Consumers should
  // validate the handle at the supplied index and fall back to reconciliation
  // when reading snapshots produced by an older implementation that omitted
  // this additive field.
  std::vector<std::uint32_t> upsert_indices;
};

struct SnapshotDelta {
  std::uint64_t base_revision{};
  ResourceDelta geometries;
  ResourceDelta gaussians;
  ResourceDelta textures;
  ResourceDelta samplers;
  ResourceDelta materials;
  ResourceDelta instances;
  ResourceDelta lights;
  bool camera_changed{};
  bool render_settings_changed{};
  // Draw deltas are keyed by DrawRecord::draw rather than by the instance
  // handle. upsert_indices names each matching record's final position in the
  // sort-key-ordered draw table, so persistent consumers do not need a linear
  // identity scan after a localized edit.
  ResourceDelta draws;
};

// CPU work performed to construct this immutable snapshot. Resource records
// exclude draws, which are reported separately because draw updates are
// derived from resource and instance dependencies.
struct SnapshotBuildCounters {
  std::uint64_t visited_records{};
  std::uint64_t copied_records{};
  std::uint64_t rebuilt_draws{};
  std::uint64_t fully_rebuilt_tables{};
};

// Immutable result of one committed RenderWorld revision. Geometry payloads
// are shared between consecutive snapshots when the mesh did not change, so
// holding a snapshot across frame latency does not copy vertex data.
struct FrameSnapshot {
  // Non-zero only for snapshots produced by SceneExtractor. Together with
  // revision it prevents two independent RenderWorld timelines from being
  // mistaken for the same persistent resource stream.
  std::uint64_t source_id{};
  std::uint64_t revision{};
  std::optional<SnapshotDelta> delta;
  SnapshotBuildCounters build_counters;
  PersistentTable<GeometryRecord> geometries;
  PersistentTable<GaussianRecord> gaussians;
  PersistentTable<TextureRecord> textures;
  PersistentTable<SamplerRecord> samplers;
  PersistentTable<MaterialRecord> materials;
  PersistentTable<MaterialFallbackRecord> material_fallbacks;
  PersistentTable<InstanceRecord> instances;
  PersistentTable<DrawRecord> draws;
  PersistentTable<LightRecord> lights;
  Mat4 view;
  Mat4 projection;
  FrontFaceWinding front_face{FrontFaceWinding::Clockwise};
  // Advances whenever any instance's mirrored state changes, so consumers
  // that group draws by winding can reuse their grouping across transform
  // edits that keep every handedness.
  std::uint64_t instance_orientation_revision{};
};

} // namespace merlin::extraction
