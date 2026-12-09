#pragma once

#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <memory>

namespace ReepEngine { class Camera; }
class Player;
class PlayerJetExhaustController;
class RailShooterCameraRig;
namespace ReepEngine {
class Sprite;
class SpriteCommon;
}

// Owns display poses and clocks only. Simulation starts after the final Present.
class StageStartSequenceController {
public:
    enum class Phase { kAwaitingReveal, kFadeIn, kTitle, kFadeOut, kCrossing, kCrossingExit, kGap, kEntry, kSettle, kComplete };
    struct Settings {
        float crossingSeconds = 1.28f;
        float gapSeconds = 0.12f;
        float entrySeconds = 1.28f;
        float crossingWidth = 0.40f;
        float crossingDistanceScale = 1.0f;
        float exitMargin = 0.15f;
        float entryBelowScreen = 1.15f;
        float entryCameraLift = 0.10f;
    };
    static constexpr float kFadeInSeconds = 0.35f;
    static constexpr float kTitleSeconds = 1.35f;
    static constexpr float kFadeOutSeconds = 0.55f;

    StageStartSequenceController();
    ~StageStartSequenceController();
    void Initialize(ReepEngine::SpriteCommon* sprites, ReepEngine::Camera* camera, Player* player,
        RailShooterCameraRig* rig, PlayerJetExhaustController* exhaust);
    void OnPresentationRevealed();
    void OnFramePresented();
    void Update(float deltaTime);
    void DrawOverlay();
    void DrawImGui();
    void Cancel();
    void SetPaused(bool paused) { paused_ = paused; }
    bool IsPaused() const { return paused_; }
    bool IsActive() const { return GetPhase() != Phase::kComplete; }
    bool IsAircraftVisible() const;
    Phase GetPhase() const;
    float GetTitleAlpha() const;
    float GetHudTopReveal() const;
    float GetHudBottomReveal() const;
    struct HudReveal { float top; float bottom; };
    HudReveal GetHudEntranceReveal(float elapsedSinceCrossing) const;
private:
    class State;
    static Settings& GetTuning(); // Session-only; captured at the next Restart, never writes JSON.
    static float GetHudTopRevealAt(float elapsed);
    float GetHudBottomRevealAt(float elapsed) const;
    void ApplyTitlePose();
    void ApplyCrossingPose(float progress);
    void ApplyEntryPose(float progress);
    void RestoreDisplayPose();
    void SetCameraLift(float lift);
    const State* state_;
    float elapsed_ = 0.0f;
    bool paused_ = false;
    Settings settings_{};
    ReepEngine::SpriteCommon* sprites_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    Player* player_ = nullptr;
    RailShooterCameraRig* rig_ = nullptr;
    PlayerJetExhaustController* exhaust_ = nullptr;
    ReepEngine::Vector3 cameraTranslationOffset_{};
    ReepEngine::Vector3 cameraRotationOffset_{};
    float cameraFovY_ = 0.45f;
    ReepEngine::Matrix4x4 referenceFrame_{};
    ReepEngine::Transform normalPose_{};
    ReepEngine::Vector3 crossingRotation_{};
    std::array<ReepEngine::Vector3, 8> modelCorners_{}; // Scaled real-model bounds, never changes model Scale.
    float crossingDepth_ = 0.0f;
    float crossingExitX_ = 0.0f;
    std::array<std::unique_ptr<ReepEngine::Sprite>, 2> titles_;
    std::unique_ptr<ReepEngine::Sprite> shade_;
};
