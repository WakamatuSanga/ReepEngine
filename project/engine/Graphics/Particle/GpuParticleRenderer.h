#pragma once

#include <cstdint>
#include <d3d12.h>
#include <optional>
#include <string>
#include <unordered_map>
#include <wrl.h>

namespace ReepEngine {

class Camera;
class DirectXCommon;
class GpuParticleResources;
struct Matrix4x4;
namespace gpuParticle {
struct ParticleDebugInfo;
struct ParticleType;
struct PerView;
struct State;
}

class GpuParticleRenderer {
public:
	bool Initialize(DirectXCommon* dxCommon);
    bool SetAfterCloudRendering() { afterCloud_ = true; return CreatePipelineState(); }
	bool RefreshParticleTypeTextures(gpuParticle::State& state);
	void ReloadParticleTypeTextures(gpuParticle::State& state);
	void UpdateView(const Camera* camera, const Matrix4x4* particleToWorld = nullptr);
	void Draw(ID3D12GraphicsCommandList* commandList, GpuParticleResources& resources, const gpuParticle::State& state);
	uint32_t GetTextureIndex() const { return particleTextureIndex_; }
	uint32_t GetFallbackTextureDescriptorIndex() const { return fallbackTextureDescriptorIndex_; }
	bool IsUsingFallbackTexture(const gpuParticle::ParticleType& particleType) const;
	bool IsParticleBlendEnabled() const { return particleBlendEnabled_; }
	D3D12_BLEND GetParticleSrcBlend() const { return particleSrcBlend_; }
	D3D12_BLEND GetParticleDestBlend() const { return particleDestBlend_; }
	D3D12_BLEND GetParticleSrcBlendAlpha() const { return particleSrcBlendAlpha_; }
	D3D12_BLEND GetParticleDestBlendAlpha() const { return particleDestBlendAlpha_; }

private:
	bool CreateRootSignature();
	bool CreatePipelineState();
	std::optional<uint32_t> ResolveParticleTextureDescriptorIndex(const std::string& texturePath);
	std::optional<uint32_t> GetDescriptorIndex(D3D12_GPU_DESCRIPTOR_HANDLE handle) const;

	DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> perViewResource_;
	gpuParticle::PerView* perViewData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> particleDebugResource_;
	gpuParticle::ParticleDebugInfo* particleDebugData_ = nullptr;
	uint32_t particleTextureIndex_ = 0;
	uint32_t fallbackTextureDescriptorIndex_ = 0;
	D3D12_GPU_DESCRIPTOR_HANDLE particleTextureTableHandle_{};
	std::unordered_map<std::string, uint32_t> textureDescriptorIndexCache_;
	bool particleTexturesReady_ = true;
	bool particleBlendEnabled_ = true;
    bool afterCloud_ = false;
	D3D12_BLEND particleSrcBlend_ = D3D12_BLEND_SRC_ALPHA;
	D3D12_BLEND particleDestBlend_ = D3D12_BLEND_INV_SRC_ALPHA;
	D3D12_BLEND particleSrcBlendAlpha_ = D3D12_BLEND_ONE;
	D3D12_BLEND particleDestBlendAlpha_ = D3D12_BLEND_ZERO;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> drawRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> drawPipelineState_;
};

} // namespace ReepEngine
