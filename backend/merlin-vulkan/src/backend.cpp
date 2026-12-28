#include <merlin/vulkan/backend.hpp>

#include <atomic>
#include <map>
#include <utility>

namespace merlin::vulkan {
namespace {

std::atomic<std::uint64_t> g_backend_owner{1};

render::RendererErrorCode ConvertErrorCode(RendererErrorCode code) noexcept {
  switch (code) {
  case RendererErrorCode::InvalidRequest:
    return render::RendererErrorCode::InvalidRequest;
  case RendererErrorCode::InvalidToken:
    return render::RendererErrorCode::InvalidToken;
  case RendererErrorCode::ResourceBusy:
    return render::RendererErrorCode::ResourceBusy;
  case RendererErrorCode::Timeout:
    return render::RendererErrorCode::Timeout;
  case RendererErrorCode::DeviceLost:
    return render::RendererErrorCode::DeviceLost;
  case RendererErrorCode::Unsupported:
    return render::RendererErrorCode::Unsupported;
  case RendererErrorCode::BackendFailure:
    return render::RendererErrorCode::BackendFailure;
  case RendererErrorCode::ResourceExhausted:
    return render::RendererErrorCode::ResourceExhausted;
  }
  return render::RendererErrorCode::BackendFailure;
}

[[noreturn]] void Rethrow(const RendererError& error) {
  throw render::RendererError(ConvertErrorCode(error.code()),
      error.operation(), error.detail(),
      error.native_code());
}

class VulkanBackend final : public render::Backend, public AovImageExporter {
public:
  VulkanBackend(RendererOptions options, ShaderPaths shaders)
      : renderer_(std::move(options)),
        shaders_(std::move(shaders)),
        owner_(g_backend_owner.fetch_add(1, std::memory_order_relaxed)) {
    const auto& source = renderer_.capabilities();
    capabilities_.backend = render::BackendKind::Vulkan;
    capabilities_.backend_name = "vulkan";
    capabilities_.device_name = source.device_name;
    capabilities_.bindless_textures =
        source.descriptor_indexing_selection.selected_backend ==
        DescriptorBackend::Bindless;
    capabilities_.asynchronous_upload = source.async_transfer_queue;
    capabilities_.timestamp_queries = source.timestamp_queries;
    capabilities_.gaussian_gpu_stage_timestamps = source.timestamp_queries;
    capabilities_.external_presentation = source.external_presentation;
    capabilities_.generated_materials = source.generated_materials;
    const auto statistics = renderer_.statistics();
    capabilities_.gpu_driven_indexed =
        capabilities_.bindless_textures && statistics.gpu_scene_buffers &&
        source.compute_queue &&
        source.draw_indirect_first_instance && source.draw_indirect_count &&
        source.shader_draw_parameters;
    capabilities_.gpu_driven_gaussian = source.compute_queue;
    capabilities_.cpu_readback = true;
    capabilities_.validation_enabled = source.validation_enabled;
    capabilities_.limits.max_image_dimension_2d =
        source.max_image_dimension_2d;
    capabilities_.limits.max_frames_in_flight = 8;
    capabilities_.limits.sampled_image_slots =
        source.descriptor_indexing_selection.texture_capacity;
    capabilities_.limits.sampler_slots =
        source.descriptor_indexing_selection.sampler_capacity;
    if (source.external_presentation) {
      presentation_ = render::PresentationTarget(owner_, 1);
    }
  }

  const render::RendererCapabilities& capabilities() const noexcept override {
    return capabilities_;
  }

  render::RendererStatistics statistics() const noexcept override {
    const auto source = renderer_.statistics();
    render::RendererStatistics result;
    result.frames_submitted = source.frames_submitted;
    result.frames_presented = source.frames_presented;
    result.presentation_recreates = source.swapchain_recreates;
    result.validation_messages = source.validation_messages;
    result.uploaded_bytes = source.transfer_queue.uploaded_bytes;
    result.readback_bytes = readback_bytes_;
    result.presentation_copy_bytes = presentation_copy_bytes_;
    result.aov_image_export_count = source.aov_image_export_count;
    result.active_aov_image_leases = source.active_aov_image_leases;
    result.residency.memory_budget_available =
        source.memory_budget.extension_available;
    result.residency.bindless_tables = source.bindless_resource_tables;
    result.residency.vram_heap_capacity_bytes =
        source.memory_budget.heap_capacity_bytes;
    result.residency.vram_heap_budget_bytes =
        source.memory_budget.heap_budget_bytes;
    result.residency.vram_heap_usage_bytes =
        source.memory_budget.heap_usage_bytes;
    result.residency.vram_heap_available_bytes =
        source.memory_budget.heap_available_bytes;
    result.residency.configured_vram_limit_bytes =
        source.memory_budget.configured_limit_bytes;
    result.residency.effective_vram_limit_bytes =
        source.memory_budget.effective_limit_bytes;
    result.residency.renderer_allocated_bytes =
        source.memory_budget.renderer_allocated_bytes;
    result.residency.renderer_peak_allocated_bytes =
        source.memory_budget.renderer_peak_allocated_bytes;
    result.residency.geometry_capacity_bytes =
        source.vertex_arena.capacity_bytes + source.index_arena.capacity_bytes;
    result.residency.geometry_resident_bytes =
        source.vertex_arena.resident_bytes + source.index_arena.resident_bytes;
    result.residency.geometry_peak_resident_bytes =
        source.vertex_arena.peak_resident_bytes +
        source.index_arena.peak_resident_bytes;
    result.residency.geometry_retiring_bytes =
        source.vertex_arena.retiring_bytes + source.index_arena.retiring_bytes;
    result.residency.gaussian_capacity_bytes =
        source.gaussian_attribute_arena.capacity_bytes;
    result.residency.gaussian_resident_bytes =
        source.gaussian_attribute_arena.resident_bytes;
    result.residency.gaussian_peak_resident_bytes =
        source.gaussian_attribute_arena.peak_resident_bytes;
    result.residency.gaussian_retiring_bytes =
        source.gaussian_attribute_arena.retiring_bytes;
    result.residency.gaussian_upload_ring_capacity_bytes =
        source.gaussian_attribute_upload_ring.capacity_bytes;
    result.residency.gaussian_upload_ring_in_flight_bytes =
        source.gaussian_attribute_upload_ring.in_flight_bytes;
    result.residency.upload_ring_capacity_bytes =
        source.upload_ring.capacity_bytes;
    result.residency.upload_ring_in_flight_bytes =
        source.upload_ring.in_flight_bytes;
    result.residency.upload_ring_peak_in_flight_bytes =
        source.upload_ring.peak_in_flight_bytes;
    result.residency.geometry_blocks = source.geometry_arena_blocks;
    result.residency.gaussian_blocks =
        source.gaussian_attribute_arena.blocks;
    result.residency.gaussian_resources =
        source.gaussian_attribute_resources;
    result.residency.texture_slots_capacity =
        source.bindless_texture_slots.capacity;
    result.residency.texture_slots_in_use =
        source.bindless_texture_slots.current_use;
    result.residency.texture_slots_retiring =
        source.bindless_texture_slots.retiring_slots;
    result.residency.sampler_slots_capacity =
        source.bindless_samplers.slots.capacity;
    result.residency.sampler_slots_in_use =
        source.bindless_samplers.slots.current_use;
    result.residency.sampler_slots_retiring =
        source.bindless_samplers.slots.retiring_slots;
    result.residency.unique_sampler_count =
        source.bindless_samplers.unique_sampler_count;
    return result;
  }

  std::optional<render::PresentationTarget>
  default_presentation_target() const noexcept override {
    return presentation_;
  }

  // Validation only: the Vulkan swapchain recreates lazily from the extent of
  // the next presented RenderRequest, so hosts must submit the new size.
  void ResizePresentationTarget(render::PresentationTarget target,
      std::uint32_t width,
      std::uint32_t height) override {
    ValidatePresentation(target);
    if (width == 0 || height == 0 ||
        width > capabilities_.limits.max_image_dimension_2d ||
        height > capabilities_.limits.max_image_dimension_2d) {
      throw render::RendererError(render::RendererErrorCode::Unsupported,
          "resize presentation target",
          "requested extent is unsupported");
    }
  }

  render::CompletionToken Submit(
      const render::RenderRequest& request) override {
    if (request.presentation) {
      ValidatePresentation(request.presentation);
    }
    RenderRequest native;
    native.snapshot = request.snapshot;
    native.output_transform = request.output_transform;
    native.debug_view = request.debug_view;
    native.gpu_scene_update = request.gpu_scene_update;
    native.mesh_aov_ids = request.mesh_aov_ids;
    native.gaussian_prim_ids = request.gaussian_prim_ids;
    switch (request.gpu_driven_indexed.mode) {
    case render::GpuDrivenIndexedMode::Disabled:
      native.gpu_driven_indexed.mode = GpuDrivenIndexedMode::Disabled;
      break;
    case render::GpuDrivenIndexedMode::Prefer:
      native.gpu_driven_indexed.mode = GpuDrivenIndexedMode::Prefer;
      break;
    case render::GpuDrivenIndexedMode::Require:
      native.gpu_driven_indexed.mode = GpuDrivenIndexedMode::Require;
      break;
    default:
      throw render::RendererError(
          render::RendererErrorCode::InvalidRequest,
          "submit Vulkan frame",
          "GPU-driven indexed submission mode is invalid");
    }
    native.gpu_driven_indexed.visibility_mask =
        request.gpu_driven_indexed.visibility_mask;
    native.gpu_driven_indexed.enable_visibility_mask_culling =
        request.gpu_driven_indexed.enable_visibility_mask_culling;
    native.gpu_driven_indexed.enable_frustum_culling =
        request.gpu_driven_indexed.enable_frustum_culling;
    // One host-neutral policy selects the whole GPU Gaussian chain; each
    // stage keeps its own fallback accounting.
    const auto gaussian = request.gpu_driven_gaussian;
    native.gaussian_srgb_radiance = gaussian.srgb_radiance;
    const auto gaussian_stage = [&](auto disabled, auto prefer,
                                    auto require) {
      switch (gaussian.mode) {
      case render::GpuDrivenGaussianMode::Disabled:
        return disabled;
      case render::GpuDrivenGaussianMode::Prefer:
        return prefer;
      case render::GpuDrivenGaussianMode::Require:
        return require;
      }
      throw render::RendererError(render::RendererErrorCode::InvalidRequest,
          "submit Vulkan frame",
          "GPU-driven Gaussian execution mode is invalid");
    };
    if (render::GaussianRasterPathName(gaussian.raster) == "unknown") {
      throw render::RendererError(render::RendererErrorCode::InvalidRequest,
          "submit Vulkan frame", "Gaussian raster path is invalid");
    }
    const bool tiled = gaussian.raster == render::GaussianRasterPath::Tiled;
    native.gpu_driven_gaussian_preparation =
        gaussian_stage(GpuDrivenGaussianPreparationMode::Disabled,
            GpuDrivenGaussianPreparationMode::Prefer,
            GpuDrivenGaussianPreparationMode::Require);
    native.gpu_driven_gaussian_sort =
        gaussian_stage(GpuDrivenGaussianSortMode::Disabled,
            GpuDrivenGaussianSortMode::Prefer,
            GpuDrivenGaussianSortMode::Require);
    native.gpu_driven_gaussian_raster =
        gaussian_stage(GpuDrivenGaussianRasterMode::Disabled,
            GpuDrivenGaussianRasterMode::Prefer,
            GpuDrivenGaussianRasterMode::Require);
    if (tiled) {
      native.gaussian_tile_pair_capacity = gaussian.tile_pair_capacity;
      native.gaussian_adaptive_tile_bounds = gaussian.adaptive_tile_bounds;
      native.gpu_driven_gaussian_tiles =
          gaussian_stage(GpuDrivenGaussianTileMode::Disabled,
              GpuDrivenGaussianTileMode::Prefer,
              GpuDrivenGaussianTileMode::Require);
      native.gpu_driven_gaussian_tile_raster =
          gaussian_stage(GpuDrivenGaussianTileRasterMode::Disabled,
              GpuDrivenGaussianTileRasterMode::Prefer,
              GpuDrivenGaussianTileRasterMode::Require);
    }
    native.width = request.width;
    native.height = request.height;
    native.shaders = shaders_;
    native.clear_color = request.clear_color;
    native.forward_lighting = request.forward_lighting;
    native.mesh_display = request.mesh_display;
    native.products.clear();
    native.products.reserve(request.products.size());
    for (const auto& product : request.products) {
      native.products.push_back({product.aov, product.cpu_readback});
    }
    native.present = static_cast<bool>(request.presentation);
    try {
      const auto token = renderer_.Submit(native);
      tokens_.emplace(token.value(), token);
      return render::CompletionToken(owner_, token.value());
    } catch (const RendererError& error) {
      Rethrow(error);
    }
  }

  bool IsComplete(render::CompletionToken token) const override {
    try {
      return renderer_.IsComplete(FindToken(token));
    } catch (const RendererError& error) {
      Rethrow(error);
    }
  }

  AovImageExport AcquireAovImage(render::CompletionToken token,
      Aov aov) override {
    try {
      return renderer_.AcquireAovImage(FindToken(token), aov);
    } catch (const RendererError& error) {
      Rethrow(error);
    }
  }

  void ReleaseAovImage(AovImageLease&& lease) override {
    try {
      renderer_.ReleaseAovImage(std::move(lease));
    } catch (const RendererError& error) {
      Rethrow(error);
    }
  }

  render::RenderResult Resolve(
      render::CompletionToken token,
      std::chrono::nanoseconds timeout) override {
    const auto found = FindTokenIterator(token);
    RenderResult native;
    try {
      native = renderer_.Resolve(found->second, timeout);
    } catch (const RendererError& error) {
      Rethrow(error);
    }
    tokens_.erase(found);

    render::RenderResult result;
    result.color = {native.color.product, native.color.row_pitch_bytes,
        std::move(native.color.pixels)};
    result.depth = {native.depth.product, native.depth.row_pitch_bytes,
        std::move(native.depth.pixels)};
    result.prim_id = {native.prim_id.product,
        native.prim_id.row_pitch_bytes,
        std::move(native.prim_id.pixels)};
    result.instance_id = {native.instance_id.product,
        native.instance_id.row_pitch_bytes,
        std::move(native.instance_id.pixels)};
    result.rendered_aovs = std::move(native.rendered_aovs);
    result.cpu_readback_aovs = std::move(native.cpu_readback_aovs);
    result.scene_revision = native.scene_revision;
    result.completion_value = native.completion_value;
    result.timings = {
        native.cpu_timings.upload_ns,
        native.cpu_timings.gaussian_preparation_ns,
        native.cpu_timings.gaussian_attribute_upload_ns,
        native.cpu_timings.gaussian_prepared_upload_ns,
        native.cpu_timings.gaussian_gpu_sort_ns,
        native.cpu_timings.gaussian_gpu_tile_ns,
        native.cpu_timings.gaussian_raster_ns,
        native.cpu_timings.command_recording_ns,
        native.cpu_timings.queue_submission_ns,
        native.cpu_timings.completion_wait_ns,
        native.cpu_timings.readback_ns,
        native.cpu_timings.presentation_ns,
        native.cpu_timings.gpu_execution_ns,
        native.cpu_timings.backend_total_ns,
        native.cpu_timings.gaussian_gpu_preparation_ns,
    };
    result.telemetry = {
        native.counters.draw_count,
        native.counters.triangle_count,
        native.counters.upload_bytes,
        native.counters.readback_bytes,
        native.counters.allocation_count,
        native.counters.pipeline_creation_count,
        native.counters.present_count,
    };
    result.telemetry.visible_primitive_count =
        native.counters.visible_primitive_count;
    result.telemetry.gaussian_candidate_count =
        native.counters.gaussian_candidate_count;
    result.telemetry.gaussian_visible_count =
        native.counters.gaussian_visible_count;
    result.telemetry.gaussian_hidden_count =
        native.counters.gaussian_hidden_count;
    result.telemetry.gaussian_opacity_culled_count =
        native.counters.gaussian_opacity_culled_count;
    result.telemetry.gaussian_frustum_culled_count =
        native.counters.gaussian_frustum_culled_count;
    result.telemetry.gaussian_invalid_culled_count =
        native.counters.gaussian_invalid_culled_count;
    result.telemetry.gaussian_sorted_count =
        native.counters.gaussian_sorted_count;
    result.telemetry.gaussian_sorting_policy_fallback_count =
        native.counters.gaussian_sorting_policy_fallback_count;
    result.telemetry.gaussian_preparation_cache_hits =
        native.counters.gaussian_preparation_cache_hits;
    result.telemetry.gaussian_preparation_cache_misses =
        native.counters.gaussian_preparation_cache_misses;
    result.telemetry.gaussian_draw_count =
        native.counters.gaussian_draw_count;
    result.telemetry.gaussian_attribute_upload_bytes =
        native.counters.gaussian_attribute_upload_bytes;
    result.telemetry.gaussian_attribute_copy_range_count =
        native.counters.gaussian_attribute_copy_range_count;
    result.telemetry.gaussian_attribute_generation_count =
        native.counters.gaussian_attribute_generation_count;
    result.telemetry.gaussian_upload_bytes =
        native.counters.gaussian_upload_bytes;
    result.telemetry.gaussian_gpu_pre_sort_culled_count =
        native.counters.gaussian_gpu_pre_sort_culled_count;
    result.telemetry.gaussian_gpu_sorted_count =
        native.counters.gaussian_gpu_sorted_count;
    result.telemetry.gaussian_gpu_raster_instance_count =
        native.counters.gaussian_gpu_raster_instance_count;
    result.telemetry.gaussian_gpu_tile_pair_capacity =
        native.counters.gaussian_gpu_tile_pair_capacity;
    result.telemetry.gaussian_gpu_tile_requested_pair_count =
        native.counters.gaussian_gpu_tile_requested_pair_count;
    result.telemetry.gaussian_gpu_tile_clamped_record_count =
        native.counters.gaussian_gpu_tile_clamped_record_count;
    result.telemetry.gaussian_gpu_tile_rejected_pair_count =
        native.counters.gaussian_gpu_tile_rejected_pair_count;
    result.telemetry.gaussian_gpu_tile_culled_record_count =
        native.counters.gaussian_gpu_tile_culled_record_count;
    result.telemetry.gaussian_gpu_tile_raster_frame_count =
        native.counters.gaussian_gpu_tile_raster_frame_count;
    result.telemetry.gaussian_gpu_tile_saturated_count =
        native.counters.gaussian_gpu_tile_saturated_count;
    result.telemetry.gaussian_gpu_tile_early_terminated_count =
        native.counters.gaussian_gpu_tile_early_terminated_count;
    result.telemetry.gaussian_float_color_frame_count =
        native.counters.gaussian_float_color_frame_count;
    result.telemetry.gaussian_gpu_tile_raster_overflow_fallback_count =
        native.counters.gaussian_gpu_tile_raster_overflow_fallback_count;
    if (native.counters.gaussian_gpu_tile_pair_capacity)
      result.telemetry.gaussian_gpu_tile_schedule = render::GaussianTileSchedule::Flat;
    if (native.counters.gaussian_gpu_tile_raster_overflow_fallback_count)
      result.telemetry.gaussian_gpu_tile_overflow_reason = render::GaussianTileOverflowReason::FlatPairs;
    result.telemetry.gaussian_gpu_fallback_count =
        native.counters.gaussian_gpu_preparation_fallback_count +
        native.counters.gaussian_gpu_sort_fallback_count +
        native.counters.gaussian_gpu_raster_fallback_count +
        native.counters.gaussian_gpu_tile_fallback_count +
        native.counters.gaussian_gpu_tile_raster_fallback_count;
    result.telemetry.gpu_scene_upload_bytes =
        native.counters.gpu_scene_upload_bytes;
    result.telemetry.gpu_scene_copy_range_count =
        native.counters.gpu_scene_copy_range_count;
    result.telemetry.gpu_scene_staging_reserved_bytes =
        native.counters.gpu_scene_upload_ring_reserved_bytes;
    result.telemetry.gpu_scene_staging_growth_count =
        native.counters.gpu_scene_upload_ring_growth_count;
    result.telemetry.gpu_scene_staging_growth_bytes =
        native.counters.gpu_scene_upload_ring_growth_bytes;
    result.telemetry.gpu_scene_draw_count =
        native.counters.gpu_scene_draw_count;
    result.telemetry.gpu_driven_candidate_draw_count =
        native.counters.gpu_driven_candidate_draw_count;
    result.telemetry.gpu_driven_visible_draw_count =
        native.counters.gpu_driven_visible_draw_count;
    result.telemetry.gpu_driven_visibility_mask_culled_count =
        native.counters.gpu_driven_visibility_mask_culled_count;
    result.telemetry.gpu_driven_frustum_culled_count =
        native.counters.gpu_driven_frustum_culled_count;
    result.telemetry.gpu_driven_indirect_draw_count =
        native.counters.gpu_driven_indirect_draw_count;
    result.telemetry.gpu_driven_candidate_upload_bytes =
        native.counters.gpu_driven_candidate_upload_bytes;
    result.telemetry.mesh_cpu_draw_visit_count =
        native.counters.mesh_cpu_draw_visit_count;
    result.telemetry.gpu_driven_fallback_count =
        native.counters.gpu_driven_fallback_count;
    result.telemetry.presentation_copy_bytes =
        native.counters.presentation_copy_bytes;
    result.telemetry.requested_aov_mask = native.counters.requested_aov_mask;
    result.telemetry.rendered_aov_mask = native.counters.rendered_aov_mask;
    result.telemetry.cpu_readback_aov_mask =
        native.counters.cpu_readback_aov_mask;
    result.telemetry.requested_aov_count = native.counters.requested_aov_count;
    result.telemetry.rendered_aov_count = native.counters.rendered_aov_count;
    result.telemetry.cpu_readback_aov_count =
        native.counters.cpu_readback_aov_count;
    result.telemetry.wait_count = native.counters.wait_count;
    result.telemetry.resolve_count = native.counters.resolve_count;
    result.telemetry.map_count = native.counters.map_count;
    result.telemetry.buffer_allocation_bytes =
        native.counters.buffer_allocation_bytes;
    result.telemetry.image_allocation_bytes =
        native.counters.image_allocation_bytes;
    result.telemetry.geometry_cache_misses =
        native.counters.geometry_cache_misses;
    result.telemetry.texture_cache_hits = native.counters.texture_cache_hits;
    result.telemetry.texture_cache_misses =
        native.counters.texture_cache_misses;
    result.telemetry.geometry_reconcile_count =
        native.counters.geometry_reconcile_count;
    result.telemetry.texture_reconcile_count =
        native.counters.texture_reconcile_count;
    result.telemetry.sampler_reconcile_count =
        native.counters.sampler_reconcile_count;
    result.telemetry.shader_module_cache_misses =
        native.counters.shader_module_cache_misses;
    result.telemetry.descriptor_pool_creation_count =
        native.counters.descriptor_pool_creation_count;
    result.telemetry.descriptor_allocation_count =
        native.counters.descriptor_allocation_count;
    result.telemetry.descriptor_update_count =
        native.counters.descriptor_update_count;
    result.telemetry.bindless_sampled_image_descriptor_update_count =
        native.counters.bindless_sampled_image_descriptor_update_count;
    result.telemetry.bindless_sampler_descriptor_update_count =
        native.counters.bindless_sampler_descriptor_update_count;
    result.telemetry.generated_material_draw_count =
        native.counters.generated_material_draw_count;
    result.telemetry.generated_material_fallback_count =
        native.counters.generated_material_fallback_count;
    result.telemetry.aov_image_export_count =
        native.counters.aov_image_export_count;
    result.telemetry.material_fallbacks =
        native.counters.material_fallbacks;
    result.material_diagnostics = std::move(native.material_diagnostics);
    readback_bytes_ += result.telemetry.readback_bytes;
    presentation_copy_bytes_ += result.telemetry.presentation_copy_bytes;
    return result;
  }

private:
  using TokenMap = std::map<std::uint64_t, CompletionToken>;

  void ValidatePresentation(render::PresentationTarget target) const {
    if (!presentation_ || target != *presentation_) {
      throw render::RendererError(
          render::RendererErrorCode::InvalidRequest,
          "use presentation target",
          "target is unknown or belongs to another backend");
    }
  }

  TokenMap::iterator FindTokenIterator(render::CompletionToken token) {
    if (token.owner() != owner_ || !token) {
      throw render::RendererError(render::RendererErrorCode::InvalidToken,
          "resolve completion token",
          "token belongs to another backend");
    }
    const auto found = tokens_.find(token.value());
    if (found == tokens_.end()) {
      throw render::RendererError(render::RendererErrorCode::InvalidToken,
          "resolve completion token",
          "token is unknown or already resolved");
    }
    return found;
  }

  CompletionToken FindToken(render::CompletionToken token) const {
    if (token.owner() != owner_ || !token) {
      throw render::RendererError(render::RendererErrorCode::InvalidToken,
          "query completion token",
          "token belongs to another backend");
    }
    const auto found = tokens_.find(token.value());
    if (found == tokens_.end()) {
      throw render::RendererError(render::RendererErrorCode::InvalidToken,
          "query completion token",
          "token is unknown or already resolved");
    }
    return found->second;
  }

  Renderer renderer_;
  ShaderPaths shaders_;
  std::uint64_t owner_{};
  std::uint64_t readback_bytes_{};
  std::uint64_t presentation_copy_bytes_{};
  render::RendererCapabilities capabilities_;
  std::optional<render::PresentationTarget> presentation_;
  TokenMap tokens_;
};

} // namespace

class BackendFactory::Impl {
public:
  explicit Impl(BackendFactoryOptions value) : options(std::move(value)) {
  }
  BackendFactoryOptions options;
};

BackendFactory::BackendFactory(BackendFactoryOptions options)
    : impl_(std::make_unique<Impl>(std::move(options))) {
}
BackendFactory::~BackendFactory() = default;
BackendFactory::BackendFactory(BackendFactory&&) noexcept = default;
BackendFactory& BackendFactory::operator=(BackendFactory&&) noexcept = default;

render::BackendKind BackendFactory::kind() const noexcept {
  return render::BackendKind::Vulkan;
}

render::BackendAvailability BackendFactory::availability() const {
  const auto& shaders = impl_->options.shaders;
  if (shaders.vertex.empty() || shaders.fragment.empty()) {
    return {false, "conventional Forward shader paths are not configured"};
  }
  if (!std::filesystem::exists(shaders.vertex) ||
      !std::filesystem::exists(shaders.fragment)) {
    return {false, "configured Forward shader package is missing"};
  }
  return {true, ""};
}

std::unique_ptr<render::Backend> BackendFactory::Create(
    const render::BackendCreateInfo& info) const {
  auto options = impl_->options.renderer;
  options.enable_validation = info.enable_validation;
  options.frames_in_flight = info.frames_in_flight;
  options.diagnostic_sink = info.diagnostic_sink;
  try {
    return std::make_unique<VulkanBackend>(options, impl_->options.shaders);
  } catch (const RendererError& error) {
    Rethrow(error);
  }
}

} // namespace merlin::vulkan
