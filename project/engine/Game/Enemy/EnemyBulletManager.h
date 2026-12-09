#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class ProjectileBeamVisual;
namespace ReepEngine { class Camera; }
class EnemyBullet;
namespace ReepEngine { class Object3dCommon; }
class ProjectileRailMotionAdapter;
class StageCombatState;
struct PlayerProjectileBoxSweep;
struct PlayerProjectileHit;
namespace ReepEngine { struct ProjectileHitBox; }

class EnemyBulletManager {
public:
    EnemyBulletManager();
    ~EnemyBulletManager();

    void Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera);
    void Finalize();
    bool PrepareForPresentation();
    void Update(float deltaTime);
    void Draw();
    void DrawAfterCloud();
    void DrawImGui();

    enum class HitShape { kSphere, kBodyBox };
    EnemyBullet* SpawnBullet(const ReepEngine::Vector3& position, const ReepEngine::Vector3& velocity, HitShape shape = HitShape::kSphere);
    void SetProjectileRailMotionAdapter(ProjectileRailMotionAdapter* adapter) { projectileRailMotionAdapter_ = adapter; }
    void RecordProjectileShot(
        const ReepEngine::Vector3& muzzle,
        const ReepEngine::Vector3& target,
        const ReepEngine::Vector3& direction,
        const ReepEngine::Vector3& relativeVelocity);
    void DeleteAllBullets();
    void SetUseLightweightBulletVisual(bool useLightweightVisual);
    size_t ClearBulletsInRadius(const ReepEngine::Vector3& center, float radius);
    size_t ClearBulletsInRadius(const ReepEngine::Vector3& center, float radius, std::vector<ReepEngine::Vector3>* clearedPositions, size_t maxRecordedPositions);
    bool CheckHitAndKillFirstSphere(const ReepEngine::Vector3& center, float radius, ReepEngine::Vector3* hitPosition);
    bool CheckHitAndKillFirstSweptSphere(const ReepEngine::Vector3& startCenter, const ReepEngine::Vector3& center, float radius,
        ReepEngine::Vector3* hitPosition, float* lastDistance, float* lastRadiusSum, float* lastBulletRadius,
        bool playerCanceled, float startFraction);
    bool CheckPlayerHitAndConsumeBullet(const ReepEngine::Vector3& startCenter, const ReepEngine::Vector3& center, float radius,
        const PlayerProjectileBoxSweep* playerBoxes, PlayerProjectileHit& hit, bool playerCanceled, float startFraction);
    void SetCombatState(StageCombatState* state) { combatState_ = state; }
    void EvaluateEvade(const ReepEngine::Vector3& previousPlayer, const ReepEngine::Vector3& player, float radius, bool active,
        float bulletStepFraction = 1.0f);
    size_t GetBulletCount() const;
    size_t GetActiveCount() const;
#ifdef USE_IMGUI
    float GetDefaultRadius() const { return defaultRadius_; }
    void CollectNormalBulletHitBoxes(std::vector<ReepEngine::ProjectileHitBox>& boxes) const;
#endif

private:
    bool UsesNormalBeamVisual() const;
    ReepEngine::ProjectileHitBox GetNormalBulletHitBox(const EnemyBullet& bullet, float fraction, bool beamBody) const;
    bool FindNormalBulletContact(const EnemyBullet& bullet, const PlayerProjectileBoxSweep& playerBoxes,
        float startFraction, PlayerProjectileHit& hit) const;
    void RemoveDeadBullets();
    void ApplyModelRotationOffsetToAllBullets();

    std::unique_ptr<ProjectileBeamVisual> normalBeamVisual_;
    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    StageCombatState* combatState_ = nullptr;
    uint64_t nextCombatLifetimeId_ = 0;
    ProjectileRailMotionAdapter* projectileRailMotionAdapter_ = nullptr;
    std::vector<std::unique_ptr<EnemyBullet>> bullets_;
    int selectedBulletIndex_ = -1;
    bool autoRemoveDeadBullets_ = true;
    ReepEngine::Vector3 defaultScale_{ 0.35f, 0.35f, 0.35f };
    ReepEngine::Vector3 defaultRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 defaultModelRotationOffset_{ 0.0f, 4.71238899f, 0.0f };
    float defaultRadius_ = 0.15f;
    bool showEnemyBulletRadius_ = false;
    bool useLightweightBulletVisual_ = false;
};
