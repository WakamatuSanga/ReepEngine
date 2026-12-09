#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "VolumetricCloudPass.h"
#include "Engine/Game/Player/FlightTuning.h"

#include "CloudVolume.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"

#include <algorithm>
#include <cmath>

namespace ReepEngine {

void VolumetricCloudPass::ConfigureStillTitleBackground() {
    passKind_ = PassKind::kTitleBackground;
    titleUsesGameplayAppearance_ = false;
    settings_.ConfigureStillTitleBackground();
    currentCloudFlowSpeed_ = 0.0f;
    externalBoostExtraFlowSpeed_ = 0.0f;
    cloudFlowPhase_ = previousCloudFlowPhase_ = 0.0f;
    accumulatedFlowOffset_ = {};
    sideBankTravel_ = 0.0f;
    accumulatedLayerFlowOffsets_ = {};
}

void VolumetricCloudPass::ConfigureTitleGameplayBackground(const VolumetricCloudPass& gameplay) {
    ConfigureStillTitleBackground();
    settings_ = gameplay.settings_;
    settings_.debugViewMode = DebugViewMode::kFinal;
    settings_.forceMode = ForceMode::kNone;
    titleUsesGameplayAppearance_ = true;
    hasValidCloudBuffer_ = false;
}

void VolumetricCloudPass::ConfigureTitleForegroundCopy(
    const Camera* camera, const CloudVolume* source, CloudVolume* copy) {
    if (!source || !copy) return;
    ConfigureStillTitleBackground();
    const auto bounds = ResolveCloudVolume(camera, source);
    auto parameters = source->GetParameters();
    parameters.center = bounds.center;
    parameters.halfExtents = bounds.halfExtents;
    // Keep the source noise and physical dimensions. The lower-screen copy is
    // viewed at a grazing angle: the background's 10.6-unit boundary fade erased
    // nearly the entire visible slice. Use a shorter, still smooth edge here.
    parameters.edgeFade = 0.02f;
    parameters.density *= 2.0f;
    copy->SetParameters(parameters);
    passKind_ = PassKind::kTitleForeground;
    settings_.ConfigureTitleForegroundCopy();
}

VolumetricCloudPass::ProjectedBounds VolumetricCloudPass::BuildTitleBackgroundBounds(
    const Camera* camera, const CloudVolume* cloudVolume) const {
    ProjectedBounds result = BuildProjectedBounds(camera, cloudVolume);
    // The same shader also draws independent sky planes ABOVE the volume AABB.
    // Its box-only scissor/cull is not a valid bound for those background layers.
    if (camera && cloudVolume && (settings_.enableFarCloudLayer || settings_.enableCloudSeaLayer ||
        (titleUsesGameplayAppearance_ && renderStyleComparison::IsTargetBackground()))) {
        result.isVisible = true;
        result.isPassSkipped = !settings_.isEnabled || settings_.forceMode == ForceMode::kForceSkip;
        result.useFullScreenScissor = true;
        result.scissorRect = MakeFullScreenScissor();
        result.scissorAreaRatio = 1.0f;
        result.isFullScreenFallback = true;
    }
    return result;
}

VolumetricCloudPass::ResolvedCloudVolume VolumetricCloudPass::ResolveCloudVolume(
    const Camera* camera,
    const CloudVolume* cloudVolume) const {
    ResolvedCloudVolume resolved{};
    if (!cloudVolume) {
        return resolved;
    }

    const CloudVolume::Parameters& parameters = cloudVolume->GetParameters();
    resolved.center = parameters.center;
    resolved.halfExtents = parameters.halfExtents;

    if (!settings_.useCameraRelativeCloudVolume || !camera) {
        return resolved;
    }

    const Vector3 cameraPosition = camera->GetViewTranslate();
    const Vector3 cameraForward = GetCameraForward(camera);
    const float behindDistance = (std::max)(0.0f, settings_.cloudBehindCameraDistance);
    const float nearDistance = (std::min)(settings_.cloudNearDistance, -behindDistance);
    const float farDistance = (std::max)(settings_.cloudFarDistance, nearDistance + 1.0f);
    const float distanceDepth = farDistance - nearDistance;
    const float effectiveDepth = (std::max)((std::max)(settings_.cloudVolumeDepth, distanceDepth), 1.0f);
    const float centerDistance = (farDistance + nearDistance) * 0.5f;

    resolved.center = {
        cameraPosition.x + cameraForward.x * centerDistance,
        cameraPosition.y + cameraForward.y * centerDistance,
        cameraPosition.z + cameraForward.z * centerDistance
    };
    resolved.halfExtents = {
        (std::max)(settings_.cloudVolumeWidth * 0.5f, 1.0f),
        (std::max)(settings_.cloudVolumeHeight * 0.5f, 1.0f),
        (std::max)(effectiveDepth * 0.5f, 1.0f)
    };

    if (settings_.keepCameraBelowClouds) {
        const float layerThickness = (std::max)(settings_.cloudLayerThickness, 1.0f);
        const float cloudBottomY = cameraPosition.y + (std::max)(settings_.cameraToCloudBottom, 0.0f) + settings_.cloudHeightOffset;
        const float cloudTopY = cloudBottomY + layerThickness;
        resolved.center.y = (cloudBottomY + cloudTopY) * 0.5f;
        resolved.halfExtents.y = layerThickness * 0.5f;
    } else {
        resolved.center.y = cameraPosition.y + settings_.cloudHeightOffset;
        resolved.halfExtents.y = (std::max)(settings_.cloudVolumeHeight * 0.5f, 1.0f);
    }

    if(UsesGameplayAppearance()&&renderStyleComparison::IsTargetBackground()&&renderStyleComparison::GetSettings().presentation.stage>=3){
        const auto& c=renderStyleComparison::GetCloudSettings();
        resolved.center.y=cameraPosition.y-std::clamp(c.seaBelow,10.f,120.f);
        resolved.halfExtents.y=std::clamp(c.seaThickness,10.f,100.f)*.5f;
        resolved.halfExtents.x=std::clamp(c.seaWidth,60.f,400.f)*.5f;
        resolved.halfExtents.z=std::clamp(c.seaDepth,80.f,500.f)*.5f;
    }
    if(UsesGameplayAppearance()&&renderStyleComparison::IsTargetBackground()&&renderStyleComparison::GetSettings().presentation.stage>=3&&renderStyleComparison::GetCloudSettings().depthLayout){
        // Bound the union, while density uses a separate unchanged lower sea slab.
        resolved.center.y=cameraPosition.y-5;resolved.halfExtents.y=65;
        resolved.halfExtents.x=(std::max)(resolved.halfExtents.x,120.f);
    }
    return resolved;
}

Vector3 VolumetricCloudPass::ResolveCloudFlowDirection(const Camera* camera) const {
    // Flow follows progression, not the cosmetic follow/look/bank camera.
    // The render camera remains authoritative for volume placement and depth.
    const Vector3 cameraForward = flowReferenceRig_ && flowReferenceRig_->UsesGameplayComposition()
        ? flowReferenceRig_->GetBaseForward() : GetCameraForward(camera);
    Vector3 direction = settings_.fixedCloudFlowDirection;

    switch (settings_.cloudFlowDirectionMode) {
    case CloudFlowDirectionMode::kFixed:
        direction = settings_.fixedCloudFlowDirection;
        break;
    case CloudFlowDirectionMode::kTowardCamera:
    case CloudFlowDirectionMode::kNegativeCameraForward:
        direction = { -cameraForward.x, -cameraForward.y, -cameraForward.z };
        break;
    case CloudFlowDirectionMode::kAwayFromCamera:
    case CloudFlowDirectionMode::kCameraForward:
        direction = cameraForward;
        break;
    default:
        direction = { -cameraForward.x, -cameraForward.y, -cameraForward.z };
        break;
    }

    if (settings_.invertCloudFlowDirection) {
        direction = { -direction.x, -direction.y, -direction.z };
    }

    return Normalize(direction);
}

Vector3 VolumetricCloudPass::GetCameraForward(const Camera* camera) {
    if (!camera) {
        return { 0.0f, 0.0f, 1.0f };
    }

    const Matrix4x4& matrix = camera->GetWorldMatrix();
    return Normalize({ matrix.m[2][0], matrix.m[2][1], matrix.m[2][2] });
}

bool VolumetricCloudPass::ContainsPoint(const ResolvedCloudVolume& volume, const Vector3& point) {
    const Vector3 min = {
        volume.center.x - volume.halfExtents.x,
        volume.center.y - volume.halfExtents.y,
        volume.center.z - volume.halfExtents.z
    };
    const Vector3 max = {
        volume.center.x + volume.halfExtents.x,
        volume.center.y + volume.halfExtents.y,
        volume.center.z + volume.halfExtents.z
    };

    return
        point.x >= min.x && point.x <= max.x &&
        point.y >= min.y && point.y <= max.y &&
        point.z >= min.z && point.z <= max.z;
}

std::array<Vector3, 8> VolumetricCloudPass::GetCorners(const ResolvedCloudVolume& volume) {
    const Vector3 min = {
        volume.center.x - volume.halfExtents.x,
        volume.center.y - volume.halfExtents.y,
        volume.center.z - volume.halfExtents.z
    };
    const Vector3 max = {
        volume.center.x + volume.halfExtents.x,
        volume.center.y + volume.halfExtents.y,
        volume.center.z + volume.halfExtents.z
    };

    return {
        Vector3{ min.x, min.y, min.z },
        Vector3{ max.x, min.y, min.z },
        Vector3{ min.x, max.y, min.z },
        Vector3{ max.x, max.y, min.z },
        Vector3{ min.x, min.y, max.z },
        Vector3{ max.x, min.y, max.z },
        Vector3{ min.x, max.y, max.z },
        Vector3{ max.x, max.y, max.z }
    };
}

void VolumetricCloudPass::UpdateCloudFlow(const Camera* camera, const CloudVolume* cloudVolume) {
    Vector3 flowDirection = ResolveCloudFlowDirection(camera);
    currentCloudFlowDirection_ = flowDirection;

    const float boostExtraSpeed = settings_.useBoostFlowMultiplier ? std::clamp(externalBoostExtraFlowSpeed_, 0.0f, 30.0f) : 0.0f;
    const float multiplier = settings_.useBoostFlowMultiplier ? externalFlowMultiplier_ : 1.0f;
    currentCloudFlowSpeed_ = settings_.enableCloudFlow ? GetCloudBaseFlowSpeed() * multiplier + boostExtraSpeed : 0.0f;

    const float elapsedTime = cloudVolume->GetElapsedTime();
    float deltaTime = 0.0f;
    if (std::isfinite(elapsedTime)) {
        if (hasPreviousCloudElapsedTime_) {
            deltaTime = elapsedTime - previousCloudElapsedTime_;
            if (deltaTime < 0.0f) {
                accumulatedFlowOffset_ = {};
                sideBankTravel_ = 0.0f;
                accumulatedLayerFlowOffsets_ = {};
                cloudFlowPhase_ = 0.0f;
                previousCloudFlowPhase_ = 0.0f;
                cloudFlowPhaseIncreasing_ = true;
                cloudFlowPhaseDecreasedWarning_ = false;
                deltaTime = 0.0f;
            }
        }
        previousCloudElapsedTime_ = elapsedTime;
        hasPreviousCloudElapsedTime_ = true;
    }
    constexpr float kMaxCloudStepSeconds = 1.0f / 15.0f;
    const float safeDeltaTime = std::clamp(std::isfinite(deltaTime) ? deltaTime : 0.0f, 0.0f, kMaxCloudStepSeconds);
    // Integrate scalar travel and noise position continuously across speed edits.
    // Neither a speed edit nor a turn may rotate/re-scale past travel.
    previousCloudFlowPhase_ = cloudFlowPhase_;
    cloudFlowPhase_ += currentCloudFlowSpeed_ * safeDeltaTime;
    if (!std::isfinite(cloudFlowPhase_)) {
        cloudFlowPhase_ = previousCloudFlowPhase_;
    }
    cloudFlowPhaseIncreasing_ = cloudFlowPhase_ + 0.0001f >= previousCloudFlowPhase_;
    if (!cloudFlowPhaseIncreasing_) {
        cloudFlowPhaseDecreasedWarning_ = true;
    }

    if (settings_.enableCloudFlow && gameplayFlowActive_ && flowReferenceRig_ && flowReferenceRig_->HasGameplayRail()) {
        // 中ボス戦でレールが減速・停止した分だけ、左右の雲は通常巡航の速さで流し続ける。
        const float hold = 1.0f - flowReferenceRig_->GetExternalEncounterRailSpeedMultiplier();
        const float cruiseSpeed = flowReferenceRig_->GetBaseRailSpeed() * flowReferenceRig_->GetExistingRailSpeedScale();
        sideBankTravel_ += (std::max)(0.0f, cruiseSpeed) * hold * safeDeltaTime;
    }

    const float travel = currentCloudFlowSpeed_ * safeDeltaTime;
    accumulatedFlowOffset_.x += flowDirection.x * travel;
    accumulatedFlowOffset_.y += flowDirection.y * travel;
    accumulatedFlowOffset_.z += flowDirection.z * travel;
    const float horizontalLength = std::hypot(flowDirection.x, flowDirection.z);
    const Vector2 horizontal = horizontalLength > 0.0001f
        ? Vector2{ flowDirection.x / horizontalLength, flowDirection.z / horizontalLength }
        : Vector2{ 0.0f, -1.0f };
    accumulatedLayerFlowOffsets_.x += horizontal.x * settings_.farCloudFlowSpeed * safeDeltaTime;
    accumulatedLayerFlowOffsets_.y += horizontal.y * settings_.farCloudFlowSpeed * safeDeltaTime;
    accumulatedLayerFlowOffsets_.z += horizontal.x * settings_.cloudSeaFlowSpeed * safeDeltaTime;
    accumulatedLayerFlowOffsets_.w += horizontal.y * settings_.cloudSeaFlowSpeed * safeDeltaTime;
    constantData_->accumulatedFlowOffset = {
        accumulatedFlowOffset_.x, accumulatedFlowOffset_.y, accumulatedFlowOffset_.z, 0.0f };
    constantData_->accumulatedLayerFlowOffsets = accumulatedLayerFlowOffsets_;
    constantData_->cloudFlowDirectionSpeed = {
        flowDirection.x,
        flowDirection.y,
        flowDirection.z,
        currentCloudFlowSpeed_
    };
    constantData_->cloudTime = cloudFlowPhase_;
    constantData_->enableCloudFlow = settings_.enableCloudFlow ? 1u : 0u;
    constantData_->cloudRawTime = std::isfinite(elapsedTime) ? elapsedTime : 0.0f;
    constantData_->padding4 = 0.0f;
}
float VolumetricCloudPass::GetCloudBaseFlowSpeed() const {
    return std::clamp(gameplayFlowActive_ ? FlightTuning::Get().cloudSpeed : settings_.cloudBaseFlowSpeed, 0.0f, VolumetricCloudSettings::kMaxBaseFlowSpeed);
}

} // namespace ReepEngine
