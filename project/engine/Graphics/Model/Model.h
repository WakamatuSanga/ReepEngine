#pragma once
#include "ModelCommon.h"
#include "Matrix4x4.h"
#include <string>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

namespace ReepEngine {

class Model {
public:
    struct IndexDrawRange {
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
        int32_t baseVertexLocation = 0;
    };

    struct VertexData {
        Vector4 position;
        Vector2 texcoord;
        Vector3 normal;
        Vector3 tangent{ 1.0f, 0.0f, 0.0f };
        float jointWarning = 0.0f;
    };

    struct MaterialData {
        std::string materialName;
        std::string textureFilePath;
        std::string baseColorTexturePath;
        std::string normalTexturePath;
        std::string metallicRoughnessTexturePath;
        std::string specularF0TexturePath;
        uint32_t textureIndex = 0;
        uint32_t baseColorTextureIndex = 0;
        uint32_t normalTextureIndex = 0;
        uint32_t metallicRoughnessTextureIndex = 0;
        uint32_t specularF0TextureIndex = 0;
        bool usePBR = false;
        bool hasNormalMap = false;
        bool hasMetallicRoughnessMap = false;
        bool hasSpecularF0Map = false;
        float metallicFactor = 1.0f;
        float roughnessFactor = 1.0f;
        float normalScale = 1.0f;
    };

    struct ModelData {
        std::vector<VertexData> vertices;
        std::vector<uint32_t> indices;
        std::vector<IndexDrawRange> indexDrawRanges;
        MaterialData material;
    };

    struct Material {
        Vector4 color;
        int32_t enableLighting;
        float padding[3];
        Matrix4x4 uvTransform;
        float alphaReference;
        int32_t usePBR;
        float metallicFactor;
        float roughnessFactor;
        float normalScale;
        int32_t hasNormalMap;
        int32_t hasMetallicRoughnessMap;
        int32_t hasSpecularF0Map;
    };

    struct IndexDrawMaterialBinding {
        D3D12_GPU_VIRTUAL_ADDRESS materialBufferAddress = 0;
        uint32_t baseColorTextureIndex = 0;
        uint32_t normalTextureIndex = 0;
        uint32_t metallicRoughnessTextureIndex = 0;
        uint32_t specularF0TextureIndex = 0;
    };

public:
    void Initialize(ModelCommon* modelCommon, const std::string& directoryPath, const std::string& filename);

    // 生成済みのModelDataを直接渡す用
    void Initialize(ModelCommon* modelCommon, const ModelData& modelData);

    void Draw(D3D12_GPU_VIRTUAL_ADDRESS materialOverride = 0);
    void SetVertices(const std::vector<VertexData>& vertices);
    void SetVertexBufferViewOverride(const D3D12_VERTEX_BUFFER_VIEW* vertexBufferView);
    void ClearVertexBufferViewOverride();
    uint64_t GetVertexBufferOverrideLastUse() const { return vertexBufferOverrideLastUse_; }

    void SetTextureIndex(uint32_t index);
    void SetIndexDrawMaterialBindings(
        std::vector<IndexDrawMaterialBinding> bindings);
    void ClearIndexDrawMaterialBindings();
    void DrawPbrMaterialImGui();
    size_t GetVertexCount() const { return modelData_.vertices.size(); }
    const std::vector<VertexData>& GetVertices() const { return modelData_.vertices; }
    size_t GetIndexCount() const { return modelData_.indices.size(); }
    size_t GetMaterialCount() const { return 1; }

    bool HasMaterial() const { return materialData_ != nullptr; }
    bool TryReadMaterial(Material& material) const;
    void SetMaterialColor(const Vector4& color);
    void SetMaterialOpacity(float opacity);
    void SetMaterialAppearance(const Vector4& color, bool lighting, float alphaReference);
    void SetMaterialLighting(bool lighting, float alphaReference);
    void SetMaterialUvTransform(const Matrix4x4& transform);
    bool InitializeSkinnedMaterial(const Vector4& color, float alphaReference, float metallic, float roughness);
    static Material MakeSkinnedMaterial(const Vector4& color, float alphaReference, float metallic, float roughness);
    D3D12_GPU_VIRTUAL_ADDRESS GetMaterialBufferAddress() const;
    size_t GetLastMaterialBindingCount() const { return lastMaterialBindingCount_; }
    size_t GetLastMaterialBindingFailureCount() const { return lastMaterialBindingFailureCount_; }
    bool HasLastIndexDrawMaterialBindingResult() const {
        return hasLastIndexDrawMaterialBindingResult_;
    }
    bool WasLastIndexDrawMaterialBindingSuccessful(
        size_t bindingIndex) const;

    static MaterialData LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& filename);
    static ModelData LoadObjFile(const std::string& directoryPath, const std::string& filename);
    static void SetGlobalPbrLightingDisabled(bool isDisabled);
    static bool IsGlobalPbrLightingDisabled();

    // 三角形ポリゴンで球のモデルデータを生成する関数
    static ModelData CreateSphereData(uint32_t subdivision = 16);
    static ModelData CreatePlaneData();
    static ModelData CreateCircleData(uint32_t subdivision = 32);
    static ModelData CreateRingData(
        uint32_t subdivision = 32,
        float innerRadius = 0.5f,
        float outerRadius = 1.0f,
        float startAngle = 0.0f,
        float endAngle = 6.2831853f,
        float startRadius = 1.0f,
        float endRadius = 1.0f);
    static ModelData CreateTorusData(uint32_t majorSubdivision = 32, uint32_t minorSubdivision = 16, float majorRadius = 0.7f, float minorRadius = 0.3f);
    static ModelData CreateCylinderData(uint32_t subdivision = 32, float radius = 1.0f, float height = 2.0f);
    static ModelData CreateEffectCylinderData(uint32_t subdivision = 32, float topRadius = 1.0f, float bottomRadius = 1.0f, float height = 3.0f);
    static ModelData CreateConeData(uint32_t subdivision = 32, float radius = 1.0f, float height = 2.0f);
    static ModelData CreateTriangleData();
    static ModelData CreateBoxData();

private:
    void DrawIndexRanges(ID3D12GraphicsCommandList* commandList) const;
    bool DrawIndexRangesWithMaterials(
        ID3D12GraphicsCommandList* commandList) const;

    ModelCommon* modelCommon_ = nullptr;
    ModelData modelData_; // 読み込んだデータを保持

    Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
    const D3D12_VERTEX_BUFFER_VIEW* vertexBufferViewOverride_ = nullptr;
    uint64_t vertexBufferOverrideLastUse_ = 0;
    VertexData* vertexData_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
    D3D12_INDEX_BUFFER_VIEW indexBufferView_{};
    uint32_t* indexData_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
    Material* materialData_ = nullptr;
    std::vector<IndexDrawMaterialBinding> indexDrawMaterialBindings_;
    mutable std::vector<uint8_t> lastMaterialBindingSucceeded_;
    mutable size_t lastMaterialBindingCount_ = 0;
    mutable size_t lastMaterialBindingFailureCount_ = 0;
    mutable bool hasLastIndexDrawMaterialBindingResult_ = false;

    static bool sGlobalPbrLightingDisabled;
};

} // namespace ReepEngine
