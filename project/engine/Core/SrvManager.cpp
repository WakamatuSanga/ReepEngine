#include "SrvManager.h"
#include "DirectXCommon.h"
#include <algorithm>

namespace ReepEngine {

std::unique_ptr<SrvManager> SrvManager::sInstance = nullptr;

SrvManager* SrvManager::GetInstance() {
    if (!sInstance) {
        sInstance = std::make_unique<SrvManager>(ConstructionKey{});
    }
    return sInstance.get();
}

ID3D12DescriptorHeap* SrvManager::GetSrvDescriptorHeap() const {
    if (!dxCommon_ || dxCommon_->GetSrvHeapGeneration() != heapGeneration_) return nullptr;
    return dxCommon_->GetSrvDescriptorHeap();
}

bool SrvManager::Initialize(DirectXCommon* dxCommon) {
    auto* heap = dxCommon ? dxCommon->GetSrvDescriptorHeap() : nullptr;
    const uint32_t capacity = heap ? dxCommon->GetSrvDescriptorCapacity() : 0;
    if (capacity <= kFirstAllocatableIndex) return false;

    releasedIndices_.reserve(capacity - kFirstAllocatableIndex);
    dxCommon_ = dxCommon;
    heapGeneration_ = dxCommon->GetSrvHeapGeneration();
    useIndex_ = kFirstAllocatableIndex;
    ++generation_;
    releasedIndices_.clear();
    return true;
}

uint32_t SrvManager::GetCapacity() const {
    return GetSrvDescriptorHeap() ? dxCommon_->GetSrvDescriptorCapacity() : 0;
}

bool SrvManager::IsIssuedIndex(uint32_t index, uint32_t capacity) const {
    return index >= kFirstAllocatableIndex && index < useIndex_ && index < capacity;
}

uint32_t SrvManager::Allocate() {
    const uint32_t capacity = GetCapacity();
    while (!releasedIndices_.empty()) {
        const uint32_t index = releasedIndices_.back();
        releasedIndices_.pop_back();
        if (IsIssuedIndex(index, capacity)) return index;
    }
    if (useIndex_ >= capacity) throw SrvDescriptorUnavailable("Shared SRV descriptor capacity exhausted or heap unavailable");
    return useIndex_++;
}

void SrvManager::Release(uint32_t index, uint64_t generation) {
    if (generation != generation_ || !IsIssuedIndex(index, GetCapacity())) return;
    if (std::find(releasedIndices_.begin(), releasedIndices_.end(), index) == releasedIndices_.end()) releasedIndices_.push_back(index);
}

bool SrvManager::CanAllocate(uint32_t count) const {
    const uint32_t capacity = GetCapacity();
    if (capacity <= kFirstAllocatableIndex) return false;
    const uint32_t newSlots = useIndex_ < capacity ? capacity - useIndex_ : 0;
    if (count <= newSlots) return true;

    const auto reusable = std::count_if(releasedIndices_.begin(), releasedIndices_.end(), [this, capacity](uint32_t index) {
        return IsIssuedIndex(index, capacity);
    });
    return count - newSlots <= static_cast<uint32_t>(reusable);
}

D3D12_CPU_DESCRIPTOR_HANDLE SrvManager::GetWriteDescriptorHandle(uint32_t index) {
    if (!IsIssuedIndex(index, GetCapacity()) ||
        std::find(releasedIndices_.begin(), releasedIndices_.end(), index) != releasedIndices_.end()) {
        throw SrvDescriptorUnavailable("Shared SRV write requires a valid allocated slot");
    }
    return GetCPUDescriptorHandle(index);
}

void SrvManager::CreateCBV(uint32_t cbvIndex, ID3D12Resource* pResource, UINT sizeInBytes) {
    D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = GetWriteDescriptorHandle(cbvIndex);
    D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc{};
    cbvDesc.BufferLocation = pResource->GetGPUVirtualAddress();
    cbvDesc.SizeInBytes = sizeInBytes;

    dxCommon_->GetDevice()->CreateConstantBufferView(&cbvDesc, handleCPU);
}

void SrvManager::CreateSRVforStructuredBuffer(uint32_t srvIndex, ID3D12Resource* pResource, UINT numElements, UINT structureByteStride) {
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Buffer.NumElements = numElements;
    srvDesc.Buffer.StructureByteStride = structureByteStride;
    srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;

    D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = GetWriteDescriptorHandle(srvIndex);
    dxCommon_->GetDevice()->CreateShaderResourceView(pResource, &srvDesc, handleCPU);
}

void SrvManager::CreateSRVforTexture2D(uint32_t srvIndex, ID3D12Resource* pResource, DXGI_FORMAT format, UINT mipLevels) {
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = format;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = mipLevels;

    D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = GetWriteDescriptorHandle(srvIndex);
    dxCommon_->GetDevice()->CreateShaderResourceView(pResource, &srvDesc, handleCPU);
}

void SrvManager::CreateSRVforTextureCube(uint32_t srvIndex, ID3D12Resource* pResource, DXGI_FORMAT format, UINT mipLevels) {
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = format;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
    srvDesc.TextureCube.MipLevels = mipLevels;
    srvDesc.TextureCube.MostDetailedMip = 0;
    srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;

    D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = GetWriteDescriptorHandle(srvIndex);
    dxCommon_->GetDevice()->CreateShaderResourceView(pResource, &srvDesc, handleCPU);
}

void SrvManager::CreateUAVforStructuredBuffer(uint32_t uavIndex, ID3D12Resource* pResource, UINT numElements, UINT structureByteStride) {
    D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
    uavDesc.Format = DXGI_FORMAT_UNKNOWN;
    uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    uavDesc.Buffer.FirstElement = 0;
    uavDesc.Buffer.NumElements = numElements;
    uavDesc.Buffer.StructureByteStride = structureByteStride;
    uavDesc.Buffer.CounterOffsetInBytes = 0;
    uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;

    D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = GetWriteDescriptorHandle(uavIndex);
    dxCommon_->GetDevice()->CreateUnorderedAccessView(pResource, nullptr, &uavDesc, handleCPU);
}

void SrvManager::PreDraw() {
    auto* heap = GetSrvDescriptorHeap();
    if (!heap) throw SrvDescriptorUnavailable("Shared SRV heap is unavailable for drawing");
    ID3D12DescriptorHeap* descriptorHeaps[] = { heap };
    dxCommon_->GetCommandList()->SetDescriptorHeaps(1, descriptorHeaps);
}

D3D12_CPU_DESCRIPTOR_HANDLE SrvManager::GetCPUDescriptorHandle(uint32_t index) {
    if (!GetSrvDescriptorHeap()) throw SrvDescriptorUnavailable("Shared SRV heap is unavailable");
    return dxCommon_->GetSRVCPUDescriptorHandle(index);
}

D3D12_GPU_DESCRIPTOR_HANDLE SrvManager::GetGPUDescriptorHandle(uint32_t index) {
    if (!GetSrvDescriptorHeap()) throw SrvDescriptorUnavailable("Shared SRV heap is unavailable");
    return dxCommon_->GetSRVGPUDescriptorHandle(index);
}

} // namespace ReepEngine
