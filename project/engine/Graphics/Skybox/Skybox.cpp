#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Skybox.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/CloudSceneryLayout.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Engine/Graphics/Texture/TextureManager.h"
#include <cassert>

namespace ReepEngine {

using namespace matrixMath;

void Skybox::Initialize(SkyboxCommon* skyboxCommon) {
    assert(skyboxCommon);
    skyboxCommon_ = skyboxCommon;

    CreateVertexResource();
    CreateTransformationMatrixResource();
}

void Skybox::SetTexture(const std::string& filePath) {
    TextureManager* texManager = TextureManager::GetInstance();
    texManager->LoadTexture(filePath);
    textureIndex_ = texManager->GetTextureIndexByFilePath(filePath);

    assert(texManager->GetMetaData(textureIndex_).IsCubemap());
}

void Skybox::Update() {
    transformationMatrixData_->blueFraming = { blueFramingStrength_, 0.0f, 0.0f, 0.0f };
    if (camera_) {
        Matrix4x4 worldMatrix = MakeAffine(transform_.scale, transform_.rotate, transform_.translate);
        transformationMatrixData_->wvp = Multipty(worldMatrix, camera_->GetViewProjectionMatrix());
    } else {
        transformationMatrixData_->wvp = MakeIdentity4x4();
    }
}

void Skybox::Draw() {
    assert(skyboxCommon_);

    ID3D12GraphicsCommandList* commandList = skyboxCommon_->GetDxCommon()->GetCommandList();
    const auto style=renderStyleComparison::ResolveBackground();
    transformationMatrixData_->styleControl=style.control;transformationMatrixData_->styleZenith=style.zenith;transformationMatrixData_->styleHorizon=style.horizon;
    transformationMatrixData_->styleCloudShadow=style.cumulusShadow;transformationMatrixData_->styleCloudHighlight=style.cumulusLight;
    transformationMatrixData_->styleSun=style.sun;transformationMatrixData_->styleSunColor=style.sunColor;transformationMatrixData_->styleCumulus=style.cumulus;
    transformationMatrixData_->styleCumulusExtra=style.cumulusExtra;transformationMatrixData_->styleCumulusDistribution=style.cumulusDistribution;
    transformationMatrixData_->styleCloudRelief=style.cloudRelief;transformationMatrixData_->styleCloudLayout=style.cloudLayout;
    transformationMatrixData_->depthControl=style.depthControl;transformationMatrixData_->depthStyle=style.depthStyle;
    const auto scenery = style.depthControl.x > 0 ? CloudSceneryLayout::Build(camera_, sceneryRig_,
        renderStyleComparison::GetCloudSettings(), sceneryCloudPass_ ? sceneryCloudPass_->GetSceneryFlowOffset() : Vector3{},
        0.0f, sceneryCloudPass_ ? sceneryCloudPass_->GetSideBankTravel() : 0.0f) : CloudSceneryLayout{};
    transformationMatrixData_->bankCenters=scenery.centers;transformationMatrixData_->bankRadii=scenery.radii;
    const Vector3 position=camera_?camera_->GetViewTranslate():Vector3{};transformationMatrixData_->styleCamera={position.x,position.y,position.z,0};
    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    commandList->SetGraphicsRootConstantBufferView(0, transformationMatrixResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootDescriptorTable(1, TextureManager::GetInstance()->GetSrvHandleGPU(textureIndex_));
    commandList->DrawInstanced(36, 1, 0, 0);
}

void Skybox::CreateVertexResource() {
    vertexResource_ = skyboxCommon_->GetDxCommon()->CreateBufferResource(sizeof(VertexData) * 36);
    vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
    vertexBufferView_.SizeInBytes = sizeof(VertexData) * 36;
    vertexBufferView_.StrideInBytes = sizeof(VertexData);

    vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

    const float s = 1.0f;
    const VertexData vertices[] = {
        {{-s,  s,  s, 1.0f}}, {{ s,  s,  s, 1.0f}}, {{-s, -s,  s, 1.0f}},
        {{-s, -s,  s, 1.0f}}, {{ s,  s,  s, 1.0f}}, {{ s, -s,  s, 1.0f}},

        {{ s,  s, -s, 1.0f}}, {{-s,  s, -s, 1.0f}}, {{ s, -s, -s, 1.0f}},
        {{ s, -s, -s, 1.0f}}, {{-s,  s, -s, 1.0f}}, {{-s, -s, -s, 1.0f}},

        {{-s,  s, -s, 1.0f}}, {{-s,  s,  s, 1.0f}}, {{-s, -s, -s, 1.0f}},
        {{-s, -s, -s, 1.0f}}, {{-s,  s,  s, 1.0f}}, {{-s, -s,  s, 1.0f}},

        {{ s,  s,  s, 1.0f}}, {{ s,  s, -s, 1.0f}}, {{ s, -s,  s, 1.0f}},
        {{ s, -s,  s, 1.0f}}, {{ s,  s, -s, 1.0f}}, {{ s, -s, -s, 1.0f}},

        {{-s,  s, -s, 1.0f}}, {{ s,  s, -s, 1.0f}}, {{-s,  s,  s, 1.0f}},
        {{-s,  s,  s, 1.0f}}, {{ s,  s, -s, 1.0f}}, {{ s,  s,  s, 1.0f}},

        {{-s, -s,  s, 1.0f}}, {{ s, -s,  s, 1.0f}}, {{-s, -s, -s, 1.0f}},
        {{-s, -s, -s, 1.0f}}, {{ s, -s,  s, 1.0f}}, {{ s, -s, -s, 1.0f}},
    };

    for (size_t i = 0; i < _countof(vertices); ++i) {
        vertexData_[i] = vertices[i];
    }
}

void Skybox::CreateTransformationMatrixResource() {
    transformationMatrixResource_ = skyboxCommon_->GetDxCommon()->CreateBufferResource(sizeof(TransformationMatrix));
    transformationMatrixResource_->Map(0, nullptr, reinterpret_cast<void**>(&transformationMatrixData_));
    *transformationMatrixData_={};
    transformationMatrixData_->wvp = MakeIdentity4x4();
    transformationMatrixData_->blueFraming = {};
}

} // namespace ReepEngine
