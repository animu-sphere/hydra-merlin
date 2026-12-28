#include "hgi_vulkan_bridge.hpp"

#include <pxr/imaging/hgi/blitCmds.h>
#include <pxr/imaging/hgi/blitCmdsOps.h>
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/imaging/hgi/tokens.h>
#include <pxr/base/trace/trace.h>

#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
#include <pxr/imaging/hgiVulkan/blitCmds.h>
#include <pxr/imaging/hgiVulkan/capabilities.h>
#include <pxr/imaging/hgiVulkan/commandBuffer.h>
#include <pxr/imaging/hgiVulkan/commandQueue.h>
#include <pxr/imaging/hgiVulkan/device.h>
#include <pxr/imaging/hgiVulkan/diagnostic.h>
#include <pxr/imaging/hgiVulkan/hgi.h>
#include <pxr/imaging/hgiVulkan/instance.h>
#include <pxr/imaging/hgiVulkan/texture.h>

#include <merlin/vulkan/backend.hpp>
#include "decode_normal.spv.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstring>
#include <exception>
#include <type_traits>

PXR_NAMESPACE_OPEN_SCOPE

namespace {

using Clock = std::chrono::steady_clock;

std::uint64_t ElapsedNanoseconds(Clock::time_point start) {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start)
          .count());
}

#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
template <class Handle>
std::uintptr_t EncodeHandle(Handle handle) noexcept {
  if constexpr (std::is_pointer_v<Handle>) {
    return reinterpret_cast<std::uintptr_t>(handle);
  } else {
    return static_cast<std::uintptr_t>(handle);
  }
}

template <class Handle>
Handle DecodeHandle(std::uintptr_t handle) noexcept {
  if constexpr (std::is_pointer_v<Handle>) {
    return reinterpret_cast<Handle>(handle);
  } else {
    return static_cast<Handle>(handle);
  }
}
#endif

// The validated OpenUSD line is chosen once, by MERLIN_OPENUSD_VALIDATED_
// VERSIONS in the top-level CMakeLists, and the adapter rejects a header
// mismatch at compile time. Deriving the check from that single configured
// value keeps a version bump from silently degrading the bridge to CPU
// fallback the way a duplicated literal list would; capability itself still
// comes from runtime driver detection, never from the version.
constexpr bool IsValidatedOpenUsd(
    [[maybe_unused]] std::uint32_t version) noexcept {
#ifdef MERLIN_OPENUSD_VALIDATED_PXR_VERSION
  return version == MERLIN_OPENUSD_VALIDATED_PXR_VERSION;
#else
  return true;
#endif
}

} // namespace

std::string_view HdMerlinHgiVulkanTransferModeName(
    HdMerlinHgiVulkanTransferMode mode) noexcept {
  switch (mode) {
  case HdMerlinHgiVulkanTransferMode::CpuReadback:
    return "cpu-readback";
  case HdMerlinHgiVulkanTransferMode::GpuCopy:
    return "gpu-copy";
  case HdMerlinHgiVulkanTransferMode::DirectSharedResource:
    return "direct-shared-resource";
  }
  return "unknown";
}

std::string_view HdMerlinHgiVulkanDirectShareRejectionName(
    HdMerlinHgiVulkanDirectShareRejection reason) noexcept {
  switch (reason) {
  case HdMerlinHgiVulkanDirectShareRejection::None:
    return "none";
  case HdMerlinHgiVulkanDirectShareRejection::NotEvaluated:
    return "not-evaluated";
  case HdMerlinHgiVulkanDirectShareRejection::PhysicalDeviceMismatch:
    return "physical-device-mismatch";
  case HdMerlinHgiVulkanDirectShareRejection::LogicalDeviceMismatch:
    return "logical-device-mismatch";
  case HdMerlinHgiVulkanDirectShareRejection::QueueOwnershipUnsupported:
    return "queue-ownership-unsupported";
  case HdMerlinHgiVulkanDirectShareRejection::ApiIncompatible:
    return "api-incompatible";
  case HdMerlinHgiVulkanDirectShareRejection::RequiredExtensionMissing:
    return "required-extension-missing";
  case HdMerlinHgiVulkanDirectShareRejection::FormatUsageMismatch:
    return "format-usage-mismatch";
  case HdMerlinHgiVulkanDirectShareRejection::SampleCountUnsupported:
    return "sample-count-unsupported";
  case HdMerlinHgiVulkanDirectShareRejection::TilingUnsupported:
    return "tiling-unsupported";
  case HdMerlinHgiVulkanDirectShareRejection::MemoryConstraintsUnsupported:
    return "memory-constraints-unsupported";
  case HdMerlinHgiVulkanDirectShareRejection::PublicTextureImportUnavailable:
    return "public-texture-import-unavailable";
  case HdMerlinHgiVulkanDirectShareRejection::HostConsumptionUnretained:
    return "host-consumption-unretained";
  case HdMerlinHgiVulkanDirectShareRejection::CompletionRetentionUnavailable:
    return "completion-retention-unavailable";
  case HdMerlinHgiVulkanDirectShareRejection::ResizeRetirementUnsafe:
    return "resize-retirement-unsafe";
  case HdMerlinHgiVulkanDirectShareRejection::DirectPathUnavailable:
    return "direct-path-unavailable";
  }
  return "unknown";
}

std::string_view HdMerlinHgiVulkanFallbackReasonName(
    HdMerlinHgiVulkanFallbackReason reason) noexcept {
  switch (reason) {
  case HdMerlinHgiVulkanFallbackReason::None:
    return "none";
  case HdMerlinHgiVulkanFallbackReason::BridgeDisabled:
    return "bridge-disabled";
  case HdMerlinHgiVulkanFallbackReason::MissingRenderDriver:
    return "missing-render-driver";
  case HdMerlinHgiVulkanFallbackReason::NonVulkanRenderDriver:
    return "non-vulkan-render-driver";
  case HdMerlinHgiVulkanFallbackReason::UnsupportedOpenUsd:
    return "unsupported-openusd";
  case HdMerlinHgiVulkanFallbackReason::GpuCopyUnavailable:
    return "gpu-copy-unavailable";
  case HdMerlinHgiVulkanFallbackReason::DriverSwapRejected:
    return "driver-swap-rejected";
  case HdMerlinHgiVulkanFallbackReason::InvalidTarget:
    return "invalid-target";
  case HdMerlinHgiVulkanFallbackReason::TargetCreationFailed:
    return "target-creation-failed";
  case HdMerlinHgiVulkanFallbackReason::TargetUploadFailed:
    return "target-upload-failed";
  case HdMerlinHgiVulkanFallbackReason::NativeContextUnavailable:
    return "native-context-unavailable";
  case HdMerlinHgiVulkanFallbackReason::SourceMismatch:
    return "source-mismatch";
  case HdMerlinHgiVulkanFallbackReason::GpuCopyFailed:
    return "gpu-copy-failed";
  }
  return "unknown";
}

HdMerlinHgiVulkanBridgeStatus HdMerlinEvaluateHgiVulkanBridgeSupport(
    bool enabled, std::uint32_t openusd_version, bool render_driver_available,
    bool vulkan_render_driver) noexcept {
  HdMerlinHgiVulkanBridgeStatus result;
  result.openusd_version = openusd_version;
  result.enabled = enabled;
  result.render_driver_available = render_driver_available;
  result.vulkan_render_driver = vulkan_render_driver;

  if (!enabled) {
    result.fallback_reason =
        HdMerlinHgiVulkanFallbackReason::BridgeDisabled;
  } else if (!IsValidatedOpenUsd(openusd_version)) {
    result.fallback_reason =
        HdMerlinHgiVulkanFallbackReason::UnsupportedOpenUsd;
  } else if (!render_driver_available) {
    result.fallback_reason =
        HdMerlinHgiVulkanFallbackReason::MissingRenderDriver;
  } else if (!vulkan_render_driver) {
    result.fallback_reason =
        HdMerlinHgiVulkanFallbackReason::NonVulkanRenderDriver;
  } else {
    result.hgi_owned_targets = true;
    // The first slice deliberately retains Tier 0. This explicit rejection is
    // replaced only when native source metadata and bridge completion exist.
    result.fallback_reason =
        HdMerlinHgiVulkanFallbackReason::GpuCopyUnavailable;
  }
  return result;
}

HdMerlinHgiVulkanDirectShareSupport HdMerlinEvaluateHgiVulkanDirectShare(
    const HdMerlinHgiVulkanDirectShareRequirements& requirements) noexcept {
  using Rejection = HdMerlinHgiVulkanDirectShareRejection;
  const auto reject = [](Rejection reason) noexcept {
    return HdMerlinHgiVulkanDirectShareSupport{false, reason};
  };
  if (!requirements.physical_device_identity) {
    return reject(Rejection::PhysicalDeviceMismatch);
  }
  if (!requirements.logical_device_identity) {
    return reject(Rejection::LogicalDeviceMismatch);
  }
  if (!requirements.queue_ownership_compatible) {
    return reject(Rejection::QueueOwnershipUnsupported);
  }
  if (!requirements.api_compatible) {
    return reject(Rejection::ApiIncompatible);
  }
  if (!requirements.required_extensions_available) {
    return reject(Rejection::RequiredExtensionMissing);
  }
  if (!requirements.format_usage_compatible) {
    return reject(Rejection::FormatUsageMismatch);
  }
  if (!requirements.single_sampled) {
    return reject(Rejection::SampleCountUnsupported);
  }
  if (!requirements.tiling_compatible) {
    return reject(Rejection::TilingUnsupported);
  }
  if (!requirements.memory_constraints_compatible) {
    return reject(Rejection::MemoryConstraintsUnsupported);
  }
  if (!requirements.public_texture_import_available) {
    return reject(Rejection::PublicTextureImportUnavailable);
  }
  if (!requirements.host_consumption_retained) {
    return reject(Rejection::HostConsumptionUnretained);
  }
  if (!requirements.completion_retention_available) {
    return reject(Rejection::CompletionRetentionUnavailable);
  }
  if (!requirements.resize_retirement_safe) {
    return reject(Rejection::ResizeRetirementUnsafe);
  }
  if (!requirements.direct_path_available) {
    return reject(Rejection::DirectPathUnavailable);
  }
  return {true, Rejection::None};
}

HgiFormat HdMerlinHgiFormatForRenderBuffer(HdFormat format) noexcept {
  switch (format) {
  case HdFormatUNorm8Vec4:
    return HgiFormatUNorm8Vec4;
  case HdFormatFloat32Vec4:
    return HgiFormatFloat32Vec4;
  case HdFormatFloat32:
    return HgiFormatFloat32;
  case HdFormatInt32:
    return HgiFormatInt32;
  default:
    return HgiFormatInvalid;
  }
}

#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
// Cache device objects across frames. Each pending copy owns its bindings
// and source view until Hgi retires the command buffer.
struct HdMerlinHgiVulkanBridge::NormalPipeline {
  VkDevice device{};
  VkDescriptorSetLayout bindings{};
  VkPipelineLayout layout{};
  VkPipeline pipeline{};

  ~NormalPipeline() {
    vkDestroyPipeline(device, pipeline, nullptr);
    vkDestroyPipelineLayout(device, layout, nullptr);
    vkDestroyDescriptorSetLayout(device, bindings, nullptr);
  }

  bool Create(VkDevice owner) {
    device = owner;
    const VkDescriptorSetLayoutBinding entries[] = {
        {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = 2;
    set.pBindings = entries;
    VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    info.setLayoutCount = 1;
    info.pSetLayouts = &bindings;
    VkShaderModuleCreateInfo shader{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    shader.codeSize = normalShader_sizeInBytes;
    shader.pCode = normalShader;
    VkShaderModule module{};
    if (vkCreateDescriptorSetLayout(device, &set, nullptr, &bindings) != VK_SUCCESS ||
        vkCreatePipelineLayout(device, &info, nullptr, &layout) != VK_SUCCESS ||
        vkCreateShaderModule(device, &shader, nullptr, &module) != VK_SUCCESS) {
      return false;
    }
    VkComputePipelineCreateInfo compute{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    compute.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    compute.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    compute.stage.module = module;
    compute.stage.pName = "main";
    compute.layout = layout;
    const auto result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1,
        &compute, nullptr, &pipeline);
    vkDestroyShaderModule(device, module, nullptr);
    return result == VK_SUCCESS;
  }

  struct Dispatch {
    std::shared_ptr<NormalPipeline> owner;
    VkImageView view{};
    VkDescriptorPool pool{};
    VkDescriptorSet set{};

    ~Dispatch() {
      vkDestroyDescriptorPool(owner->device, pool, nullptr);
      vkDestroyImageView(owner->device, view, nullptr);
    }

    bool Prepare(VkImage image, VkImageView target) {
      const auto vk_device = owner->device;
      VkImageViewCreateInfo source{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      source.image = image;
      source.viewType = VK_IMAGE_VIEW_TYPE_2D;
      source.format = VK_FORMAT_R8G8B8A8_UNORM;
      source.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      const VkDescriptorPoolSize sizes[] = {
          {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1}};
      VkDescriptorPoolCreateInfo desc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
      desc.maxSets = 1;
      desc.poolSizeCount = 2;
      desc.pPoolSizes = sizes;
      if (vkCreateImageView(vk_device, &source, nullptr, &view) != VK_SUCCESS ||
          vkCreateDescriptorPool(vk_device, &desc, nullptr, &pool) != VK_SUCCESS) {
        return false;
      }
      VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
      alloc.descriptorPool = pool;
      alloc.descriptorSetCount = 1;
      alloc.pSetLayouts = &owner->bindings;
      if (vkAllocateDescriptorSets(vk_device, &alloc, &set) != VK_SUCCESS) {
        return false;
      }
      const VkDescriptorImageInfo images[] = {
          {VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
          {VK_NULL_HANDLE, target, VK_IMAGE_LAYOUT_GENERAL}};
      VkWriteDescriptorSet writes[2]{};
      for (unsigned i = 0; i < 2; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = sizes[i].type;
        writes[i].pImageInfo = &images[i];
      }
      vkUpdateDescriptorSets(vk_device, 2, writes, 0, nullptr);
      return true;
    }

    void Record(VkCommandBuffer cmd, VkImage image, VkImage target,
        std::uint32_t width, std::uint32_t height) const {
      VkImageMemoryBarrier barriers[2]{};
      for (auto& barrier : barriers) {
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      }
      barriers[0].image = image;
      barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      barriers[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      barriers[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
      barriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      barriers[1].image = target;
      barriers[1].oldLayout = barriers[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
      barriers[1].srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
      barriers[1].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 2, barriers);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, owner->pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, owner->layout,
          0, 1, &set, 0, nullptr);
      vkCmdDispatch(cmd, (width + 7) / 8, (height + 7) / 8, 1);
      // Restore the export contract before releasing the frame lease.
      std::swap(barriers[0].oldLayout, barriers[0].newLayout);
      for (auto& barrier : barriers) {
        std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
      }
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 2, barriers);
    }
  };
};
#endif

struct HdMerlinHgiVulkanBridge::Readback {
#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
  VkDevice device{};
  VkBuffer buffer{};
  VkDeviceMemory memory{};
  VkDeviceSize capacity{};
  void* mapped{};
  bool coherent{};

  ~Readback() {
    if (mapped) {
      vkUnmapMemory(device, memory);
    }
    if (buffer) {
      vkDestroyBuffer(device, buffer, nullptr);
    }
    if (memory) {
      vkFreeMemory(device, memory, nullptr);
    }
  }

  bool Allocate(HgiVulkanDevice& owner, VkDeviceSize size) {
    device = owner.GetVulkanDevice();
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &info, nullptr, &buffer) != VK_SUCCESS) {
      return false;
    }
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, buffer, &requirements);
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(owner.GetVulkanPhysicalDevice(), &properties);
    // Prefer cached memory over upload-oriented write-combined heaps.
    std::uint32_t type = properties.memoryTypeCount;
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
      const auto flags = properties.memoryTypes[i].propertyFlags;
      if ((requirements.memoryTypeBits & (1U << i)) &&
          (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
        type = i;
        if (flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) {
          break;
        }
      }
    }
    if (type == properties.memoryTypeCount) {
      return false;
    }
    const auto flags = properties.memoryTypes[type].propertyFlags;
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = type;
    if (vkAllocateMemory(device, &allocation, nullptr, &memory) != VK_SUCCESS ||
        vkBindBufferMemory(device, buffer, memory, 0) != VK_SUCCESS ||
        vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS) {
      return false;
    }
    coherent = (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
    capacity = size;
    return true;
  }

  void Record(HgiVulkanCommandBuffer* commands, HgiVulkanTexture& texture) const {
    const auto& desc = texture.GetDescriptor();
    const auto layout = texture.GetImageLayout();
    const auto access = HgiVulkanTexture::GetDefaultAccessFlags(desc.usage);
    texture.LayoutBarrier(commands, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        access | VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = (desc.usage & HgiTextureUsageBitsDepthTarget)
        ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {static_cast<std::uint32_t>(desc.dimensions[0]),
        static_cast<std::uint32_t>(desc.dimensions[1]), 1};
    const auto cmd = commands->GetVulkanCommandBuffer();
    vkCmdCopyImageToBuffer(cmd, texture.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        buffer, 1, &region);
    texture.LayoutBarrier(commands, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, layout,
        VK_ACCESS_TRANSFER_READ_BIT, access, VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT);

    // Make this copy visible to the CPU and order the next AOV's write.
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = buffer;
    barrier.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 1, &barrier, 0, nullptr);
  }

  bool Read(void* data, std::size_t size) const {
    if (!coherent) {
      VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
      range.memory = memory;
      range.size = VK_WHOLE_SIZE;
      if (vkInvalidateMappedMemoryRanges(device, 1, &range) != VK_SUCCESS) {
        return false;
      }
    }
    std::memcpy(data, mapped, size);
    return true;
  }
#endif
};

HdMerlinHgiVulkanBridge::HdMerlinHgiVulkanBridge(bool enabled)
    : enabled_(enabled),
      status_(HdMerlinEvaluateHgiVulkanBridgeSupport(
          enabled, PXR_VERSION, false, false)) {
}

HdMerlinHgiVulkanBridge::~HdMerlinHgiVulkanBridge() = default;

void HdMerlinHgiVulkanBridge::SetDrivers(const HdDriverVector& drivers) {
  std::scoped_lock lock(mutex_);
  Hgi* discovered = nullptr;
  for (const HdDriver* driver : drivers) {
    if (driver != nullptr && driver->name == HgiTokens->renderDriver &&
        driver->driver.IsHolding<Hgi*>()) {
      discovered = driver->driver.UncheckedGet<Hgi*>();
      break;
    }
  }
  if (discovered != hgi_ && outstanding_targets_ != 0) {
    // Published targets can only be retired by the Hgi that created them.
    // Rather than leak them or hand them to another device, keep the creating
    // Hgi for retirement and stop publishing new targets.
    SetOperationalFallbackLocked(
        HdMerlinHgiVulkanFallbackReason::DriverSwapRejected);
    return;
  }
  if (hgi_ != discovered) {
    normal_pipeline_.reset();
  }
  hgi_ = discovered;
  const bool has_driver = hgi_ != nullptr;
  const bool is_vulkan =
      has_driver && hgi_->GetAPIName() == HgiTokens->Vulkan;
  status_ = HdMerlinEvaluateHgiVulkanBridgeSupport(
      enabled_, PXR_VERSION, has_driver, is_vulkan);
  if (!status_.hgi_owned_targets) {
    hgi_ = nullptr;
    return;
  }
#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
  auto* hgi_vulkan = dynamic_cast<HgiVulkan*>(hgi_);
  HgiVulkanDevice* device =
      hgi_vulkan == nullptr ? nullptr : hgi_vulkan->GetPrimaryDevice();
  HgiVulkanInstance* instance =
      hgi_vulkan == nullptr ? nullptr : hgi_vulkan->GetVulkanInstance();
  HgiVulkanCommandQueue* queue =
      device == nullptr ? nullptr : device->GetCommandQueue();
  if (instance == nullptr || device == nullptr || queue == nullptr ||
      !instance->GetVulkanInstance() || !device->GetVulkanPhysicalDevice() ||
      !device->GetVulkanDevice() || !queue->GetVulkanGraphicsQueue()) {
    SetOperationalFallbackLocked(
        HdMerlinHgiVulkanFallbackReason::NativeContextUnavailable);
    return;
  }
  status_.gpu_copy = true;
  // OpenUSD 26.05 and 26.08 can create Hgi-owned textures but expose no
  // public API that imports an existing VkImage into an HgiTextureHandle.
  // Texture views alias only another Hgi texture. The remaining false fields
  // also prevent a future import API from accidentally selecting a path before
  // host-consumption completion and direct-path lifetime handling exist.
  const auto direct_share = HdMerlinEvaluateHgiVulkanDirectShare({
      .physical_device_identity = true,
      .logical_device_identity = true,
      .queue_ownership_compatible = true,
      .api_compatible = true,
      .required_extensions_available = true,
      .format_usage_compatible = true,
      .single_sampled = true,
      .tiling_compatible = true,
      .memory_constraints_compatible = true,
      .public_texture_import_available = false,
      .host_consumption_retained = false,
      .completion_retention_available = false,
      .resize_retirement_safe = false,
      .direct_path_available = false,
  });
  ++telemetry_.direct_share_evaluation_count;
  telemetry_.direct_share_rejection_count += direct_share.supported ? 0U : 1U;
  status_.direct_shared_resource = direct_share.supported;
  status_.direct_share_rejection = direct_share.rejection;
  status_.selected_mode = direct_share.supported
                              ? HdMerlinHgiVulkanTransferMode::DirectSharedResource
                              : HdMerlinHgiVulkanTransferMode::GpuCopy;
  status_.fallback_reason = HdMerlinHgiVulkanFallbackReason::None;
#endif
}

HdMerlinHgiVulkanBridgeStatus HdMerlinHgiVulkanBridge::status() const {
  std::scoped_lock lock(mutex_);
  return status_;
}

HdMerlinHgiVulkanBridgeTelemetry
HdMerlinHgiVulkanBridge::telemetry() const {
  std::scoped_lock lock(mutex_);
  return telemetry_;
}

std::optional<HdMerlinBorrowedVulkanContext>
HdMerlinHgiVulkanBridge::BorrowedContext() const {
  std::scoped_lock lock(mutex_);
#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
  if (hgi_ == nullptr || !status_.gpu_copy) {
    return std::nullopt;
  }
  auto* hgi_vulkan = dynamic_cast<HgiVulkan*>(hgi_);
  HgiVulkanDevice* device =
      hgi_vulkan == nullptr ? nullptr : hgi_vulkan->GetPrimaryDevice();
  HgiVulkanInstance* instance =
      hgi_vulkan == nullptr ? nullptr : hgi_vulkan->GetVulkanInstance();
  HgiVulkanCommandQueue* queue =
      device == nullptr ? nullptr : device->GetCommandQueue();
  if (instance == nullptr || device == nullptr || queue == nullptr) {
    return std::nullopt;
  }
  const HgiVulkanCapabilities* capabilities = hgi_vulkan->GetCapabilities();
  HdMerlinBorrowedVulkanContext result;
  result.instance = EncodeHandle(instance->GetVulkanInstance());
  result.physical_device = EncodeHandle(device->GetVulkanPhysicalDevice());
  result.device = EncodeHandle(device->GetVulkanDevice());
  result.graphics_queue = EncodeHandle(queue->GetVulkanGraphicsQueue());
  result.graphics_queue_family = device->GetGfxQueueFamilyIndex();
  result.graphics_queue_index = 0;
  result.timeline_semaphore_enabled =
      capabilities != nullptr &&
      capabilities->vkVulkan12Features.timelineSemaphore == VK_TRUE;
  // The validated HgiVulkan packages expose physical-device support here,
  // but do not enable drawIndirectFirstInstance when creating VkDevice.
  result.draw_indirect_first_instance_enabled = false;
  result.validation_enabled = HgiVulkanIsValidationEnabled();
  result.debug_utils_enabled =
      instance->vkCreateDebugUtilsMessengerEXT != nullptr;
  return result;
#else
  return std::nullopt;
#endif
}

HgiTextureHandle HdMerlinHgiVulkanBridge::CreateTarget(
    const HgiTextureDesc& descriptor, bool recreation) {
  Hgi* hgi = nullptr;
  {
    std::scoped_lock lock(mutex_);
    if (hgi_ == nullptr || !status_.hgi_owned_targets) {
      // Preserve the capability-level reason selected by SetDrivers.
      return {};
    }
    hgi = hgi_;
  }
  // Only single-sampled 2D targets are published, so the descriptor has to be
  // exactly one texel deep: a HgiTextureType2D image with a deeper extent is
  // invalid in Vulkan rather than merely unused.
  if (descriptor.format == HgiFormatInvalid ||
      descriptor.type != HgiTextureType2D ||
      descriptor.dimensions[0] <= 0 || descriptor.dimensions[1] <= 0 ||
      descriptor.dimensions[2] != 1 || descriptor.layerCount != 1 ||
      descriptor.sampleCount != HgiSampleCount1) {
    std::scoped_lock lock(mutex_);
    SetOperationalFallbackLocked(
        HdMerlinHgiVulkanFallbackReason::InvalidTarget);
    return {};
  }

  try {
    HgiTextureHandle target = hgi->CreateTexture(descriptor);
    if (!target) {
      std::scoped_lock lock(mutex_);
      SetOperationalFallbackLocked(
          HdMerlinHgiVulkanFallbackReason::TargetCreationFailed);
      return {};
    }
    std::scoped_lock lock(mutex_);
    ++outstanding_targets_;
    ++telemetry_.target_generation;
    ++telemetry_.target_creations;
    telemetry_.target_recreations += recreation ? 1U : 0U;
    return target;
  } catch (const std::exception&) {
    std::scoped_lock lock(mutex_);
    SetOperationalFallbackLocked(
        HdMerlinHgiVulkanFallbackReason::TargetCreationFailed);
    return {};
  }
}

void HdMerlinHgiVulkanBridge::DestroyTarget(HgiTextureHandle* target) {
  if (target == nullptr || !*target) {
    return;
  }
  Hgi* hgi = nullptr;
  {
    std::scoped_lock lock(mutex_);
    hgi = hgi_;
  }
  if (hgi != nullptr) {
    hgi->DestroyTexture(target);
    std::scoped_lock lock(mutex_);
    ++telemetry_.target_retirements;
  } else {
    // SetDrivers refuses to drop an Hgi that still owns targets, so this is
    // unreachable; dropping the handle would leak the texture, so make that
    // visible rather than silent.
    *target = {};
    std::scoped_lock lock(mutex_);
    ++telemetry_.target_orphans;
  }
  std::scoped_lock lock(readback_mutex_, mutex_);
  if (outstanding_targets_ != 0) {
    --outstanding_targets_;
    if (outstanding_targets_ == 0) {
      readback_.reset();
    }
  }
}

bool HdMerlinHgiVulkanBridge::Upload(HgiTextureHandle target, const void* data,
    std::size_t byte_size) {
  TRACE_SCOPE("HdMerlinHgiVulkanBridge::Upload");
  Hgi* hgi = nullptr;
  {
    std::scoped_lock lock(mutex_);
    if (hgi_ == nullptr || !target || data == nullptr || byte_size == 0) {
      SetOperationalFallbackLocked(
          HdMerlinHgiVulkanFallbackReason::InvalidTarget);
      return false;
    }
    hgi = hgi_;
  }

  const auto encode_start = Clock::now();
  try {
    HgiBlitCmdsUniquePtr commands = hgi->CreateBlitCmds();
    if (!commands) {
      std::scoped_lock lock(mutex_);
      SetOperationalFallbackLocked(
          HdMerlinHgiVulkanFallbackReason::TargetUploadFailed);
      return false;
    }
    HgiTextureCpuToGpuOp upload;
    upload.cpuSourceBuffer = data;
    upload.bufferByteSize = byte_size;
    upload.gpuDestinationTexture = target;
    commands->CopyTextureCpuToGpu(upload);
    // Same-Hgi queue ordering makes this upload visible to the later host
    // composite without a queue/device idle wait.
    hgi->SubmitCmds(commands.get(), HgiSubmitWaitTypeNoWait);
  } catch (const std::exception&) {
    std::scoped_lock lock(mutex_);
    SetOperationalFallbackLocked(
        HdMerlinHgiVulkanFallbackReason::TargetUploadFailed);
    return false;
  }

  std::scoped_lock lock(mutex_);
  ++telemetry_.cpu_upload_count;
  telemetry_.cpu_upload_bytes += byte_size;
  telemetry_.cpu_upload_encode_ns += ElapsedNanoseconds(encode_start);
  return true;
}

bool HdMerlinHgiVulkanBridge::Download(
    HgiTextureHandle target, void* data, std::size_t byte_size) {
  TRACE_SCOPE("HdMerlinHgiVulkanBridge::Download");
  Hgi* hgi = nullptr;
  {
    std::scoped_lock lock(mutex_);
    if (hgi_ == nullptr || !target || data == nullptr || byte_size == 0 ||
        target->GetDescriptor().pixelsByteSize != byte_size) {
      return false;
    }
    hgi = hgi_;
  }
  const auto start = Clock::now();
  try {
    auto commands = hgi->CreateBlitCmds();
    if (!commands) {
      return false;
    }
#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
    auto* native = dynamic_cast<HgiVulkanBlitCmds*>(commands.get());
    auto* texture = dynamic_cast<HgiVulkanTexture*>(target.Get());
    if (!native || !texture) {
      return false;
    }
    const auto& desc = texture->GetDescriptor();
    const bool normal = desc.format == HgiFormatFloat32Vec4;
    if ((!normal && desc.format != HgiFormatFloat32 && desc.format != HgiFormatInt32) ||
        byte_size != static_cast<std::size_t>(desc.dimensions[0]) * desc.dimensions[1] *
                         (normal ? 16U : 4U)) {
      return false;
    }
    // Serialize reuse through the fence and memcpy. Completion handlers
    // take mutex_, so keep that lock free during submission.
    std::scoped_lock readback_lock(readback_mutex_);
    if (!readback_ || readback_->capacity < byte_size) {
      auto next = std::make_unique<Readback>();
      if (!next->Allocate(*texture->GetDevice(), byte_size)) {
        return false;
      }
      readback_ = std::move(next);
    }
    commands->PushDebugGroup("Merlin demand-driven AOV download");
    if (!native->GetCommandBuffer()) {
      return false;
    }
    readback_->Record(native->GetCommandBuffer(), *texture);
#else
    commands->PushDebugGroup("Merlin demand-driven AOV download");
    HgiTextureGpuToCpuOp download;
    download.gpuSourceTexture = target;
    download.cpuDestinationBuffer = data;
    download.destinationBufferByteSize = byte_size;
    commands->CopyTextureGpuToCpu(download);
#endif
    commands->PopDebugGroup();
    // Map promises completed CPU data. Wait for this submission's fence,
    // never for the entire device, and keep the target alive through the copy.
    hgi->SubmitCmds(commands.get(), HgiSubmitWaitTypeWaitUntilCompleted);
#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
    if (!readback_->Read(data, byte_size)) {
      return false;
    }
#endif
  } catch (const std::exception&) {
    return false;
  }
  std::scoped_lock lock(mutex_);
  ++telemetry_.cpu_download_count;
  telemetry_.cpu_download_bytes += byte_size;
  telemetry_.cpu_download_ns += ElapsedNanoseconds(start);
  return true;
}

bool HdMerlinHgiVulkanBridge::Copy(
    HgiTextureHandle target, merlin::vulkan::AovImageExport&& source,
    std::shared_ptr<merlin::render::Backend> backend,
    std::uint64_t& submission_serial) {
  TRACE_SCOPE("HdMerlinHgiVulkanBridge::Copy");
  submission_serial = 0;
#if defined(MERLIN_HYDRA2_HAVE_HGI_VULKAN_NATIVE)
  auto* exporter = backend == nullptr
                       ? nullptr
                       : dynamic_cast<merlin::vulkan::AovImageExporter*>(
                             backend.get());
  auto lease = std::make_shared<merlin::vulkan::AovImageLease>(
      std::move(source.lease));
  const auto release_lease = [&]() noexcept {
    if (exporter == nullptr || !*lease) {
      return;
    }
    try {
      exporter->ReleaseAovImage(std::move(*lease));
    } catch (const std::exception&) {
    }
  };

  Hgi* hgi = nullptr;
  std::uint64_t copy_serial{};
  {
    std::scoped_lock lock(mutex_);
    if (hgi_ == nullptr || !status_.gpu_copy || !target ||
        exporter == nullptr || !*lease) {
      release_lease();
      SetOperationalFallbackLocked(
          HdMerlinHgiVulkanFallbackReason::GpuCopyUnavailable);
      return false;
    }
    hgi = hgi_;
    copy_serial = ++next_copy_serial_;
  }

  const auto set_fallback = [&](HdMerlinHgiVulkanFallbackReason reason) {
    std::scoped_lock lock(mutex_);
    SetOperationalFallbackLocked(reason);
  };
  auto* hgi_vulkan = dynamic_cast<HgiVulkan*>(hgi);
  auto* destination = dynamic_cast<HgiVulkanTexture*>(target.Get());
  HgiVulkanDevice* device =
      hgi_vulkan == nullptr ? nullptr : hgi_vulkan->GetPrimaryDevice();
  const HgiTextureDesc* destination_descriptor =
      destination == nullptr ? nullptr : &destination->GetDescriptor();
  const bool depth = source.product.aov == merlin::Aov::Depth;
  const bool ids = source.product.aov == merlin::Aov::PrimId ||
                   source.product.aov == merlin::Aov::InstanceId;
  const auto format = depth ? VK_FORMAT_D32_SFLOAT
                           : ids ? VK_FORMAT_R32_UINT : VK_FORMAT_R8G8B8A8_UNORM;
  const bool normal = source.product.aov == merlin::Aov::Color && destination_descriptor &&
                      destination_descriptor->format == HgiFormatFloat32Vec4;
  const auto hgi_format = normal ? HgiFormatFloat32Vec4 : depth ? HgiFormatFloat32
                               : ids ? HgiFormatInt32 : HgiFormatUNorm8Vec4;
  const auto aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
  const auto usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     (depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                            : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
  const bool valid_source =
      device != nullptr && destination != nullptr &&
      destination->GetDevice() == device &&
      (source.product.aov == merlin::Aov::Color || depth || ids) &&
      source.product.width == static_cast<std::uint32_t>(
                                  destination_descriptor->dimensions[0]) &&
      source.product.height == static_cast<std::uint32_t>(
                                   destination_descriptor->dimensions[1]) &&
      source.physical_device ==
          EncodeHandle(device->GetVulkanPhysicalDevice()) &&
      source.device == EncodeHandle(device->GetVulkanDevice()) &&
      source.image != 0 &&
      source.native_format ==
          static_cast<std::uint32_t>(format) &&
      source.native_layout == static_cast<std::uint32_t>(
                                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) &&
      source.native_stage_mask ==
          static_cast<std::uint32_t>(VK_PIPELINE_STAGE_TRANSFER_BIT) &&
      source.native_access_mask ==
          static_cast<std::uint32_t>(VK_ACCESS_TRANSFER_READ_BIT) &&
      source.native_aspect_mask ==
          static_cast<std::uint32_t>(aspect) &&
      (source.native_usage_mask & static_cast<std::uint32_t>(usage)) ==
          static_cast<std::uint32_t>(usage) &&
      source.native_tiling ==
          static_cast<std::uint32_t>(VK_IMAGE_TILING_OPTIMAL) &&
      (source.native_memory_property_mask &
          static_cast<std::uint32_t>(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) != 0 &&
      source.native_sharing_mode ==
          static_cast<std::uint32_t>(VK_SHARING_MODE_EXCLUSIVE) &&
      source.queue_family == device->GetGfxQueueFamilyIndex() &&
      source.renderer_completion != 0 &&
      source.renderer_completion == lease->completion_value() &&
      source.sample_count == 1 &&
      destination_descriptor->format == hgi_format &&
      (!normal || ((source.native_usage_mask & VK_IMAGE_USAGE_SAMPLED_BIT) &&
          (destination_descriptor->usage & HgiTextureUsageBitsShaderWrite) &&
          destination->GetImageLayout() == VK_IMAGE_LAYOUT_GENERAL)) &&
      ((destination_descriptor->usage & HgiTextureUsageBitsDepthTarget) != 0) == depth &&
      destination_descriptor->sampleCount == HgiSampleCount1;
  if (!valid_source) {
    release_lease();
    set_fallback(HdMerlinHgiVulkanFallbackReason::SourceMismatch);
    return false;
  }

  const auto encode_start = Clock::now();
  try {
    std::shared_ptr<NormalPipeline::Dispatch> dispatch;
    if (normal) {
      if (!normal_pipeline_) {
        auto pipeline = std::make_shared<NormalPipeline>();
        if (!pipeline->Create(device->GetVulkanDevice())) {
          release_lease();
          set_fallback(HdMerlinHgiVulkanFallbackReason::GpuCopyFailed);
          return false;
        }
        normal_pipeline_ = std::move(pipeline);
      }
      dispatch = std::make_shared<NormalPipeline::Dispatch>();
      dispatch->owner = normal_pipeline_;
      if (!dispatch->Prepare(DecodeHandle<VkImage>(source.image), destination->GetImageView())) {
        release_lease();
        set_fallback(HdMerlinHgiVulkanFallbackReason::GpuCopyFailed);
        return false;
      }
    }
    HgiBlitCmdsUniquePtr commands = hgi->CreateBlitCmds();
    auto* vulkan_commands = commands == nullptr
                                ? nullptr
                                : dynamic_cast<HgiVulkanBlitCmds*>(
                                      commands.get());
    if (vulkan_commands == nullptr) {
      release_lease();
      set_fallback(HdMerlinHgiVulkanFallbackReason::GpuCopyFailed);
      return false;
    }
    commands->PushDebugGroup("Merlin HgiVulkan GPU copy");
    HgiVulkanCommandBuffer* command_buffer =
        vulkan_commands->GetCommandBuffer();
    if (command_buffer == nullptr) {
      release_lease();
      set_fallback(HdMerlinHgiVulkanFallbackReason::GpuCopyFailed);
      return false;
    }

    if (dispatch) {
      dispatch->Record(command_buffer->GetVulkanCommandBuffer(), DecodeHandle<VkImage>(source.image),
          destination->GetImage(), source.product.width, source.product.height);
    } else {
      const VkImageLayout destination_layout = destination->GetImageLayout();
      const VkAccessFlags destination_access =
          HgiVulkanTexture::GetDefaultAccessFlags(destination_descriptor->usage);
      destination->LayoutBarrier(
          command_buffer, destination_layout,
          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, destination_access,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT);

      VkImageCopy region{};
      region.srcSubresource.aspectMask = aspect;
      region.srcSubresource.layerCount = 1;
      region.dstSubresource.aspectMask = aspect;
      region.dstSubresource.layerCount = 1;
      region.extent = {source.product.width, source.product.height, 1};
      vkCmdCopyImage(command_buffer->GetVulkanCommandBuffer(),
          DecodeHandle<VkImage>(source.image),
          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          destination->GetImage(),
          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

      destination->LayoutBarrier(
          command_buffer, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          destination_layout, VK_ACCESS_TRANSFER_WRITE_BIT,
          destination_access, VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT);
    }
    commands->PopDebugGroup();

    const auto weak_bridge = weak_from_this();
    command_buffer->AddCompletedHandler(
        [backend = std::move(backend), lease, weak_bridge,
            dispatch, copy_serial]() mutable noexcept {
          dispatch.reset();
          if (auto* completed_exporter =
                  dynamic_cast<merlin::vulkan::AovImageExporter*>(
                      backend.get());
              completed_exporter != nullptr && *lease) {
            try {
              completed_exporter->ReleaseAovImage(std::move(*lease));
            } catch (const std::exception&) {
            }
          }
          if (const auto bridge = weak_bridge.lock()) {
            std::scoped_lock completion_lock(bridge->mutex_);
            bridge->completed_copy_serial_ =
                std::max(bridge->completed_copy_serial_, copy_serial);
            ++bridge->telemetry_.gpu_copy_completion_count;
            bridge->telemetry_.gpu_copy_pending_count =
                bridge->telemetry_.gpu_copy_count >
                        bridge->telemetry_.gpu_copy_completion_count
                    ? bridge->telemetry_.gpu_copy_count -
                          bridge->telemetry_.gpu_copy_completion_count
                    : 0;
          }
        });
    hgi->SubmitCmds(commands.get(), HgiSubmitWaitTypeNoWait);
  } catch (const std::exception&) {
    release_lease();
    set_fallback(HdMerlinHgiVulkanFallbackReason::GpuCopyFailed);
    return false;
  }

  std::scoped_lock lock(mutex_);
  ++telemetry_.gpu_copy_count;
  telemetry_.gpu_copy_pending_count =
      telemetry_.gpu_copy_count > telemetry_.gpu_copy_completion_count
          ? telemetry_.gpu_copy_count - telemetry_.gpu_copy_completion_count
          : 0;
  telemetry_.gpu_copy_bytes +=
      static_cast<std::uint64_t>(source.product.width) *
      source.product.height * (normal ? 16U : 4U);
  telemetry_.gpu_copy_encode_ns += ElapsedNanoseconds(encode_start);
  submission_serial = copy_serial;
  return true;
#else
  (void)target;
  (void)source;
  (void)backend;
  std::scoped_lock lock(mutex_);
  SetOperationalFallbackLocked(
      HdMerlinHgiVulkanFallbackReason::GpuCopyUnavailable);
  return false;
#endif
}

bool HdMerlinHgiVulkanBridge::IsCopyComplete(
    std::uint64_t submission_serial) const {
  if (submission_serial == 0) {
    return false;
  }
  std::scoped_lock lock(mutex_);
  return completed_copy_serial_ >= submission_serial;
}

void HdMerlinHgiVulkanBridge::SetOperationalFallbackLocked(
    HdMerlinHgiVulkanFallbackReason reason) noexcept {
  status_.hgi_owned_targets = false;
  status_.gpu_copy = false;
  status_.direct_shared_resource = false;
  status_.selected_mode = HdMerlinHgiVulkanTransferMode::CpuReadback;
  status_.fallback_reason = reason;
}

PXR_NAMESPACE_CLOSE_SCOPE
