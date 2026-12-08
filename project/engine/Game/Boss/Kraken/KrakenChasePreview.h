#pragma once

#include <memory>

class Camera;
class GameViewport;
class ModelCommon;
class Object3dCommon;
class PlayerBulletManager;
class RailShooterCameraRig;
struct Matrix4x4;
struct Vector3;
struct Vector4;

class KrakenChasePreview {
public:
    KrakenChasePreview();
    ~KrakenChasePreview();

    bool Prepare(ModelCommon& modelCommon, Object3dCommon& objectCommon, Camera& camera);
    bool Start(ModelCommon& modelCommon, Object3dCommon& objectCommon,
        Camera& camera, const RailShooterCameraRig& rail, const Vector3& playerPosition,
        float sideBankTravel, const Vector3* carrierEmergence = nullptr, bool damageTrial = false);
    bool IsFinished() const;
    void Stop();
    void Update(float deltaTime);
    bool IsDamageTrialActive() const;
    void UpdateDamageTrial(float deltaTime, PlayerBulletManager& shots, Camera& camera);
    void DrawTrialFocusLines(const Camera& camera, const GameViewport& viewport) const;
    void DrawTrialRoarWind() const;
    void SetBattlePose(const Matrix4x4& railFrame, const Vector3& center,
        float swimTime, float windup, float opacity);
    void Draw() const;
    bool GetCloudOpening(Vector4& centerRadius, Vector4& directionStrength) const;
    void DrawCloudWake(const Camera& camera) const;
    void DrawImGui();
    void ToggleTentacleLength();
    bool IsActive() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
