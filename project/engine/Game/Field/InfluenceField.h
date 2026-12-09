#pragma once

#include "Engine/Math/Matrix4x4.h"

#include <cstdint>

namespace ReepEngine {

struct InfluenceField {
    enum class Type : uint32_t { kPlayer = 0, kEnemy = 1 };
    Type type = Type::kPlayer;
    Vector3 center{ 0.0f, 0.0f, 0.0f };
    float radius = 1.0f;
    float strength = 1.0f;
    float cloudClearStrength = 0.0f;
    float particleRepulsionStrength = 0.0f;
    float falloffPower = 2.0f;
    bool enabled = true;
    bool affectCloud = true;
    bool affectGpuParticle = true;
};

inline constexpr uint32_t kMaxInfluenceFields = 16;
inline constexpr uint32_t kInfluenceFieldFlagPlayer = 1u << 0;
inline constexpr uint32_t kInfluenceFieldFlagEnemy = 1u << 1;
inline constexpr uint32_t kInfluenceFieldFlagAffectCloud = 1u << 2;
inline constexpr uint32_t kInfluenceFieldFlagAffectGpuParticle = 1u << 3;

} // namespace ReepEngine
