#include "Engine/Core/DebugUiWorkspace.h"
#include "Engine/Math/Matrix4x4.h"
#include "EnemyAttackController.h"
#include "Enemy.h"
#include "EnemyBulletManager.h"
#include "EnemyManager.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Graphics/Camera/Camera.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    constexpr float kMinVectorLength = 0.00001f;
    constexpr float kDefaultBulletSpeed = 9.0f;
    constexpr float kMaxAttackUpdateSeconds = 1.0f / 15.0f;

    ReepEngine::Vector3 SubtractVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    }

    ReepEngine::Vector3 ScaleVector3(const ReepEngine::Vector3& value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    float Length(const ReepEngine::Vector3& value) {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
        const float length = Length(value);
        if (length <= kMinVectorLength || !std::isfinite(length)) {
            return fallback;
        }
        return { value.x / length, value.y / length, value.z / length };
    }

    std::string ToLowerCopy(std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
            });
        return value;
    }
}

EnemyAttackController::EnemyAttackController() : bulletSpeed_(kDefaultBulletSpeed) {}

EnemyAttackController::~EnemyAttackController() = default;

void EnemyAttackController::Initialize(
    EnemyManager* enemyManager,
    EnemyBulletManager* bulletManager,
    Player* player,
    PlayerDeathSequenceController* deathSequence,
    const ReepEngine::Camera* camera) {
    enemyManager_ = enemyManager;
    bulletManager_ = bulletManager;
    player_ = player;
    deathSequence_ = deathSequence;
    camera_ = camera;
    fireTimer_ = 0.0f;
    firedBulletCount_ = 0;
    blockedAttackCount_ = 0;
    lastBlockedReason_ = "Initialized";
}

void EnemyAttackController::Finalize() {
    enemyManager_ = nullptr;
    bulletManager_ = nullptr;
    player_ = nullptr;
    deathSequence_ = nullptr;
    camera_ = nullptr;
    railRig_ = nullptr;
}

void EnemyAttackController::Update(float deltaTime) {
    lastBlockedReason_ = "None";
    if (!enableShooting_) {
        lastBlockedReason_ = "Shooting disabled";
        return;
    }
    if (!enemyManager_ || !bulletManager_ || !player_) {
        lastBlockedReason_ = "Missing dependency";
        return;
    }
    if (deathSequence_ && deathSequence_->IsActiveOrFinished()) {
        lastBlockedReason_ = "Death sequence active";
        return;
    }

    const float safeDeltaTime = std::clamp(deltaTime, 0.0f, kMaxAttackUpdateSeconds);
    fireTimer_ += safeDeltaTime;
    const bool groupShotDue = fireTimer_ >= fireInterval_;
    if (groupShotDue) fireTimer_ = 0.0f;
    ProcessEnemyShots(safeDeltaTime, groupShotDue, false);
}

void EnemyAttackController::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(380.0f, 320.0f), ImGuiCond_FirstUseEver);
    if (!ReepEngine::debugUiWorkspace::BeginPanel("敵攻撃確認 (Enemy Attack Debug)")) {
        ReepEngine::debugUiWorkspace::EndPanel();
        return;
    }

    ImGui::Checkbox("Enable Shooting", &enableShooting_);
    ImGui::Checkbox("Enemy Attack Visible Gate", &enableOffscreenAttackGate_);
    ImGui::DragFloat("Fire Interval", &fireInterval_, 0.05f, 0.05f, 20.0f, "%.2f");
    ImGui::DragFloat("Bullet Speed", &bulletSpeed_, 0.05f, 0.0f, 100.0f, "%.2f");
    ImGui::SliderFloat("Gate NDC Limit X", &screenGateNdcLimitX_, 1.0f, 2.0f, "%.2f");
    ImGui::SliderFloat("Gate NDC Limit Y", &screenGateNdcLimitY_, 1.0f, 2.0f, "%.2f");
    ImGui::Text("Fire Timer: %.2f", fireTimer_);
    ImGui::Text("Fired Bullet Count: %llu", static_cast<unsigned long long>(firedBulletCount_));
    ImGui::Text("Offscreen Attack Block Count: %llu", static_cast<unsigned long long>(blockedAttackCount_));
    ImGui::Text("Last Shooter Count: %d", lastShooterCount_);
    ImGui::Text("Last Target: %.2f, %.2f, %.2f", lastTargetPosition_.x, lastTargetPosition_.y, lastTargetPosition_.z);
    ImGui::Text("Last Direction: %.2f, %.2f, %.2f", lastFireDirection_.x, lastFireDirection_.y, lastFireDirection_.z);
    ImGui::TextWrapped("Last Blocked Enemy: %s / %s", lastBlockedEnemyId_.c_str(), lastBlockedEnemyType_.c_str());
    ImGui::TextWrapped("Blocked Reason: %s", lastBlockedReason_.c_str());
    if (ImGui::Button("Fire Once")) {
        FireFromActiveEnemies();
    }

    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

void EnemyAttackController::FireFromActiveEnemies() {
    ProcessEnemyShots(0.0f, true, true);
}

void EnemyAttackController::ProcessEnemyShots(float deltaTime, bool groupShotDue, bool force) {
    if (!enemyManager_ || !bulletManager_ || !player_) {
        lastBlockedReason_ = "Missing dependency";
        return;
    }

    const auto enemies = enemyManager_->GetActiveEnemiesForCombat();
    if (groupShotDue) lastShooterCount_ = 0;
    if (enemies.empty()) {
        if (groupShotDue) lastBlockedReason_ = "No active enemies";
        return;
    }

    int shooterCount = 0;
    bool attemptedShot = false;
    for (Enemy* enemy : enemies) {
        if (!enemy || !enemy->CanAttack()) {
            continue;
        }
        if (!force && !enemy->AdvanceShotTiming(deltaTime, groupShotDue, fireInterval_)) continue;
        if (IsExternalAttackEnemy(*enemy)) {
            lastBlockedReason_ = "External attack pattern";
            lastBlockedEnemyId_ = enemy->GetEnemyId();
            lastBlockedEnemyType_ = enemy->GetEnemyType();
            continue;
        }
        attemptedShot = true;

        std::string blockReason;
        if (!IsEnemyAllowedToAttack(*enemy, blockReason)) {
            ++blockedAttackCount_;
            lastBlockedReason_ = blockReason;
            lastBlockedEnemyId_ = enemy->GetEnemyId();
            lastBlockedEnemyType_ = enemy->GetEnemyType();
            continue;
        }

        const ReepEngine::Vector3 enemyPosition = enemy->GetShotOrigin();
        lastTargetPosition_ = ResolveShotTarget(enemyPosition);
        const ReepEngine::Vector3 direction = Normalize(SubtractVector3(lastTargetPosition_, enemyPosition), { 0.0f, 0.0f, -1.0f });
        const ReepEngine::Vector3 velocity = ScaleVector3(direction, bulletSpeed_);
        lastFireDirection_ = direction;
        if (bulletManager_->SpawnBullet(enemyPosition, velocity, EnemyBulletManager::HitShape::kBodyBox)) {
            bulletManager_->RecordProjectileShot(
                enemyPosition, lastTargetPosition_, direction, velocity);
            ++firedBulletCount_;
            ++shooterCount;
        }
    }
    if (attemptedShot) lastShooterCount_ = shooterCount;
}

ReepEngine::Vector3 EnemyAttackController::ResolveShotTarget(const ReepEngine::Vector3& muzzle) const {
    const auto currentPosition = player_->GetWorldPosition();
    if (!railRig_ || !railRig_->UsesGameplayComposition() || !std::isfinite(bulletSpeed_) || bulletSpeed_ <= 0.0f) {
        return currentPosition;
    }

    const auto railFrame = railRig_->GetProjectileRailFrame();
    const float railSpeed = railFrame.valid && railFrame.running ? railRig_->GetEffectiveRailSpeed() : 0.0f;
    const auto currentRail = railSpeed > 0.0f ? railRig_->SampleSceneryFrame(railFrame.railDistance) : ReepEngine::Matrix4x4{};
    constexpr float kSteeringLeadLimit = 0.95f;
    const auto predict = [&](float time) {
        // Predict held input only up to the screen limits, then carry it along the unshaken rail.
        const auto point = player_->PredictSteadyMovementPosition((std::min)(time, kSteeringLeadLimit));
        if (railSpeed <= 0.0f) return point;
        const auto futureRail = railRig_->SampleSceneryFrame(railFrame.railDistance + railSpeed * time);
        const ReepEngine::Vector3 relative = SubtractVector3(point, {currentRail.m[3][0], currentRail.m[3][1], currentRail.m[3][2]});
        ReepEngine::Vector3 position{futureRail.m[3][0], futureRail.m[3][1], futureRail.m[3][2]};
        for (int axis = 0; axis < 3; ++axis) {
            const float local = relative.x * currentRail.m[axis][0] + relative.y * currentRail.m[axis][1]
                + relative.z * currentRail.m[axis][2];
            position.x += local * futureRail.m[axis][0];
            position.y += local * futureRail.m[axis][1];
            position.z += local * futureRail.m[axis][2];
        }
        return position;
    };
    const auto canReach = [&](float time) {
        return Length(SubtractVector3(predict(time), muzzle)) <= bulletSpeed_ * time;
    };

    // Find the first crossing. On a moving rail the ship can pass the shot's reach again.
    constexpr float kStep = 1.0f / 12.0f;
    constexpr int kSamples = 36;
    for (int sample = 1; sample <= kSamples; ++sample) {
        float late = sample * kStep;
        if (!canReach(late)) continue;
        float early = (sample - 1) * kStep;
        constexpr int kInterceptRefinementSteps = 10;
        for (int iteration = 0; iteration < kInterceptRefinementSteps; ++iteration) {
            const float middle = 0.5f * (early + late);
            if (canReach(middle)) late = middle;
            else early = middle;
        }
        return predict(late);
    }
    return currentPosition;
}

bool EnemyAttackController::IsEnemyAllowedToAttack(const Enemy& enemy, std::string& reason) const {
    if (!enableOffscreenAttackGate_) {
        return true;
    }
    if (!camera_) {
        reason = "Camera missing for visible gate";
        return true;
    }

    const ReepEngine::Vector4 clip = ReepEngine::matrixMath::TransformPoint(enemy.GetPosition(), camera_->GetViewProjectionMatrix());
    if (clip.w <= 0.0001f || !std::isfinite(clip.w)) {
        reason = "behind camera";
        return false;
    }

    const float invW = 1.0f / clip.w;
    const float ndcX = clip.x * invW;
    const float ndcY = clip.y * invW;
    const float ndcZ = clip.z * invW;
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY) || !std::isfinite(ndcZ)) {
        reason = "invalid camera projection";
        return false;
    }
    if (ndcZ < -0.05f || ndcZ > 1.25f) {
        reason = "outside depth clip";
        return false;
    }
    if (std::fabs(ndcX) > (std::max)(1.0f, screenGateNdcLimitX_)) {
        reason = "outside screen X";
        return false;
    }
    if (std::fabs(ndcY) > (std::max)(1.0f, screenGateNdcLimitY_)) {
        reason = "outside screen Y";
        return false;
    }
    return true;
}

bool EnemyAttackController::IsExternalAttackEnemy(const Enemy& enemy) const {
    const std::string type = ToLowerCopy(enemy.GetEnemyType());
    return type.find("laser") != std::string::npos || type.find("telegraph") != std::string::npos;
}
