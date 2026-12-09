#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>

namespace ReepEngine {

// User-editable cloud rendering configuration. No device, scene, or frame state.
struct VolumetricCloudSettings {
    static constexpr float kMaxBaseFlowSpeed = 120.0f;

    enum class DebugViewMode : uint32_t {
        kFinal = 0,
        kAlphaOnly = 1,
        kDensityOnly = 2,
        kLightOnly = 3,
        kFarCloudOnly = 4,
        kVolumetricOnly = 5,
        kNoiseDebug = 6,
        kCloudSeaOnly = 7,
    };

    enum class ForceMode : uint32_t {
        kNone = 0,
        kForceSkip = 1,
        kForceFullscreen = 2,
        kForceScissor = 3,
        kForceMaxQuality = 4,
        kForceAggressiveLod = 5,
    };

    enum class CloudFlowDirectionMode : uint32_t {
        kFixed = 0,
        kTowardCamera = 1,
        kAwayFromCamera = 2,
        kCameraForward = 3,
        kNegativeCameraForward = 4,
    };

    enum class AppearanceMode : uint32_t { kLegacy, kShapeOnly, kShapeAndLighting };
    enum class QualityPreset { kHigh, kBalanced, kLight, kUltraLight, kDirect };
    void ApplyStartupDefaults();
    bool ResetDefaults();
    bool ApplyUserPreferredPreset();
    bool ApplyTunedCandidate();
    bool ApplyAppearanceCandidate(AppearanceMode mode = AppearanceMode::kShapeAndLighting);
    bool ApplyQualityPreset(QualityPreset preset);
    bool ApplyUnderCloudPreset();
    bool ApplyCloudSeaPreset();
    bool ApplyFlyThroughPreset();
    void ConfigureStillTitleBackground();
    void ConfigureTitleForegroundCopy();
    bool operator==(const VolumetricCloudSettings& rhs) const;

    AppearanceMode appearanceMode = AppearanceMode::kLegacy;
    DebugViewMode debugViewMode = DebugViewMode::kFinal;
    ForceMode forceMode = ForceMode::kNone;
    bool isEnabled = true;
    bool useLowResolutionCloud = true;
    bool enableCloudComposite = true;
    bool enableDepthAwareUpsample = false;
    bool enableGameplayObjectPreserve = true;
    bool preservePlayerFromLowResCloud = true;
    bool preserveEnemyFromLowResCloud = true;
    bool preserveBulletFromLowResCloud = true;
    bool enableCloudDepthTest = true;
    bool enableGameplayObjectMask = false;
    bool showCloudBufferPreview = false;
    bool enableCloudFlow = true;
    CloudFlowDirectionMode cloudFlowDirectionMode = CloudFlowDirectionMode::kTowardCamera;
    bool invertCloudFlowDirection = false;
    bool useBoostFlowMultiplier = true;
    bool useCameraRelativeCloudVolume = true;
    bool enableNearCameraCloudFade = true;
    bool keepCameraBelowClouds = true;
    bool enableCloudBottomShaping = true;
    bool enableVolumeEdgeFade = true;
    bool enableFarCloudLayer = true;
    bool farCloudUseProceduralNoise = true;
    bool enableCloudSeaLayer = true;
    bool cloudSeaUseCameraRelative = true;
    Vector3 fixedCloudFlowDirection{ 1.0f, 0.0f, 0.2f };
    float cloudResolutionScale = 0.5f;
    float depthThreshold = 0.005f;
    float cloudOverGameplayObjectStrength = 0.2f;
    float foregroundCloudAlphaReduction = 0.8f;
    int cloudCompositeDebugMode = 0;
    float viewStepScale = 1.0f;
    float lightStepScale = 1.0f;
    float cloudBaseFlowSpeed = 10.0f;
    float cloudNearDistance = -5.0f;
    float cloudFarDistance = 200.0f;
    float cloudBehindCameraDistance = 5.0f;
    float cloudHeightOffset = 0.0f;
    float cloudVolumeWidth = 200.0f;
    float cloudVolumeHeight = 80.0f;
    float cloudVolumeDepth = 205.0f;
    float cameraToCloudBottom = 16.0f;
    float cloudLayerThickness = 90.0f;
    float cloudBottomFade = 40.0f;
    float cloudTopFade = 20.0f;
    float nearFadeStart = 0.0f;
    float nearFadeEnd = 20.0f;
    float nearDensityScale = 0.3f;
    float cloudBottomFlattenStrength = 0.15f;
    float cloudBottomSmoothness = 0.5f;
    float cloudBottomNoiseSuppression = 0.15f;
    float cloudBottomDensity = 0.8f;
    float cloudBottomUndulationStrength = 8.0f;
    float cloudBottomUndulationScale = 0.02f;
    float cloudBoundarySoftness = 0.5f;
    float cloudDetailNoiseNearBottom = 0.4f;
    float volumeEdgeFadeDistance = 20.0f;
    float farCloudDistance = 250.0f;
    float farCloudHeight = 40.0f;
    float farCloudScale = 0.012f;
    float farCloudAlpha = 0.45f;
    float farCloudFlowSpeed = 0.35f;
    float cloudSeaDistance = 180.0f;
    float cloudSeaHeight = 25.0f;
    float cloudSeaWidth = 360.0f;
    float cloudSeaDepth = 260.0f;
    float cloudSeaAlpha = 0.35f;
    float cloudSeaFlowSpeed = 10.0f;
    float cloudSeaNoiseScale = 0.02f;
    float cloudSeaSoftness = 0.5f;
    Vector4 cloudSeaColor{ 0.90f, 0.95f, 1.0f, 1.0f };
    bool enableCloudInfluenceClear = true;
    bool enableCameraForwardTunnel = true;
    float cameraForwardTunnelLength = 18.0f;
    float cameraForwardTunnelRadius = 3.0f;
    float cameraForwardTunnelClearStrength = 0.45f;
    int cloudRenderInterval = 1;
private:
    void SetSampling(float resolution, bool depthAware, int interval, float view, float light);
    void ApplyDefaultSampling(float resolution);
    void ApplyDefaultVolume(float farDistance, float width, float depth);
    void ApplyPreferredValues(bool startup);
};

} // namespace ReepEngine
