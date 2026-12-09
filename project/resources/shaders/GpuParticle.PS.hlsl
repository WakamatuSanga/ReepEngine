#include "GpuParticle.hlsli"
static const uint kParticleDebugViewSolidColor = 1u;
static const uint kParticleDebugViewTextureAlpha = 2u;
static const uint kParticleDebugViewTextureRgb = 3u;
static const uint kParticleDebugViewFinalAlpha = 4u;
static const uint kParticleDebugViewForceMagenta = 5u;
static const uint kParticleDebugViewForceDiscardAll = 6u;
static const uint kParticleDebugViewParticleColor = 7u;
static const uint kParticleDebugViewTextureAlphaTransparent = 8u;
static const uint kParticleDebugViewProceduralCircleMask = 9u;


// Matches GpuParticle::kMaxParticleTextureDescriptors in GpuParticleTypes.h.
static const uint kMaxParticleTextureDescriptors = 512u;

Texture2D<float4> gParticleTextures[kMaxParticleTextureDescriptors] : register(t2);
SamplerState gSampler : register(s0);

struct ParticleDebugInfo
{
    uint debugViewMode;
    float3 padding;
};

ConstantBuffer<ParticleDebugInfo> gParticleDebug : register(b1);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
    float4 normal : SV_TARGET1;
};

PixelShaderOutput MakeOutput(float4 color)
{
    PixelShaderOutput output;
    output.color = color;
    output.normal = float4(0.5f, 0.5f, 1.0f, 1.0f);
    return output;
}

PixelShaderOutput main(VertexShaderOutput input)
{
    if (gParticleDebug.debugViewMode == kParticleDebugViewForceDiscardAll)
    {
        discard;
    }

    if (input.alive <= 0.0f)
    {
        discard;
    }

    if (gParticleDebug.debugViewMode == kParticleDebugViewForceMagenta)
    {
        return MakeOutput(float4(1.0f, 0.0f, 1.0f, 1.0f));
    }

    float3 particleColor = lerp(input.color.rgb, input.typeColor.rgb, 0.35f);
    float particleAlpha = input.color.a * input.typeColor.a;
    if (gParticleDebug.debugViewMode == kParticleDebugViewSolidColor)
    {
        return MakeOutput(float4(particleColor, particleAlpha));
    }
    if (gParticleDebug.debugViewMode == kParticleDebugViewParticleColor)
    {
        return MakeOutput(float4(input.color.rgb, 1.0f));
    }
    if (gParticleDebug.debugViewMode == kParticleDebugViewProceduralCircleMask)
    {
        float2 center = input.texcoord * 2.0f - 1.0f;
        float circleMask = saturate(1.0f - dot(center, center));
        if (circleMask <= 0.05f)
        {
            discard;
        }
        return MakeOutput(float4(particleColor, particleAlpha * circleMask));
    }

    uint textureIndex = input.textureIndex < kMaxParticleTextureDescriptors ? input.textureIndex : 0u;
    float4 textureColor = gParticleTextures[NonUniformResourceIndex(textureIndex)].Sample(gSampler, input.texcoord);
    if (gParticleDebug.debugViewMode == kParticleDebugViewTextureAlpha)
    {
        return MakeOutput(float4(textureColor.aaa, 1.0f));
    }
    if (gParticleDebug.debugViewMode == kParticleDebugViewTextureAlphaTransparent)
    {
        return MakeOutput(float4(textureColor.aaa, textureColor.a));
    }
    if (gParticleDebug.debugViewMode == kParticleDebugViewTextureRgb)
    {
        return MakeOutput(float4(textureColor.rgb, 1.0f));
    }

    float luminanceMask = max(textureColor.r, max(textureColor.g, textureColor.b));
    float mask = textureColor.a;
    if (input.useTextureColor == 0u && textureColor.a > 0.99f)
    {
        mask = luminanceMask;
    }
    mask = saturate(mask);
    float finalAlpha = input.color.a * mask;
    if (gParticleDebug.debugViewMode == kParticleDebugViewFinalAlpha)
    {
        return MakeOutput(float4(finalAlpha.xxx, 1.0f));
    }

    if (finalAlpha <= 0.05f)
    {
        discard;
    }

    const float3 color = input.useTextureColor != 0u ? input.color.rgb * textureColor.rgb : input.color.rgb;
    return MakeOutput(float4(color, finalAlpha));
}
