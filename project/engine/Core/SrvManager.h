#pragma once
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <stdexcept>
#include <vector>

namespace ReepEngine {

class DirectXCommon;

class SrvDescriptorUnavailable : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class SrvManager {
    friend struct std::default_delete<SrvManager>;

    class ConstructionKey {
        friend class SrvManager;
        ConstructionKey() = default;
    };

public:
    explicit SrvManager(ConstructionKey) {}
    static SrvManager* GetInstance();

    bool Initialize(DirectXCommon* dxCommon);
    uint32_t Allocate();
    void Release(uint32_t index, uint64_t generation);
    uint64_t GetGeneration() const { return generation_; }
    bool CanAllocate(uint32_t count = 1) const;
    void CreateCBV(uint32_t cbvIndex, ID3D12Resource* pResource, UINT sizeInBytes);
    void CreateSRVforStructuredBuffer(uint32_t srvIndex, ID3D12Resource* pResource, UINT numElements, UINT structureByteStride);
    void CreateSRVforTexture2D(uint32_t srvIndex, ID3D12Resource* pResource, DXGI_FORMAT format, UINT mipLevels);
    void CreateSRVforTextureCube(uint32_t srvIndex, ID3D12Resource* pResource, DXGI_FORMAT format, UINT mipLevels);
    void CreateUAVforStructuredBuffer(uint32_t uavIndex, ID3D12Resource* pResource, UINT numElements, UINT structureByteStride);
    void PreDraw();

    ID3D12DescriptorHeap* GetSrvDescriptorHeap() const;
    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(uint32_t index);
    D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(uint32_t index);

private:
    ~SrvManager() = default;
    SrvManager(const SrvManager&) = delete;
    SrvManager& operator=(const SrvManager&) = delete;

    static std::unique_ptr<SrvManager> sInstance;
    static constexpr uint32_t kFirstAllocatableIndex = 1;

    uint32_t GetCapacity() const;
    bool IsIssuedIndex(uint32_t index, uint32_t capacity) const;
    D3D12_CPU_DESCRIPTOR_HANDLE GetWriteDescriptorHandle(uint32_t index);

    DirectXCommon* dxCommon_ = nullptr;
    uint64_t heapGeneration_ = 0;
    uint32_t useIndex_ = kFirstAllocatableIndex;
    uint64_t generation_ = 0;
    std::vector<uint32_t> releasedIndices_;
};

} // namespace ReepEngine
