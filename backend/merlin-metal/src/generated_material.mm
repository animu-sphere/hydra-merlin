#include "backend_impl.hpp"

namespace merlin::metal {
namespace {

constexpr std::uint32_t kMaxInlineParameterBytes = 4096;
// The composed shader reserves textures 8 through 11 for renderer inputs.
constexpr std::uint32_t kGeneratedTextureSlots = 8;
constexpr std::uint32_t kMetalSamplerSlots = 16;

bool PackParameter(std::span<std::byte> buffer,
    const GeneratedMaterialParameterBinding& binding,
    const MaterialParameterValueEntry& state) {
  if (state.type != binding.layout.type ||
      state.values.size() != binding.layout.array_size || state.values.empty()) {
    return false;
  }
  for (std::size_t index = 0; index < state.values.size(); ++index) {
    const bool copied = std::visit([&](const auto& value) {
      // Slang represents a buffer bool as a 32-bit integer.
      const auto encoded = [&] {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(value)>, bool>) {
          return static_cast<std::uint32_t>(value);
        } else {
          return value;
        }
      }();
      const auto stride = binding.array_stride == 0 ? sizeof(encoded) : binding.array_stride;
      if (stride < sizeof(encoded) || binding.offset > buffer.size() ||
          sizeof(encoded) > buffer.size() - binding.offset ||
          index > (buffer.size() - binding.offset - sizeof(encoded)) / stride) {
        return false;
      }
      const auto offset = binding.offset + stride * index;
      std::memcpy(buffer.data() + offset, &encoded, sizeof(encoded));
      return true;
    }, state.values[index]);
    if (!copied) {
      return false;
    }
  }
  return true;
}

} // namespace

void Backend::Impl::RegisterGeneratedMaterials() {
  for (auto& artifact : options_.generated_material_artifacts) {
    if (artifact.module_key.empty() || artifact.forward_library.empty() || artifact.opaque_capture_library.empty() ||
        generated_material_artifacts_.contains(artifact.module_key)) {
      throw render::RendererError(render::RendererErrorCode::InvalidRequest,
          "register Metal material artifact",
          "module keys and library paths must be present and keys must be unique");
    }
    auto& material = generated_material_artifacts_[artifact.module_key];
    material.reflection = {"metal",
        {"merlin_fragment_materialx", "merlin_fragment_opaque_materialx"}, {}, {}};
    for (const auto& binding : artifact.parameters) {
      material.reflection.parameters.entries.push_back(binding.layout);
    }
    for (const auto& binding : artifact.resources) {
      material.reflection.resources.entries.push_back(binding.layout);
    }
    material.artifact = std::move(artifact);
  }
  options_.generated_material_artifacts.clear();
}

id<MTLRenderPipelineState> Backend::Impl::GetGeneratedMaterialPipeline(
    RegisteredGeneratedMaterial& material, bool capture, bool float_color,
    FrameBuild& build, MaterialDiagnosticCategory& failure) {
  const std::size_t variant = capture ? 2U : static_cast<std::size_t>(float_color);
  auto& pipeline = material.pipelines[variant];
  if (pipeline != nil) {
    return pipeline;
  }
  auto& library = material.libraries[capture];
  if (library == nil) {
    const auto& path = capture ? material.artifact.opaque_capture_library : material.artifact.forward_library;
    NSURL* url = [NSURL fileURLWithFileSystemRepresentation:path.c_str()
                                                 isDirectory:NO relativeToURL:nil];
    library = [device_ newLibraryWithURL:url error:nil];
    ++build.telemetry.shader_module_cache_misses;
  }
  if (library == nil) {
    failure = MaterialDiagnosticCategory::CacheCorrupt;
    return nil;
  }
  MTLRenderPipelineDescriptor* descriptor =
      [capture ? generated_capture_descriptor_ : generated_forward_descriptor_ copy];
  NSString* entry = capture ? @"merlin_fragment_opaque_materialx" : @"merlin_fragment_materialx";
  descriptor.fragmentFunction = [library newFunctionWithName:entry];
  if (!capture && !float_color) {
    descriptor.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
  }
  if (descriptor.fragmentFunction != nil) {
    pipeline = [device_ newRenderPipelineStateWithDescriptor:descriptor error:nil];
  }
  if (pipeline == nil) {
    failure = MaterialDiagnosticCategory::TargetFailure;
  } else {
    ++build.telemetry.pipeline_creation_count;
  }
  return pipeline;
}

id<MTLRenderPipelineState> Backend::Impl::BindGeneratedMaterial(
    id<MTLRenderCommandEncoder> encoder, const extraction::MaterialRecord& material,
    const extraction::GeometryRecord& geometry, render::ForwardMeshPass pass,
    bool float_color, FrameBuild& build) {
  const auto& module = *material.module;
  const bool capture = pass == render::ForwardMeshPass::RefractionCapture;
  const auto reject = [&](MaterialDiagnosticCategory category, std::string message,
                          std::string input = {}) -> id<MTLRenderPipelineState> {
    if (!capture) {
      ++build.telemetry.generated_material_fallback_count;
      build.telemetry.material_fallbacks.Record(MaterialFallback::BasicMaterial);
      MaterialDiagnostic diagnostic;
      diagnostic.category = category;
      diagnostic.severity = DiagnosticSeverity::Warning;
      diagnostic.fallback = MaterialFallback::BasicMaterial;
      diagnostic.message = std::move(message);
      diagnostic.context.material_identity = module.key;
      diagnostic.context.backend_target = "metal";
      diagnostic.context.input_name = std::move(input);
      build.material_diagnostics.push_back(std::move(diagnostic));
    }
    return nil;
  };
  if (material.alpha_mode == AlphaMode::Blended ||
      HasMaterialFeature(material.features, MaterialFeature::OpacityTexture)) {
    return reject(MaterialDiagnosticCategory::TargetFailure,
        "blending and opacity textures require handwritten Forward");
  }
  if (!geometry.has_texcoords &&
      (static_cast<std::uint32_t>(module.requirements.inputs) &
          static_cast<std::uint32_t>(MaterialInputRequirement::Texcoord0)) != 0U) {
    return reject(MaterialDiagnosticCategory::UnsupportedInput,
        "the draw has no UV0 for the generated material", "texcoord_0");
  }
  const auto registered = generated_material_artifacts_.find(module.key);
  if (registered == generated_material_artifacts_.end()) {
    return reject(MaterialDiagnosticCategory::CacheIncompatible,
        "no Metal artifact is registered for the material module");
  }
  auto& registered_material = registered->second;
  const auto& artifact = registered_material.artifact;
  const auto abi = VerifyMaterialAbi(module);
  if (!abi.empty()) {
    return reject(abi.front().category, abi.front().message, abi.front().context.input_name);
  }
  const auto reflected = VerifyMaterialTargetReflection(module, registered_material.reflection);
  if (!reflected.empty()) {
    return reject(reflected.front().category, reflected.front().message,
        reflected.front().context.input_name);
  }
  if (artifact.parameter_buffer_size > kMaxInlineParameterBytes) {
    return reject(MaterialDiagnosticCategory::ReflectionMismatch,
        "generated parameter block exceeds Metal's inline buffer limit");
  }
  std::vector<std::byte> parameters(artifact.parameter_buffer_size);
  for (const auto& binding : artifact.parameters) {
    const auto parameter = std::ranges::find(material.generated_parameters.entries,
        binding.layout.name, &MaterialParameterValueEntry::name);
    if (parameter == material.generated_parameters.entries.end() ||
        !PackParameter(parameters, binding, *parameter)) {
      return reject(MaterialDiagnosticCategory::ReflectionMismatch,
          "generated parameter state does not fit the Metal layout", binding.layout.name);
    }
  }

  struct Resource {
    const GeneratedMaterialResourceBinding& binding;
    id<MTLTexture> texture;
    id<MTLSamplerState> sampler;
  };
  std::vector<Resource> resources;
  resources.reserve(artifact.resources.size());
  std::array<bool, kGeneratedTextureSlots> used_textures{};
  std::array<bool, kMetalSamplerSlots> used_samplers{};
  for (const auto& binding : artifact.resources) {
    const auto state = std::ranges::find(material.generated_resources.entries,
        binding.layout.name, &MaterialResourceBindingEntry::name);
    if (binding.layout.type != MaterialValueType::CombinedTextureSampler ||
        binding.layout.array_size != 1 || binding.texture_index >= used_textures.size() ||
        binding.sampler_index >= used_samplers.size() ||
        used_textures[binding.texture_index] || used_samplers[binding.sampler_index] ||
        state == material.generated_resources.entries.end() ||
        state->type != binding.layout.type || state->values.size() != 1) {
      return reject(MaterialDiagnosticCategory::ReflectionMismatch,
          "generated resource does not match the supported Metal layout", binding.layout.name);
    }
    const auto& value = state->values.front();
    const auto texture = textures_.find(value.texture.value());
    const auto sampler = samplers_.find(value.sampler.value());
    if (texture == textures_.end() || sampler == samplers_.end()) {
      return reject(MaterialDiagnosticCategory::MissingTexture,
          "a generated texture or sampler is unavailable", binding.layout.name);
    }
    used_textures[binding.texture_index] = true;
    used_samplers[binding.sampler_index] = true;
    resources.push_back({binding, texture->second.texture, sampler->second.sampler});
  }

  if (const auto failure = build.generated_capture_failures.find(module.key);
      failure != build.generated_capture_failures.end()) {
    return reject(failure->second,
        "the registered Metal material could not prepare both Forward and opaque capture");
  }
  // The earlier capture pass must choose the same material path as the main
  // pass. Prepare both variants before encoding a generated capture draw.
  MaterialDiagnosticCategory failure{};
  auto pipeline = GetGeneratedMaterialPipeline(registered_material, false, float_color, build, failure);
  if (capture && pipeline != nil) {
    pipeline = GetGeneratedMaterialPipeline(registered_material, true, float_color, build, failure);
  }
  if (pipeline == nil) {
    if (capture) {
      build.generated_capture_failures.try_emplace(module.key, failure);
    }
    return reject(failure, failure == MaterialDiagnosticCategory::CacheCorrupt
        ? "the registered Metal material library could not be loaded"
        : "the registered Metal library cannot create the required Forward pipeline");
  }
  [encoder setRenderPipelineState:pipeline];
  if (!parameters.empty()) {
    [encoder setFragmentBytes:parameters.data() length:parameters.size() atIndex:0];
  }
  for (const auto& resource : resources) {
    [encoder setFragmentTexture:resource.texture atIndex:resource.binding.texture_index];
    [encoder setFragmentSamplerState:resource.sampler atIndex:resource.binding.sampler_index];
  }
  if (!capture) {
    ++build.telemetry.generated_material_draw_count;
  }
  return pipeline;
}

} // namespace merlin::metal
