#include "StageCombatState.h"
#include "Engine/Game/Enemy/Enemy.h"
#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
constexpr float kMaxProgressPointsPerGameSecond = 100.0f;
constexpr float kMinNearMissRadiusScale = 1.05f;
constexpr float kMaxNearMissRadiusScale = 3.0f;
constexpr double kProgressRoundingTolerance = 0.000001;
}

StageCombatState::Tuning StageCombatState::tuning_{};

float StageCombatState::GetNearMissScale() { return tuning_.nearMissScale; }

void StageCombatState::ApplyTuning(Tuning next) {
    next.defeat = std::clamp(next.defeat, 0, kMaxScore);
    next.cancel = std::clamp(next.cancel, 0, kMaxScore);
    next.evade = std::clamp(next.evade, 0, kMaxScore);
    next.progressPerSecond = std::isfinite(next.progressPerSecond)
        ? std::clamp(next.progressPerSecond, 0.0f, kMaxProgressPointsPerGameSecond) : tuning_.progressPerSecond;
    next.nearMissScale = std::isfinite(next.nearMissScale)
        ? std::clamp(next.nearMissScale, kMinNearMissRadiusScale, kMaxNearMissRadiusScale) : tuning_.nearMissScale;
    tuning_ = next;
}

void StageCombatState::Initialize(PlayerBulletManager* bullets) { bullets_ = bullets; Reset(); }
void StageCombatState::Reset() { score_ = 0; defeatCount_ = 0; progressFraction_ = 0; lastKrakenSequence_ = 0; gameplayActive_ = false; paused_ = false; }
void StageCombatState::AddScore(uint64_t amount) {
    const auto room = static_cast<uint64_t>(kMaxScore - score_);
    score_ += static_cast<int>((std::min)(room, amount));
}
void StageCombatState::UpdateProgress(float seconds, bool enabled) {
    if (!enabled || !gameplayActive_ || !std::isfinite(seconds) || seconds <= 0) return;
    progressFraction_ += static_cast<double>(seconds) * tuning_.progressPerSecond;
    const double whole = std::floor(progressFraction_ + kProgressRoundingTolerance);
    if (whole >= 1) {
        AddScore(static_cast<uint64_t>((std::min)(whole, static_cast<double>(kMaxScore))));
        progressFraction_ = (std::max)(0.0, progressFraction_ - whole);
    }
}
void StageCombatState::DefeatReward() {
    ++defeatCount_;
    AddScore(static_cast<uint64_t>(tuning_.defeat));
    if (bullets_) bullets_->RecoverLockAmmo();
}
void StageCombatState::RecordEnemyDefeat(Enemy& enemy) {
    if (gameplayActive_ && enemy.TryClaimDefeatReward()) DefeatReward();
}
void StageCombatState::RecordKrakenDefeat(uint64_t sequence) {
    if (!gameplayActive_ || sequence == 0 || sequence <= lastKrakenSequence_) return;
    lastKrakenSequence_ = sequence; DefeatReward();
}
void StageCombatState::RecordBulletCancel(EnemyBullet& bullet) {
    if (gameplayActive_ && bullet.TryClaimScore()) AddScore(static_cast<uint64_t>(tuning_.cancel));
}
void StageCombatState::RecordEvade(EnemyBullet& bullet) {
    if (gameplayActive_ && bullet.TryClaimScore()) AddScore(static_cast<uint64_t>(tuning_.evade));
}
void StageCombatState::DrawImGui() {
#ifdef USE_IMGUI
    Tuning next = tuning_;
    ImGui::Text("スコア %0*d / %d、進行端数 %.3f", kScoreDisplayDigits, score_, kMaxScore, progressFraction_);
    constexpr Tuning kDefaultTuning{};
    ImGui::TextWrapped("仮値：敵撃破%d／実弾消去%d／回避接触・ニアミス%d／進行%g点/ゲーム秒",
        kDefaultTuning.defeat, kDefaultTuning.cancel, kDefaultTuning.evade, kDefaultTuning.progressPerSecond);
    bool edited = ImGui::DragInt("敵1体の撃破点", &next.defeat, 1, 0, kMaxScore);
    edited |= ImGui::DragInt("実際の敵弾消去点", &next.cancel, 1, 0, kMaxScore);
    edited |= ImGui::DragInt("回避成功点", &next.evade, 1, 0, kMaxScore);
    edited |= ImGui::DragFloat("通常進行の点/ゲーム秒", &next.progressPerSecond, .1f, 0, kMaxProgressPointsPerGameSecond);
    edited |= ImGui::SliderFloat("ニアミス外周倍率（被弾半径和）", &next.nearMissScale, kMinNearMissRadiusScale, kMaxNearMissRadiusScale);
    if (edited) {
        ApplyTuning(next);
    }
#endif
}
