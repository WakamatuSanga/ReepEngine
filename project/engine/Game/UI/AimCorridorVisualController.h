#pragma once

#include "Engine/Math/Matrix4x4.h"

#include <cstdint>
#include <array>
#include <memory>
#include <string>
#include <string_view>

class AimCorridorVisualRenderer;
namespace ReepEngine {
class Camera;
class DirectXCommon;
class GameViewport;
}
class Player;
namespace ReepEngine {
class Sprite;
class SpriteCommon;
}

struct AimReticleScreenRect {
    ReepEngine::Vector2 centerUV{};
    ReepEngine::Vector2 halfSizeUV{};
    ReepEngine::Vector2 minUV{};
    ReepEngine::Vector2 maxUV{};
    bool valid = false;
};

class AimCorridorVisualController {
public:
    enum class AimReticleVisualState : uint8_t {
        kNormal,
        kCandidatePreview,
        kAcquiringPreview,
        kLockedPreview,
    };

    AimCorridorVisualController();
    ~AimCorridorVisualController();

    bool Initialize(ReepEngine::SpriteCommon* spriteCommon, Player* player, ReepEngine::Camera* camera);
    void Finalize();
    void Reset();
    void SetGameModeActive(bool active);
    void SetPlayerAlive(bool alive);
    void Update(float unscaledDeltaTime);
    void Draw(bool usesMouseAim);
    bool DrawMouseReticle(const ReepEngine::GameViewport& gameViewport);
    AimReticleScreenRect GetMouseReticleScreenRect(const ReepEngine::GameViewport& gameViewport) const;
    void UpdateMouseLockRings(const std::string_view& targetId, bool locked, float lockElapsed, float deltaTime);
    void DrawImGui();
    void SetTargetingVisualState(AimReticleVisualState state, float lockProgress);

    const ReepEngine::Vector3& GetAimOrigin() const { return aimOrigin_; }
    const ReepEngine::Vector3& GetAimForward() const { return aimForward_; }
    const ReepEngine::Vector3& GetNearFrameCenter() const { return nearCenter_; }
    const ReepEngine::Vector3& GetFarFrameCenter() const { return farCenter_; }
    float GetNearDistance() const { return nearDistance_; }
    float GetFarDistance() const { return farDistance_; }
    bool IsVisible() const { return isVisible_; }
    bool IsGameModeActive() const { return gameModeActive_; }
    const ReepEngine::Vector3& GetMainReticleWorldCenter() const { return mainReticleCenterWorld_; }
    const ReepEngine::Vector2& GetMainReticleScreenUv() const { return mainReticleCenterScreenUv_; }
    ReepEngine::Vector2 GetMainReticleScreenSize() const {
        return { estimatedMainReticlePixelWidth_, estimatedMainReticlePixelHeight_ };
    }
    const AimReticleScreenRect& GetMainReticleScreenRect() const { return mainReticleScreenRect_; }
    bool IsMainReticlePresentationValid() const;

private:
    enum class AxisMode : uint8_t {
        kCameraForward,
        kCameraThroughAimOrigin,
    };

    enum class DisplayMode : uint8_t {
        kMainReticleOnly,
        kWorldCorridorDebug,
    };

    struct AppearanceParameters {
        float alpha = 1.0f;
        float coreIntensity = 1.0f;
        float glowIntensity = 0.5f;
        float glowAlpha = 0.16f;
        float glowRadiusTexels = 1.0f;
        float pulseAmount = 0.05f;
    };

    void SyncWorldPlacement(float unscaledDeltaTime);
    void UpdateLeadLag(float unscaledDeltaTime);
    ReepEngine::Vector3 ConvertScreenOffsetToWorld(const ReepEngine::Vector2& screenOffset, float depth) const;
    void UpdateBaseScreenOffsetLayout();
    void UpdateBaseScreenOffsetDebug();
    void UpdatePresentation();
    void UpdateTargetingAppearance(float unscaledDeltaTime);
    void DrawPresentation(float pulse);
    void UpdateDepthAppearance();
    void ClampParameters();
    void ClampBaseScreenOffsetParameters();
    void ClampPresentationParameters();
    void UpdateProjectionDebug();
    bool ProjectWorldToScreenUv(const ReepEngine::Vector3& worldPosition, ReepEngine::Vector2& screenUv) const;
    void ResetPresentationParameters();
    void ResetPresentationRuntimeState();
    void ResetVisualParameters();
    void ResetPositionParameters();
    void ResetBaseScreenOffsetParameters();
    void ResetBaseScreenOffsetRuntimeState();
    void ResetLeadParameters();
    void ResetLeadState();
    void ResetDepthAppearanceParameters();
    bool HasDrawableTexture() const;

    ReepEngine::DirectXCommon* dxCommon_ = nullptr;
    Player* player_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    std::unique_ptr<AimCorridorVisualRenderer> renderer_;
    ReepEngine::SpriteCommon* spriteCommon_ = nullptr;
    std::array<std::unique_ptr<ReepEngine::Sprite>, 3> mouseReticleRings_;
    std::array<float, 3> mouseRingAngles_{};
    std::string mouseRingTargetId_;
    size_t mouseRingCount_ = 1;

    std::string nearTexturePath_ = "resources/ui/aim_corridor/Aiming_2.png";
    std::string farTexturePath_ = "resources/ui/aim_corridor/Aiming_1.png";

    ReepEngine::Vector3 originOffset_{};
    ReepEngine::Vector3 aimOrigin_{};
    ReepEngine::Vector3 cameraPosition_{};
    ReepEngine::Vector3 playerRenderPosition_{};
    ReepEngine::Vector3 cameraForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 aimForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 cameraRight_{ 1.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 cameraUp_{ 0.0f, 1.0f, 0.0f };
    ReepEngine::Vector3 nearCenter_{};
    ReepEngine::Vector3 farCenter_{};
    ReepEngine::Vector3 nearBaseCenter_{};
    ReepEngine::Vector3 mainReticleCenterWorld_{};
    ReepEngine::Vector3 farBaseCenter_{};
    ReepEngine::Vector3 nearBaseScreenWorldOffset_{};
    ReepEngine::Vector3 farBaseScreenWorldOffset_{};
    ReepEngine::Vector3 nearFinalScreenWorldOffset_{};
    ReepEngine::Vector3 farFinalScreenWorldOffset_{};
    ReepEngine::Vector3 nearLeadWorldOffset_{};
    ReepEngine::Vector3 farLeadWorldOffset_{};
    ReepEngine::Vector2 nearOffset_{};
    ReepEngine::Vector2 farOffset_{};
    ReepEngine::Vector2 nearBaseScreenOffset_{ 0.0f, 0.09f };
    ReepEngine::Vector2 farBaseScreenOffset_{ 0.0f, 0.16f };
    ReepEngine::Vector2 nearFinalScreenOffset_{};
    ReepEngine::Vector2 farFinalScreenOffset_{};
    ReepEngine::Vector2 rawPlayerMoveInput_{};
    ReepEngine::Vector2 normalizedMoveInput_{};
    ReepEngine::Vector2 nearLeadTargetScreen_{};
    ReepEngine::Vector2 nearLeadCurrentScreen_{};
    ReepEngine::Vector2 farLeadTargetScreen_{};
    ReepEngine::Vector2 farLeadCurrentScreen_{};
    ReepEngine::Vector2 forcedMoveInputForDebug_{};
    ReepEngine::Vector2 aimOriginScreenUv_{};
    ReepEngine::Vector2 mainReticleCenterScreenUv_{};
    AimReticleScreenRect mainReticleScreenRect_{};
    ReepEngine::Vector2 playerScreenUv_{};
    ReepEngine::Vector2 nearScreenUv_{};
    ReepEngine::Vector2 farScreenUv_{};
    ReepEngine::Vector2 nearScreenDelta_{};
    ReepEngine::Vector2 farScreenDelta_{};
    float nearLeadDepth_ = 0.0f;
    float farLeadDepth_ = 0.0f;
    float leadFovY_ = 0.0f;
    float leadAspectRatio_ = 0.0f;
    float effectiveFarWorldHeight_ = 7.5f;
    float nearProjectedHeightEstimate_ = 0.0f;
    float farProjectedHeightEstimate_ = 0.0f;
    float currentFarToNearScreenHeightRatio_ = 0.0f;
    float targetFarToNearScreenHeightRatio_ = 0.60f;
    float depthAppearanceRatioError_ = 0.0f;
    float mainReticleViewportHeightRatio_ = 0.095f;
    float manualMainReticleWorldHeight_ = 5.0f;
    float effectiveMainReticleWorldHeight_ = 5.0f;
    float effectiveMainReticleWorldWidth_ = 0.0f;
    float estimatedMainReticlePixelWidth_ = 0.0f;
    float estimatedMainReticlePixelHeight_ = 0.0f;
    float mainReticleDepth_ = 0.0f;
    float playerToNearScreenDistance_ = 0.0f;
    float playerToFarScreenDistance_ = 0.0f;
    float nearToFarScreenDistance_ = 0.0f;
    ReepEngine::Vector3 frozenPlayerRenderPosition_{};
    ReepEngine::Vector3 frozenCameraPosition_{};
    ReepEngine::Vector3 frozenCameraForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 frozenCameraRight_{ 1.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 frozenCameraUp_{ 0.0f, 1.0f, 0.0f };

    AxisMode axisMode_ = AxisMode::kCameraThroughAimOrigin;
    DisplayMode displayMode_ = DisplayMode::kMainReticleOnly;
    AimReticleVisualState reticleVisualState_ = AimReticleVisualState::kNormal;
    ReepEngine::Vector3 currentReticleTint_{ 1.0f, 0.85f, 0.29f };
    float reticleTintAmount_ = 0.0f;
    float targetingLockProgress_ = 0.0f;
    float aimRayLength_ = 0.0f;
    float aimForwardDotCameraForward_ = 1.0f;
    bool aimOriginProjectionValid_ = false;
    bool playerProjectionValid_ = false;
    bool nearProjectionValid_ = false;
    bool farProjectionValid_ = false;

    float nearDistance_ = 28.0f;
    float farDistance_ = 70.0f;
    float nearLeadAmountX_ = 0.055f;
    float nearLeadAmountY_ = 0.045f;
    float farLeadAmountX_ = 0.110f;
    float farLeadAmountY_ = 0.085f;
    float nearResponseTime_ = 0.120f;
    float farResponseTime_ = 0.055f;
    float nearReturnTime_ = 0.160f;
    float farReturnTime_ = 0.110f;
    float nearWorldHeight_ = 5.0f;
    float farWorldHeight_ = 7.5f;
    float nearWorldWidth_ = 5.0f;
    float farWorldWidth_ = 12.0f;
    AppearanceParameters nearAppearance_{};
    AppearanceParameters farAppearance_{};
    AppearanceParameters mainReticleAppearance_{ 0.68f, 1.00f, 0.35f, 0.20f, 1.15f, 0.015f };
    float pulseRate_ = 1.4f;
    float mainReticlePulseRate_ = 1.2f;
    float debugDiamondPreviewScale_ = 1.30f;
    float pulsePhase_ = 0.0f;
    float currentAlpha_ = 0.0f;

    bool initialized_ = false;
    bool enabled_ = true;
    bool gameModeActive_ = false;
    bool playerAlive_ = true;
    bool isVisible_ = false;
    bool freezePulse_ = false;
    bool disableGlow_ = false;
    bool showCoreOnly_ = false;
    bool forceFullAlpha_ = false;
    bool forceShow_ = false;
    bool forceHide_ = false;
    bool leadLagEnabled_ = true;
    bool autoFarSizeFromScreenRatio_ = true;
    bool baseScreenOffsetEnabled_ = true;
    bool baseScreenOffsetConversionValid_ = false;
    bool autoMainReticleSize_ = true;
    bool debugDiamondPreview_ = false;
    bool mainReticleSizeValid_ = false;
    bool mainReticleProjectionValid_ = false;
    bool forwardPlacementActive_ = false;
    bool verticalDirectionNormal_ = false;
    bool depthAppearanceValid_ = false;
    bool useNewDepthDefaults_ = true;
    bool freezeLeadState_ = false;
    bool forceMoveInputForDebug_ = false;
    bool freezePlayerPositionForDebug_ = false;
    bool freezeCameraForDebug_ = false;
    bool worldPlacementValid_ = false;
    uint32_t lastDrawCount_ = 0;
};
