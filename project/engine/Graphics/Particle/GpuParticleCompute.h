#pragma once

#include <d3d12.h>
#include <wrl.h>

namespace ReepEngine {

class DirectXCommon;
class GpuParticleResources;
namespace gpuParticle {
struct InitializeInfo;
struct RecycleInfo;
struct State;
struct UpdateInfo;
}

class GpuParticleCompute {
public:
	bool Initialize(DirectXCommon* dxCommon, const gpuParticle::State& state);
	void Dispatch(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);

private:
	bool CreateConstantBuffers(const gpuParticle::State& state);
	bool CreateInitializeFreeListRootSignature();
	bool CreateInitializeRootSignature();
	bool CreateEmitRootSignature();
	bool CreateUpdateRootSignature();
	bool CreateRecycleRootSignature();
	bool CreatePipelineStates();
	void DispatchInitializeFreeListIfNeeded(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);
	void ResetDeadListCounterIfNeeded(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);
	void DispatchInitializeIfNeeded(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);
	void DispatchEmitIfNeeded(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);
	void WriteUpdateConstants(const gpuParticle::State& state);
	void DispatchUpdate(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);
	void DispatchRecycleIfNeeded(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, gpuParticle::State& state);
	void UpdateFreeListEstimate(gpuParticle::State& state, float deltaTime);

	DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> initializeInfoResource_;
	gpuParticle::InitializeInfo* initializeInfoData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> updateInfoResource_;
	gpuParticle::UpdateInfo* updateInfoData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> recycleInfoResource_;
	gpuParticle::RecycleInfo* recycleInfoData_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12RootSignature> initializeFreeListRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> initializeFreeListPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> initializeRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> initializePipelineState_;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> emitRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> emitPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> updateRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> updatePipelineState_;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> recycleRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> recyclePipelineState_;
};

} // namespace ReepEngine
