#ifndef MERLIN_MATERIAL_MODULE
#define MERLIN_MATERIAL_MODULE "materialx-standard-surface.slang"
#endif
#define MERLIN_FORWARD_SCENE_SET 1
#include "forward-common.slang"
#include MERLIN_MATERIAL_MODULE
#include "forward-surface.slang"

// Renderer-owned bindings follow conventional Forward. The generated
// module's parameters and textures occupy the remaining set 0 bindings.
[[vk::binding(31, 0)]]
ConstantBuffer<MaterialConstants> material_constants;
[[vk::binding(0, 1)]] Texture2D<float4> specular_environment;

[shader("fragment")]
ForwardFragmentOutput merlin_materialx_standard_surface_forward_fragment(
    ForwardVertexOutput input, bool front_facing : SV_IsFrontFace)
{
    return MakeForwardFragmentOutput(
        ShadeGeneratedForwardSurface(input, front_facing, material_constants,
            draw_constants, specular_environment));
}
