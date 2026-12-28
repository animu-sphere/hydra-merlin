// Training blends evaluated SH colors in display space. Decode the full
// premultiplied layer once, then attenuate the linear background by coverage.
float gaussian_decode_srgb(float c)
{
    return c <= 0.04045f ? c / 12.92f : pow((c + 0.055f) / 1.055f, 2.4f);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void gaussian_composite(uint3 pixel : SV_DispatchThreadID)
{
    uint width, height;
    destination.GetDimensions(width, height);
    if (pixel.x >= width || pixel.y >= height)
        return;
    float4 layer = splats.Load(int3(pixel.xy, 0));
    if (layer.a > 0.0f)
    {
        float4 decoded = float4(gaussian_decode_srgb(layer.r),
            gaussian_decode_srgb(layer.g), gaussian_decode_srgb(layer.b), layer.a);
        destination[pixel.xy] = decoded + (1.0f - layer.a) * destination[pixel.xy];
    }
}
