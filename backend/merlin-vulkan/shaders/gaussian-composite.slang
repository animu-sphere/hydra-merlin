// Use the tile raster layout's sampled and storage image slots.
[[vk::binding(7, 0)]] Texture2D<float4> splats;
[[vk::binding(4, 0)]] [format("rgba32f")] RWTexture2D<float4> destination;
#include "../../../core/merlin-render-backend/shaders/gaussian-composite-common.slang"
