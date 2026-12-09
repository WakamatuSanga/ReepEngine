#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <memory>
#include <string>

namespace ReepEngine {
class Camera;
class Model;
class Object3d;
class Object3dCommon;
struct ProjectileHitBox;
}

class EnemyBullet {
public:
    EnemyBullet();
    ~EnemyBullet();

    bool Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera);
    // Shared model/texture resources only; never creates or activates a projectile.
    static bool PrepareSharedVisualResources(const std::string& modelPath = "resources/EnemyBullet/EnemyBullet.obj");
    void Finalize();
    void Update(float deltaTime);
    void Draw();
    void DrawRadius();
    void DrawImGui();

    void SetPosition(const ReepEngine::Vector3& position);
    void SetVelocity(const ReepEngine::Vector3& velocity);
    void SetRotation(const ReepEngine::Vector3& rotation);
    void SetModelRotationOffset(const ReepEngine::Vector3& rotationOffset);
    void SetVisualForwardOverride(const ReepEngine::Vector3& forward, bool composeModelRotation = false);
    void ClearVisualForwardOverride();
    void SetScale(const ReepEngine::Vector3& scale);
    void SetRadius(float radius);
    void SetLifeTime(float lifeTime);
    void SetUseLightweightVisual(bool useLightweightVisual);
    void SetModelPath(const std::string& modelPath);
    void Kill(const std::string& reason = "外部処理");
    const ReepEngine::Vector3& GetPreviousPosition() const { return previousPosition_; }
    ReepEngine::Vector3 GetStepPosition(float fraction) const;
    float GetStepElapsedTime(float fraction) const;
    ReepEngine::ProjectileHitBox GetModelHitBox(float fraction) const;
    void SetUsesBodyHitBox(bool enabled) { useBodyHitBox_ = enabled; }
    bool UsesBodyHitBox() const { return useBodyHitBox_; }
    float GetClosestStepFraction(const ReepEngine::Vector3& startCenter, const ReepEngine::Vector3& endCenter,
        const ReepEngine::Vector3& axes, float startFraction = 0.0f) const;
    bool TryClaimScore() { if (scoreClaimed_) return false; scoreClaimed_ = true; return true; }
    bool HasScoreClaim() const { return scoreClaimed_; }
    bool IsCancelable() const { return cancelable_; }
    void SetCancelable(bool cancelable) { cancelable_ = cancelable; }
    void SetCombatLifetimeId(uint64_t id) { combatLifetimeId_ = id; scoreClaimed_ = false; nearMissArmed_ = false; }
    uint64_t GetCombatLifetimeId() const { return combatLifetimeId_; }
    bool IsNearMissArmed() const { return nearMissArmed_; }
    void SetNearMissArmed(bool armed) { nearMissArmed_ = armed; }

    bool IsActive() const { return isActive_; }
    bool IsDead() const { return isDead_; }
    bool IsInitialized() const { return initialized_; }
    const ReepEngine::Vector3& GetPosition() const { return position_; }
    const ReepEngine::Vector3& GetVelocity() const { return velocity_; }
    const ReepEngine::Vector3& GetVisualModelRotation() const { return visualModelRotation_; }
    const ReepEngine::Vector3& GetVisualForwardOverride() const { return visualForwardOverride_; }
    const std::string& GetDeathReason() const { return deathReason_; }
    bool HasVisualForwardOverride() const { return hasVisualForwardOverride_; }
    float GetRadius() const { return radius_; }
    float GetLifeTime() const { return lifeTime_; }
    float GetElapsedTime() const { return currentTime_; }

private:
    void LoadModel();
    void UpdateObjectTransform();

    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    std::unique_ptr<ReepEngine::Object3d> object_;
    std::unique_ptr<ReepEngine::Object3d> radiusObject_;
    ReepEngine::Model* model_ = nullptr;
    ReepEngine::Model* radiusModel_ = nullptr;

    std::string modelPath_ = "resources/EnemyBullet/EnemyBullet.obj";
    std::string resolvedModelPath_;
    std::string texturePath_;
    std::string loadStatus_ = "Not initialized";
    std::string deathReason_ = "未生成";

    ReepEngine::Vector3 position_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 velocity_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 rotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 modelRotationOffset_{ 0.0f, 4.71238899f, 0.0f };
    ReepEngine::Vector3 visualBaseRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 visualModelRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastVisualForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 visualForwardOverride_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 scale_{ 0.35f, 0.35f, 0.35f };
    float radius_ = 0.15f;
    float lifeTime_ = 6.0f;
    float currentTime_ = 0.0f;
    float previousTime_ = 0.0f;
    bool useBodyHitBox_ = false;
    bool isActive_ = true;
    bool isDead_ = false;
    bool useFallbackModel_ = false;
    bool useLightweightVisual_ = false;
    bool hasVisualForwardOverride_ = false;
    bool composeOverrideModelRotation_ = false;
    bool initialized_ = false;
    ReepEngine::Vector3 previousPosition_{};
    uint64_t combatLifetimeId_ = 0;
    bool scoreClaimed_ = false;
    bool nearMissArmed_ = false;
    bool cancelable_ = true;
};
