#ifndef MERLIN_MATERIAL_MODULE
#define MERLIN_MATERIAL_MODULE "materialx-standard-surface.slang"
#endif
#include MERLIN_MATERIAL_MODULE

struct MerlinMaterialXStandardSurfaceTestInput
{
    float3 normal_world : NORMAL;
    float2 texcoord_0 : TEXCOORD0;
};

[shader("fragment")]
float4 merlin_materialx_standard_surface_test_fragment(
    MerlinMaterialXStandardSurfaceTestInput input) : SV_Target
{
    MaterialInputs material_inputs = {};
    material_inputs.normalWorld = input.normal_world;
    material_inputs.texcoord_0 = input.texcoord_0;
    MaterialResult material = evaluateMaterial(material_inputs);
    float reflected = dot(material.shading_normal, input.normal_world);
    return float4(material.base_color,
        (material.metalness + material.specular_roughness + reflected) / 3.0f);
}
