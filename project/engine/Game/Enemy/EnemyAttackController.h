#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <string>

namespace ReepEngine { class Camera; }
class Enemy;
class EnemyBulletManager;
class EnemyManager;
class Player;
class PlayerDeathSequenceController;
class RailShooterCameraRig;

class EnemyAttackController {
public:
    EnemyAttackController();
    ~EnemyAttackController();

    void Initialize(
        EnemyManager* enemyManager,
        EnemyBulletManager* bulletManager,
        Player* player,
        PlayerDeathSequenceController* deathSequence,
        const ReepEngine::Camera* camera);
    void Finalize();
    void Update(float deltaTime);
    void DrawImGui();
    void SetRailRig(const RailShooterCameraRig* railRig) { railRig_ = railRig; }

private:
    void FireFromActiveEnemies();
    void ProcessEnemyShots(float deltaTime, bool groupShotDue, bool force);
    ReepEngine::Vector3 ResolveShotTarget(const ReepEngine::Vector3& muzzle) const;
    bool IsEnemyAllowedToAttack(const Enemy& enemy, std::string& reason) const;
    bool IsExternalAttackEnemy(const Enemy& enemy) const;

    EnemyManager* enemyManager_ = nullptr;
    EnemyBulletManager* bulletManager_ = nullptr;
    Player* player_ = nullptr;
    PlayerDeathSequenceController* deathSequence_ = nullptr;
    const ReepEngine::Camera* camera_ = nullptr;
    const RailShooterCameraRig* railRig_ = nullptr;

    bool enableShooting_ = true;
    bool enableOffscreenAttackGate_ = true;
    float fireInterval_ = 1.5f;
    float bulletSpeed_;
    float screenGateNdcLimitX_ = 1.2f;
    float screenGateNdcLimitY_ = 1.2f;
    float fireTimer_ = 0.0f;
    uint64_t firedBulletCount_ = 0;
    uint64_t blockedAttackCount_ = 0;
    ReepEngine::Vector3 lastTargetPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastFireDirection_{ 0.0f, 0.0f, 1.0f };
    int lastShooterCount_ = 0;
    std::string lastBlockedEnemyId_ = "(none)";
    std::string lastBlockedEnemyType_ = "(none)";
    std::string lastBlockedReason_ = "Not updated";
};
