#include "VolumetricCloudSettings.h"
#include <algorithm>
#include <tuple>

namespace ReepEngine {

void VolumetricCloudSettings::SetSampling(float resolution, bool depthAware, int interval, float view, float light) {
    appearanceMode = AppearanceMode::kLegacy;
    cloudResolutionScale = resolution;
    enableDepthAwareUpsample = depthAware;
    cloudRenderInterval = interval;
    viewStepScale = view;
    lightStepScale = light;
}
void VolumetricCloudSettings::ApplyDefaultSampling(float resolution) {
    SetSampling(resolution, true, 1, 1.50f, 0.25f);
    depthThreshold = 0.0500f;
    debugViewMode = DebugViewMode::kFinal;
}
bool VolumetricCloudSettings::ApplyTunedCandidate() {
    const auto before = *this;
    appearanceMode = AppearanceMode::kLegacy;
    // Sampling-only candidate. Shape, density, lighting and layer settings are
    // intentionally inherited from the settings at trial entry.
    useLowResolutionCloud = true;
    cloudResolutionScale = 0.25f;
    cloudRenderInterval = 1;
    viewStepScale = 0.75f;
    lightStepScale = 0.50f;
    return !(*this == before);
}
bool VolumetricCloudSettings::ApplyAppearanceCandidate(AppearanceMode mode) {
    const auto before = *this;
    ApplyTunedCandidate();
    appearanceMode = mode;
    if (mode != AppearanceMode::kLegacy) volumeEdgeFadeDistance = 4.5f;
    return !(*this == before);
}
void VolumetricCloudSettings::ApplyDefaultVolume(float farDistance, float width, float depth) {
    useCameraRelativeCloudVolume = true;
    cloudNearDistance = -5.0f;
    cloudFarDistance = farDistance;
    cloudBehindCameraDistance = 5.0f;
    cloudHeightOffset = -50.3f;
    cloudVolumeWidth = width;
    cloudVolumeHeight = 1.0f;
    cloudVolumeDepth = depth;
    keepCameraBelowClouds = true;
    cameraToCloudBottom = 0.0f;
}
void VolumetricCloudSettings::ApplyStartupDefaults() {
    // Initialization, like the former preferred + partial reset sequence, leaves
    // unmentioned options alone when the same pass is initialized again.
    isEnabled = true;
    forceMode = ForceMode::kNone;
    ApplyPreferredValues(true);
}
bool VolumetricCloudSettings::ResetDefaults() {
    const auto before = *this;
    isEnabled = true;
    forceMode = ForceMode::kNone;
    ApplyDefaultSampling(0.125f);
    ApplyDefaultVolume(188.0f, 150.0f, 1.0f);
    return !(*this == before);
}
void VolumetricCloudSettings::ApplyPreferredValues(bool startup) {
    ApplyDefaultSampling(startup ? 0.125f : 1.0f);
    ApplyDefaultVolume(startup ? 188.0f : 250.0f, startup ? 150.0f : 226.0f, startup ? 1.0f : 262.0f);

    useLowResolutionCloud = true;
    enableCloudComposite = true;
    enableGameplayObjectPreserve = true;
    preservePlayerFromLowResCloud = true;
    preserveEnemyFromLowResCloud = true;
    preserveBulletFromLowResCloud = true;
    enableCloudDepthTest = true;
    enableGameplayObjectMask = false;
    cloudOverGameplayObjectStrength = 0.2f;
    foregroundCloudAlphaReduction = 0.8f;
    cloudCompositeDebugMode = 0;
    enableCloudFlow = true;
    cloudFlowDirectionMode = CloudFlowDirectionMode::kTowardCamera;
    invertCloudFlowDirection = false;
    cloudBaseFlowSpeed = 20.0f / 3.0f;
    farCloudFlowSpeed = 0.35f / 3.0f;
    useBoostFlowMultiplier = true;
    cloudLayerThickness = 36.0f;
    cloudBottomFade = 0.1f;
    cloudTopFade = 0.1f;
    enableNearCameraCloudFade = true;
    nearFadeStart = 0.0f;
    nearFadeEnd = 8.4f;
    nearDensityScale = 0.34f;
    enableCloudBottomShaping = true;
    cloudBottomFlattenStrength = 0.0f;
    cloudBottomSmoothness = 0.30f;
    cloudBottomNoiseSuppression = 0.40f;
    cloudBottomDensity = 0.64f;
    cloudBottomUndulationStrength = 1.0f;
    cloudBottomUndulationScale = 0.052f;
    cloudBoundarySoftness = 0.86f;
    cloudDetailNoiseNearBottom = 1.0f;
    enableVolumeEdgeFade = true;
    volumeEdgeFadeDistance = 10.6f;
    enableCloudSeaLayer = true;
    cloudSeaUseCameraRelative = true;
    cloudSeaDistance = 180.0f;
    cloudSeaHeight = 22.0f;
    cloudSeaWidth = 360.0f;
    cloudSeaDepth = 320.0f;
    cloudSeaAlpha = 0.42f;
    cloudSeaFlowSpeed = 8.9f / 3.0f;
    cloudSeaNoiseScale = 0.045f;
    cloudSeaSoftness = 0.38f;
    cloudSeaColor = { 230.0f / 255.0f, 242.0f / 255.0f, 1.0f, 1.0f };
}
bool VolumetricCloudSettings::ApplyUserPreferredPreset() {
    const auto before = *this;
    ApplyPreferredValues(false);
    return !(*this == before);
}
bool VolumetricCloudSettings::ApplyQualityPreset(QualityPreset preset) {
    const auto before = std::tuple{appearanceMode, useLowResolutionCloud, enableCloudComposite, cloudResolutionScale, enableDepthAwareUpsample, cloudRenderInterval, viewStepScale, lightStepScale};
    appearanceMode = AppearanceMode::kLegacy;
    if (preset == QualityPreset::kDirect) {
        useLowResolutionCloud = false;
        cloudRenderInterval = 1;
        viewStepScale = lightStepScale = 1.0f;
    } else {
        useLowResolutionCloud = true;
        enableCloudComposite = true;
        switch (preset) {
        case QualityPreset::kHigh: SetSampling(0.5f, true, 1, 1.0f, 1.0f); break;
        case QualityPreset::kBalanced: SetSampling(0.5f, true, 1, 0.75f, 0.75f); break;
        case QualityPreset::kLight: SetSampling(0.25f, true, 1, 0.5f, 0.5f); break;
        case QualityPreset::kUltraLight: SetSampling(0.125f, false, 2, 0.35f, 0.35f); break;
        default: break;
        }
    }
    return before != std::tuple{appearanceMode, useLowResolutionCloud, enableCloudComposite, cloudResolutionScale, enableDepthAwareUpsample, cloudRenderInterval, viewStepScale, lightStepScale};
}
bool VolumetricCloudSettings::ApplyUnderCloudPreset() {
    const auto before = *this;
    appearanceMode = AppearanceMode::kLegacy;
    cloudFlowDirectionMode = CloudFlowDirectionMode::kTowardCamera;
    invertCloudFlowDirection = false;
    useCameraRelativeCloudVolume = true;
    keepCameraBelowClouds = true;
    cloudBaseFlowSpeed = 10.0f;
    cloudNearDistance = -5.0f;
    cloudBehindCameraDistance = 5.0f;
    cloudFarDistance = 200.0f;
    cloudVolumeWidth = 200.0f;
    cloudVolumeHeight = 90.0f;
    cloudVolumeDepth = 205.0f;
    cloudHeightOffset = 0.0f;
    cameraToCloudBottom = 16.0f;
    cloudLayerThickness = 90.0f;
    cloudBottomFade = 40.0f;
    cloudTopFade = 20.0f;
    enableNearCameraCloudFade = true;
    nearFadeStart = 0.0f;
    nearFadeEnd = 20.0f;
    nearDensityScale = 0.3f;
    enableCloudBottomShaping = true;
    cloudBottomFlattenStrength = 0.15f;
    cloudBottomSmoothness = 0.5f;
    cloudBottomNoiseSuppression = 0.15f;
    cloudBottomDensity = 0.8f;
    cloudBottomUndulationStrength = 8.0f;
    cloudBottomUndulationScale = 0.02f;
    cloudBoundarySoftness = 0.5f;
    cloudDetailNoiseNearBottom = 0.4f;
    enableVolumeEdgeFade = true;
    volumeEdgeFadeDistance = 20.0f;
    enableFarCloudLayer = true;
    farCloudDistance = 250.0f;
    farCloudHeight = 40.0f;
    farCloudScale = 0.012f;
    farCloudAlpha = 0.45f;
    farCloudFlowSpeed = 0.35f;
    enableCloudSeaLayer = true; cloudSeaDistance = 180.0f; cloudSeaHeight = 25.0f; cloudSeaAlpha = 0.35f;
    cloudSeaFlowSpeed = 10.0f; cloudSeaNoiseScale = 0.02f; cloudSeaSoftness = 0.5f;
    return !(*this == before);
}
bool VolumetricCloudSettings::ApplyCloudSeaPreset() {
    const auto before = *this;
    ApplyUnderCloudPreset();
    enableFarCloudLayer = true;
    farCloudAlpha = 0.55f;
    farCloudDistance = 300.0f;
    enableCloudSeaLayer = true; cloudSeaAlpha = 0.55f; cloudSeaDistance = 220.0f; cloudSeaDepth = 320.0f;
    cloudFarDistance = 250.0f;
    useLowResolutionCloud = true;
    enableDepthAwareUpsample = true;
    cloudResolutionScale = 0.25f;
    return !(*this == before);
}
bool VolumetricCloudSettings::ApplyFlyThroughPreset() {
    const auto before = *this;
    appearanceMode = AppearanceMode::kLegacy;
    enableCloudSeaLayer = true;
    cloudFlowDirectionMode = CloudFlowDirectionMode::kTowardCamera;
    invertCloudFlowDirection = false;
    useCameraRelativeCloudVolume = true;
    keepCameraBelowClouds = false;
    cloudNearDistance = -10.0f;
    cloudBehindCameraDistance = 10.0f;
    cloudFarDistance = 150.0f;
    cloudVolumeWidth = 180.0f;
    cloudVolumeHeight = 90.0f;
    cloudVolumeDepth = 170.0f;
    cloudHeightOffset = 8.0f;
    cameraToCloudBottom = 0.0f;
    cloudLayerThickness = 90.0f;
    cloudBottomFade = 20.0f;
    cloudTopFade = 20.0f;
    cloudBaseFlowSpeed = (std::max)(cloudBaseFlowSpeed, 10.0f);
    enableNearCameraCloudFade = true;
    nearFadeStart = 0.0f;
    nearFadeEnd = 12.0f;
    nearDensityScale = 0.6f;
    enableCloudBottomShaping = true;
    cloudBottomFlattenStrength = 0.2f;
    cloudBottomSmoothness = 0.25f;
    cloudBottomNoiseSuppression = 0.15f;
    cloudBottomDensity = 0.95f;
    enableFarCloudLayer = true;
    farCloudAlpha = 0.35f;
    return !(*this == before);
}
void VolumetricCloudSettings::ConfigureStillTitleBackground() {
    appearanceMode = AppearanceMode::kLegacy;
    // Only called on the title's own pass. Keep gameplay presets untouched.
    cloudResolutionScale = 0.5f;
    enableCloudFlow = false;
    cloudBaseFlowSpeed = 0.0f;
    useBoostFlowMultiplier = false;
    farCloudFlowSpeed = 0.0f;
    cloudSeaFlowSpeed = 0.0f;
    // Static world noise, rather than noise coordinates locked to the turning camera.
    cloudSeaUseCameraRelative = false;
    // Restore the background bank from before the foreground fill adjustment.
    cloudHeightOffset = -47.3f;
    enableCameraForwardTunnel = true;
    cameraForwardTunnelLength = 188.0f;
    cameraForwardTunnelRadius = 40.0f;
    cameraForwardTunnelClearStrength = 1.0f;
}
void VolumetricCloudSettings::ConfigureTitleForegroundCopy() {
    appearanceMode = AppearanceMode::kLegacy;
    volumeEdgeFadeDistance = 1.0f;
    enableCameraForwardTunnel = false;
    useCameraRelativeCloudVolume = false;
    enableFarCloudLayer = false;
    enableCloudSeaLayer = false;
    enableGameplayObjectPreserve = false;
    enableCloudInfluenceClear = false;
}
bool VolumetricCloudSettings::operator==(const VolumetricCloudSettings& rhs) const {
    return
        debugViewMode == rhs.debugViewMode &&
        forceMode == rhs.forceMode &&
        isEnabled == rhs.isEnabled &&
        useLowResolutionCloud == rhs.useLowResolutionCloud &&
        enableCloudComposite == rhs.enableCloudComposite &&
        enableDepthAwareUpsample == rhs.enableDepthAwareUpsample &&
        enableGameplayObjectPreserve == rhs.enableGameplayObjectPreserve &&
        preservePlayerFromLowResCloud == rhs.preservePlayerFromLowResCloud &&
        preserveEnemyFromLowResCloud == rhs.preserveEnemyFromLowResCloud &&
        preserveBulletFromLowResCloud == rhs.preserveBulletFromLowResCloud &&
        enableCloudDepthTest == rhs.enableCloudDepthTest &&
        enableGameplayObjectMask == rhs.enableGameplayObjectMask &&
        showCloudBufferPreview == rhs.showCloudBufferPreview &&
        enableCloudFlow == rhs.enableCloudFlow &&
        cloudFlowDirectionMode == rhs.cloudFlowDirectionMode &&
        invertCloudFlowDirection == rhs.invertCloudFlowDirection &&
        useBoostFlowMultiplier == rhs.useBoostFlowMultiplier &&
        useCameraRelativeCloudVolume == rhs.useCameraRelativeCloudVolume &&
        enableNearCameraCloudFade == rhs.enableNearCameraCloudFade &&
        keepCameraBelowClouds == rhs.keepCameraBelowClouds &&
        enableCloudBottomShaping == rhs.enableCloudBottomShaping &&
        enableVolumeEdgeFade == rhs.enableVolumeEdgeFade &&
        enableFarCloudLayer == rhs.enableFarCloudLayer &&
        farCloudUseProceduralNoise == rhs.farCloudUseProceduralNoise &&
        enableCloudSeaLayer == rhs.enableCloudSeaLayer &&
        cloudSeaUseCameraRelative == rhs.cloudSeaUseCameraRelative &&
        fixedCloudFlowDirection.x == rhs.fixedCloudFlowDirection.x &&
        fixedCloudFlowDirection.y == rhs.fixedCloudFlowDirection.y &&
        fixedCloudFlowDirection.z == rhs.fixedCloudFlowDirection.z &&
        cloudResolutionScale == rhs.cloudResolutionScale &&
        depthThreshold == rhs.depthThreshold &&
        cloudOverGameplayObjectStrength == rhs.cloudOverGameplayObjectStrength &&
        foregroundCloudAlphaReduction == rhs.foregroundCloudAlphaReduction &&
        cloudCompositeDebugMode == rhs.cloudCompositeDebugMode &&
        viewStepScale == rhs.viewStepScale &&
        lightStepScale == rhs.lightStepScale &&
        cloudBaseFlowSpeed == rhs.cloudBaseFlowSpeed &&
        cloudNearDistance == rhs.cloudNearDistance &&
        cloudFarDistance == rhs.cloudFarDistance &&
        cloudBehindCameraDistance == rhs.cloudBehindCameraDistance &&
        cloudHeightOffset == rhs.cloudHeightOffset &&
        cloudVolumeWidth == rhs.cloudVolumeWidth &&
        cloudVolumeHeight == rhs.cloudVolumeHeight &&
        cloudVolumeDepth == rhs.cloudVolumeDepth &&
        cameraToCloudBottom == rhs.cameraToCloudBottom &&
        cloudLayerThickness == rhs.cloudLayerThickness &&
        cloudBottomFade == rhs.cloudBottomFade &&
        cloudTopFade == rhs.cloudTopFade &&
        nearFadeStart == rhs.nearFadeStart &&
        nearFadeEnd == rhs.nearFadeEnd &&
        nearDensityScale == rhs.nearDensityScale &&
        cloudBottomFlattenStrength == rhs.cloudBottomFlattenStrength &&
        cloudBottomSmoothness == rhs.cloudBottomSmoothness &&
        cloudBottomNoiseSuppression == rhs.cloudBottomNoiseSuppression &&
        cloudBottomDensity == rhs.cloudBottomDensity &&
        cloudBottomUndulationStrength == rhs.cloudBottomUndulationStrength &&
        cloudBottomUndulationScale == rhs.cloudBottomUndulationScale &&
        cloudBoundarySoftness == rhs.cloudBoundarySoftness &&
        cloudDetailNoiseNearBottom == rhs.cloudDetailNoiseNearBottom &&
        volumeEdgeFadeDistance == rhs.volumeEdgeFadeDistance &&
        farCloudDistance == rhs.farCloudDistance &&
        farCloudHeight == rhs.farCloudHeight &&
        farCloudScale == rhs.farCloudScale &&
        farCloudAlpha == rhs.farCloudAlpha &&
        farCloudFlowSpeed == rhs.farCloudFlowSpeed &&
        cloudSeaDistance == rhs.cloudSeaDistance &&
        cloudSeaHeight == rhs.cloudSeaHeight &&
        cloudSeaWidth == rhs.cloudSeaWidth &&
        cloudSeaDepth == rhs.cloudSeaDepth &&
        cloudSeaAlpha == rhs.cloudSeaAlpha &&
        cloudSeaFlowSpeed == rhs.cloudSeaFlowSpeed &&
        cloudSeaNoiseScale == rhs.cloudSeaNoiseScale &&
        cloudSeaSoftness == rhs.cloudSeaSoftness &&
        cloudSeaColor.x == rhs.cloudSeaColor.x &&
        cloudSeaColor.y == rhs.cloudSeaColor.y &&
        cloudSeaColor.z == rhs.cloudSeaColor.z &&
        cloudSeaColor.w == rhs.cloudSeaColor.w &&
        enableCloudInfluenceClear == rhs.enableCloudInfluenceClear &&
        enableCameraForwardTunnel == rhs.enableCameraForwardTunnel &&
        cameraForwardTunnelLength == rhs.cameraForwardTunnelLength &&
        cameraForwardTunnelRadius == rhs.cameraForwardTunnelRadius &&
        cameraForwardTunnelClearStrength == rhs.cameraForwardTunnelClearStrength &&
        cloudRenderInterval == rhs.cloudRenderInterval &&
        appearanceMode == rhs.appearanceMode;
}

} // namespace ReepEngine
