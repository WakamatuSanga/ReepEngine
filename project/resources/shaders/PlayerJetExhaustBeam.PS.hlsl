struct BeamConstants
{
    float4x4 viewProjection;
    float4 params;        // x: brightness, y: flicker strength, z: time, w: mode
    float4 qualityParams; // x: alpha scale, y: edge softness, z: tip fade power, w: nozzle clip Z
    float4 projectileColorCore; // Linear RGB hue, core emission
    float4 projectileCamera;
};

ConstantBuffer<BeamConstants> gBeam : register(b0);
static const uint kWarningRectangleMode = 18u;
static const uint kCarrierSweepBeamMode = 19u;
static const uint kCarrierHeavyBeamMode = 20u;


struct PixelShaderInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float beamNearFade : TEXCOORD1;
};

float4 MakeOutput(float4 color) : SV_TARGET0
{
    return color;
}

float4 main(PixelShaderInput input) : SV_TARGET0
{
    float brightness = max(gBeam.params.x, 0.0f);
    float flickerStrength = saturate(gBeam.params.y);
    float time = gBeam.params.z;
    uint mode = uint(gBeam.params.w + 0.5f);
    float alphaScale = saturate(gBeam.qualityParams.x);
    float edgeSoftness = max(gBeam.qualityParams.y, 0.5f);
    float tipFadePower = max(gBeam.qualityParams.z, 0.2f);

    // BeamBatchRenderer::kWarningRectangleMode
    if (mode == kWarningRectangleMode)
    {
        const float kWarningBandBaseAlpha = 0.56f;
        const float kWarningEdgeAlphaGain = 0.48f;
        // The band meets the viewport sides. Light only its top and bottom.
        float uvPerPixel = max(fwidth(input.uv.y), 0.00001f);
        float edgePixels = min(input.uv.y, 1.0f - input.uv.y) / uvPerPixel;
        float coverage = smoothstep(0.0f, 1.0f, edgePixels);
        float glow = 1.0f - smoothstep(1.0f, 5.0f, edgePixels);
        float alpha = alphaScale * coverage * (kWarningBandBaseAlpha + kWarningEdgeAlphaGain * glow);
        return MakeOutput(float4(gBeam.projectileColorCore.rgb * brightness, alpha));
    }

    // BeamBatchRenderer::kCarrierSweepBeamMode
    if (mode == kCarrierSweepBeamMode)
    {
        const float kSweepGlowPower = 2.3f;
        const float kSweepGlowGain = 0.62f;
        const float kSweepGlowRootEnd = 0.09f;
        const float kSweepGlowTipStart = 0.90f;
        const float kSweepDiscardAlpha = 0.001f;
        float edge = abs(input.uv.y * 2.0f - 1.0f);
        float aa = max(fwidth(edge), 0.001f);
        float coreHalfWidth = gBeam.projectileColorCore.w;
        float core = 1.0f - smoothstep(coreHalfWidth - aa, coreHalfWidth + aa, edge);
        float glow = pow(saturate(1.0f - edge), kSweepGlowPower) * kSweepGlowGain;
        float u = saturate(input.uv.x);
        float glowCap = smoothstep(0.0f, kSweepGlowRootEnd, u) * (1.0f - smoothstep(kSweepGlowTipStart, 1.0f, u));
        float alpha = max(core, glow * glowCap) * alphaScale;
        if (alpha <= kSweepDiscardAlpha) discard;
        float3 color = lerp(gBeam.projectileColorCore.rgb, float3(0.94f, 0.77f, 1.0f), core);
        return MakeOutput(float4(color * brightness, alpha));
    }

    // BeamBatchRenderer::kCarrierHeavyBeamMode. Faces match the fixed collision prism.
    if (mode == kCarrierHeavyBeamMode)
    {
        const float kHeavyBeamTintBlend = 0.50f;
        const float kHeavyBeamBaseAlpha = 0.74f;
        const float kHeavyBeamEdgeAlphaGain = 0.26f;
        float edge = abs(input.uv.y * 2.0f - 1.0f);
        float streak = sin(input.uv.x * 65.0f - time * 39.0f) * 0.08f + 0.92f;
        float3 tint = lerp(float3(0.98f, 0.76f, 1.0f), gBeam.projectileColorCore.rgb, edge * kHeavyBeamTintBlend);
        return MakeOutput(float4(tint * brightness * streak, alphaScale * (kHeavyBeamBaseAlpha + kHeavyBeamEdgeAlphaGain * edge)));
    }

    if(mode==14u || mode==15u){
        const float kShellTrailBandPower = 2.3;
        const float kShellCoreBandPower = 3.0;
        const float kShellTrailCapPower = 1.35;
        const float kShellRootFadeEnd = .09;
        const float kShellTipFadeStart = .90;
        const float kShellOpacityGain = 3.2;
        const float kShellTrailOpacity = .84;
        const int kShellNearFadePower = 2;
        bool trail=input.uv.y>1.5;
        float u=saturate(input.uv.x),v=input.uv.y-(trail?2:0),edge=abs(v*2-1);
        float band=pow(saturate(1-edge),trail?kShellTrailBandPower:kShellCoreBandPower);
        float cap=trail?pow(u,kShellTrailCapPower):smoothstep(0,kShellRootFadeEnd,u)*(1-smoothstep(kShellTipFadeStart,1,u));
        // Tint the background locally. Pure additive red over blue otherwise reads
        // as purple, even when the normal projectile's source color is red.
        float alpha=band*cap*saturate(alphaScale*kShellOpacityGain)*(trail?kShellTrailOpacity:1)*pow(saturate(input.beamNearFade),kShellNearFadePower);
        if(alpha<=.001)discard;
        return MakeOutput(float4(gBeam.projectileColorCore.rgb*brightness,alpha));
    }
    if(mode==12u || mode==13u) {
        const float kLongProjectileBandPower = 2.5;
        const float kLongProjectileRootFadeEnd = .12;
        const float kLongProjectileTipFadeStart = .85;
        float u=saturate(input.uv.x),edge=abs(input.uv.y*2-1);
        float alpha=pow(saturate(1-edge),kLongProjectileBandPower)*smoothstep(0,kLongProjectileRootFadeEnd,u)*(1-smoothstep(kLongProjectileTipFadeStart,1,u))*alphaScale;
        if(alpha<=.001)discard;
        float3 hue=mode==12u?float3(1,.82,.025):float3(1,.025,.24);
        return MakeOutput(float4(hue*brightness,alpha));
    }
    // Modes 6/7 belong only to short normal projectiles. UV +2 selects the
    // existing halo quad without changing its dimensions or projectile physics.
    if(mode==6u || mode==7u) {
        const float kShortProjectileRootFadeEnd = .10;
        const float kShortProjectileTipFadeStart = .90;
        const float kShortProjectileHaloPower = 2.5;
        const float kShortProjectileCoreFadeStart = .65;
        bool halo=input.uv.y>1.5;
        float v=input.uv.y-(halo?2:0),u=saturate(input.uv.x);
        float edge=abs(v*2-1);
        float cap=smoothstep(0,kShortProjectileRootFadeEnd,u)*(1-smoothstep(kShortProjectileTipFadeStart,1,u));
        float band=halo?pow(saturate(1-edge),kShortProjectileHaloPower):(1-smoothstep(kShortProjectileCoreFadeStart,1,edge));
        float alpha=band*cap*alphaScale*(halo?flickerStrength:1);
        if(alpha<=.01)discard;
        float3 hue=mode==6u?float3(1,.82,.025):float3(1,.025,.24);
        return MakeOutput(float4(hue*brightness,alpha));
    }
    if(mode==4u || mode==5u) {
        const float kChargeBeamRootFadeEnd = .16;
        const float kChargeBeamTipFadeStart = .84;
        float u=saturate(input.uv.x),edge=abs(input.uv.y*2-1);
        float band=pow(saturate(1-edge),edgeSoftness);
        float cap=smoothstep(0,kChargeBeamRootFadeEnd,u)*(1-smoothstep(kChargeBeamTipFadeStart,1,u));
        float alpha=band*cap*alphaScale;
        if(alpha<=.01)discard;
        float3 hue=mode==4u?float3(1,.82,.025):float3(1,.025,.24);
        return MakeOutput(float4(hue*brightness,alpha));
    }
    if (mode == 1u)
    {
        const float kFlashRadialPower = 2.8f;
        const float kFlashOutputOpacity = 0.62f;
        float2 centered = input.uv * 2.0f - 1.0f;
        float radial = saturate(1.0f - dot(centered, centered));
        float alpha = pow(radial, kFlashRadialPower) * alphaScale;
        if (alpha <= 0.01f)
        {
            discard;
        }
        float flicker = 1.0f + sin(time * 43.0f) * flickerStrength * 0.04f;
        return MakeOutput(float4(float3(1.0f, 0.94f, 0.58f) * brightness * flicker, alpha * kFlashOutputOpacity));
    }

    if (mode == 2u)
    {
        const float kRimBandPower = 1.45f;
        float u = saturate(input.uv.x);
        float edge = abs(input.uv.y * 2.0f - 1.0f);
        float band = pow(saturate(1.0f - edge), kRimBandPower);
        float angularFlicker = 1.0f + sin(u * 37.0f + time * 18.0f) * flickerStrength * 0.08f;
        float alpha = band * alphaScale;
        if (alpha <= 0.01f)
        {
            discard;
        }
        float3 rimColor = lerp(float3(0.45f, 0.82f, 1.0f), float3(1.0f, 1.0f, 1.0f), band);
        return MakeOutput(float4(rimColor * brightness * angularFlicker, alpha));
    }

    if (mode == 3u)
    {
        const float kLaserWhiteCorePower = 2.2f;
        float u = saturate(input.uv.x);
        float edge = abs(input.uv.y * 2.0f - 1.0f);
        float band = pow(saturate(1.0f - edge), edgeSoftness);
        float pulse = 1.0f + sin(time * 58.0f + u * 11.0f) * flickerStrength * 0.08f;
        float alpha = band * alphaScale;
        if (alpha <= 0.01f)
        {
            discard;
        }
        float3 laserColor = lerp(float3(1.0f, 0.08f, 0.05f), float3(1.0f, 0.92f, 0.88f), pow(band, kLaserWhiteCorePower));
        return MakeOutput(float4(laserColor * brightness * pulse, alpha));
    }
    float u = saturate(input.uv.x);
    const float kExhaustEdgeHeatPower = 1.2f;
    const float kNozzleRootFadeEnd = 0.1f;
    const float kExhaustColorMidpoint = 0.45f;
    const float kExhaustEdgeOpacity = 0.22f;
    const float kExhaustCoreOpacityBlend = 0.80f;
    float v = abs(input.uv.y * 2.0f - 1.0f);
    float center = saturate(1.0f - v);
    float core = pow(center, edgeSoftness);
    float edgeHeat = pow(center, kExhaustEdgeHeatPower);
    float tipFade = pow(saturate(1.0f - smoothstep(0.0f, 1.0f, u)), tipFadePower);
    // Soften the finite nozzle edge; side and tip fades already reach zero.
    float rootFade = smoothstep(0.0f, kNozzleRootFadeEnd, u);
    // Only the camera-facing extension fades. Squaring compensates for its
    // inverse-depth-squared projected area; it reaches zero at the near plane.
    float nearFade = saturate(input.beamNearFade);

    const float3 nozzleColor = float3(1.0f, 0.95f, 0.65f);
    const float3 midFlameColor = float3(1.0f, 0.45f, 0.05f);
    const float3 tipColor = float3(0.65f, 0.06f, 0.02f);
    float3 color = lerp(nozzleColor, midFlameColor, smoothstep(0.0f, kExhaustColorMidpoint, u));
    color = lerp(color, tipColor, smoothstep(kExhaustColorMidpoint, 1.0f, u));

    float flicker = 1.0f + sin(time * 37.0f + u * 9.0f) * flickerStrength * 0.06f;
    float alpha = saturate(lerp(edgeHeat * kExhaustEdgeOpacity, core, kExhaustCoreOpacityBlend) * tipFade * rootFade * nearFade * nearFade * alphaScale);
    if (alpha <= 0.01f)
    {
        discard;
    }

    return MakeOutput(float4(color * brightness * flicker, alpha));
}
