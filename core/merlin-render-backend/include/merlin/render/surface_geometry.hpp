#pragma once

#include <merlin/extraction/frame_snapshot.hpp>
#include <merlin/render/backend.hpp>

namespace merlin::render {

// Direction of NDC +Y in a backend's framebuffer coordinates (origin top-left,
// +Y down). Vulkan maps NDC +Y down; Metal maps it up. Fragment derivatives
// are taken in framebuffer coordinates, so this fixes the sign that relates
// them to the camera's front-face winding.
enum class NdcYDirection { Down,
  Up };

// Effective rasterizer winding for one draw or instance: the camera's front
// face, reversed for a mirrored transform (InstanceRecord::mirrored) so that
// its front faces match the unmirrored source. Backends map this logical
// winding to native state.
[[nodiscard]] FrontFaceWinding ForwardDrawFrontFace(
    FrontFaceWinding camera, bool mirrored) noexcept;

// A material normal map applies only to geometry with texture coordinate set
// 0. Otherwise normal mapping is disabled for the draw (Ns_base shades it) and
// the draw is reported; backends drop MaterialFeature::NormalTexture for it.
[[nodiscard]] bool ForwardNormalMapDisabled(
    const extraction::GeometryRecord& geometry,
    const extraction::MaterialRecord& material) noexcept;

// Number of draws in the snapshot whose normal map is disabled.
[[nodiscard]] std::size_t CountForwardNormalMapDisabledDraws(
    const extraction::FrameSnapshot& snapshot) noexcept;

// True for the debug views executed by the shared Forward surface context.
[[nodiscard]] bool IsForwardSurfaceDebugView(DebugView view) noexcept;

// Per-frame surface policy shared by every Forward entry:
//   x: +/-1 orientation of the derivative geometric normal; with the camera
//      winding and NDC direction it orients Ng toward the visible side,
//   y: debug view (0 none, 1 Ng, 2 Ns_base, 3 Ns, 4 front-facing, 5 tangent,
//      6 bitangent),
//   z: use flat surface normals, w: 1 display color, 2 hidden wire fill.
// A debug view outside the surface context is rejected with InvalidRequest.
[[nodiscard]] Vec4 PackForwardSurfacePolicy(FrontFaceWinding camera,
    NdcYDirection ndc_y, DebugView view);
[[nodiscard]] Vec4 PackForwardSurfacePolicy(FrontFaceWinding camera,
    NdcYDirection ndc_y, DebugView view, MeshDisplayMode mode);

[[nodiscard]] inline bool DrawMeshSurfaces(MeshDisplayMode mode) noexcept {
  return mode != MeshDisplayMode::Wireframe && mode != MeshDisplayMode::Points;
}

[[nodiscard]] inline bool UsesForwardSurfaceMaterials(MeshDisplayMode mode) noexcept {
  return DrawMeshSurfaces(mode) && mode != MeshDisplayMode::Geometry &&
      mode != MeshDisplayMode::HiddenSurfaceWireframe;
}

[[nodiscard]] inline bool UsesForwardSurfaceLighting(
    MeshDisplayMode mode, DebugView debug_view) noexcept {
  return UsesForwardSurfaceMaterials(mode) && debug_view == DebugView::None;
}

[[nodiscard]] inline bool OffsetMeshSurfaces(MeshDisplayMode mode) noexcept {
  return mode == MeshDisplayMode::WireframeOnSurface ||
         mode == MeshDisplayMode::HiddenSurfaceWireframe;
}

// Matches the Forward shader's draw-constant feature bit.
inline constexpr std::uint32_t kForwardGeometryColorFlag = 0x20000000U;

struct MeshDisplayConstants {
  Mat4 model_view_projection;
  Vec4 wire_color;
  Vec2 point_extent;
  std::uint32_t prim_id{};
  std::uint32_t instance_id{};
};
static_assert(sizeof(MeshDisplayConstants) == 96);
static_assert(offsetof(MeshDisplayConstants, instance_id) == 92);

struct MeshDisplayBatch {
  struct Draw {
    std::size_t first{};
    std::uint32_t count{};
    MeshDisplayConstants constants;
  };
  std::vector<MeshDisplayVertex> vertices;
  std::vector<Draw> draws;
};

[[nodiscard]] MeshDisplayBatch PrepareMeshDisplay(
    const extraction::FrameSnapshot& snapshot,
    std::uint32_t width, std::uint32_t height, const MeshDisplaySettings& display);

} // namespace merlin::render
