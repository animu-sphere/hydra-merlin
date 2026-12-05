#include "forward-metal-common.slang"
[[vk::binding(1, 0)]] ConstantBuffer<DrawConstants> draw_constants : register(b1);

#include MERLIN_MATERIAL_MODULE
#include "forward-surface.slang"

[shader("fragment")]
ForwardFragmentOutput merlin_fragment_materialx(
    ForwardVertexOutput input, bool front_facing : SV_IsFrontFace)
{
    return MakeForwardFragmentOutput(ShadeGeneratedForwardSurface(
        input, front_facing, material_constants, draw_constants,
        specular_environment, false, material_constants.output_transform.w != 0.0f),
        draw_constants);
}

[shader("fragment")]
float4 merlin_fragment_opaque_materialx(
    ForwardVertexOutput input, bool front_facing : SV_IsFrontFace) : SV_Target0
{
    return ShadeGeneratedForwardSurface(input, front_facing, material_constants,
        draw_constants, specular_environment, true, false);
}
