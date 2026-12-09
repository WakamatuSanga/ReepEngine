#pragma once

#include <memory>

namespace ReepEngine {
class Camera;
class GameViewport;
class ModelCommon;
class Object3dCommon;
}
class PlayerBulletManager;
class RailShooterCameraRig;
namespace ReepEngine {
struct Matrix4x4;
struct Vector3;
struct Vector4;
}

class KrakenChasePreview {
public:
    KrakenChasePreview();
    ~KrakenChasePreview();

    bool Prepare(ReepEngine::ModelCommon& modelCommon, ReepEngine::Object3dCommon& objectCommon, ReepEngine::Camera& camera);
    bool Start(ReepEngine::ModelCommon& modelCommon, ReepEngine::Object3dCommon& objectCommon,
        ReepEngine::Camera& camera, const RailShooterCameraRig& rail, const ReepEngine::Vector3& playerPosition,
        float sideBankTravel, const ReepEngine::Vector3* carrierEmergence = nullptr, bool damageTrial = false);
    bool IsFinished() const;
    void Stop();
    void Update(float deltaTime);
    bool IsDamageTrialActive() const;
    void UpdateDamageTrial(float deltaTime, PlayerBulletManager& shots, ReepEngine::Camera& camera);
    void DrawTrialFocusLines(const ReepEngine::Camera& camera, const ReepEngine::GameViewport& viewport) const;
    void DrawTrialRoarWind() const;
    void SetBattlePose(const ReepEngine::Matrix4x4& railFrame, const ReepEngine::Vector3& center,
        float swimTime, float windup, float opacity);
    void Draw() const;
    bool GetCloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const;
    void DrawCloudWake(const ReepEngine::Camera& camera) const;
    void DrawImGui();
    void ToggleTentacleLength();
    bool IsActive() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
