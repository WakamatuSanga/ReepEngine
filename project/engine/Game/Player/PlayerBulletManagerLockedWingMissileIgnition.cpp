#include "PlayerBulletManager.h"
#include "LockedWingMissileExhaustController.h"

#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/RailShooter/ProjectileRailMotionAdapter.h"

#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
constexpr float kMinimumVectorLength = 0.00001f;

ReepEngine::Vector3 Add(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

ReepEngine::Vector3 Scale(const ReepEngine::Vector3& value, float scale) {
    return { value.x * scale, value.y * scale, value.z * scale };
}

float Length(const ReepEngine::Vector3& value) {
    return std::sqrt(
        value.x * value.x + value.y * value.y + value.z * value.z);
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

float SmoothStep(float value) {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float SmoothStepIntegral(float value) {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * t - 0.5f * t * t * t * t;
}

const char* ToJapaneseBool(bool value) {
    return value ? "はい" : "いいえ";
}

const char* ToJapanesePhase(
    PlayerBulletManager::LockedWingLaunchPhase phase) {
    switch (phase) {
    case PlayerBulletManager::LockedWingLaunchPhase::kEjectionDrop:
        return "下方分離";
    case PlayerBulletManager::LockedWingLaunchPhase::kPreIgnitionHold:
        return "点火前待機";
    case PlayerBulletManager::LockedWingLaunchPhase::kIgnitionRamp:
        return "点火加速";
    case PlayerBulletManager::LockedWingLaunchPhase::kCruise:
        return "巡航";
    default:
        return "不明";
    }
}
}

void PlayerBulletManager::UpdateLockedWingShot(
    PlayerBulletInstance& instance, float scaledDeltaTime) {
    if (instance.projectileType != PlayerProjectileType::kLockedWingShot
        || !instance.lockedWingLaunch || !instance.bullet) {
        return;
    }

    LockedWingLaunchState& state = *instance.lockedWingLaunch;
    EnemyBullet& bullet = *instance.bullet;
    state.homingEnabled = false;
    if (bullet.IsDead()) {
        if (state.exhaustHandle != 0 && lockedWingMissileExhaustController_) {
            lockedWingMissileExhaustController_->Stop(state.exhaustHandle);
        }
        state.exhaustHandle = 0;
        state.exhaustEnabled = false;
        state.exhaustFollowingDirection = false;
        if (state.sequence == lastLockedWingShotSequence_) {
            lastLockedWingExhaustEnabled_ = false;
        }
        return;
    }

    ReepEngine::Vector3 flightDirection{};
    if (!TryNormalize(state.currentFlightDirection, flightDirection)) {
        ++lockedWingDirectionFallbackCount_;
        if (!TryNormalize(bullet.GetVisualForwardOverride(), flightDirection)) {
            flightDirection = { 0.0f, 0.0f, 1.0f };
        }
    }
    ReepEngine::Vector3 ejectionDownDirection{};
    if (!TryNormalize(
            state.currentEjectionDownDirection, ejectionDownDirection)) {
        ++lockedWingDirectionFallbackCount_;
        ejectionDownDirection = { 0.0f, -1.0f, 0.0f };
    }
    state.currentFlightDirection = flightDirection;
    state.currentEjectionDownDirection = ejectionDownDirection;

    const float safeDeltaTime = std::isfinite(scaledDeltaTime)
        ? (std::max)(scaledDeltaTime, 0.0f)
        : 0.0f;
    const float previousElapsed = state.totalElapsed;
    state.totalElapsed += safeDeltaTime;
    const float dropDuration =
        (std::max)(state.ejectionDropDuration, 0.001f);
    const float holdDuration =
        (std::max)(state.preIgnitionHoldDuration, 0.0f);
    const float rampDuration =
        (std::max)(state.ignitionRampDuration, 0.001f);
    const float holdEnd = dropDuration + holdDuration;
    const float ignitionEnd = holdEnd + rampDuration;

    const LockedWingLaunchPhase previousPhase = state.phase;
    ReepEngine::Vector3 endVelocity{};
    float speedRate = 0.0f;
    if (state.totalElapsed < dropDuration) {
        state.phase = LockedWingLaunchPhase::kEjectionDrop;
        const float dropSpeed = state.ejectionDropDistance / dropDuration;
        endVelocity = Scale(ejectionDownDirection, dropSpeed);
    } else if (state.totalElapsed < holdEnd) {
        state.phase = LockedWingLaunchPhase::kPreIgnitionHold;
    } else if (state.totalElapsed < ignitionEnd) {
        state.phase = LockedWingLaunchPhase::kIgnitionRamp;
        const float ignitionElapsed = state.totalElapsed - holdEnd;
        speedRate = SmoothStep(ignitionElapsed / rampDuration);
    } else {
        state.phase = LockedWingLaunchPhase::kCruise;
        speedRate = 1.0f;
    }

    const float dropOverlap = (std::max)(
        (std::min)(state.totalElapsed, dropDuration)
            - (std::min)(previousElapsed, dropDuration),
        0.0f);
    const float ignitionT0 = std::clamp(
        (previousElapsed - holdEnd) / rampDuration, 0.0f, 1.0f);
    const float ignitionT1 = std::clamp(
        (state.totalElapsed - holdEnd) / rampDuration, 0.0f, 1.0f);
    const float ignitionTravelTime = rampDuration
        * (SmoothStepIntegral(ignitionT1)
            - SmoothStepIntegral(ignitionT0));
    const float cruiseOverlap = (std::max)(
        state.totalElapsed - (std::max)(previousElapsed, ignitionEnd),
        0.0f);
    if (state.phase == LockedWingLaunchPhase::kIgnitionRamp) {
        endVelocity = Scale(flightDirection, state.baseBulletSpeed * speedRate);
    }
    ReepEngine::Vector3 frameDisplacement = Scale(
        ejectionDownDirection,
        (state.ejectionDropDistance / dropDuration) * dropOverlap);
    frameDisplacement = Add(
        frameDisplacement,
        Scale(
            flightDirection,
            state.baseBulletSpeed * ignitionTravelTime));
    // A new shot already starts at this frame's muzzle. After that, fade
    // out the rail motion at the same rate as the missile's thrust builds.
    const float launchOverlap = (std::min)(state.totalElapsed, ignitionEnd) - previousElapsed;
    if (!state.firstUpdate && projectileRailMotionAdapter_
        && launchOverlap > 0.0f && safeDeltaTime > kMinimumVectorLength) {
        const float railWeight = std::clamp(
            (launchOverlap - ignitionTravelTime) / safeDeltaTime, 0.0f, 1.0f);
        const ReepEngine::Vector3 railDisplacement =
            projectileRailMotionAdapter_->GetLockedWingLaunchRailDisplacement(bullet.GetPosition());
        frameDisplacement = Add(frameDisplacement, Scale(railDisplacement, railWeight));
    }
    state.firstUpdate = false;
    const ReepEngine::Vector3 startPosition = bullet.GetPosition();
    ReepEngine::Vector3 endPosition = Add(startPosition, frameDisplacement);
    state.sweep.count = 0;
    state.sweep.points[state.sweep.count++] = startPosition;
    state.homingReady = state.phase == LockedWingLaunchPhase::kCruise;
    if (state.homingReady) {
        if (previousPhase != LockedWingLaunchPhase::kCruise) {
            state.centerPosition = endPosition;
            if (Length(frameDisplacement) > kMinimumVectorLength) {
                state.sweep.points[state.sweep.count++] = endPosition;
            }
        }
        UpdateLockedWingHoming(instance, cruiseOverlap);
        if (cruiseOverlap > kMinimumVectorLength) {
            endPosition = AdvanceLockedWingHelix(state, flightDirection, endPosition, cruiseOverlap);
        }
    } else {
        state.visualFlightDirection = flightDirection;
        state.endVelocity = endVelocity;
    }
    if (state.sweep.count == 1) {
        state.sweep.points[state.sweep.count++] = endPosition;
    }
    frameDisplacement = {endPosition.x - startPosition.x, endPosition.y - startPosition.y, endPosition.z - startPosition.z};
    ReepEngine::Vector3 movementVelocity = safeDeltaTime > kMinimumVectorLength
        ? Scale(frameDisplacement, 1.0f / safeDeltaTime)
        : ReepEngine::Vector3{};

    if (previousPhase == LockedWingLaunchPhase::kEjectionDrop
        && state.phase != LockedWingLaunchPhase::kEjectionDrop) {
        ++lockedWingPreIgnitionHoldStartCount_;
    }
    if (static_cast<uint8_t>(previousPhase)
            < static_cast<uint8_t>(LockedWingLaunchPhase::kIgnitionRamp)
        && static_cast<uint8_t>(state.phase)
            >= static_cast<uint8_t>(LockedWingLaunchPhase::kIgnitionRamp)) {
        ++lockedWingIgnitionStartCount_;
    }
    if (previousPhase != LockedWingLaunchPhase::kCruise
        && state.phase == LockedWingLaunchPhase::kCruise) {
        ++lockedWingCruiseTransitionCount_;
    }

    const bool shouldIgnite =
        state.phase == LockedWingLaunchPhase::kIgnitionRamp
        || state.phase == LockedWingLaunchPhase::kCruise;
    if (shouldIgnite && !state.ignitionStarted) {
        state.ignitionStarted = true;
        if (lockedWingMissileExhaustController_) {
            state.exhaustHandle = lockedWingMissileExhaustController_->Start(
                state.exhaustHandle,
                bullet.GetPosition(),
                state.visualFlightDirection);
        }
        state.exhaustEnabled = state.exhaustHandle != 0;
    }

    if (!IsFinite(movementVelocity) || !IsFinite(state.endVelocity)) {
        ++lockedWingNonFiniteVelocityCount_;
        movementVelocity = {};
        state.endVelocity = {};
        state.sweep.count = 0;
    }
    state.currentSpeedRate = speedRate;
    bullet.SetVelocity(movementVelocity);
    bullet.SetVisualForwardOverride(state.visualFlightDirection, true);

    if (state.sequence == lastLockedWingShotSequence_) {
        lastLockedWingLaunchPhase_ = state.phase;
        hasLastLockedWingLaunchPhase_ = true;
        lastLockedWingLaunchElapsed_ = state.totalElapsed;
        lastLockedWingSpeedRate_ = speedRate;
        lastLockedWingCurrentSpeed_ = Length(state.endVelocity);
        lastLockedWingLaunchDirection_ = state.visualFlightDirection;
        lastLockedWingEjectionDownDirection_ = ejectionDownDirection;
        lastLockedWingRelativeVelocity_ = state.endVelocity;
        lastLockedWingExhaustEnabled_ = state.exhaustEnabled;
        lastLockedWingIgnitionStarted_ = state.ignitionStarted;
        lastLockedWingHomingReady_ = state.homingReady;
        lastLockedWingHomingEnabled_ = state.homingEnabled;
        switch (state.phase) {
        case LockedWingLaunchPhase::kEjectionDrop:
            lastLockedWingStatus_ = "翼下から下方向へ分離中です";
            break;
        case LockedWingLaunchPhase::kPreIgnitionHold:
            lastLockedWingStatus_ = "レール基準で点火前待機中です";
            break;
        case LockedWingLaunchPhase::kIgnitionRamp:
            lastLockedWingStatus_ = "噴射炎を点火し、加速中です";
            break;
        case LockedWingLaunchPhase::kCruise:
            if (state.homingEnabled) {
                lastLockedWingStatus_ = "保存した対象へ追尾巡航中です";
            } else if (state.targetLost) {
                lastLockedWingStatus_ = "対象喪失後の方向で直進巡航中です";
            } else {
                lastLockedWingStatus_ = "追尾無効で直進巡航中です";
            }
            break;
        }
    }
}

void PlayerBulletManager::UpdateLockedWingMissileExhaust(
    PlayerBulletInstance& instance) {
    if (instance.projectileType != PlayerProjectileType::kLockedWingShot
        || !instance.lockedWingLaunch) {
        return;
    }
    LockedWingLaunchState& state = *instance.lockedWingLaunch;
    if (!instance.bullet || instance.bullet->IsDead()) {
        if (state.exhaustHandle != 0 && lockedWingMissileExhaustController_) {
            lockedWingMissileExhaustController_->Stop(state.exhaustHandle);
        }
        state.exhaustHandle = 0;
        state.exhaustEnabled = false;
        state.exhaustFollowingDirection = false;
        if (state.sequence == lastLockedWingShotSequence_) {
            lastLockedWingExhaustEnabled_ = false;
        }
        return;
    }
    instance.bullet->SetVelocity(state.endVelocity);
    if (!lockedWingMissileExhaustController_ || !state.exhaustEnabled || state.exhaustHandle == 0) {
        state.exhaustFollowingDirection = false;
        return;
    }
    if (!lockedWingMissileExhaustController_->UpdateMissile(
            state.exhaustHandle,
            instance.bullet->GetPosition(),
            state.visualFlightDirection,
            {state.sweep.points.data(), state.sweep.count})) {
        state.exhaustHandle = 0;
        state.exhaustEnabled = false;
        state.exhaustFollowingDirection = false;
        if (state.sequence == lastLockedWingShotSequence_) {
            lastLockedWingExhaustEnabled_ = false;
        }
    } else {
        state.exhaustFollowingDirection = true;
    }
}

void PlayerBulletManager::DrawLockedWingMissileIgnitionImGui() {
#ifdef USE_IMGUI
    ImGui::SeparatorText("ミサイル分離・待機・点火");
    ImGui::DragFloat(
        "下方分離時間##MissileDropDuration",
        &lockedWingEjectionDropDuration_,
        0.005f,
        kMinWingDropSeconds,
        kMaxWingDropSeconds,
        "%.3f 秒");
    ImGui::DragFloat(
        "下方分離距離##MissileDropDistance",
        &lockedWingEjectionDropDistance_,
        0.01f,
        kMinWingDropDistance,
        kMaxWingDropDistance,
        "%.2f");
    ImGui::DragFloat(
        "点火前待機時間##MissilePreIgnitionHold",
        &lockedWingPreIgnitionHoldDuration_,
        0.01f,
        kMinWingHoldSeconds,
        kMaxWingHoldSeconds,
        "%.2f 秒");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(
            "翼下から少し下へ分離した後、\n"
            "ミサイルエンジンを点火するまで待つ時間です。");
    }
    ImGui::DragFloat(
        "点火加速時間##MissileIgnitionRamp",
        &lockedWingIgnitionRampDuration_,
        0.005f,
        kMinWingIgnitionRampSeconds,
        kMaxWingIgnitionRampSeconds,
        "%.3f 秒");
    const float ignitionStart =
        lockedWingEjectionDropDuration_
        + lockedWingPreIgnitionHoldDuration_;
    ImGui::Text("点火開始までの合計時間: %.3f 秒", ignitionStart);
    ImGui::Text(
        "通常速度到達までの合計時間: %.3f 秒",
        ignitionStart + lockedWingIgnitionRampDuration_);
    if (ImGui::Button(
            "分離・待機・点火を推奨値へ戻す##ResetMissileIgnitionSettings")) {
        lockedWingEjectionDropDuration_ = kDefaultWingDropSeconds;
        lockedWingEjectionDropDistance_ = kDefaultWingDropDistance;
        lockedWingPreIgnitionHoldDuration_ = kDefaultWingHoldSeconds;
        lockedWingIgnitionRampDuration_ =
            kDefaultWingIgnitionRampSeconds;
    }

    ImGui::SeparatorText("直近ミサイルの状態");
    ImGui::Text(
        "現在フェーズ: %s",
        hasLastLockedWingLaunchPhase_
            ? ToJapanesePhase(lastLockedWingLaunchPhase_)
            : "なし");
    ImGui::Text("経過時間: %.3f 秒", lastLockedWingLaunchElapsed_);
    ImGui::Text("現在速度倍率: %.3f", lastLockedWingSpeedRate_);
    ImGui::Text("現在速度: %.3f", lastLockedWingCurrentSpeed_);
    ImGui::Text(
        "現在飛行方向: %.3f, %.3f, %.3f",
        lastLockedWingLaunchDirection_.x,
        lastLockedWingLaunchDirection_.y,
        lastLockedWingLaunchDirection_.z);
    ImGui::Text(
        "現在分離下方向: %.3f, %.3f, %.3f",
        lastLockedWingEjectionDownDirection_.x,
        lastLockedWingEjectionDownDirection_.y,
        lastLockedWingEjectionDownDirection_.z);
    ImGui::Text(
        "排気有効: %s",
        ToJapaneseBool(lastLockedWingExhaustEnabled_));
    ImGui::Text(
        "点火開始済み: %s",
        ToJapaneseBool(lastLockedWingIgnitionStarted_));
    ImGui::Text(
        "追尾準備完了: %s",
        ToJapaneseBool(lastLockedWingHomingReady_));
    ImGui::Text(
        "追尾有効: %s",
        ToJapaneseBool(lastLockedWingHomingEnabled_));
    ImGui::Text(
        "対象方向を追尾へ使用: %s",
        ToJapaneseBool(lastLockedWingHomingEnabled_));
    ImGui::TextUnformatted("分離・待機中はレールに追従し、点火加速に合わせて追従を解除します。");
    ImGui::Text("カメラ速度を未加算: はい");

    ImGui::SeparatorText("分離・待機・点火の統計");
    ImGui::Text("下方分離開始回数: %zu", lockedWingEjectionDropStartCount_);
    ImGui::Text(
        "待機開始回数: %zu",
        lockedWingPreIgnitionHoldStartCount_);
    ImGui::Text("点火開始回数: %zu", lockedWingIgnitionStartCount_);
    ImGui::Text("巡航移行回数: %zu", lockedWingCruiseTransitionCount_);
    ImGui::Text(
        "不正方向の代替使用回数: %zu",
        lockedWingDirectionFallbackCount_);
    ImGui::Text(
        "非有限速度検出数: %zu",
        lockedWingNonFiniteVelocityCount_);
#endif
}
