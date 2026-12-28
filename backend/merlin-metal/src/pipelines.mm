#include "backend_impl.hpp"
#include "forward_metallib.hpp"
#include "gaussian_metallib.hpp"

namespace merlin::metal {

void Backend::Impl::CreateLibraryAndPipeline() {
  NSError* error = nil;
  dispatch_data_t forward_data = dispatch_data_create(kForwardMetalLibrary,
      sizeof(kForwardMetalLibrary), nullptr, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
  library_ = [device_ newLibraryWithData:forward_data error:&error];
  if (library_ == nil) {
    throw render::RendererError(
        render::RendererErrorCode::BackendFailure, "load Metal Forward library",
        error == nil ? "newLibraryWithData returned nil" : String(error.localizedDescription),
        static_cast<std::int32_t>(error.code));
  }
  id<MTLFunction> vertex = [library_ newFunctionWithName:@"merlin_vertex"];
  NSString* fragment_name = bindless_ ? @"merlin_fragment_argument_buffer"
                                      : @"merlin_fragment_conventional";
  id<MTLFunction> fragment = [library_ newFunctionWithName:fragment_name];
  if (vertex == nil || fragment == nil) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "load Metal shader entry point",
        "compiled entry point is missing");
  }

  MTLVertexDescriptor* vertices = [MTLVertexDescriptor vertexDescriptor];
  vertices.attributes[0].format = MTLVertexFormatFloat3;
  vertices.attributes[0].offset = offsetof(extraction::DrawVertex, position);
  vertices.attributes[0].bufferIndex = 0;
  vertices.attributes[1].format = MTLVertexFormatFloat3;
  vertices.attributes[1].offset = offsetof(extraction::DrawVertex, normal);
  vertices.attributes[1].bufferIndex = 0;
  vertices.attributes[2].format = MTLVertexFormatFloat4;
  vertices.attributes[2].offset = offsetof(extraction::DrawVertex, color);
  vertices.attributes[2].bufferIndex = 0;
  vertices.attributes[3].format = MTLVertexFormatFloat2;
  vertices.attributes[3].offset = offsetof(extraction::DrawVertex, texcoord);
  vertices.attributes[3].bufferIndex = 0;
  vertices.attributes[4].format = MTLVertexFormatFloat4;
  vertices.attributes[4].offset = offsetof(extraction::DrawVertex, tangent);
  vertices.attributes[4].bufferIndex = 0;
  vertices.layouts[0].stride = sizeof(extraction::DrawVertex);
  vertices.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;

  MTLVertexDescriptor* shadow_vertices = [MTLVertexDescriptor vertexDescriptor];
  shadow_vertices.attributes[0].format = MTLVertexFormatFloat3;
  shadow_vertices.attributes[0].offset = offsetof(extraction::DrawVertex, position);
  shadow_vertices.attributes[0].bufferIndex = 0;
  shadow_vertices.layouts[0].stride = sizeof(extraction::DrawVertex);
  shadow_vertices.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
  MTLRenderPipelineDescriptor* shadow = [MTLRenderPipelineDescriptor new];
  shadow.label = @"hdMerlin Forward shadow";
  shadow.vertexFunction = [library_ newFunctionWithName:@"merlin_shadow_vertex"];
  shadow.vertexDescriptor = shadow_vertices;
  shadow.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
  shadow_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:shadow error:&error];
  if (!shadow_pipeline_) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal Forward shadow pipeline", String(error.localizedDescription));
  }

  MTLRenderPipelineDescriptor* descriptor = [MTLRenderPipelineDescriptor new];
  descriptor.label = @"hdMerlin Forward";
  descriptor.vertexFunction = vertex;
  descriptor.fragmentFunction = fragment;
  descriptor.vertexDescriptor = vertices;
  descriptor.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
  descriptor.colorAttachments[1].pixelFormat = MTLPixelFormatR32Uint;
  descriptor.colorAttachments[2].pixelFormat = MTLPixelFormatR32Uint;
  descriptor.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
  pipeline_ = [device_ newRenderPipelineStateWithDescriptor:descriptor
                                                      error:&error];
  if (pipeline_ == nil) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal render pipeline",
        error == nil
            ? "newRenderPipelineState returned nil"
            : String(error.localizedDescription),
        static_cast<std::int32_t>(error.code));
  }
  descriptor.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float;
  float_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:descriptor error:&error];
  if (!float_pipeline_)
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal float Forward pipeline", String(error.localizedDescription));
  MTLRenderPipelineDescriptor* opaque = [descriptor copy];
  opaque.label = @"hdMerlin opaque Forward capture";
  opaque.colorAttachments[1].pixelFormat = MTLPixelFormatInvalid;
  opaque.colorAttachments[2].pixelFormat = MTLPixelFormatInvalid;
  NSString* opaque_name = bindless_ ? @"merlin_fragment_opaque_argument_buffer"
                                    : @"merlin_fragment_opaque_conventional";
  opaque.fragmentFunction = [library_ newFunctionWithName:opaque_name];
  if (!generated_material_artifacts_.empty()) {
    generated_forward_descriptor_ = [descriptor copy];
    generated_forward_descriptor_.fragmentFunction = nil;
    generated_capture_descriptor_ = [opaque copy];
    generated_capture_descriptor_.fragmentFunction = nil;
  }
  opaque_scene_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:opaque error:&error];
  if (!opaque_scene_pipeline_)
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal opaque Forward capture pipeline", String(error.localizedDescription));
  MTLRenderPipelineDescriptor* blended = [opaque copy];
  blended.label = @"hdMerlin blended Forward";
  NSString* blended_name = bindless_ ? @"merlin_fragment_blended_argument_buffer"
                                     : @"merlin_fragment_blended_conventional";
  blended.fragmentFunction = [library_ newFunctionWithName:blended_name];
  blended.colorAttachments[0].blendingEnabled = YES;
  blended.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
  blended.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
  blended.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
  blended.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
  float_blended_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:blended error:&error];
  if (!float_blended_pipeline_)
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal float blended Forward pipeline", String(error.localizedDescription));
  blended.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
  blended_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:blended error:&error];
  if (!blended_pipeline_)
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal blended Forward pipeline", String(error.localizedDescription));
  MTLRenderPipelineDescriptor* dome = [MTLRenderPipelineDescriptor new];
  dome.label = @"hdMerlin dome background";
  dome.vertexFunction = [library_ newFunctionWithName:@"merlin_dome_vertex"];
  dome.fragmentFunction = [library_ newFunctionWithName:@"merlin_dome_fragment"];
  dome.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
  dome.colorAttachments[1].pixelFormat = MTLPixelFormatR32Uint;
  dome.colorAttachments[2].pixelFormat = MTLPixelFormatR32Uint;
  dome.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
  dome_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:dome error:&error];
  dome.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float;
  float_dome_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:dome error:&error];
  if (!dome_pipeline_ || !float_dome_pipeline_) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal dome pipeline", String(error.localizedDescription));
  }
  MTLVertexDescriptor* display_vertices = [MTLVertexDescriptor vertexDescriptor];
  display_vertices.attributes[0].format = MTLVertexFormatFloat3;
  display_vertices.attributes[0].offset = offsetof(render::MeshDisplayVertex, position);
  display_vertices.attributes[1].format = MTLVertexFormatFloat4;
  display_vertices.attributes[1].offset = offsetof(render::MeshDisplayVertex, color);
  display_vertices.layouts[0].stride = sizeof(render::MeshDisplayVertex);
  MTLRenderPipelineDescriptor* mesh_display = [dome copy];
  mesh_display.label = @"hdMerlin mesh display";
  mesh_display.vertexFunction = [library_ newFunctionWithName:@"merlin_mesh_display_vertex"];
  mesh_display.fragmentFunction = [library_ newFunctionWithName:@"merlin_mesh_display_fragment"];
  for (std::size_t i = 0; i < mesh_display_pipelines_.size(); ++i) {
    const bool points = i == 1;
    display_vertices.layouts[0].stepFunction = points
        ? MTLVertexStepFunctionPerInstance : MTLVertexStepFunctionPerVertex;
    mesh_display.vertexDescriptor = display_vertices;
    mesh_display.inputPrimitiveTopology = points
        ? MTLPrimitiveTopologyClassTriangle : MTLPrimitiveTopologyClassLine;
    mesh_display.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
    mesh_display_pipelines_[i] = [device_ newRenderPipelineStateWithDescriptor:mesh_display error:&error];
    mesh_display.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float;
    float_mesh_display_pipelines_[i] = [device_ newRenderPipelineStateWithDescriptor:mesh_display error:&error];
    if (!mesh_display_pipelines_[i] || !float_mesh_display_pipelines_[i]) {
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "create Metal mesh display pipeline", String(error.localizedDescription));
    }
  }
  descriptor.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
  if (bindless_) {
    id<MTLFunction> gpu_scene_vertex =
        [library_ newFunctionWithName:@"merlin_vertex_gpu_scene"];
    id<MTLFunction> gpu_scene_fragment =
        [library_ newFunctionWithName:@"merlin_fragment_gpu_scene"];
    if (gpu_scene_vertex == nil || gpu_scene_fragment == nil) {
      throw render::RendererError(
          render::RendererErrorCode::BackendFailure,
          "load Metal GPU Scene entry point",
          "compiled GPU Scene entry point is missing");
    }
    descriptor.label = @"hdMerlin GPU Scene Forward";
    descriptor.vertexFunction = gpu_scene_vertex;
    descriptor.fragmentFunction = gpu_scene_fragment;
    gpu_scene_pipeline_ =
        [device_ newRenderPipelineStateWithDescriptor:descriptor
                                                error:&error];
    if (gpu_scene_pipeline_ == nil) {
      throw render::RendererError(
          render::RendererErrorCode::BackendFailure,
          "create Metal GPU Scene pipeline",
          error == nil ? "newRenderPipelineState returned nil"
                       : String(error.localizedDescription),
          static_cast<std::int32_t>(error.code));
    }
  }
  if (bindless_) {
    descriptor.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float;
    float_gpu_scene_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if (!float_gpu_scene_pipeline_)
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "create Metal float GPU Scene pipeline", String(error.localizedDescription));
    opaque.label = @"hdMerlin opaque GPU Scene capture";
    opaque.vertexFunction = descriptor.vertexFunction;
    opaque.fragmentFunction = [library_ newFunctionWithName:@"merlin_fragment_opaque_gpu_scene"];
    opaque_scene_gpu_scene_pipeline_ =
        [device_ newRenderPipelineStateWithDescriptor:opaque error:&error];
    if (!opaque_scene_gpu_scene_pipeline_)
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "create Metal opaque GPU Scene capture pipeline", String(error.localizedDescription));
    argument_encoder_ = [fragment newArgumentEncoderWithBufferIndex:3];
    if (argument_encoder_ == nil) {
      throw render::RendererError(render::RendererErrorCode::BackendFailure,
          "create Metal argument encoder",
          "fragment argument encoder is unavailable");
    }
  }
  // The Gaussian library is compiled at build time and embedded so installed
  // static-library consumers do not depend on the build tree or working directory.
  dispatch_data_t gaussian_data = dispatch_data_create(kGaussianMetalLibrary,
      sizeof(kGaussianMetalLibrary), nullptr, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
  gaussian_library_ = [device_ newLibraryWithData:gaussian_data error:&error];
  if (gaussian_library_ == nil) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "load Metal Gaussian library",
        error == nil ? "newLibraryWithData returned nil" : String(error.localizedDescription),
        static_cast<std::int32_t>(error.code));
  }
  MTLRenderPipelineDescriptor* gaussian = [MTLRenderPipelineDescriptor new];
  gaussian.label = @"hdMerlin Gaussian";
  gaussian.vertexFunction = [gaussian_library_ newFunctionWithName:@"gaussian_metal_vertex"];
  gaussian.fragmentFunction = [gaussian_library_ newFunctionWithName:@"gaussian_metal_fragment"];
  gaussian.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float;
  gaussian.colorAttachments[0].blendingEnabled = YES;
  gaussian.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
  gaussian.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
  gaussian.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
  gaussian.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
  gaussian.colorAttachments[1].pixelFormat = MTLPixelFormatR32Uint;
  gaussian.colorAttachments[2].pixelFormat = MTLPixelFormatR32Uint;
  gaussian.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
  gaussian_pipeline_ = [device_ newRenderPipelineStateWithDescriptor:gaussian error:&error];
  if (gaussian_pipeline_ == nil) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal Gaussian pipeline",
        error == nil ? "newRenderPipelineState returned nil" : String(error.localizedDescription),
        static_cast<std::int32_t>(error.code));
  }
  gaussian_composite_pipeline_ = [device_ newComputePipelineStateWithFunction:
          [gaussian_library_ newFunctionWithName:@"gaussian_composite"] error:&error];
  if (!gaussian_composite_pipeline_)
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal Gaussian composite pipeline", String(error.localizedDescription));
  color_convert_pipeline_ = [device_ newComputePipelineStateWithFunction:
          [library_ newFunctionWithName:@"merlin_convert_color"]
                                                                   error:&error];
  if (!color_convert_pipeline_)
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal color conversion pipeline", String(error.localizedDescription));
  if (options_.presentation) {
    id<MTLFunction> presentation_vertex =
        [library_ newFunctionWithName:@"merlin_presentation_vertex"];
    id<MTLFunction> presentation_fragment =
        [library_ newFunctionWithName:@"merlin_presentation_fragment"];
    MTLRenderPipelineDescriptor* presentation =
        [MTLRenderPipelineDescriptor new];
    presentation.label = @"hdMerlin native presentation";
    presentation.vertexFunction = presentation_vertex;
    presentation.fragmentFunction = presentation_fragment;
    presentation.colorAttachments[0].pixelFormat =
        MTLPixelFormatBGRA8Unorm_sRGB;
    presentation_pipeline_ =
        [device_ newRenderPipelineStateWithDescriptor:presentation
                                                error:&error];
    if (presentation_pipeline_ == nil) {
      throw render::RendererError(
          render::RendererErrorCode::BackendFailure,
          "create Metal presentation pipeline",
          error == nil ? "newRenderPipelineState returned nil"
                       : String(error.localizedDescription),
          static_cast<std::int32_t>(error.code));
    }
  }
}

void Backend::Impl::CreateDepthState() {
  MTLDepthStencilDescriptor* descriptor = [MTLDepthStencilDescriptor new];
  descriptor.depthCompareFunction = MTLCompareFunctionLessEqual;
  descriptor.depthWriteEnabled = YES;
  depth_state_ = [device_ newDepthStencilStateWithDescriptor:descriptor];
  if (depth_state_ == nil) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal depth state",
        "newDepthStencilState returned nil");
  }
  descriptor.depthWriteEnabled = NO;
  gaussian_depth_state_ = [device_ newDepthStencilStateWithDescriptor:descriptor];
  if (gaussian_depth_state_ == nil) {
    throw render::RendererError(render::RendererErrorCode::BackendFailure,
        "create Metal Gaussian depth state", "newDepthStencilState returned nil");
  }
}

namespace {
id<MTLComputePipelineState> GaussianComputePipeline(id<MTLDevice> device, id<MTLLibrary> library,
    NSString* name, NSUInteger threads = 256) {
  auto function = [library newFunctionWithName:name];
  if (!function)
    throw render::RendererError(render::RendererErrorCode::BackendFailure, "encode Metal Gaussian execution", "Missing Gaussian compute entry point");
  NSError* error = nil;
  auto pipeline = [device newComputePipelineStateWithFunction:function error:&error];
  if (!pipeline)
    throw render::RendererError(render::RendererErrorCode::BackendFailure, "encode Metal Gaussian execution", "Metal compute pipeline creation failed");
  if (pipeline.maxTotalThreadsPerThreadgroup < threads)
    throw render::RendererError(render::RendererErrorCode::Unsupported, "encode Metal Gaussian execution", "Metal device cannot run the portable radix workgroup");
  return pipeline;
}
} // namespace

void GaussianExecution::CreatePipelines(id<MTLLibrary> library) {
  prepare_ = GaussianComputePipeline(device_, library, @"gaussian_prepare_compact", 64);
  keys_ = GaussianComputePipeline(device_, library, @"gaussian_sort_keys");
  histogram_ = GaussianComputePipeline(device_, library, @"gaussian_sort_histogram");
  scan_ = GaussianComputePipeline(device_, library, @"gaussian_sort_scan_blocks");
  add_ = GaussianComputePipeline(device_, library, @"gaussian_sort_scan_add");
  scatter_ = GaussianComputePipeline(device_, library, @"gaussian_sort_scatter");
  verify_ = GaussianComputePipeline(device_, library, @"gaussian_sort_verify");
  gather_ = GaussianComputePipeline(device_, library, @"gaussian_metal_gather");
  try {
    tile_count_ = GaussianComputePipeline(device_, library, @"gaussian_tile_count");
    tile_emit_ = GaussianComputePipeline(device_, library, @"gaussian_tile_emit");
    tile_ranges_ = GaussianComputePipeline(device_, library, @"gaussian_tile_ranges");
    tile_verify_ = GaussianComputePipeline(device_, library, @"gaussian_tile_verify");
    tile_select_ = GaussianComputePipeline(device_, library, @"gaussian_tile_raster_select", 1);
    tile_raster_ = GaussianComputePipeline(device_, library, @"gaussian_tile_raster");
  } catch (const render::RendererError& error) {
    if (error.code() != render::RendererErrorCode::Unsupported &&
        error.code() != render::RendererErrorCode::BackendFailure)
      throw;
    tile_raster_ = nil;
  }
  try {
    tile_compact_children_ = GaussianComputePipeline(device_, library, @"gaussian_tile_compact_children", 128);
    if (tile_compact_children_.threadExecutionWidth == 32)
      tile_hierarchical_raster_ = GaussianComputePipeline(device_, library, @"gaussian_tile_raster_hierarchical");
  } catch (const render::RendererError& error) {
    if (error.code() != render::RendererErrorCode::Unsupported &&
        error.code() != render::RendererErrorCode::BackendFailure)
      throw;
    tile_hierarchical_raster_ = nil;
  }
}

} // namespace merlin::metal
