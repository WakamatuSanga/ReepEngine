#pragma once
#include <string>
#include <vector>
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>
#include <memory>
#include "externals/DirectXTex/DirectXTex.h"

namespace ReepEngine {

class DirectXCommon;
class SrvManager;

class TextureManager {
    friend struct std::default_delete<TextureManager>;

    class ConstructionKey {
        friend class TextureManager;
        ConstructionKey() = default;
    };

public:
    explicit TextureManager(ConstructionKey) {}
    static TextureManager* GetInstance();

    void Initialize(DirectXCommon* dxCommon, SrvManager* srvManager);
    void Finalize();

    bool IsLoaded(const std::string& filePath) const;
    void LoadTexture(const std::string& filePath);
    bool TryLoadTexture(const std::string& filePath);
    uint32_t GetTextureIndexByFilePath(const std::string& filePath);
    D3D12_GPU_DESCRIPTOR_HANDLE GetSrvHandleGPU(uint32_t textureIndex);
    void ReleaseIntermediateResources();
    const DirectX::TexMetadata& GetMetaData(uint32_t textureIndex);

private:
    ~TextureManager() = default;
    TextureManager(const TextureManager&) = delete;
    TextureManager& operator=(const TextureManager&) = delete;

    struct TextureData {
        std::string filePath;
        DirectX::TexMetadata metadata;
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        Microsoft::WRL::ComPtr<ID3D12Resource> intermediateResource;
        D3D12_CPU_DESCRIPTOR_HANDLE srvHandleCPU{};
        D3D12_GPU_DESCRIPTOR_HANDLE srvHandleGPU{};
        uint32_t srvIndex = 0;
    };

    std::vector<TextureData> textureDatas_;
    static std::unique_ptr<TextureManager> sInstance;

    DirectXCommon* dxCommon_ = nullptr;
    SrvManager* srvManager_ = nullptr;
};

} // namespace ReepEngine
