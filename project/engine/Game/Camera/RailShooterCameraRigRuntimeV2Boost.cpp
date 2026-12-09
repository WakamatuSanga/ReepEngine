#include "RailShooterCameraRig.h"

#include "Engine/Game/Player/BoostController.h"
#include "Engine/Game/Player/Player.h"

#include <algorithm>

void RailShooterCameraRig::SetRuntimeContext(
    Player* player, BoostController* boostController, bool gameModeActive,
    bool presentationOverrideActive, bool suppressPlayerAttitude) {
    if (presentationOverrideActive_ != presentationOverrideActive) ResetGameplayInputHistory(false);
    player_ = player;
    boostController_ = boostController;
    if (presentationOverrideActive_ && !presentationOverrideActive) presentationReturnActive_ = true;
    if (presentationOverrideActive) presentationReturnActive_ = false;
    presentationOverrideActive_ = presentationOverrideActive;
    if (player_) {
        player_->SetNormalFlightPresentation(gameModeActive && camera_,
            suppressPlayerAttitude);
        player_->SetFlightEffectsActive(gameModeActive && camera_ &&
            !presentationOverrideActive_ && !presentationReturnActive_);
    }
    boostControllerActive_ = boostController_ != nullptr;
    if (!runtimeContextInitialized_) {
        gameModeActive_ = gameModeActive;
        runtimeContextInitialized_ = true;
        return;
    }
    if (gameModeActive == gameModeActive_) return;

    InvalidateProjectileRailContinuity();
    if (gameplayStartRailActive_) {
        gameplayStartRailAttempted_ = false;
        StartConfiguredGameplayRail();
    }
    gameModeActive_ = gameModeActive;
    ResetGameplayInputHistory();
    playerFollowInitialized_ = false;
    presentationReturnActive_ = false;
    // Non-stage camera previews retain their logical basis across mode switches.
    ClearRuntimeV2ForceTests();
    ResetBoostRailSpeedState();
    hasPreviousRailForward_ = false;
    hasSmoothedForward_ = false;
    if (gameModeActive_) {
        pendingGameModePoseSync_ = true;
        targetRailSpeedMultiplier_ = boostController_ && boostController_->IsBoosting()
            ? boostRailSpeedMultiplier_ : 1.0f;
    } else {
        pendingGameModePoseSync_ = false;
        if (gameplayStartRailActive_) effectiveRailSpeed_ = 0.0f;
    }
}

void RailShooterCameraRig::UpdateBoostRailSpeed(float deltaTime, bool advancing) {
    boostRailSpeedMultiplier_ = std::clamp(boostRailSpeedMultiplier_, kMinBoostRailMultiplier, kMaxBoostRailMultiplier);
    boostControllerActive_ = boostController_ != nullptr;
    const float normalSpeed = GetUnboostedRailSpeed();
    const bool canAccelerate = advancing && normalSpeed > 0.0f && deltaTime > 0.0f;
    float endPower = 0.0f;
    float framePower = 0.0f;
    if (canAccelerate && !forceBoostRailSpeedOff_) {
        endPower = forceBoostRailSpeed_ ? 1.0f : boostController_ ? boostController_->GetAccelerationPower() : 0.0f;
        framePower = forceBoostRailSpeed_ ? 1.0f : boostController_ ? boostController_->GetFrameAccelerationPower() : 0.0f;
    }
    boostStateActive_ = endPower > 0.0f || framePower > 0.0f;
    targetRailSpeedMultiplier_ = boostStateActive_ ? boostRailSpeedMultiplier_ : 1.0f;
    const float extraScale = boostRailSpeedMultiplier_ - 1.0f;
    currentRailSpeedMultiplier_ = 1.0f + extraScale * endPower;
    effectiveRailSpeed_ = normalSpeed * currentRailSpeedMultiplier_;

    // 自機とカメラが使う距離に、無敵区間内の加速分だけを加える。
    const float normalAdvance = advancing ? normalSpeed * deltaTime : 0.0f;
    lastBoostRailAdvance_ = normalAdvance * extraScale * framePower;
    lastRailAdvance_ = normalAdvance + lastBoostRailAdvance_;
    constexpr float kExtraRailSpeedForFullEffects = 0.50f;
    appliedBoostPower_ = std::clamp(extraScale * endPower / kExtraRailSpeedForFullEffects, 0.0f, 1.0f);
    if (lastBoostRailAdvance_ > 0.0f) ++boostMultiplierApplyCount_;
    boostDoubleApplicationDetected_ = false;
}

void RailShooterCameraRig::ResetBoostRailSpeedState() {
    currentRailSpeedMultiplier_ = 1.0f;
    targetRailSpeedMultiplier_ = 1.0f;
    effectiveRailSpeed_ = railSpeed_ * existingRailSpeedScale_ *
        externalEncounterRailSpeedMultiplier_;
    lastRailAdvance_ = lastBoostRailAdvance_ = appliedBoostPower_ = 0.0f;
    boostStateActive_ = false;
    boostDoubleApplicationDetected_ = false;
}

void RailShooterCameraRig::ClearRuntimeV2ForceTests() {
    forceLegacyForward_ = false;
    forceRuntimeV2Forward_ = false;
    forceBoostRailSpeed_ = false;
    forceBoostRailSpeedOff_ = false;
}
