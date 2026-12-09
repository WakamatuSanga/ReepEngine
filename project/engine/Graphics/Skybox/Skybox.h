#pragma once
#include "SkyboxCommon.h"

#include "Matrix4x4.h"
#include <wrl.h>
#include <d3d12.h>
#include <string>
#include <array>
class RailShooterCameraRig;

namespace ReepEngine {

class Camera;
class VolumetricCloudPass;

class Skybox {
public:
    struct VertexData {
        Vector4 position;
    };

    struct TransformationMatrix {
        Matrix4x4 wvp;
        Vector4 styleControl{},styleZenith{},styleHorizon{},styleCloudShadow{},styleCloudHighlight{},styleSun{},styleSunColor{},styleCumulus{},styleCamera{},styleCumulusExtra{},styleCumulusDistribution{},styleCloudRelief{},styleCloudLayout{};
        Vector4 blueFraming{}; // x: title-only strength, zero keeps the original sky.
        Vector4 depthControl{},depthStyle{};
        std::array<Vector4,16> bankCenters{},bankRadii{};
    };

public:
    void Initialize(SkyboxCommon* skyboxCommon);
    void Update();
    void Draw();

    void SetSceneryReferenceRig(const RailShooterCameraRig* rig,const VolumetricCloudPass* pass=nullptr){sceneryRig_=rig;sceneryCloudPass_=pass;}
    void SetCamera(Camera* camera) { camera_ = camera; }
    void SetTexture(const std::string& filePath);
    void SetTextureIndex(uint32_t textureIndex) { textureIndex_ = textureIndex; }
    void SetScale(const Vector3& scale) { transform_.scale = scale; }
    void SetTranslate(const Vector3& translate) { transform_.translate = translate; }
    void SetBlueFramingStrength(float strength) { blueFramingStrength_ = strength; }

private:
    void CreateVertexResource();
    void CreateTransformationMatrixResource();

private:
    SkyboxCommon* skyboxCommon_ = nullptr;
    Camera* camera_ = nullptr;
    const RailShooterCameraRig* sceneryRig_=nullptr;
    const VolumetricCloudPass* sceneryCloudPass_=nullptr;
    float blueFramingStrength_ = 0.0f;

    Transform transform_{ {100.0f, 100.0f, 100.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f} };
    uint32_t textureIndex_ = 0;

    Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
    VertexData* vertexData_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D12Resource> transformationMatrixResource_;
    TransformationMatrix* transformationMatrixData_ = nullptr;
};

} // namespace ReepEngine
