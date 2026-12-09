#include "Engine/Core/DebugUiWorkspace.h"
#include "BoostController.h"
#include "FlightTuning.h"

#include "Engine/Game/Effect/PostEffectController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Player.h"
#include "Engine/Input/Input.h"
#include "MyGame.h"

#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
constexpr float kMinimumGaugeDurationSeconds = 0.001f;
constexpr float kBoostFinishToleranceSeconds = 0.000001f;
constexpr float kMaxCloudBoostExtraSpeed = 30.0f;
constexpr float kBoostEffectNdcMargin = 1.25f;
// 滑らかな立ち上がりの積分。開始・終了をまたぐフレームでも加速した区間だけを足す。
float IntegratedRamp(float time, float ramp) {
    const float t = std::clamp(time / ramp, 0.0f, 1.0f);
    return ramp * t * t * t * (1.0f - 0.5f * t) + (std::max)(0.0f, time - ramp);
}
}

class BoostController::Phase {
public:
    struct Transition {
        const Phase& next;
        bool clearActiveEffects = false;
    };

    virtual ~Phase() = default;
    virtual Transition Update(BoostController& boost, float realDt) const = 0;
    virtual float GaugeRate(const BoostController&) const { return 1.0f; }

    State Kind() const { return kind_; }
    const char* Name() const { return name_; }

    static const Phase& IdlePhase();
    static const Phase& BoostingPhase();
    static const Phase& CooldownPhase();

protected:
    Phase(State kind, const char* name) : kind_(kind), name_(name) {}

private:
    class Idle;
    class Boosting;
    class Cooldown;
    State kind_;
    const char* name_;
};

class BoostController::Phase::Boosting final : public Phase {
public:
    Boosting() : Phase(State::kBoosting, "Boosting") {}

    Transition Update(BoostController& boost, float realDt) const override {
        boost.PollBoostInput(false);
        return Advance(boost, realDt);
    }

    float GaugeRate(const BoostController& boost) const override {
        const float duration = (std::max)(boost.boostDuration_, kMinimumGaugeDurationSeconds);
        return 1.0f - Saturate(boost.boostTimer_ / duration);
    }

    static Transition Advance(BoostController& boost, float realDt) {
        const float begin = boost.boostTimer_;
        const float remaining = boost.boostDuration_ - begin;
        const bool finishes = realDt >= remaining - kBoostFinishToleranceSeconds;
        const float step = (std::min)(realDt, remaining);
        boost.boostTimer_ = finishes ? boost.boostDuration_ : begin + step;
        boost.boostFrameFraction_ = realDt > 0.0f ? step / realDt : 1.0f;

        const float ramp = (std::min)(FlightTuning::Get().boostRampSeconds, boost.boostDuration_ * 0.5f);
        const float brakeStart = boost.boostDuration_ - ramp;
        const auto integratedPower = [ramp, brakeStart](float time) {
            return IntegratedRamp(time, ramp) - IntegratedRamp(time - brakeStart, ramp);
        };
        const float end = boost.boostTimer_;
        boost.accelerationPower_ = SmoothStep((std::min)(end, boost.boostDuration_ - end) / ramp);
        if (realDt > 0.0f) {
            boost.frameAccelerationPower_ = Saturate((integratedPower(begin + step) - integratedPower(begin)) / realDt);
        }
        if (finishes) {
            boost.boostCooldownTimer_ = (std::max)(0.0f, boost.GetCooldownDuration() - (realDt - step));
            return {boost.boostCooldownTimer_ > 0.0f ? CooldownPhase() : IdlePhase(), true};
        }
        return {BoostingPhase()};
    }
};

class BoostController::Phase::Idle final : public Phase {
public:
    Idle() : Phase(State::kIdle, "Idle") {}

    Transition Update(BoostController& boost, float realDt) const override {
        if (!boost.PollBoostInput(boost.boostCooldownTimer_ <= 0.0f)) {
            return {*this};
        }
        boost.BeginBoost();
        return Boosting::Advance(boost, realDt);
    }
};

class BoostController::Phase::Cooldown final : public Phase {
public:
    Cooldown() : Phase(State::kCooldown, "Cooldown") {}

    Transition Update(BoostController& boost, float realDt) const override {
        boost.boostCooldownTimer_ = (std::max)(0.0f, boost.boostCooldownTimer_ - realDt);
        if (boost.boostCooldownTimer_ == 0.0f) {
            // The expiry frame accepts input and advances a new boost in the same update.
            return IdlePhase().Update(boost, realDt);
        }
        boost.PollBoostInput(false);
        return {*this};
    }

    float GaugeRate(const BoostController& boost) const override {
        const float duration = (std::max)(boost.GetCooldownDuration(), kMinimumGaugeDurationSeconds);
        return 1.0f - Saturate(boost.boostCooldownTimer_ / duration);
    }
};

const BoostController::Phase& BoostController::Phase::IdlePhase() {
    static const Idle kPhase;
    return kPhase;
}

const BoostController::Phase& BoostController::Phase::BoostingPhase() {
    static const Boosting kPhase;
    return kPhase;
}

const BoostController::Phase& BoostController::Phase::CooldownPhase() {
    static const Cooldown kPhase;
    return kPhase;
}

BoostController::BoostController() : phase_(&Phase::IdlePhase()) {}

BoostController::~BoostController() = default;

void BoostController::Initialize(ReepEngine::VolumetricCloudPass* cloudPass) {
    cloudPass_ = cloudPass;
    currentCloudBoostExtraSpeed_ = 0.0f;
    PushMultiplierToCloud();
}

void BoostController::SetPostEffectContext(Player* player, ReepEngine::Camera* camera, PostEffectController* postEffectController) {
    player_ = player;
    camera_ = camera;
    postEffectController_ = postEffectController;
}

void BoostController::Finalize() {
    ResetBoost();
    PushMultiplierToCloud();
    cloudPass_ = nullptr;
}

void BoostController::BeginFrame(float unscaledDeltaTime, bool ordinaryGameplay, float realDeltaTime) {
    const float realDt = (std::max)(0.0f, std::isfinite(realDeltaTime) && realDeltaTime >= 0.0f
        ? realDeltaTime : unscaledDeltaTime);
    lastInputTriggered_ = lastCanBoost_ = false;
    boostFrameFraction_ = frameAccelerationPower_ = 0.0f;
    if (!ordinaryGameplay || !enableBoost_) { Cancel(); return; }
    const Phase::Transition transition = phase_->Update(*this, realDt);
    phase_ = &transition.next;
    if (transition.clearActiveEffects) ClearActiveEffects();
}

bool BoostController::PollBoostInput(bool canStart) {
    ReepEngine::Input* input = MyGame::GetInstance()->GetInput();
    if (gameViewInputActive_ && input) {
        lastInputTriggered_ = input->TriggerKey(ResolveInputKey());
        lastCanBoost_ = canStart;
    }
    return lastInputTriggered_ && lastCanBoost_;
}

void BoostController::RefreshPresentation(float railAccelerationPower) {
    // 雲と排気などの強調は、このフレームで実際に加速できた場合にだけ出す。
    currentBoostPower_ = Saturate(railAccelerationPower);
    currentCloudBoostExtraSpeed_ = std::clamp(maxCloudBoostExtraSpeed_, 0.0f, kMaxCloudBoostExtraSpeed) * currentBoostPower_;
    PushMultiplierToCloud();
    UpdateBoostPostEffect();
}
void BoostController::Cancel() { ResetBoost(); PushMultiplierToCloud(); }

void BoostController::DrawImGui() {
#ifdef USE_IMGUI
    if (ReepEngine::debugUiWorkspace::BeginPanel("ブースト確認 (Boost Debug)")) {
        ImGui::Checkbox("ブーストを使う", &enableBoost_);
        int key = static_cast<int>(boostInputKey_);
        const char* keys[] = { "左Shift", "右Shift", "B" };
        if (ImGui::Combo("発動キー", &key, keys, IM_ARRAYSIZE(keys))) boostInputKey_ = static_cast<InputKey>(key);
        ImGui::Text("状態: %s / 実時間経過 %.2f / 前進加速強度 %.2f", GetStateName(), boostTimer_, currentBoostPower_);
        ImGui::Text("雲の基準 %.1f / 追加 %.1f / 実流速 %.1f", cloudPass_ ? cloudPass_->GetCloudBaseFlowSpeed() : 0,
            currentCloudBoostExtraSpeed_, cloudPass_ ? cloudPass_->GetCurrentCloudFlowSpeed() : 0);
        DrawEvadeSettingsImGui();
        ImGui::SliderFloat("雲Boost追加速度", &maxCloudBoostExtraSpeed_, 0, kMaxCloudBoostExtraSpeed);
        ImGui::Text("無敵時間と加減速の長さは飛行調整へ。");
        if (ImGui::Button("テスト発動")) {
            BeginBoost();
            phase_ = &Phase::BoostingPhase();
        }
        ImGui::SameLine(); if (ImGui::Button("中断")) Cancel();
    }
    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

void BoostController::DrawEvadeSettingsImGui() {
#ifdef USE_IMGUI
    ImGui::Text("回避キー: %s / %s / 待ち %.2f 実秒", GetInputKeyName(),
        IsEvadeActive() ? "回避中" : IsCoolingDown() ? "回復待ち" : "READY", GetCooldownRemaining());
    FlightTuning::DrawBoostCooldownImGui();
    ImGui::TextWrapped("再発動待ちは回避終了時に確定します。設定の保存・読み込みは飛行調整へ。");
#endif
}

BoostController::State BoostController::GetState() const {
    return phase_->Kind();
}

float BoostController::GetBoostGaugeRate() const {
    return phase_->GaugeRate(*this);
}

float BoostController::GetCooldownDuration() const {
    return FlightTuning::Get().boostCooldown;
}

void BoostController::BeginBoost() {
    boostDuration_ = FlightTuning::Get().boostDuration;
    boostTimer_ = 0.0f;
    boostCooldownTimer_ = 0.0f;
    currentBoostPower_ = 0.0f;
    ++boostCount_;
    inputBlockedReason_ = "Boost started";
}

void BoostController::ResetBoost() {
    phase_ = &Phase::IdlePhase();
    boostCooldownTimer_ = 0.0f;
    boostFrameFraction_ = frameAccelerationPower_ = 0.0f;
    ClearActiveEffects();
    inputBlockedReason_ = "Reset";
}

void BoostController::ClearActiveEffects() {
    accelerationPower_ = 0.0f;
    boostTimer_ = 0.0f;
    currentBoostPower_ = 0.0f;
    currentCloudBoostExtraSpeed_ = 0.0f;
    if (postEffectController_) postEffectController_->ClearBoostEffects();
    PushMultiplierToCloud();
}

void BoostController::UpdateBoostPostEffect() {
    if (!postEffectController_) {
        return;
    }
    float centerX = 0.5f;
    float centerY = 0.5f;
    const bool centerValid = ProjectPlayerToScreen(centerX, centerY);
    lastBoostEffectCenterX_ = centerX;
    lastBoostEffectCenterY_ = centerY;
    lastBoostEffectCenterValid_ = centerValid;
    postEffectController_->SetBoostPostEffectTarget(currentBoostPower_, centerX, centerY, centerValid);
}

bool BoostController::ProjectPlayerToScreen(float& outX, float& outY) const {
    outX = 0.5f;
    outY = 0.5f;
    if (!player_ || !camera_) {
        return false;
    }
    const ReepEngine::Vector3& p = player_->GetWorldPosition();
    const ReepEngine::Matrix4x4& vp = camera_->GetViewProjectionMatrix();
    const float clipX = p.x * vp.m[0][0] + p.y * vp.m[1][0] + p.z * vp.m[2][0] + vp.m[3][0];
    const float clipY = p.x * vp.m[0][1] + p.y * vp.m[1][1] + p.z * vp.m[2][1] + vp.m[3][1];
    const float clipW = p.x * vp.m[0][3] + p.y * vp.m[1][3] + p.z * vp.m[2][3] + vp.m[3][3];
    if (clipW <= 0.0001f || !std::isfinite(clipW)) {
        return false;
    }
    const float ndcX = clipX / clipW;
    const float ndcY = clipY / clipW;
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY)) {
        return false;
    }
    outX = std::clamp(ndcX * 0.5f + 0.5f, 0.0f, 1.0f);
    outY = std::clamp(-ndcY * 0.5f + 0.5f, 0.0f, 1.0f);
    return ndcX >= -kBoostEffectNdcMargin && ndcX <= kBoostEffectNdcMargin &&
        ndcY >= -kBoostEffectNdcMargin && ndcY <= kBoostEffectNdcMargin;
}

void BoostController::PushMultiplierToCloud() {
    if (cloudPass_) {
        cloudPass_->SetExternalBoostExtraFlowSpeed(currentCloudBoostExtraSpeed_);
    }
}

unsigned char BoostController::ResolveInputKey() const {
    switch (boostInputKey_) {
    case InputKey::kRightShift:
        return DIK_RSHIFT;
    case InputKey::kB:
        return DIK_B;
    case InputKey::kLeftShift:
    default:
        return DIK_LSHIFT;
    }
}

const char* BoostController::GetStateName() const {
    return phase_->Name();
}

const char* BoostController::GetInputKeyName() const {
    switch (boostInputKey_) {
    case InputKey::kRightShift:
        return "Right Shift";
    case InputKey::kB:
        return "B";
    case InputKey::kLeftShift:
    default:
        return "Left Shift";
    }
}

float BoostController::SmoothStep(float value) {
    const float t = Saturate(value);
    return t * t * (3.0f - 2.0f * t);
}

float BoostController::Saturate(float value) {
    if (!std::isfinite(value)) {
        return 0.0f;
    }
    return std::clamp(value, 0.0f, 1.0f);
}

