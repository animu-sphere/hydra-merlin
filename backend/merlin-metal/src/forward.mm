#include "backend_impl.hpp"

#include <merlin/render/surface_geometry.hpp>

namespace merlin::metal {
namespace {

bool ValidDrawIndices(const extraction::FrameSnapshot& snapshot,
    const extraction::DrawRecord& draw) {
  return draw.geometry_index < snapshot.geometries.size() &&
      draw.material_index < snapshot.materials.size() &&
      draw.instance_index < snapshot.instances.size();
}

bool NeedsOpaqueSceneCapture(const render::RenderRequest& request) {
  const auto mode = request.mesh_display.mode;
  if (!render::UsesForwardSurfaceLighting(mode, request.debug_view)) {
    return false;
  }
  const auto& snapshot = *request.snapshot;
  if (std::none_of(snapshot.materials.begin(), snapshot.materials.end(),
          [](const auto& material) { return material.parameters.transmission_weight > 0.0F; })) {
    return false;
  }
  bool opaque = false;
  bool transmissive = false;
  for (const auto& draw : snapshot.draws) {
    if (!ValidDrawIndices(snapshot, draw) || !snapshot.instances[draw.instance_index].visible)
      continue;
    if (render::IsForwardTransmissiveMaterial(snapshot.materials[draw.material_index],
            snapshot.geometries[draw.geometry_index].has_texcoords)) {
      transmissive = true;
    } else if (snapshot.materials[draw.material_index].alpha_mode != AlphaMode::Blended) {
      opaque = true;
    }
    if (opaque && transmissive)
      return true;
  }
  return false;
}

} // namespace

MaterialConstants
Backend::Impl::MakeMaterial(const extraction::MaterialRecord& material,
    const render::ForwardLighting& lighting,
    const render::ForwardFramePolicy& frame_policy) {
  return render::MakeForwardMaterialConstants<MaterialConstants>(material, lighting, frame_policy);
}

void Backend::Impl::EncodeRender(id<MTLCommandBuffer> command, FrameContext& frame,
    const render::RenderRequest& request, FrameBuild& build) {
  MTLRenderPassDescriptor* pass =
      [MTLRenderPassDescriptor renderPassDescriptor];
  const bool float_color = !request.snapshot->gaussians.empty() ||
                           request.gpu_driven_gaussian.mode != render::GpuDrivenGaussianMode::Disabled;
  pass.colorAttachments[0].texture = float_color ? frame.gaussian_color : frame.color;
  build.telemetry.gaussian_float_color_frame_count = float_color ? 1 : 0;
  pass.colorAttachments[0].loadAction = MTLLoadActionClear;
  pass.colorAttachments[0].storeAction = MTLStoreActionStore;
  pass.colorAttachments[0].clearColor =
      MTLClearColorMake(request.clear_color.x, request.clear_color.y,
          request.clear_color.z, request.clear_color.w);
  pass.colorAttachments[1].texture = frame.prim_id;
  pass.colorAttachments[1].loadAction = MTLLoadActionClear;
  pass.colorAttachments[1].storeAction = MTLStoreActionStore;
  pass.colorAttachments[1].clearColor =
      MTLClearColorMake(std::numeric_limits<std::uint32_t>::max(), 0, 0, 0);
  pass.colorAttachments[2].texture = frame.instance_id;
  pass.colorAttachments[2].loadAction = MTLLoadActionClear;
  pass.colorAttachments[2].storeAction = MTLStoreActionStore;
  pass.colorAttachments[2].clearColor =
      MTLClearColorMake(std::numeric_limits<std::uint32_t>::max(), 0, 0, 0);
  pass.depthAttachment.texture = frame.depth;
  pass.depthAttachment.loadAction = MTLLoadActionClear;
  pass.depthAttachment.storeAction = MTLStoreActionStore;
  pass.depthAttachment.clearDepth = 1.0;

  // Metal maps NDC +Y to decreasing framebuffer rows.
  render::ForwardFramePolicy frame_policy{
      render::PackForwardOutputTransform(request.output_transform),
      render::PackForwardSurfacePolicy(request.snapshot->front_face,
          render::NdcYDirection::Up, request.debug_view, request.mesh_display.mode)};
  const auto lighting = render::PrepareForwardLighting(*request.snapshot,
      render::PackagedDiffuseEnvironment().coefficients, request.forward_lighting,
      render::UsesForwardSurfaceLighting(request.mesh_display.mode, request.debug_view));
  if (lighting.shadow) {
    EncodeForwardShadow(command, frame, *request.snapshot, *lighting.shadow, build);
  }
  const MTLViewport viewport{0.0,
      0.0,
      static_cast<double>(request.width),
      static_cast<double>(request.height),
      0.0,
      1.0};
  const MTLScissorRect scissor{0, 0, request.width, request.height};
  const bool capture_opaque_scene =
      NeedsOpaqueSceneCapture(request) && EnsureOpaqueSceneTargets(frame, build);
  if (capture_opaque_scene) {
    MTLRenderPassDescriptor* capture = [MTLRenderPassDescriptor renderPassDescriptor];
    capture.colorAttachments[0].texture = frame.opaque_scene_color;
    capture.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    capture.colorAttachments[0].storeAction = MTLStoreActionStore;
    capture.depthAttachment.texture = frame.opaque_scene_depth;
    capture.depthAttachment.loadAction = MTLLoadActionClear;
    capture.depthAttachment.storeAction = MTLStoreActionStore;
    capture.depthAttachment.clearDepth = 1.0;
    id<MTLRenderCommandEncoder> opaque_encoder =
        [command renderCommandEncoderWithDescriptor:capture];
    if (!opaque_encoder) {
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "encode Metal opaque scene capture", "renderCommandEncoder returned nil");
    }
    [opaque_encoder setViewport:viewport];
    [opaque_encoder setScissorRect:scissor];
    EncodeForwardMeshes(opaque_encoder, frame, request, build, lighting, frame_policy,
        float_color, render::ForwardMeshPass::RefractionCapture);
    [opaque_encoder endEncoding];
    frame_policy.output_transform.w = 1.0F;
  }
  id<MTLRenderCommandEncoder> encoder =
      [command renderCommandEncoderWithDescriptor:pass];
  if (!encoder) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "encode Metal render pass", "renderCommandEncoder returned nil");
  }
  [encoder setViewport:viewport];
  [encoder setScissorRect:scissor];
  const auto& dome = request.forward_lighting.dome;
  if (dome && dome->camera_visible) {
    const auto texture = textures_.find(dome->rgbe_texture.value());
    if (texture == textures_.end()) {
      [encoder endEncoding];
      throw render::RendererError(render::RendererErrorCode::InvalidRequest,
          "encode Metal dome background", "dome texture is absent from the snapshot");
    }
    const auto constants = render::PackDomeDrawConstants(*dome);
    [encoder setRenderPipelineState:float_color ? float_dome_pipeline_ : dome_pipeline_];
    [encoder setFragmentBytes:&constants length:sizeof(constants) atIndex:0];
    [encoder setFragmentTexture:texture->second.texture atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
  }
  EncodeForwardMeshes(encoder, frame, request, build, lighting, frame_policy,
      float_color, render::ForwardMeshPass::DepthWriting);
  const auto display = render::PrepareMeshDisplay(*request.snapshot,
      request.width, request.height, request.mesh_display);
  if (!display.draws.empty()) {
    const auto vertices = [device_ newBufferWithBytes:display.vertices.data()
        length:display.vertices.size() * sizeof(render::MeshDisplayVertex)
        options:MTLResourceStorageModeShared];
    if (!vertices) {
      [encoder endEncoding];
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "upload Metal mesh display vertices", "newBufferWithBytes returned nil");
    }
    const bool points = request.mesh_display.mode == render::MeshDisplayMode::Points;
    const std::size_t index = points ? 1 : 0;
    [encoder setRenderPipelineState:float_color ? float_mesh_display_pipelines_[index]
                                              : mesh_display_pipelines_[index]];
    [encoder setCullMode:MTLCullModeNone];
    for (const auto& draw : display.draws) {
      [encoder setVertexBuffer:vertices
                        offset:draw.first * sizeof(render::MeshDisplayVertex) atIndex:0];
      [encoder setVertexBytes:&draw.constants length:sizeof(draw.constants) atIndex:1];
      [encoder setFragmentBytes:&draw.constants length:sizeof(draw.constants) atIndex:1];
      if (points) {
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6
                  instanceCount:draw.count];
      } else {
        [encoder drawPrimitives:MTLPrimitiveTypeLine vertexStart:0 vertexCount:draw.count];
      }
    }
  }
  const bool has_gaussians = frame.gaussian_execution || frame.gaussian_count != 0;
  const bool sample_raster = has_gaussians && frame.gaussian_timestamps != nil;
  const bool separate = has_gaussians && request.gpu_driven_gaussian.srgb_radiance &&
                        !request.snapshot->gaussians.empty();
  if (sample_raster || separate) {
    // Stage-boundary sampling requires a separate render pass on Apple GPUs.
    // Store the opaque Mesh attachments, then load them for Gaussian blend
    // and depth/ID tests. The extra pass is included in this timing.
    [encoder endEncoding];
    for (NSUInteger i = 0; i < 3; ++i)
      pass.colorAttachments[i].loadAction = MTLLoadActionLoad;
    pass.depthAttachment.loadAction = MTLLoadActionLoad;
    if (separate) {
      pass.colorAttachments[0].texture = frame.splats;
      pass.colorAttachments[0].loadAction = MTLLoadActionClear;
      pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
    }
    if (sample_raster) {
      pass.sampleBufferAttachments[0].sampleBuffer = frame.gaussian_timestamps;
      pass.sampleBufferAttachments[0].startOfVertexSampleIndex = kGaussianRasterBegin;
      pass.sampleBufferAttachments[0].endOfFragmentSampleIndex = kGaussianRasterEnd;
    }
    encoder = [command renderCommandEncoderWithDescriptor:pass];
    if (!encoder)
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "encode Metal Gaussian render pass", "renderCommandEncoder returned nil");
    [encoder setViewport:viewport];
    [encoder setScissorRect:scissor];
  }
  if (has_gaussians) {
    const auto begin = Clock::now();
    [encoder setRenderPipelineState:gaussian_pipeline_];
    [encoder setDepthStencilState:gaussian_depth_state_];
    [encoder setCullMode:MTLCullModeNone];
    auto instances = frame.gaussian_execution
                         ? frame.gaussian_execution->scratch->instances
                         : frame.gaussian_instances;
    [encoder setVertexBuffer:instances offset:0 atIndex:MERLIN_GAUSSIAN_INSTANCES_BINDING];
    const Vec2 inverse_extent{1.0F / request.width, 1.0F / request.height};
    [encoder setVertexBytes:&inverse_extent length:sizeof(inverse_extent) atIndex:MERLIN_GAUSSIAN_CONSTANTS_BINDING];
    [encoder setFragmentBytes:&inverse_extent length:sizeof(inverse_extent) atIndex:MERLIN_GAUSSIAN_CONSTANTS_BINDING];
    // Color blends back-to-front; integer IDs retain the nearest contributing
    // particle. Test against opaque mesh depth without replacing that depth.
    if (frame.gaussian_execution) {
      [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                indirectBuffer:frame.gaussian_execution->scratch->draw
          indirectBufferOffset:0];
    } else {
      [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                  vertexStart:0
                  vertexCount:6
                instanceCount:frame.gaussian_count];
    }
    ++build.telemetry.gaussian_draw_count;
    ++build.telemetry.draw_count;
    build.gaussian_raster_ns = DurationNs(begin, Clock::now());
  }
  [encoder endEncoding];
  if (frame.gaussian_execution && frame.gaussian_execution->tiled)
    gaussian_execution_->EncodeTileRaster(*frame.gaussian_execution, command,
        separate ? frame.splats : frame.gaussian_color, frame.depth, frame.prim_id, frame.instance_id,
        frame.gaussian_timestamps);
  if (separate) {
    id<MTLComputeCommandEncoder> composite = [command computeCommandEncoder];
    if (!composite)
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "composite Metal Gaussian layer", "compute encoder returned nil");
    [composite setComputePipelineState:gaussian_composite_pipeline_];
    [composite setTexture:frame.splats atIndex:0];
    [composite setTexture:frame.gaussian_color atIndex:1];
    [composite dispatchThreads:MTLSizeMake(request.width, request.height, 1)
        threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
    [composite endEncoding];
    pass.colorAttachments[0].texture = frame.gaussian_color;
  }
  const auto blended_draws = render::UsesForwardSurfaceMaterials(request.mesh_display.mode)
      ? render::PrepareForwardBlendedDraws(*request.snapshot)
      : std::vector<std::size_t>{};
  if (!blended_draws.empty()) {
    auto blended = [MTLRenderPassDescriptor renderPassDescriptor];
    blended.colorAttachments[0].texture = pass.colorAttachments[0].texture;
    blended.colorAttachments[0].loadAction = MTLLoadActionLoad;
    blended.colorAttachments[0].storeAction = MTLStoreActionStore;
    blended.depthAttachment.texture = frame.depth;
    blended.depthAttachment.loadAction = MTLLoadActionLoad;
    blended.depthAttachment.storeAction = MTLStoreActionStore;
    encoder = [command renderCommandEncoderWithDescriptor:blended];
    if (!encoder)
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "encode Metal blended Forward pass", "renderCommandEncoder returned nil");
    [encoder setViewport:viewport];
    [encoder setScissorRect:scissor];
    EncodeForwardMeshes(encoder, frame, request, build, lighting, frame_policy,
        float_color, render::ForwardMeshPass::Blended, blended_draws);
    [encoder endEncoding];
  }
  if (float_color) {
    auto descriptor = [MTLComputePassDescriptor computePassDescriptor];
    if (sample_raster) {
      descriptor.sampleBufferAttachments[0].sampleBuffer = frame.gaussian_timestamps;
      descriptor.sampleBufferAttachments[0].startOfEncoderSampleIndex = kGaussianColorConvertBegin;
      descriptor.sampleBufferAttachments[0].endOfEncoderSampleIndex = kGaussianColorConvertEnd;
    }
    id<MTLComputeCommandEncoder> convert = [command computeCommandEncoderWithDescriptor:descriptor];
    if (!convert)
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "encode Metal color conversion", "compute encoder returned nil");
    [convert setComputePipelineState:color_convert_pipeline_];
    [convert setTexture:frame.gaussian_color atIndex:0];
    [convert setTexture:frame.color atIndex:1];
    [convert dispatchThreads:MTLSizeMake(request.width, request.height, 1)
        threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
    [convert endEncoding];
  }
}

void Backend::Impl::EncodeForwardShadow(id<MTLCommandBuffer> command, FrameContext& frame,
    const extraction::FrameSnapshot& snapshot, const render::ForwardDirectionalShadow& shadow,
    FrameBuild& build) {
  constexpr auto extent = render::kForwardShadowMapSize;
  if (!frame.shadow_depth) {
    auto descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
        width:extent height:extent mipmapped:NO];
    descriptor.storageMode = MTLStorageModePrivate;
    descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    frame.shadow_depth = [device_ newTextureWithDescriptor:descriptor];
    if (!frame.shadow_depth) {
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "allocate Metal Forward shadow map", "newTextureWithDescriptor returned nil");
    }
    ++build.telemetry.allocation_count;
    build.telemetry.image_allocation_bytes += std::uint64_t{extent} * extent * sizeof(float);
  }
  auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
  pass.depthAttachment.texture = frame.shadow_depth;
  pass.depthAttachment.loadAction = MTLLoadActionClear;
  pass.depthAttachment.storeAction = MTLStoreActionStore;
  pass.depthAttachment.clearDepth = 1.0;
  id<MTLRenderCommandEncoder> encoder = [command renderCommandEncoderWithDescriptor:pass];
  if (!encoder) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "encode Metal Forward shadow pass", "renderCommandEncoder returned nil");
  }
  [encoder setRenderPipelineState:shadow_pipeline_];
  [encoder setDepthStencilState:depth_state_];
  [encoder setCullMode:MTLCullModeNone];
  for (const auto draw_index : shadow.casters) {
    const auto& draw = snapshot.draws[draw_index];
    const auto& geometry = geometries_.at(snapshot.geometries[draw.geometry_index].mesh);
    const auto matrix = render::MultiplyForwardMatrices(shadow.world_to_shadow,
        snapshot.instances[draw.instance_index].transform);
    [encoder setVertexBuffer:geometry.vertices offset:0 atIndex:0];
    [encoder setVertexBytes:&matrix length:sizeof(matrix) atIndex:1];
    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:geometry.index_count
        indexType:MTLIndexTypeUInt32 indexBuffer:geometry.indices indexBufferOffset:0];
  }
  [encoder endEncoding];
}

void Backend::Impl::EncodeForwardMeshes(id<MTLRenderCommandEncoder> encoder,
    const FrameContext& frame, const render::RenderRequest& request,
    FrameBuild& build, const render::ForwardLighting& lighting,
    const render::ForwardFramePolicy& frame_policy, bool float_color,
    render::ForwardMeshPass pass, std::span<const std::size_t> blended_draws) {
  const bool opaque_capture = pass == render::ForwardMeshPass::RefractionCapture;
  const bool blended = pass == render::ForwardMeshPass::Blended;
  const auto specular_environment = lighting.specular_texture.valid()
      ? textures_.at(lighting.specular_texture.value()).texture
      : disabled_specular_environment_;
  [encoder setFragmentTexture:specular_environment atIndex:8];
  [encoder setFragmentTexture:lighting.shadow ? frame.shadow_depth : disabled_opaque_scene_depth_
      atIndex:11];
  if (!opaque_capture) {
    const bool samples_scene = frame_policy.output_transform.w != 0.0F;
    [encoder setFragmentTexture:samples_scene ? frame.opaque_scene_color
                                             : disabled_specular_environment_ atIndex:9];
    [encoder setFragmentTexture:samples_scene ? frame.opaque_scene_depth
                                             : disabled_opaque_scene_depth_ atIndex:10];
  }
  [encoder setDepthStencilState:blended ? gaussian_depth_state_ : depth_state_];
  const bool offset_surfaces = render::OffsetMeshSurfaces(request.mesh_display.mode);
  if (offset_surfaces) {
    [encoder setDepthBias:1.0F slopeScale:1.0F clamp:0.0F];
  }
  bool argument_buffer_bound = false;

  const auto view_projection =
      render::MultiplyForwardMatrices(request.snapshot->projection, request.snapshot->view);
  const auto gpu_scene_draw_slots =
      build.has_gpu_scene_update
          ? build.gpu_scene_draw_slot_indices
          : (gpu_scene_buffers_.has_resident_update &&
                        gpu_scene_buffers_.source_id ==
                            request.snapshot->source_id &&
                        gpu_scene_buffers_.revision == request.snapshot->revision
                    ? gpu_scene_buffers_.draw_slot_indices
                    : nullptr);
  const auto draw_pipeline = opaque_capture ? opaque_scene_pipeline_
      : blended ? (float_color ? float_blended_pipeline_ : blended_pipeline_)
      : (float_color ? float_pipeline_ : pipeline_);
  const auto scene_pipeline = opaque_capture ? opaque_scene_gpu_scene_pipeline_
      : (float_color ? float_gpu_scene_pipeline_ : gpu_scene_pipeline_);
  const bool gpu_scene_ready =
      !blended && bindless_ && scene_pipeline != nil && gpu_scene_draw_slots &&
      gpu_scene_draw_slots->size() == request.snapshot->draws.size();
  if (gpu_scene_ready) {
    [encoder useResource:gpu_scene_buffers_.geometries
                   usage:MTLResourceUsageRead
                  stages:MTLRenderStageVertex | MTLRenderStageFragment];
    [encoder useResource:gpu_scene_buffers_.instances
                   usage:MTLResourceUsageRead
                  stages:MTLRenderStageVertex | MTLRenderStageFragment];
    [encoder useResource:gpu_scene_buffers_.materials
                   usage:MTLResourceUsageRead
                  stages:MTLRenderStageVertex | MTLRenderStageFragment];
    [encoder useResource:gpu_scene_buffers_.draws
                   usage:MTLResourceUsageRead
                  stages:MTLRenderStageVertex | MTLRenderStageFragment];
  }
  const auto display_mode = request.mesh_display.mode;
  const bool use_surface_materials = render::UsesForwardSurfaceMaterials(display_mode);
  const auto surface_draw_count = blended ? blended_draws.size()
      : (render::DrawMeshSurfaces(display_mode) ? request.snapshot->draws.size() : 0);
  const auto draw_geometry = [&](const Geometry& geometry) {
    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                        indexCount:geometry.index_count
                         indexType:MTLIndexTypeUInt32
                       indexBuffer:geometry.indices
                 indexBufferOffset:0];
    if (!opaque_capture) {
      ++build.telemetry.draw_count;
      build.telemetry.triangle_count += geometry.index_count / 3U;
      ++build.telemetry.visible_primitive_count;
    }
  };
  for (std::size_t i = 0; i < surface_draw_count; ++i) {
    const auto draw_index = blended ? blended_draws[i] : i;
    const auto& draw = request.snapshot->draws[draw_index];
    if (!ValidDrawIndices(*request.snapshot, draw)) {
      [encoder endEncoding];
      throw render::RendererError(render::RendererErrorCode::InvalidRequest,
          "encode Metal draw",
          "draw record index is invalid");
    }
    const auto& geometry_record =
        request.snapshot->geometries[draw.geometry_index];
    const auto geometry = geometries_.find(geometry_record.mesh);
    if (geometry == geometries_.end()) {
      continue;
    }
    const auto& instance = request.snapshot->instances[draw.instance_index];
    if (!instance.visible) {
      continue;
    }
    const auto& material = request.snapshot->materials[draw.material_index];
    if (!blended && use_surface_materials && material.alpha_mode == AlphaMode::Blended) {
      continue;
    }
    if (opaque_capture &&
        render::IsForwardTransmissiveMaterial(material, geometry_record.has_texcoords)) {
      continue;
    }
    // Metal evaluates winding with NDC +Y up, opposite to the logical
    // framebuffer convention, so the native winding is reversed. A mirrored
    // instance reverses it again to keep its outward faces in front.
    [encoder setFrontFacingWinding:render::ForwardDrawFrontFace(
                                       request.snapshot->front_face,
                                       instance.mirrored) ==
                                           FrontFaceWinding::Clockwise
                                       ? MTLWindingCounterClockwise
                                       : MTLWindingClockwise];
    [encoder setCullMode:material.double_sided || geometry_record.double_sided
                             ? MTLCullModeNone
                             : MTLCullModeBack];

    DrawConstants constants;
    constants.model_view_projection =
        render::MultiplyForwardMatrices(view_projection, instance.transform);
    const auto normal = render::ForwardNormalMatrix(instance.transform);
    constants.normal_matrix_column0 = normal[0];
    constants.normal_matrix_column1 = normal[1];
    constants.normal_matrix_column2 = normal[2];
    constants.feature_mask = static_cast<std::uint32_t>(material.features);
    if (geometry_record.has_colors) {
      constants.feature_mask |= render::kForwardGeometryColorFlag;
    }
    if (material.alpha_mode == AlphaMode::Masked) {
      constants.feature_mask |= kMaskedAlphaFlag;
    }
    const auto ids = render::ResolveMeshAovIds(
        request.mesh_aov_ids, geometry_record.mesh, instance.instance);
    constants.prim_id = ids.prim_id;
    constants.instance_id = ids.instance_id;

    if (use_surface_materials && material.module) {
      const auto generated_pipeline = BindGeneratedMaterial(encoder, material,
          geometry_record, pass, float_color, build);
      if (generated_pipeline != nil) {
        const auto material_constants = MakeMaterial(material, lighting, frame_policy);
        [encoder setVertexBuffer:geometry->second.vertices offset:0 atIndex:0];
        [encoder setVertexBytes:&constants length:sizeof(constants) atIndex:1];
        [encoder setFragmentBytes:&constants length:sizeof(constants) atIndex:1];
        [encoder setFragmentBytes:&material_constants length:sizeof(material_constants) atIndex:2];
        draw_geometry(geometry->second);
        continue;
      }
    }

    // Resolves one material texture binding to its native objects and its
    // argument-table slots. A binding whose resources are not resident drops
    // `feature` and records the basic-material fallback.
    struct ResolvedTexture {
      id<MTLTexture> texture = nil;
      id<MTLSamplerState> sampler = nil;
      std::uint32_t texture_index{};
      std::uint32_t sampler_index{};
    };
    const auto resolve_texture =
        [&](const std::optional<extraction::TextureBindingRecord>& binding,
            MaterialFeature feature) {
          ResolvedTexture resolved;
          if (!binding) {
            return resolved;
          }
          if (binding->texture_index >= request.snapshot->textures.size() ||
              binding->sampler_index >= request.snapshot->samplers.size()) {
            [encoder endEncoding];
            throw render::RendererError(
                render::RendererErrorCode::InvalidRequest,
                "encode Metal material",
                "material texture binding index is invalid");
          }
          const auto texture_handle =
              request.snapshot->textures[binding->texture_index].texture;
          const auto sampler_handle =
              request.snapshot->samplers[binding->sampler_index].sampler;
          const auto texture_found = textures_.find(texture_handle);
          const auto sampler_found = samplers_.find(sampler_handle);
          if (texture_found == textures_.end() ||
              sampler_found == samplers_.end()) {
            constants.feature_mask &= ~static_cast<std::uint32_t>(feature);
            if (!opaque_capture)
              build.telemetry.material_fallbacks.Record(MaterialFallback::BasicMaterial);
            return resolved;
          }
          resolved.texture = texture_found->second.texture;
          resolved.sampler = sampler_found->second.sampler;
          const auto texture_slot = texture_slots_.Find(texture_handle);
          const auto sampler_slot = sampler_slots_.Find(sampler_handle);
          if (texture_slot && sampler_slot) {
            resolved.texture_index = texture_slot->index;
            resolved.sampler_index = sampler_slot->index;
          }
          return resolved;
        };
    const auto base_color = resolve_texture(
        material.base_color_texture, MaterialFeature::BaseColorTexture);
    constants.texture_index = base_color.texture_index;
    constants.sampler_index = base_color.sampler_index;
    // Normal mapping needs texture coordinates; without them it is disabled
    // for the draw and reported through render::ForwardNormalMapDisabled.
    if (!geometry_record.has_texcoords) {
      constants.feature_mask &=
          ~static_cast<std::uint32_t>(MaterialFeature::NormalTexture |
                                      MaterialFeature::MetallicTexture |
                                      MaterialFeature::RoughnessTexture |
                                      MaterialFeature::EmissiveTexture |
                                      MaterialFeature::OpacityTexture);
    }
    const auto normal_map = resolve_texture(
        material.normal_texture, MaterialFeature::NormalTexture);
    const auto metallic_map = resolve_texture(
        material.metallic_texture, MaterialFeature::MetallicTexture);
    const auto roughness_map = resolve_texture(
        material.roughness_texture, MaterialFeature::RoughnessTexture);
    const auto emissive_map = resolve_texture(
        material.emissive_texture, MaterialFeature::EmissiveTexture);
    const auto opacity_map = resolve_texture(
        material.opacity_texture, MaterialFeature::OpacityTexture);

    const bool use_gpu_scene = gpu_scene_ready && !material.module;
    auto material_constants = MakeMaterial(material, lighting, frame_policy);
    material_constants.normal_map_resource = {
        normal_map.texture_index, normal_map.sampler_index, 0U, 0U};
    material_constants.scalar_texture_resources = {metallic_map.texture_index,
        metallic_map.sampler_index, roughness_map.texture_index,
        roughness_map.sampler_index};
    material_constants.emissive_opacity_texture_resources = {
        emissive_map.texture_index, emissive_map.sampler_index,
        opacity_map.texture_index, opacity_map.sampler_index};
    [encoder setRenderPipelineState:use_gpu_scene ? scene_pipeline : draw_pipeline];
    if (bindless_ && !argument_buffer_bound) {
      [encoder setFragmentBuffer:frame.argument_buffer offset:0 atIndex:3];
      for (const auto& [handle, texture] : textures_) {
        (void)handle;
        [encoder useResource:texture.texture
                       usage:MTLResourceUsageRead
                      stages:MTLRenderStageFragment];
      }
      argument_buffer_bound = true;
    }
    [encoder setVertexBuffer:geometry->second.vertices offset:0 atIndex:0];
    [encoder setFragmentBytes:&material_constants
                       length:sizeof(material_constants)
                      atIndex:2];
    if (use_gpu_scene) {
      GpuSceneDrawConstants gpu_scene_constants;
      gpu_scene_constants.view_projection = view_projection;
      gpu_scene_constants.draw_slot = (*gpu_scene_draw_slots)[draw_index];
      [encoder setVertexBytes:&gpu_scene_constants
                       length:sizeof(gpu_scene_constants)
                      atIndex:1];
      [encoder setFragmentBytes:&gpu_scene_constants
                         length:sizeof(gpu_scene_constants)
                        atIndex:1];
      [encoder setVertexBuffer:gpu_scene_buffers_.geometries
                        offset:0
                       atIndex:4];
      [encoder setVertexBuffer:gpu_scene_buffers_.instances
                        offset:0
                       atIndex:5];
      [encoder setVertexBuffer:gpu_scene_buffers_.materials
                        offset:0
                       atIndex:6];
      [encoder setVertexBuffer:gpu_scene_buffers_.draws offset:0 atIndex:7];
      [encoder setFragmentBuffer:gpu_scene_buffers_.geometries
                          offset:0
                         atIndex:4];
      [encoder setFragmentBuffer:gpu_scene_buffers_.instances
                          offset:0
                         atIndex:5];
      [encoder setFragmentBuffer:gpu_scene_buffers_.materials
                          offset:0
                         atIndex:6];
      [encoder setFragmentBuffer:gpu_scene_buffers_.draws
                          offset:0
                         atIndex:7];
      if (!opaque_capture)
        ++build.telemetry.gpu_scene_draw_count;
    } else {
      [encoder setVertexBytes:&constants length:sizeof(constants) atIndex:1];
      [encoder setFragmentBytes:&constants length:sizeof(constants) atIndex:1];
    }
    if (!bindless_) {
      [encoder setFragmentTexture:base_color.texture atIndex:0];
      [encoder setFragmentSamplerState:base_color.sampler atIndex:0];
      [encoder setFragmentTexture:normal_map.texture atIndex:1];
      [encoder setFragmentSamplerState:normal_map.sampler atIndex:1];
      [encoder setFragmentTexture:metallic_map.texture atIndex:2];
      [encoder setFragmentSamplerState:metallic_map.sampler atIndex:2];
      [encoder setFragmentTexture:roughness_map.texture atIndex:3];
      [encoder setFragmentSamplerState:roughness_map.sampler atIndex:3];
      [encoder setFragmentTexture:emissive_map.texture atIndex:4];
      [encoder setFragmentSamplerState:emissive_map.sampler atIndex:4];
      [encoder setFragmentTexture:opacity_map.texture atIndex:5];
      [encoder setFragmentSamplerState:opacity_map.sampler atIndex:5];
    }
    draw_geometry(geometry->second);
  }
  if (offset_surfaces) {
    [encoder setDepthBias:0.0F slopeScale:0.0F clamp:0.0F];
  }
}

} // namespace merlin::metal
