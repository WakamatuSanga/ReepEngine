#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "PlayerJetExhaustController.h"
#include "BoostController.h"
#include "Player.h"
#include "PlayerJetExhaustBeamCore.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"
#include <algorithm>
#include <cmath>

namespace {
    constexpr float kMinVectorLength = 0.00001f;
    struct VisualBasis {
        ReepEngine::Vector3 right{ 1.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 up{ 0.0f, 1.0f, 0.0f };
        ReepEngine::Vector3 forward{ 0.0f, 0.0f, 1.0f };
    };

    ReepEngine::Vector3 AddVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    ReepEngine::Vector3 ScaleVector3(const ReepEngine::Vector3& value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    ReepEngine::Vector3 NegateVector3(const ReepEngine::Vector3& value) {
        return { -value.x, -value.y, -value.z };
    }

    float Length(const ReepEngine::Vector3& value) {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
        const float length = Length(value);
        if (length <= kMinVectorLength || !std::isfinite(length)) {
            return fallback;
        }
        return { value.x / length, value.y / length, value.z / length };
    }

    float LerpFloat(float start, float end, float t) {
        return start + (end - start) * t;
    }

    VisualBasis MakeBasisFromRotation(const ReepEngine::Vector3& rotation, const ReepEngine::Vector3& fallbackForward) {
        const ReepEngine::Matrix4x4 matrix = ReepEngine::matrixMath::MakeAffine({ 1.0f, 1.0f, 1.0f }, rotation, { 0.0f, 0.0f, 0.0f });
        VisualBasis basis;
        basis.right = Normalize({ matrix.m[0][0], matrix.m[0][1], matrix.m[0][2] }, { 1.0f, 0.0f, 0.0f });
        basis.up = Normalize({ matrix.m[1][0], matrix.m[1][1], matrix.m[1][2] }, { 0.0f, 1.0f, 0.0f });
        basis.forward = Normalize({ matrix.m[2][0], matrix.m[2][1], matrix.m[2][2] }, fallbackForward);
        return basis;
    }

}

void PlayerJetExhaustController::Update(float deltaTime) {
    if (!player_) return;
    displayOpacity_ = 1.0f;
    displayLocalParticles_ = false;
    const float visual=renderStyleComparison::PlayerDisplayScale();
    UpdateVisualPose(deltaTime, player_->GetDisplayWorldPosition(), player_->GetVisualModelRotation(),
        player_->GetBaseForward(), { visual, visual, visual },
        boostController_ ? boostController_->GetCurrentBoostPower() : 0.0f);
}

void PlayerJetExhaustController::UpdateDisplay(float deltaTime, const ReepEngine::Transform& transform,
    float referenceModelScale, float displayBoost, float opacity, bool nozzleLocalParticles) {
    if (referenceModelScale <= 0.0f) return;
    displayOpacity_ = std::clamp(opacity, 0.0f, 1.0f);
    displayLocalParticles_ = nozzleLocalParticles;
    const ReepEngine::Vector3 scale = { transform.scale.x / referenceModelScale,
        transform.scale.y / referenceModelScale, transform.scale.z / referenceModelScale };
    UpdateVisualPose(deltaTime, transform.translate, transform.rotate, { 0.0f, 0.0f, 1.0f }, scale, displayBoost);
}

void PlayerJetExhaustController::ResetDisplayState() {
    // Presentation owners call this only while hidden, including the gameplay entry.
    // Keep the preset and GPU allocations; retire just this exhaust's transient state.
    if (particleSystem_) particleSystem_->ResetParticlePool();
    if (beamCore_) beamCore_->ResetDisplayHistory();
    smoothedBoostPower_ = 0.0f;
    displayOpacity_ = 1.0f;
    displayLocalParticles_ = false;
}

PlayerJetExhaustController::DisplayBounds PlayerJetExhaustController::GetUnboostedDisplayBounds() const {
    const float nozzle = std::fabs(nozzleBackOffset_) + std::fabs(nozzleUpOffset_) + std::fabs(nozzleSideOffset_);
    const auto beam = beamCore_ ? beamCore_->GetUnboostedDisplayBounds() : ReepEngine::Vector2{};
    // Conservative reach of the existing unboosted outer-flame cone, including
    // maximum lifetime/speed and every billboard corner; no preset is modified.
    const bool outer = !beamCore_ || beamCore_->IsOuterParticlesEnabled();
    const float travel = outer ? outerExhaustSpeed_ * 1.15f * outerLifeTimeMax_ + emitterConeHeight_ * 1.1f : 0.0f;
    const float billboard = outer ? (std::max)(outerStartSize_, outerEndSize_) * outerParticleScale_ * 0.707107f : 0.0f;
    const float angle = coneAngleDegrees_ * 1.1f * 3.14159265358979323846f / 180.0f;
    const float radial = travel * std::tan(angle) + billboard;
    return {nozzle + (std::max)(beam.x, travel + billboard), nozzle + (std::max)(beam.y, radial)};
}

void PlayerJetExhaustController::UpdateVisualPose(float deltaTime, const ReepEngine::Vector3& position,
    const ReepEngine::Vector3& rotation, const ReepEngine::Vector3& forward, const ReepEngine::Vector3& nozzleScale, float boostPower) {
    ++updateCount_;
    if (!particleSystem_ || !camera_) {
        return;
    }

    constexpr float kMaxJetExhaustStepSeconds = 1.0f / 15.0f;
    const float safeDeltaTime = std::clamp(deltaTime, 0.0f, kMaxJetExhaustStepSeconds);
    const float targetBoostPower = std::clamp(boostPower, 0.0f, 1.0f);
    const float smoothT = std::clamp(safeDeltaTime * boostSmoothSpeed_, 0.0f, 1.0f);
    smoothedBoostPower_ = LerpFloat(smoothedBoostPower_, targetBoostPower, smoothT);

    currentLengthMultiplier_ = LerpFloat(1.0f, boostLengthMultiplier_, smoothedBoostPower_);
    currentSpeedMultiplier_ = LerpFloat(1.0f, boostSpeedMultiplier_, smoothedBoostPower_);
    currentSpawnRateMultiplier_ = LerpFloat(1.0f, boostSpawnRateMultiplier_, smoothedBoostPower_);
    currentBrightness_ = brightness_ * LerpFloat(1.0f, boostBrightnessMultiplier_, smoothedBoostPower_);

    const VisualBasis basis = MakeBasisFromRotation(rotation, forward);
    currentNozzlePosition_ = AddVector3(
        AddVector3(
            AddVector3(position, ScaleVector3(basis.forward, -nozzleBackOffset_ * nozzleScale.z)),
            ScaleVector3(basis.up, nozzleUpOffset_ * nozzleScale.y)),
        ScaleVector3(basis.right, nozzleSideOffset_ * nozzleScale.x));
    currentExhaustDirection_ = invertExhaustDirection_ ? basis.forward : NegateVector3(basis.forward);
    currentExhaustDirection_ = Normalize(currentExhaustDirection_, NegateVector3(forward));
    const bool shouldEmit = enableJetExhaust_ && displayOpacity_ > 0.0f && (!hideWhenPlayerDead_ || isPlayerAlive_);
    if (beamCore_) {
        beamCore_->Update(
            currentNozzlePosition_,
            currentExhaustDirection_,
            basis.right,
            camera_,
            smoothedBoostPower_,
            safeDeltaTime,
            shouldEmit);
    }

    ApplyRuntimeSettings(safeDeltaTime);
    particleSystem_->SetDeltaTime(safeDeltaTime);
    particleSystem_->SetParticleInfluenceEnabled(false);
    particleSystem_->SetRailParticleFlow(
        affectedByRailFlow_ && !displayLocalParticles_,
        camera_->GetTranslate(),
        currentExhaustDirection_,
        exhaustSpeed_ * currentSpeedMultiplier_,
        railFlowScale_,
        24.0f,
        8.0f);
    if (displayLocalParticles_) {
        // Title and the stage-start lateral pass opt in. All particles retain
        // their nozzle-relative position/velocity instead of the old camera yaw.
        const auto& emitters = particleSystem_->GetState().emitters;
        for (size_t i = 0; i < emitters.size(); ++i) {
            auto emitter = emitters[i];
            emitter.position = {};
            emitter.direction = { 0.0f, 0.0f, invertExhaustDirection_ ? 1.0f : -1.0f };
            particleSystem_->SetEmitterRuntime(i, emitter);
        }
        const auto particleToWorld = ReepEngine::matrixMath::MakeAffine({ 1, 1, 1 }, rotation, currentNozzlePosition_);
        particleSystem_->Update(camera_, &particleToWorld);
    } else {
        particleSystem_->Update(camera_);
    }
    UpdateDebugObjects();
}

