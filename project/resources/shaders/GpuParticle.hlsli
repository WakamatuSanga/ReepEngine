// Matches GpuParticle::kThreadsPerGroup on the CPU.
// Matches GpuParticle::EmitterShape in GpuParticleTypes.h.
static const uint kEmitterShapeBox = 1u;
static const uint kEmitterShapeCone = 2u;

static const int kDeterministicSampleCount = 16;
static const float kDeterministicSampleDivisor = float(kDeterministicSampleCount - 1);

#define GPU_PARTICLE_THREADS_PER_GROUP 1024

struct Particle
{
    float3 translate;
    float scale;
    float3 velocity;
    float currentTime;
    float4 color;
    float lifeTime;
    uint alive;
    uint type;
    float padding;
};

struct ParticleType
{
    float4 baseColor;
    float4 startColor;
    float4 endColor;
    float startScale;
    float endScale;
    float lifeTimeMin;
    float lifeTimeMax;
    float speedMin;
    float speedMax;
    float gravity;
    float drag;
    uint useAtlas;
    uint atlasRows;
    uint atlasColumns;
    uint frameCount;
    float frameSpeed;
    uint loopAtlas;
    uint textureIndex;
    uint physicsFlags;
    float collisionPlaneY;
    float restitution;
    float friction;
    float bounceVelocityThreshold;
    uint maxBounceCount;
    float collisionDamping;
    uint affectedByInfluenceField;
    float influenceResponseScale;
    uint affectedByRailFlow;
    float railFlowScale;
    uint affectedByChargeGather;
    float chargeGatherStrength;
    float chargeGatherKillRadius;
    float chargeGatherSwirlStrength;
    float chargeGatherResponseScale;
    uint scaleByChargeRate;
    uint brightnessByChargeRate;
    uint emissionByChargeRate;
    uint chargeGatherTargetMode;
    float3 chargeGatherTargetOffset;
    float streakLength;
    float streakWidth;
    uint useTextureColor;
};

struct PerView
{
    row_major float4x4 viewProjection;
    row_major float4x4 billboardMatrix;
    float4 cameraPosition;
};

struct VertexShaderOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float alive : TEXCOORD1;
    float4 color : COLOR0;
    float4 typeColor : COLOR1;
    nointerpolation uint textureIndex : TEXCOORD2;
    nointerpolation uint useTextureColor : TEXCOORD3;
};
