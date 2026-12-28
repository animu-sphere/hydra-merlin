[[vk::binding(0)]] Texture2D<float4> encoded;
[[vk::binding(1)]] [vk::image_format("rgba32f")] RWTexture2D<float4> normals;

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint width, height;
    encoded.GetDimensions(width, height);
    if (id.x >= width || id.y >= height)
        return;

    float4 pixel = encoded.Load(int3(id.xy, 0));
    normals[id.xy] = pixel.a == 0 ? float4(0) : float4(normalize(pixel.xyz * 2 - 1), 1);
}
