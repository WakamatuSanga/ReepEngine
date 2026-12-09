#pragma once
#include <cstdint>
#include <memory>

namespace ReepEngine {
class Camera;
class DirectXCommon;
class GpuParticleSystem;
}
class RailShooterCameraRig;
namespace ReepEngine { class SrvManager; }

class GameplaySpeedLineController {
public:
    static constexpr uint32_t kMaxParticles = 128;
    static constexpr uint32_t kMaxEmitPerFrame = 8;

    GameplaySpeedLineController();
    ~GameplaySpeedLineController();
    bool Initialize(ReepEngine::DirectXCommon* dxCommon, ReepEngine::SrvManager* srvManager, ReepEngine::Camera* camera,
        RailShooterCameraRig* rig);
    void Finalize();
    void Reset();
    void Update(float deltaTime, bool ordinaryGameplayActive);
    void Draw();
    uint32_t GetActiveParticleEstimate() const;
private:
    std::unique_ptr<ReepEngine::GpuParticleSystem> particles_;
    ReepEngine::DirectXCommon* dxCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    RailShooterCameraRig* rig_ = nullptr;
    bool active_ = false;
    uint32_t seed_ = 1;
};
