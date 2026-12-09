#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossControllerInternal.h"

#include "Engine/Animation/Skeleton.h"
#include "Engine/Graphics/Camera/Camera.h"

#include <algorithm>
#include <cmath>

namespace {
    constexpr float kMaximumDeltaTime = 0.1f;
    constexpr float kMinimumScale = 0.0001f;

    bool IsFinite(const ReepEngine::Vector3& value) {
        return std::isfinite(value.x) &&
            std::isfinite(value.y) &&
            std::isfinite(value.z);
    }

    bool IsFiniteTransform(
        const ReepEngine::Vector3& position,
        const ReepEngine::Vector3& rotation,
        const ReepEngine::Vector3& scale) {
        return IsFinite(position) && IsFinite(rotation) && IsFinite(scale) &&
            std::fabs(scale.x) > kMinimumScale &&
            std::fabs(scale.y) > kMinimumScale &&
            std::fabs(scale.z) > kMinimumScale;
    }

    ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
        const float length = std::sqrt(
            value.x * value.x + value.y * value.y + value.z * value.z);
        if (!std::isfinite(length) || length <= 0.00001f) {
            return fallback;
        }
        return { value.x / length, value.y / length, value.z / length };
    }

    ReepEngine::Vector3 Add(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    ReepEngine::Vector3 Scale(const ReepEngine::Vector3& value, float scalar) {
        return { value.x * scalar, value.y * scalar, value.z * scalar };
    }
}

bool KrakenTentacleMidbossController::Impl::IsVisible() const {
    return initialized && modelLoaded && skeletonValid && object && model &&
        skeleton && state != KrakenTentacleMidbossState::kHidden &&
        state != KrakenTentacleMidbossState::kRetreatCompleted;
}

bool KrakenTentacleMidbossController::Impl::IsAttackState() const {
    switch (state) {
    case KrakenTentacleMidbossState::kWindup:
    case KrakenTentacleMidbossState::kWindupHold:
    case KrakenTentacleMidbossState::kSlam:
    case KrakenTentacleMidbossState::kImpactHold:
    case KrakenTentacleMidbossState::kRecovery:
    case KrakenTentacleMidbossState::kSweepPull:
    case KrakenTentacleMidbossState::kSweepWarning:
    case KrakenTentacleMidbossState::kSweepStrike:
    case KrakenTentacleMidbossState::kSweepWithdraw:
    case KrakenTentacleMidbossState::kSweepCounter:
    case KrakenTentacleMidbossState::kSweepReturn:
        return true;
    case KrakenTentacleMidbossState::kHidden:
    case KrakenTentacleMidbossState::kIdle:
    case KrakenTentacleMidbossState::kDefeated:
    case KrakenTentacleMidbossState::kRetreating:
    case KrakenTentacleMidbossState::kRetreatCompleted:
    default:
        return false;
    }
}

KrakenTentacleAttackPreviewPhase
KrakenTentacleMidbossController::Impl::GetAttackPhase() const {
    switch (state) {
    case KrakenTentacleMidbossState::kWindup:
        return KrakenTentacleAttackPreviewPhase::kWindup;
    case KrakenTentacleMidbossState::kWindupHold:
        return KrakenTentacleAttackPreviewPhase::kWindupHold;
    case KrakenTentacleMidbossState::kSlam:
        return KrakenTentacleAttackPreviewPhase::kSlam;
    case KrakenTentacleMidbossState::kImpactHold:
        return KrakenTentacleAttackPreviewPhase::kImpactHold;
    case KrakenTentacleMidbossState::kRecovery:
        return KrakenTentacleAttackPreviewPhase::kRecovery;
    case KrakenTentacleMidbossState::kHidden:
    case KrakenTentacleMidbossState::kIdle:
    case KrakenTentacleMidbossState::kDefeated:
    case KrakenTentacleMidbossState::kRetreating:
    case KrakenTentacleMidbossState::kRetreatCompleted:
    default:
        return KrakenTentacleAttackPreviewPhase::kCompleted;
    }
}

KrakenTentacleColliderAttackPhase
KrakenTentacleMidbossController::Impl::GetColliderAttackPhase() const {
    switch (state) {
    case KrakenTentacleMidbossState::kWindup:
    case KrakenTentacleMidbossState::kSweepPull:
    case KrakenTentacleMidbossState::kSweepWarning:
        return KrakenTentacleColliderAttackPhase::kWindup;
    case KrakenTentacleMidbossState::kWindupHold:
        return KrakenTentacleColliderAttackPhase::kWindupHold;
    case KrakenTentacleMidbossState::kSlam:
    case KrakenTentacleMidbossState::kSweepStrike:
        return KrakenTentacleColliderAttackPhase::kSlam;
    case KrakenTentacleMidbossState::kImpactHold:
        return KrakenTentacleColliderAttackPhase::kImpactHold;
    case KrakenTentacleMidbossState::kRecovery:
    case KrakenTentacleMidbossState::kSweepWithdraw:
    case KrakenTentacleMidbossState::kSweepCounter:
    case KrakenTentacleMidbossState::kSweepReturn:
        return KrakenTentacleColliderAttackPhase::kRecovery;
    case KrakenTentacleMidbossState::kIdle:
        return KrakenTentacleColliderAttackPhase::kCompleted;
    case KrakenTentacleMidbossState::kHidden:
    case KrakenTentacleMidbossState::kDefeated:
    case KrakenTentacleMidbossState::kRetreating:
    case KrakenTentacleMidbossState::kRetreatCompleted:
    default:
        return KrakenTentacleColliderAttackPhase::kInvalid;
    }
}

float KrakenTentacleMidbossController::Impl::GetCurrentStateDuration() const {
    switch (state) {
    case KrakenTentacleMidbossState::kSweepPull: return sweep.settings.pull;
    case KrakenTentacleMidbossState::kSweepWarning: return sweep.settings.warning;
    case KrakenTentacleMidbossState::kSweepStrike: return sweep.settings.strike;
    case KrakenTentacleMidbossState::kSweepWithdraw: return sweep.settings.withdraw;
    case KrakenTentacleMidbossState::kSweepCounter: return sweep.settings.counter;
    case KrakenTentacleMidbossState::kSweepReturn: return sweep.settings.restore;
    default: break;
    }
    if (!IsAttackState()) {
        return 0.0f;
    }
    return GetKrakenTentacleAttackPhaseDuration(
        attackSettings, GetAttackPhase());
}

float KrakenTentacleMidbossController::Impl::GetSlamProgress() const {
    if (state != KrakenTentacleMidbossState::kSlam) {
        return state == KrakenTentacleMidbossState::kImpactHold ? 1.0f : 0.0f;
    }
    const float duration = GetKrakenTentacleAttackPhaseDuration(
        attackSettings, KrakenTentacleAttackPreviewPhase::kSlam);
    return std::isfinite(duration) && duration > 0.001f
        ? std::clamp(stateElapsedTime / duration, 0.0f, 1.0f)
        : 0.0f;
}

void KrakenTentacleMidbossController::Impl::EnterState(
    KrakenTentacleMidbossState nextState) {
    if (IsSweepState() && (nextState == KrakenTentacleMidbossState::kIdle ||
        nextState == KrakenTentacleMidbossState::kDefeated)) {
        InvalidateAttackDamageSequence();
        sweep = {};
    }
    state = nextState;
    stateElapsedTime = 0.0f;
    if (state == KrakenTentacleMidbossState::kIdle) {
        ClearAttackTargetSnapshot();
        attackElapsedTime = 0.0f;
    } else if (state == KrakenTentacleMidbossState::kWindup ||
        state == KrakenTentacleMidbossState::kSweepPull) {
        attackElapsedTime = 0.0f;
    }
}

void KrakenTentacleMidbossController::Impl::EnterHidden(
    const std::string& errorMessage,
    bool safetyRecovery) {
    AbortDefeatForHide();
    entranceActive = false;
    entranceVisualOffsetY = 0.0f;
#ifdef USE_IMGUI
    health.SetDebugHpOne(false, !IsDefeatState() && !defeatStarted && !defeatCompleted);
#endif
    state = KrakenTentacleMidbossState::kHidden;
    sweep = {};
    ClearAttackTargetSnapshot();
    InvalidateAttackDamageSequence();
    stateElapsedTime = 0.0f;
    idleTime = 0.0f;
    attackElapsedTime = 0.0f;
    diagnostics.computeDispatchCount = 0;
    diagnostics.drawCallCount = 0;
    diagnostics.materialBindingCount = 0;
    pendingCommand = KrakenTentacleMidbossPendingCommand::kNone;
    safetyStopped = safetyRecovery;
    if (safetyRecovery) {
        ++diagnostics.safetyRecoveryCount;
    }
    if (!errorMessage.empty()) {
        lastError = errorMessage;
    }
    RestoreBindPose();
    if (skeleton) {
        skeleton->UpdateWorldTransforms();
    }
    RefreshColliderSnapshots();
    RefreshBoneSnapshots();
}

bool KrakenTentacleMidbossController::Impl::Show() {
    if (health.IsDefeatPending() || defeatStarted || defeatCompleted) {
        lastWarning = "撃破状態を解除して全回復してください。";
        return false;
    }
    if (!initialized || !modelLoaded || !skeletonValid || !camera) {
        lastError = !camera
            ? "Gameplay Cameraが無効なため中ボスを表示できません。"
            : "Runtimeの初期化が完了していないため表示できません。";
        return false;
    }
    if (chains.empty() || selectedAttackChainIndex >= chains.size()) {
        ++diagnostics.outOfRangeChainCount;
        lastError = "有効な触手Chainがないため表示できません。";
        return false;
    }
    safetyStopped = false;
    lastError.clear();
    idleSwayEnabled = true;
    EnterState(KrakenTentacleMidbossState::kIdle);
#ifdef USE_IMGUI
    health.SetDebugHpOne(debugHpOneEnabled, true);
#endif
    return true;
}

void KrakenTentacleMidbossController::Impl::Hide() {
    EnterHidden({}, false);
}

bool KrakenTentacleMidbossController::Impl::StartAttack(KrakenTentacleMidbossState initialState) {
    if (health.IsDefeatPending()) {
        ++diagnostics.attackStartRejectedCount;
        lastWarning =
            "撃破待ちのため、新しい攻撃を開始できません。";
        return false;
    }
    if (!IsVisible() || entranceActive || state != KrakenTentacleMidbossState::kIdle ||
        selectedAttackChainIndex >= chains.size()) {
        ++diagnostics.attackStartRejectedCount;
        if (selectedAttackChainIndex >= chains.size()) {
            ++diagnostics.outOfRangeChainCount;
            lastError = "攻撃Chainが範囲外のため攻撃を開始できません。";
        } else if (IsAttackState()) {
            lastWarning = "攻撃再生中のため再攻撃を拒否しました。";
        } else {
            lastWarning = "Idle表示中ではないため攻撃を開始できません。";
        }
        return false;
    }
    lastWarning.clear();
    idleSwayEnabled = true;
    ApplyPendingPlacement();
    if (!CaptureAttackTargetSnapshot()) {
        ++diagnostics.attackStartRejectedCount;
        return false;
    }
    attackEntryPose.clear();
    for (int joint : chains[selectedAttackChainIndex].joints) {
        attackEntryPose.push_back(skeleton->GetJoints()[joint].localRotate);
    }
    EnterState(initialState);
    BeginAttackDamageSequence();
    wholeSlamDiagnostics.attackSequenceId = currentAttackSequenceId;
    return true;
}

void KrakenTentacleMidbossController::Impl::StopAttack() {
    if (!IsAttackState()) {
        return;
    }
    InvalidateAttackDamageSequence();
    EnterState(KrakenTentacleMidbossState::kIdle);
}

void KrakenTentacleMidbossController::Impl::ReturnToIdle() {
    if (health.IsDefeatPending() || IsDefeatState()) {
        lastWarning = "撃破状態を解除して全回復してください。";
        return;
    }
    if (state == KrakenTentacleMidbossState::kHidden) {
        Show();
        return;
    }
    idleSwayEnabled = true;
    InvalidateAttackDamageSequence();
    EnterState(KrakenTentacleMidbossState::kIdle);
}

void KrakenTentacleMidbossController::Impl::ReturnToBindPose() {
    if (health.IsDefeatPending() || IsDefeatState()) {
        lastWarning = "撃破状態ではBind Poseへ変更できません。";
        return;
    }
    idleSwayEnabled = false;
    stateElapsedTime = 0.0f;
    idleTime = 0.0f;
    attackElapsedTime = 0.0f;
    InvalidateAttackDamageSequence();
    if (IsVisible()) {
        EnterState(KrakenTentacleMidbossState::kIdle);
    }
}

void KrakenTentacleMidbossController::Impl::ResetStateOnly() {
    ResetCollisionQueryState(true);
    ResetAttackDamageState(true, false);
    selectedAttackChainIndex = 0;
    totalActiveTime = 0.0f;
    safetyStopped = false;
    lastError.clear();
    lastWarning.clear();
    Hide();
}

void KrakenTentacleMidbossController::Impl::ProcessPendingCommand() {
    const KrakenTentacleMidbossPendingCommand command = pendingCommand;
    pendingCommand = KrakenTentacleMidbossPendingCommand::kNone;
    switch (command) {
    case KrakenTentacleMidbossPendingCommand::kShow:
        Show();
        break;
    case KrakenTentacleMidbossPendingCommand::kHide:
        Hide();
        break;
    case KrakenTentacleMidbossPendingCommand::kReturnToIdle:
        ReturnToIdle();
        break;
    case KrakenTentacleMidbossPendingCommand::kStartAttack:
        StartAttack();
        break;
    case KrakenTentacleMidbossPendingCommand::kStopAttack:
        StopAttack();
        break;
    case KrakenTentacleMidbossPendingCommand::kReturnToBindPose:
        ReturnToBindPose();
        break;
    case KrakenTentacleMidbossPendingCommand::kResetState:
        ResetStateOnly();
        break;
    case KrakenTentacleMidbossPendingCommand::kResetRuntime:
        Reset();
        break;
    case KrakenTentacleMidbossPendingCommand::kForceDefeat:
        ForceDefeatForDebug();
        break;
    case KrakenTentacleMidbossPendingCommand::kRecoverDefeat:
        RecoverFromDefeat();
        break;
    case KrakenTentacleMidbossPendingCommand::kRestoreDefeatPosition:
        RestoreDefeatStartPosition();
        break;
    case KrakenTentacleMidbossPendingCommand::kTestBodyHitEffect:
        ProcessDefeatEffectTest(false, false);
        break;
    case KrakenTentacleMidbossPendingCommand::kTestWeakPointHitEffect:
        ProcessDefeatEffectTest(true, false);
        break;
    case KrakenTentacleMidbossPendingCommand::kTestDefeatEffect:
        ProcessDefeatEffectTest(false, true);
        break;
    case KrakenTentacleMidbossPendingCommand::kFacePlayer:
        FacePlayer();
        break;
    case KrakenTentacleMidbossPendingCommand::kPlaceInFrontOfCamera:
        PlaceInFrontOfCamera();
        break;
    case KrakenTentacleMidbossPendingCommand::kResetAttackReachDiagnostics:
        ResetAttackReachDiagnostics();
        break;
    case KrakenTentacleMidbossPendingCommand::kApplyRecommendedAttackPose:
        ApplyRecommendedAttackPoseSettings();
        ResetAttackReachDiagnostics();
        break;
    case KrakenTentacleMidbossPendingCommand::kResetDefeatVisibilityDiagnostics:
        ResetDefeatVisibilityDiagnostics();
        break;
    case KrakenTentacleMidbossPendingCommand::kNone:
    default:
        break;
    }
}

void KrakenTentacleMidbossController::Impl::AdvanceState(float deltaTime) {
    if (state == KrakenTentacleMidbossState::kIdle || IsAttackState()) {
        idleTime += deltaTime;
    }
    float remaining = deltaTime;
    for (int transitionGuard = 0; transitionGuard < 8; ++transitionGuard) {
        if (state == KrakenTentacleMidbossState::kIdle) {
            stateElapsedTime += remaining;
            return;
        }
        if (!IsAttackState()) {
            return;
        }

        const float duration = GetCurrentStateDuration();
        if (!std::isfinite(duration) || duration < 0.0f) {
            EnterHidden("攻撃State時間が不正なため表示を停止しました。", true);
            return;
        }
        const float available = (std::max)(duration - stateElapsedTime, 0.0f);
        const float consumed = (std::min)(remaining, available);
        if (state == KrakenTentacleMidbossState::kSweepStrike && consumed > 0.0f) {
            sweep.damageStart = (deltaTime - remaining) / deltaTime;
            sweep.damageEnd = (deltaTime - remaining + consumed) / deltaTime;
        }
        stateElapsedTime += consumed;
        attackElapsedTime += consumed;
        remaining -= consumed;
        constexpr float kActionEndToleranceSeconds = 0.000001f;
        if (stateElapsedTime + kActionEndToleranceSeconds < duration) {
            return;
        }

        switch (state) {
        case KrakenTentacleMidbossState::kWindup:
            EnterState(KrakenTentacleMidbossState::kWindupHold);
            break;
        case KrakenTentacleMidbossState::kWindupHold:
            EnterState(KrakenTentacleMidbossState::kSlam);
            break;
        case KrakenTentacleMidbossState::kSlam:
            EnterState(KrakenTentacleMidbossState::kImpactHold);
            break;
        case KrakenTentacleMidbossState::kImpactHold:
            EnterState(KrakenTentacleMidbossState::kRecovery);
            break;
        case KrakenTentacleMidbossState::kRecovery:
            EnterState(KrakenTentacleMidbossState::kIdle);
            break;
        case KrakenTentacleMidbossState::kSweepPull:
            EnterState(CaptureSweepBand() ? KrakenTentacleMidbossState::kSweepWarning
                : KrakenTentacleMidbossState::kIdle);
            break;
        case KrakenTentacleMidbossState::kSweepWarning:
            EnterState(KrakenTentacleMidbossState::kSweepStrike);
            break;
        case KrakenTentacleMidbossState::kSweepStrike:
            EnterState(KrakenTentacleMidbossState::kSweepWithdraw);
            break;
        case KrakenTentacleMidbossState::kSweepWithdraw:
            EnterState(KrakenTentacleMidbossState::kSweepCounter);
            break;
        case KrakenTentacleMidbossState::kSweepCounter:
            EnterState(KrakenTentacleMidbossState::kSweepReturn);
            break;
        case KrakenTentacleMidbossState::kSweepReturn:
            EnterState(KrakenTentacleMidbossState::kIdle);
            break;
        default:
            return;
        }
        if (remaining <= 0.0f) {
            return;
        }
    }
    EnterHidden("攻撃State遷移回数が上限を超えました。", true);
}

bool KrakenTentacleMidbossController::Impl::PlaceInFrontOfCamera(bool captureBase) {
    if (!camera) {
        lastError = "Gameplay Cameraが無効なため前方へ配置できません。";
        return false;
    }
    if (captureBase) {
        placementBaseCameraWorld = camera->GetWorldMatrix();
        const ReepEngine::Vector3 position = camera->GetTranslate();
        placementBaseCameraWorld.m[3][0] = position.x;
        placementBaseCameraWorld.m[3][1] = position.y;
        placementBaseCameraWorld.m[3][2] = position.z;
        placementBaseValid = true;
    }
    const ReepEngine::Matrix4x4& cameraWorld = placementBaseCameraWorld;
    const ReepEngine::Vector3 cameraPosition = {
        cameraWorld.m[3][0], cameraWorld.m[3][1], cameraWorld.m[3][2] };
    const ReepEngine::Vector3 cameraRight = {
        cameraWorld.m[0][0], cameraWorld.m[0][1], cameraWorld.m[0][2] };
    const ReepEngine::Vector3 cameraUp = {
        cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2] };
    const ReepEngine::Vector3 cameraForward = {
        cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2] };
    if (!IsFinite(cameraPosition) || !IsFinite(cameraRight) ||
        !IsFinite(cameraUp) || !IsFinite(cameraForward) ||
        !std::isfinite(sPlacementSettings.forwardOffset) ||
        !std::isfinite(sPlacementSettings.rightOffset) ||
        !std::isfinite(sPlacementSettings.upOffset) ||
        !std::isfinite(sPlacementSettings.uniformScale) ||
        sPlacementSettings.uniformScale <= kMinimumScale) {
        lastError = "Gameplay Cameraの行列または配置距離が無効です。";
        return false;
    }
    const ReepEngine::Vector3 right = Normalize(
        cameraRight,
        { 1.0f, 0.0f, 0.0f });
    const ReepEngine::Vector3 up = Normalize(
        cameraUp,
        { 0.0f, 1.0f, 0.0f });
    const ReepEngine::Vector3 forward = Normalize(
        cameraForward,
        { 0.0f, 0.0f, 1.0f });
    worldPosition = Add(
        Add(
            Add(cameraPosition, Scale(right, sPlacementSettings.rightOffset)),
            Scale(up, sPlacementSettings.upOffset)),
        Scale(forward, sPlacementSettings.forwardOffset));
    if (!IsFinite(worldPosition)) {
        lastError = "カメラ前方の配置座標が有限値ではありません。";
        return false;
    }
    worldScale = { sPlacementSettings.uniformScale,
        sPlacementSettings.uniformScale, sPlacementSettings.uniformScale };
    if (captureBase && !FacePlayer()) {
        return false;
    }
    placementChangePending = false;
    // ImGui操作中にはSnapshotを更新せず、次回のRuntime Updateで
    // 描画・Debug Draw・Collision Queryへ同時に反映する。
    return true;
}

void KrakenTentacleMidbossController::Impl::Update(float scaledDeltaTime) {
    diagnostics.cpuSkinningUpdateCount = 0;
    defeatBeganThisUpdate = false;
    sweep.damageStart = sweep.damageEnd = 0.0f;
    if (!initialized) {
        lastScaledDeltaTime = 0.0f;
        return;
    }
    if (!std::isfinite(scaledDeltaTime)) {
        lastScaledDeltaTime = 0.0f;
        EnterHidden("scaled delta timeが有限値ではありません。", true);
        return;
    }
    lastScaledDeltaTime = std::clamp(
        scaledDeltaTime, 0.0f, kMaximumDeltaTime);
    ProcessPendingCommand();
    if (state == KrakenTentacleMidbossState::kHidden) {
        return;
    }
    if (!camera) {
        EnterHidden("Gameplay Cameraが無効なため表示を停止しました。", true);
        return;
    }
    if (selectedAttackChainIndex >= chains.size()) {
        ++diagnostics.outOfRangeChainCount;
        EnterHidden("攻撃Chainが範囲外のため表示を停止しました。", true);
        return;
    }
    if (!IsFiniteTransform(worldPosition, worldRotation, worldScale)) {
        EnterHidden("RuntimeのWorld Transformが不正です。", true);
        return;
    }

    totalActiveTime += lastScaledDeltaTime;
    if (IsDefeatState()) {
        UpdateDefeatMotion(lastScaledDeltaTime);
        if (!IsVisible()) {
            return;
        }
        if (!std::isfinite(stateElapsedTime) ||
            !std::isfinite(totalActiveTime)) {
            EnterHidden("撃破状態の時間が有限値ではありません。", true);
            return;
        }
        UpdateCurrentPoseAndSkinning();
        return;
    }
    AdvanceState(lastScaledDeltaTime);
    ApplyPendingPlacement();
    if (!IsVisible()) {
        return;
    }
    if (!std::isfinite(stateElapsedTime) ||
        !std::isfinite(totalActiveTime) ||
        !std::isfinite(idleTime) ||
        !std::isfinite(attackElapsedTime)) {
        EnterHidden("RuntimeのState時間が有限値ではありません。", true);
        return;
    }
    UpdateCurrentPoseAndSkinning();
}
