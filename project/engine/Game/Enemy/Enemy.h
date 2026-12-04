#pragma once
#include "Engine/math/Matrix4x4.h"
#include <memory>
#include <string>

class Camera;
class Model;
class Object3d;
class Object3dCommon;
struct EnemyBreakupPose;

class Enemy {
    // 通常敵は後方砲塔を備えたB案の機体を使用する。
    static constexpr const char* kDefaultModelPath = "resources/Enemy/VentralTurretFighter/VentralTurretFighter.obj";

public:
    enum class State {
        Spawning,
        AligningToPlayer,
        Active,
        Dead,
    };

    enum class SpawnSpinAxisMode {
        AroundForward,
        AroundWorldY,
    };

    enum class AlignSmoothType {
        Linear,
        SmoothStep,
        EaseOut,
    };

    Enemy();
    ~Enemy();

    static bool PrepareSharedVisualResources(const std::string& modelPath = kDefaultModelPath);
    void Initialize(Object3dCommon* object3dCommon, Camera* camera, const std::string& enemyId);
    void Finalize();
    void Update(float deltaTime);
    void Draw();
    void DrawImGui();

    void SetEnemyId(const std::string& enemyId);
    void SetEnemyType(const std::string& enemyType);
    void SetPosition(const Vector3& position);
    void TranslateSpawnPath(const Vector3& delta);
    void SetSpawnHitPoints(int hitPoints) { hp_ = hitPoints; }
    void SetShotTiming(float firstDelay, float interval) {
        nextShotTime_ = firstDelay;
        shotInterval_ = interval;
    }
    bool AdvanceShotTiming(float deltaTime, bool groupShotDue, float defaultInterval);
    void SetRearTurretShot(float delay);
    float GetRearTurretCharge() const;
    Vector3 GetShotOrigin() const;
    void SetFlightPose(const Vector3& position, const Vector3& forward, float pitch, float bank);
    void SetRotation(const Vector3& rotation);
    void SetScale(const Vector3& scale);
    void SetVelocity(const Vector3& velocity);
    void SetForward(const Vector3& forward);
    void LookAt(const Vector3& targetPosition);
    void SetHitRadius(float hitRadius);
    void SetHitScale(const Vector3& hitScale);
    void SetUseEllipsoidHitShape(bool enabled);
    void SetUseLightweightVisual(bool useLightweightVisual);
    void SetModelPath(const std::string& modelPath);
    void SetSpawnPresentationOptions(
        bool faceDownDuringSpawn,
        bool facePlayerOnComplete,
        bool resetRollOnActive,
        bool resetPitchOnActive,
        bool enableCollisionDuringSpawn,
        SpawnSpinAxisMode spinAxisMode,
        bool facePlayerDuringSpawn,
        float facePlayerStartT,
        float facePlayerEndT,
        float spinFadeStartT,
        float spinFadeEndT,
        bool alignAfterSpawn,
        float alignDuration,
        AlignSmoothType alignSmoothType,
        const Vector3& lookTarget);
    void StartSpawnAnimation(
        const Vector3& targetPosition,
        float spawnHeight,
        float spawnDuration,
        float spawnSpinSpeedDegrees,
        float spawnAttackDelay);
    void StartSpawnAnimationFrom(
        const Vector3& startPosition,
        const Vector3& targetPosition,
        float spawnDuration,
        float spawnSpinSpeedDegrees,
        float spawnAttackDelay);

    void StartCarrierLaunch(const Vector3& hatch, const Vector3& formationPosition);

    void Damage(int amount);
    bool TryClaimDefeatReward() { if (!isDead_ || hp_ > 0 || defeatRewardClaimed_) return false; defeatRewardClaimed_ = true; return true; }
    void Kill();
    void Revive(int hp);
#ifdef USE_IMGUI
    void SetDebugHpOne(bool enabled) {
        if (!isActive_ || isDead_ || GetState() == State::Dead || hp_ <= 0) {
            debugOriginalHp_ = 0;
            return;
        }
        if (enabled && debugOriginalHp_ == 0) {
            debugOriginalHp_ = hp_;
            hp_ = 1;
        } else if (!enabled && debugOriginalHp_ > 0) {
            hp_ = debugOriginalHp_;
            debugOriginalHp_ = 0;
        }
    }
#endif

    bool IsActive() const { return isActive_; }
    bool IsDead() const { return isDead_; }
    bool CanAttack() const { return GetState() == State::Active && isActive_ && !isDead_; }
    bool CanReceivePlayerBullet() const {
        const State state = GetState();
        return isActive_ && !isDead_ && (state == State::Active || (state == State::Spawning && enableCollisionDuringSpawn_));
    }
    State GetState() const;
    const std::string& GetEnemyId() const { return enemyId_; }
    const std::string& GetEnemyType() const { return enemyType_; }
    const Vector3& GetPosition() const { return position_; }
    const Vector3& GetVelocity() const { return velocity_; }
    EnemyBreakupPose CaptureBreakupPose() const;
    const Vector3& GetForward() const { return desiredForward_; }
    float GetHitRadius() const { return hitRadius_; }
    const Vector3& GetHitScale() const { return hitScale_; }
    bool IsUsingEllipsoidHitShape() const { return useEllipsoidHitShape_; }
    int GetHp() const { return hp_; }

private:
    class LifecycleState;

    void LoadModel();
    void UpdateObjectTransform();
    void UpdateSpawnAnimation(float deltaTime);
    void PrepareAlignment();
    void UpdateAlignToPlayer(float deltaTime);
    void ApplySpawnCompleteFacing();
    Vector3 MakeSpawnFacingDownVisualRotation(float spinAngle) const;
    Vector3 ComputePlayerFacingRotation() const;
    Vector3 ComputeFlightVisualRotation(const Vector3& rotation) const;
    float ApplyAlignCurve(float t) const;

    Object3dCommon* object3dCommon_ = nullptr;
    Camera* camera_ = nullptr;
    std::unique_ptr<Object3d> object_;
    Model* model_ = nullptr;

    std::string enemyId_;
    std::string enemyType_ = "Default";
    std::string modelPath_ = kDefaultModelPath;
    std::string resolvedModelPath_;
    std::string texturePath_;
    std::string loadStatus_ = "Not initialized";
    float nextShotTime_ = -1.0f;
    float shotInterval_ = 0.0f;
    bool rearTurretShot_ = false;

    Vector3 spawnStartPosition_{ 0.0f, 0.0f, 0.0f };
    Vector3 spawnTargetPosition_{ 0.0f, 0.0f, 0.0f };
    Vector3 spawnLookTarget_{ 0.0f, 0.0f, 0.0f };
    Vector3 spawnVisualRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 alignStartRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 alignTargetRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 activeFinalRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 position_{ 0.0f, 0.0f, 10.0f };
    Vector3 rotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 finalSpawnRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 modelRotationOffset_{ 0.0f, 4.71238899f, 0.0f };
    Vector3 visualModelRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 scale_{ 0.8f, 0.8f, 0.8f };
    Vector3 velocity_{ 0.0f, 0.0f, 0.0f };
    Vector3 previousMotionPosition_{};
    Vector3 worldMotionVelocity_{};
    Vector3 desiredForward_{ 0.0f, 0.0f, -1.0f };
    float hitRadius_ = 0.6f;
    Vector3 hitScale_{ 1.6f, 1.0f, 1.0f };
    bool useEllipsoidHitShape_ = true;
    bool showHitShapeDebug_ = false;
    float spawnElapsed_ = 0.0f;
    float spawnDuration_ = 1.0f;
    float spawnSpinSpeedRadians_ = 12.5663706f;
    float spawnAttackDelay_ = 1.0f;
    float currentSpawnT_ = 0.0f;
    float spawnFacePlayerStartT_ = 0.35f;
    float spawnFacePlayerEndT_ = 0.95f;
    float spawnSpinFadeStartT_ = 0.25f;
    float spawnSpinFadeEndT_ = 0.85f;
    float currentSpawnFacingWeight_ = 0.0f;
    float currentSpinWeight_ = 1.0f;
    float spawnSpinAngle_ = 0.0f;
    float alignElapsed_ = 0.0f;
    float alignDuration_ = 0.2f;
    float currentAlignT_ = 0.0f;
    bool carrierLaunch_ = false;
    float spawnGlideArcHeight_ = 1.0f;
    int hp_ = 10;
#ifdef USE_IMGUI
    int debugOriginalHp_ = 0;
#endif
    bool isActive_ = true;
    bool isDead_ = false;
    bool defeatRewardClaimed_ = false;
    bool useFallbackModel_ = false;
    bool useLightweightVisual_ = false;
    bool spawnFaceDownDuringSpawn_ = true;
    bool spawnFacePlayerOnComplete_ = true;
    bool spawnResetRollOnActive_ = true;
    bool spawnResetPitchOnActive_ = true;
    bool enableCollisionDuringSpawn_ = false;
    bool facePlayerDuringSpawn_ = true;
    bool alignAfterSpawn_ = true;
    SpawnSpinAxisMode spawnSpinAxisMode_ = SpawnSpinAxisMode::AroundForward;
    AlignSmoothType alignSmoothType_ = AlignSmoothType::SmoothStep;
    const LifecycleState* lifecycle_;
};
