float4 ApplyGaussianBlur(float2 texcoord, float2 texelOffset)
{
    float4 color = gTexture.Sample(gSampler, texcoord) * 0.375f;
    color += gTexture.Sample(gSampler, texcoord + texelOffset) * 0.25f;
    color += gTexture.Sample(gSampler, texcoord - texelOffset) * 0.25f;
    color += gTexture.Sample(gSampler, texcoord + texelOffset * 2.0f) * 0.0625f;
    color += gTexture.Sample(gSampler, texcoord - texelOffset * 2.0f) * 0.0625f;

    return color;
}
