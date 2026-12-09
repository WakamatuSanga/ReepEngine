#pragma once

#include "GpuParticleTypes.h"

#include <cstddef>
#include <memory>

namespace ReepEngine {

class Camera;
class DirectXCommon;
class GpuParticleCompute;
class GpuParticleEditor;
class GpuParticleRenderer;
class GpuParticleResources;
class SrvManager;
namespace gpuParticle {
struct ParticleEffectData;
}

class GpuParticleSystem {
public:
	GpuParticleSystem();
	~GpuParticleSystem();

	bool Initialize(DirectXCommon* dxCommon, SrvManager* srvManager);
	void ApplyEffectData(const gpuParticle::ParticleEffectData& effectData);
	bool PlayEffectDataAt(const gpuParticle::ParticleEffectData& effectData, const Vector3& position);
	bool QueueBurst(const gpuParticle::ParticleEffectData& effectData, const Vector3& position);
	bool SetEmitterRuntime(size_t index, const gpuParticle::Emitter& emitter);
	bool SetParticleTypeRuntime(size_t index, const gpuParticle::ParticleType& type);
	void SetDeltaTime(float deltaTime);
    bool SetAfterCloudRendering();
	void SetInfluenceFields(const Vector4* centersAndRadius, const Vector4* params, uint32_t count);
	void SetParticleInfluenceEnabled(bool enabled);
	void SetParticleInfluenceResponseScale(float scale);
	void SetRailParticleFlow(bool enabled, const Vector3& cameraPosition, const Vector3& direction, float speed, float scale, float spawnAheadDistance, float despawnBehindDistance, bool asAcceleration = false);
	void SetChargeGather(bool enabled, const Vector3& targetPosition, float chargeRate, float strengthScale, float swirlScale, float brightnessScale);
	void SetRuntimePoolOptions(bool generateUnusedList, bool useDeadList, bool autoReuseDeadParticles);
	void SetRuntimeParticleLimits(uint32_t maxActiveParticles, uint32_t maxEmitPerFrame);
	void SetCounterReadbackEnabled(bool enabled);
	void RequestCounterReadback();
	void ResetParticlePool();
	void Update(const Camera* camera, const Matrix4x4* particleToWorld = nullptr);
	void Draw();
	void DrawImGui();
	uint32_t GetActiveCountEstimate() const { return state_.activeCountEstimate; }
	uint32_t GetPoolCapacity() const { return gpuParticle::kParticleCount; }
	const gpuParticle::State& GetState() const { return state_; }
	bool HasPendingBursts() const { return !state_.burstEmitters.empty(); }
    bool IsInitialized() const { return isInitialized_; }
    static void SetSimulationPaused(bool paused) { sSimulationPaused = paused; }

private:
    inline static bool sSimulationPaused = false;
	uint32_t EstimateActiveParticleCount() const;

	DirectXCommon* dxCommon_ = nullptr;
	SrvManager* srvManager_ = nullptr;
	bool isInitialized_ = false;
	uint32_t burstSequence_ = 0;
	gpuParticle::State state_;
	std::unique_ptr<GpuParticleResources> resources_;
	std::unique_ptr<GpuParticleCompute> compute_;
	std::unique_ptr<GpuParticleRenderer> renderer_;
	std::unique_ptr<GpuParticleEditor> editor_;
};

} // namespace ReepEngine
