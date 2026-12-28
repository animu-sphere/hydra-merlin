#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <merlin/render/output_transform.hpp>
#include <merlin/core/material_diagnostic.hpp>
#include <merlin/core/render_product.hpp>
#include <merlin/extraction/frame_snapshot.hpp>
#include <merlin/extraction/gaussian_preparation.hpp>

namespace merlin::render {

struct GpuScenePackedFrameUpdate;

inline constexpr std::uint32_t kBackendContractVersion = 22;
inline constexpr std::uint32_t kRendererSettingsSchemaVersion = 5;

enum class BackendKind { Vulkan,
  Metal };
enum class BackendRequest { Automatic,
  Vulkan,
  Metal };
enum class PresentationMode { Automatic,
  Offscreen,
  Native,
  Host };
enum class RenderPath { Forward,
  ExperimentalVisibility };
enum class GpuDrivenIndexedMode { Disabled,
  Prefer,
  Require };
enum class GpuDrivenGaussianMode { Disabled,
  Prefer,
  Require };
enum class GaussianRasterPath { SortedStream,
  Tiled };
enum class GaussianTileSchedule { None, Flat, DirectChildLists };
enum class GaussianTileOverflowReason : std::uint32_t {
  None = 0, FlatPairs = 1, CoarsePairs = 2, ChildPairs = 3, PaddedSpans = 4
};
enum class LightingMode { Diagnostic,
  Environment,
  Authored };
enum class AlphaPolicy { Opaque,
  Mask,
  Blend };
// Normal is the final shading normal Ns. The surface views render the shared
// Forward surface context as unlit RGB; see the surface geometry design.
enum class DebugView { None,
  Color,
  Depth,
  PrimId,
  InstanceId,
  Normal,
  GeometricNormal,
  ShadingNormalBase,
  FrontFacing,
  Tangent,
  Bitangent };
enum class TelemetryMode { Off,
  Basic,
  Detailed };

[[nodiscard]] constexpr std::string_view BackendKindName(
    BackendKind kind) noexcept {
  switch (kind) {
  case BackendKind::Vulkan:
    return "vulkan";
  case BackendKind::Metal:
    return "metal";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view BackendRequestName(
    BackendRequest request) noexcept {
  switch (request) {
  case BackendRequest::Automatic:
    return "automatic";
  case BackendRequest::Vulkan:
    return "vulkan";
  case BackendRequest::Metal:
    return "metal";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view PresentationModeName(
    PresentationMode mode) noexcept {
  switch (mode) {
  case PresentationMode::Automatic:
    return "automatic";
  case PresentationMode::Offscreen:
    return "offscreen";
  case PresentationMode::Native:
    return "native";
  case PresentationMode::Host:
    return "host";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view RenderPathName(
    RenderPath path) noexcept {
  switch (path) {
  case RenderPath::Forward:
    return "forward";
  case RenderPath::ExperimentalVisibility:
    return "experimental-visibility";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view GpuDrivenIndexedModeName(
    GpuDrivenIndexedMode mode) noexcept {
  switch (mode) {
  case GpuDrivenIndexedMode::Disabled:
    return "disabled";
  case GpuDrivenIndexedMode::Prefer:
    return "prefer";
  case GpuDrivenIndexedMode::Require:
    return "require";
  }
  return "unknown";
}

struct GpuDrivenIndexedSettings {
  GpuDrivenIndexedMode mode{GpuDrivenIndexedMode::Disabled};
  std::uint32_t visibility_mask{~std::uint32_t{}};
  bool enable_visibility_mask_culling{true};
  bool enable_frustum_culling{true};

  friend constexpr bool operator==(const GpuDrivenIndexedSettings&,
      const GpuDrivenIndexedSettings&) = default;
};

[[nodiscard]] constexpr std::string_view GpuDrivenGaussianModeName(
    GpuDrivenGaussianMode mode) noexcept {
  switch (mode) {
  case GpuDrivenGaussianMode::Disabled:
    return "disabled";
  case GpuDrivenGaussianMode::Prefer:
    return "prefer";
  case GpuDrivenGaussianMode::Require:
    return "require";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view GaussianRasterPathName(
    GaussianRasterPath path) noexcept {
  switch (path) {
  case GaussianRasterPath::SortedStream:
    return "sorted-stream";
  case GaussianRasterPath::Tiled:
    return "tiled";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view GaussianTileScheduleName(
    GaussianTileSchedule schedule) noexcept {
  switch (schedule) {
  case GaussianTileSchedule::None: return "none";
  case GaussianTileSchedule::Flat: return "flat";
  case GaussianTileSchedule::DirectChildLists: return "direct-child-lists";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view GaussianTileOverflowReasonName(
    GaussianTileOverflowReason reason) noexcept {
  switch (reason) {
  case GaussianTileOverflowReason::None: return "none";
  case GaussianTileOverflowReason::FlatPairs: return "flat-pairs";
  case GaussianTileOverflowReason::CoarsePairs: return "coarse-pairs";
  case GaussianTileOverflowReason::ChildPairs: return "child-pairs";
  case GaussianTileOverflowReason::PaddedSpans: return "padded-spans";
  }
  return "unknown";
}

// Gaussian execution policy. Enabled, the GPU prepares, sorts, and
// rasterizes the frame's Gaussians instead of the CPU-sorted reference
// stream; the raster path draws the sorted stream or bins it into screen
// tiles composited in compute. Prefer records an explicit fallback for any
// stage the backend cannot select; Require reports Unsupported instead.
struct GpuDrivenGaussianSettings {
  GpuDrivenGaussianMode mode{GpuDrivenGaussianMode::Disabled};
  GaussianRasterPath raster{GaussianRasterPath::SortedStream};
  // Zero selects the backend's bounded default. A small explicit capacity can
  // exercise the GPU overflow fallback without changing the scene.
  std::uint32_t tile_pair_capacity{};
  // Use alpha-aware ellipse bounds in GPU tile binning. False selects Exact.
  bool adaptive_tile_bounds{};
  // Opt in to direct child lists on the measured Metal tile profile.
  bool high_resolution_tiles{};
  // Evaluated SH colors were trained against sRGB images.
  bool srgb_radiance{};

  friend constexpr bool operator==(const GpuDrivenGaussianSettings&,
      const GpuDrivenGaussianSettings&) = default;
};

[[nodiscard]] constexpr std::string_view LightingModeName(
    LightingMode mode) noexcept {
  switch (mode) {
  case LightingMode::Diagnostic:
    return "diagnostic";
  case LightingMode::Environment:
    return "environment";
  case LightingMode::Authored:
    return "authored";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view ToneMappingName(
    ToneMapping mode) noexcept {
  switch (mode) {
  case ToneMapping::None:
    return "none";
  case ToneMapping::Reinhard:
    return "reinhard";
  case ToneMapping::Aces:
    return "aces";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view AlphaPolicyName(
    AlphaPolicy policy) noexcept {
  switch (policy) {
  case AlphaPolicy::Opaque:
    return "opaque";
  case AlphaPolicy::Mask:
    return "mask";
  case AlphaPolicy::Blend:
    return "blend";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view DebugViewName(
    DebugView view) noexcept {
  switch (view) {
  case DebugView::None:
    return "none";
  case DebugView::Color:
    return "color";
  case DebugView::Depth:
    return "depth";
  case DebugView::PrimId:
    return "prim-id";
  case DebugView::InstanceId:
    return "instance-id";
  case DebugView::Normal:
    return "normal";
  case DebugView::GeometricNormal:
    return "geometric-normal";
  case DebugView::ShadingNormalBase:
    return "shading-normal-base";
  case DebugView::FrontFacing:
    return "front-facing";
  case DebugView::Tangent:
    return "tangent";
  case DebugView::Bitangent:
    return "bitangent";
  }
  return "unknown";
}

[[nodiscard]] constexpr std::string_view TelemetryModeName(
    TelemetryMode mode) noexcept {
  switch (mode) {
  case TelemetryMode::Off:
    return "off";
  case TelemetryMode::Basic:
    return "basic";
  case TelemetryMode::Detailed:
    return "detailed";
  }
  return "unknown";
}

// Host-neutral configuration vocabulary. A field being representable does not
// imply that every backend implements it; ValidateRendererSettings binds the
// versioned request to the selected backend's reported capabilities.
struct RendererSettings {
  std::uint32_t schema_version{kRendererSettingsSchemaVersion};
  BackendRequest backend{BackendRequest::Automatic};
  PresentationMode presentation_mode{PresentationMode::Automatic};
  RenderPath render_path{RenderPath::Forward};
  GpuDrivenIndexedSettings gpu_driven_indexed;
  GpuDrivenGaussianSettings gpu_driven_gaussian;
  Aov aov{Aov::Color};
  LightingMode lighting_mode{LightingMode::Diagnostic};
  float exposure_ev{};
  ToneMapping tone_mapping{ToneMapping::Reinhard};
  AlphaPolicy alpha_policy{AlphaPolicy::Opaque};
  DebugView debug_view{DebugView::None};
  bool validation{};
  TelemetryMode telemetry{TelemetryMode::Basic};

  friend constexpr bool operator==(const RendererSettings&,
      const RendererSettings&) = default;
};

struct RendererSettingsValidationError {
  std::string code;
  std::string message;
};

struct BackendSelection {
  BackendRequest requested{BackendRequest::Automatic};
  BackendKind selected{BackendKind::Vulkan};
  bool automatic{};
  std::string reason;
};

struct RendererLimits {
  std::uint32_t max_image_dimension_2d{};
  std::uint32_t max_frames_in_flight{};
  std::uint32_t sampled_image_slots{};
  std::uint32_t sampler_slots{};
};

// Only renderer-meaning capabilities cross this boundary. Driver/API details
// remain available from each backend's own diagnostic interface.
struct RendererCapabilities {
  std::uint32_t contract_version{kBackendContractVersion};
  BackendKind backend{BackendKind::Vulkan};
  std::string backend_name;
  std::string device_name;
  bool bindless_textures{};
  bool asynchronous_upload{};
  bool timestamp_queries{};
  // Device stage samples for Gaussian preparation, sort and raster. A backend
  // may still expose total command timing when this finer sampling is absent.
  bool gaussian_gpu_stage_timestamps{};
  bool external_presentation{};
  bool cpu_readback{};
  bool validation_enabled{};
  bool generated_materials{};
  // True only when this backend instance has the device features and
  // persistent GPU Scene configuration required by indexed-indirect Forward.
  bool gpu_driven_indexed{};
  // True when this backend instance can prepare, sort, and rasterize
  // Gaussians on the GPU. Tiled raster may still fall back per frame when
  // the target formats cannot be storage images.
  bool gpu_driven_gaussian{};
  RendererLimits limits;
};

// Returns a stable error code and human-readable reason for the first invalid
// field. When capabilities are supplied, backend and presentation/path
// capability mismatches are rejected as well as malformed schema values.
[[nodiscard]] std::optional<RendererSettingsValidationError>
ValidateRendererSettings(
    const RendererSettings& settings,
    const RendererCapabilities* capabilities = nullptr);

struct RendererStatistics {
  std::uint64_t frames_submitted{};
  std::uint64_t frames_presented{};
  std::uint64_t presentation_recreates{};
  std::uint64_t validation_messages{};
  std::uint64_t uploaded_bytes{};
  std::uint64_t readback_bytes{};
  std::uint64_t presentation_copy_bytes{};
  std::uint64_t aov_image_export_count{};
  std::uint64_t active_aov_image_leases{};
  struct Residency {
    bool memory_budget_available{};
    bool bindless_tables{};
    std::uint64_t vram_heap_capacity_bytes{};
    std::uint64_t vram_heap_budget_bytes{};
    std::uint64_t vram_heap_usage_bytes{};
    std::uint64_t vram_heap_available_bytes{};
    std::uint64_t configured_vram_limit_bytes{};
    std::uint64_t effective_vram_limit_bytes{};
    std::uint64_t renderer_allocated_bytes{};
    std::uint64_t renderer_peak_allocated_bytes{};
    std::uint64_t geometry_capacity_bytes{};
    std::uint64_t geometry_resident_bytes{};
    std::uint64_t geometry_peak_resident_bytes{};
    std::uint64_t geometry_retiring_bytes{};
    std::uint64_t gaussian_capacity_bytes{};
    std::uint64_t gaussian_resident_bytes{};
    std::uint64_t gaussian_peak_resident_bytes{};
    std::uint64_t gaussian_retiring_bytes{};
    std::uint64_t gaussian_upload_ring_capacity_bytes{};
    std::uint64_t gaussian_upload_ring_in_flight_bytes{};
    std::uint64_t upload_ring_capacity_bytes{};
    std::uint64_t upload_ring_in_flight_bytes{};
    std::uint64_t upload_ring_peak_in_flight_bytes{};
    std::uint32_t geometry_blocks{};
    std::uint32_t gaussian_blocks{};
    std::uint32_t gaussian_resources{};
    std::uint32_t texture_slots_capacity{};
    std::uint32_t texture_slots_in_use{};
    std::uint32_t texture_slots_retiring{};
    std::uint32_t sampler_slots_capacity{};
    std::uint32_t sampler_slots_in_use{};
    std::uint32_t sampler_slots_retiring{};
    std::uint32_t unique_sampler_count{};
  } residency;
};

struct FrameTimings {
  std::uint64_t upload_ns{};
  std::uint64_t gaussian_preparation_ns{};
  std::uint64_t gaussian_attribute_upload_ns{};
  std::uint64_t gaussian_prepared_upload_ns{};
  std::uint64_t gaussian_gpu_sort_ns{};
  std::uint64_t gaussian_gpu_tile_ns{};
  std::uint64_t gaussian_raster_ns{};
  std::uint64_t command_recording_ns{};
  std::uint64_t queue_submission_ns{};
  std::uint64_t completion_wait_ns{};
  std::uint64_t readback_ns{};
  std::uint64_t presentation_ns{};
  std::uint64_t gpu_execution_ns{};
  std::uint64_t backend_total_ns{};
  // GPU timestamp span; zero when the path or timestamps are unavailable.
  std::uint64_t gaussian_gpu_preparation_ns{};
};

struct FrameTelemetry {
  std::uint64_t draw_count{};
  std::uint64_t triangle_count{};
  std::uint64_t upload_bytes{};
  std::uint64_t readback_bytes{};
  std::uint64_t allocation_count{};
  std::uint64_t pipeline_creation_count{};
  std::uint64_t present_count{};
  std::uint64_t presentation_copy_bytes{};
  std::uint64_t visible_primitive_count{};
  std::uint64_t gaussian_candidate_count{};
  std::uint64_t gaussian_visible_count{};
  std::uint64_t gaussian_hidden_count{};
  std::uint64_t gaussian_opacity_culled_count{};
  std::uint64_t gaussian_frustum_culled_count{};
  std::uint64_t gaussian_invalid_culled_count{};
  std::uint64_t gaussian_sorted_count{};
  std::uint64_t gaussian_sorting_policy_fallback_count{};
  std::uint64_t gaussian_preparation_cache_hits{};
  std::uint64_t gaussian_preparation_cache_misses{};
  std::uint64_t gaussian_draw_count{};
  std::uint64_t gaussian_attribute_upload_bytes{};
  std::uint64_t gaussian_attribute_copy_range_count{};
  std::uint64_t gaussian_attribute_generation_count{};
  std::uint64_t gaussian_upload_bytes{};
  // Contribution rejection in GPU preparation, included in GPU opacity culls.
  std::uint64_t gaussian_gpu_pre_sort_culled_count{};
  // GPU-driven Gaussian execution. sorted_count is the verified GPU sort
  // output and raster_instance_count the records the GPU-sorted draws
  // consumed; tile_raster_frame_count is one when compute tile raster
  // produced the image, and tile_raster_overflow_fallback_count one when
  // binning overflowed and the device kept the sorted-stream draws.
  // fallback_count counts stages that could not be selected.
  std::uint64_t gaussian_gpu_sorted_count{};
  std::uint64_t gaussian_gpu_raster_instance_count{};
  std::uint64_t gaussian_gpu_tile_pair_capacity{};
  std::uint64_t gaussian_gpu_tile_requested_pair_count{};
  // Pairs saved by adaptive binning over the records that reached this stage.
  std::uint64_t gaussian_gpu_tile_rejected_pair_count{};
  std::uint64_t gaussian_gpu_tile_culled_record_count{};
  std::uint64_t gaussian_gpu_tile_clamped_record_count{};
  std::uint64_t gaussian_gpu_tile_raster_frame_count{};
  // Saturated tiles reached the existing transmittance floor at every
  // in-viewport pixel. Early-terminated tiles also skipped later batches.
  std::uint64_t gaussian_gpu_tile_saturated_count{};
  std::uint64_t gaussian_gpu_tile_early_terminated_count{};
  // One when a backend uses floating-point Gaussian color accumulation.
  std::uint64_t gaussian_float_color_frame_count{};
  std::uint64_t gaussian_gpu_tile_raster_overflow_fallback_count{};
  GaussianTileSchedule gaussian_gpu_tile_schedule{GaussianTileSchedule::None};
  GaussianTileOverflowReason gaussian_gpu_tile_overflow_reason{GaussianTileOverflowReason::None};
  // Logical fine-tile entries counted by Metal's direct child schedule.
  std::uint64_t gaussian_gpu_tile_child_pair_count{};
  std::uint64_t gaussian_gpu_fallback_count{};
  // ABI-v1 persistent GPU Scene payload copied from a caller-packed update.
  // Backends record one native copy for each packed dirty range. Staging
  // reservation/growth remains visible so a static frame can prove that it
  // performed no upload work.
  std::uint64_t gpu_scene_upload_bytes{};
  std::uint64_t gpu_scene_copy_range_count{};
  std::uint64_t gpu_scene_staging_reserved_bytes{};
  std::uint64_t gpu_scene_staging_growth_count{};
  std::uint64_t gpu_scene_staging_growth_bytes{};
  std::uint64_t gpu_scene_draw_count{};
  std::uint64_t gpu_driven_candidate_draw_count{};
  std::uint64_t gpu_driven_visible_draw_count{};
  std::uint64_t gpu_driven_visibility_mask_culled_count{};
  std::uint64_t gpu_driven_frustum_culled_count{};
  std::uint64_t gpu_driven_indirect_draw_count{};
  // Zero when the backend reuses an unchanged resident candidate sequence.
  std::uint64_t gpu_driven_candidate_upload_bytes{};
  // Vulkan Mesh CPU preparation visits; excludes conventional draw recording.
  std::uint64_t mesh_cpu_draw_visit_count{};
  std::uint64_t gpu_driven_fallback_count{};
  std::uint64_t requested_aov_mask{};
  std::uint64_t rendered_aov_mask{};
  std::uint64_t cpu_readback_aov_mask{};
  std::uint64_t requested_aov_count{};
  std::uint64_t rendered_aov_count{};
  std::uint64_t cpu_readback_aov_count{};
  std::uint64_t wait_count{};
  std::uint64_t resolve_count{};
  std::uint64_t map_count{};
  std::uint64_t buffer_allocation_bytes{};
  std::uint64_t image_allocation_bytes{};
  std::uint64_t geometry_cache_misses{};
  std::uint64_t texture_cache_hits{};
  std::uint64_t texture_cache_misses{};
  std::uint64_t geometry_reconcile_count{};
  std::uint64_t texture_reconcile_count{};
  std::uint64_t sampler_reconcile_count{};
  std::uint64_t shader_module_cache_misses{};
  std::uint64_t descriptor_pool_creation_count{};
  std::uint64_t descriptor_allocation_count{};
  std::uint64_t descriptor_update_count{};
  std::uint64_t bindless_sampled_image_descriptor_update_count{};
  std::uint64_t bindless_sampler_descriptor_update_count{};
  std::uint64_t generated_material_draw_count{};
  std::uint64_t generated_material_fallback_count{};
  std::uint64_t aov_image_export_count{};
  MaterialFallbackEvidence material_fallbacks;
};

struct RenderProductRequest {
  Aov aov{Aov::Color};
  bool cpu_readback{true};

  friend constexpr bool operator==(const RenderProductRequest&,
      const RenderProductRequest&) = default;
};

class PresentationTarget {
public:
  PresentationTarget() = default;
  PresentationTarget(std::uint64_t owner, std::uint64_t value) noexcept
      : owner_(owner), value_(value) {
  }

  [[nodiscard]] explicit operator bool() const noexcept {
    return value_ != 0;
  }
  [[nodiscard]] std::uint64_t owner() const noexcept {
    return owner_;
  }
  [[nodiscard]] std::uint64_t value() const noexcept {
    return value_;
  }

  friend constexpr bool operator==(const PresentationTarget&,
      const PresentationTarget&) = default;

private:
  std::uint64_t owner_{};
  std::uint64_t value_{};
};

class CompletionToken {
public:
  CompletionToken() = default;
  CompletionToken(std::uint64_t owner, std::uint64_t value) noexcept
      : owner_(owner), value_(value) {
  }

  [[nodiscard]] explicit operator bool() const noexcept {
    return value_ != 0;
  }
  [[nodiscard]] std::uint64_t owner() const noexcept {
    return owner_;
  }
  [[nodiscard]] std::uint64_t value() const noexcept {
    return value_;
  }

  friend constexpr bool operator==(const CompletionToken&,
      const CompletionToken&) = default;

private:
  std::uint64_t owner_{};
  std::uint64_t value_{};
};

struct ForwardDomeLight {
  TextureHandle rgbe_texture;
  Mat4 world_to_environment;
  // Maps a far-plane clip position to the environment direction, without
  // the camera translation.
  Mat4 clip_to_environment;
  std::array<Vec4, 9> diffuse_environment{};
  Vec3 radiance_scale{1.0F, 1.0F, 1.0F};
  bool camera_visible{true};
  // Optional linear RGBA8 atlas produced by BuildSpecularEnvironment.
  TextureHandle specular_texture;
};

struct ForwardLightingSettings {
  // Hydra supplies the lights visible to its render pass. An empty explicit
  // light set has no diagnostic directional or packaged environment fill.
  bool explicit_lights{};
  std::optional<ForwardDomeLight> dome;
};

enum class MeshDisplayMode { Smooth, Flat, Geometry, Wireframe,
  WireframeOnSurface, Points, HiddenSurfaceWireframe };

struct MeshDisplayVertex {
  Vec3 position;
  Vec4 color;
};

struct MeshDisplayDraw {
  std::shared_ptr<const std::vector<MeshDisplayVertex>> vertices;
  Mat4 transform;
  std::uint32_t prim_id{};
  std::uint32_t instance_id{};
};

struct MeshDisplaySettings {
  MeshDisplayMode mode{MeshDisplayMode::Smooth};
  Vec4 wire_color{};
  float point_size{3.0F};
  std::vector<MeshDisplayDraw> draws;
};

struct MeshAovIds {
  std::uint32_t prim_id{};
  std::uint32_t instance_id{};
};

// Maps full renderer handles to host-facing IDs. Packed GPU Scene instances
// already carry caller-supplied IDs.
using MeshAovIdOverrides = std::unordered_map<std::uint64_t, MeshAovIds>;

[[nodiscard]] inline MeshAovIds ResolveMeshAovIds(
    const MeshAovIdOverrides& overrides, std::uint64_t mesh,
    std::uint64_t instance) {
  const auto found = overrides.find(instance);
  if (found != overrides.end()) {
    return found->second;
  }
  return {static_cast<std::uint32_t>(mesh),
      static_cast<std::uint32_t>(instance)};
}

struct RenderRequest {
  std::shared_ptr<const extraction::FrameSnapshot> snapshot;
  // Optional packed ABI-v1 table update. A backend accepts this only when it
  // was created with matching persistent GPU Scene capacities.
  std::shared_ptr<const GpuScenePackedFrameUpdate> gpu_scene_update;
  // Forward indexed-draw submission policy. Prefer records an explicit
  // fallback when the request or backend cannot select GPU-driven execution;
  // Require reports Unsupported instead.
  GpuDrivenIndexedSettings gpu_driven_indexed;
  // Gaussian execution policy; see GpuDrivenGaussianSettings.
  GpuDrivenGaussianSettings gpu_driven_gaussian;
  std::uint32_t width{512};
  std::uint32_t height{512};
  Vec4 clear_color{kDefaultClearColor};
  std::vector<RenderProductRequest> products{
      {Aov::Color, true}, {Aov::Depth, true}};
  PresentationTarget presentation;
  OutputTransformSettings output_transform;
  // Forward surface debug view (None, Normal, GeometricNormal,
  // ShadingNormalBase, FrontFacing, Tangent or Bitangent); other views are
  // rejected.
  DebugView debug_view{DebugView::None};
  ForwardLightingSettings forward_lighting;
  MeshDisplaySettings mesh_display;
  MeshAovIdOverrides mesh_aov_ids;
  extraction::GaussianPrimIds gaussian_prim_ids;
};

struct ImageRgba8 {
  RenderProduct product;
  std::uint32_t row_pitch_bytes{};
  std::vector<std::uint8_t> pixels;
};

struct ImageDepth32 {
  RenderProduct product;
  std::uint32_t row_pitch_bytes{};
  std::vector<float> pixels;
};

struct ImageUint32 {
  RenderProduct product;
  std::uint32_t row_pitch_bytes{};
  std::vector<std::uint32_t> pixels;
};

struct RenderResult {
  ImageRgba8 color;
  ImageDepth32 depth;
  ImageUint32 prim_id;
  ImageUint32 instance_id;
  std::vector<Aov> rendered_aovs;
  std::vector<Aov> cpu_readback_aovs;
  std::uint64_t scene_revision{};
  std::uint64_t completion_value{};
  FrameTimings timings;
  FrameTelemetry telemetry;
  std::vector<MaterialDiagnostic> material_diagnostics;
};

enum class RendererErrorCode {
  InvalidRequest,
  InvalidToken,
  ResourceBusy,
  Timeout,
  DeviceLost,
  Unsupported,
  BackendUnavailable,
  BackendFailure,
  ResourceExhausted,
};

[[nodiscard]] std::string_view RendererErrorCodeName(
    RendererErrorCode code) noexcept;

class RendererError : public std::runtime_error {
public:
  RendererError(RendererErrorCode code, std::string operation,
      std::string detail, std::int32_t native_code = 0);

  [[nodiscard]] RendererErrorCode code() const noexcept {
    return code_;
  }
  [[nodiscard]] const std::string& operation() const noexcept {
    return operation_;
  }
  [[nodiscard]] const std::string& detail() const noexcept {
    return detail_;
  }
  [[nodiscard]] std::int32_t native_code() const noexcept {
    return native_code_;
  }

private:
  RendererErrorCode code_;
  std::string operation_;
  std::string detail_;
  std::int32_t native_code_{};
};

class Backend {
public:
  virtual ~Backend() = default;

  [[nodiscard]] virtual const RendererCapabilities& capabilities()
      const noexcept = 0;
  [[nodiscard]] virtual RendererStatistics statistics() const noexcept = 0;
  [[nodiscard]] virtual std::optional<PresentationTarget>
  default_presentation_target() const noexcept = 0;
  // Declares the host's new presentation extent. Backends may defer the
  // native resize until the next presented RenderRequest, whose width/height
  // remain the authoritative extent for that frame.
  virtual void ResizePresentationTarget(PresentationTarget target,
      std::uint32_t width,
      std::uint32_t height) = 0;
  [[nodiscard]] virtual CompletionToken Submit(const RenderRequest& request) = 0;
  [[nodiscard]] virtual bool IsComplete(CompletionToken token) const = 0;
  [[nodiscard]] virtual RenderResult Resolve(
      CompletionToken token,
      std::chrono::nanoseconds timeout =
          std::chrono::nanoseconds::max()) = 0;
};

struct BackendCreateInfo {
  BackendRequest backend{BackendRequest::Automatic};
  bool enable_validation{};
  std::uint32_t frames_in_flight{3};
  // Optional host-owned sink for asynchronous backend diagnostics. The sink
  // must outlive the Backend and make Report thread-safe when the native API
  // can invoke diagnostics from worker threads.
  DiagnosticSink* diagnostic_sink{};
};

struct BackendAvailability {
  bool available{};
  std::string detail;
};

class BackendFactory {
public:
  virtual ~BackendFactory() = default;
  [[nodiscard]] virtual BackendKind kind() const noexcept = 0;
  [[nodiscard]] virtual BackendAvailability availability() const = 0;
  [[nodiscard]] virtual std::unique_ptr<Backend> Create(
      const BackendCreateInfo& info) const = 0;
};

// Selects an explicit backend or the platform preference from the factories
// supplied by the application. Core never owns native device/window state.
[[nodiscard]] std::unique_ptr<Backend> CreateBackend(
    const BackendCreateInfo& info, std::span<BackendFactory* const> factories,
    BackendSelection* selection = nullptr);

} // namespace merlin::render
