#pragma once

// DirectX12
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dxcapi.h>
#include <wrl.h>

#include <array>
#include <memory>
#include <cstdint>
#include <string>
#include <chrono>
#include <thread>
#include <cstdint>
#include <vector>

#include "WinApp.h"
#include "externals/DirectXTex/DirectXTex.h" // TexMetadata / ScratchImage 用

namespace ReepEngine {

class GpuTimestampProfiler;
class SrvManager;

// DirectX 基盤クラス
class DirectXCommon {
public:
    struct PostEffectParameters {
        uint32_t gaussianEnabled = 0;
        float gaussianIntensity = 1.0f;
        uint32_t smoothingEnabled = 0;
        float smoothingIntensity = 1.0f;
        uint32_t grayscaleEnabled = 0;
        float grayscaleIntensity = 1.0f;
        uint32_t sepiaEnabled = 0;
        float sepiaIntensity = 1.0f;
        uint32_t invertEnabled = 0;
        float invertIntensity = 1.0f;
        uint32_t vignetteEnabled = 0;
        float vignetteIntensity = 1.0f;
        uint32_t radialBlurEnabled = 0;
        float radialBlurStrength = 0.02f;
        std::array<float, 2> radialBlurCenter = { 0.5f, 0.5f };
        uint32_t radialBlurSampleCount = 8;
        float radialBlurCenterClearRadius = 0.0f;
        float radialBlurOuterEffectRadius = 1.0f;
        uint32_t dissolveEnabled = 0;
        float dissolveThreshold = 0.0f;
        float dissolveEdgeWidth = 0.05f;
        uint32_t outlineMode = 0;
        float outlineIntensity = 1.0f;
        float outlineThickness = 1.0f;
        float outlineThreshold = 0.1f;
        float outlineSoftness = 0.05f;
        float outlineDepthThreshold = 0.002f;
        float outlineDepthStrength = 10.0f;
        float outlineNormalThreshold = 0.1f;
        float outlineNormalStrength = 4.0f;
        uint32_t hybridColorSource = 2;
        float hybridColorWeight = 1.0f;
        float hybridDepthWeight = 1.0f;
        float hybridNormalWeight = 1.0f;
        float depthNear = 0.1f;
        float depthFar = 100.0f;
        float radialBlurAspectScale = 1.0f;
        std::array<float, 4> dissolveEdgeColor = { 1.0f, 0.5f, 0.1f, 1.0f };
        std::array<float, 4> outlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
    };

    DirectXCommon();
    GpuTimestampProfiler& GetGpuProfiler() { return *gpuProfiler_; }
    const GpuTimestampProfiler& GetGpuProfiler() const { return *gpuProfiler_; }
    ~DirectXCommon();

    // DirectX の初期化 / 終了
    void Initialize(WinApp* winApp);
    void Finalize();

    // 毎フレームの前処理 / 後処理
    void PreDraw();
    void PrepareSwapChainForImGui();
    void CopyRenderTextureToSwapChain();
    void PrepareRenderTextureForImGui();
    void RestoreRenderTextureAfterImGui();
    void PostDraw();
    uint64_t GetRecordingFenceValue() const { return fenceValue_ + 1; }
    void RetainUntilGraphicsFence(uint64_t lastUse, std::shared_ptr<void> owner);
    bool CreateRenderTexture(SrvManager* srvManager);
    void SetOffscreenRenderScale(float scale);
    struct DepartureRadialBlur {
        std::array<float, 2> center{};
        float strength = 0.0f;
        float clearRadius = 0.0f;
        float aspect = 1.0f;
    };
    void SetDepartureRadialBlur(const DepartureRadialBlur& effect) { departureRadialBlur_ = effect; }

    // 最大SRV数（最大テクスチャ枚数）
    static const uint32_t kMaxSRVCount;

    // --- getter ---
    ID3D12Device* GetDevice() const { return device_.Get(); }
    ID3D12CommandQueue* GetCommandQueue() const { return commandQueue_.Get(); }
    ID3D12GraphicsCommandList* GetCommandList() const { return commandList_.Get(); }
    IDXGISwapChain4* GetSwapChain() const { return swapChain_.Get(); }

    ID3D12DescriptorHeap* GetSrvDescriptorHeap() const { return srvDescriptorHeap_.Get(); }
    uint32_t GetSrvDescriptorCapacity() const;
    uint64_t GetSrvHeapGeneration() const { return srvHeapGeneration_; }
    ID3D12DescriptorHeap* GetRtvDescriptorHeap() const { return rtvDescriptorHeap_.Get(); }
    ID3D12DescriptorHeap* GetDsvDescriptorHeap() const { return dsvDescriptorHeap_.Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE GetDepthStencilView() const { return dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart(); }

    UINT GetSrvDescriptorSize() const { return descriptorSizeSrv_; }

    // ★追加: バックバッファの数を取得 (ImGui初期化などで使用)
    size_t GetBackBufferCount() const { return swapChainResources_.size(); }

    // バックバッファ RTV を直接欲しい場合
    D3D12_CPU_DESCRIPTOR_HANDLE GetBackBufferRTV(uint32_t index) const {
        return rtvHandles_[index];
    }

    // SRV 用ディスクリプタハンドル
    ID3D12Resource* GetRenderTextureResource() const { return renderTextureResource_.Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE GetRenderTextureRTV() const { return renderTextureRTVHandle_; }
    D3D12_CPU_DESCRIPTOR_HANDLE GetRenderTextureSRVCPUHandle() const { return renderTextureSRVHandleCPU_; }
    D3D12_GPU_DESCRIPTOR_HANDLE GetRenderTextureSRVGPUHandle() const { return renderTextureSRVHandleGPU_; }
    uint32_t GetRenderTextureSRVIndex() const { return renderTextureSRVIndex_; }
    ID3D12Resource* GetFinalOutputTextureResource() const { return finalOutputTextureResource_.Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE GetFinalOutputTextureSRVCPUHandle() const { return finalOutputTextureSRVHandleCPU_; }
    D3D12_GPU_DESCRIPTOR_HANDLE GetFinalOutputTextureSRVGPUHandle() const { return finalOutputTextureSRVHandleGPU_; }
    uint32_t GetFinalOutputTextureSRVIndex() const { return finalOutputTextureSRVIndex_; }
    D3D12_CPU_DESCRIPTOR_HANDLE GetDepthTextureSRVCPUHandle() const { return depthTextureSRVHandleCPU_; }
    D3D12_GPU_DESCRIPTOR_HANDLE GetDepthTextureSRVGPUHandle() const { return depthTextureSRVHandleGPU_; }
    uint32_t GetDepthTextureSRVIndex() const { return depthTextureSRVIndex_; }
    D3D12_GPU_DESCRIPTOR_HANDLE GetSceneStencilSRV() const { return sceneStencilSRVGPU_; }
    const std::array<float, 4>& GetRenderTextureClearColor() const { return renderTextureClearColor_; }
    uint32_t GetRenderTextureWidth() const { return renderTextureWidth_; }
    uint32_t GetRenderTextureHeight() const { return renderTextureHeight_; }
    uint32_t GetDepthBufferWidth() const { return depthBufferWidth_; }
    uint32_t GetDepthBufferHeight() const { return depthBufferHeight_; }
    D3D12_VIEWPORT GetOffscreenViewport() const { return offscreenViewport_; }
    D3D12_RECT GetOffscreenScissorRect() const { return offscreenScissorRect_; }
    D3D12_VIEWPORT GetBackBufferViewport() const { return viewport_; }
    D3D12_RECT GetBackBufferScissorRect() const { return scissorRect_; }
    float GetOffscreenRenderScale() const { return offscreenRenderScale_; }
    uint32_t GetPresentInterval() const { return presentInterval_; }
    bool IsFixedFpsWaitEnabled() const { return fixedFpsWaitEnabled_; }
    bool IsRenderScaleClearColorTestEnabled() const { return renderScaleClearColorTestEnabled_; }
    void SetRenderScaleClearColorTestEnabled(bool enabled) { renderScaleClearColorTestEnabled_ = enabled; }
    void SetDissolveNoiseTextureIndex(uint32_t textureIndex);
    const PostEffectParameters& GetPostEffectParameters() const { return postEffectParameters_; }
    void ApplyPostEffectSettings(const PostEffectParameters& settings);
    struct RadialBlurSettings {
        uint32_t enabled;
        float strength;
        std::array<float, 2> center;
        uint32_t sampleCount;
        float clearRadius;
        float outerRadius;
    };
    RadialBlurSettings GetRadialBlurSettings() const;
    void SetRadialBlur(const RadialBlurSettings& blur);
    void SetVignette(uint32_t enabled, float intensity);
    void SetGrayscale(uint32_t enabled, float intensity);
    D3D12_CPU_DESCRIPTOR_HANDLE GetSRVCPUDescriptorHandle(uint32_t index);
    D3D12_GPU_DESCRIPTOR_HANDLE GetSRVGPUDescriptorHandle(uint32_t index);
    void TransitionDepthBuffer(D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

    // ============================
    // 追加関数
    // ============================

    // シェーダーのコンパイル
    Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(
        const std::wstring& filePath,   // HLSL ファイルパス
        const wchar_t* profile);        // "vs_6_0" など

    /// <summary>バッファリソースの生成（アップロードヒープ）</summary>
    Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(size_t sizeInBytes);

    /// <summary>テクスチャリソースの生成（Default ヒープ）</summary>
    Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(
        const DirectX::TexMetadata& metadata);

    /// <summary>テクスチャデータの転送（ScratchImage → GPU）</summary>
    Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(
        const Microsoft::WRL::ComPtr<ID3D12Resource>& texture,
        const DirectX::ScratchImage& mipImages);

    /// <summary>テクスチャファイルの読み込み（静的関数）</summary>
    static DirectX::ScratchImage LoadTexture(const std::string& filePath);

    // ★ DXC 関連 Getter
    IDxcUtils* GetDxcUtils() const { return dxcUtils_.Get(); }
    IDxcCompiler3* GetDxcCompiler() const { return dxcCompiler_.Get(); }
    IDxcIncludeHandler* GetDxcIncludeHandler() const { return dxcIncludeHandler_.Get(); }

private:
    // デバイスの生成
    void CreateDevice();
    // コマンド関連の初期化
    void InitializeCommand();
    // スワップチェーンの生成
    void CreateSwapChain();
    // 深度バッファの生成
    void CreateDepthBuffer();
    // 各種デスクリプタヒープの生成
    void CreateDescriptorHeaps();
    // レンダーターゲットビューの初期化
    void InitializeRenderTargetView();
    // 深度ステンシルビューの初期化
    void InitializeDepthStencilView();
    // フェンスの生成
    void CreateFence();
    // ビューポート矩形の初期化
    void InitializeViewport();
    // シザー矩形の初期化
    void InitializeScissorRect();
    // DXC コンパイラの生成
    void CreateDXCCompiler();
    void CreateCopyRootSignature();
    void CreateCopyPipelineState();
    // ImGui の初期化
    void InitializeImGui();

    // 内部用：指定番号の CPU ハンドル取得
    static D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(
        const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>& descriptorHeap,
        uint32_t descriptorSize,
        uint32_t index);

    // 内部用：指定番号の GPU ハンドル取得
    static D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(
        const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>& descriptorHeap,
        uint32_t descriptorSize,
        uint32_t index);

    // FPS固定初期化
    void InitializeFixFPS();
    void FinalizeFixFPS();
    // FPS固定更新
    void UpdateFixFPS();
    void UpdateOffscreenViewportAndScissor();
    void CollectCompletedGpuOwners();

    // 記録時間（FPS固定用）
    std::chrono::steady_clock::time_point reference_;
    HANDLE fixedFpsTimer_ = nullptr;

private:
    std::unique_ptr<GpuTimestampProfiler> gpuProfiler_;
    // WindowsAPI
    WinApp* winApp_ = nullptr;
    SrvManager* srvManager_ = nullptr;

    // デバイス / ファクトリ
    Microsoft::WRL::ComPtr<ID3D12Device>   device_;
    Microsoft::WRL::ComPtr<IDXGIFactory7>  dxgiFactory_;

    // コマンドまわり
    Microsoft::WRL::ComPtr<ID3D12CommandQueue>        commandQueue_;
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator>    commandAllocator_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_;

    // スワップチェーンとバックバッファ
    Microsoft::WRL::ComPtr<IDXGISwapChain4> swapChain_;
    static constexpr UINT kSwapChainBufferCount = 2;
    enum RtvSlot : UINT {
        kSceneColorRtvSlot = kSwapChainBufferCount,
        kSceneNormalRtvSlot,
        kGaussianIntermediateRtvSlot,
        kFinalOutputRtvSlot,
        kRtvDescriptorCount,
    };
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, kSwapChainBufferCount> swapChainResources_;

    // 深度バッファ
    Microsoft::WRL::ComPtr<ID3D12Resource> depthBuffer_;
    uint32_t depthBufferWidth_ = WinApp::kClientWidth;
    uint32_t depthBufferHeight_ = WinApp::kClientHeight;
    D3D12_CPU_DESCRIPTOR_HANDLE depthTextureSRVHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE depthTextureSRVHandleGPU_{};
    uint32_t depthTextureSRVIndex_ = 0;
    D3D12_CPU_DESCRIPTOR_HANDLE sceneStencilSRVCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE sceneStencilSRVGPU_{};
    D3D12_CPU_DESCRIPTOR_HANDLE dissolveNoiseTextureSRVHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE dissolveNoiseTextureSRVHandleGPU_{};
    uint32_t dissolveNoiseTextureSRVIndex_ = 0;

    // デスクリプタヒープ
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvDescriptorHeap_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvDescriptorHeap_;
    uint64_t srvHeapGeneration_ = 0;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap_;

    // デスクリプタサイズ
    uint32_t descriptorSizeRtv_ = 0;
    uint32_t descriptorSizeSrv_ = 0;
    uint32_t descriptorSizeDsv_ = 0;

    // フェンス
    Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
    uint64_t fenceValue_ = 0;
    HANDLE   fenceEvent_ = nullptr;
    struct PendingGpuOwner {
        uint64_t lastUse;
        std::shared_ptr<void> owner;
    };
    std::vector<PendingGpuOwner> pendingGpuOwners_;

    // ビューポート / シザー
    D3D12_VIEWPORT viewport_{};
    D3D12_RECT     scissorRect_{};
    D3D12_VIEWPORT offscreenViewport_{};
    D3D12_RECT     offscreenScissorRect_{};

    // DXC コンパイラ関連
    Microsoft::WRL::ComPtr<IDxcUtils>          dxcUtils_;
    Microsoft::WRL::ComPtr<IDxcCompiler3>      dxcCompiler_;
    Microsoft::WRL::ComPtr<IDxcIncludeHandler> dxcIncludeHandler_;

    // バックバッファ 2 枚分の RTV
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles_[kSwapChainBufferCount]{};
    Microsoft::WRL::ComPtr<ID3D12Resource> renderTextureResource_;
    D3D12_CPU_DESCRIPTOR_HANDLE renderTextureRTVHandle_{};
    D3D12_CPU_DESCRIPTOR_HANDLE renderTextureSRVHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE renderTextureSRVHandleGPU_{};
    uint32_t renderTextureSRVIndex_ = 0;
    uint32_t renderTextureWidth_ = WinApp::kClientWidth;
    uint32_t renderTextureHeight_ = WinApp::kClientHeight;
    Microsoft::WRL::ComPtr<ID3D12Resource> normalTextureResource_;
    D3D12_CPU_DESCRIPTOR_HANDLE normalTextureRTVHandle_{};
    D3D12_CPU_DESCRIPTOR_HANDLE normalTextureSRVHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE normalTextureSRVHandleGPU_{};
    uint32_t normalTextureSRVIndex_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> gaussianIntermediateResource_;
    D3D12_CPU_DESCRIPTOR_HANDLE gaussianIntermediateRTVHandle_{};
    D3D12_CPU_DESCRIPTOR_HANDLE gaussianIntermediateSRVHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE gaussianIntermediateSRVHandleGPU_{};
    uint32_t gaussianIntermediateSRVIndex_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> finalOutputTextureResource_;
    D3D12_CPU_DESCRIPTOR_HANDLE finalOutputTextureRTVHandle_{};
    D3D12_CPU_DESCRIPTOR_HANDLE finalOutputTextureSRVHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE finalOutputTextureSRVHandleGPU_{};
    uint32_t finalOutputTextureSRVIndex_ = 0;
    std::array<float, 4> renderTextureClearColor_ = { 0.05f, 0.05f, 0.1f, 1.0f };
    std::array<float, 4> renderScaleClearColorTest_ = { 0.85f, 0.10f, 0.75f, 1.0f };
    std::array<float, 4> normalTextureClearColor_ = { 0.5f, 0.5f, 0.5f, 1.0f };
    Microsoft::WRL::ComPtr<ID3D12RootSignature> copyRootSignature_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> copyPipelineState_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> gaussianBlurXPipelineState_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> gaussianBlurYPipelineState_;
    Microsoft::WRL::ComPtr<ID3D12Resource> postEffectResource_;
    PostEffectParameters* postEffectData_ = nullptr;
    PostEffectParameters postEffectParameters_{};
    DepartureRadialBlur departureRadialBlur_{};
    float offscreenRenderScale_ = 1.0f;
    uint32_t presentInterval_ = 1;
    bool fixedFpsWaitEnabled_ = true;
    bool renderScaleClearColorTestEnabled_ = false;
};

} // namespace ReepEngine
