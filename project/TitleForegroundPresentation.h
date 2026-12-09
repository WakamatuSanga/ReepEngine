#pragma once
#include <memory>

namespace ReepEngine {
class Camera;
class CloudVolume;
class ModelCommon;
class Object3dCommon;
struct Transform;
}

// Display-only Kraken pose. The title's existing cloud pass covers its roots.
class TitleForegroundPresentation {
public:
    TitleForegroundPresentation();
    ~TitleForegroundPresentation();
    bool Initialize(ReepEngine::ModelCommon* modelCommon, ReepEngine::Object3dCommon* objects, ReepEngine::Camera* camera, const ReepEngine::CloudVolume* background);
    void BeginDeparture();
    void Update(float deltaTime, const ReepEngine::Transform& aircraft);
    void DrawTentacles();
    void DrawClouds();
    void ShowSettings();
    void DrawImGui();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
