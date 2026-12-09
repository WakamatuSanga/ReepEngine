#pragma once

#include "Engine/Math/Matrix4x4.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ReepEngine {
class Camera;
class DirectXCommon;
class GpuParticleSystem;
class LockedWingSmokePass;
class SrvManager;
}

namespace ReepEngine::gpuParticle {
struct Emitter;
struct ParticleType;
}

class LockedWingMissileExhaustController {
public:
    enum class SlotState : uint8_t {
        kFree,
        kEmitting,
        kDraining,
    };

    LockedWingMissileExhaustController();
    ~LockedWingMissileExhaustController();

    bool Initialize(
        ReepEngine::DirectXCommon* dxCommon,
        ReepEngine::SrvManager* srvManager,
        ReepEngine::Camera* camera);
    void Finalize();
    void Update(float scaledDeltaTime);
    void Draw();
    void DrawSmoke();
    void DrawImGui();

    uint64_t Start(
        uint64_t existingHandle,
        const ReepEngine::Vector3& projectilePosition,
        const ReepEngine::Vector3& flightDirection);
    bool UpdateMissile(
        uint64_t handle,
        const ReepEngine::Vector3& projectilePosition,
        const ReepEngine::Vector3& flightDirection,
        const std::span<const ReepEngine::Vector3>& flightPath = {});
    void Stop(uint64_t handle);
    void Reset(bool resetStatistics);

private:
    static constexpr uint32_t kHardSlotCapacity = 32;

    struct Slot {
        SlotState state = SlotState::kFree;
        uint32_t generation = 1;
        float drainRemaining = 0.0f;
        ReepEngine::Vector3 position{};
        ReepEngine::Vector3 direction{ 0.0f, 0.0f, -1.0f };
        float smokeDistanceRemaining = 0.0f;
        bool smokeStarted = false;
    };

    bool LoadPreset();
    bool DecodeHandle(uint64_t handle, uint32_t& slotIndex) const;
    uint64_t MakeHandle(uint32_t slotIndex) const;
    bool SetSlotEmitters(
        uint32_t slotIndex,
        bool enabled,
        const ReepEngine::Vector3& position,
        const ReepEngine::Vector3& direction);
    void ApplyRuntimeScale();
    void ReleaseDrainedSlots(float scaledDeltaTime);
    void EmitSmokeTrail(Slot& slot, const ReepEngine::Vector3& nozzle, const ReepEngine::Vector3& exhaustDirection,
        const std::span<const ReepEngine::Vector3>& flightPath);

    ReepEngine::DirectXCommon* dxCommon_ = nullptr;
    ReepEngine::SrvManager* srvManager_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    std::unique_ptr<ReepEngine::GpuParticleSystem> particleSystem_;
    std::unique_ptr<ReepEngine::LockedWingSmokePass> smoke_;
    std::vector<ReepEngine::gpuParticle::Emitter> emitterTemplates_;
    std::vector<ReepEngine::gpuParticle::ParticleType> particleTypeTemplates_;
    std::array<Slot, kHardSlotCapacity> slots_{};

    std::string presetPath_ =
        "resources/effects/gpu/locked_wing_missile_exhaust.json";
    std::string loadStatus_ = "未初期化";
    uint32_t emittersPerSlot_ = 0;
    int maxEmitterCount_ = 16;
    float exhaustRearOffset_ = 0.20f;
    float runtimeScaleMultiplier_ = 1.0f;
    float appliedRuntimeScaleMultiplier_ = -1.0f;
    float jsonBaseScale_ = 0.55f;
    float finalAppliedScale_ = 0.55f;
    float maxParticleLifetime_ = 0.25f;

    uint64_t lastHandle_ = 0;
    SlotState lastSlotState_ = SlotState::kFree;
    ReepEngine::Vector3 lastExhaustPosition_{};
    ReepEngine::Vector3 lastExhaustDirection_{ 0.0f, 0.0f, -1.0f };
    uint64_t emitterAcquireSuccessCount_ = 0;
    uint64_t emitterShortageCount_ = 0;
    uint64_t emitterStopCount_ = 0;
    uint64_t drainingStartCount_ = 0;
    uint64_t slotReleaseCount_ = 0;
    uint64_t doubleStartPreventionCount_ = 0;
    uint64_t doubleReleasePreventionCount_ = 0;
    uint64_t invalidTransformStopCount_ = 0;
    bool initialized_ = false;
};
