#include "GpuParticle.hlsli"

struct EmitterInfo
{
    uint emitCount;
    uint randomSeed;
    uint randomEnabled;
    uint particleTypeIndex;
    float3 emitterPosition;
    float emitterRadius;
    float3 emitterBoxSize;
    float emitterConeHeight;
    uint emitterShape;
    float3 emitterDirection;
    uint radialLaunch;
};

RWStructuredBuffer<Particle> gParticles : register(u0);
ConsumeStructuredBuffer<uint> gFreeList : register(u1);
StructuredBuffer<ParticleType> gParticleTypes : register(t0);
ConstantBuffer<EmitterInfo> gEmitterInfo : register(b0);

#include "ParticleEmitterMath.hlsli"

float3 SafeNormalize(float3 value, float3 fallback)
{
    float lengthSq = dot(value, value);
    if (lengthSq <= 0.00000001f)
    {
        return fallback;
    }
    return value * rsqrt(lengthSq);
}

float3 RandomUnitVector(uint seed)
{
    float3 value = float3(
        RandomRange(seed ^ 0x6c8e9cf5u, -1.0f, 1.0f),
        RandomRange(seed ^ 0xb5297a4du, -1.0f, 1.0f),
        RandomRange(seed ^ 0x9e3779b9u, -1.0f, 1.0f));
    return SafeNormalize(value + float3(0.001f, 0.001f, 0.001f), float3(0.0f, 1.0f, 0.0f));
}

void BuildEmitterBasis(float3 direction, out float3 right, out float3 up, out float3 forward)
{
    forward = SafeNormalize(direction, float3(0.0f, 1.0f, 0.0f));
    float3 helper = abs(forward.y) < 0.95f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    right = SafeNormalize(cross(helper, forward), float3(1.0f, 0.0f, 0.0f));
    up = SafeNormalize(cross(forward, right), float3(0.0f, 0.0f, 1.0f));
}

float3 TransformConeLocalToWorld(float3 localOffset, float3 direction)
{
    float3 right;
    float3 up;
    float3 forward;
    BuildEmitterBasis(direction, right, up, forward);
    return right * localOffset.x + forward * localOffset.y + up * localOffset.z;
}

float3 MakeSphereEmitterOffset(uint baseSeed, bool useRandom, uint emitIndex, uint emitCount, float radius)
{
    float angle = float(emitIndex) / max(float(emitCount), 1.0f) * 6.28318530718f;
    float3 deterministicDirection = normalize(float3(cos(angle), sin(angle), 0.25f) + float3(0.001f, 0.001f, 0.001f));
    float3 emitterDirection = useRandom ? RandomUnitVector(baseSeed ^ 0x7f4a7c15u) : deterministicDirection;
    float distanceRate = useRandom ? pow(Random01(baseSeed ^ 0x94d049bbu), 1.0f / 3.0f) : float(emitIndex % uint(kDeterministicSampleCount)) / kDeterministicSampleDivisor;
    return emitterDirection * distanceRate * max(radius, 0.0f);
}

float3 MakeEmitterOffset(uint baseSeed, bool useRandom, uint emitIndex, uint emitCount)
{
    if (gEmitterInfo.emitterShape == kEmitterShapeBox)
    {
        return MakeBoxEmitterOffset(baseSeed, useRandom, emitIndex, gEmitterInfo.emitterBoxSize);
    }
    if (gEmitterInfo.emitterShape == kEmitterShapeCone)
    {
        return TransformConeLocalToWorld(MakeConeEmitterOffset(baseSeed, useRandom, emitIndex, emitCount, gEmitterInfo.emitterRadius, gEmitterInfo.emitterConeHeight), gEmitterInfo.emitterDirection);
    }
    return MakeSphereEmitterOffset(baseSeed, useRandom, emitIndex, emitCount, gEmitterInfo.emitterRadius);
}

[numthreads(GPU_PARTICLE_THREADS_PER_GROUP, 1, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    uint emitIndex = dispatchThreadId.x;
    if (emitIndex >= gEmitterInfo.emitCount)
    {
        return;
    }

    uint particleIndex = gFreeList.Consume();
    uint baseSeed = particleIndex ^ (emitIndex * 1973u) ^ (gEmitterInfo.randomSeed * 747796405u) ^ 2891336453u;
    bool useRandom = gEmitterInfo.randomEnabled != 0u;
    ParticleType particleType = gParticleTypes[gEmitterInfo.particleTypeIndex];

    float3 emitterOffset = MakeEmitterOffset(baseSeed, useRandom, emitIndex, gEmitterInfo.emitCount);
    float3 emitterForward = SafeNormalize(gEmitterInfo.emitterDirection, float3(0.0f, 1.0f, 0.0f));
    float3 velocityDirection = SafeNormalize(emitterOffset + float3(0.001f, 0.25f, 0.001f), float3(0.0f, 1.0f, 0.0f));
    if (gEmitterInfo.radialLaunch != 0u)
    {
        velocityDirection = SafeNormalize(emitterOffset, RandomUnitVector(baseSeed ^ 0x487712a1u));
    }
    if (gEmitterInfo.emitterShape == kEmitterShapeCone)
    {
        velocityDirection = SafeNormalize(emitterOffset + emitterForward * 0.25f, emitterForward);
    }
    if (particleType.streakLength > 0.0f && particleType.affectedByRailFlow != 0u) {
        // The existing box dimensions describe a thin elliptical shell for wind.
        const float angle = Random01(baseSeed ^ 0x68bc21ebu) * 6.28318530718f;
        const float radius = RandomRange(baseSeed ^ 0x02e5be93u, 0.85f, 1.15f);
        emitterOffset = float3(cos(angle) * gEmitterInfo.emitterBoxSize.x * 0.5f * radius,
            sin(angle) * gEmitterInfo.emitterBoxSize.y * 0.5f * radius,
            RandomRange(baseSeed ^ 0x9e3779b9u, -0.5f, 0.5f) * gEmitterInfo.emitterBoxSize.z);
        velocityDirection = emitterForward;
    }
    float colorRate = Random01(baseSeed ^ 0x3f6e4a1bu);
    float3 colorJitter = useRandom
        ? float3(
            RandomRange(baseSeed ^ 0x1f123bb5u, -0.10f, 0.10f),
            RandomRange(baseSeed ^ 0xc2b2ae35u, -0.08f, 0.08f),
            RandomRange(baseSeed ^ 0x27d4eb2fu, -0.10f, 0.10f))
        : float3(0.0f, 0.0f, 0.0f);

    Particle particle;
    particle.translate = gEmitterInfo.emitterPosition + emitterOffset;
    particle.scale = particleType.startScale;
    particle.velocity = velocityDirection * (useRandom ? RandomRange(baseSeed ^ 0x438f34abu, particleType.speedMin, particleType.speedMax) : (particleType.speedMin + particleType.speedMax) * 0.5f);
    particle.currentTime = 0.0f;
    particle.color = float4(saturate(particleType.baseColor.rgb + colorJitter * (0.25f + colorRate * 0.25f)), particleType.baseColor.a);
    particle.lifeTime = useRandom ? RandomRange(baseSeed ^ 0x85ebca6bu, particleType.lifeTimeMin, particleType.lifeTimeMax) : (particleType.lifeTimeMin + particleType.lifeTimeMax) * 0.5f;
    particle.alive = 1u;
    particle.type = gEmitterInfo.particleTypeIndex;
    particle.padding = asfloat(0u);

    gParticles[particleIndex] = particle;
}
