#include "GpuParticleEffectManager.h"

#include "GpuParticleEffectSerializer.h"
#include "GpuParticleSystem.h"

#include <utility>

namespace ReepEngine {

bool GpuParticleEffectManager::LoadEffect(const std::string& name, const std::string& path) {
	gpuParticle::ParticleEffectData effectData;
	if (!gpuParticle::GpuParticleEffectSerializer::Load(path, effectData)) {
		return false;
	}
	return RegisterEffect(name, effectData);
}

bool GpuParticleEffectManager::RegisterEffect(const std::string& name, const gpuParticle::ParticleEffectData& effectData) {
	if (name.empty()) {
		return false;
	}

	gpuParticle::ParticleEffectData normalizedEffect = effectData;
	gpuParticle::NormalizeParticleEffectData(normalizedEffect);
	effects_[name] = std::move(normalizedEffect);
	return true;
}

const gpuParticle::ParticleEffectData* GpuParticleEffectManager::GetEffect(const std::string& name) const {
	const auto it = effects_.find(name);
	return it == effects_.end() ? nullptr : &it->second;
}

bool GpuParticleEffectManager::ApplyToSystem(const std::string& name, GpuParticleSystem& system) const {
	const gpuParticle::ParticleEffectData* effectData = GetEffect(name);
	if (!effectData) {
		return false;
	}

	system.ApplyEffectData(*effectData);
	return true;
}

void GpuParticleEffectManager::Clear() {
	effects_.clear();
}

} // namespace ReepEngine
