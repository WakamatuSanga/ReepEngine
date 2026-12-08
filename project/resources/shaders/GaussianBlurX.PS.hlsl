#include "CopyImage.hlsli"

Texture2D<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);
ConstantBuffer<PostEffectParameters> gPostEffectParameters : register(b0);

#include "GaussianBlurKernel.hlsli"

float4 main(VertexShaderOutput input) : SV_TARGET
{
    uint width, height;
    gTexture.GetDimensions(width, height);

    float radius = gPostEffectParameters.gaussianIntensity;
    float2 texelOffset = float2(1.0f / width, 0.0f) * radius;

    return ApplyGaussianBlur(input.texcoord, texelOffset);
}
