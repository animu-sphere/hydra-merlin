#ifndef MERLIN_MATERIAL_MODULE
#define MERLIN_MATERIAL_MODULE "materialx-standard-surface.slang"
#endif
#include MERLIN_MATERIAL_MODULE

struct MerlinMaterialXStandardSurfaceTestInput
{
    float3 normal_world : NORMAL;
    float2 texcoord_0 : TEXCOORD0;
#if defined(MERLIN_MATERIAL_INPUT_TANGENT_FRAME)
    float3 tangent_world : TANGENT;
    float3 bitangent_world : BINORMAL;
#endif
};

[shader("fragment")]
float4 merlin_materialx_standard_surface_test_fragment(
    MerlinMaterialXStandardSurfaceTestInput input) : SV_Target
{
    MaterialInputs material_inputs = {};
    material_inputs.normalWorld = input.normal_world;
#if defined(MERLIN_MATERIAL_INPUT_TEXCOORD_0)
    material_inputs.texcoord_0 = input.texcoord_0;
#endif
#if defined(MERLIN_MATERIAL_INPUT_TANGENT_FRAME)
    material_inputs.tangentWorld = input.tangent_world;
    material_inputs.bitangentWorld = input.bitangent_world;
#endif
    MaterialResult material = evaluateMaterial(material_inputs);
    float reflected = dot(material.shading_normal, input.normal_world);
    float3 color = material.base_color;
#if defined(MERLIN_MATERIAL_RESULT_OCCLUSION)
    color *= material.occlusion;
#endif
#if defined(MERLIN_MATERIAL_RESULT_EMISSIVE)
    color += material.emissive;
#endif
    return float4(color,
        (material.metalness + material.specular_roughness + reflected) / 3.0f);
}
