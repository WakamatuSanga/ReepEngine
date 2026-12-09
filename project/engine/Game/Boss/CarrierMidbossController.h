#pragma once

#include "Engine/Game/Collision/ProjectileHitBox.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace ReepEngine {
class BeamBatchRenderer;
class Camera;
}
class CarrierCaptureSequence;
class CombatEffectController;
namespace ReepEngine { class DirectXCommon; }
class EnemyBulletManager;
class EnemyWaveManager;
namespace ReepEngine {
class LockedWingSmokePass;
class Model;
class Object3d;
class Object3dCommon;
}
class Player;
class PlayerBulletManager;
class PlayerEnemyBulletCollision;
class RailShooterCameraRig;
namespace ReepEngine {
class SpriteCommon;
class SrvManager;
}

class CarrierMidbossController {
public:
    static constexpr char kWaveId[] = "wave_carrier";
    static constexpr char kBattleWaveId[] = "wave_carrier_battle";

    CarrierMidbossController();
    ~CarrierMidbossController();

    bool Initialize(ReepEngine::Object3dCommon& objects, ReepEngine::DirectXCommon& dx, ReepEngine::SrvManager& srv, ReepEngine::Camera& camera, ReepEngine::SpriteCommon& sprites,
        RailShooterCameraRig& rail, EnemyWaveManager& waves, EnemyBulletManager& enemyBullets,
        PlayerBulletManager& playerBullets, CombatEffectController& effects, const Player& player,
        PlayerEnemyBulletCollision& playerCollision);
    void Reset();
    void Update(float deltaTime, bool gameplayActive);
    void Draw() const;
    void DrawEffects() const;
    void DrawCaptureLetterbox() const;
    bool IsCaptureLetterboxActive() const;
    bool IsCaptureActive() const;
    bool ShowsCaptureAircraft() const;
    bool IsCaptureEmergenceDue() const;
    ReepEngine::Vector3 GetCaptureEmergenceOrigin() const;
    bool GetCaptureCloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const;
    void AdvanceCapture(float deltaTime);
    void UpdateCaptureVisuals(const ReepEngine::Camera* followCamera);
    void ReleaseRailForKrakenChase();

    std::string_view GetHeldWaveId() const;
    float GetHealthDisplayRate() const;

private:
    enum class Phase { kWaiting, kReveal, kCloudLoop, kPatrolEntry, kPatrol, kBattleApproach, kCombat, kCapture, kFinished };
    enum class Attack { kNone, kPursuitCannon, kBurst, kSweep, kHeavyBeam };
    enum class AttackCue { kNone, kSweepAim, kSweepBeam, kHeavyAim, kHeavyBeam };
    struct ChasePass;

    const ChasePass* GetChasePass() const;
    Attack SelectCombatAttack() const;

    void SetPhase(Phase phase);
    void UpdatePose();
    void UpdateHatches();
    void UpdateLaunches();
    void UpdateAttack(float deltaTime);
    void BeginAttack(Attack attack, const ReepEngine::Vector3& muzzle);
    void FinishAttack(float recovery);
    void FireCannon(const ReepEngine::Vector3& muzzle, const ReepEngine::Vector3& target, Attack attack);
    void UpdateBurst(float age);
    void CaptureHeavyBeam(const ReepEngine::Vector3& muzzle);
    void UpdateHeavyBeam(float age, float deltaTime);
    void DrawHeavyBeam() const;
    void CaptureSweepWarning(const ReepEngine::Vector3& up);
    void UpdateSweep(const ReepEngine::Vector3& muzzle, float elapsed, float deltaTime, bool wasFiring);
    ReepEngine::Vector3 ResolveCannonTarget(const ReepEngine::Vector3& muzzle) const;
    void DrawAttackCue() const;
    void UpdateHullHits();
    void SetRailHold(bool hold);
    ReepEngine::Vector3 HullPoint(const ReepEngine::Vector3& local) const;

    ReepEngine::Object3dCommon* objects_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    RailShooterCameraRig* rail_ = nullptr;
    EnemyWaveManager* waves_ = nullptr;
    EnemyBulletManager* enemyBullets_ = nullptr;
    PlayerBulletManager* playerBullets_ = nullptr;
    CombatEffectController* effects_ = nullptr;
    const Player* player_ = nullptr;
    std::unique_ptr<ReepEngine::Object3d> hull_;
    std::array<std::unique_ptr<ReepEngine::Object3d>, 6> hatches_;
    PlayerEnemyBulletCollision* playerCollision_ = nullptr;
    ReepEngine::Model* hullModel_ = nullptr;
    std::array<ReepEngine::Model*, 6> hatchModels_{};
    std::unique_ptr<ReepEngine::BeamBatchRenderer> attackRenderer_;
    std::unique_ptr<ReepEngine::LockedWingSmokePass> launchSmoke_;
    std::unique_ptr<ReepEngine::LockedWingSmokePass> muzzleFlame_;
    std::unique_ptr<CarrierCaptureSequence> capture_;

    Phase phase_ = Phase::kWaiting;
    std::uint64_t waveRevision_ = 0;
    float phaseTime_ = 0.0f;
    float patrolTimeAtBattleStart_ = 0.0f;
    float depth_ = 0.0f;
    float savedRailMultiplier_ = 1.0f;
    float cannonAimRailDistance_ = 0.0f;
    float nextAttackTime_ = 0.0f;
    float hullOpacity_ = 0.0f;
    std::size_t nextLaunch_ = 0;
    int burstRounds_ = 0;
    Attack attack_ = Attack::kNone;
    Attack lastAttack_ = Attack::kNone;
    Attack lastBeam_ = Attack::kNone;
    int hp_ = 0;
    bool prepared_ = false;
    bool visible_ = false;
    bool railHeld_ = false;
    bool beamHit_ = false;
    bool heavyRightHalf_ = false;
    AttackCue attackCue_ = AttackCue::kNone;
    ReepEngine::Vector3 cueOrigin_{};
    ReepEngine::ProjectileHitBox sweepBox_{};
    ReepEngine::ProjectileHitBox heavyBeamBox_{};
    ReepEngine::Vector2 sweepWarningTop_{};
    ReepEngine::Vector2 sweepWarningBottom_{};
    ReepEngine::Vector3 position_{};
    ReepEngine::Vector3 cannonTarget_{};
    ReepEngine::Matrix4x4 hullRotation_{};
};
