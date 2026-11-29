struct ShadowDrawConstants
{
    float4x4 model_to_shadow;
};

[[vk::push_constant]] ConstantBuffer<ShadowDrawConstants> shadow_draw;

[shader("vertex")]
float4 forward_shadow_vertex(float3 position : POSITION) : SV_Position
{
    return mul(shadow_draw.model_to_shadow, float4(position, 1.0f));
}
