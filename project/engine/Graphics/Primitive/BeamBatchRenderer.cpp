#include "BeamBatchRenderer.h"

#include "Engine/Core/DirectXCommon.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Utility/Logger.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <cmath>
#include <numbers>
#include <d3dcompiler.h>

namespace ReepEngine {

struct BeamBatchRenderer::PipelineBundle {
    ID3D12Device* device=nullptr;
    bool preserveAlpha=false,projectiles=false;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> additive,alpha,solid,energyShell;
};

namespace {
    constexpr size_t kInitialVertexCapacity = 32;

    size_t AlignConstantBufferSize(size_t size) {
        constexpr size_t kAlignmentMask = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT - 1;
        return (size + kAlignmentMask) & ~kAlignmentMask;
    }
}

void BeamBatchRenderer::AppendRingVertices(std::vector<Vertex>& vertices, const Vector3& center,
    const Vector3& normal, const Vector3& preferredUp, float radius, float thickness, int segments) {
    constexpr float kMinVectorLength = 0.00001f;
    const auto add = [](const Vector3& a, const Vector3& b) -> Vector3 { return {a.x + b.x, a.y + b.y, a.z + b.z}; };
    const auto scale = [](const Vector3& v, float factor) -> Vector3 { return {v.x * factor, v.y * factor, v.z * factor}; };
    const auto length = [](const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); };
    const auto normalize = [&](const Vector3& v, const Vector3& fallback) -> Vector3 {
        const float magnitude = length(v);
        if (magnitude <= kMinVectorLength || !std::isfinite(magnitude)) return fallback;
        return {v.x / magnitude, v.y / magnitude, v.z / magnitude};
    };

    const Vector3 safeNormal = normalize(normal, { 0.0f, 0.0f, 1.0f });
    Vector3 right = normalize(matrixMath::Cross(preferredUp, safeNormal), { 1.0f, 0.0f, 0.0f });
    Vector3 up = normalize(matrixMath::Cross(safeNormal, right), { 0.0f, 1.0f, 0.0f });
    if (length(right) <= kMinVectorLength || length(up) <= kMinVectorLength) {
        right = normalize(matrixMath::Cross({ 0.0f, 1.0f, 0.0f }, safeNormal), { 1.0f, 0.0f, 0.0f });
        up = normalize(matrixMath::Cross(safeNormal, right), { 0.0f, 1.0f, 0.0f });
    }

    const float halfThickness = (std::max)(thickness * 0.5f, 0.001f);
    const float innerRadius = (std::max)(radius - halfThickness, 0.001f);
    const float outerRadius = (std::max)(radius + halfThickness, innerRadius + 0.001f);
    for (int segment = 0; segment < segments; ++segment) {
        const float u0 = static_cast<float>(segment) / static_cast<float>(segments);
        const float u1 = static_cast<float>(segment + 1) / static_cast<float>(segments);
        const float angle0 = u0 * std::numbers::pi_v<float> * 2.0f;
        const float angle1 = u1 * std::numbers::pi_v<float> * 2.0f;
        const Vector3 dir0 = add(scale(right, std::cos(angle0)), scale(up, std::sin(angle0)));
        const Vector3 dir1 = add(scale(right, std::cos(angle1)), scale(up, std::sin(angle1)));
        const Vector3 inner0 = add(center, scale(dir0, innerRadius));
        const Vector3 outer0 = add(center, scale(dir0, outerRadius));
        const Vector3 inner1 = add(center, scale(dir1, innerRadius));
        const Vector3 outer1 = add(center, scale(dir1, outerRadius));
        vertices.push_back({ inner0, { u0, 0.0f } });
        vertices.push_back({ outer0, { u0, 1.0f } });
        vertices.push_back({ outer1, { u1, 1.0f } });
        vertices.push_back({ inner0, { u0, 0.0f } });
        vertices.push_back({ outer1, { u1, 1.0f } });
        vertices.push_back({ inner1, { u1, 0.0f } });
    }
}

bool BeamBatchRenderer::Initialize(DirectXCommon* dxCommon, bool preserveDestinationAlpha, bool normalProjectileBlend, size_t initialVertexCapacity) {
    initialized_ = false;
    dxCommon_ = dxCommon;
    constantData_ = nullptr;
    vertexData_ = nullptr;
    if (!dxCommon_) {
        return false;
    }

    constantResource_ = dxCommon_->CreateBufferResource(AlignConstantBufferSize(sizeof(Constants)));
    if (!constantResource_) {
        return false;
    }
    if (FAILED(constantResource_->Map(0, nullptr, reinterpret_cast<void**>(&constantData_))) || !constantData_) {
        return false;
    }

    static std::vector<std::weak_ptr<PipelineBundle>> sCache;
    pipelines_.reset();
    for(auto it=sCache.begin();it!=sCache.end();) {
        auto shared=it->lock();
        if(!shared){it=sCache.erase(it);continue;}
        if(shared->device==dxCommon_->GetDevice()&&shared->preserveAlpha==preserveDestinationAlpha&&shared->projectiles==normalProjectileBlend)pipelines_=shared;
        ++it;
    }
    if(pipelines_){rootSignature_=pipelines_->root;pipelineState_=pipelines_->additive;normalProjectilePipeline_=pipelines_->alpha;solidProjectilePipeline_=pipelines_->solid;energyShellPipeline_=pipelines_->energyShell;}
    else {
        if(!CreateRootSignature()||!CreatePipelineState(preserveDestinationAlpha,normalProjectileBlend))return false;
        pipelines_=std::make_shared<PipelineBundle>();pipelines_->device=dxCommon_->GetDevice();pipelines_->preserveAlpha=preserveDestinationAlpha;pipelines_->projectiles=normalProjectileBlend;
        pipelines_->root=rootSignature_;pipelines_->additive=pipelineState_;pipelines_->alpha=normalProjectilePipeline_;pipelines_->solid=solidProjectilePipeline_;pipelines_->energyShell=energyShellPipeline_;sCache.push_back(pipelines_);
    }
    initialized_ = EnsureVertexCapacity(initialVertexCapacity?initialVertexCapacity:normalProjectileBlend?4096*72:kInitialVertexCapacity);
    return initialized_;
}

void BeamBatchRenderer::Draw(
    const std::vector<Vertex>& vertices,
    const Camera* camera,
    float brightness,
    float alphaScale,
    float flickerStrength,
    float edgeSoftness,
    float tipFadePower,
    float time,
    uint32_t mode,
    float nozzleClipDepth, const Vector4* projectileColorCore) {
    if (!initialized_ || !dxCommon_ || !camera || vertices.empty() || !constantData_ || !rootSignature_ || !pipelineState_) {
        return;
    }
    if (!EnsureVertexCapacity(vertices.size())) {
        return;
    }

    std::memcpy(vertexData_, vertices.data(), sizeof(Vertex) * vertices.size());
    vertexBufferView_.SizeInBytes = static_cast<UINT>(sizeof(Vertex) * vertices.size());

    constantData_->viewProjection = camera->GetViewProjectionMatrix();
    constantData_->params = {
        std::clamp(brightness, 0.0f, 8.0f),
        std::clamp(flickerStrength, 0.0f, 1.0f),
        time,
        static_cast<float>(mode),
    };
    constantData_->qualityParams = {
        std::clamp(alphaScale, 0.0f, 1.0f),
        (mode==10u||mode==11u||mode==16u||mode==17u)?std::clamp(edgeSoftness,.05f,.45f):std::clamp(edgeSoftness, 0.5f, 8.0f),
        std::clamp(tipFadePower, 0.2f, 4.0f),
        nozzleClipDepth,
    };

    constantData_->projectileColorCore=projectileColorCore?*projectileColorCore:Vector4{};
    const auto eye=camera->GetViewTranslate();constantData_->projectileCamera={eye.x,eye.y,eye.z,1};
    ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
    if (!commandList) {
        return;
    }
    commandList->SetGraphicsRootSignature(rootSignature_.Get());
    if ((mode==16u||mode==17u)&&energyShellPipeline_) commandList->SetPipelineState(energyShellPipeline_.Get());
    else if ((mode == 8u || mode == 9u || mode==10u || mode==11u) && solidProjectilePipeline_) commandList->SetPipelineState(solidProjectilePipeline_.Get());
    else {
        const bool useAlphaBlend = mode == 6u || mode == 7u || mode == 14u || mode == 15u ||
            mode == kWarningRectangleMode || mode == kCarrierSweepBeamMode || mode == kCarrierHeavyBeamMode;
        commandList->SetPipelineState(useAlphaBlend && normalProjectilePipeline_
            ? normalProjectilePipeline_.Get() : pipelineState_.Get());
    }
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    commandList->SetGraphicsRootConstantBufferView(0, constantResource_->GetGPUVirtualAddress());
    commandList->DrawInstanced(static_cast<UINT>(vertices.size()), 1, 0, 0);
}

bool BeamBatchRenderer::TryProjectWarningEdge(const Matrix4x4& viewProjection, const Vector3& world,
    float& ndcY, float& ndcDepth) {
    const auto clip = [&](int column) {
        return world.x * viewProjection.m[0][column] + world.y * viewProjection.m[1][column] +
            world.z * viewProjection.m[2][column] + viewProjection.m[3][column];
    };
    const float w = clip(3);
    if (!std::isfinite(w) || w <= .00001f) return false;
    ndcY = clip(1) / w;
    ndcDepth = clip(2) / w;
    return std::isfinite(ndcY) && ndcDepth >= 0.0f && ndcDepth <= 1.0f;
}

void BeamBatchRenderer::DrawSweepWarningBand(const Camera& camera, const Vector2& topYAndDepth,
    const Vector2& bottomYAndDepth, float elapsed, float duration) {
    DrawWarningRectangle(camera, {-1.0f, 1.0f}, topYAndDepth, bottomYAndDepth, false, elapsed, duration);
}

void BeamBatchRenderer::DrawHalfScreenWarning(const Camera& camera, bool rightHalf, float elapsed, float duration) {
    // 薙ぎ払いと同じ赤を使い、縦の境界で回避側を示す。
    const Vector2 horizontalRange = rightHalf ? Vector2{0.0f, 1.0f} : Vector2{-1.0f, 0.0f};
    DrawWarningRectangle(camera, horizontalRange, {1.0f, 0.0f}, {-1.0f, 0.0f}, true, elapsed, duration);
}

void BeamBatchRenderer::DrawWarningRectangle(const Camera& camera, const Vector2& horizontalRange,
    const Vector2& topYAndDepth, const Vector2& bottomYAndDepth, bool verticalEdges, float elapsed, float duration) {
    if (duration <= 0.0f || topYAndDepth.x <= bottomYAndDepth.x) return;
    const Vector3 a{horizontalRange.x, topYAndDepth.x, topYAndDepth.y};
    const Vector3 b{horizontalRange.x, bottomYAndDepth.x, bottomYAndDepth.y};
    const Vector3 c{horizontalRange.y, topYAndDepth.x, topYAndDepth.y};
    const Vector3 d{horizontalRange.y, bottomYAndDepth.x, bottomYAndDepth.y};
    const auto uv = [verticalEdges](float u, float v) { return verticalEdges ? Vector2{v, u} : Vector2{u, v}; };
    const std::vector<Vertex> band{
        {a, uv(0, 0)}, {b, uv(0, 1)}, {c, uv(1, 0)},
        {b, uv(0, 1)}, {d, uv(1, 1)}, {c, uv(1, 0)},
    };
    const float t = std::clamp(elapsed / duration, 0.0f, 1.0f);
    const float pulse = 0.5f - 0.5f * std::cos(t * 4.0f * std::numbers::pi_v<float>);
    const Vector4 warningRed{1.0f, 0.045f, 0.055f, 1.0f};
    Draw(band, &camera, 1.0f, .18f + pulse * .035f, 0.0f, 1.0f, 1.0f, elapsed,
        kWarningRectangleMode, 0.0f, &warningRed);
}

bool BeamBatchRenderer::CreateRootSignature() {
    D3D12_ROOT_PARAMETER rootParameter{};
    rootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rootParameter.Descriptor.ShaderRegister = 0;

    D3D12_ROOT_SIGNATURE_DESC desc{};
    desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    desc.pParameters = &rootParameter;
    desc.NumParameters = 1;

    Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
    if (FAILED(hr)) {
        if (errorBlob) {
            logger::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
        }
        assert(false);
        return false;
    }

    hr = dxCommon_->GetDevice()->CreateRootSignature(
        0,
        signatureBlob->GetBufferPointer(),
        signatureBlob->GetBufferSize(),
        IID_PPV_ARGS(&rootSignature_));
    assert(SUCCEEDED(hr));
    return SUCCEEDED(hr);
}

bool BeamBatchRenderer::CreatePipelineState(bool preserveDestinationAlpha, bool normalProjectileBlend) {
    Microsoft::WRL::ComPtr<IDxcBlob> vertexShaderBlob = dxCommon_->CompileShader(L"resources/shaders/PlayerJetExhaustBeam.VS.hlsl", L"vs_6_0");
    Microsoft::WRL::ComPtr<IDxcBlob> pixelShaderBlob = dxCommon_->CompileShader(L"resources/shaders/PlayerJetExhaustBeam.PS.hlsl", L"ps_6_0");
    assert(vertexShaderBlob);
    assert(pixelShaderBlob);

    D3D12_INPUT_ELEMENT_DESC inputElements[4]{};
    inputElements[0].SemanticName = "POSITION";
    inputElements[0].Format = DXGI_FORMAT_R32G32B32_FLOAT;
    inputElements[0].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
    inputElements[1].SemanticName = "TEXCOORD";
    inputElements[1].Format = DXGI_FORMAT_R32G32_FLOAT;
    inputElements[1].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;

    inputElements[2].SemanticName = "NORMAL";
    inputElements[2].Format = DXGI_FORMAT_R32G32B32_FLOAT;
    inputElements[2].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
    inputElements[3].SemanticName = "TEXCOORD";inputElements[3].SemanticIndex=1;
    inputElements[3].Format = DXGI_FORMAT_R32_FLOAT;
    inputElements[3].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = rootSignature_.Get();
    desc.InputLayout = { inputElements, _countof(inputElements) };
    desc.VS = { vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize() };
    desc.PS = { pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize() };
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.BlendState.RenderTarget[0].BlendEnable = TRUE;
    desc.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
    desc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
    desc.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    // Beam adds light without making the scene transparent in the ImGui Game View.
    desc.BlendState.RenderTarget[0].SrcBlendAlpha = preserveDestinationAlpha ? D3D12_BLEND_ZERO : D3D12_BLEND_ONE;
    desc.BlendState.RenderTarget[0].DestBlendAlpha = preserveDestinationAlpha ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO;
    desc.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.BlendState.RenderTarget[1].RenderTargetWriteMask = 0;
    desc.DepthStencilState.DepthEnable = TRUE;
    desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.SampleDesc.Count = 1;
    desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

    HRESULT hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipelineState_));
    assert(SUCCEEDED(hr));
    if (FAILED(hr)) return false;
    normalProjectilePipeline_.Reset();
    if (normalProjectileBlend) {
        // Blend projectile cores and warning rectangles over the scene while
        // keeping the original depth test and destination alpha.
        desc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&normalProjectilePipeline_));
        assert(SUCCEEDED(hr));
        if(FAILED(hr))return false;
        auto solidShader=dxCommon_->CompileShader(L"resources/shaders/ProjectileLaser.PS.hlsl",L"ps_6_0");
        if(!solidShader)return false;
        desc.PS={solidShader->GetBufferPointer(),solidShader->GetBufferSize()};
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_BACK;
        desc.RasterizerState.DepthClipEnable=TRUE;
        desc.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        hr=dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&solidProjectilePipeline_));
        assert(SUCCEEDED(hr));
        // Transparent energy shell tests opaque scene depth; the real 3D core
        // is drawn afterwards and retains depth writes. Legacy PSOs are unchanged.
        desc.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        hr=dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&energyShellPipeline_));
        assert(SUCCEEDED(hr));
    }
    return SUCCEEDED(hr);
}

bool BeamBatchRenderer::EnsureVertexCapacity(size_t vertexCount) {
    if (vertexCount == 0) {
        return true;
    }
    if (vertexCapacity_ >= vertexCount && vertexResource_) {
        return true;
    }

    vertexCapacity_ = (std::max)(vertexCount, kInitialVertexCapacity);
    if (!dxCommon_) {
        return false;
    }
    vertexResource_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * vertexCapacity_);
    if (!vertexResource_) {
        vertexData_ = nullptr;
        return false;
    }
    if (FAILED(vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_))) || !vertexData_) {
        return false;
    }
    vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
    vertexBufferView_.SizeInBytes = static_cast<UINT>(sizeof(Vertex) * vertexCapacity_);
    vertexBufferView_.StrideInBytes = sizeof(Vertex);
    return vertexData_ != nullptr;
}

} // namespace ReepEngine
