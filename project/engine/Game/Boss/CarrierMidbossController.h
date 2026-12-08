#pragma once

#include "Engine/Game/Collision/ProjectileHitBox.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

class BeamBatchRenderer;
class Camera;
class CarrierCaptureSequence;
class CombatEffectController;
class DirectXCommon;
class EnemyBulletManager;
class EnemyWaveManager;
class LockedWingSmokePass;
class Model;
class Object3d;
class Object3dCommon;
class Player;
class PlayerBulletManager;
class PlayerEnemyBulletCollision;
class RailShooterCameraRig;
class SpriteCommon;
class SrvManager;

class CarrierMidbossController {
public:
    static constexpr char kWaveId[] = "wave_carrier";
    static constexpr char kBattleWaveId[] = "wave_carrier_battle";

    CarrierMidbossController();
    ~CarrierMidbossController();

    bool Initialize(Object3dCommon& objects, DirectXCommon& dx, SrvManager& srv, Camera& camera, SpriteCommon& sprites,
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
    Vector3 GetCaptureEmergenceOrigin() const;
    bool GetCaptureCloudOpening(Vector4& centerRadius, Vector4& directionStrength) const;
    void AdvanceCapture(float deltaTime);
    void UpdateCaptureVisuals(const Camera* followCamera);
    void ReleaseRailForKrakenChase();

    std::string_view GetHeldWaveId() const;
    float GetHealthDisplayRate() const;

private:
    enum class Phase { Waiting, Reveal, CloudLoop, PatrolEntry, Patrol, BattleApproach, Combat, Capture, Finished };
    enum class Attack { None, PursuitCannon, Burst, Sweep, HeavyBeam };
    enum class AttackCue { None, SweepAim, SweepBeam, HeavyAim, HeavyBeam };
    struct ChasePass;

    const ChasePass* GetChasePass() const;
    Attack SelectCombatAttack() const;

    void SetPhase(Phase phase);
    void UpdatePose();
    void UpdateHatches();
    void UpdateLaunches();
    void UpdateAttack(float deltaTime);
    void BeginAttack(Attack attack, const Vector3& muzzle);
    void FinishAttack(float recovery);
    void FireCannon(const Vector3& muzzle, const Vector3& target, Attack attack);
    void UpdateBurst(float age);
    void CaptureHeavyBeam(const Vector3& muzzle);
    void UpdateHeavyBeam(float age, float deltaTime);
    void DrawHeavyBeam() const;
    void CaptureSweepWarning(const Vector3& up);
    void UpdateSweep(const Vector3& muzzle, float elapsed, float deltaTime, bool wasFiring);
    Vector3 ResolveCannonTarget(const Vector3& muzzle) const;
    void DrawAttackCue() const;
    void UpdateHullHits();
    void SetRailHold(bool hold);
    Vector3 HullPoint(const Vector3& local) const;

    Object3dCommon* objects_ = nullptr;
    Camera* camera_ = nullptr;
    RailShooterCameraRig* rail_ = nullptr;
    EnemyWaveManager* waves_ = nullptr;
    EnemyBulletManager* enemyBullets_ = nullptr;
    PlayerBulletManager* playerBullets_ = nullptr;
    CombatEffectController* effects_ = nullptr;
    const Player* player_ = nullptr;
    std::unique_ptr<Object3d> hull_;
    std::array<std::unique_ptr<Object3d>, 6> hatches_;
    PlayerEnemyBulletCollision* playerCollision_ = nullptr;
    Model* hullModel_ = nullptr;
    std::array<Model*, 6> hatchModels_{};
    std::unique_ptr<BeamBatchRenderer> attackRenderer_;
    std::unique_ptr<LockedWingSmokePass> launchSmoke_;
    std::unique_ptr<LockedWingSmokePass> muzzleFlame_;
    std::unique_ptr<CarrierCaptureSequence> capture_;

    Phase phase_ = Phase::Waiting;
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
    Attack attack_ = Attack::None;
    Attack lastAttack_ = Attack::None;
    Attack lastBeam_ = Attack::None;
    int hp_ = 0;
    bool prepared_ = false;
    bool visible_ = false;
    bool railHeld_ = false;
    bool beamHit_ = false;
    bool heavyRightHalf_ = false;
    AttackCue attackCue_ = AttackCue::None;
    Vector3 cueOrigin_{};
    ProjectileHitBox sweepBox_{};
    ProjectileHitBox heavyBeamBox_{};
    Vector2 sweepWarningTop_{};
    Vector2 sweepWarningBottom_{};
    Vector3 position_{};
    Vector3 cannonTarget_{};
    Matrix4x4 hullRotation_{};
};
