#pragma once

#include "Engine/Math/Matrix4x4.h"

class CombatEffectController;
class EnemyBulletManager;
class KrakenChasePreview;
class Player;
class PlayerBulletManager;
class RailShooterCameraRig;
class StageCombatState;

class KrakenBodyBattle {
public:
    static constexpr float kBodyRadius = 3.2f;

    void Start();
    void Update(float deltaTime, KrakenChasePreview& body, const RailShooterCameraRig& rail,
        const Player& player, PlayerBulletManager& shots, EnemyBulletManager& enemyShots,
        CombatEffectController& effects, StageCombatState& combat);
    bool IsActive() const;
    bool IsComplete() const;
    float GetHealthRate() const;
    bool TryGetTargetSphere(ReepEngine::Vector3& center, float& radius) const;

private:
    enum class Phase { kWaiting, kEmerging, kFighting, kDefeated };

    Phase phase_ = Phase::kWaiting;
    int hp_ = 0;
    float phaseTime_ = 0.0f;
    float swimTime_ = 0.0f;
    float volleyTimer_ = 0.0f;
    ReepEngine::Vector3 center_{};
    ReepEngine::Vector3 defeatOrigin_{};
};
