#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ReepEngine {

struct ProjectileHitBox {
    Vector3 center{};
    Vector3 halfSize{};
    std::array<Vector3, 3> axis{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

    Vector3 GetCorner(unsigned index) const;
};

} // namespace ReepEngine

// 順序は胴体、左翼、右翼。判定とデバッグ表示で同じ配列を参照する。
struct PlayerProjectileHitBoxes {
    std::array<ReepEngine::ProjectileHitBox, 3> parts;
};

struct PlayerProjectileBoxSweep {
    PlayerProjectileHitBoxes start;
    PlayerProjectileHitBoxes end;
};

struct PlayerBoxContact {
    float fraction;
    size_t part;
};

struct PlayerProjectileHit {
    ReepEngine::Vector3 position{};
    float distance = -1.0f;
    float radiusSum = 0.0f;
    float bulletRadius = 0.0f;
    int playerPart = -1;
#ifdef USE_IMGUI
    uint64_t bulletId = 0;
    ReepEngine::ProjectileHitBox playerBox{};
    ReepEngine::ProjectileHitBox bulletBox{};
#endif
};

namespace ReepEngine {

ProjectileHitBox MakeProjectileHitBox(const Matrix4x4& boxToWorld, const Vector3& halfSize);
ProjectileHitBox InterpolateProjectileHitBox(const ProjectileHitBox& first, const ProjectileHitBox& last, float t);
std::optional<float> SweepProjectileHitBoxes(const ProjectileHitBox& firstA, const ProjectileHitBox& lastA,
    const ProjectileHitBox& firstB, const ProjectileHitBox& lastB);

} // namespace ReepEngine

std::optional<PlayerBoxContact> SweepProjectileAgainstPlayer(const PlayerProjectileHitBoxes& firstPlayer,
    const PlayerProjectileHitBoxes& lastPlayer, const ReepEngine::ProjectileHitBox& first, const ReepEngine::ProjectileHitBox& last);
