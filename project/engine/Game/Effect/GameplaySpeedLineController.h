#pragma once
#include <cstdint>
#include <memory>

class Camera;
class DirectXCommon;
class GpuParticleSystem;
class RailShooterCameraRig;
class SrvManager;

class GameplaySpeedLineController {
public:
    static constexpr uint32_t kMaxParticles = 128;
    static constexpr uint32_t kMaxEmitPerFrame = 8;

    GameplaySpeedLineController();
    ~GameplaySpeedLineController();
    bool Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, Camera* camera,
        RailShooterCameraRig* rig);
    void Finalize();
    void Reset();
    void Update(float deltaTime, bool ordinaryGameplayActive);
    void Draw();
    uint32_t GetActiveParticleEstimate() const;
private:
    std::unique_ptr<GpuParticleSystem> particles_;
    DirectXCommon* dxCommon_ = nullptr;
    Camera* camera_ = nullptr;
    RailShooterCameraRig* rig_ = nullptr;
    bool active_ = false;
    uint32_t seed_ = 1;
};
