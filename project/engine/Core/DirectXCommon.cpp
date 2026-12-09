#include "DirectXCommon.h"
#include "FrameTimer.h"
#include "GpuTimestampProfiler.h"

#include <cassert>
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>
#include <filesystem>
#include <sstream>

#include "Engine/Utility/Logger.h"
#include "SrvManager.h"
#include "Engine/Utility/StringUtility.h"

// DirectXTex / d3dx12
#include "externals/DirectXTex/DirectXTex.h"
#include "externals/DirectXTex/d3dx12.h"

// ライブラリリンク
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxcompiler.lib")

using namespace Microsoft::WRL;

namespace {
constexpr size_t PostEffectParameterStride() {
    constexpr size_t kAlignmentMask = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT - 1;
    return (sizeof(DirectXCommon::PostEffectParameters) + kAlignmentMask) & ~kAlignmentMask;
}
}

DirectXCommon::DirectXCommon() : gpuProfiler_(std::make_unique<GpuTimestampProfiler>()) {}

// ======================================
// 深度ステンシル用テクスチャ生成ヘルパ
// ======================================
static std::string FormatHResult(HRESULT hr)
{
    std::ostringstream stream;
    stream << "0x" << std::hex << std::uppercase << static_cast<uint32_t>(hr);
    return stream.str();
}

static std::string GetCurrentWorkingDirectoryForLog()
{
    std::error_code error;
    const std::filesystem::path currentPath = std::filesystem::current_path(error);
    if (error) {
        return std::string("<failed: ") + error.message() + ">";
    }
    return StringUtility::ConvertString(currentPath.wstring());
}

static void LogShaderLoadFailure(const std::wstring& filePath, HRESULT hr)
{
    Logger::Log("[Shader Load Failed]\n");
    Logger::Log("path: " + StringUtility::ConvertString(filePath) + "\n");
    Logger::Log("HRESULT: " + FormatHResult(hr) + "\n");
    Logger::Log("current working directory: " + GetCurrentWorkingDirectoryForLog() + "\n");
}
static ID3D12Resource* CreateDepthStencilTextureResource(
    ID3D12Device* device,
    int32_t width,
    int32_t height)
{
    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Width = width;
    resourceDesc.Height = height;
    resourceDesc.MipLevels = 1;
    resourceDesc.DepthOrArraySize = 1;
    resourceDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_HEAP_PROPERTIES heapProperties{};
    heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_CLEAR_VALUE depthClearValue{};
    depthClearValue.DepthStencil.Depth = 1.0f;
    depthClearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;

    ID3D12Resource* resource = nullptr;
    HRESULT hr = device->CreateCommittedResource(
        &heapProperties, D3D12_HEAP_FLAG_NONE, &resourceDesc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClearValue,
        IID_PPV_ARGS(&resource));
    assert(SUCCEEDED(hr));
    return resource;
}

static ID3D12Resource* CreateRenderTextureResource(
    ID3D12Device* device,
    int32_t width,
    int32_t height,
    DXGI_FORMAT format,
    const float clearColor[4])
{
    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    resourceDesc.Width = width;
    resourceDesc.Height = height;
    resourceDesc.DepthOrArraySize = 1;
    resourceDesc.MipLevels = 1;
    resourceDesc.Format = format;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    D3D12_HEAP_PROPERTIES heapProperties{};
    heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_CLEAR_VALUE clearValue{};
    clearValue.Format = format;
    clearValue.Color[0] = clearColor[0];
    clearValue.Color[1] = clearColor[1];
    clearValue.Color[2] = clearColor[2];
    clearValue.Color[3] = clearColor[3];

    ID3D12Resource* resource = nullptr;
    HRESULT hr = device->CreateCommittedResource(
        &heapProperties,
        D3D12_HEAP_FLAG_NONE,
        &resourceDesc,
        D3D12_RESOURCE_STATE_RENDER_TARGET,
        &clearValue,
        IID_PPV_ARGS(&resource));
    assert(SUCCEEDED(hr));
    return resource;
}

void DirectXCommon::PrepareSwapChainForImGui()
{
    UINT backBufferIndex = swapChain->GetCurrentBackBufferIndex();

    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = swapChainResources[backBufferIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList->ResourceBarrier(1, &barrier);

    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHandles[backBufferIndex];
    commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);
    const float clearColor[4] = { 0.1f, 0.25f, 0.5f, 1.0f };
    commandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
    commandList->RSSetViewports(1, &viewport);
    commandList->RSSetScissorRects(1, &scissorRect);
}

void DirectXCommon::CopyRenderTextureToSwapChain()
{
    assert(renderTextureResource_);
    assert(normalTextureResource_);
    assert(finalOutputTextureResource_);
    assert(depthBuffer);
    assert(dissolveNoiseTextureSRVHandleGPU_.ptr != 0);
    assert(copyRootSignature_);
    assert(copyPipelineState_);
    assert(postEffectResource_);
    assert(postEffectData_);

    const auto postToken = gpuProfiler_->Begin(commandList.Get(), GpuTimestampProfiler::Stage::Post, {});
    D3D12_RESOURCE_BARRIER barrier{};
    constexpr size_t parameterStride = PostEffectParameterStride();
    const bool departureBlur = departureRadialBlur_.strength > 0.0001f;
    *postEffectData_ = postEffectParameters_;
    if (departureBlur) {
        postEffectData_->radialBlurEnabled = 1;
        postEffectData_->radialBlurStrength = departureRadialBlur_.strength;
        postEffectData_->radialBlurCenter = departureRadialBlur_.center;
        postEffectData_->radialBlurSampleCount = 10;
        postEffectData_->radialBlurCenterClearRadius = departureRadialBlur_.clearRadius;
        postEffectData_->radialBlurOuterEffectRadius = departureRadialBlur_.clearRadius + 0.25f;
        postEffectData_->radialBlurAspectScale = departureRadialBlur_.aspect;
    }

    auto TransitionResource = [&](ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = resource;
        barrier.Transition.StateBefore = before;
        barrier.Transition.StateAfter = after;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commandList->ResourceBarrier(1, &barrier);
        };

    auto DrawFullscreenPass = [&](ID3D12PipelineState* pipelineState,
        D3D12_GPU_DESCRIPTOR_HANDLE sourceSRV,
        D3D12_CPU_DESCRIPTOR_HANDLE targetRTV,
        const D3D12_VIEWPORT& targetViewport,
        const D3D12_RECT& targetScissor, size_t parameterOffset = 0) {
        ID3D12DescriptorHeap* descriptorHeaps[] = { srvDescriptorHeap.Get() };
        commandList->SetDescriptorHeaps(1, descriptorHeaps);
        commandList->OMSetRenderTargets(1, &targetRTV, FALSE, nullptr);
        commandList->RSSetViewports(1, &targetViewport);
        commandList->RSSetScissorRects(1, &targetScissor);
        commandList->SetGraphicsRootSignature(copyRootSignature_.Get());
        commandList->SetPipelineState(pipelineState);
        commandList->SetGraphicsRootDescriptorTable(0, sourceSRV);
        commandList->SetGraphicsRootDescriptorTable(1, depthTextureSRVHandleGPU_);
        commandList->SetGraphicsRootDescriptorTable(2, normalTextureSRVHandleGPU_);
        commandList->SetGraphicsRootDescriptorTable(3, dissolveNoiseTextureSRVHandleGPU_);
        commandList->SetGraphicsRootConstantBufferView(4, postEffectResource_->GetGPUVirtualAddress() + parameterOffset);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->DrawInstanced(3, 1, 0, 0);
        };

    UINT backBufferIndex = swapChain->GetCurrentBackBufferIndex();
    D3D12_CPU_DESCRIPTOR_HANDLE backBufferRTV = rtvHandles[backBufferIndex];
    const std::array<float, 4>& sceneClearColor = renderScaleClearColorTestEnabled_
        ? renderScaleClearColorTest_
        : renderTextureClearColor_;
    commandList->ClearRenderTargetView(finalOutputTextureRTVHandle_, sceneClearColor.data(), 0, nullptr);

    if (postEffectParameters_.gaussianEnabled != 0) {
        assert(gaussianIntermediateResource_);
        assert(gaussianBlurXPipelineState_);
        assert(gaussianBlurYPipelineState_);

        TransitionResource(renderTextureResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        TransitionResource(normalTextureResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        TransitionResource(depthBuffer.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        DrawFullscreenPass(gaussianBlurXPipelineState_.Get(), renderTextureSRVHandleGPU_, gaussianIntermediateRTVHandle_, offscreenViewport_, offscreenScissorRect_);
        TransitionResource(renderTextureResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);

        TransitionResource(gaussianIntermediateResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        DrawFullscreenPass(gaussianBlurYPipelineState_.Get(), gaussianIntermediateSRVHandleGPU_, finalOutputTextureRTVHandle_, offscreenViewport_, offscreenScissorRect_);
        TransitionResource(gaussianIntermediateResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    } else {
        TransitionResource(renderTextureResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        TransitionResource(normalTextureResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        TransitionResource(depthBuffer.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        DrawFullscreenPass(copyPipelineState_.Get(), renderTextureSRVHandleGPU_, finalOutputTextureRTVHandle_, offscreenViewport_, offscreenScissorRect_);
        TransitionResource(renderTextureResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    }

    // Keep the post-effected image available to both the swapchain present path and the ImGui Game View.
    TransitionResource(finalOutputTextureResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    // The departure blur is sampled once, in the scene pass. Keep its clean copy
    // in a separate CBV so recording it cannot overwrite the scene parameters.
    DrawFullscreenPass(copyPipelineState_.Get(), finalOutputTextureSRVHandleGPU_, backBufferRTV,
        viewport, scissorRect, departureBlur ? parameterStride : 0);
    TransitionResource(normalTextureResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    TransitionResource(depthBuffer.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    gpuProfiler_->End(commandList.Get(), postToken);
}

// --------------------
// 初期化
// --------------------
void DirectXCommon::PrepareRenderTextureForImGui()
{
    // Final output is already PIXEL_SHADER_RESOURCE after CopyRenderTextureToSwapChain().
}

void DirectXCommon::RestoreRenderTextureAfterImGui()
{
    assert(finalOutputTextureResource_);

    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = finalOutputTextureResource_.Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList->ResourceBarrier(1, &barrier);
}

void DirectXCommon::Initialize(WinApp* winApp)
{
    assert(winApp);
    this->winApp = winApp;

    // FPS固定初期化
    InitializeFixFPS();

    CreateDevice();               // デバイス生成
    InitializeCommand();          // コマンド関連
    CreateSwapChain();            // スワップチェーン
    CreateDepthBuffer();          // 深度バッファ
    CreateDescriptorHeaps();      // デスクリプタヒープ
    InitializeRenderTargetView(); // RTV
    InitializeDepthStencilView(); // DSV
    CreateFence();                // フェンス
    // Renderer reinitialization follows its existing queue-finished lifetime contract.
    // Query slots must never migrate to another device/queue/fence.
    gpuProfiler_ = std::make_unique<GpuTimestampProfiler>();
    gpuProfiler_->Initialize(device.Get(), commandQueue.Get(), fence.Get());
    InitializeViewport();         // ビューポート
    InitializeScissorRect();      // シザー矩形
    CreateDXCCompiler();          // DXC コンパイラ

    // ★ ここでの dxcUtils_ / dxcCompiler_ / dxcIncludeHandler_ の
    //    二重初期化は削除。
    //    DXC は CreateDXCCompiler() で一元管理します。
}

// --------------------
// 終了処理
// --------------------
void DirectXCommon::Finalize()
{
    FinalizeFixFPS();
    // GPU がコマンドを全部処理するまで待つ
    if (commandQueue && fence) {
        ++fenceValue;
        HRESULT hr = commandQueue->Signal(fence.Get(), fenceValue);
        if (SUCCEEDED(hr) && fence->GetCompletedValue() < fenceValue) {
            hr = fence->SetEventOnCompletion(fenceValue, fenceEvent);
            if (SUCCEEDED(hr)) {
                WaitForSingleObject(fenceEvent, INFINITE);
            }
        }
    }

    // Shutdown will not submit the open recording. Drop it before releasing its owners.
    commandList.Reset();
    CollectCompletedGpuOwners();

    if (fenceEvent) {
        CloseHandle(fenceEvent);
        fenceEvent = nullptr;
    }

    // ComPtr が自動で Release してくれるので何もしなくてOK
}

// --------------------
// 描画前処理
// --------------------
void DirectXCommon::PreDraw()
{
    // The ordinary game starts timestamps before Update's GPU dispatches.
    // Draw-only presentation/tests can begin here without starting a second span.
    if (!gpuProfiler_->HasBegunFrame()) gpuProfiler_->BeginFrame(commandList.Get(), renderTextureWidth_, renderTextureHeight_);
    gpuProfiler_->SetFrameOutputSize(renderTextureWidth_, renderTextureHeight_);
    assert(renderTextureResource_);
    assert(normalTextureResource_);
    D3D12_CPU_DESCRIPTOR_HANDLE sceneRTVHandle = renderTextureRTVHandle_;
    D3D12_CPU_DESCRIPTOR_HANDLE normalRTVHandle = normalTextureRTVHandle_;

    // PRESENT → RENDER_TARGET
    /*
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = swapChainResources[0].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    */

    // RTV / DSV 設定
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles[] = { sceneRTVHandle, normalRTVHandle };
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle =
        dsvDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
    commandList->OMSetRenderTargets(_countof(rtvHandles), rtvHandles, FALSE, &dsvHandle);

    // 画面クリア
    const std::array<float, 4>& sceneClearColor = renderScaleClearColorTestEnabled_
        ? renderScaleClearColorTest_
        : renderTextureClearColor_;
    commandList->ClearRenderTargetView(sceneRTVHandle, sceneClearColor.data(), 0, nullptr);
    commandList->ClearRenderTargetView(normalRTVHandle, normalTextureClearColor_.data(), 0, nullptr);

    // 深度クリア
    commandList->ClearDepthStencilView(
        dsvHandle, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

    // SRV ヒープをセット
    ID3D12DescriptorHeap* descriptorHeaps[] = { srvDescriptorHeap.Get() };
    commandList->SetDescriptorHeaps(1, descriptorHeaps);

    // ビューポート / シザー設定
    commandList->RSSetViewports(1, &offscreenViewport_);
    commandList->RSSetScissorRects(1, &offscreenScissorRect_);
}

// --------------------
// 描画後処理
// --------------------
void DirectXCommon::PostDraw()
{
    HRESULT hr;
    {
        FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::SubmitMs);
        UINT backBufferIndex = swapChain->GetCurrentBackBufferIndex();

        // RENDER_TARGET → PRESENT
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = swapChainResources[backBufferIndex].Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commandList->ResourceBarrier(1, &barrier);

        gpuProfiler_->Resolve(commandList.Get());

        // コマンドリストを閉じて実行
        hr = commandList->Close();
        assert(SUCCEEDED(hr));
        ID3D12CommandList* commandLists[] = { commandList.Get() };
        commandQueue->ExecuteCommandLists(1, commandLists);
    }

    // 画面の入れ替え
    {
        FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::PresentMs);
        hr = swapChain->Present(presentInterval_, 0);
        assert(SUCCEEDED(hr));
    }

    // Fence 更新 & 待ち
    {
        FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::GpuWaitMs);
        ++fenceValue;
        hr = commandQueue->Signal(fence.Get(), fenceValue);
        assert(SUCCEEDED(hr));
        if (SUCCEEDED(hr)) gpuProfiler_->OnSubmitted(fenceValue);

        if (fence->GetCompletedValue() < fenceValue) {
            hr = fence->SetEventOnCompletion(fenceValue, fenceEvent);
            assert(SUCCEEDED(hr));
            WaitForSingleObject(fenceEvent, INFINITE);
        }
        CollectCompletedGpuOwners();
    }

    // VSync待ちの直後に 60fps 固定処理
    if (fixedFpsWaitEnabled_) {
        FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::FixedFpsMs);
        UpdateFixFPS();
    }

    // 次フレーム用リセット
    FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::CommandResetMs);
    hr = commandAllocator->Reset();
    assert(SUCCEEDED(hr));
    hr = commandList->Reset(commandAllocator.Get(), nullptr);
    assert(SUCCEEDED(hr));
}

void DirectXCommon::RetainUntilGraphicsFence(uint64_t lastUse, std::shared_ptr<void> owner)
{
    if (lastUse != 0 && fence && fence->GetCompletedValue() < lastUse) {
        pendingGpuOwners_.push_back({lastUse, std::move(owner)});
    }
}

void DirectXCommon::CollectCompletedGpuOwners()
{
    if (pendingGpuOwners_.empty() || !fence) return;
    const uint64_t completed = fence->GetCompletedValue();
    std::erase_if(pendingGpuOwners_, [completed](const PendingGpuOwner& entry) {
        return entry.lastUse <= completed;
    });
}

void DirectXCommon::TransitionDepthBuffer(D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
    assert(depthBuffer);

    if (before == after) {
        return;
    }

    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = depthBuffer.Get();
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList->ResourceBarrier(1, &barrier);
}

void DirectXCommon::CreateCopyRootSignature()
{
    HRESULT hr = S_OK;

    D3D12_DESCRIPTOR_RANGE descriptorRanges[4]{};
    descriptorRanges[0].BaseShaderRegister = 0;
    descriptorRanges[0].NumDescriptors = 1;
    descriptorRanges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    descriptorRanges[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    descriptorRanges[1].BaseShaderRegister = 1;
    descriptorRanges[1].NumDescriptors = 1;
    descriptorRanges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    descriptorRanges[1].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    descriptorRanges[2].BaseShaderRegister = 2;
    descriptorRanges[2].NumDescriptors = 1;
    descriptorRanges[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    descriptorRanges[2].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    descriptorRanges[3].BaseShaderRegister = 3;
    descriptorRanges[3].NumDescriptors = 1;
    descriptorRanges[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    descriptorRanges[3].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER rootParameters[5]{};
    rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rootParameters[0].DescriptorTable.pDescriptorRanges = &descriptorRanges[0];
    rootParameters[0].DescriptorTable.NumDescriptorRanges = 1;

    rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rootParameters[1].DescriptorTable.pDescriptorRanges = &descriptorRanges[1];
    rootParameters[1].DescriptorTable.NumDescriptorRanges = 1;

    rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rootParameters[2].DescriptorTable.pDescriptorRanges = &descriptorRanges[2];
    rootParameters[2].DescriptorTable.NumDescriptorRanges = 1;

    rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rootParameters[3].DescriptorTable.pDescriptorRanges = &descriptorRanges[3];
    rootParameters[3].DescriptorTable.NumDescriptorRanges = 1;

    rootParameters[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParameters[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rootParameters[4].Descriptor.ShaderRegister = 0;
    rootParameters[4].Descriptor.RegisterSpace = 0;

    D3D12_STATIC_SAMPLER_DESC staticSampler{};
    staticSampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    staticSampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    staticSampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    staticSampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    staticSampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    staticSampler.MaxLOD = D3D12_FLOAT32_MAX;
    staticSampler.ShaderRegister = 0;
    staticSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc{};
    rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    rootSignatureDesc.pParameters = rootParameters;
    rootSignatureDesc.NumParameters = _countof(rootParameters);
    rootSignatureDesc.pStaticSamplers = &staticSampler;
    rootSignatureDesc.NumStaticSamplers = 1;

    ComPtr<ID3DBlob> signatureBlob;
    ComPtr<ID3DBlob> errorBlob;
    hr = D3D12SerializeRootSignature(
        &rootSignatureDesc,
        D3D_ROOT_SIGNATURE_VERSION_1,
        &signatureBlob,
        &errorBlob);
    if (FAILED(hr)) {
        if (errorBlob) {
            Logger::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
        }
        assert(false);
    }

    hr = device->CreateRootSignature(
        0,
        signatureBlob->GetBufferPointer(),
        signatureBlob->GetBufferSize(),
        IID_PPV_ARGS(&copyRootSignature_));
    assert(SUCCEEDED(hr));
}

void DirectXCommon::CreateCopyPipelineState()
{
    if (copyPipelineState_) {
        return;
    }

    CreateCopyRootSignature();

    ComPtr<IDxcBlob> vs = CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
    if (!vs) {
        Logger::Log("[Shader Pipeline Failed]\nCopyImage vertex shader is unavailable. Copy pipeline creation was skipped.\n");
        return;
    }

    D3D12_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    D3D12_RASTERIZER_DESC rasterizerDesc{};
    rasterizerDesc.CullMode = D3D12_CULL_MODE_NONE;
    rasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;

    D3D12_DEPTH_STENCIL_DESC depthStencilDesc{};
    depthStencilDesc.DepthEnable = FALSE;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineStateDesc{};
    pipelineStateDesc.pRootSignature = copyRootSignature_.Get();
    pipelineStateDesc.InputLayout = { nullptr, 0 };
    pipelineStateDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    pipelineStateDesc.BlendState = blendDesc;
    pipelineStateDesc.RasterizerState = rasterizerDesc;
    pipelineStateDesc.DepthStencilState = depthStencilDesc;
    pipelineStateDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
    pipelineStateDesc.NumRenderTargets = 1;
    pipelineStateDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    pipelineStateDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pipelineStateDesc.SampleDesc.Count = 1;
    pipelineStateDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

    auto CreatePostEffectPipelineState = [&](const std::wstring& pixelShaderPath, Microsoft::WRL::ComPtr<ID3D12PipelineState>& pipelineState) {
        ComPtr<IDxcBlob> ps = CompileShader(pixelShaderPath, L"ps_6_0");
        if (!ps) {
            Logger::Log("[Shader Pipeline Failed]\nPixel shader is unavailable: " + StringUtility::ConvertString(pixelShaderPath) + "\n");
            return;
        }
        pipelineStateDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        HRESULT hr = device->CreateGraphicsPipelineState(
            &pipelineStateDesc,
            IID_PPV_ARGS(&pipelineState));
        assert(SUCCEEDED(hr));
        };

    CreatePostEffectPipelineState(L"resources/shaders/CopyImage.PS.hlsl", copyPipelineState_);
    CreatePostEffectPipelineState(L"resources/shaders/GaussianBlurX.PS.hlsl", gaussianBlurXPipelineState_);
    CreatePostEffectPipelineState(L"resources/shaders/GaussianBlurY.PS.hlsl", gaussianBlurYPipelineState_);
}

bool DirectXCommon::CreateRenderTexture(SrvManager* srvManager)
{
    assert(device);
    assert(rtvDescriptorHeap);
    assert(srvManager);
    constexpr uint32_t kRenderTextureAndDepthSlots = 5;
    const uint32_t requiredSlots = kRenderTextureAndDepthSlots + (sceneStencilSRVGPU_.ptr == 0 ? 1u : 0u);
    if (!srvManager->CanAllocate(requiredSlots)) return false;
    srvManager_ = srvManager;

    CreateCopyPipelineState();
    renderTextureWidth_ = (std::max)(1u, static_cast<uint32_t>(std::lround(static_cast<float>(WinApp::kClientWidth) * offscreenRenderScale_)));
    renderTextureHeight_ = (std::max)(1u, static_cast<uint32_t>(std::lround(static_cast<float>(WinApp::kClientHeight) * offscreenRenderScale_)));
    CreateDepthBuffer();
    InitializeDepthStencilView();

    D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    auto CreateOffscreenTexture = [&](Microsoft::WRL::ComPtr<ID3D12Resource>& resource,
        D3D12_CPU_DESCRIPTOR_HANDLE& rtvHandle,
        D3D12_CPU_DESCRIPTOR_HANDLE& srvHandleCPU,
        D3D12_GPU_DESCRIPTOR_HANDLE& srvHandleGPU,
        uint32_t& srvIndex,
        uint32_t rtvIndex,
        DXGI_FORMAT format,
        const std::array<float, 4>& clearColor) {
            resource.Reset();
            resource.Attach(CreateRenderTextureResource(
                device.Get(),
                static_cast<int32_t>(renderTextureWidth_),
                static_cast<int32_t>(renderTextureHeight_),
                format,
                clearColor.data()));

            rtvHandle = rtvDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
            rtvHandle.ptr += static_cast<SIZE_T>(descriptorSizeRTV) * rtvIndex;
            rtvDesc.Format = format;
            device->CreateRenderTargetView(resource.Get(), &rtvDesc, rtvHandle);

            srvIndex = srvManager->Allocate();
            srvHandleCPU = srvManager->GetCPUDescriptorHandle(srvIndex);
            srvHandleGPU = srvManager->GetGPUDescriptorHandle(srvIndex);
            srvManager->CreateSRVforTexture2D(
                srvIndex,
                resource.Get(),
                format,
                1);
        };

    CreateOffscreenTexture(
        renderTextureResource_,
        renderTextureRTVHandle_,
        renderTextureSRVHandleCPU_,
        renderTextureSRVHandleGPU_,
        renderTextureSRVIndex_,
        kSceneColorRtvSlot,
        DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
        renderTextureClearColor_);

    CreateOffscreenTexture(
        normalTextureResource_,
        normalTextureRTVHandle_,
        normalTextureSRVHandleCPU_,
        normalTextureSRVHandleGPU_,
        normalTextureSRVIndex_,
        kSceneNormalRtvSlot,
        DXGI_FORMAT_R8G8B8A8_UNORM,
        normalTextureClearColor_);

    CreateOffscreenTexture(
        gaussianIntermediateResource_,
        gaussianIntermediateRTVHandle_,
        gaussianIntermediateSRVHandleCPU_,
        gaussianIntermediateSRVHandleGPU_,
        gaussianIntermediateSRVIndex_,
        kGaussianIntermediateRtvSlot,
        DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
        renderTextureClearColor_);

    CreateOffscreenTexture(
        finalOutputTextureResource_,
        finalOutputTextureRTVHandle_,
        finalOutputTextureSRVHandleCPU_,
        finalOutputTextureSRVHandleGPU_,
        finalOutputTextureSRVIndex_,
        kFinalOutputRtvSlot,
        DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
        renderTextureClearColor_);

    depthTextureSRVIndex_ = srvManager->Allocate();
    depthTextureSRVHandleCPU_ = srvManager->GetCPUDescriptorHandle(depthTextureSRVIndex_);
    depthTextureSRVHandleGPU_ = srvManager->GetGPUDescriptorHandle(depthTextureSRVIndex_);
    srvManager->CreateSRVforTexture2D(
        depthTextureSRVIndex_,
        depthBuffer.Get(),
        DXGI_FORMAT_R24_UNORM_X8_TYPELESS,
        1);

    if (sceneStencilSRVGPU_.ptr == 0) {
        const auto index = srvManager->Allocate();
        sceneStencilSRVCPU_ = srvManager->GetCPUDescriptorHandle(index);
        sceneStencilSRVGPU_ = srvManager->GetGPUDescriptorHandle(index);
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC stencilView{};
    stencilView.Format = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
    stencilView.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    stencilView.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    stencilView.Texture2D.MipLevels = 1;
    stencilView.Texture2D.PlaneSlice = 1;
    device->CreateShaderResourceView(depthBuffer.Get(), &stencilView, sceneStencilSRVCPU_);

    const size_t postEffectBufferSize = PostEffectParameterStride();
    postEffectResource_ = CreateBufferResource(postEffectBufferSize * 2);
    HRESULT hr = postEffectResource_->Map(0, nullptr, reinterpret_cast<void**>(&postEffectData_));
    assert(SUCCEEDED(hr));
    *postEffectData_ = postEffectParameters_;
    auto* passthrough = reinterpret_cast<PostEffectParameters*>(reinterpret_cast<std::byte*>(postEffectData_) + postEffectBufferSize);
    *passthrough = {};
    UpdateOffscreenViewportAndScissor();
    return true;
}

// FPS固定 初期化
void DirectXCommon::ApplyPostEffectSettings(const PostEffectParameters& settings) {
    auto edited = settings;
    edited.depthNear = postEffectParameters_.depthNear;
    edited.depthFar = postEffectParameters_.depthFar;
    edited.radialBlurAspectScale = postEffectParameters_.radialBlurAspectScale;
    edited.radialBlurCenterClearRadius = postEffectParameters_.radialBlurCenterClearRadius;
    edited.radialBlurOuterEffectRadius = postEffectParameters_.radialBlurOuterEffectRadius;
    postEffectParameters_ = edited;
}

DirectXCommon::RadialBlurSettings DirectXCommon::GetRadialBlurSettings() const {
    const auto& p = postEffectParameters_;
    return {p.radialBlurEnabled, p.radialBlurStrength, p.radialBlurCenter,
        p.radialBlurSampleCount, p.radialBlurCenterClearRadius, p.radialBlurOuterEffectRadius};
}

void DirectXCommon::SetRadialBlur(const RadialBlurSettings& blur) {
    auto& p = postEffectParameters_;
    p.radialBlurEnabled = blur.enabled;
    p.radialBlurStrength = blur.strength;
    p.radialBlurCenter = blur.center;
    p.radialBlurSampleCount = blur.sampleCount;
    p.radialBlurCenterClearRadius = blur.clearRadius;
    p.radialBlurOuterEffectRadius = blur.outerRadius;
}

void DirectXCommon::SetVignette(uint32_t enabled, float intensity) {
    postEffectParameters_.vignetteEnabled = enabled;
    postEffectParameters_.vignetteIntensity = intensity;
}

void DirectXCommon::SetGrayscale(uint32_t enabled, float intensity) {
    postEffectParameters_.grayscaleEnabled = enabled;
    postEffectParameters_.grayscaleIntensity = intensity;
}

void DirectXCommon::SetDissolveNoiseTextureIndex(uint32_t textureIndex)
{
    const auto cpu = GetSRVCPUDescriptorHandle(textureIndex);
    const auto gpu = GetSRVGPUDescriptorHandle(textureIndex);
    dissolveNoiseTextureSRVIndex_ = textureIndex;
    dissolveNoiseTextureSRVHandleCPU_ = cpu;
    dissolveNoiseTextureSRVHandleGPU_ = gpu;
}

void DirectXCommon::SetOffscreenRenderScale(float scale)
{
    if (!std::isfinite(scale)) {
        return;
    }
    scale = std::clamp(scale, 0.25f, 1.0f);
    if (std::fabs(offscreenRenderScale_ - scale) <= 0.001f) {
        return;
    }

    const float previousScale = offscreenRenderScale_;
    offscreenRenderScale_ = scale;
    if (srvManager_ && device && depthBuffer) {
        if (!CreateRenderTexture(srvManager_)) offscreenRenderScale_ = previousScale;
    } else {
        UpdateOffscreenViewportAndScissor();
    }
}

DirectXCommon::~DirectXCommon() {
    // Also covers owners that release DirectXCommon without calling Finalize.
    // Do not change the existing GPU/fence shutdown behavior here.
    FinalizeFixFPS();
}

void DirectXCommon::InitializeFixFPS() {
    FinalizeFixFPS();
    fixedFpsTimer_ = CreateWaitableTimerExW(nullptr, nullptr,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
    reference_ = std::chrono::steady_clock::now();
}

void DirectXCommon::FinalizeFixFPS() {
    if (fixedFpsTimer_) {
        CancelWaitableTimer(fixedFpsTimer_);
        CloseHandle(fixedFpsTimer_);
        fixedFpsTimer_ = nullptr;
    }
}

// Keep the existing 60 FPS period and end-of-wait reference update.
void DirectXCommon::UpdateFixFPS() {
    using Clock = std::chrono::steady_clock;
    using WaitableTimerTick = std::chrono::duration<long long, std::ratio<100, std::nano::den>>;
    constexpr std::chrono::microseconds kMinTime(16666);
    const auto deadline = reference_ + kMinTime;
    auto now = Clock::now();

    // Recheck the same monotonic deadline after waking. Bound retries so an
    // unexpectedly early signal cannot turn into a tight polling loop.
    for (int attempt = 0; fixedFpsTimer_ && now < deadline && attempt < 2; ++attempt) {
        const auto remaining = deadline - now;
        LARGE_INTEGER dueTime{};
        // Negative means relative time; ceil keeps sub-100ns values nonzero.
        dueTime.QuadPart = -std::chrono::ceil<WaitableTimerTick>(remaining).count();
        if (!SetWaitableTimer(fixedFpsTimer_, &dueTime, 0, nullptr, nullptr, FALSE)) {
            FinalizeFixFPS();
            break;
        }
        // No infinite wait on this timer. The existing GPU fence wait is unchanged.
        const DWORD timeoutMs = static_cast<DWORD>(
            std::chrono::ceil<std::chrono::milliseconds>(remaining).count()) + 1;
        const DWORD result = WaitForSingleObject(fixedFpsTimer_, timeoutMs);
        now = Clock::now();
        if (result != WAIT_OBJECT_0) {
            FinalizeFixFPS();
            break;
        }
    }

    // Creation/arming/wait failure (or repeated early wake): block for only the
    // remaining time. This fallback may be less precise, but does not busy-spin.
    if (Clock::now() < deadline) {
        std::this_thread::sleep_until(deadline);
    }
    reference_ = Clock::now();
}


// --------------------
// デバイス生成
// --------------------
void DirectXCommon::CreateDevice()
{
    HRESULT hr = S_OK;

    hr = CreateDXGIFactory(IID_PPV_ARGS(dxgiFactory.GetAddressOf()));
    assert(SUCCEEDED(hr));

    ComPtr<IDXGIAdapter4> useAdapter;
    for (UINT i = 0;
        dxgiFactory->EnumAdapterByGpuPreference(
            i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
            IID_PPV_ARGS(useAdapter.ReleaseAndGetAddressOf())) != DXGI_ERROR_NOT_FOUND;
        ++i)
    {
        DXGI_ADAPTER_DESC3 adapterDesc{};
        hr = useAdapter->GetDesc3(&adapterDesc);
        assert(SUCCEEDED(hr));

        if (!(adapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            break;
        }
        useAdapter.Reset();
    }
    assert(useAdapter);

    D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_12_2,
        D3D_FEATURE_LEVEL_12_1,
        D3D_FEATURE_LEVEL_12_0,
    };

    device.Reset();
    for (auto fl : featureLevels) {
        hr = D3D12CreateDevice(useAdapter.Get(), fl,
            IID_PPV_ARGS(device.GetAddressOf()));
        if (SUCCEEDED(hr)) break;
    }
    assert(device);

#ifdef _DEBUG
    Microsoft::WRL::ComPtr<ID3D12InfoQueue> infoQueue;
    if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&infoQueue)))) {
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE);
        infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_WARNING, TRUE);

        D3D12_MESSAGE_ID denyIds[] = {
            D3D12_MESSAGE_ID_RESOURCE_BARRIER_MISMATCHING_COMMAND_LIST_TYPE,
        };
        D3D12_MESSAGE_SEVERITY severities[] = {
            D3D12_MESSAGE_SEVERITY_INFO,
        };
        D3D12_INFO_QUEUE_FILTER filter{};
        filter.DenyList.NumIDs = _countof(denyIds);
        filter.DenyList.pIDList = denyIds;
        filter.DenyList.NumSeverities = _countof(severities);
        filter.DenyList.pSeverityList = severities;
        infoQueue->PushStorageFilter(&filter);
    }
#endif
}

// --------------------
// コマンド関連の初期化
// --------------------
void DirectXCommon::InitializeCommand()
{
    D3D12_COMMAND_QUEUE_DESC commandQueueDesc{};
    HRESULT hr = device->CreateCommandQueue(
        &commandQueueDesc,
        IID_PPV_ARGS(commandQueue.GetAddressOf()));
    assert(SUCCEEDED(hr));

    hr = device->CreateCommandAllocator(
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        IID_PPV_ARGS(commandAllocator.GetAddressOf()));
    assert(SUCCEEDED(hr));

    hr = device->CreateCommandList(
        0,
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        commandAllocator.Get(),
        nullptr,
        IID_PPV_ARGS(commandList.GetAddressOf()));
    assert(SUCCEEDED(hr));

    // ★ ここは Close しない！
    //   → 初期化中（テクスチャ転送など）でもそのまま commandList を使えるようにする。
    // hr = commandList->Close();
    // assert(SUCCEEDED(hr));
}

// --------------------
// スワップチェーン生成
// --------------------
void DirectXCommon::CreateSwapChain()
{
    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.Width = WinApp::kClientWidth;
    swapChainDesc.Height = WinApp::kClientHeight;
    swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.BufferCount = kSwapChainBufferCount;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    HRESULT hr = dxgiFactory->CreateSwapChainForHwnd(
        commandQueue.Get(),
        winApp->GetHwnd(),
        &swapChainDesc,
        nullptr, nullptr,
        reinterpret_cast<IDXGISwapChain1**>(swapChain.GetAddressOf()));
    assert(SUCCEEDED(hr));

    for (UINT i = 0; i < kSwapChainBufferCount; ++i) {
        hr = swapChain->GetBuffer(i, IID_PPV_ARGS(swapChainResources[i].GetAddressOf()));
        assert(SUCCEEDED(hr));
    }
}

// --------------------
// 深度バッファ生成
// --------------------
void DirectXCommon::CreateDepthBuffer()
{
    depthBufferWidth_ = (std::max)(1u, renderTextureWidth_);
    depthBufferHeight_ = (std::max)(1u, renderTextureHeight_);
    depthBuffer = CreateDepthStencilTextureResource(
        device.Get(),
        static_cast<int32_t>(depthBufferWidth_),
        static_cast<int32_t>(depthBufferHeight_));
}

const uint32_t DirectXCommon::kMaxSRVCount = 512;

// --------------------
// 各種デスクリプタヒープ生成
// --------------------
void DirectXCommon::CreateDescriptorHeaps()
{
    HRESULT hr = S_OK;

    // RTV
    {
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        desc.NumDescriptors = kRtvDescriptorCount;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        hr = device->CreateDescriptorHeap(&desc,
            IID_PPV_ARGS(&rtvDescriptorHeap));
        assert(SUCCEEDED(hr));
    }

    // DSV
    {
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        desc.NumDescriptors = 1;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        hr = device->CreateDescriptorHeap(&desc,
            IID_PPV_ARGS(&dsvDescriptorHeap));
        assert(SUCCEEDED(hr));
    }

    // SRV/CBV/UAV
    {
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        desc.NumDescriptors = 512;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        hr = device->CreateDescriptorHeap(&desc,
            IID_PPV_ARGS(&srvDescriptorHeap));
        if (FAILED(hr)) throw SrvDescriptorUnavailable("Shared SRV heap creation failed");
        ++srvHeapGeneration_;
    }

    descriptorSizeRTV = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    descriptorSizeSRV = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    descriptorSizeDSV = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
}

// --------------------
// RTV 初期化
// --------------------
void DirectXCommon::InitializeRenderTargetView()
{
    D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

    D3D12_CPU_DESCRIPTOR_HANDLE rtvStartHandle =
        rtvDescriptorHeap->GetCPUDescriptorHandleForHeapStart();

    for (UINT i = 0; i < kSwapChainBufferCount; ++i) {
        rtvHandles[i].ptr = rtvStartHandle.ptr + static_cast<SIZE_T>(i) * descriptorSizeRTV;
        device->CreateRenderTargetView(swapChainResources[i].Get(), &rtvDesc, rtvHandles[i]);
    }
}

// --------------------
// DSV 初期化
// --------------------
void DirectXCommon::InitializeDepthStencilView()
{
    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
    dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;

    device->CreateDepthStencilView(
        depthBuffer.Get(),
        &dsvDesc,
        dsvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());
}

// --------------------
// フェンス生成
// --------------------
void DirectXCommon::CreateFence()
{
    fenceValue = 0;
    HRESULT hr = device->CreateFence(
        fenceValue,
        D3D12_FENCE_FLAG_NONE,
        IID_PPV_ARGS(&fence));
    assert(SUCCEEDED(hr));

    fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    assert(fenceEvent != nullptr);
}

// --------------------
// ビューポート
// --------------------
void DirectXCommon::InitializeViewport()
{
    viewport.Width = static_cast<float>(WinApp::kClientWidth);
    viewport.Height = static_cast<float>(WinApp::kClientHeight);
    viewport.TopLeftX = 0.0f;
    viewport.TopLeftY = 0.0f;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    UpdateOffscreenViewportAndScissor();
}

// --------------------
// シザー矩形
// --------------------
void DirectXCommon::InitializeScissorRect()
{
    scissorRect.left = 0;
    scissorRect.top = 0;
    scissorRect.right = WinApp::kClientWidth;
    scissorRect.bottom = WinApp::kClientHeight;
    UpdateOffscreenViewportAndScissor();
}

void DirectXCommon::UpdateOffscreenViewportAndScissor()
{
    offscreenViewport_.Width = static_cast<float>((std::max)(renderTextureWidth_, 1u));
    offscreenViewport_.Height = static_cast<float>((std::max)(renderTextureHeight_, 1u));
    offscreenViewport_.TopLeftX = 0.0f;
    offscreenViewport_.TopLeftY = 0.0f;
    offscreenViewport_.MinDepth = 0.0f;
    offscreenViewport_.MaxDepth = 1.0f;

    offscreenScissorRect_.left = 0;
    offscreenScissorRect_.top = 0;
    offscreenScissorRect_.right = static_cast<LONG>((std::max)(renderTextureWidth_, 1u));
    offscreenScissorRect_.bottom = static_cast<LONG>((std::max)(renderTextureHeight_, 1u));
}

// --------------------
// DXC コンパイラ生成
// --------------------
void DirectXCommon::CreateDXCCompiler()
{
    HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils));
    assert(SUCCEEDED(hr));

    hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler));
    assert(SUCCEEDED(hr));

    hr = dxcUtils->CreateDefaultIncludeHandler(&dxcIncludeHandler);
    assert(SUCCEEDED(hr));
}

// --------------------
// ImGui 初期化
// --------------------
//void DirectXCommon::InitializeImGui()
//{
//    IMGUI_CHECKVERSION();
//    ImGui::CreateContext();
//    ImGui::StyleColorsClassic();
//
//    ImGui_ImplWin32_Init(winApp->GetHwnd());
//
//    ImGui_ImplDX12_Init(
//        device.Get(),
//        2,
//        DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
//        srvDescriptorHeap.Get(),
//        srvDescriptorHeap->GetCPUDescriptorHandleForHeapStart(),
//        srvDescriptorHeap->GetGPUDescriptorHandleForHeapStart());
//}
// シェーダーコンパイル
ComPtr<IDxcBlob> DirectXCommon::CompileShader(
    const std::wstring& filePath,
    const wchar_t* profile)
{
    assert(dxcUtils);
    assert(dxcCompiler);
    assert(dxcIncludeHandler);

    // ファイル読み込み
    ComPtr<IDxcBlobEncoding> sourceBlob;
    HRESULT hr = dxcUtils->LoadFile(filePath.c_str(), nullptr, &sourceBlob);
    if (FAILED(hr) || !sourceBlob) {
        LogShaderLoadFailure(filePath, hr);
        assert(false && "Failed to load shader file.");
        return nullptr;
    }

    DxcBuffer sourceBuffer{};
    sourceBuffer.Ptr = sourceBlob->GetBufferPointer();
    sourceBuffer.Size = sourceBlob->GetBufferSize();
    sourceBuffer.Encoding = DXC_CP_UTF8;

    // コンパイル引数
    std::vector<LPCWSTR> arguments;
    arguments.push_back(filePath.c_str());
    arguments.push_back(L"-E");
    arguments.push_back(L"main");
    arguments.push_back(L"-T");
    arguments.push_back(profile);
#ifdef _DEBUG
    arguments.push_back(L"-Zi");
    arguments.push_back(L"-Qembed_debug");
    arguments.push_back(L"-Od");
#else
    arguments.push_back(L"-O3");
#endif
    arguments.push_back(L"-Zpr"); // 行優先行列

    ComPtr<IDxcResult> result;
    hr = dxcCompiler->Compile(
        &sourceBuffer,
        arguments.data(),
        static_cast<UINT>(arguments.size()),
        dxcIncludeHandler.Get(),
        IID_PPV_ARGS(&result));
    assert(SUCCEEDED(hr));

    // エラーチェック
    ComPtr<IDxcBlobUtf8> errors;
    result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
    if (errors && errors->GetStringLength() != 0) {
        Logger::Log(errors->GetStringPointer());
        assert(false); // 開発中は止める
    }

    // コンパイル結果を取得
    ComPtr<IDxcBlob> shaderBlob;
    hr = result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
    assert(SUCCEEDED(hr));

    return shaderBlob;
}

// バッファリソース生成（アップロードヒープ）
ComPtr<ID3D12Resource> DirectXCommon::CreateBufferResource(size_t sizeInBytes)
{
    if (!device) {
        Logger::Log("[DirectXCommon] CreateBufferResource failed: device is null\n");
        return nullptr;
    }
    if (sizeInBytes == 0) {
        Logger::Log("[DirectXCommon] CreateBufferResource failed: sizeInBytes is 0\n");
        return nullptr;
    }

    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
    heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    heapProps.CreationNodeMask = 1;
    heapProps.VisibleNodeMask = 1;

    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    resourceDesc.Width = sizeInBytes;
    resourceDesc.Height = 1;
    resourceDesc.DepthOrArraySize = 1;
    resourceDesc.MipLevels = 1;
    resourceDesc.Format = DXGI_FORMAT_UNKNOWN;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    resourceDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    ComPtr<ID3D12Resource> resource;
    HRESULT hr = device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &resourceDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(resource.GetAddressOf()));
    if (FAILED(hr) || !resource) {
        Logger::Log("[DirectXCommon] CreateBufferResource failed: hr=" + FormatHResult(hr) + " size=" + std::to_string(sizeInBytes) + "\n");
        return nullptr;
    }

    return resource;
}

// テクスチャリソース生成（Default ヒープ）
ComPtr<ID3D12Resource> DirectXCommon::CreateTextureResource(
    const DirectX::TexMetadata& metadata)
{
    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
    heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    heapProps.CreationNodeMask = 1;
    heapProps.VisibleNodeMask = 1;

    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Dimension = static_cast<D3D12_RESOURCE_DIMENSION>(metadata.dimension);
    resourceDesc.Width = static_cast<UINT>(metadata.width);
    resourceDesc.Height = static_cast<UINT>(metadata.height);
    resourceDesc.DepthOrArraySize = static_cast<UINT16>(
        (metadata.dimension == DirectX::TEX_DIMENSION_TEXTURE3D) ? metadata.depth : metadata.arraySize);
    resourceDesc.MipLevels = static_cast<UINT16>(metadata.mipLevels);
    resourceDesc.Format = metadata.format;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.SampleDesc.Quality = 0;
    resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    resourceDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    ComPtr<ID3D12Resource> texture;
    HRESULT hr = device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &resourceDesc,
        D3D12_RESOURCE_STATE_COPY_DEST, // 転送待ち
        nullptr,
        IID_PPV_ARGS(texture.GetAddressOf()));
    assert(SUCCEEDED(hr));

    return texture;
}

// テクスチャデータ転送
ComPtr<ID3D12Resource> DirectXCommon::UploadTextureData(
    const ComPtr<ID3D12Resource>& texture,
    const DirectX::ScratchImage& mipImages)
{
    assert(texture);

    // ScratchImage → D3D12_SUBRESOURCE_DATA 列へ変換
    std::vector<D3D12_SUBRESOURCE_DATA> subresources;
    subresources.reserve(mipImages.GetImageCount());

    const DirectX::Image* images = mipImages.GetImages();
    for (size_t i = 0; i < mipImages.GetImageCount(); ++i) {
        D3D12_SUBRESOURCE_DATA src{};
        src.pData = images[i].pixels;
        src.RowPitch = images[i].rowPitch;
        src.SlicePitch = images[i].slicePitch;
        subresources.push_back(src);
    }

    // アップロード用バッファ
    UINT64 uploadBufferSize =
        GetRequiredIntermediateSize(texture.Get(), 0, static_cast<UINT>(subresources.size()));
    ComPtr<ID3D12Resource> intermediate = CreateBufferResource(uploadBufferSize);

    // コピー
    UpdateSubresources(
        commandList.Get(),
        texture.Get(),
        intermediate.Get(),
        0, 0,
        static_cast<UINT>(subresources.size()),
        subresources.data());

    // シェーダから読める状態へ
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = texture.Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_GENERIC_READ;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList->ResourceBarrier(1, &barrier);

    return intermediate;
}

// テクスチャファイル読み込み（static）
DirectX::ScratchImage DirectXCommon::LoadTexture(const std::string& filePath)
{
    using namespace DirectX;

    std::wstring filePathW = StringUtility::ConvertString(filePath);

    ScratchImage image;
    HRESULT hr = LoadFromWICFile(
        filePathW.c_str(),
        WIC_FLAGS_FORCE_SRGB,
        nullptr,
        image);
    assert(SUCCEEDED(hr));
    return image;
}

// --------------------
// SRV CPU / GPU ハンドル
// --------------------
D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::GetCPUDescriptorHandle(
    const ComPtr<ID3D12DescriptorHeap>& descriptorHeap,
    uint32_t descriptorSize,
    uint32_t index)
{
    D3D12_CPU_DESCRIPTOR_HANDLE handle =
        descriptorHeap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<SIZE_T>(descriptorSize) * index;
    return handle;
}

D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::GetGPUDescriptorHandle(
    const ComPtr<ID3D12DescriptorHeap>& descriptorHeap,
    uint32_t descriptorSize,
    uint32_t index)
{
    D3D12_GPU_DESCRIPTOR_HANDLE handle =
        descriptorHeap->GetGPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<UINT64>(descriptorSize) * index;
    return handle;
}

uint32_t DirectXCommon::GetSrvDescriptorCapacity() const
{
    return srvDescriptorHeap ? srvDescriptorHeap->GetDesc().NumDescriptors : 0;
}

D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::GetSRVCPUDescriptorHandle(uint32_t index)
{
    if (index >= GetSrvDescriptorCapacity()) throw SrvDescriptorUnavailable("Shared SRV CPU handle index out of range");
    return GetCPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, index);
}

D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::GetSRVGPUDescriptorHandle(uint32_t index)
{
    if (index >= GetSrvDescriptorCapacity()) throw SrvDescriptorUnavailable("Shared SRV GPU handle index out of range");
    return GetGPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, index);
}
