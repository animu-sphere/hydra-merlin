#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <merlin/core/material_abi.hpp>
#include <merlin/core/diagnostic.hpp>
#include <merlin/core/render_product.hpp>
#include <merlin/extraction/frame_snapshot.hpp>
#include <merlin/render/gpu_scene_packing.hpp>
#include <merlin/render/backend.hpp>
#include <merlin/render/output_transform.hpp>
#include <merlin/vulkan/bindless_resource_table.hpp>
#include <merlin/vulkan/descriptor_indexing.hpp>

namespace merlin::vulkan {

struct GeneratedMaterialParameterBinding {
  std::string name;
  MaterialValueType type{MaterialValueType::Unknown};
  std::uint32_t array_size{1};
  std::uint32_t offset{};
  std::uint32_t array_stride{};
};

struct GeneratedMaterialResourceBinding {
  std::string name;
  MaterialValueType type{MaterialValueType::Unknown};
  std::uint32_t array_size{1};
  // Texture2D uses `texture_binding`, Sampler uses `sampler_binding`, and a
  // CombinedTextureSampler uses both. These are target reflection results,
  // not part of the host-neutral material ABI.
  std::uint32_t texture_binding{};
  std::uint32_t sampler_binding{};
};

// Backend-owned description of a renderer-composed generated-material
// artifact. Logical module/reflection data stays in Core; only Vulkan needs the
// SPIR-V path and the target's concrete descriptor/offset layout.
struct GeneratedMaterialArtifact {
  std::string module_key;
  std::filesystem::path fragment;
  std::string fragment_entry_point{"main"};
  std::uint32_t parameter_binding{};
  std::uint32_t material_constants_binding{31};
  std::uint32_t parameter_buffer_size{};
  std::vector<GeneratedMaterialParameterBinding> parameter_bindings;
  std::vector<GeneratedMaterialResourceBinding> resource_bindings;
  MaterialTargetReflection reflection;
};

enum class PresentationOverlayPhase {
  Initialize,
  Render,
  Shutdown,
};

// Opaque native state offered only to a presentation-host callback. Keeping
// the handles integer-encoded lets the Vulkan backend retain ownership while a
// private host integration (Dear ImGui in merlin-viewport) records overlay
// draws into the backend's active swapchain render pass.
struct PresentationOverlayContext {
  PresentationOverlayPhase phase{PresentationOverlayPhase::Render};
  std::uintptr_t instance{};
  std::uintptr_t physical_device{};
  std::uintptr_t device{};
  std::uintptr_t queue{};
  std::uintptr_t render_pass{};
  std::uintptr_t command_buffer{};
  std::uint32_t api_version{};
  std::uint32_t queue_family{};
  std::uint32_t image_count{};
  std::uint32_t width{};
  std::uint32_t height{};
  std::uint32_t color_format{};
};

struct PresentationOptions {
  using CreateSurface = std::int32_t (*)(void* user_data,
      std::uintptr_t instance,
      std::uintptr_t* surface);
  using RenderOverlay = void (*)(void* user_data,
      const PresentationOverlayContext& context);

  // Supplied by a backend presentation adapter (GLFW in merlin-viewport).
  // Core and the viewport host never own or inspect the resulting surface.
  std::vector<std::string> required_instance_extensions;
  void* user_data{};
  CreateSurface create_surface{};
  // Optional host overlay. Initialize and Shutdown run while the device is
  // idle; Render runs inside a load-preserving swapchain render pass.
  void* overlay_user_data{};
  RenderOverlay render_overlay{};
  bool vsync{true};
};

// Application-owned Vulkan execution context used by host integrations such
// as HgiVulkan. The caller retains every handle for the Renderer lifetime and
// externally serializes access to graphics_queue. Renderer owns all resources,
// command pools, and synchronization objects it creates on the borrowed
// device, but never destroys or idles the application device, queue, physical
// device, or instance.
//
// Feature enablement is stated explicitly because querying physical-device
// support cannot prove which optional features the application enabled when it
// created VkDevice. The initial host path accepts the Vulkan 1.3 contract used
// by OpenUSD HgiVulkan, deliberately uses the conventional descriptor backend,
// and uses one graphics queue. Merlin-owned Vulkan contexts retain the Vulkan
// 1.4 product baseline.
struct BorrowedVulkanContext {
  std::uintptr_t instance{};
  std::uintptr_t physical_device{};
  std::uintptr_t device{};
  std::uintptr_t graphics_queue{};
  std::uint32_t graphics_queue_family{};
  std::uint32_t graphics_queue_index{};
  bool timeline_semaphore_enabled{};
  bool validation_enabled{};
  // Required with validation_enabled when RendererOptions requests validation
  // so renderer-owned validation telemetry can attach to the host instance.
  bool debug_utils_enabled{};
  // Required when indirect draws encode a non-zero firstInstance. Hosts must
  // report device enablement, not only physical-device support.
  bool draw_indirect_first_instance_enabled{};
  // Required by the opt-in GPU-driven path. As above, these state host device
  // enablement; physical-device support alone is insufficient.
  bool draw_indirect_count_enabled{};
  bool shader_draw_parameters_enabled{};
};

struct RendererOptions {
  bool enable_validation{};
  std::uint32_t frames_in_flight{3};
  DescriptorBackendRequest descriptor_backend{
      DescriptorBackendRequest::Automatic};
  std::uint32_t bindless_texture_capacity{4096};
  std::uint32_t bindless_sampler_capacity{256};
  // A zero limit uses the current device-local heap budget. A non-zero limit
  // is a hard cap on device-local memory allocated by this Renderer and is
  // clamped to the driver-reported budget when VK_EXT_memory_budget exists.
  std::uint64_t vram_limit_bytes{};
  bool enable_async_transfer{true};
  std::optional<PresentationOptions> presentation;
  std::optional<BorrowedVulkanContext> borrowed_context;
  std::vector<GeneratedMaterialArtifact> generated_material_artifacts;
  // Optional fixed capacities for the persistent ABI-v1 GPU Scene tables.
  // Enabling these tables allocates device-local storage once. Individual
  // RenderRequests may then supply a packed update whose dirty ranges are
  // copied without scanning or replacing the complete tables.
  std::optional<render::GpuScenePackingCapacities> gpu_scene_capacities;
  // Host-owned and optional. Vulkan debug callbacks may report from threads
  // other than the submit thread, so implementations must treat it as a
  // thread-safe sink whose lifetime covers this Renderer.
  DiagnosticSink* diagnostic_sink{};
};

struct RendererCapabilities {
  std::string device_name;
  std::string driver_name;
  std::string driver_info;
  std::string sdk_version;
  std::uint32_t loader_api_version{};
  std::uint32_t api_version{};
  std::uint32_t header_version{};
  std::uint32_t driver_version{};
  std::uint32_t vendor_id{};
  std::uint32_t device_id{};
  std::uint32_t max_image_dimension_2d{};
  bool timeline_semaphore{};
  bool validation_enabled{};
  bool graphics_queue{};
  bool compute_queue{};
  bool transfer_queue{};
  bool async_transfer_queue{};
  bool queue_ownership_transfers{};
  bool borrowed_vulkan_context{};
  std::uint32_t graphics_queue_family{};
  std::uint32_t transfer_queue_family{};
  bool memory_budget_extension{};
  std::uint64_t device_local_heap_capacity_bytes{};
  std::uint64_t device_local_heap_budget_bytes{};
  std::uint64_t device_local_heap_usage_bytes{};
  std::uint64_t configured_vram_limit_bytes{};
  // True when the selected graphics queue exposes timestamp bits. Per-frame
  // GPU execution durations are zero only when this capability is false.
  bool timestamp_queries{};
  bool external_presentation{};
  bool generated_materials{};
  DescriptorIndexingFeatures descriptor_indexing_features;
  DescriptorIndexingLimits descriptor_indexing_limits;
  DescriptorIndexingSelection descriptor_indexing_selection;
  bool draw_indirect_first_instance{};
  bool draw_indirect_count{};
  bool shader_draw_parameters{};
};

// Persistent device-local arena state. `resident_bytes` includes ranges that
// have been retired by the scene but must remain alive for an in-flight frame;
// `retiring_bytes` identifies that completion-protected subset explicitly.
// Free-span fields expose fragmentation without relying on a floating-point
// ratio whose formatting would weaken deterministic benchmark evidence.
struct ArenaTelemetry {
  std::uint64_t capacity_bytes{};
  std::uint64_t resident_bytes{};
  std::uint64_t peak_resident_bytes{};
  std::uint64_t free_bytes{};
  std::uint64_t largest_free_span_bytes{};
  std::uint64_t retiring_bytes{};
  std::uint64_t allocation_count{};
  std::uint64_t release_count{};
  std::uint32_t active_ranges{};
  std::uint32_t peak_active_ranges{};
  std::uint32_t retiring_ranges{};
  std::uint32_t free_spans{};
  std::uint32_t blocks{};
  std::uint32_t growth_count{};
};

// Persistently mapped geometry-upload ring state. Reservation bytes include
// alignment padding; resource-class payload bytes remain per-frame counters.
struct UploadRingTelemetry {
  std::uint64_t capacity_bytes{};
  std::uint64_t peak_capacity_bytes{};
  std::uint64_t in_flight_bytes{};
  std::uint64_t peak_in_flight_bytes{};
  std::uint64_t reserved_bytes{};
  std::uint64_t reservation_count{};
  std::uint64_t retired_bytes{};
  std::uint32_t active_regions{};
  std::uint32_t peak_active_regions{};
  std::uint32_t wrap_count{};
  std::uint32_t growth_count{};
  std::uint32_t retired_buffers{};
};

// Device-local heap evidence combines the driver's current heap view with the
// renderer-owned allocations that can be enforced deterministically. Driver
// usage includes other processes and allocations outside this Renderer; the
// renderer fields are therefore retained separately.
struct MemoryBudgetTelemetry {
  bool extension_available{};
  std::uint64_t heap_capacity_bytes{};
  std::uint64_t heap_budget_bytes{};
  std::uint64_t heap_usage_bytes{};
  std::uint64_t heap_available_bytes{};
  std::uint64_t configured_limit_bytes{};
  std::uint64_t effective_limit_bytes{};
  std::uint64_t renderer_allocated_bytes{};
  std::uint64_t renderer_peak_allocated_bytes{};
  std::uint64_t allocation_count{};
  std::uint64_t release_count{};
  std::uint64_t exhaustion_count{};
  std::uint64_t query_count{};
};

struct TransferQueueTelemetry {
  bool asynchronous{};
  std::uint32_t graphics_family{};
  std::uint32_t transfer_family{};
  std::uint64_t submission_count{};
  std::uint64_t uploaded_bytes{};
  std::uint64_t ownership_transfer_count{};
  std::uint64_t latest_timeline_value{};
};

struct RendererStatistics {
  std::uint64_t frames_submitted{};
  std::uint64_t frames_presented{};
  std::uint64_t swapchain_recreates{};
  std::uint64_t scene_uploads{};
  std::uint64_t validation_messages{};
  std::uint32_t frame_context_count{};
  std::uint64_t aov_image_export_count{};
  std::uint64_t active_aov_image_leases{};
  // Suballocated geometry ranges reclaimed after their retire-frame completed,
  // and ranges still awaiting completion. Retirement is deterministic: a range
  // released while frame N is being prepared is reclaimed exactly when frame
  // N-1 (the last submission that could reference it) completes.
  std::uint64_t geometry_range_retirements{};
  std::uint32_t pending_geometry_retirements{};
  std::uint64_t gaussian_attribute_range_retirements{};
  std::uint32_t pending_gaussian_attribute_retirements{};
  std::uint32_t geometry_arena_blocks{};
  ArenaTelemetry vertex_arena;
  ArenaTelemetry index_arena;
  ArenaTelemetry gaussian_attribute_arena;
  UploadRingTelemetry upload_ring;
  UploadRingTelemetry gaussian_attribute_upload_ring;
  UploadRingTelemetry gpu_scene_upload_ring;
  MemoryBudgetTelemetry memory_budget;
  TransferQueueTelemetry transfer_queue;
  bool gpu_scene_buffers{};
  std::uint64_t gpu_scene_capacity_bytes{};
  std::uint32_t gaussian_attribute_resources{};
  // Logical bindless-table evidence is populated when the selected device and
  // configuration activate bindless Forward. Conventional Forward leaves
  // these fields zeroed and remains the correctness fallback.
  bool bindless_resource_tables{};
  BindlessSlotTelemetry bindless_texture_slots;
  BindlessSamplerTelemetry bindless_samplers;
};

// Backend-owned durations for one frame. Fields are CPU wall-clock durations
// except gpu_execution_ns, gaussian_gpu_preparation_ns, gaussian_gpu_sort_ns,
// gaussian_gpu_tile_ns, and gaussian_raster_ns, which come from device timestamps.
// Nanoseconds keep the result machine-readable
// without floating-point formatting differences between library implementations.
struct FrameCpuTimings {
  // CPU work that reconciles immutable snapshot resources with GPU residency.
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
  // Device timestamps span the graphics submission: single-queue uploads,
  // draws, and selected AOV copies. Dedicated transfer-queue execution is
  // synchronized but not folded into this graphics-queue duration.
  std::uint64_t gpu_execution_ns{};
  std::uint64_t backend_total_ns{};
  // GPU timestamp span; zero when the path or timestamps are unavailable.
  std::uint64_t gaussian_gpu_preparation_ns{};
};

// Structural counters describe work performed by one submission and resolve.
// They are stable enough for CI assertions even when wall-clock timings are
// too noisy for performance comparisons.
struct FrameCounters {
  std::uint64_t draw_count{};
  std::uint64_t visible_primitive_count{};
  std::uint64_t triangle_count{};
  // Gaussian preparation and raster work stay distinct from Mesh draw_count:
  // the sorted visible stream is consumed by one color and one ID draw.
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
  // The GPU preparation slice currently runs beside the CPU-sorted reference
  // raster path. These counters prove native compute execution and preserve
  // its output partition independently from the reference stream above.
  std::uint64_t gaussian_gpu_preparation_dispatch_count{};
  std::uint64_t gaussian_gpu_preparation_candidate_count{};
  std::uint64_t gaussian_gpu_preparation_visible_count{};
  std::uint64_t gaussian_gpu_preparation_opacity_culled_count{};
  std::uint64_t gaussian_gpu_preparation_frustum_culled_count{};
  std::uint64_t gaussian_gpu_preparation_invalid_culled_count{};
  std::uint64_t gaussian_gpu_preparation_fallback_count{};
  // Contribution rejection in GPU preparation, included in opacity culls.
  std::uint64_t gaussian_gpu_pre_sort_culled_count{};
  // The GPU sort orders every prepared record of the frame by one 64-bit key.
  // key_count includes the sentinel padding to whole 256-key workgroups;
  // sorted_count is the verified number of real records. A reference
  // divergence means the verified GPU order differs from the CPU reference
  // order, which floating-point differences between the two preparations can
  // cause; ordering violations fail the frame instead.
  std::uint64_t gaussian_gpu_sort_dispatch_count{};
  std::uint64_t gaussian_gpu_sort_pass_count{};
  std::uint64_t gaussian_gpu_sort_key_count{};
  std::uint64_t gaussian_gpu_sorted_count{};
  std::uint64_t gaussian_gpu_sort_reference_divergence_count{};
  std::uint64_t gaussian_gpu_sort_fallback_count{};
  // Sorted-stream raster gathers the verified GPU order into raster input and
  // issues the color and ID draws indirectly. instance_count is read back from
  // the device-written draw arguments and must equal gaussian_gpu_sorted_count.
  // A frame that selects it uploads no CPU-prepared Gaussian stream.
  std::uint64_t gaussian_gpu_raster_dispatch_count{};
  std::uint64_t gaussian_gpu_raster_instance_count{};
  std::uint64_t gaussian_gpu_raster_indirect_draw_count{};
  std::uint64_t gaussian_gpu_raster_fallback_count{};
  // One when the GPU-sorted stream drew the frame without the CPU reference
  // preparation and sort, so no per-Gaussian CPU work ran.
  std::uint64_t gaussian_cpu_preparation_skipped_count{};
  // Tile binning groups the gathered sorted stream by 16x16-pixel screen
  // tile. requested pairs follow any per-record limit; pair_count is the
  // verified stored prefix, min(requested, capacity), and overflow is the
  // difference. clamped_record_count counts records whose coverage exceeded
  // the per-record limit that keeps pair offsets within uint32.
  std::uint64_t gaussian_gpu_tile_dispatch_count{};
  std::uint64_t gaussian_gpu_tile_sort_pass_count{};
  std::uint64_t gaussian_gpu_tile_count{};
  std::uint64_t gaussian_gpu_tile_occupied_count{};
  std::uint64_t gaussian_gpu_tile_max_pair_count{};
  std::uint64_t gaussian_gpu_tile_pair_capacity{};
  std::uint64_t gaussian_gpu_tile_requested_pair_count{};
  // Pairs saved by adaptive binning over the records that reached this stage.
  std::uint64_t gaussian_gpu_tile_rejected_pair_count{};
  std::uint64_t gaussian_gpu_tile_culled_record_count{};
  std::uint64_t gaussian_gpu_tile_pair_count{};
  std::uint64_t gaussian_gpu_tile_pair_overflow_count{};
  std::uint64_t gaussian_gpu_tile_clamped_record_count{};
  std::uint64_t gaussian_gpu_tile_reference_divergence_count{};
  std::uint64_t gaussian_gpu_tile_fallback_count{};
  // Tile raster composites every tile's pairs front to back in compute and
  // replaces the sorted-stream draws. A frame whose binning overflowed or
  // clamped a record keeps the sorted-stream draws on the device instead, so
  // no pair is lost from the image; overflow_fallback_count counts those
  // frames. fallback_count counts frames where tile raster could not be
  // selected.
  std::uint64_t gaussian_gpu_tile_raster_dispatch_count{};
  std::uint64_t gaussian_gpu_tile_raster_frame_count{};
  std::uint64_t gaussian_gpu_tile_saturated_count{};
  std::uint64_t gaussian_gpu_tile_early_terminated_count{};
  // Gaussian color is blended in RGBA32F and converted once to the RGBA8 AOV.
  std::uint64_t gaussian_float_color_frame_count{};
  std::uint64_t gaussian_gpu_tile_raster_overflow_fallback_count{};
  std::uint64_t gaussian_gpu_tile_raster_fallback_count{};
  std::uint64_t gaussian_draw_count{};
  std::uint64_t gaussian_attribute_upload_bytes{};
  std::uint64_t gaussian_attribute_copy_range_count{};
  std::uint64_t gaussian_attribute_generation_count{};
  std::uint64_t gaussian_upload_bytes{};
  std::uint64_t upload_bytes{};
  // Upload payload split by resource class. Vertex, index, texture, raw and
  // prepared Gaussian, GPU Scene, and GPU-driven candidate payload bytes sum
  // to upload_bytes.
  std::uint64_t vertex_upload_bytes{};
  std::uint64_t index_upload_bytes{};
  std::uint64_t texture_upload_bytes{};
  // ABI-v1 geometry, instance, material, and draw table payload copied from a
  // caller-supplied packed update. One copy is recorded per packed range.
  std::uint64_t gpu_scene_upload_bytes{};
  std::uint64_t gpu_scene_copy_range_count{};
  std::uint64_t gpu_scene_upload_ring_reserved_bytes{};
  std::uint64_t gpu_scene_upload_ring_growth_count{};
  std::uint64_t gpu_scene_upload_ring_growth_bytes{};
  // Basic bindless Forward draws whose shader state was sourced from the
  // persistent GPU Scene tables rather than per-draw scene constants.
  std::uint64_t gpu_scene_draw_count{};
  // Explicit GPU-driven indexed Forward evidence. Candidate slots are
  // compacted per arena/pipeline batch by compute and consumed by
  // indexed-indirect-count submission. indirect_draw_count reports native
  // batch submissions rather than the commands selected within each batch.
  // Candidate upload bytes are zero when a frame context can reuse its
  // unchanged device-local physical-slot sequence.
  std::uint64_t gpu_driven_candidate_draw_count{};
  std::uint64_t gpu_driven_visible_draw_count{};
  std::uint64_t gpu_driven_visibility_mask_culled_count{};
  std::uint64_t gpu_driven_frustum_culled_count{};
  std::uint64_t gpu_driven_indirect_draw_count{};
  std::uint64_t gpu_driven_candidate_upload_bytes{};
  // Draw visits for Mesh summary, generated-pipeline preflight and indirect
  // batch preparation. Excludes conventional draw command recording.
  std::uint64_t mesh_cpu_draw_visit_count{};
  std::uint64_t gpu_driven_fallback_count{};
  // Aligned space reserved from the persistent mapped geometry-upload ring.
  // Texture uploads currently use completion-retired staging buffers and are
  // therefore excluded.
  std::uint64_t upload_ring_reserved_bytes{};
  std::uint64_t readback_bytes{};
  std::uint64_t requested_aov_mask{};
  std::uint64_t rendered_aov_mask{};
  std::uint64_t cpu_readback_aov_mask{};
  std::uint64_t requested_aov_count{};
  std::uint64_t rendered_aov_count{};
  std::uint64_t cpu_readback_aov_count{};
  std::uint64_t aov_image_export_count{};
  std::uint64_t wait_count{};
  std::uint64_t resolve_count{};
  std::uint64_t map_count{};
  std::uint64_t allocation_count{};
  std::uint64_t buffer_allocation_count{};
  std::uint64_t image_allocation_count{};
  std::uint64_t buffer_allocation_bytes{};
  std::uint64_t image_allocation_bytes{};
  std::uint64_t pipeline_creation_count{};
  std::uint64_t scene_cache_hits{};
  std::uint64_t scene_cache_misses{};
  std::uint64_t geometry_cache_hits{};
  std::uint64_t geometry_cache_misses{};
  std::uint64_t texture_cache_hits{};
  std::uint64_t texture_cache_misses{};
  std::uint64_t sampler_cache_hits{};
  std::uint64_t sampler_cache_misses{};
  // Number of resource entries selected for residency reconciliation. A
  // SceneExtractor delta keeps these at zero for a static frame and bounded by
  // changed resources for a continuous revision stream. Full-fallback
  // reconciliation reports every selected record and removal.
  std::uint64_t geometry_reconcile_count{};
  std::uint64_t texture_reconcile_count{};
  std::uint64_t sampler_reconcile_count{};
  std::uint64_t buffer_suballocation_count{};
  std::uint64_t buffer_range_release_count{};
  // Resident ranges kept at the same block/offset for a changed payload.
  std::uint64_t geometry_range_reuse_count{};
  std::uint64_t geometry_arena_growth_count{};
  std::uint64_t geometry_arena_growth_bytes{};
  std::uint64_t upload_ring_growth_count{};
  std::uint64_t upload_ring_growth_bytes{};
  std::uint64_t pipeline_cache_hits{};
  std::uint64_t pipeline_cache_misses{};
  std::uint64_t shader_module_cache_hits{};
  std::uint64_t shader_module_cache_misses{};
  std::uint64_t descriptor_layout_cache_hits{};
  std::uint64_t descriptor_layout_cache_misses{};
  std::uint64_t descriptor_pool_creation_count{};
  std::uint64_t descriptor_allocation_count{};
  std::uint64_t descriptor_update_count{};
  // Global table writes are split out from the conventional per-material
  // descriptor work so localized-edit and steady-state evidence can measure
  // the bindless residency contract directly.
  std::uint64_t bindless_sampled_image_descriptor_update_count{};
  std::uint64_t bindless_sampler_descriptor_update_count{};
  std::uint64_t transfer_submission_count{};
  std::uint64_t queue_ownership_transfer_count{};
  std::uint64_t present_count{};
  std::uint64_t presentation_copy_bytes{};
  std::uint64_t generated_material_draw_count{};
  std::uint64_t generated_material_fallback_count{};
  MaterialFallbackEvidence material_fallbacks;
  // A completed sorted stream supplied this frame's indirect draws.
  std::uint64_t gaussian_gpu_stream_reuse_count{};

  // Member-wise equality keeps steady-state drift detection in lockstep with
  // this field list; adding a counter cannot silently escape the comparison.
  bool operator==(const FrameCounters&) const = default;
};

struct ShaderPaths {
  std::filesystem::path vertex;
  std::filesystem::path fragment;
  std::filesystem::path bindless_vertex;
  std::filesystem::path bindless_fragment;
  std::filesystem::path environment;
  std::filesystem::path gaussian_vertex;
  std::filesystem::path gaussian_fragment;
  std::filesystem::path gaussian_id_fragment;
  std::filesystem::path gaussian_id_vertex;
  // Optional explicit table-backed Forward artifacts. Empty paths resolve
  // beside bindless_vertex/bindless_fragment using packaged filenames.
  std::filesystem::path gpu_scene_vertex;
  std::filesystem::path gpu_scene_fragment;
  // Empty paths resolve beside the table-backed Forward artifacts using the
  // packaged GPU-driven filenames.
  std::filesystem::path gpu_driven_compute;
  std::filesystem::path gpu_driven_vertex;
  std::filesystem::path gpu_driven_fragment;
  // Empty resolves beside gaussian_vertex using the packaged compute name.
  std::filesystem::path gaussian_prepare_compute;
  // Directory holding the packaged gaussian-sort-*.comp.spv kernels. Empty
  // resolves beside the effective Gaussian preparation compute artifact.
  std::filesystem::path gaussian_sort_directory;
  // Empty resolves to gaussian-raster-gather.comp.spv in the effective sort
  // directory.
  std::filesystem::path gaussian_raster_gather_compute;
  // Directory holding the packaged gaussian-tile-*.comp.spv kernels. Empty
  // resolves to the effective sort directory.
  std::filesystem::path gaussian_tile_directory;
  // Directory holding the packaged gaussian-tile-raster*.comp.spv kernels.
  // Empty resolves to the effective tile directory.
  std::filesystem::path gaussian_tile_raster_directory;

  friend bool operator==(const ShaderPaths&, const ShaderPaths&) = default;
};

enum class GpuDrivenIndexedMode {
  Disabled,
  Prefer,
  Require,
};

enum class GpuDrivenGaussianPreparationMode {
  Disabled,
  Prefer,
  Require,
};

enum class GpuDrivenGaussianSortMode {
  Disabled,
  Prefer,
  Require,
};

enum class GpuDrivenGaussianRasterMode {
  Disabled,
  Prefer,
  Require,
};

enum class GpuDrivenGaussianTileMode {
  Disabled,
  Prefer,
  Require,
};

enum class GpuDrivenGaussianTileRasterMode {
  Disabled,
  Prefer,
  Require,
};

struct GpuDrivenIndexedRequest {
  GpuDrivenIndexedMode mode{GpuDrivenIndexedMode::Disabled};
  std::uint32_t visibility_mask{~std::uint32_t{}};
  bool enable_visibility_mask_culling{true};
  bool enable_frustum_culling{true};
};

struct RenderProductRequest {
  Aov aov{Aov::Color};
  bool cpu_readback{true};

  friend constexpr bool operator==(const RenderProductRequest&,
      const RenderProductRequest&) = default;
};

struct RenderRequest {
  // The request owns the immutable scene boundary until Submit has recorded
  // every command that refers to it. Completion owns only backend frame,
  // target, and readback resources; callers may release the request itself
  // immediately after Submit returns.
  std::shared_ptr<const extraction::FrameSnapshot> snapshot;
  std::uint32_t width{512};
  std::uint32_t height{512};
  ShaderPaths shaders;
  render::OutputTransformSettings output_transform;
  // Forward surface debug view; see render::RenderRequest::debug_view.
  render::DebugView debug_view{render::DebugView::None};
  render::ForwardLightingSettings forward_lighting;
  render::MeshDisplaySettings mesh_display;
  Vec4 clear_color{kDefaultClearColor};
  std::vector<RenderProductRequest> products{
      {Aov::Color, true}, {Aov::Depth, true}};
  // Presentation uses the renderer's backend-owned default target. The color
  // attachment is copied GPU-to-GPU into the acquired swapchain image; CPU
  // readback remains independently controlled by the product requests.
  bool present{};
  // Optional native persistent GPU Scene contract. The
  // update must have been packed from `snapshot` and fit the capacities used
  // to create this Renderer. Basic bindless Forward consumes the resident
  // tables; generated materials and non-bindless devices retain conventional
  // Forward as an explicit fallback.
  std::shared_ptr<const render::GpuScenePackedFrameUpdate> gpu_scene_update;
  // GPU-driven indexed Forward remains opt-in while its selection boundary
  // expands. Prefer falls back to table-backed Forward; Require reports an
  // actionable Unsupported error.
  GpuDrivenIndexedRequest gpu_driven_indexed;
  // GPU preparation remains independently opt-in while tiling is incomplete.
  // Prefer retains the CPU-sorted raster path when compute preparation cannot
  // be selected; Require reports an actionable Unsupported error.
  GpuDrivenGaussianPreparationMode gpu_driven_gaussian_preparation{
      GpuDrivenGaussianPreparationMode::Disabled};
  // The deterministic global radix sort consumes the GPU-prepared records, so
  // it requires GPU preparation to be selected for the same frame. Prefer
  // counts a fallback when the sort cannot run; Require reports an actionable
  // Unsupported error.
  GpuDrivenGaussianSortMode gpu_driven_gaussian_sort{
      GpuDrivenGaussianSortMode::Disabled};
  // Sorted-stream raster draws the verified GPU sort output through indirect
  // procedural color and ID draws instead of the CPU-sorted upload, so it
  // requires the sort to be selected for the same frame. Prefer retains the
  // CPU-sorted raster path when it cannot run; Require reports an actionable
  // Unsupported error.
  GpuDrivenGaussianRasterMode gpu_driven_gaussian_raster{
      GpuDrivenGaussianRasterMode::Disabled};
  // Tile binning groups the gathered sorted stream into per-tile pair ranges
  // and verifies them; without tile raster the sorted-stream draws still
  // produce the image. It consumes the gather, so it requires sorted-stream
  // raster for the same frame. Prefer counts a fallback when it cannot run;
  // Require reports an actionable Unsupported error.
  GpuDrivenGaussianTileMode gpu_driven_gaussian_tiles{
      GpuDrivenGaussianTileMode::Disabled};
  // Maximum stored (tile, record) pairs. Zero selects
  // kGaussianTileDefaultPairsPerRecord per padded record, at least
  // kGaussianTileMinimumPairCapacity. Pairs past the capacity are dropped and
  // reported as overflow; the frame still succeeds.
  std::uint32_t gaussian_tile_pair_capacity{};
  bool gaussian_adaptive_tile_bounds{};
  // Tile raster composites the binned pairs of every tile front to back in
  // compute, with early termination, instead of the sorted-stream draws. It
  // consumes the tile ranges, so it requires tile binning for the same frame.
  // A frame whose binning overflowed keeps the sorted-stream draws on the
  // device. Prefer counts a fallback when it cannot run; Require reports an
  // actionable Unsupported error.
  GpuDrivenGaussianTileRasterMode gpu_driven_gaussian_tile_raster{
      GpuDrivenGaussianTileRasterMode::Disabled};
  // When the GPU-sorted stream draws the frame, the CPU preparation and sort
  // run only if this is set, to validate the GPU order and tile binning
  // against the CPU reference and count divergence. Otherwise camera motion
  // does no per-Gaussian CPU work; frames that draw the CPU-sorted stream
  // always prepare it.
  bool gaussian_cpu_reference_validation{};
  bool gaussian_srgb_radiance{};
  render::MeshAovIdOverrides mesh_aov_ids;
  extraction::GaussianPrimIds gaussian_prim_ids;
  // Experimental. Reuse completed frame-local streams for required GPU
  // preparation, sort and raster without tiling or CPU validation.
  bool reuse_gaussian_gpu_stream{};
};

enum class RendererErrorCode {
  InvalidRequest,
  InvalidToken,
  ResourceBusy,
  Timeout,
  DeviceLost,
  Unsupported,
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

class CompletionToken {
public:
  CompletionToken() = default;

  [[nodiscard]] explicit operator bool() const noexcept {
    return value_ != 0;
  }
  [[nodiscard]] std::uint64_t value() const noexcept {
    return value_;
  }

  friend constexpr bool operator==(const CompletionToken&,
      const CompletionToken&) = default;

private:
  friend class Renderer;
  CompletionToken(std::uint64_t owner, std::uint64_t value) noexcept
      : owner_(owner), value_(value) {
  }

  std::uint64_t owner_{};
  std::uint64_t value_{};
};

// Pins one renderer-owned AOV image after submission so a host bridge can
// complete a backend-local transfer before the frame target is reused.
// Leases are move-only and must be returned to the Renderer that created them.
class AovImageLease {
public:
  AovImageLease() = default;
  AovImageLease(AovImageLease&& other) noexcept
      : owner_(other.owner_),
        completion_(other.completion_),
        aov_(other.aov_) {
    other.owner_ = 0;
    other.completion_ = 0;
  }
  AovImageLease& operator=(AovImageLease&&) = delete;
  AovImageLease(const AovImageLease&) = delete;
  AovImageLease& operator=(const AovImageLease&) = delete;

  [[nodiscard]] explicit operator bool() const noexcept {
    return completion_ != 0;
  }
  [[nodiscard]] std::uint64_t completion_value() const noexcept {
    return completion_;
  }
  [[nodiscard]] Aov aov() const noexcept {
    return aov_;
  }

private:
  friend class Renderer;
  AovImageLease(std::uint64_t owner, std::uint64_t completion, Aov aov) noexcept
      : owner_(owner), completion_(completion), aov_(aov) {
  }

  std::uint64_t owner_{};
  std::uint64_t completion_{};
  Aov aov_{Aov::Color};
};

// Vulkan-native source state for one selected AOV. Handles and enum values are
// integer encoded to keep Vulkan headers out of the public header; they map to
// VkPhysicalDevice, VkDevice, VkImage, VkFormat, VkImageLayout,
// VkPipelineStageFlags, VkAccessFlags, VkImageAspectFlags, VkImageUsageFlags,
// VkImageTiling, VkMemoryPropertyFlags, and VkSharingMode respectively. The
// image is single-sampled, exclusively owned by queue_family, and remains valid
// until lease is returned with Renderer::ReleaseAovImage.
struct AovImageExport {
  AovImageLease lease;
  RenderProduct product;
  std::uintptr_t physical_device{};
  std::uintptr_t device{};
  std::uintptr_t image{};
  std::uint32_t native_format{};
  std::uint32_t native_layout{};
  std::uint32_t native_stage_mask{};
  std::uint32_t native_access_mask{};
  std::uint32_t native_aspect_mask{};
  std::uint32_t native_usage_mask{};
  std::uint32_t native_tiling{};
  std::uint32_t native_memory_property_mask{};
  std::uint32_t native_sharing_mode{};
  std::uint32_t queue_family{};
  std::uint32_t sample_count{1};
  std::uint64_t renderer_completion{};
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
  FrameCpuTimings cpu_timings;
  FrameCounters counters;
  std::vector<MaterialDiagnostic> material_diagnostics;
};

[[nodiscard]] bool HasAov(const std::vector<Aov>& aovs, Aov aov) noexcept;
[[nodiscard]] bool HasCpuReadback(const RenderResult& result, Aov aov) noexcept;

// Throws std::invalid_argument when a selected backend result violates Merlin's
// Tier 0 CPU readback contract. Rendered GPU-only AOVs have no payload to
// validate.
void ValidateRenderResult(const RenderResult& result);

class Renderer {
public:
  explicit Renderer(RendererOptions options = {});
  ~Renderer();

  Renderer(Renderer&&) noexcept;
  Renderer& operator=(Renderer&&) noexcept;
  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;

  [[nodiscard]] const RendererCapabilities& capabilities() const noexcept;
  [[nodiscard]] RendererStatistics statistics() const noexcept;
  [[nodiscard]] CompletionToken Submit(const RenderRequest& request);
  [[nodiscard]] bool IsComplete(CompletionToken token) const;
  // Acquire before Resolve consumes the completion token. The returned image
  // may still be in flight; renderer_completion identifies the render stage
  // that must complete before a bridge reads it. Resolve may run while the
  // lease is held, but no frame target is reused until ReleaseAovImage.
  [[nodiscard]] AovImageExport AcquireAovImage(CompletionToken token, Aov aov);
  void ReleaseAovImage(AovImageLease&& lease);
  [[nodiscard]] RenderResult Resolve(
      CompletionToken token,
      std::chrono::nanoseconds timeout = std::chrono::nanoseconds::max());

  // Convenience wrapper for synchronous callers. New execution paths should
  // construct a RenderRequest explicitly so AOV production and CPU readback
  // are visible at the call site.
  [[nodiscard]] RenderResult Render(const extraction::FrameSnapshot& snapshot,
      std::uint32_t width,
      std::uint32_t height,
      const ShaderPaths& shaders);

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace merlin::vulkan
