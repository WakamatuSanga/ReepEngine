#pragma once
#include "Engine/math/Matrix4x4.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class ProjectileBeamVisual;
class Camera;
class EnemyBullet;
class Object3dCommon;
class ProjectileRailMotionAdapter;
class StageCombatState;
struct PlayerProjectileBoxSweep;
struct PlayerProjectileHit;
struct ProjectileHitBox;

class EnemyBulletManager {
public:
    EnemyBulletManager();
    ~EnemyBulletManager();

    void Initialize(Object3dCommon* object3dCommon, Camera* camera);
    void Finalize();
    bool PrepareForPresentation();
    void Update(float deltaTime);
    void Draw();
    void DrawAfterCloud();
    void DrawImGui();

    enum class HitShape { Sphere, BodyBox };
    EnemyBullet* SpawnBullet(const Vector3& position, const Vector3& velocity, HitShape shape = HitShape::Sphere);
    void SetProjectileRailMotionAdapter(ProjectileRailMotionAdapter* adapter) { projectileRailMotionAdapter_ = adapter; }
    void RecordProjectileShot(
        const Vector3& muzzle,
        const Vector3& target,
        const Vector3& direction,
        const Vector3& relativeVelocity);
    void DeleteAllBullets();
    void SetUseLightweightBulletVisual(bool useLightweightVisual);
    size_t ClearBulletsInRadius(const Vector3& center, float radius);
    size_t ClearBulletsInRadius(const Vector3& center, float radius, std::vector<Vector3>* clearedPositions, size_t maxRecordedPositions);
    bool CheckHitAndKillFirstSphere(const Vector3& center, float radius, Vector3* hitPosition);
    bool CheckHitAndKillFirstSweptSphere(const Vector3& startCenter, const Vector3& center, float radius,
        Vector3* hitPosition, float* lastDistance, float* lastRadiusSum, float* lastBulletRadius,
        bool playerCanceled, float startFraction);
    bool CheckPlayerHitAndConsumeBullet(const Vector3& startCenter, const Vector3& center, float radius,
        const PlayerProjectileBoxSweep* playerBoxes, PlayerProjectileHit& hit, bool playerCanceled, float startFraction);
    void SetCombatState(StageCombatState* state) { combatState_ = state; }
    void EvaluateEvade(const Vector3& previousPlayer, const Vector3& player, float radius, bool active,
        float bulletStepFraction = 1.0f);
    size_t GetBulletCount() const;
    size_t GetActiveCount() const;
#ifdef USE_IMGUI
    float GetDefaultRadius() const { return defaultRadius_; }
    void CollectNormalBulletHitBoxes(std::vector<ProjectileHitBox>& boxes) const;
#endif

private:
    bool UsesNormalBeamVisual() const;
    ProjectileHitBox GetNormalBulletHitBox(const EnemyBullet& bullet, float fraction, bool beamBody) const;
    bool FindNormalBulletContact(const EnemyBullet& bullet, const PlayerProjectileBoxSweep& playerBoxes,
        float startFraction, PlayerProjectileHit& hit) const;
    void RemoveDeadBullets();
    void ApplyModelRotationOffsetToAllBullets();

    std::unique_ptr<ProjectileBeamVisual> normalBeamVisual_;
    Object3dCommon* object3dCommon_ = nullptr;
    Camera* camera_ = nullptr;
    StageCombatState* combatState_ = nullptr;
    uint64_t nextCombatLifetimeId_ = 0;
    ProjectileRailMotionAdapter* projectileRailMotionAdapter_ = nullptr;
    std::vector<std::unique_ptr<EnemyBullet>> bullets_;
    int selectedBulletIndex_ = -1;
    bool autoRemoveDeadBullets_ = true;
    Vector3 defaultScale_{ 0.35f, 0.35f, 0.35f };
    Vector3 defaultRotation_{ 0.0f, 0.0f, 0.0f };
    Vector3 defaultModelRotationOffset_{ 0.0f, 4.71238899f, 0.0f };
    float defaultRadius_ = 0.15f;
    bool showEnemyBulletRadius_ = false;
    bool useLightweightBulletVisual_ = false;
};
