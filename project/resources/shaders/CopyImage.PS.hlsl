#include "CopyImage.hlsli"

Texture2D<float4> gTexture : register(t0);
Texture2D<float> gDepthTexture : register(t1);
Texture2D<float4> gNormalTexture : register(t2);
Texture2D<float4> gDissolveNoiseTexture : register(t3);
SamplerState gSampler : register(s0);
ConstantBuffer<PostEffectParameters> gPostEffectParameters : register(b0);

float3 SampleRadialBlurSource(float2 texcoord)
{
    return gTexture.Sample(gSampler, texcoord).rgb;
}

#include "CopyImageEffects.hlsli"

float4 main(VertexShaderOutput input) : SV_TARGET
{
    float4 sampledColor = gTexture.Sample(gSampler, input.texcoord);
    float3 color = sampledColor.rgb;
    return float4(ApplyPostEffects(input.texcoord, color), sampledColor.a);
}
