#include "KrakenBodyBattle.h"

#include "KrakenChasePreview.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/GameState/StageCombatState.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/PlayerBulletManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
constexpr int kMaxHp = 80;
constexpr float kRiseSeconds = 1.30f;
constexpr float kRetreatSeconds = 0.95f;
constexpr float kVolleyInterval = 2.65f;
constexpr float kFirstVolleyDelay = 1.40f;
constexpr float kWindupSeconds = 0.65f;
constexpr float kBulletSpeed = 25.0f;
constexpr float kVolleyBulletLifetimeSeconds = 5.0f;
constexpr float kMinimumAimDistance = 0.001f;
constexpr float kVolleyAimLaneOffsets[]{-2.25f, 0.0f, 2.25f};
// 本体は一度だけ戦う。触手戦の連番と重ならない報酬IDを使う。
constexpr std::uint64_t kBodyDefeatId = std::uint64_t{1} << 63;

float Ease(float value) {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

ReepEngine::Vector3 Offset(const ReepEngine::Vector3& from, const ReepEngine::Matrix4x4& frame, float x, float y, float z) {
    return {from.x + x * frame.m[0][0] + y * frame.m[1][0] + z * frame.m[2][0],
        from.y + x * frame.m[0][1] + y * frame.m[1][1] + z * frame.m[2][1],
        from.z + x * frame.m[0][2] + y * frame.m[1][2] + z * frame.m[2][2]};
}

void FireVolley(EnemyBulletManager& shots, const ReepEngine::Matrix4x4& frame, const ReepEngine::Vector3& muzzle, const ReepEngine::Vector3& target) {
    // 通常敵弾と同じ判定を使い、中央の狙いに左右の弾を加える。
    for (const float lane : kVolleyAimLaneOffsets) {
        const auto aim = Offset(target, frame, lane, 0.0f, 0.0f);
        const ReepEngine::Vector3 delta{aim.x - muzzle.x, aim.y - muzzle.y, aim.z - muzzle.z};
        const float length = std::hypot(delta.x, delta.y, delta.z);
        if (length <= kMinimumAimDistance) continue;
        const ReepEngine::Vector3 direction{delta.x / length, delta.y / length, delta.z / length};
        const ReepEngine::Vector3 velocity{direction.x * kBulletSpeed, direction.y * kBulletSpeed, direction.z * kBulletSpeed};
        if (auto* bullet = shots.SpawnBullet(muzzle, velocity, EnemyBulletManager::HitShape::kBodyBox)) {
            bullet->SetLifeTime(kVolleyBulletLifetimeSeconds);
            shots.RecordProjectileShot(muzzle, aim, direction, velocity);
        }
    }
}
}

void KrakenBodyBattle::Start() {
    if (IsActive()) return;
    phase_ = Phase::kEmerging;
    hp_ = kMaxHp;
    phaseTime_ = swimTime_ = 0.0f;
    volleyTimer_ = kFirstVolleyDelay;
}

void KrakenBodyBattle::Update(float deltaTime, KrakenChasePreview& body, const RailShooterCameraRig& rail,
    const Player& player, PlayerBulletManager& shots, EnemyBulletManager& enemyShots,
    CombatEffectController& effects, StageCombatState& combat) {
    if (!IsActive() || IsComplete() || deltaTime <= 0.0f) return;
    phaseTime_ += deltaTime;
    swimTime_ += deltaTime;
    const auto& frame = rail.GetGameplayReferenceFrame();

    if (phase_ == Phase::kDefeated) {
        const float retreat = Ease(phaseTime_ / kRetreatSeconds);
        body.SetBattlePose(frame, Offset(defeatOrigin_, frame, 0.0f, -9.0f * retreat, 0.0f),
            swimTime_, 0.0f, 1.0f - retreat);
        return;
    }

    const float rise = phase_ == Phase::kEmerging ? Ease(phaseTime_ / kRiseSeconds) : 1.0f;
    const ReepEngine::Vector3 origin{frame.m[3][0], frame.m[3][1], frame.m[3][2]};
    // 揺れを加える前のレール基準を使い、プレイヤーの操縦でボスの位置を動かさない。
    center_ = Offset(origin, frame, 6.0f * std::sin(swimTime_ * 0.73f),
        std::lerp(-11.0f, 1.8f, rise) + 0.60f * std::sin(swimTime_ * 1.55f),
        34.0f + 3.0f * std::sin(swimTime_ * 0.49f));
    if (phase_ == Phase::kEmerging) {
        body.SetBattlePose(frame, center_, swimTime_, 0.0f, rise);
        if (phaseTime_ >= kRiseSeconds) phase_ = Phase::kFighting;
        return;
    }

    ReepEngine::Vector3 hit{};
    int damage = 0;
    while (shots.CheckHitAndKillFirstSphere(center_, kBodyRadius, &hit, &damage, nullptr, nullptr, nullptr)) {
        hp_ = (std::max)(0, hp_ - (std::max)(1, damage));
        effects.PlayPlayerBulletHitEnemy(hit, false, 1.25f);
        if (hp_ > 0) continue;
        phase_ = Phase::kDefeated;
        phaseTime_ = 0.0f;
        defeatOrigin_ = center_;
        effects.PlayEnemyDeathExplosion(center_);
        enemyShots.DeleteAllBullets();
        combat.RecordKrakenDefeat(kBodyDefeatId);
        return;
    }

    volleyTimer_ -= deltaTime;
    if (volleyTimer_ <= 0.0f) {
        const auto muzzle = Offset(center_, frame, 0.0f, -0.7f, -2.0f);
        FireVolley(enemyShots, frame, muzzle, player.GetWorldPosition());
        volleyTimer_ += kVolleyInterval;
    }
    const float windup = Ease(1.0f - volleyTimer_ / kWindupSeconds);
    body.SetBattlePose(frame, center_, swimTime_, windup, 1.0f);
}

bool KrakenBodyBattle::IsActive() const { return phase_ != Phase::kWaiting; }
bool KrakenBodyBattle::IsComplete() const { return phase_ == Phase::kDefeated && phaseTime_ >= kRetreatSeconds; }
float KrakenBodyBattle::GetHealthRate() const { return static_cast<float>(hp_) / kMaxHp; }

bool KrakenBodyBattle::TryGetTargetSphere(ReepEngine::Vector3& center, float& radius) const {
    if (phase_ != Phase::kFighting) return false;
    center = center_;
    radius = kBodyRadius;
    return true;
}
