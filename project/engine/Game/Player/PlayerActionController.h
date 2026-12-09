#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <memory>
#include <string>

namespace ReepEngine { class Camera; }
class CameraShakeController;
class CombatEffectController;
class CombatSlowMotionController;
class EnemyBulletManager;
namespace ReepEngine { class Model; }
class PlayerBarrelRollRingController;
class PlayerBulletCancelEffectController;
namespace ReepEngine {
class Object3d;
class Object3dCommon;
}

class PlayerActionController {
public:
    enum class BarrelRollDirection {
        kNone,
        kLeft,
        kRight,
    };

    PlayerActionController();
    ~PlayerActionController();

    void Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera);
    void Finalize();
    void SetDependencies(EnemyBulletManager* enemyBulletManager, CombatEffectController* combatEffectController);
    void SetEffectControllers(PlayerBarrelRollRingController* rollRingController, PlayerBulletCancelEffectController* bulletCancelEffectController);
    void SetSlowMotionController(CombatSlowMotionController* slowMotionController);
    void SetCameraShakeController(CameraShakeController* controller) { shake_ = controller; }
    void SetDebugVisualsEnabled(bool isEnabled);
    void Update(float deltaTime, bool canUseInput, const ReepEngine::Vector3& playerPosition);
    void DrawDebugVisuals();
    void DrawImGui();

    bool IsBarrelRolling() const;
    bool IsInvincible() const;
    bool IsBarrelRollEffectEnabled() const { return enableBarrelRollEffect_; }
    float GetDamageReduction() const { return barrelRollDamageReduction_; }
    float GetBarrelRollClearBulletRadius() const;
    ReepEngine::Vector3 GetVisualRotationOffset() const;
    BarrelRollDirection GetLastBarrelRollDirection() const { return lastBarrelRollDirection_; }
    uint32_t GetLastClearedBulletCount() const { return lastClearedBulletCount_; }

private:
    void StartBarrelRoll(BarrelRollDirection direction, const ReepEngine::Vector3& playerPosition);
    void UpdateTapTimers(float deltaTime);
    void UpdateDebugRadiusObject(const ReepEngine::Vector3& playerPosition);
    const char* GetDirectionName(BarrelRollDirection direction) const;
    float GetEffectiveBarrelRollClearBulletRadius() const;

    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    CameraShakeController* shake_ = nullptr;
    EnemyBulletManager* enemyBulletManager_ = nullptr;
    CombatEffectController* combatEffectController_ = nullptr;
    PlayerBarrelRollRingController* rollRingController_ = nullptr;
    PlayerBulletCancelEffectController* bulletCancelEffectController_ = nullptr;
    CombatSlowMotionController* slowMotionController_ = nullptr;
    std::unique_ptr<ReepEngine::Object3d> clearRadiusObject_;
    ReepEngine::Model* clearRadiusModel_ = nullptr;

    bool enableBarrelRoll_ = true;
    bool enableBarrelRollEffect_ = false;
    bool showBarrelRollClearRadius_ = false;
    bool debugVisualsEnabled_ = true;
    bool isBarrelRolling_ = false;
    BarrelRollDirection barrelRollDirection_ = BarrelRollDirection::kNone;
    BarrelRollDirection lastBarrelRollDirection_ = BarrelRollDirection::kNone;
    float barrelRollDuration_ = 0.5f;
    float barrelRollTimer_ = 0.0f;
    float barrelRollCooldown_ = 0.6f;
    float barrelRollCooldownTimer_ = 0.0f;
    float barrelRollInvincibleTime_ = 0.5f;
    float barrelRollDamageReduction_ = 1.0f;
    float barrelRollClearBulletRadius_ = 1.5f;
    float barrelRollClearBulletRadiusScale_ = 1.4f;
    float barrelRollInputDoubleTapTime_ = 0.25f;
    float leftTapTimer_ = 999.0f;
    float rightTapTimer_ = 999.0f;
    uint32_t lastClearedBulletCount_ = 0;
    uint64_t barrelRollCount_ = 0;
    bool lastLeftTrigger_ = false;
    bool lastRightTrigger_ = false;
    bool lastInputAllowed_ = false;
    std::string lastBlockedReason_ = "Not updated";
};
