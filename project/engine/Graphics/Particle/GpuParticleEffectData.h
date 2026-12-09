#pragma once

#include "GpuParticleTypes.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace ReepEngine {

namespace gpuParticle {

struct ParticleEffectRuntimeSettings {
	bool randomEnabled = true;
	bool useFreeListEmit = false;
	bool generateUnusedList = false;
	bool useDeadList = false;
	bool autoRecycleDeadList = false;
	bool autoReuseDeadParticles = false;
	bool updateEnabled = true;
	uint32_t maxActiveParticles = kParticleCount;
	uint32_t maxEmitPerFrame = kParticleCount;
};

struct ParticleEffectData {
	std::vector<Emitter> emitters;
	std::vector<ParticleType> particleTypes;
	ParticleEffectRuntimeSettings runtime;
};

inline ParticleType MakeDefaultParticleEffectType(size_t index) {
	State defaultState;
	EnsureDefaultParticleTypes(defaultState);

	ParticleType type = GetParticleType(defaultState, static_cast<uint32_t>(index));
	if (index >= defaultState.particleTypes.size()) {
		type.name = "Particle Type " + std::to_string(index);
	}
	return type;
}

inline void ClampParticleMotion(ParticleType& type) {
	type.startScale = (std::max)(type.startScale, 0.001f);
	type.endScale = (std::max)(type.endScale, 0.001f);
	type.lifeTimeMin = (std::max)(type.lifeTimeMin, 0.01f);
	type.lifeTimeMax = (std::max)(type.lifeTimeMax, type.lifeTimeMin);
	type.speedMin = (std::max)(type.speedMin, 0.0f);
	type.speedMax = (std::max)(type.speedMax, type.speedMin);
	type.drag = (std::max)(type.drag, 0.0f);
	type.restitution = std::clamp(type.restitution, 0.0f, 1.0f);
	type.friction = std::clamp(type.friction, 0.0f, 1.0f);
	type.bounceVelocityThreshold = (std::max)(type.bounceVelocityThreshold, 0.0f);
	type.maxBounceCount = std::clamp(type.maxBounceCount, 0u, 255u);
	type.collisionDamping = std::clamp(type.collisionDamping, 0.0f, 2.0f);
	type.influenceResponseScale = std::clamp(type.influenceResponseScale, 0.0f, 10.0f);
	type.railFlowScale = std::clamp(type.railFlowScale, 0.0f, 10.0f);
}

inline void ClampParticleChargeGather(ParticleType& type) {
	type.chargeGatherStrength = (std::max)(type.chargeGatherStrength, 0.0f);
	type.chargeGatherKillRadius = (std::max)(type.chargeGatherKillRadius, 0.001f);
	type.chargeGatherSwirlStrength = (std::max)(type.chargeGatherSwirlStrength, 0.0f);
	type.chargeGatherResponseScale = std::clamp(type.chargeGatherResponseScale, 0.0f, 10.0f);
	type.chargeGatherTargetMode = std::clamp(type.chargeGatherTargetMode, 0u, 3u);
}

inline void ClampParticleAtlasFrames(ParticleType& type) {
	type.frameCount = std::clamp(type.frameCount, 1u, type.atlasRows * type.atlasColumns);
	type.frameSpeed = (std::max)(type.frameSpeed, 0.0f);
}

inline void NormalizeParticleEffectType(ParticleType& type) {
	if (type.textureIndex < 0) {
		type.textureIndex = 0;
	}
	ClampParticleMotion(type);
	type.streakLength = std::clamp(type.streakLength, 0.0f, 10.0f);
	type.streakWidth = std::clamp(type.streakWidth, 0.001f, 1.0f);
	ClampParticleChargeGather(type);
	type.atlasRows = std::clamp(type.atlasRows, 1u, 64u);
	type.atlasColumns = std::clamp(type.atlasColumns, 1u, 64u);
	ClampParticleAtlasFrames(type);
}

inline void NormalizeParticleEffectEmitter(Emitter& emitter) {
	emitter.radius = (std::max)(emitter.radius, 0.0f);
	emitter.shape = ClampEmitterShape(emitter.shape);
	emitter.boxSize.x = (std::max)(emitter.boxSize.x, 0.0f);
	emitter.boxSize.y = (std::max)(emitter.boxSize.y, 0.0f);
	emitter.boxSize.z = (std::max)(emitter.boxSize.z, 0.0f);
	emitter.coneHeight = (std::max)(emitter.coneHeight, 0.001f);
	emitter.emitCount = (std::min)(emitter.emitCount, kParticleCount);
	emitter.emitInterval = (std::max)(emitter.emitInterval, 0.0f);
	emitter.emissionRate = (std::max)(emitter.emissionRate, 0.0f);
	emitter.emitTimer = 0.0f;
	emitter.emissionAccumulator = 0.0f;
	emitter.pendingEmitCount = 0;
	emitter.pendingEmit = false;
}

inline void NormalizeParticleEffectData(ParticleEffectData& effectData) {
	if (effectData.particleTypes.size() > kMaxParticleTypes) {
		effectData.particleTypes.resize(kMaxParticleTypes);
	}
	if (effectData.particleTypes.empty()) {
		State defaultState;
		EnsureDefaultParticleTypes(defaultState);
		effectData.particleTypes = defaultState.particleTypes;
	}
	if (effectData.emitters.empty()) {
		effectData.emitters.push_back(Emitter{});
	}

	for (ParticleType& type : effectData.particleTypes) {
		NormalizeParticleEffectType(type);
	}
	for (Emitter& emitter : effectData.emitters) {
		NormalizeParticleEffectEmitter(emitter);
		emitter.particleTypeIndex = (std::min)(emitter.particleTypeIndex, static_cast<uint32_t>(effectData.particleTypes.size() - 1));
	}
}

inline ParticleEffectData CreateParticleEffectDataFromState(const State& state) {
	ParticleEffectData effectData;
	effectData.emitters = state.emitters;
	effectData.particleTypes = state.particleTypes;
	effectData.runtime.randomEnabled = state.isRandomInitializeEnabled;
	effectData.runtime.useFreeListEmit = state.useFreeListEmit;
	effectData.runtime.generateUnusedList = state.useFreeListEmit;
	effectData.runtime.useDeadList = state.useDeadList;
	effectData.runtime.autoRecycleDeadList = state.autoRecycleDeadList;
	effectData.runtime.autoReuseDeadParticles = state.autoRecycleDeadList;
	effectData.runtime.updateEnabled = state.isUpdateEnabled;
	effectData.runtime.maxActiveParticles = state.maxActiveParticles;
	effectData.runtime.maxEmitPerFrame = state.maxEmitPerFrame;
	NormalizeParticleEffectData(effectData);
	return effectData;
}

inline void ResetTransientStateForEffect(State& state) {
	state.needsEmitDispatch = false;
	state.needsRecycleDispatch = false;
	state.needsCounterReadback = false;
	state.isCounterReadbackPending = false;
	state.isCounterReadbackValid = false;
	state.actualFreeListCount = 0;
	state.actualDeadListCount = 0;
	state.lastEmitDispatchCount = 0;
	state.lastRecycleDispatchCount = 0;
	state.lastRequestedEmitCount = 0;
	state.lastActualEmitCount = 0;
	state.lastSkippedEmitCount = 0;
	state.lastReusedCount = 0;
	ResetListsForFreeListMode(state);
	RequestInitialize(state);
	if (state.useFreeListEmit) {
		RequestEmit(state);
	}
}

inline void ApplyParticleEffectDataToState(const ParticleEffectData& effectData, State& state) {
	ParticleEffectData normalizedEffect = effectData;
	NormalizeParticleEffectData(normalizedEffect);

	state.emitters = std::move(normalizedEffect.emitters);
	state.particleTypes = std::move(normalizedEffect.particleTypes);
	state.isRandomInitializeEnabled = normalizedEffect.runtime.randomEnabled;
	state.useFreeListEmit = normalizedEffect.runtime.useFreeListEmit || normalizedEffect.runtime.generateUnusedList;
	state.useDeadList = normalizedEffect.runtime.useDeadList;
	state.autoRecycleDeadList = normalizedEffect.runtime.autoRecycleDeadList || normalizedEffect.runtime.autoReuseDeadParticles;
	state.isUpdateEnabled = normalizedEffect.runtime.updateEnabled;
	state.maxActiveParticles = std::clamp(normalizedEffect.runtime.maxActiveParticles, 1u, kParticleCount);
	state.maxEmitPerFrame = std::clamp(normalizedEffect.runtime.maxEmitPerFrame, 1u, kParticleCount);

	ClampEmitterParticleTypeIndices(state);
	ResetTransientStateForEffect(state);
}

} // namespace gpuParticle

} // namespace ReepEngine
