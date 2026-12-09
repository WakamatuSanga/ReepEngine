#pragma once

#include "GpuParticleEffectData.h"

#include <cstdint>
#include <string>

namespace ReepEngine {

class GpuParticleResources;
class GpuParticleRenderer;
namespace gpuParticle {
struct State;
}

class GpuParticleEditor {
public:
	GpuParticleEditor();

	void DrawImGui(gpuParticle::State& state, GpuParticleResources& resources, GpuParticleRenderer& renderer, uint32_t particleTextureIndex);

private:
	void SyncEditingEffectDataFromState(const gpuParticle::State& state);
	void ApplyEditingEffectDataToState(gpuParticle::State& state, GpuParticleResources& resources, GpuParticleRenderer& renderer);

	gpuParticle::ParticleEffectData editingEffectData_;
	char effectPath_[260]{};
	std::string effectIoStatus_;
	int selectedEmitterIndex_ = 0;
	int selectedParticleTypeIndex_ = 0;
};

} // namespace ReepEngine
