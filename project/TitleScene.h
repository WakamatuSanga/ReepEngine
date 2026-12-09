#pragma once
#include "Engine/Scene/IScene.h"
#include "TitleLaunchSequence.h"
#include "Engine/Math/Matrix4x4.h"
#include <memory>

namespace ReepEngine {
class Camera;
class Model;
class Object3d;
}
class PlayerJetExhaustController;
class TitleSortieEffects;
class TitleLogoController;
class TitleForegroundPresentation;
namespace ReepEngine {
class Skybox;
class CloudVolume;
class VolumetricCloudPass;
}

// タイトル画面のシーン
class TitleScene : public ReepEngine::IScene {
public:
    TitleScene();
    ~TitleScene() override;
    void Initialize() override;
    void Update() override;
    void Draw() override;
    void DrawOverlay() override;
    void Finalize() override;
    bool UsesFullscreenScenePresentation() const override { return true; }
    bool CanStartLaunch() const { return sequence_.GetPhase() == TitleLaunchSequence::Phase::kIdle; }
    void StartLaunch(bool particleContest = false);
private:
    void UpdateDisplay(float deltaTime);

    std::unique_ptr<ReepEngine::Camera> camera_;
    std::unique_ptr<ReepEngine::Object3d> aircraft_;
    std::unique_ptr<PlayerJetExhaustController> exhaust_;
    std::unique_ptr<TitleSortieEffects> sortieEffects_;
    std::unique_ptr<TitleLogoController> logo_;
    std::unique_ptr<TitleForegroundPresentation> foreground_;
    std::unique_ptr<ReepEngine::Skybox> skybox_;
    std::unique_ptr<ReepEngine::CloudVolume> cloudVolume_;
    std::unique_ptr<ReepEngine::VolumetricCloudPass> cloudPass_;
    ReepEngine::Model* model_ = nullptr; // Owned by ModelManager.
    float savedModelAlpha_ = 1.0f;
    TitleLaunchSequence sequence_;
    bool transitionRequested_ = false;
    bool particleContestLaunch_ = false;
    ReepEngine::Transform aircraftStart_{};
    float aircraftVisibility_ = 0.0f;
};
