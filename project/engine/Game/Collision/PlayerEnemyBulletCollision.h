#pragma once
#include "Engine/Game/Collision/ProjectileHitBox.h"
#include <cstdint>

#ifdef USE_IMGUI
namespace ReepEngine { class Camera; }
struct ImDrawList;
#endif
class EnemyBulletManager;
class Player;
class BoostController;
class CombatEffectController;
class CombatSlowMotionController;
class ImpactDistortionController;
class PlayerDeathSequenceController;
class PlayerDamageFeedbackController;
class PlayerBulletCancelEffectController;

class PlayerEnemyBulletCollision {
public:
    PlayerEnemyBulletCollision();
    ~PlayerEnemyBulletCollision();

    void Initialize(
        Player* player,
        EnemyBulletManager* bulletManager,
        PlayerDeathSequenceController* deathSequence,
        CombatEffectController* combatEffectController);
    void SetBulletCancelEffectController(PlayerBulletCancelEffectController* controller);
    void SetSlowMotionController(CombatSlowMotionController* controller);
    void SetImpactDistortionController(ImpactDistortionController* controller);
    void SetDamageFeedbackController(PlayerDamageFeedbackController* controller);
    void Finalize();
    void Update();
    void ResetPlayerSweep() { hasPreviousPlayerPosition_ = false; }
    void SetEvadeController(BoostController* controller) { evadeController_ = controller; }
    void DrawImGui();
    bool TryDamageFromCarrierBeam(const ReepEngine::ProjectileHitBox& first, const ReepEngine::ProjectileHitBox& last,
        float liveStart, float liveEnd, bool damageAllowed);
#ifdef USE_IMGUI
    void DrawHitboxOverlay(const ReepEngine::Camera& camera, ImDrawList& drawList,
        const ReepEngine::Vector2& viewOrigin, const ReepEngine::Vector2& viewSize) const;
#endif

private:
    Player* player_ = nullptr;
    BoostController* evadeController_ = nullptr;
    ReepEngine::Vector3 previousPlayerPosition_{};
    PlayerProjectileHitBoxes previousPlayerBoxes_{};
    bool hasPreviousPlayerPosition_ = false;
    EnemyBulletManager* bulletManager_ = nullptr;
    PlayerDeathSequenceController* deathSequence_ = nullptr;
    CombatEffectController* combatEffectController_ = nullptr;
    PlayerBulletCancelEffectController* bulletCancelEffectController_ = nullptr;
    CombatSlowMotionController* slowMotionController_ = nullptr;
    ImpactDistortionController* impactDistortionController_ = nullptr;
    PlayerDamageFeedbackController* damageFeedbackController_ = nullptr;
    bool enableCollision_ = true;
#ifdef USE_IMGUI
    bool showBulletCenterBoundary_ = false;
    bool showPlayerHitBoxes_ = false;
    bool showEnemyHitBoxes_ = false;
    bool showCarrierBeamHitBox_ = false;
    ReepEngine::ProjectileHitBox carrierBeamBox_{};
    uint64_t carrierBeamFrame_ = 0;
    PlayerProjectileHit lastCarrierBeamContact_{};
    uint64_t lastCarrierBeamContactFrame_ = 0;
    PlayerProjectileHit lastBoxContact_{};
    uint64_t lastBoxContactFrame_ = 0;
#endif
    bool lastHit_ = false;
    bool lastBlockedByBarrelRoll_ = false;
    bool lastBlockedByDamageInvincible_ = false;
    uint64_t hitCount_ = 0;
    uint64_t barrelRollBlockCount_ = 0;
    float lastDistance_ = -1.0f;
    float lastRadiusSum_ = 0.0f;
    float lastPlayerHitRadius_ = 0.0f;
    float lastBulletRadius_ = 0.0f;
    float lastPlayerDamageReduction_ = 0.0f;
    ReepEngine::Vector3 lastPlayerPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastHitPosition_{ 0.0f, 0.0f, 0.0f };
    const char* lastBlockedReason_ = "Not updated";
};
