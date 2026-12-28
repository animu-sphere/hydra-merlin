[[vk::binding(8, 0)]] Texture2D<float4> splats : register(t0);
[[vk::binding(11, 0)]] RWTexture2D<float4> destination : register(u1);
#include "../../../core/merlin-render-backend/shaders/gaussian-composite-common.slang"
