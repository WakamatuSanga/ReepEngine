#include "AimCorridorTargetingController.h"

#include "AimCorridorTargetMarkerRenderer.h"
#include "Engine/Game/Targeting/PlayerLockOnTargetProvider.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"

#include <algorithm>

class AimCorridorTargetingController::AcquisitionState {
public:
    explicit AcquisitionState(AimLockState state) : state_(state) {}
    virtual ~AcquisitionState() = default;

    AimLockState GetState() const { return state_; }
    virtual const AcquisitionState& UpdateTracked(AimCorridorTargetingController& controller,
        const ProjectedTarget& current, float deltaTime) const = 0;

    const AcquisitionState& Search(AimCorridorTargetingController& controller) const {
        if (const auto* best = controller.FindBestCandidate()) {
            return controller.SwitchCandidate(*best, "最良候補を選択");
        }
        return *this;
    }

    static const AcquisitionState& For(AimLockState state);

protected:
    const AcquisitionState* TrySwitchWhileAcquiring(AimCorridorTargetingController& controller,
        const ProjectedTarget& current, float deltaTime) const {
        controller.targetHoldElapsed_ += deltaTime;
        const auto* best = controller.FindBestCandidate();
        if (best && best->runtimeId != current.runtimeId
            && controller.targetHoldElapsed_ >= controller.targetHoldTime_
            && best->score + controller.targetSwitchMargin_ < current.score) {
            return &controller.SwitchCandidate(*best, "切替余裕値を満たす候補へ変更");
        }
        return nullptr;
    }

private:
    class None;
    class Progressing;
    class Locked;
    AimLockState state_;
};

class AimCorridorTargetingController::AcquisitionState::None final : public AcquisitionState {
public:
    None() : AcquisitionState(AimLockState::None) {}

    const AcquisitionState& UpdateTracked(AimCorridorTargetingController& controller,
        const ProjectedTarget& current, float deltaTime) const override {
        if (const auto* next = TrySwitchWhileAcquiring(controller, current, deltaTime)) return *next;
        return *this;
    }
};

class AimCorridorTargetingController::AcquisitionState::Progressing final : public AcquisitionState {
public:
    explicit Progressing(AimLockState state) : AcquisitionState(state) {}

    const AcquisitionState& UpdateTracked(AimCorridorTargetingController& controller,
        const ProjectedTarget& current, float deltaTime) const override {
        if (const auto* next = TrySwitchWhileAcquiring(controller, current, deltaTime)) return *next;

        // Candidate becomes Acquiring and consumes this frame's time immediately.
        controller.lockElapsed_ += deltaTime;
        controller.lockProgress_ = std::clamp(controller.lockElapsed_ / controller.lockAcquireTime_, 0.0f, 1.0f);
        if (controller.lockElapsed_ >= controller.lockAcquireTime_) {
            controller.lockedTargetId_ = current.runtimeId;
            controller.lockedTargetWorldPosition_ = current.worldPosition;
            controller.lockedTargetAimPosition_ = current.worldPosition;
            controller.lockProgress_ = 1.0f;
            controller.lockedHoldElapsed_ = 0.0f;
            ++controller.lockCompletedCount_;
            controller.lastSwitchReason_ = "ロック取得完了";
            return For(AimLockState::Locked);
        }
        return For(AimLockState::Acquiring);
    }
};

class AimCorridorTargetingController::AcquisitionState::Locked final : public AcquisitionState {
public:
    Locked() : AcquisitionState(AimLockState::Locked) {}

    const AcquisitionState& UpdateTracked(AimCorridorTargetingController& controller,
        const ProjectedTarget& current, float deltaTime) const override {
        if (!controller.mouseAimViewport_ && controller.IsTargetHeld(current.runtimeId)) {
            if (const auto* next = controller.FindBestCandidate()) {
                return controller.SwitchCandidate(*next, "成立済みロックを保持して次の候補を取得");
            }
        }
        controller.lockedHoldElapsed_ += deltaTime;
        controller.lockedTargetId_ = current.runtimeId;
        controller.lockedTargetWorldPosition_ = current.worldPosition;
        controller.lockedTargetAimPosition_ = current.worldPosition;
        controller.lockProgress_ = 1.0f;
        return *this;
    }
};

const AimCorridorTargetingController::AcquisitionState&
AimCorridorTargetingController::AcquisitionState::For(AimLockState state) {
    static const None none;
    static const Progressing candidate(AimLockState::Candidate);
    static const Progressing acquiring(AimLockState::Acquiring);
    static const Locked locked;
    switch (state) {
    case AimLockState::None: return none;
    case AimLockState::Candidate: return candidate;
    case AimLockState::Acquiring: return acquiring;
    case AimLockState::Locked: return locked;
    }
    return none;
}

AimCorridorTargetingController::AimCorridorTargetingController()
    : acquisitionState_(&AcquisitionState::For(AimLockState::None)) {}

AimCorridorTargetingController::AimLockState AimCorridorTargetingController::GetLockState() const {
    return acquisitionState_->GetState();
}

void AimCorridorTargetingController::SetLockState(AimLockState state) {
    acquisitionState_ = &AcquisitionState::For(state);
}

const AimCorridorTargetingController::AcquisitionState& AimCorridorTargetingController::SwitchCandidate(
    const ProjectedTarget& target,
    const char* reason) {
    const bool previousWasKraken = currentTargetValid_ &&
        currentTarget_.targetKind == PlayerLockOnTargetKind::KrakenWeakPoint;
    const bool nextIsKraken =
        target.targetKind == PlayerLockOnTargetKind::KrakenWeakPoint;
    if (!candidateTargetId_.empty() &&
        candidateTargetId_ != target.runtimeId &&
        (previousWasKraken || nextIsKraken)) {
        ++krakenCandidateSwitchCount_;
    }
    if (GetLockState() == AimLockState::Acquiring && previousWasKraken) {
        ++krakenAcquireResetCount_;
    }
    candidateTargetId_ = target.runtimeId;
    lockedTargetId_.clear();
    currentTarget_ = target;
    currentTargetValid_ = true;
    currentCandidateScore_ = target.score;
    lockElapsed_ = 0.0f;
    lockProgress_ = 0.0f;
    targetHoldElapsed_ = 0.0f;
    breakGraceElapsed_ = 0.0f;
    lockedHoldElapsed_ = 0.0f;
    lastSwitchReason_ = reason ? reason : "候補を変更";
    if (!mouseAimViewport_ && nextIsKraken && target.overlapsVisibleRect) {
        lockedTargetId_ = target.runtimeId;
        lockedTargetWorldPosition_ = target.worldPosition;
        lockedTargetAimPosition_ = target.worldPosition;
        lockProgress_ = 1.0f;
        ++lockCompletedCount_;
        lastSwitchReason_ = "触手への照準重なりで即時ロック";
        return AcquisitionState::For(AimLockState::Locked);
    }
    return AcquisitionState::For(AimLockState::Candidate);
}

void AimCorridorTargetingController::ClearTarget(
    bool countLockBreak,
    const char* reason) {
    const bool currentWasKraken = currentTargetValid_ &&
        currentTarget_.targetKind == PlayerLockOnTargetKind::KrakenWeakPoint;
    if (currentWasKraken && GetLockState() == AimLockState::Acquiring &&
        lockElapsed_ > 0.0f) {
        ++krakenAcquireResetCount_;
    }
    if (currentWasKraken && GetLockState() == AimLockState::Locked &&
        lockedHoldElapsed_ <= 0.1f) {
        ++krakenImmediateUnlockCount_;
    }
    if (currentWasKraken) {
        lastKrakenUnlockReason_ = reason ? reason : "対象を解除";
    }
    if (countLockBreak && GetLockState() == AimLockState::Locked) {
        ++lockBreakCount_;
    }
    candidateTargetId_.clear();
    lockedTargetId_.clear();
    currentTarget_ = {};
    currentTargetValid_ = false;
    lockedTargetWorldPosition_ = {};
    lockedTargetAimPosition_ = {};
    SetLockState(AimLockState::None);
    currentCandidateScore_ = 0.0f;
    lockElapsed_ = 0.0f;
    lockProgress_ = 0.0f;
    targetHoldElapsed_ = 0.0f;
    breakGraceElapsed_ = 0.0f;
    lockedHoldElapsed_ = 0.0f;
    lastSwitchReason_ = reason ? reason : "対象を解除";
}

void AimCorridorTargetingController::UpdateSelection(float scaledDeltaTime) {
    const ProjectedTarget* current = FindProjectedTarget(candidateTargetId_);
    if (mouseAimViewport_ && current && !current->overlapsVisibleRect) {
        ClearTarget(false, "カーソル照準の範囲外");
        current = nullptr;
    }
    if (HasCandidate() && !current) {
        ClearTarget(true, "対象が死亡・削除・カメラ背後");
    }

    current = FindProjectedTarget(candidateTargetId_);
    if (current) {
        currentTarget_ = *current;
        currentTargetValid_ = true;
        currentCandidateScore_ = current->score;
        if (GetLockState() == AimLockState::Locked) {
            lockedTargetWorldPosition_ = current->worldPosition;
            lockedTargetAimPosition_ = current->worldPosition;
        }
        // 解除猶予中は取得を進めず、制限を超えたフレームで候補を解除する。
        if (!current->overlapsSoftRect) {
            breakGraceElapsed_ += scaledDeltaTime;
            if (breakGraceElapsed_ > lockBreakGraceTime_) {
                ClearTarget(true, "補助捕捉範囲外の猶予を超過");
            } else {
                lastSwitchReason_ = "補助捕捉範囲外・解除猶予中";
                return;
            }
        } else {
            breakGraceElapsed_ = 0.0f;
        }
    }

    current = FindProjectedTarget(candidateTargetId_);
    // 範囲判定後に現在の状態へ委譲し、返された状態を適用する。
    const auto& next = current
        ? acquisitionState_->UpdateTracked(*this, *current, scaledDeltaTime)
        : acquisitionState_->Search(*this);
    acquisitionState_ = &next;
}

void AimCorridorTargetingController::PublishVisualState(float unscaledDeltaTime) {
    AimCorridorVisualController::AimReticleVisualState visualState =
        AimCorridorVisualController::AimReticleVisualState::Normal;
    float visualProgress = lockProgress_;
    AimLockState publishedLockState = GetLockState();
    if (debugForcedState_ >= 0) {
        publishedLockState = static_cast<AimLockState>(std::clamp(debugForcedState_, 0, 3));
        if (publishedLockState == AimLockState::Acquiring) {
            visualProgress = 0.5f;
        } else if (publishedLockState == AimLockState::Locked) {
            visualProgress = 1.0f;
        }
    }
    switch (publishedLockState) {
    case AimLockState::Candidate:
        visualState = AimCorridorVisualController::AimReticleVisualState::CandidatePreview;
        break;
    case AimLockState::Acquiring:
        visualState = AimCorridorVisualController::AimReticleVisualState::AcquiringPreview;
        break;
    case AimLockState::Locked:
        visualState = AimCorridorVisualController::AimReticleVisualState::LockedPreview;
        break;
    case AimLockState::None:
    default:
        break;
    }
    if (visualController_) {
        visualController_->SetTargetingVisualState(visualState, visualProgress);
        visualController_->UpdateMouseLockRings(mouseAimViewport_ && mouseAcquisitionActive_ ? candidateTargetId_ : std::string_view{},
            publishedLockState == AimLockState::Locked, lockElapsed_, unscaledDeltaTime);
    }

    const bool markerVisible = gameModeActive_ && playerAlive_ && currentTargetValid_
        && publishedLockState == AimLockState::Locked && !IsTargetHeld(candidateTargetId_);
    if (markerRenderer_) {
        markerRenderer_->Update(
            unscaledDeltaTime,
            markerVisible,
            currentTarget_.markerWorldPosition,
            currentTarget_.screenRadius,
            currentTarget_.cameraDepth);
    }
    for (const HeldLock& lock : heldLocks_) {
        if (const ProjectedTarget* target = FindProjectedTarget(lock.targetId)) {
            lock.marker->Update(unscaledDeltaTime, true, target->markerWorldPosition,
                target->screenRadius, target->cameraDepth);
        }
    }
}
