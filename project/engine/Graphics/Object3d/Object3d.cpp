#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Object3d.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Model/Model.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Texture/TextureManager.h"
#include "Engine/Utility/Logger.h"
#include <string>
#include <algorithm>
#include <bit>
#include <cmath>

namespace ReepEngine {

using namespace matrixMath;

namespace {
    bool HasSameComponents(const Vector3& left, const Vector3& right) {
        // Keep the matrix inputs exact, including the sign of zero.
        return std::bit_cast<std::uint32_t>(left.x) == std::bit_cast<std::uint32_t>(right.x) &&
            std::bit_cast<std::uint32_t>(left.y) == std::bit_cast<std::uint32_t>(right.y) &&
            std::bit_cast<std::uint32_t>(left.z) == std::bit_cast<std::uint32_t>(right.z);
    }

    bool CreateAndMapObject3dBuffer(
        Object3dCommon* object3dCommon,
        size_t sizeInBytes,
        Microsoft::WRL::ComPtr<ID3D12Resource>& resource,
        void** mappedData,
        const char* label) {
        if (mappedData) {
            *mappedData = nullptr;
        }
        if (!object3dCommon) {
            logger::Log(std::string("[Object3d] ") + label + " failed: object3dCommon_ is null");
            return false;
        }

        DirectXCommon* dxCommon = object3dCommon->GetDxCommon();
        if (!dxCommon) {
            logger::Log(std::string("[Object3d] ") + label + " failed: dxCommon is null");
            return false;
        }

        resource = dxCommon->CreateBufferResource(sizeInBytes);
        if (!resource) {
            logger::Log(std::string("[Object3d] ") + label + " failed: CreateBufferResource returned null");
            return false;
        }

        HRESULT hr = resource->Map(0, nullptr, mappedData);
        if (FAILED(hr) || !mappedData || !*mappedData) {
            logger::Log(std::string("[Object3d] ") + label + " failed: Map failed hr=" + std::to_string(static_cast<long>(hr)));
            resource.Reset();
            if (mappedData) {
                *mappedData = nullptr;
            }
            return false;
        }
        return true;
    }
}

void Object3d::Initialize(Object3dCommon* object3dCommon) {
    initialized_ = false;
    object3dCommon_ = object3dCommon;

    if (!object3dCommon_) {
        logger::Log("[Object3d] Initialize failed: object3dCommon is null");
        return;
    }
    if (!object3dCommon_->GetDxCommon()) {
        logger::Log("[Object3d] Initialize failed: dxCommon is null");
        return;
    }

    transform_ = { {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f} };
    transformDirty_ = true;

    initialized_ =
        CreateTransformationMatrixResource() &&
        CreateDirectionalLightResource() &&
        CreateEnvironmentMapResource() &&
        CreateDissolveResource() &&
        CreateRandomNoiseResource() &&
        CreateRingAppearanceResource();

    if (!initialized_) {
        logger::Log("[Object3d] Initialize failed: one or more resources were not created");
    }
}

void Object3d::SetStyleTarget(renderStyleComparison::Target target) {
    styleTarget_=target;
    if(target!=renderStyleComparison::Target::kNone && !outlineTransformResource_ && object3dCommon_)
        CreateAndMapObject3dBuffer(object3dCommon_,sizeof(TransformationMatrix),outlineTransformResource_,reinterpret_cast<void**>(&outlineTransformData_),"outlineTransformResource_");
}

bool Object3d::TryGetDirectionalLightSettings(DirectionalLightSettings& out) const {
    if (!directionalLightData_) {
        return false;
    }
    const auto& light = *directionalLightData_;
    out = { light.color, light.direction, light.intensity, light.shininess };
    return true;
}

void Object3d::ApplyDirectionalLightSettings(const DirectionalLightSettings& settings) {
    if (!directionalLightData_) {
        return;
    }
    auto& light = *directionalLightData_;
    const auto& direction = settings.direction;
    if (direction.x != light.direction.x || direction.y != light.direction.y || direction.z != light.direction.z) {
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        if (std::isfinite(length)) {
            light.direction = length > 0.0f
                ? Vector3{ direction.x / length, direction.y / length, direction.z / length }
                : direction;
        }
    }
    light.color = settings.color;
    light.intensity = settings.intensity;
    light.shininess = settings.shininess;
}

void Object3d::SetScale(const Vector3& scale) {
    if (HasSameComponents(transform_.scale, scale)) return;
    transform_.scale = scale;
    transformDirty_ = true;
}

void Object3d::SetRotate(const Vector3& rotate) {
    if (HasSameComponents(transform_.rotate, rotate)) return;
    transform_.rotate = rotate;
    transformDirty_ = true;
}

void Object3d::SetTranslate(const Vector3& translate) {
    if (HasSameComponents(transform_.translate, translate)) return;
    transform_.translate = translate;
    transformDirty_ = true;
}

void Object3d::SetTransform(const Transform& transform) {
    SetScale(transform.scale);
    SetRotate(transform.rotate);
    SetTranslate(transform.translate);
}

void Object3d::Update() {
    if (!initialized_ || !transformationMatrixData_) {
        return;
    }

    if (transformDirty_) {
        worldMatrix_ = MakeAffine(transform_.scale, transform_.rotate, transform_.translate);
        // 法線変換用の逆転置行列
        worldInverseTranspose_ = Transpoce(Inverse(worldMatrix_));
        transformDirty_ = false;
    }

    if (camera_) {
        const Matrix4x4& viewProjection = camera_->GetViewProjectionMatrix();
        transformationMatrixData_->wvp = Multipty(worldMatrix_, viewProjection);

        if (directionalLightData_) {
            directionalLightData_->cameraPosition = camera_->GetTranslate();
        }
    } else {
        transformationMatrixData_->wvp = MakeIdentity4x4();
    }

    transformationMatrixData_->outline={};
    transformationMatrixData_->world = worldMatrix_;
    transformationMatrixData_->worldInverseTranspose = worldInverseTranspose_;
}

void Object3d::Draw() {
    if (!initialized_ || !object3dCommon_ || !object3dCommon_->GetDxCommon()) {
        return;
    }
    if (!transformationMatrixResource_ || !directionalLightResource_ || !environmentMapResource_ ||
        !dissolveResource_ || !randomNoiseResource_ || !ringAppearanceResource_) {
        return;
    }

    ID3D12GraphicsCommandList* commandList = object3dCommon_->GetDxCommon()->GetCommandList();
    if (!commandList) {
        return;
    }

    const auto style=renderStyleComparison::ResolveSurface(styleTarget_);
    directionalLightData_->styleControl=style.control;directionalLightData_->styleShadow=style.shadow;
    directionalLightData_->styleHighlight=style.highlight;directionalLightData_->styleRim=style.rim;
    directionalLightData_->styleBands=style.bands;directionalLightData_->styleSun=style.sun;directionalLightData_->styleSunColor=style.sunColor;
    commandList->SetGraphicsRootConstantBufferView(1, transformationMatrixResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(3, directionalLightResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(4, environmentMapResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(6, dissolveResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(8, randomNoiseResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(9, ringAppearanceResource_->GetGPUVirtualAddress());

    if (environmentTextureIndex_ != static_cast<uint32_t>(-1)) {
        commandList->SetGraphicsRootDescriptorTable(5, TextureManager::GetInstance()->GetSrvHandleGPU(environmentTextureIndex_));
    }
    if (dissolveMaskTextureIndex_ != static_cast<uint32_t>(-1)) {
        commandList->SetGraphicsRootDescriptorTable(7, TextureManager::GetInstance()->GetSrvHandleGPU(dissolveMaskTextureIndex_));
    }

    if (model_) {
        const float width=renderStyleComparison::AircraftOutlinePixels(styleTarget_);
        if(width>0 && outlineTransformData_ && outlineTransformResource_){
            auto* dx=object3dCommon_->GetDxCommon();*outlineTransformData_=*transformationMatrixData_;
            outlineTransformData_->outline={width,2.f/(std::max)(1u,dx->GetRenderTextureWidth()),2.f/(std::max)(1u,dx->GetRenderTextureHeight()),1};
            object3dCommon_->CommonDrawOutlineSetting();
            commandList->SetGraphicsRootConstantBufferView(1,outlineTransformResource_->GetGPUVirtualAddress());
            model_->Draw(materialOverride_);
            object3dCommon_->CommonDrawSetting(Object3dCommon::BlendMode::kNormal);
            commandList->SetGraphicsRootConstantBufferView(1,transformationMatrixResource_->GetGPUVirtualAddress());
        }
        model_->Draw(materialOverride_);
    }
}

bool Object3d::CreateTransformationMatrixResource() {
    if (!CreateAndMapObject3dBuffer(
        object3dCommon_,
        sizeof(TransformationMatrix),
        transformationMatrixResource_,
        reinterpret_cast<void**>(&transformationMatrixData_),
        "transformationMatrixResource_")) {
        return false;
    }
    *transformationMatrixData_={};
    transformationMatrixData_->wvp = MakeIdentity4x4();
    transformationMatrixData_->world = MakeIdentity4x4();
    transformationMatrixData_->worldInverseTranspose = MakeIdentity4x4();
    return true;
}

bool Object3d::CreateDirectionalLightResource() {
    if (!CreateAndMapObject3dBuffer(
        object3dCommon_,
        sizeof(DirectionalLight),
        directionalLightResource_,
        reinterpret_cast<void**>(&directionalLightData_),
        "directionalLightResource_")) {
        return false;
    }
    static_assert(sizeof(DirectionalLight)==160);
    *directionalLightData_={};
    directionalLightData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
    directionalLightData_->direction = { 0.0f, -1.0f, 0.0f };
    directionalLightData_->intensity = 1.0f;
    directionalLightData_->cameraPosition = { 0.0f, 0.0f, 0.0f };
    directionalLightData_->shininess = 50.0f;
    return true;
}

bool Object3d::CreateEnvironmentMapResource() {
    if (!CreateAndMapObject3dBuffer(
        object3dCommon_,
        sizeof(EnvironmentMapData),
        environmentMapResource_,
        reinterpret_cast<void**>(&environmentMapData_),
        "environmentMapResource_")) {
        return false;
    }
    environmentMapData_->enableEnvironmentMap = 0;
    environmentMapData_->intensity = 1.0f;
    environmentMapData_->padding[0] = 0.0f;
    environmentMapData_->padding[1] = 0.0f;
    return true;
}

void Object3d::SetDissolveMaskTexture(const std::string& path) {
    TextureManager::GetInstance()->LoadTexture(path);
    dissolveMaskTextureIndex_ = TextureManager::GetInstance()->GetTextureIndexByFilePath(path);
}

bool Object3d::CreateDissolveResource() {
    if (!CreateAndMapObject3dBuffer(
        object3dCommon_,
        sizeof(DissolveData),
        dissolveResource_,
        reinterpret_cast<void**>(&dissolveData_),
        "dissolveResource_")) {
        return false;
    }
    dissolveData_->enableDissolve = 0;
    dissolveData_->threshold = 0.0f;
    dissolveData_->edgeWidth = 0.05f;
    dissolveData_->edgeGlowStrength = 0.5f;
    dissolveData_->edgeNoiseStrength = 0.25f;
    dissolveData_->padding[0] = 0.0f;
    dissolveData_->padding[1] = 0.0f;
    dissolveData_->padding[2] = 0.0f;
    dissolveData_->edgeColor = { 1.0f, 0.5f, 0.1f, 1.0f };
    SetDissolveMaskTexture("resources/postEffect/noise0.png");
    return true;
}

bool Object3d::CreateRandomNoiseResource() {
    if (!CreateAndMapObject3dBuffer(
        object3dCommon_,
        sizeof(RandomNoiseData),
        randomNoiseResource_,
        reinterpret_cast<void**>(&randomNoiseData_),
        "randomNoiseResource_")) {
        return false;
    }
    randomNoiseData_->enableRandom = 0;
    randomNoiseData_->previewRandom = 0;
    randomNoiseData_->intensity = 1.0f;
    randomNoiseData_->time = 0.0f;
    return true;
}

bool Object3d::CreateRingAppearanceResource() {
    if (!CreateAndMapObject3dBuffer(
        object3dCommon_,
        sizeof(RingAppearanceData),
        ringAppearanceResource_,
        reinterpret_cast<void**>(&ringAppearanceData_),
        "ringAppearanceResource_")) {
        return false;
    }
    ringAppearanceData_->enableRingAppearance = 0;
    ringAppearanceData_->uvDirection = 0;
    ringAppearanceData_->innerRadiusRatio = 0.45f;
    ringAppearanceData_->startAlpha = 1.0f;
    ringAppearanceData_->endAlpha = 1.0f;
    ringAppearanceData_->startFadeRange = 0.15f;
    ringAppearanceData_->endFadeRange = 0.15f;
    ringAppearanceData_->padding = 0.0f;
    ringAppearanceData_->innerColor = { 1.0f, 1.0f, 1.0f, 1.0f };
    ringAppearanceData_->outerColor = { 1.0f, 0.6f, 0.2f, 1.0f };
    return true;
}

} // namespace ReepEngine
