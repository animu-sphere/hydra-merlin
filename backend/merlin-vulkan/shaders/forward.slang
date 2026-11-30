#define MERLIN_FORWARD_SCENE_SET 1
#include "forward-common.slang"

[[vk::binding(0, 0)]]
Sampler2D base_color_texture;

[[vk::binding(1, 0)]]
Sampler2D normal_texture;

[[vk::binding(2, 0)]]
Sampler2D metallic_texture;

[[vk::binding(3, 0)]]
Sampler2D roughness_texture;

[[vk::binding(4, 0)]]
Sampler2D emissive_texture;

[[vk::binding(5, 0)]]
Sampler2D opacity_texture;

[[vk::binding(0, 1)]] Texture2D<float4> specular_environment;

// Bindings below this are reserved for generated material resources. The
// conventional and generated Forward variants share this vertex ABI.
[[vk::binding(31, 0)]]
ConstantBuffer<MaterialConstants> material_constants;

[shader("vertex")]
ForwardVertexOutput forward_vertex(ForwardVertexInput input)
{
    return EvaluateForwardVertex(input, material_constants);
}

float4 EvaluateForward(ForwardVertexOutput input, bool front_facing)
{
    float4 texture_sample = float4(1.0f, 1.0f, 1.0f, 1.0f);
    if (HasBaseColorTexture())
    {
        texture_sample = base_color_texture.Sample(input.texture_coordinate);
    }
    float4 normal_sample = float4(0.5f, 0.5f, 1.0f, 1.0f);
    if (HasNormalTexture())
    {
        normal_sample = normal_texture.Sample(input.texture_coordinate);
    }
    float2 scalar_factors = material_constants.surface_factors.xy;
    if ((draw_constants.feature_mask & kMetallicTextureFlag) != 0u)
        scalar_factors.x = metallic_texture.Sample(input.texture_coordinate).r;
    if ((draw_constants.feature_mask & kRoughnessTextureFlag) != 0u)
        scalar_factors.y = roughness_texture.Sample(input.texture_coordinate).r;
    float3 emissive_sample = DefaultEmissiveSample(material_constants);
    if ((draw_constants.feature_mask & kEmissiveTextureFlag) != 0u)
        emissive_sample = emissive_texture.Sample(input.texture_coordinate).rgb;
    float opacity_sample = 1.0f;
    if ((draw_constants.feature_mask & kOpacityTextureFlag) != 0u)
        opacity_sample = ForwardOpacity(opacity_texture.Sample(input.texture_coordinate).rgb);
    return ShadeForward(input, front_facing,
        material_constants, texture_sample, normal_sample, scalar_factors,
        emissive_sample, opacity_sample, specular_environment);
}

[shader("fragment")]
ForwardFragmentOutput forward_fragment(
    ForwardVertexOutput input, bool front_facing : SV_IsFrontFace)
{
    return MakeForwardFragmentOutput(EvaluateForward(input, front_facing));
}

[shader("fragment")]
float4 forward_blended_fragment(
    ForwardVertexOutput input, bool front_facing : SV_IsFrontFace) : SV_Target0
{
    return ForwardBlendColor(EvaluateForward(input, front_facing));
}
