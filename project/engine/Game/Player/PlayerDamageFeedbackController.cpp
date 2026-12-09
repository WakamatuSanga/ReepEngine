#include "Engine/Core/DebugUiWorkspace.h"
#include "PlayerDamageFeedbackController.h"
#include "BoostController.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"

#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Core/WinApp.h"
#include "Engine/Graphics/Sprite/Sprite.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include <cmath>

namespace {
    constexpr float kTwoPi = 6.28318530718f;
    constexpr int kDefaultMaxHp = 10;
    constexpr int kMinimumDamage = 1;
    constexpr float kMaxFeedbackStepSeconds = 1.0f / 10.0f;
    constexpr float kMinimumBlinkAlpha = 0.55f;
    constexpr float kBlinkAlphaRange = 0.45f;
    constexpr float kMinVisibleFlashAlpha = 0.001f;
    constexpr ReepEngine::Vector3 kDamageFlashTint{1.0f, 0.08f, 0.03f};

    float Clamp01(float value) {
        return std::clamp(value, 0.0f, 1.0f);
    }
}

PlayerDamageFeedbackController::PlayerDamageFeedbackController() : maxHp_(kDefaultMaxHp) {}

PlayerDamageFeedbackController::~PlayerDamageFeedbackController() = default;

void PlayerDamageFeedbackController::Initialize(
    ReepEngine::SpriteCommon* spriteCommon,
    Player* player,
    CombatEffectController* combatEffectController) {
    spriteCommon_ = spriteCommon;
    player_ = player;
    combatEffectController_ = combatEffectController;
    hp_ = maxHp_;

    if (spriteCommon_) {
        flashSprite_ = std::make_unique<ReepEngine::Sprite>();
        flashSprite_->Initialize(spriteCommon_);
        flashSprite_->SetTexture("resources/human/white.png");
        flashSprite_->SetPosition({ 0.0f, 0.0f });
        flashSprite_->SetSize({ static_cast<float>(ReepEngine::WinApp::kClientWidth), static_cast<float>(ReepEngine::WinApp::kClientHeight) });
        flashSprite_->SetColor({ kDamageFlashTint.x, kDamageFlashTint.y, kDamageFlashTint.z, 0.0f });
        flashSprite_->Update();
    }
    ApplyBlinkAlpha(1.0f);
    lastResult_ = "Initialized";
}

void PlayerDamageFeedbackController::Finalize() {
    deathSequence_ = nullptr;
    boost_ = nullptr;
    ApplyBlinkAlpha(1.0f);
    flashSprite_.reset();
    spriteCommon_ = nullptr;
    player_ = nullptr;
    combatEffectController_ = nullptr;
}

void PlayerDamageFeedbackController::Update(float unscaledDeltaTime) {
    const float dt = std::clamp(unscaledDeltaTime, 0.0f, kMaxFeedbackStepSeconds);
    blinkTimer_ += dt;

    if (invincibleTimer_ > 0.0f) {
        invincibleTimer_ = (std::max)(0.0f, invincibleTimer_ - dt);
    }
    if (damageFlashTimer_ > 0.0f) {
        damageFlashTimer_ = (std::max)(0.0f, damageFlashTimer_ - dt);
    }

    float blinkAlpha = 1.0f;
    if (enableDamageFeedback_ && (debugForceInvincible_ || invincibleTimer_ > 0.0f) && !IsDead()) {
        const float wave = std::sin(blinkTimer_ * blinkRate_ * kTwoPi) * 0.5f + 0.5f;
        blinkAlpha = kMinimumBlinkAlpha + kBlinkAlphaRange * wave;
    }
    ApplyBlinkAlpha(blinkAlpha);
}

void PlayerDamageFeedbackController::Draw() {
    if (!enableDamageFeedback_ || !flashSprite_ || damageFlashTimer_ <= 0.0f || damageFlashDuration_ <= 0.0f) {
        return;
    }

    const float t = Clamp01(damageFlashTimer_ / damageFlashDuration_);
    const float alpha = damageFlashAlpha_ * t * t;
    if (alpha <= kMinVisibleFlashAlpha) {
        return;
    }

    flashSprite_->SetPosition({ 0.0f, 0.0f });
    flashSprite_->SetSize({ static_cast<float>(ReepEngine::WinApp::kClientWidth), static_cast<float>(ReepEngine::WinApp::kClientHeight) });
    flashSprite_->SetColor({ kDamageFlashTint.x, kDamageFlashTint.y, kDamageFlashTint.z, alpha });
    flashSprite_->Update();
    flashSprite_->Draw();
}

void PlayerDamageFeedbackController::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(360.0f, 390.0f), ImGuiCond_FirstUseEver);
    if (!ReepEngine::debugUiWorkspace::BeginPanel("Player Damage Feedback Debug")) {
        ReepEngine::debugUiWorkspace::EndPanel();
        return;
    }

    ImGui::Checkbox("Enable Damage Feedback", &enableDamageFeedback_);
    ImGui::Checkbox("Damage Spark Enabled", &damageSparkEnabled_);
    ImGui::DragFloat("Blink Rate", &blinkRate_, 0.1f, 0.0f, 30.0f, "%.1f");
    ImGui::DragFloat("Damage Flash Duration", &damageFlashDuration_, 0.01f, 0.0f, 2.0f, "%.2f");
    ImGui::DragFloat("Damage Flash Alpha", &damageFlashAlpha_, 0.01f, 0.0f, 1.0f, "%.2f");

    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

void PlayerDamageFeedbackController::DrawPlayerStatusImGui() {
#ifdef USE_IMGUI
    ImGui::PushID("PlayerDamageFeedback");
    ImGui::Checkbox("デバッグ無敵 (Toggle Invincible)", &debugForceInvincible_);
    ImGui::Text("Player HP: %d / %d", hp_, maxHp_);
    ImGui::Text("無敵状態 (Debug / Damage): %s", IsInvincible() ? "true" : "false");
    ImGui::Text("Invincible Timer: %.2f", invincibleTimer_);
    ImGui::DragFloat("Invincible Duration", &invincibleDuration_, 0.01f, 0.0f, 5.0f, "%.2f");
    ImGui::Text("Last Damage Position: %.2f, %.2f, %.2f", lastDamagePosition_.x, lastDamagePosition_.y, lastDamagePosition_.z);
    ImGui::Text("Damage Feedback Count: %llu", static_cast<unsigned long long>(damageFeedbackCount_));
    ImGui::TextWrapped("Last Result: %s", lastResult_);

    if (ImGui::Button("Test Damage Feedback")) {
        const ReepEngine::Vector3 position = player_ ? player_->GetWorldPosition() : ReepEngine::Vector3{};
        ApplyDamage(position, 1);
    }
    ImGui::SameLine();
    if (ImGui::Button("Force Damage 1")) {
        const ReepEngine::Vector3 position = player_ ? player_->GetWorldPosition() : ReepEngine::Vector3{};
        ApplyDamage(position, 1, true);
    }
    if (ImGui::Button("Reset HP")) {
        ResetHp();
    }
    ImGui::PopID();
#endif
}

bool PlayerDamageFeedbackController::ApplyDamage(const ReepEngine::Vector3& position, int damage, bool ignoreInvincible) {
    if (!ignoreInvincible && IsInvincible()) {
        lastDamagePosition_ = position;
        lastResult_ = "Ignored: invincible";
        return false;
    }

    const bool wasAlive = hp_ > 0;
    const int damageAmount = (std::max)(kMinimumDamage, damage);
    hp_ = (std::max)(0, hp_ - damageAmount);
    invincibleTimer_ = (std::max)(0.0f, invincibleDuration_);
    lastDamagePosition_ = position;
    ++damageFeedbackCount_;
    if (!IsDead() || !deathSequence_) {
        TriggerDamageVisuals(position);
    } else {
        // Lethal damage uses the new persistent damage FX, not the ordinary
        // full-screen hit flash/ring which would mask the actual cloud probe.
        damageFlashTimer_ = 0;
    }
    lastResult_ = IsDead() ? "Damage applied: dead" : "Damage applied";
    if (wasAlive && IsDead() && deathSequence_) deathSequence_->StartDeathSequence();
    return true;
}

bool PlayerDamageFeedbackController::IsInvincible() const {
    return debugForceInvincible_ || invincibleTimer_ > 0.0f || (boost_ && boost_->IsEvadeActive());
}

void PlayerDamageFeedbackController::ResetHp() {
    hp_ = (std::max)(1, maxHp_);
    invincibleTimer_ = 0.0f;
    damageFlashTimer_ = 0.0f;
    debugForceInvincible_ = false;
    ApplyBlinkAlpha(1.0f);
    lastResult_ = "HP reset";
}

void PlayerDamageFeedbackController::ApplyBlinkAlpha(float alpha) {
    if (player_) {
        player_->SetDamageFeedbackAlpha(Clamp01(alpha));
    }
}

void PlayerDamageFeedbackController::TriggerDamageVisuals(const ReepEngine::Vector3& position) {
    if (!enableDamageFeedback_) {
        return;
    }

    damageFlashTimer_ = (std::max)(0.0f, damageFlashDuration_);
    blinkTimer_ = 0.0f;
    ApplyBlinkAlpha(kMinimumBlinkAlpha);
    if (damageSparkEnabled_ && combatEffectController_) {
        combatEffectController_->PlayEnemyBulletHitPlayer(position);
    }
}
