#include "GpuParticleCompute.h"

#include "Engine/Core/DirectXCommon.h"
#include "GpuParticleResources.h"
#include "GpuParticleTypes.h"
#include "Engine/Utility/Logger.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <d3dcompiler.h>

namespace ReepEngine {

uint32_t gpuParticle::AlignConstantBufferSize(uint32_t size) {
    constexpr uint32_t kAlignmentMask = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT - 1;
    return (size + kAlignmentMask) & ~kAlignmentMask;
}

namespace {

struct EmitterDispatchConstants {
	gpuParticle::EmitterInfo emitter{};
	uint32_t radialLaunch = 0;
};
static_assert(sizeof(EmitterDispatchConstants) == 68, "Emitter dispatch constants must match the HLSL layout.");
constexpr uint32_t kEmitterInfoDwords = sizeof(EmitterDispatchConstants) / sizeof(uint32_t);

D3D12_DESCRIPTOR_RANGE MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE type, uint32_t shaderRegister) {
	D3D12_DESCRIPTOR_RANGE range{};
	range.RangeType = type;
	range.NumDescriptors = 1;
	range.BaseShaderRegister = shaderRegister;
	range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
	return range;
}

D3D12_ROOT_PARAMETER MakeTableParameter(D3D12_DESCRIPTOR_RANGE& range) {
	D3D12_ROOT_PARAMETER parameter{};
	parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
	parameter.DescriptorTable.NumDescriptorRanges = 1;
	parameter.DescriptorTable.pDescriptorRanges = &range;
	return parameter;
}

D3D12_ROOT_PARAMETER MakeCbvParameter(uint32_t shaderRegister) {
	D3D12_ROOT_PARAMETER parameter{};
	parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
	parameter.Descriptor.ShaderRegister = shaderRegister;
	return parameter;
}

bool CreateRootSignature(ID3D12Device* device, const D3D12_ROOT_PARAMETER* parameters, uint32_t parameterCount, ID3D12RootSignature** rootSignature) {
	D3D12_ROOT_SIGNATURE_DESC desc{};
	desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
	desc.NumParameters = parameterCount;
	desc.pParameters = parameters;

	Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
	if (FAILED(hr)) {
		if (errorBlob) {
			logger::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
		}
		assert(false);
		return false;
	}

	hr = device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(), IID_PPV_ARGS(rootSignature));
	assert(SUCCEEDED(hr));
	return SUCCEEDED(hr);
}

bool CreateComputePipeline(
	DirectXCommon* dxCommon,
	ID3D12RootSignature* rootSignature,
	const wchar_t* shaderPath,
	ID3D12PipelineState** pipelineState) {
	Microsoft::WRL::ComPtr<IDxcBlob> shaderBlob = dxCommon->CompileShader(shaderPath, L"cs_6_0");
	assert(shaderBlob);
	D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature;
	desc.CS = { shaderBlob->GetBufferPointer(), shaderBlob->GetBufferSize() };
	HRESULT hr = dxCommon->GetDevice()->CreateComputePipelineState(&desc, IID_PPV_ARGS(pipelineState));
	assert(SUCCEEDED(hr));
	return SUCCEEDED(hr);
}

void InsertUavBarrier(ID3D12GraphicsCommandList* commandList) {
	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
	barrier.UAV.pResource = nullptr;
	commandList->ResourceBarrier(1, &barrier);
}

float Length(const Vector3& value) {
	return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
}

Vector3 NormalizeOrUp(const Vector3& value) {
	const float length = Length(value);
	if (length <= 0.00001f) {
		return { 0.0f, 1.0f, 0.0f };
	}
	return { value.x / length, value.y / length, value.z / length };
}

Vector3 MakePositiveVector3(const Vector3& value) {
	return {
		(std::max)(value.x, 0.0f),
		(std::max)(value.y, 0.0f),
		(std::max)(value.z, 0.0f),
	};
}

void WriteEmitterShapeSettings(const gpuParticle::Emitter& emitter, gpuParticle::InitializeInfo& info) {
	info.emitterBoxSize = MakePositiveVector3(emitter.boxSize);
	info.emitterConeHeight = (std::max)(emitter.coneHeight, 0.001f);
	info.emitterShape = static_cast<uint32_t>(gpuParticle::ClampEmitterShape(emitter.shape));
	info.padding = 0.0f;
}

void WriteEmitterShapeSettings(const gpuParticle::Emitter& emitter, gpuParticle::EmitterInfo& info) {
	info.emitterBoxSize = MakePositiveVector3(emitter.boxSize);
	info.emitterConeHeight = (std::max)(emitter.coneHeight, 0.001f);
	info.emitterShape = static_cast<uint32_t>(gpuParticle::ClampEmitterShape(emitter.shape));
	info.emitterDirection = NormalizeOrUp(emitter.direction);
}

}

bool GpuParticleCompute::Initialize(DirectXCommon* dxCommon, const gpuParticle::State& state) {
	assert(dxCommon);
	dxCommon_ = dxCommon;
	return CreateConstantBuffers(state) &&
		CreateInitializeFreeListRootSignature() &&
		CreateInitializeRootSignature() &&
		CreateEmitRootSignature() &&
		CreateUpdateRootSignature() &&
		CreateRecycleRootSignature() &&
		CreatePipelineStates();
}

bool GpuParticleCompute::CreateConstantBuffers(const gpuParticle::State& state) {
	const gpuParticle::Emitter& primaryEmitter = gpuParticle::GetPrimaryEmitter(state);

	initializeInfoResource_ = dxCommon_->CreateBufferResource(gpuParticle::AlignConstantBufferSize(sizeof(gpuParticle::InitializeInfo)));
	initializeInfoResource_->Map(0, nullptr, reinterpret_cast<void**>(&initializeInfoData_));
	initializeInfoData_->particleCount = gpuParticle::kParticleCount;
	initializeInfoData_->randomEnabled = state.isRandomInitializeEnabled ? 1u : 0u;
	initializeInfoData_->randomSeed = primaryEmitter.randomSeed;
	initializeInfoData_->emitterEnabled = (state.isEmitterEnabled && primaryEmitter.enabled) ? 1u : 0u;
	initializeInfoData_->emitterPosition = primaryEmitter.position;
	initializeInfoData_->emitterRadius = primaryEmitter.radius;
	WriteEmitterShapeSettings(primaryEmitter, *initializeInfoData_);
	initializeInfoData_->emitCount = primaryEmitter.emitCount;
	initializeInfoData_->particleTypeIndex = primaryEmitter.particleTypeIndex;

	updateInfoResource_ = dxCommon_->CreateBufferResource(gpuParticle::AlignConstantBufferSize(sizeof(gpuParticle::UpdateInfo)));
	updateInfoResource_->Map(0, nullptr, reinterpret_cast<void**>(&updateInfoData_));
	WriteUpdateConstants(state);


	recycleInfoResource_ = dxCommon_->CreateBufferResource(gpuParticle::AlignConstantBufferSize(sizeof(gpuParticle::RecycleInfo)));
	recycleInfoResource_->Map(0, nullptr, reinterpret_cast<void**>(&recycleInfoData_));
	recycleInfoData_->recycleCount = 0;
	return true;
}

bool GpuParticleCompute::CreateInitializeFreeListRootSignature() {
	D3D12_DESCRIPTOR_RANGE freeListRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 0);
	D3D12_ROOT_PARAMETER parameter = MakeTableParameter(freeListRange);
	return CreateRootSignature(dxCommon_->GetDevice(), &parameter, 1, initializeFreeListRootSignature_.GetAddressOf());
}

bool GpuParticleCompute::CreateInitializeRootSignature() {
	D3D12_DESCRIPTOR_RANGE particleRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 0);
	D3D12_DESCRIPTOR_RANGE typeRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0);
	D3D12_ROOT_PARAMETER parameters[] = {
		MakeTableParameter(particleRange),
		MakeCbvParameter(0),
		MakeTableParameter(typeRange),
	};
	return CreateRootSignature(dxCommon_->GetDevice(), parameters, _countof(parameters), initializeRootSignature_.GetAddressOf());
}

bool GpuParticleCompute::CreateEmitRootSignature() {
	D3D12_DESCRIPTOR_RANGE particleRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 0);
	D3D12_DESCRIPTOR_RANGE freeListRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1);
	D3D12_DESCRIPTOR_RANGE typeRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0);
	D3D12_ROOT_PARAMETER emitterConstants{};
	emitterConstants.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	emitterConstants.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
	emitterConstants.Constants.ShaderRegister = 0;
	emitterConstants.Constants.Num32BitValues = kEmitterInfoDwords;
	D3D12_ROOT_PARAMETER parameters[] = {
		MakeTableParameter(particleRange),
		MakeTableParameter(freeListRange),
		emitterConstants,
		MakeTableParameter(typeRange),
	};
	return CreateRootSignature(dxCommon_->GetDevice(), parameters, _countof(parameters), emitRootSignature_.GetAddressOf());
}

bool GpuParticleCompute::CreateUpdateRootSignature() {
	D3D12_DESCRIPTOR_RANGE particleRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 0);
	D3D12_DESCRIPTOR_RANGE freeListRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1);
	D3D12_DESCRIPTOR_RANGE deadListRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2);
	D3D12_DESCRIPTOR_RANGE typeRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0);
	D3D12_ROOT_PARAMETER parameters[] = {
		MakeTableParameter(particleRange),
		MakeTableParameter(freeListRange),
		MakeTableParameter(deadListRange),
		MakeCbvParameter(0),
		MakeTableParameter(typeRange),
	};
	return CreateRootSignature(dxCommon_->GetDevice(), parameters, _countof(parameters), updateRootSignature_.GetAddressOf());
}

bool GpuParticleCompute::CreateRecycleRootSignature() {
	D3D12_DESCRIPTOR_RANGE deadListRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 0);
	D3D12_DESCRIPTOR_RANGE freeListRange = MakeRange(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1);
	D3D12_ROOT_PARAMETER parameters[] = {
		MakeTableParameter(deadListRange),
		MakeTableParameter(freeListRange),
		MakeCbvParameter(0),
	};
	return CreateRootSignature(dxCommon_->GetDevice(), parameters, _countof(parameters), recycleRootSignature_.GetAddressOf());
}

bool GpuParticleCompute::CreatePipelineStates() {
	return CreateComputePipeline(dxCommon_, initializeFreeListRootSignature_.Get(), L"resources/shaders/InitializeFreeList.CS.hlsl", initializeFreeListPipelineState_.GetAddressOf()) &&
		CreateComputePipeline(dxCommon_, initializeRootSignature_.Get(), L"resources/shaders/InitializeParticle.CS.hlsl", initializePipelineState_.GetAddressOf()) &&
		CreateComputePipeline(dxCommon_, emitRootSignature_.Get(), L"resources/shaders/EmitParticle.CS.hlsl", emitPipelineState_.GetAddressOf()) &&
		CreateComputePipeline(dxCommon_, updateRootSignature_.Get(), L"resources/shaders/UpdateParticle.CS.hlsl", updatePipelineState_.GetAddressOf()) &&
		CreateComputePipeline(dxCommon_, recycleRootSignature_.Get(), L"resources/shaders/RecycleDeadParticle.CS.hlsl", recyclePipelineState_.GetAddressOf());
}

void GpuParticleCompute::Dispatch(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state) {
	DispatchInitializeFreeListIfNeeded(commandList, resources, state);
	ResetDeadListCounterIfNeeded(commandList, resources, state);
	DispatchInitializeIfNeeded(commandList, resources, state);
	DispatchEmitIfNeeded(commandList, resources, state);
	DispatchUpdate(commandList, resources, state);
	DispatchRecycleIfNeeded(commandList, resources, state);
}

void GpuParticleCompute::DispatchInitializeFreeListIfNeeded(
	ID3D12GraphicsCommandList* commandList,
	GpuParticleResources& resources,
	gpuParticle::State& state) {
	if (!state.needsInitializeFreeListDispatch) {
		return;
	}

	resources.ResetFreeListCounter(commandList);
	commandList->SetComputeRootSignature(initializeFreeListRootSignature_.Get());
	commandList->SetPipelineState(initializeFreeListPipelineState_.Get());
	commandList->SetComputeRootDescriptorTable(0, resources.GetFreeListUavHandle());
	commandList->Dispatch(gpuParticle::GetDispatchGroupCount(gpuParticle::kParticleCount), 1, 1);
	InsertUavBarrier(commandList);

	state.needsInitializeFreeListDispatch = false;
	state.isFreeListInitialized = true;
	state.freeListRemainingEstimate = gpuParticle::kParticleCount;
	state.emitBatchEstimates.clear();
}

void GpuParticleCompute::ResetDeadListCounterIfNeeded(
	ID3D12GraphicsCommandList* commandList,
	GpuParticleResources& resources,
	gpuParticle::State& state) {
	if (!state.needsDeadListCounterReset) {
		return;
	}
	resources.ResetDeadListCounter(commandList);
	InsertUavBarrier(commandList);
	state.needsDeadListCounterReset = false;
	state.isDeadListReady = true;
	state.deadListCountEstimate = 0;
}

void GpuParticleCompute::DispatchInitializeIfNeeded(
	ID3D12GraphicsCommandList* commandList,
	GpuParticleResources& resources,
	gpuParticle::State& state) {
	if (!state.needsInitializeDispatch) {
		return;
	}

	resources.TransitionParticleResource(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	const gpuParticle::Emitter& emitter = gpuParticle::GetPrimaryEmitter(state);
	const float emissionAccumulator = emitter.emissionAccumulator;
	const bool shouldRestoreEmissionAccumulator = emitter.emissionRate > 0.0f;
	initializeInfoData_->particleCount = gpuParticle::kParticleCount;
	initializeInfoData_->randomEnabled = state.isRandomInitializeEnabled ? 1u : 0u;
	initializeInfoData_->randomSeed = emitter.randomSeed;
	initializeInfoData_->emitterEnabled = ((state.isEmitterEnabled && emitter.enabled) || state.useFreeListEmit) ? 1u : 0u;
	initializeInfoData_->emitterPosition = emitter.position;
	initializeInfoData_->emitterRadius = emitter.radius;
	WriteEmitterShapeSettings(emitter, *initializeInfoData_);
	const uint32_t initializeEmitCount = emitter.pendingEmitCount > 0 ? emitter.pendingEmitCount : emitter.emitCount;
	initializeInfoData_->emitCount = state.useFreeListEmit ? 0u : (std::min)(initializeEmitCount, gpuParticle::kParticleCount);
	initializeInfoData_->particleTypeIndex = emitter.particleTypeIndex;

	commandList->SetComputeRootSignature(initializeRootSignature_.Get());
	commandList->SetPipelineState(initializePipelineState_.Get());
	commandList->SetComputeRootDescriptorTable(0, resources.GetParticleUavHandle());
	commandList->SetComputeRootConstantBufferView(1, initializeInfoResource_->GetGPUVirtualAddress());
	commandList->SetComputeRootDescriptorTable(2, resources.GetParticleTypeSrvHandle());
	commandList->Dispatch(gpuParticle::GetDispatchGroupCount(gpuParticle::kParticleCount), 1, 1);
	InsertUavBarrier(commandList);
	resources.TransitionParticleResource(commandList, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

	state.needsInitializeDispatch = false;
	state.elapsedTimeSinceInitialize = 0.0f;
	gpuParticle::ResetEmitterTimersAndPending(state);
	if (shouldRestoreEmissionAccumulator && !state.emitters.empty()) {
		state.emitters.front().emissionAccumulator = emissionAccumulator;
	}
	state.activeCountEstimate = state.useFreeListEmit
		? 0u
		: (state.isEmitterEnabled ? gpuParticle::GetEnabledEmitterEmitCountSum(state) : gpuParticle::kParticleCount);
}

void GpuParticleCompute::DispatchEmitIfNeeded(
	ID3D12GraphicsCommandList* commandList,
	GpuParticleResources& resources,
	gpuParticle::State& state) {
	if (!state.useFreeListEmit || !state.isEmitterEnabled || state.needsInitializeDispatch
		|| (!state.needsEmitDispatch && state.burstEmitters.empty())) {
		return;
	}

	resources.TransitionParticleResource(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	commandList->SetComputeRootSignature(emitRootSignature_.Get());
	commandList->SetPipelineState(emitPipelineState_.Get());
	commandList->SetComputeRootDescriptorTable(0, resources.GetParticleUavHandle());
	commandList->SetComputeRootDescriptorTable(1, resources.GetFreeListUavHandle());
	commandList->SetComputeRootDescriptorTable(3, resources.GetParticleTypeSrvHandle());

	uint32_t totalEmitCount = 0;
	const auto dispatchEmitter = [&](const gpuParticle::Emitter& emitter, uint32_t actualEmitCount, bool radialLaunch) {
		EmitterDispatchConstants constants{};
		constants.radialLaunch = radialLaunch ? 1u : 0u;
		auto& emitterInfo = constants.emitter;
		emitterInfo.emitCount = actualEmitCount;
		emitterInfo.randomSeed = emitter.randomSeed;
		emitterInfo.randomEnabled = state.isRandomInitializeEnabled ? 1u : 0u;
		emitterInfo.particleTypeIndex = emitter.particleTypeIndex;
		emitterInfo.emitterPosition = emitter.position;
		emitterInfo.emitterRadius = emitter.radius;
		WriteEmitterShapeSettings(emitter, emitterInfo);
		// Keep each emitter's constants in the recorded command stream.
		commandList->SetComputeRoot32BitConstants(2, kEmitterInfoDwords, &constants, 0);
		commandList->Dispatch(gpuParticle::GetDispatchGroupCount(actualEmitCount), 1, 1);
		InsertUavBarrier(commandList);

		state.freeListRemainingEstimate -= actualEmitCount;
		state.activeCountEstimate = (std::min)(state.activeCountEstimate + actualEmitCount, gpuParticle::kParticleCount);
		state.emitBatchEstimates.push_back({ actualEmitCount, 0.0f, gpuParticle::GetParticleType(state, emitter.particleTypeIndex).lifeTimeMax });
		totalEmitCount += actualEmitCount;
	};

	bool hasPendingEmit = false;
	for (gpuParticle::Emitter& emitter : state.emitters) {
		if (!emitter.enabled || !emitter.pendingEmit) {
			continue;
		}
		const uint32_t requestedEmitCount = emitter.pendingEmitCount > 0 ? emitter.pendingEmitCount : emitter.emitCount;
		const uint32_t actualEmitCount = (std::min)({ requestedEmitCount, gpuParticle::kParticleCount, state.freeListRemainingEstimate });
		if (actualEmitCount > 0) {
			dispatchEmitter(emitter, actualEmitCount, false);
		}
		if (actualEmitCount < requestedEmitCount) {
			if (actualEmitCount > 0) {
				state.lastSkippedEmitCount = (std::min)(state.lastSkippedEmitCount + requestedEmitCount - actualEmitCount, gpuParticle::kParticleCount);
				emitter.pendingEmitCount = requestedEmitCount - actualEmitCount;
			}
			hasPendingEmit = true;
		} else {
			emitter.pendingEmit = false;
			emitter.pendingEmitCount = 0;
			emitter.emitTimer = 0.0f;
		}
	}
	for (const gpuParticle::Emitter& emitter : state.burstEmitters) {
		const uint32_t frameRoom = state.maxEmitPerFrame - (std::min)(totalEmitCount, state.maxEmitPerFrame);
		const uint32_t activeRoom = state.maxActiveParticles - (std::min)(state.activeCountEstimate, state.maxActiveParticles);
		const uint32_t actualEmitCount = (std::min)({ emitter.emitCount, frameRoom, activeRoom, state.freeListRemainingEstimate });
		state.lastRequestedEmitCount = (std::min)(state.lastRequestedEmitCount + emitter.emitCount, gpuParticle::kParticleCount);
		state.lastSkippedEmitCount = (std::min)(state.lastSkippedEmitCount + emitter.emitCount - actualEmitCount, gpuParticle::kParticleCount);
		if (actualEmitCount > 0) {
			dispatchEmitter(emitter, actualEmitCount, emitter.shape == gpuParticle::EmitterShape::kSphere);
		}
	}
	state.burstEmitters.clear();
	state.lastEmitDispatchCount = totalEmitCount;
	state.lastActualEmitCount = totalEmitCount;
	state.needsEmitDispatch = hasPendingEmit;
}

void GpuParticleCompute::WriteUpdateConstants(const gpuParticle::State& state) {
	updateInfoData_->particleCount = gpuParticle::kParticleCount;
	updateInfoData_->deltaTime = state.deltaTime;
	updateInfoData_->freeListEnabled = state.useFreeListEmit ? 1u : 0u;
	updateInfoData_->deadListEnabled = (state.useFreeListEmit && state.useDeadList) ? 1u : 0u;
	updateInfoData_->influenceCentersAndRadius = state.influenceCentersAndRadius;
	updateInfoData_->influenceParams = state.influenceParams;
	updateInfoData_->influenceFieldCount = std::clamp(state.influenceFieldCount, 0u, gpuParticle::kMaxInfluenceFields);
	updateInfoData_->enableParticleInfluence = state.enableParticleInfluence ? 1u : 0u;
	updateInfoData_->particleInfluenceResponseScale = std::clamp(state.particleInfluenceResponseScale, 0.0f, 10.0f);
	updateInfoData_->railFlowAsAcceleration = state.railFlowAsAcceleration ? 1u : 0u;
	updateInfoData_->railFlowDirectionSpeed = { state.railFlowDirection.x, state.railFlowDirection.y, state.railFlowDirection.z, (std::max)(state.railFlowSpeed, 0.0f) };
	updateInfoData_->railFlowSettings = { state.enableRailParticleFlow ? 1.0f : 0.0f, std::clamp(state.railFlowScale, 0.0f, 10.0f), (std::max)(state.railSpawnAheadDistance, 0.0f), (std::max)(state.railDespawnBehindDistance, 0.0f) };
	updateInfoData_->railFlowCameraPosition = { state.railFlowCameraPosition.x, state.railFlowCameraPosition.y, state.railFlowCameraPosition.z, 1.0f };
	updateInfoData_->chargeGatherTargetAndRate = { state.chargeGatherTargetPosition.x, state.chargeGatherTargetPosition.y, state.chargeGatherTargetPosition.z, std::clamp(state.chargeGatherRate, 0.0f, 1.0f) };
	updateInfoData_->chargeGatherSettings = { state.enableChargeGather ? 1.0f : 0.0f, std::clamp(state.chargeGatherStrengthScale, 0.0f, 10.0f), std::clamp(state.chargeGatherSwirlScale, 0.0f, 10.0f), std::clamp(state.chargeGatherBrightnessScale, 0.0f, 10.0f) };
}

void GpuParticleCompute::DispatchUpdate(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state) {
	if (!state.isUpdateEnabled || state.needsInitializeDispatch) {
		return;
	}

	WriteUpdateConstants(state);
	resources.TransitionParticleResource(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	commandList->SetComputeRootSignature(updateRootSignature_.Get());
	commandList->SetPipelineState(updatePipelineState_.Get());
	commandList->SetComputeRootDescriptorTable(0, resources.GetParticleUavHandle());
	commandList->SetComputeRootDescriptorTable(1, resources.GetFreeListUavHandle());
	commandList->SetComputeRootDescriptorTable(2, resources.GetDeadListUavHandle());
	commandList->SetComputeRootConstantBufferView(3, updateInfoResource_->GetGPUVirtualAddress());
	commandList->SetComputeRootDescriptorTable(4, resources.GetParticleTypeSrvHandle());
	commandList->Dispatch(gpuParticle::GetDispatchGroupCount(gpuParticle::kParticleCount), 1, 1);
	InsertUavBarrier(commandList);
	resources.TransitionParticleResource(commandList, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

	state.elapsedTimeSinceInitialize += state.deltaTime;
	if (state.useFreeListEmit) {
		UpdateFreeListEstimate(state, state.deltaTime);
	}
}

void GpuParticleCompute::DispatchRecycleIfNeeded(
	ID3D12GraphicsCommandList* commandList,
	GpuParticleResources& resources,
	gpuParticle::State& state) {
	if (!state.useFreeListEmit || !state.useDeadList) {
		state.needsRecycleDispatch = false;
		return;
	}
	if (state.autoRecycleDeadList && state.deadListCountEstimate > 0) {
		state.needsRecycleDispatch = true;
	}
	if (!state.needsRecycleDispatch || state.deadListCountEstimate == 0) {
		state.needsRecycleDispatch = false;
		return;
	}

	uint32_t count = (std::min)(state.recycleCount, state.deadListCountEstimate);
	count = (std::min)(count, gpuParticle::kParticleCount - state.freeListRemainingEstimate);
	if (count == 0) {
		state.needsRecycleDispatch = false;
		return;
	}

	recycleInfoData_->recycleCount = count;
	commandList->SetComputeRootSignature(recycleRootSignature_.Get());
	commandList->SetPipelineState(recyclePipelineState_.Get());
	commandList->SetComputeRootDescriptorTable(0, resources.GetDeadListUavHandle());
	commandList->SetComputeRootDescriptorTable(1, resources.GetFreeListUavHandle());
	commandList->SetComputeRootConstantBufferView(2, recycleInfoResource_->GetGPUVirtualAddress());
	commandList->Dispatch(gpuParticle::GetDispatchGroupCount(count), 1, 1);
	InsertUavBarrier(commandList);

	state.deadListCountEstimate -= count;
	state.freeListRemainingEstimate = (std::min)(state.freeListRemainingEstimate + count, gpuParticle::kParticleCount);
	state.lastRecycleDispatchCount = count;
	state.lastReusedCount = count;
	state.needsRecycleDispatch = false;
}

void GpuParticleCompute::UpdateFreeListEstimate(gpuParticle::State& state, float deltaTime) {
	uint32_t returnedCount = 0;
	for (gpuParticle::EmitBatchEstimate& batch : state.emitBatchEstimates) {
		batch.elapsedTime += deltaTime;
		if (batch.elapsedTime >= batch.returnDelay) {
			returnedCount += batch.particleCount;
			batch.particleCount = 0;
		}
	}
	state.emitBatchEstimates.erase(
		std::remove_if(
			state.emitBatchEstimates.begin(),
			state.emitBatchEstimates.end(),
			[](const gpuParticle::EmitBatchEstimate& batch) { return batch.particleCount == 0; }),
		state.emitBatchEstimates.end());
	if (returnedCount == 0) {
		return;
	}

	state.activeCountEstimate = returnedCount >= state.activeCountEstimate ? 0u : state.activeCountEstimate - returnedCount;
	if (state.useDeadList) {
		state.deadListCountEstimate = (std::min)(state.deadListCountEstimate + returnedCount, gpuParticle::kParticleCount);
	} else {
		state.freeListRemainingEstimate = (std::min)(state.freeListRemainingEstimate + returnedCount, gpuParticle::kParticleCount);
	}
}

} // namespace ReepEngine
