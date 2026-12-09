#include "PlayerBulletManager.h"
#include "Engine/Game/GameState/StageCombatState.h"
#include "Engine/Game/Camera/CameraShakeController.h"
#include "LockedWingMissileExhaustController.h"

#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/RailShooter/ProjectileRailMotionAdapter.h"
#include "Engine/Game/Targeting/AimCorridorTargetingController.h"
#include "Engine/Game/Targeting/PlayerLockOnTargetProvider.h"
#include "Engine/Graphics/Camera/Camera.h"

#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
constexpr float kMinimumVectorLength = 0.00001f;
constexpr float kPreviousLockedWingCruiseSpeed = 28.0f;
constexpr ReepEngine::Vector3 kRecommendedLeftWingOffset{ -1.0f, -0.35f, -0.33f };
constexpr ReepEngine::Vector3 kRecommendedRightWingOffset{ 1.0f, -0.35f, -0.33f };

ReepEngine::Vector3 Add(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

ReepEngine::Vector3 Subtract(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
}

ReepEngine::Vector3 Scale(const ReepEngine::Vector3& value, float scale) {
    return { value.x * scale, value.y * scale, value.z * scale };
}

float Dot(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
}

float Length(const ReepEngine::Vector3& value) {
    return std::sqrt(Dot(value, value));
}

bool IsFinite(const ReepEngine::Vector3& value) {
    return std::isfinite(value.x)
        && std::isfinite(value.y)
        && std::isfinite(value.z);
}

bool TryNormalize(const ReepEngine::Vector3& value, ReepEngine::Vector3& normalized) {
    const float length = Length(value);
    if (!IsFinite(value) || !std::isfinite(length)
        || length <= kMinimumVectorLength) {
        return false;
    }
    normalized = Scale(value, 1.0f / length);
    return IsFinite(normalized);
}

ReepEngine::Vector3 MakeRotationFromForward(const ReepEngine::Vector3& forward) {
    ReepEngine::Vector3 normalized{};
    if (!TryNormalize(forward, normalized)) {
        normalized = { 0.0f, 0.0f, 1.0f };
    }
    const float horizontal =
        std::sqrt(normalized.x * normalized.x + normalized.z * normalized.z);
    return {
        std::atan2(-normalized.y, horizontal),
        std::atan2(normalized.x, normalized.z),
        0.0f,
    };
}

PlayerBulletManager::WingSide OppositeWing(PlayerBulletManager::WingSide wing) {
    return wing == PlayerBulletManager::WingSide::kLeft
        ? PlayerBulletManager::WingSide::kRight
        : PlayerBulletManager::WingSide::kLeft;
}

const char* ToJapaneseBool(bool value) {
    return value ? "はい" : "いいえ";
}

const char* ToJapaneseWing(PlayerBulletManager::WingSide wing) {
    return wing == PlayerBulletManager::WingSide::kLeft ? "左翼" : "右翼";
}

const char* ToJapaneseLockState(
    AimCorridorTargetingController::AimLockState state) {
    switch (state) {
    case AimCorridorTargetingController::AimLockState::kCandidate:
        return "候補";
    case AimCorridorTargetingController::AimLockState::kAcquiring:
        return "ロック中";
    case AimCorridorTargetingController::AimLockState::kLocked:
        return "ロック完了";
    case AimCorridorTargetingController::AimLockState::kNone:
    default:
        return "なし";
    }
}
}

PlayerBulletManager::LockedTargetValidation
PlayerBulletManager::ValidateLockedTarget() const {
    LockedTargetValidation validation;
    validation.targetingControllerAvailable =
        aimCorridorTargetingController_ != nullptr;
    if (!aimCorridorTargetingController_) {
        return validation;
    }

    validation.lockStateLocked =
        aimCorridorTargetingController_->GetLockState()
        == AimCorridorTargetingController::AimLockState::kLocked;
    validation.targetId = aimCorridorTargetingController_->GetLockedTargetId();
    validation.targetIdValid = !validation.targetId.empty();
    if (!validation.lockStateLocked || !validation.targetIdValid
        || !aimCorridorTargetingController_->HasLockedTarget()) {
        return validation;
    }

    PlayerLockOnTargetSnapshot targetSnapshot{};
    if (!aimCorridorTargetingController_->TryGetLockedTargetSnapshot(
            targetSnapshot)
        || targetSnapshot.id != validation.targetId) {
        return validation;
    }
    validation.alive = targetSnapshot.alive;
    validation.targetable = targetSnapshot.targetable;
    const ReepEngine::Vector3 targetPosition = targetSnapshot.worldPosition;

    if (validation.targetable && camera_) {
        const ReepEngine::Matrix4x4& cameraWorld = camera_->GetWorldMatrix();
        ReepEngine::Vector3 cameraForward{};
        if (TryNormalize(
                { cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2] },
                cameraForward)) {
            const float cameraDepth = Dot(
                Subtract(targetPosition, camera_->GetTranslate()), cameraForward);
            validation.cameraFront =
                std::isfinite(cameraDepth) && cameraDepth > 0.0f;
        }
    }

    validation.valid =
        validation.targetingControllerAvailable
        && validation.lockStateLocked
        && validation.targetIdValid
        && validation.alive
        && validation.targetable
        && targetSnapshot.valid
        && validation.cameraFront;
    return validation;
}

ReepEngine::Vector3 PlayerBulletManager::ResolveLockedWingLaunchDirection() const {
    ReepEngine::Vector3 direction{};
    if (player_ && TryNormalize(player_->GetBaseForward(), direction)) {
        return direction;
    }
    if (camera_) {
        const ReepEngine::Matrix4x4& cameraWorld = camera_->GetWorldMatrix();
        if (TryNormalize(
                { cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2] },
                direction)) {
            return direction;
        }
    }
    return { 0.0f, 0.0f, 1.0f };
}

ReepEngine::Vector3 PlayerBulletManager::ResolveLockedWingEjectionDownDirection() const {
    if (player_) {
        const ReepEngine::Vector3 visualOrigin =
            player_->TransformVisualModelPointToWorld({ 0.0f, 0.0f, 0.0f });
        const ReepEngine::Vector3 visualUpPoint =
            player_->TransformVisualModelPointToWorld({ 0.0f, 1.0f, 0.0f });
        ReepEngine::Vector3 visualDown{};
        if (TryNormalize(Subtract(visualOrigin, visualUpPoint), visualDown)) {
            return visualDown;
        }
    }
    return { 0.0f, -1.0f, 0.0f };
}
void PlayerBulletManager::UpdateLockedWingShotDiagnostics() {
    if (player_) {
        leftLockedWingWorldPosition_ =
            player_->TransformVisualModelPointToWorld(leftLockedWingLocalOffset_);
        rightLockedWingWorldPosition_ =
            player_->TransformVisualModelPointToWorld(rightLockedWingLocalOffset_);
    } else {
        leftLockedWingWorldPosition_ = {};
        rightLockedWingWorldPosition_ = {};
    }
}

PlayerBulletManager::LockedWingShotResult
PlayerBulletManager::TrySpawnLockedWingShot(const std::string_view& onlyTarget) {
    if (!lockedWingShotEnabled_) {
        return LockedWingShotResult::kNotRequested;
    }

    const bool forcedTest =
        lockedWingForceTestPending_ && !aimGameModeActive_;
    if (forcedTest) {
        lockedTargetValidation_ = ValidateLockedTarget();
        lockedWingForceTestPending_ = false;
        return SpawnLockedWingShot(forcedLockedShotWing_,
            lockedTargetValidation_.valid ? lockedTargetValidation_.targetId : std::string{}, true);
    }
    if (!aimGameModeActive_ || !aimPlayerAlive_ || !player_ || !camera_
        || !aimCorridorTargetingController_) {
        return LockedWingShotResult::kNotRequested;
    }
    const auto targets = aimCorridorTargetingController_->GetLockedTargetSnapshots();
    LockedWingShotResult result = LockedWingShotResult::kNotRequested;
    for (const auto& target : targets) {
        if (!onlyTarget.empty() && target.id != onlyTarget) continue;
        const ReepEngine::Matrix4x4& world = camera_->GetWorldMatrix();
        const ReepEngine::Vector3 forward{ world.m[2][0], world.m[2][1], world.m[2][2] };
        if (Dot(Subtract(target.worldPosition, camera_->GetTranslate()), forward) <= 0.0f) {
            ++lockedWingTargetInvalidFallbackCount_;
            continue;
        }
        const auto shot = SpawnLockedWingShot(nextLockedShotWing_, target.id, false);
        if (shot == LockedWingShotResult::kSpawned) {
            aimCorridorTargetingController_->ReleaseFiredTarget(target.id);
            if (!onlyTarget.empty()) return shot;
            result = shot;
        } else if (result != LockedWingShotResult::kSpawned) {
            result = shot;
        }
    }
    return result;
}

PlayerBulletManager::LockedWingShotResult
PlayerBulletManager::SpawnLockedWingShot(
    WingSide wing, const std::string& targetId, bool forcedTest) {
    if (lockAmmo_ <= 0) return LockedWingShotResult::kSpawnFailed;
    if (!player_ || !camera_) {
        ++lockedWingSpawnFailureCount_;
        lastLockedWingStatus_ =
            "プレイヤーまたはカメラが無効で生成できませんでした";
        return LockedWingShotResult::kSpawnFailed;
    }

    const ReepEngine::Vector3 launchPosition = wing == WingSide::kLeft
        ? player_->TransformVisualModelPointToWorld(leftLockedWingLocalOffset_)
        : player_->TransformVisualModelPointToWorld(rightLockedWingLocalOffset_);
    const ReepEngine::Vector3 launchDirection = ResolveLockedWingLaunchDirection();
    const ReepEngine::Vector3 ejectionDownDirection =
        ResolveLockedWingEjectionDownDirection();
    const float ejectionDropDuration =
        std::clamp(lockedWingEjectionDropDuration_, kMinWingDropSeconds, kMaxWingDropSeconds);
    const float ejectionDropDistance =
        std::clamp(lockedWingEjectionDropDistance_, kMinWingDropDistance, kMaxWingDropDistance);
    const float ejectionDropSpeed =
        ejectionDropDistance / (std::max)(ejectionDropDuration, 0.001f);
    const ReepEngine::Vector3 relativeVelocity =
        Scale(ejectionDownDirection, ejectionDropSpeed);
    if (!IsFinite(launchPosition) || !IsFinite(launchDirection)
        || !IsFinite(ejectionDownDirection) || !IsFinite(relativeVelocity)) {
        ++lockedWingSpawnFailureCount_;
        lastLockedWingStatus_ = "翼下位置または発射方向が無効で生成できませんでした";
        return LockedWingShotResult::kSpawnFailed;
    }

    EnemyBullet* bullet =
        SpawnBullet(launchPosition, relativeVelocity, bulletDamage_);
    if (!bullet || bullets_.empty() || bullets_.back().bullet.get() != bullet) {
        ++lockedWingSpawnFailureCount_;
        lastLockedWingStatus_ = "弾の生成に失敗しました";
        return LockedWingShotResult::kSpawnFailed;
    }

    PlayerBulletInstance& instance = bullets_.back();
    instance.projectileType = PlayerProjectileType::kLockedWingShot;
    instance.lockedWingLaunch = std::make_unique<LockedWingLaunchState>();
    LockedWingLaunchState& launchState = *instance.lockedWingLaunch;
    launchState.lockedTargetId = targetId;
    launchState.currentFlightDirection = launchDirection;
    launchState.visualFlightDirection = launchDirection;
    launchState.currentEjectionDownDirection = ejectionDownDirection;
    launchState.sequence = ++lockedWingSequenceCounter_;
    launchState.exhaustHandle = 0;
    launchState.totalElapsed = 0.0f;
    launchState.ejectionDropDuration = ejectionDropDuration;
    launchState.ejectionDropDistance = ejectionDropDistance;
    launchState.preIgnitionHoldDuration =
        std::clamp(lockedWingPreIgnitionHoldDuration_, kMinWingHoldSeconds, kMaxWingHoldSeconds);
    launchState.ignitionRampDuration =
        std::clamp(lockedWingIgnitionRampDuration_, kMinWingIgnitionRampSeconds, kMaxWingIgnitionRampSeconds);
    launchState.baseBulletSpeed = kPreviousLockedWingCruiseSpeed * kLockedWingCruiseSpeedMultiplier;
    launchState.currentSpeedRate = 0.0f;
    launchState.launchWing = wing;
    launchState.phase = LockedWingLaunchPhase::kEjectionDrop;
    launchState.exhaustEnabled = false;
    launchState.ignitionStarted = false;
    launchState.homingReady = false;
    launchState.homingEnabled = false;

    if (!forcedTest && hasLastLockedShotWing_
        && lastLockedShotWing_ == wing) {
        ++lockedWingAlternationErrorCount_;
    }

    hasLastLockedShotWing_ = true;
    lastLockedShotWing_ = wing;
    nextLockedShotWing_ = OppositeWing(wing);
    lastLockedWingShotSequence_ = launchState.sequence;
    lastLockedWingTargetId_ = targetId;
    lastLockedWingLaunchPhase_ = LockedWingLaunchPhase::kEjectionDrop;
    hasLastLockedWingLaunchPhase_ = true;
    lastLockedWingLaunchElapsed_ = 0.0f;
    lastLockedWingSpeedRate_ = 0.0f;
    lastLockedWingCurrentSpeed_ = Length(relativeVelocity);
    lastLockedWingExhaustEnabled_ = false;
    lastLockedWingIgnitionStarted_ = false;
    lastLockedWingHomingReady_ = false;
    lastLockedWingHomingEnabled_ = false;
    lastLockedWingLaunchDirection_ = launchDirection;
    lastLockedWingEjectionDownDirection_ = ejectionDownDirection;
    lastLockedWingRelativeVelocity_ = relativeVelocity;
    lastLockedWingStatus_ = forcedTest
        ? "デバッグテスト用ミサイルを分離しました"
        : "ロック対象を確認し、翼下ミサイルを分離しました";

    --lockAmmo_;
    if (aimCorridorTargetingController_) aimCorridorTargetingController_->SetLockAmmoAvailable(lockAmmo_ > 0);
    ++lockedWingShotCount_;
    ++lockedWingEjectionDropStartCount_;
    if (wing == WingSide::kLeft) {
        ++leftLockedWingShotCount_;
    } else {
        ++rightLockedWingShotCount_;
    }

    const float diagnosticDistance = std::isfinite(aimDistance_)
        ? (std::max)(aimDistance_, 1.0f)
        : 1.0f;
    lastUsedAimMode_ = AimMode::kAimCorridor;
    lastAimFallbackUsed_ = false;
    lastShotFallbackReason_ = "なし";
    lastShotSpawnDataValid_ = true;
    lastFirePosition_ = launchPosition;
    lastFireDirection_ = launchDirection;
    lastMuzzlePosition_ = launchPosition;
    lastAimPoint_ =
        Add(launchPosition, Scale(launchDirection, diagnosticDistance));
    lastAimDirection_ = launchDirection;
    lastShotDirectionLength_ = Length(launchDirection);
    lastShotVelocity_ = relativeVelocity;
    lastVisualDirection_ = launchDirection;
    currentBulletRotation_ = Add(
        Add(MakeRotationFromForward(launchDirection), defaultRotation_),
        playerBulletModelRotationOffset_);

    RecordAimShot();
    if (projectileRailMotionAdapter_) {
        projectileRailMotionAdapter_->RecordShot(
            ProjectileRailMotionAdapter::ProjectileKind::kPlayer,
            launchPosition,
            lastAimPoint_,
            launchDirection,
            relativeVelocity);
    }
    bullet->SetVisualForwardOverride(launchDirection, true);
    if (cameraShakeController_) cameraShakeController_->RequestGameplayShake(CameraShakeController::GameplayEvent::kShot);
    return LockedWingShotResult::kSpawned;
}

void PlayerBulletManager::ResetLockedWingShotState(bool resetStatistics) {
    ResetLockedWingHomingDiagnostics(resetStatistics);
    nextLockedShotWing_ = WingSide::kLeft;
    lastLockedShotWing_ = WingSide::kLeft;
    forcedLockedShotWing_ = WingSide::kLeft;
    hasLastLockedShotWing_ = false;
    lockedWingForceTestPending_ = false;
    lockedTargetValidation_ = {};
    leftLockedWingWorldPosition_ = {};
    rightLockedWingWorldPosition_ = {};
    lastLockedWingLaunchDirection_ = { 0.0f, 0.0f, 1.0f };
    lastLockedWingEjectionDownDirection_ = { 0.0f, -1.0f, 0.0f };
    lastLockedWingRelativeVelocity_ = {};
    lastLockedWingTargetId_.clear();
    lastLockedWingStatus_ = "未実行";
    lastLockedWingLaunchPhase_ = LockedWingLaunchPhase::kEjectionDrop;
    hasLastLockedWingLaunchPhase_ = false;
    lastLockedWingLaunchElapsed_ = 0.0f;
    lastLockedWingSpeedRate_ = 0.0f;
    lastLockedWingCurrentSpeed_ = 0.0f;
    lastLockedWingExhaustEnabled_ = false;
    lastLockedWingIgnitionStarted_ = false;
    lastLockedWingHomingReady_ = false;
    lastLockedWingHomingEnabled_ = false;
    lastLockedWingShotSequence_ = 0;
    for (PlayerBulletInstance& instance : bullets_) {
        if (instance.lockedWingLaunch) {
            instance.lockedWingLaunch->exhaustHandle = 0;
            instance.lockedWingLaunch->exhaustEnabled = false;
            instance.lockedWingLaunch->ignitionStarted = true;
        }
    }
    if (lockedWingMissileExhaustController_) {
        lockedWingMissileExhaustController_->Reset(resetStatistics);
    }

    if (resetStatistics) {
        lockedWingShotCount_ = 0;
        leftLockedWingShotCount_ = 0;
        rightLockedWingShotCount_ = 0;
        lockedWingTargetInvalidFallbackCount_ = 0;
        lockedWingSpawnFailureCount_ = 0;
        lockedWingAlternationErrorCount_ = 0;
        lockedWingEjectionDropStartCount_ = 0;
        lockedWingPreIgnitionHoldStartCount_ = 0;
        lockedWingIgnitionStartCount_ = 0;
        lockedWingCruiseTransitionCount_ = 0;
        lockedWingDirectionFallbackCount_ = 0;
        lockedWingNonFiniteVelocityCount_ = 0;
    }
}

void PlayerBulletManager::ClearLockedWingShotForceState() {
    lockedWingForceTestPending_ = false;
    forcedLockedShotWing_ = WingSide::kLeft;
}

void PlayerBulletManager::DrawLockedWingShotImGui() {
#ifdef USE_IMGUI
    ImGui::SeparatorText("ロック時の翼下発射");
    ImGui::Checkbox(
        "翼下発射を有効化##LockedWingEnabled",
        &lockedWingShotEnabled_);

    const auto lockState = aimCorridorTargetingController_
        ? aimCorridorTargetingController_->GetLockState()
        : AimCorridorTargetingController::AimLockState::kNone;
    const std::string lockedTargetId = aimCorridorTargetingController_
        ? aimCorridorTargetingController_->GetLockedTargetId()
        : std::string{};
    const LockedTargetValidation uiTargetValidation = ValidateLockedTarget();

    ImGui::Text(
        "ターゲット判定管理が有効: %s",
        ToJapaneseBool(aimCorridorTargetingController_ != nullptr));
    ImGui::Text("現在のロック状態: %s", ToJapaneseLockState(lockState));
    ImGui::TextWrapped(
        "ロック対象の識別子: %s",
        lockedTargetId.empty() ? "なし" : lockedTargetId.c_str());
    ImGui::Text(
        "ロック対象が有効: %s",
        ToJapaneseBool(uiTargetValidation.valid));
    ImGui::Text(
        "ロック対象が生存中: %s",
        ToJapaneseBool(uiTargetValidation.alive));
    ImGui::Text(
        "ロック対象を射撃に使用可能: %s",
        ToJapaneseBool(uiTargetValidation.targetable));
    ImGui::Text(
        "ロック対象がカメラ前方: %s",
        ToJapaneseBool(uiTargetValidation.cameraFront));

    ImGui::DragFloat3(
        "左翼下ローカルオフセット##LeftWingLocalOffset",
        &leftLockedWingLocalOffset_.x,
        0.01f,
        -5.0f,
        5.0f,
        "%.3f");
    ImGui::DragFloat3(
        "右翼下ローカルオフセット##RightWingLocalOffset",
        &rightLockedWingLocalOffset_.x,
        0.01f,
        -5.0f,
        5.0f,
        "%.3f");
    ImGui::Text(
        "左翼下のワールド位置: %.3f, %.3f, %.3f",
        leftLockedWingWorldPosition_.x,
        leftLockedWingWorldPosition_.y,
        leftLockedWingWorldPosition_.z);
    ImGui::Text(
        "右翼下のワールド位置: %.3f, %.3f, %.3f",
        rightLockedWingWorldPosition_.x,
        rightLockedWingWorldPosition_.y,
        rightLockedWingWorldPosition_.z);
    ImGui::Text("次に使用する翼: %s", ToJapaneseWing(nextLockedShotWing_));
    ImGui::Text(
        "最後に使用した翼: %s",
        hasLastLockedShotWing_ ? ToJapaneseWing(lastLockedShotWing_) : "なし");
    ImGui::Text("見た目の変換を発射位置へ使用: はい");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(
            "翼下の発射位置は機体の最終的な見た目の回転と拡縮へ追従します。\n"
            "弾の発射方向には見た目のバンクやバレルロールを使用しません。");
    }
    ImGui::Text("見た目のバンクを発射方向へ未使用: はい");
    ImGui::Text("バレルロールを発射方向へ未使用: はい");

    DrawLockedWingMissileLaunchImGui();
    ImGui::TextWrapped(
        "最後に保存した対象識別子: %s",
        lastLockedWingTargetId_.empty()
            ? "なし"
            : lastLockedWingTargetId_.c_str());
    ImGui::TextWrapped(
        "最後の状態: %s",
        lastLockedWingStatus_.c_str());

    ImGui::Text("ロック翼下弾の発射回数: %zu", lockedWingShotCount_);
    ImGui::Text("左翼発射回数: %zu", leftLockedWingShotCount_);
    ImGui::Text("右翼発射回数: %zu", rightLockedWingShotCount_);
    ImGui::Text(
        "対象無効による発射中止回数: %zu",
        lockedWingTargetInvalidFallbackCount_);
    ImGui::Text(
        "弾生成失敗回数: %zu",
        lockedWingSpawnFailureCount_);
    ImGui::Text(
        "左右交互エラー数: %zu",
        lockedWingAlternationErrorCount_);

    ImGui::BeginDisabled(aimGameModeActive_ || !lockedWingShotEnabled_);
    if (ImGui::Button("左翼下発射をテスト##TestLeftLockedWing")) {
        forcedLockedShotWing_ = WingSide::kLeft;
        lockedWingForceTestPending_ = true;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(
            "デバッグモードで、次の右クリック1回だけ左翼を使用します。\n"
            "このボタン自体は弾を生成しません。");
    }
    ImGui::SameLine();
    if (ImGui::Button("右翼下発射をテスト##TestRightLockedWing")) {
        forcedLockedShotWing_ = WingSide::kRight;
        lockedWingForceTestPending_ = true;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(
            "デバッグモードで、次の右クリック1回だけ右翼を使用します。\n"
            "このボタン自体は弾を生成しません。");
    }
    ImGui::EndDisabled();

    ImGui::Text(
        "翼下テスト待機中: %s",
        ToJapaneseBool(lockedWingForceTestPending_));
    if (ImGui::Button("次の翼を左へ設定##SetNextLockedWingLeft")) {
        nextLockedShotWing_ = WingSide::kLeft;
    }
    ImGui::SameLine();
    if (ImGui::Button("次の翼を右へ設定##SetNextLockedWingRight")) {
        nextLockedShotWing_ = WingSide::kRight;
    }
    if (ImGui::Button("翼下オフセットを推奨値へ戻す##ResetWingOffsets")) {
        leftLockedWingLocalOffset_ = kRecommendedLeftWingOffset;
        rightLockedWingLocalOffset_ = kRecommendedRightWingOffset;
    }

    if (ImGui::Button("翼下発射の診断をリセット##ResetLockedWingDiagnostics")) {
        ResetLockedWingShotState(true);
        UpdateLockedWingShotDiagnostics();
    }
    if (ImGui::Button("翼下発射の強制状態をすべて解除##ClearLockedWingForce")) {
        ClearLockedWingShotForceState();
    }
#endif
}

void PlayerBulletManager::RecoverLockAmmo() {
    lockAmmo_ = (std::min)(kMaxLockAmmo, lockAmmo_ + 1);
    if (aimCorridorTargetingController_) aimCorridorTargetingController_->SetLockAmmoAvailable(lockAmmo_ > 0);
}
void PlayerBulletManager::NotifyKrakenDefeated(uint64_t sequence) {
    if (combatState_) combatState_->RecordKrakenDefeat(sequence);
}
