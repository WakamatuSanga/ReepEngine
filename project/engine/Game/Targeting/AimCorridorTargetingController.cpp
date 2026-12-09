#include "AimCorridorTargetingController.h"

#include "AimCorridorTargetMarkerRenderer.h"
#include "Engine/Game/Targeting/PlayerLockOnTargetProvider.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"

#include <algorithm>
#include <cmath>

AimCorridorTargetingController::~AimCorridorTargetingController() = default;

bool AimCorridorTargetingController::Initialize(
    ReepEngine::DirectXCommon* dxCommon,
    const PlayerLockOnTargetProvider* targetProvider,
    ReepEngine::Camera* camera,
    AimCorridorVisualController* visualController) {
    Finalize();
    dxCommon_ = dxCommon;
    targetProvider_ = targetProvider;
    camera_ = camera;
    visualController_ = visualController;
    initialized_ = dxCommon_ && targetProvider_ && camera_ && visualController_;
    if (!initialized_) {
        return false;
    }
    markerRenderer_ = std::make_unique<AimCorridorTargetMarkerRenderer>();
    markerRenderer_->Initialize(dxCommon_, camera_);
    Reset();
    return true;
}

void AimCorridorTargetingController::Finalize() {
    Reset();
    if (markerRenderer_) {
        markerRenderer_->Finalize();
    }
    markerRenderer_.reset();
    targetSnapshots_.clear();
    projectedTargets_.clear();
    krakenNaturalLockDiagnostics_.clear();
    visualController_ = nullptr;
    mouseAimViewport_ = nullptr;
    mouseAcquisitionActive_ = false;
    camera_ = nullptr;
    targetProvider_ = nullptr;
    dxCommon_ = nullptr;
    initialized_ = false;
}

void AimCorridorTargetingController::Reset() {
    heldLocks_.clear();
    candidateTargetId_.clear();
    lockedTargetId_.clear();
    bestCandidateId_.clear();
    currentTarget_ = {};
    currentTargetValid_ = false;
    lockedTargetWorldPosition_ = {};
    lockedTargetAimPosition_ = {};
    SetLockState(AimLockState::kNone);
    currentCandidateScore_ = 0.0f;
    bestCandidateScore_ = 0.0f;
    lockElapsed_ = 0.0f;
    lockProgress_ = 0.0f;
    targetHoldElapsed_ = 0.0f;
    breakGraceElapsed_ = 0.0f;
    lockedHoldElapsed_ = 0.0f;
    candidateCount_ = 0;
    lockCompletedCount_ = 0;
    lockBreakCount_ = 0;
    krakenAcquireResetCount_ = 0;
    krakenCandidateSwitchCount_ = 0;
    krakenImmediateUnlockCount_ = 0;
    lastKrakenUnlockReason_ = "なし";
    visibleRect_ = {};
    softRect_ = {};
    targetSnapshots_.clear();
    projectedTargets_.clear();
    krakenNaturalLockDiagnostics_.clear();
    lastSwitchReason_ = "状態をリセット";
    debugForcedState_ = -1;
    if (markerRenderer_) {
        markerRenderer_->Reset();
    }
    if (visualController_) {
        visualController_->SetTargetingVisualState(
            AimCorridorVisualController::AimReticleVisualState::kNormal, 0.0f);
        visualController_->UpdateMouseLockRings({}, false, 0.0f, 0.0f);
    }
}

void AimCorridorTargetingController::SetMouseAimViewport(const ReepEngine::GameViewport* viewport, bool acquisitionActive) {
    if ((mouseAimViewport_ != nullptr) != (viewport != nullptr)) {
        ClearTarget(false, "照準モード切替");
    }
    mouseAimViewport_ = viewport;
    mouseAcquisitionActive_ = viewport && acquisitionActive;
}

void AimCorridorTargetingController::SetGameModeActive(bool active) {
    if (gameModeActive_ == active) {
        return;
    }
    Reset();
    gameModeActive_ = active;
}

void AimCorridorTargetingController::SetPlayerAlive(bool alive) {
    if (playerAlive_ == alive) {
        return;
    }
    Reset();
    playerAlive_ = alive;
}

void AimCorridorTargetingController::Update(float scaledDeltaTime, float unscaledDeltaTime) {
    const float safeScaledDeltaTime = std::clamp(
        std::isfinite(scaledDeltaTime) ? scaledDeltaTime : 0.0f, 0.0f, 0.1f);
    const float safeUnscaledDeltaTime = std::clamp(
        std::isfinite(unscaledDeltaTime) ? unscaledDeltaTime : 0.0f, 0.0f, 0.1f);
    ClampParameters();

    const bool canTarget = initialized_ && enabled_ && gameModeActive_ && playerAlive_ && lockAmmoAvailable_
        && targetProvider_ && camera_ && visualController_
        && visualController_->IsVisible() && visualController_->IsGameModeActive();
    if (!canTarget) {
        heldLocks_.clear();
        if (HasCandidate() || HasLockedTarget()) {
            ClearTarget(false, "照準機能が無効");
        }
        projectedTargets_.clear();
        visibleRect_ = {};
        softRect_ = {};
        candidateCount_ = 0;
        currentTargetValid_ = false;
        PublishVisualState(safeUnscaledDeltaTime);
        return;
    }

    ProjectTargets();
    if (!visibleRect_.valid) {
        heldLocks_.clear();
        ClearTarget(false, "メイン照準矩形が無効");
    } else {
        UpdateSelection(safeScaledDeltaTime);
        UpdateHeldLocks();
    }
    PublishVisualState(safeUnscaledDeltaTime);
}

bool AimCorridorTargetingController::TryGetLockedTargetSnapshot(
    PlayerLockOnTargetSnapshot& outSnapshot) const {
    outSnapshot = {};
    if (!targetProvider_ || !HasLockedTarget()) {
        return false;
    }
    return targetProvider_->TryGetTargetSnapshot(lockedTargetId_, outSnapshot);
}

void AimCorridorTargetingController::Draw() {
    if (markerRenderer_) {
        markerRenderer_->Draw();
    }
    for (const HeldLock& lock : heldLocks_) {
        if (mouseAimViewport_ && HasLockedTarget() && lock.targetId == lockedTargetId_) continue;
        lock.marker->Draw();
    }
}

bool AimCorridorTargetingController::IsTargetHeld(const std::string& targetId) const {
    return std::any_of(heldLocks_.begin(), heldLocks_.end(), [&](const HeldLock& lock) {
        return lock.targetId == targetId;
    });
}

void AimCorridorTargetingController::UpdateHeldLocks() {
    // Keep completed locks while aiming at the next target. Invalid/dead targets
    // still disappear through the existing projection and provider checks.
    std::erase_if(heldLocks_, [&](const HeldLock& lock) {
        return FindProjectedTarget(lock.targetId) == nullptr;
    });
    if (HasLockedTarget() && !IsTargetHeld(lockedTargetId_)) {
        HeldLock lock;
        lock.targetId = lockedTargetId_;
        lock.marker = std::make_unique<AimCorridorTargetMarkerRenderer>();
        lock.marker->Initialize(dxCommon_, camera_);
        heldLocks_.push_back(std::move(lock));
    }
}

std::vector<PlayerLockOnTargetSnapshot>
AimCorridorTargetingController::GetLockedTargetSnapshots() const {
    std::vector<PlayerLockOnTargetSnapshot> result;
    if (!targetProvider_ || !gameModeActive_ || !playerAlive_ || !enabled_) {
        return result;
    }
    for (const HeldLock& lock : heldLocks_) {
        PlayerLockOnTargetSnapshot target{};
        if (FindProjectedTarget(lock.targetId)
            && targetProvider_->TryGetTargetSnapshot(lock.targetId, target)
            && target.valid && target.alive && target.targetable) {
            result.push_back(std::move(target));
        }
    }
    return result;
}

void AimCorridorTargetingController::ReleaseFiredTarget(const std::string& targetId) {
    std::erase_if(heldLocks_, [&](const HeldLock& lock) {
        return lock.targetId == targetId;
    });
    if (candidateTargetId_ == targetId) {
        ClearTarget(false, "ミサイル発射後にロック解除");
    }
}

void AimCorridorTargetingController::ClampParameters() {
    softAssistScale_ = std::clamp(softAssistScale_, kSoftAssistScaleLowerBound, kSoftAssistScaleUpperBound);
    fallbackWorldRadius_ = std::clamp(fallbackWorldRadius_, kFallbackWorldRadiusLowerBound, kFallbackWorldRadiusUpperBound);
    minimumScreenRadius_ = std::clamp(minimumScreenRadius_, kMinScreenRadiusLowerBound, kMinScreenRadiusUpperBound);
    maximumScreenRadius_ = std::clamp(maximumScreenRadius_, minimumScreenRadius_, kMaxScreenRadiusUpperBound);
    minimumTargetDepth_ = std::clamp(minimumTargetDepth_, kMinTargetDepthLowerBound, kMinTargetDepthUpperBound);
    constexpr float kMinTargetDepthSpan = 0.01f;
    maximumTargetDepth_ = std::clamp(maximumTargetDepth_, minimumTargetDepth_ + kMinTargetDepthSpan, kMaxTargetDepthUpperBound);
    depthScoreWeight_ = std::clamp(depthScoreWeight_, kDepthScoreWeightLowerBound, kDepthScoreWeightUpperBound);
    visibleRectBonus_ = std::clamp(visibleRectBonus_, kVisibleRectBonusLowerBound, kVisibleRectBonusUpperBound);
    targetHoldTime_ = std::clamp(targetHoldTime_, kHoldSecondsLowerBound, kHoldSecondsUpperBound);
    targetSwitchMargin_ = std::clamp(targetSwitchMargin_, kSwitchMarginLowerBound, kSwitchMarginUpperBound);
    lockAcquireTime_ = std::clamp(lockAcquireTime_, kAcquireSecondsLowerBound, kAcquireSecondsUpperBound);
    lockBreakGraceTime_ = std::clamp(lockBreakGraceTime_, kLockGraceSecondsLowerBound, kLockGraceSecondsUpperBound);
    maximumCandidateCount_ = std::clamp(maximumCandidateCount_, kCandidateCountLowerBound, kCandidateCountUpperBound);
}

void AimCorridorTargetingController::SetLockAmmoAvailable(bool available) {
    if (lockAmmoAvailable_ == available) return;
    lockAmmoAvailable_ = available;
    if (!available) { heldLocks_.clear(); ClearTarget(false, "ロック弾が0発"); if (markerRenderer_) markerRenderer_->Reset(); }
}
