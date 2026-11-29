struct ShadowDrawConstants
{
    float4x4 model_to_shadow;
};

[[vk::binding(1, 0)]] ConstantBuffer<ShadowDrawConstants> shadow_draw : register(b1);

[shader("vertex")]
float4 merlin_shadow_vertex(float3 position : POSITION) : SV_Position
{
    return mul(shadow_draw.model_to_shadow, float4(position, 1.0f));
}
