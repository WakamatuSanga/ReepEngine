#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <memory>
#include <string>

namespace ReepEngine { class Camera; }
class CombatEffectController;
class CombatSlowMotionController;
class EnemyBulletManager;
namespace ReepEngine {
class Model;
class Object3d;
class Object3dCommon;
}
class PlayerActionController;
class PlayerBarrelRollRingController;
class PlayerBulletCancelEffectController;
class PlayerDamageFeedbackController;
class PlayerAfterimageController;
class CameraShakeController;
struct PlayerProjectileHitBoxes;

class Player {
public:
    enum class BaseMode {
        kCameraFront,
        kRail,
    };

    enum class ModelForwardAxis {
        kPositiveZ,
        kNegativeZ,
        kPositiveX,
        kNegativeX,
    };

    Player();
    ~Player();

    void Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera);
    void Finalize();
    void Update(float deltaTime);
    void RefreshCameraPresentation(float deltaTime);
    ReepEngine::Transform GetVisualTransform() const;
    PlayerProjectileHitBoxes GetProjectileHitBoxes() const;
    ReepEngine::Vector3 GetDisplayWorldPosition() const;
    void SetDisplayTranslationOffset(const ReepEngine::Vector3& offset);
    void SetDisplayPose(const ReepEngine::Vector3& translationOffset, const ReepEngine::Vector3& rotation);
    void ClearDisplayPose();
    void SetDisplayScale(const ReepEngine::Vector3& scale);
    void SetDisplayOpacity(float alpha) { displayOpacity_=alpha; }
    void Draw();
    void DrawImGui(PlayerDamageFeedbackController* damageFeedbackController = nullptr);
#ifdef USE_IMGUI
    void DrawHitRadiusToggleImGui();
    bool IsHitRadiusOverlayEnabled() const { return showHitRadius_; }
#endif

    void SetGameViewInputActive(bool isActive);
    void SetActionDebugVisualsEnabled(bool isEnabled);
    void SetBarrelRollDependencies(EnemyBulletManager* enemyBulletManager, CombatEffectController* combatEffectController);
    void SetBarrelRollEffectControllers(PlayerBarrelRollRingController* rollRingController, PlayerBulletCancelEffectController* bulletCancelEffectController);
    void SetBarrelRollSlowMotionController(CombatSlowMotionController* slowMotionController);
    void SetCameraShakeController(CameraShakeController* controller);
    void DrawAfterimages();
    void ClearFlightTransient();
    uint32_t GetAfterimageDrawCount() const;
    void SetDamageFeedbackAlpha(float alpha);
    void SetBaseMode(BaseMode baseMode);
    void SetExternalBasePosition(const ReepEngine::Vector3& position);
    void SetExternalBaseForward(const ReepEngine::Vector3& forward);
    void SetExternalBaseUp(const ReepEngine::Vector3& up);
    bool UsesWASDInput() const;
    BaseMode GetBaseMode() const { return baseMode_; }
    const ReepEngine::Vector3& GetBasePosition() const { return basePosition_; }
    const ReepEngine::Vector3& GetWorldPosition() const { return worldPosition_; }
    ReepEngine::Vector3 PredictSteadyMovementPosition(float seconds) const;
    ReepEngine::Vector2 GetMoveInput() const {
        return lastInputApplied_ ? ReepEngine::Vector2{ lastRawMoveInput_.x, lastRawMoveInput_.y } : ReepEngine::Vector2{};
    }
    const ReepEngine::Vector3& GetBaseForward() const { return baseForward_; }
    const ReepEngine::Vector3& GetVisualBaseRotation() const { return visualBaseRotation_; }
    const ReepEngine::Vector3& GetVisualModelRotation() const { return visualFinalRotation_; }
    ReepEngine::Vector3 TransformVisualModelPointToWorld(const ReepEngine::Vector3& modelLocalPoint) const;
    ReepEngine::Vector3 GetVisualDisplayForward() const;
    ReepEngine::Vector3 GetActionVisualRotationOffset() const;
    void SetRailFlightVisualBankRadians(float radians);
    void SetNormalFlightPresentation(bool enabled, bool suppressed) {
        normalFlightPresentation_ = enabled;
        normalFlightSuppressed_ = suppressed;
    }
    void SetGameplayMovementViewport(float distance, float height, float fovY, float aspect,
        float yawMarginRadians, float pitchMarginRadians);
    void SetGameplayViewportPose(const ReepEngine::Matrix4x4& frame, const ReepEngine::Vector3& pilotRotation) {
        gameplayViewportFrame_ = frame; gameplayPilotRotation_ = pilotRotation;
    }
    bool UsesGameplayViewport() const {
        return normalFlightPresentation_ && gameplayMovementViewportValid_ && flightEffectsActive_;
    }
    ReepEngine::Vector2 GetGameplayViewportNdc() const;
    ReepEngine::Vector3 GetGameplayViewportPoint(const ReepEngine::Vector2& ndc, float depth) const;
    ReepEngine::Vector2 GetPresentationOffset() const;
    ReepEngine::Vector3 GetAimControlWorldPosition() const;
    float GetDistanceFromCamera() const { return distanceFromCamera_; }
    float GetGameplayReferenceDistance() const { return gameplayReferenceDistance_; }
    void SetFlightEffectsActive(bool active) { flightEffectsActive_ = active; }
    bool GetVisualModelBounds(ReepEngine::Vector3& minimum, ReepEngine::Vector3& maximum) const;
    float GetRailFlightVisualBankRadians() const { return railFlightVisualBankRadians_; }
    bool IsEnabled() const { return enablePlayer_; }
    float GetEventTriggerRadius() const { return eventTriggerRadius_; }
    float GetHitRadius() const { return hitRadius_; }
    float GetLocalOffsetX() const { return localOffsetX_; }
    float GetLocalOffsetY() const { return localOffsetY_; }
    float GetMoveLimitX() const { return moveLimitX_; }
    float GetMoveLimitY() const { return moveLimitY_; }
    bool IsBarrelRolling() const;
    bool IsInvincible() const;
    bool IsBarrelRollEffectEnabled() const;
    float GetDamageReduction() const;
    float GetBarrelRollClearBulletRadius() const;
    float GetVisualAlpha() const { return currentPlayerAlpha_; }
    bool ShouldCenterFadeAffectFakeShadow() const { return affectCenterFadeToFakeShadow_; }
    bool ShouldCenterFadeAffectJetExhaust() const { return affectCenterFadeToJetExhaust_; }

private:
    ReepEngine::Vector2 GetPresentationOffset(ReepEngine::Vector2 localOffset) const;
    ReepEngine::Vector2 GetGameplayViewportNdc(ReepEngine::Vector2 presentationOffset) const;
    void LoadModel();
    void ResetPosition();
    void UpdateWorldPosition();
    void UpdateObjectTransform();
    void UpdateVisualTilt(float deltaTime);
    void UpdateCenterVisibilityAssist(float deltaTime);
    void ApplyModelAlpha(float alpha);

    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    std::unique_ptr<ReepEngine::Object3d> object_;
    ReepEngine::Model* model_ = nullptr;
    std::unique_ptr<PlayerActionController> actionController_;
    std::unique_ptr<PlayerAfterimageController> afterimages_;
    std::string modelPath_ = "resources/Player/player.obj";
    std::string resolvedModelPath_;
    std::string texturePath_;
    std::string loadStatus_;
    ReepEngine::Vector3 basePosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 baseForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 displayTranslationOffset_{};
    ReepEngine::Vector3 displayScale_{1,1,1};
    float displayOpacity_=-1;
    ReepEngine::Vector3 displayRotation_{};
    bool displayRotationActive_ = false;
    ReepEngine::Vector3 worldPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 externalBasePosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 externalBaseForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 externalBaseUp_{ 0.0f, 1.0f, 0.0f };
    ReepEngine::Vector3 modelScale_{ 0.25f, 0.25f, 0.25f };
    ReepEngine::Vector3 modelRotationOffset_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 visualBaseRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 visualFinalRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 currentVisualTilt_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 visualBoundsMin_{};
    ReepEngine::Vector3 visualBoundsMax_{};
    bool visualBoundsValid_ = false;
    float visualModelRadius_ = 0.0f;
    bool normalFlightPresentation_ = false;
    bool normalFlightSuppressed_ = false;
    float railFlightVisualBankRadians_ = 0.0f;
    ModelForwardAxis modelForwardAxis_ = ModelForwardAxis::kPositiveZ;
    float localOffsetX_ = 0.0f;
    float localOffsetY_ = 0.0f;
    float moveLimitX_ = 2.5f;
    float moveLimitY_ = 1.4f;
    // 回避時の上下左右の切り返しを速くするための初期移動速度。
    float moveSpeed_ = 3.5f;
    ReepEngine::Vector2 gameplayMovementMin_{};
    ReepEngine::Vector2 gameplayMovementMax_{};
    bool gameplayMovementViewportValid_ = false;
    float gameplayReferenceDistance_ = 3.30f;
    float gameplayViewportHeight_ = 0.18f;
    float gameplayViewportTanY_ = 0.29f;
    float gameplayViewportAspect_ = 16.0f / 9.0f;
    ReepEngine::Matrix4x4 gameplayViewportFrame_{};
    ReepEngine::Vector3 gameplayPilotRotation_{};
    bool flightEffectsActive_ = false;
    float distanceFromCamera_ = 3.0f;
    float eventTriggerRadius_ = 0.25f;
    float hitRadius_ = 0.30f;
    float visualPitchTiltAmount_ = 0.18f;
    float visualRollTiltAmount_ = 0.28f;
    float visualTiltSmoothSpeed_ = 10.0f;
    bool enablePlayer_ = true;
    bool showPlayer_ = true;
#ifdef USE_IMGUI
    bool showHitRadius_ = false;
#endif
    bool useFallbackModel_ = false;
    bool useLightweightVisual_ = false;
    bool enableVisualTilt_ = true;
    bool enableCenterFade_ = true;
    bool affectCenterFadeToFakeShadow_ = false;
    bool affectCenterFadeToJetExhaust_ = false;
    bool centerProjectionValid_ = false;
    float centerFadeInnerRadius_ = 0.04f;
    float centerFadeOuterRadius_ = 0.20f;
    float centerFadeMinAlpha_ = 0.55f;
    float centerFadeSpeed_ = 10.0f;
    float currentScreenDistance_ = 1.0f;
    float currentPlayerAlpha_ = 1.0f;
    float damageFeedbackAlpha_ = 1.0f;
    bool gameViewInputActive_ = false;
    bool hasExternalBase_ = false;
    BaseMode baseMode_ = BaseMode::kCameraFront;
    uint64_t updateCount_ = 0;
    std::string inputBlockedReason_ = "Not updated";
    bool lastWPressed_ = false;
    bool lastAPressed_ = false;
    bool lastSPressed_ = false;
    bool lastDPressed_ = false;
    bool lastLeftMouseDown_ = false;
    bool lastRightMouseDown_ = false;
    bool lastImGuiTextInputActive_ = false;
    bool lastInputApplied_ = false;
    ReepEngine::Vector3 lastRawMoveInput_{ 0.0f, 0.0f, 0.0f };
};


