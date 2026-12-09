#include "Sprite.h"
#include "SpriteCommon.h"
#include "Matrix4x4.h"
#include "Engine/Core/WinApp.h"
#include "Engine/Graphics/Texture/TextureManager.h"
#include <cassert>
#include <algorithm>

namespace ReepEngine {

namespace {
constexpr float kNoiseOffMode = 0.0f;
constexpr float kScreenStaticMode = 1.0f;
constexpr float kTextureNoiseMode = 2.0f;
}

using namespace matrixMath;

void Sprite::Initialize(SpriteCommon* spriteCommon) {
    assert(spriteCommon);
    spriteCommon_ = spriteCommon;

    // 位置やサイズ、回転の初期値
    position_ = { 0.0f, 0.0f };
    size_ = { 640.0f, 360.0f };
    rotation_ = 0.0f;
    textureIndex_ = 0;

    // --- テクスチャ範囲指定の初期値 ---
    textureLeftTop_ = { 0.0f, 0.0f };
    textureSize_ = { 100.0f, 100.0f };

    DirectXCommon* dxCommon = spriteCommon_->GetDxCommon();

    // --- 各種バッファリソースの生成とマッピング ---

    // 1. 頂点バッファ (4頂点)
    vertexResource_ = dxCommon->CreateBufferResource(sizeof(VertexData) * 4);
    vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
    vertexBufferView_.SizeInBytes = sizeof(VertexData) * 4;
    vertexBufferView_.StrideInBytes = sizeof(VertexData);
    vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

    // 2. インデックスバッファ (2ポリゴン = 6インデックス)
    indexResource_ = dxCommon->CreateBufferResource(sizeof(uint32_t) * 6);
    indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
    indexBufferView_.SizeInBytes = sizeof(uint32_t) * 6;
    indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
    indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData_));
    // インデックスデータの設定 (0,1,2 と 1,3,2 の三角形)
    indexData_[0] = 0; indexData_[1] = 1; indexData_[2] = 2;
    indexData_[3] = 1; indexData_[4] = 3; indexData_[5] = 2;

    // 3. マテリアル用定数バッファ
    materialResource_ = dxCommon->CreateBufferResource(sizeof(Material));
    materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
    materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
    materialData_->enableLighting = false;
    materialData_->uvTransform = MakeIdentity4x4();
    SetWhiteGradient({});
    materialData_->textureAlphaScale = {1, 1, 0, 0};
    materialData_->screenNoise = {};

    // 4. トランスフォーム用定数バッファ
    transformationMatrixResource_ = dxCommon->CreateBufferResource(sizeof(TransformationMatrix));
    transformationMatrixResource_->Map(0, nullptr, reinterpret_cast<void**>(&transformationMatrixData_));
    transformationMatrixData_->wvp = MakeIdentity4x4();
    transformationMatrixData_->world = MakeIdentity4x4();
}

void Sprite::SetWhiteGradient(const WhiteGradientSettings& settings) {
    assert(materialData_);
    materialData_->gradientStartColor = { settings.startColor.x, settings.startColor.y, settings.startColor.z, 0.0f };
    materialData_->gradientEndColor = { settings.endColor.x, settings.endColor.y, settings.endColor.z, 0.0f };
    materialData_->gradientPoints = { settings.startPoint.x, settings.startPoint.y, settings.endPoint.x, settings.endPoint.y };
    materialData_->whiteSelection = {
        std::clamp(settings.brightnessThreshold, 0.0f, 1.0f),
        std::clamp(settings.saturationThreshold, 0.0f, 1.0f),
        (std::max)(settings.brightnessSoftness, 0.0001f),
        (std::max)(settings.saturationSoftness, 0.0001f) };
    materialData_->gradientControl = { settings.enabled ? 1.0f : 0.0f,
        std::clamp(settings.strength, 0.0f, 1.0f), 0.0f, 0.0f };
}

void Sprite::SetTextureSampling(bool clamp, float verticalEdgeFade) {
    materialData_->gradientControl.z = std::clamp(verticalEdgeFade, 0.0f, 0.5f);
    materialData_->gradientControl.w = clamp ? 1.0f : 0.0f;
}

void Sprite::SetScreenNoise(bool enabled, float timeSeconds, float grainPixels) {
    materialData_->screenNoise = {enabled ? kScreenStaticMode : kNoiseOffMode, timeSeconds,
        std::clamp(grainPixels, 1.0f, 6.0f), .03f};
}

void Sprite::SetTextureNoise(bool enabled, float timeSeconds, float strength, float grainPixels) {
    materialData_->screenNoise = {enabled ? kTextureNoiseMode : kNoiseOffMode, timeSeconds,
        std::clamp(grainPixels, 1.0f, 6.0f), std::clamp(strength, 0.0f, 1.0f)};
}

void Sprite::SetTexture(const std::string& filePath) {
    TextureManager* texMan = TextureManager::GetInstance();
    texMan->LoadTexture(filePath);
    textureIndex_ = texMan->GetTextureIndexByFilePath(filePath);

    // テクスチャをセットした際に、切り出しサイズを画像本来のサイズにリセットする
    const DirectX::TexMetadata& metadata = texMan->GetMetaData(textureIndex_);
    textureSize_ = { static_cast<float>(metadata.width), static_cast<float>(metadata.height) };
    size_ = textureSize_; // 描画サイズも合わせるのが一般的です
}

void Sprite::Update() {
    // 座標・回転・サイズ → Transform に反映
    transform_.translate = { position_.x, position_.y, 0.0f };
    transform_.rotate = { 0.0f, 0.0f, rotation_ };
    transform_.scale = { size_.x, size_.y, 1.0f };

    Matrix4x4 world = MakeAffine(transform_.scale, transform_.rotate, transform_.translate);
    Matrix4x4 vp = Orthographic(
        0.0f,
        0.0f,
        canvasSize_.x > 0 ? canvasSize_.x : static_cast<float>(WinApp::kClientWidth),
        canvasSize_.y > 0 ? canvasSize_.y : static_cast<float>(WinApp::kClientHeight),
        0.0f,
        1.0f);
    Matrix4x4 wvp = Multipty(world, vp);

    if (transformationMatrixData_) {
        transformationMatrixData_->world = world;
        transformationMatrixData_->wvp = wvp;
    }

    if (vertexData_) {
        // 頂点のローカル座標設定 (Scaleでサイズ調整するため [0,1] の矩形を作る)
        vertexData_[0].position = { 0.0f, 1.0f, 0.0f, 1.0f }; // 左下
        vertexData_[1].position = { 0.0f, 0.0f, 0.0f, 1.0f }; // 左上
        vertexData_[2].position = { 1.0f, 1.0f, 0.0f, 1.0f }; // 右下
        vertexData_[3].position = { 1.0f, 0.0f, 0.0f, 1.0f }; // 右上

        // --- 追加: ピクセル単位からUV座標への変換処理 ---
        const DirectX::TexMetadata& metadata = TextureManager::GetInstance()->GetMetaData(textureIndex_);
        float texWidth = static_cast<float>(metadata.width);
        float texHeight = static_cast<float>(metadata.height);

        // UV の計算
        float uvLeft = textureLeftTop_.x / texWidth;
        float uvTop = textureLeftTop_.y / texHeight;
        float uvRight = (textureLeftTop_.x + textureSize_.x) / texWidth;
        float uvBottom = (textureLeftTop_.y + textureSize_.y) / texHeight;

        // UVの設定 (0:左下, 1:左上, 2:右下, 3:右上)
        vertexData_[0].texcoord = { uvLeft,  uvBottom };
        vertexData_[1].texcoord = { uvLeft,  uvTop };
        vertexData_[2].texcoord = { uvRight, uvBottom };
        vertexData_[3].texcoord = { uvRight, uvTop };
    }
}

void Sprite::Draw() {
    assert(spriteCommon_);
    DirectXCommon* dxCommon = spriteCommon_->GetDxCommon();
    assert(dxCommon);

    ID3D12GraphicsCommandList* commandList = dxCommon->GetCommandList();

    // 頂点/インデックスバッファ
    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    commandList->IASetIndexBuffer(&indexBufferView_);

    // RootParam 0: Pixel Material, RootParam 1: Vertex TransformationMatrix
    if (materialResource_) {
        commandList->SetGraphicsRootConstantBufferView(
            0, materialResource_->GetGPUVirtualAddress());
    }
    if (transformationMatrixResource_) {
        commandList->SetGraphicsRootConstantBufferView(
            1, transformationMatrixResource_->GetGPUVirtualAddress());
    }

    // テクスチャ SRV セット（RootParam 2）
    D3D12_GPU_DESCRIPTOR_HANDLE srvHandle =
        TextureManager::GetInstance()->GetSrvHandleGPU(textureIndex_);
    commandList->SetGraphicsRootDescriptorTable(2, srvHandle);

    // 描画
    commandList->DrawIndexedInstanced(6, 1, 0, 0, 0);
}

void Sprite::SetTextureAlphaScale(float panel, float detail) {
    materialData_->textureAlphaScale = {std::clamp(panel, 0.0f, 3.0f), std::clamp(detail, 0.0f, 1.0f), 0, 1};
}
void Sprite::SetTextureDarkPanel(bool enabled) {
    materialData_->textureAlphaScale.w = enabled ? 2.0f : 0.0f;
}
void Sprite::SetTextureAlertTint(bool enabled) {
    materialData_->textureAlphaScale.z = enabled ? 1.0f : 0.0f;
}

} // namespace ReepEngine
