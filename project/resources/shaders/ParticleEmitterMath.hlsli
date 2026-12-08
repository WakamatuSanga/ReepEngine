uint Hash(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

float Random01(uint seed)
{
    return float(Hash(seed) & 0x00ffffffu) / 16777215.0f;
}

float RandomRange(uint seed, float minValue, float maxValue)
{
    return lerp(minValue, maxValue, Random01(seed));
}

float3 MakeBoxEmitterOffset(uint baseSeed, bool useRandom, uint emitIndex, float3 boxSize)
{
    float3 rate = useRandom
        ? float3(
            Random01(baseSeed ^ 0x68bc21ebu),
            Random01(baseSeed ^ 0x02e5be93u),
            Random01(baseSeed ^ 0x9e3779b9u))
        : frac(float3(float(emitIndex) * 0.754877666f, float(emitIndex) * 0.569840291f, float(emitIndex) * 0.438235197f) + float3(0.13f, 0.37f, 0.61f));
    return (rate - 0.5f) * max(boxSize, 0.0f);
}

float3 MakeConeEmitterOffset(uint baseSeed, bool useRandom, uint emitIndex, uint emitCount, float radius, float height)
{
    float angle = useRandom
        ? RandomRange(baseSeed ^ 0xb5297a4du, 0.0f, 6.28318530718f)
        : float(emitIndex) / max(float(emitCount), 1.0f) * 6.28318530718f;
    float heightRate = useRandom ? Random01(baseSeed ^ 0x85ebca6bu) : frac(float(emitIndex) * 0.381966011f);
    float radialRate = useRandom ? sqrt(Random01(baseSeed ^ 0x27d4eb2fu)) : frac(float(emitIndex) * 0.754877666f);
    float coneRadius = max(radius, 0.0f) * (1.0f - heightRate);
    float radialDistance = radialRate * coneRadius;
    return float3(cos(angle) * radialDistance, heightRate * max(height, 0.001f), sin(angle) * radialDistance);
}
