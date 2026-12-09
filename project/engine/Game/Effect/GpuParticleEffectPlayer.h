#pragma once

#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ReepEngine {
class Camera;
class DirectXCommon;
class GpuParticleSystem;
class SrvManager;
}

class GpuParticleEffectPlayer {
public:
    GpuParticleEffectPlayer();
    ~GpuParticleEffectPlayer();

    bool Initialize(ReepEngine::DirectXCommon* dxCommon, ReepEngine::SrvManager* srvManager);
    void Finalize();
    void Update(float deltaTime, const ReepEngine::Camera* camera);
    void Draw();
    void DrawAfterCloud();
    void DrawImGui();

    bool PlayGpuParticleEffectAt(const std::string& jsonPath, const ReepEngine::Vector3& position);
    bool PlayGpuParticleEffectAt(const std::string& jsonPath, const ReepEngine::Vector3& position,
        float scale, float brightness, float amount, float lifetime);
    void StopEffect(const std::string& jsonPath);
    bool PrepareEffect(const std::string& jsonPath);
    bool ReloadEffect(const std::string& jsonPath);
    bool PrepareBurstEffect(const std::string& jsonPath);
    bool QueueBurst(const std::string& jsonPath, const ReepEngine::Vector3& position);
    void SetBurstRailWind(bool enabled, const ReepEngine::Vector3& direction);

    using FollowHandle = uint64_t;
    struct DamageSource {
        ReepEngine::Vector3 position{};
        ReepEngine::Vector3 direction{0, 1, 0};
        float scale = 1;
        float intensity = 1;
        float smokeMix = 0.65f;
        float duration = 4.6f;
    };
    bool PrepareDamageEffect();
    FollowHandle StartDamageEffect(const DamageSource& source);
    bool FollowDamageEffect(FollowHandle handle, const DamageSource& source);
    void StopDamageEmission(FollowHandle handle); // Existing particles finish naturally.
    void EndDamageEffect(FollowHandle handle); // Force-clear, including particles.
    bool IsDamageEffectAlive(FollowHandle handle) const;

    const std::string& GetLastEffectPath() const { return lastEffectPath_; }
    const std::string& GetLastResult() const { return lastResult_; }
    const ReepEngine::Vector3& GetLastPosition() const { return lastPosition_; }
    uint64_t GetPlayCount() const { return playCount_; }
    uint64_t GetMissingJsonCount() const { return missingJsonCount_; }
    uint64_t GetFailedPlayCount() const { return failedPlayCount_; }
    uint32_t GetActiveParticleEstimate() const { return activeParticleEstimate_; }

private:
    struct EffectInstance;
    struct FollowingEffect;
    void UpdateFollowingEffects(float deltaTime, const ReepEngine::Camera* camera);
    void DrawFollowingEffects();
    void ConfigureFollowingEffect(FollowingEffect& effect);
    std::vector<std::unique_ptr<FollowingEffect>> followingEffects_;
    uint64_t nextFollowHandle_ = 0;

    EffectInstance* FindInstance(const std::string& jsonPath);
    EffectInstance* FindOrCreateInstance(const std::string& jsonPath);
    bool LoadInstance(EffectInstance& instance);
    void RecordResult(const std::string& path, const ReepEngine::Vector3& position, const std::string& result);

    ReepEngine::DirectXCommon* dxCommon_ = nullptr;
    ReepEngine::SrvManager* srvManager_ = nullptr;
    std::vector<std::unique_ptr<EffectInstance>> effects_;
    std::string lastEffectPath_ = "None";
    std::string lastResult_ = "Not initialized";
    ReepEngine::Vector3 lastPosition_{ 0.0f, 0.0f, 0.0f };
    uint64_t playCount_ = 0;
    uint64_t missingJsonCount_ = 0;
    uint64_t failedPlayCount_ = 0;
    uint32_t activeParticleEstimate_ = 0;
    bool isInitialized_ = false;
    uint64_t descriptorGeneration_ = 0;
};
