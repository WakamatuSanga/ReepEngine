#include "CopyImage.hlsli"

Texture2D<float4> gTexture : register(t0);
Texture2D<float> gDepthTexture : register(t1);
Texture2D<float4> gNormalTexture : register(t2);
Texture2D<float4> gDissolveNoiseTexture : register(t3);
SamplerState gSampler : register(s0);
ConstantBuffer<PostEffectParameters> gPostEffectParameters : register(b0);

#include "GaussianBlurKernel.hlsli"

float3 ApplyGaussianBlurVertical(float2 texcoord)
{
    uint width, height;
    gTexture.GetDimensions(width, height);

    float radius = gPostEffectParameters.gaussianIntensity;
    float2 texelOffset = float2(0.0f, 1.0f / height) * radius;

    return ApplyGaussianBlur(texcoord, texelOffset).rgb;
}

float3 SampleRadialBlurSource(float2 texcoord)
{
    return ApplyGaussianBlurVertical(texcoord);
}

#include "CopyImageEffects.hlsli"

float4 main(VertexShaderOutput input) : SV_TARGET
{
    float4 sampledColor = gTexture.Sample(gSampler, input.texcoord);
    float3 color = ApplyGaussianBlurVertical(input.texcoord);
    return float4(ApplyPostEffects(input.texcoord, color), sampledColor.a);
}
