#ifndef MERLIN_MATERIAL_MODULE
#define MERLIN_MATERIAL_MODULE "materialx-standard-surface.slang"
#endif
#include MERLIN_MATERIAL_MODULE
#define MERLIN_FORWARD_SCENE_SET 1
#include "forward-common.slang"

// Renderer-owned bindings follow conventional Forward. The generated
// module's parameters and textures occupy the remaining set 0 bindings.
[[vk::binding(31, 0)]]
ConstantBuffer<MaterialConstants> material_constants;
[[vk::binding(0, 1)]] Texture2D<float4> specular_environment;

[shader("fragment")]
ForwardFragmentOutput merlin_materialx_standard_surface_forward_fragment(
    ForwardVertexOutput input, bool front_facing : SV_IsFrontFace)
{
    // MaterialX reads the shared surface context and returns a world-space
    // normal; the facing and hemisphere rules still apply to it.
    SurfaceGeometry surface =
        BuildForwardSurface(input, front_facing, material_constants);
    MaterialInputs material_inputs = {};
    material_inputs.normalWorld = surface.shading_normal_base;
    material_inputs.texcoord_0 = input.texture_coordinate;
#if defined(MERLIN_MATERIAL_INPUT_TANGENT_FRAME)
    material_inputs.tangentWorld = surface.tangent.xyz;
    material_inputs.bitangentWorld = surface.bitangent;
#endif
    MaterialResult material = evaluateMaterial(material_inputs);
    surface.shading_normal =
        ResolveShadingNormal(surface, material.shading_normal);
    return MakeForwardFragmentOutput(
        ShadeEvaluatedForward(
            input,
            surface,
            material_constants,
            float4(material.base_color, input.color.a),
            float2(material.metalness, material.specular_roughness),
            DefaultEmissiveSample(material_constants),
            draw_constants,
            specular_environment));
}
