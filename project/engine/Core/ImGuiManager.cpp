#include "ImGuiManager.h"

#ifdef USE_IMGUI
#include "DirectXCommon.h"
#include "RuntimeModeController.h"
#include "DebugUiWorkspace.h"
#include "SceneManager.h"
#include "SrvManager.h"
#include "WinApp.h"
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_internal.h"
#include "externals/imgui/imgui_impl_dx12.h"
#include "externals/imgui/imgui_impl_win32.h"

namespace ReepEngine {

namespace {
	void AllocateImGuiSrvDescriptor(
		[[maybe_unused]] ImGui_ImplDX12_InitInfo* info,
		D3D12_CPU_DESCRIPTOR_HANDLE* outCpuHandle,
		D3D12_GPU_DESCRIPTOR_HANDLE* outGpuHandle) {
		SrvManager* srvManager = SrvManager::GetInstance();
		uint32_t srvIndex = srvManager->Allocate();
		*outCpuHandle = srvManager->GetCPUDescriptorHandle(srvIndex);
		*outGpuHandle = srvManager->GetGPUDescriptorHandle(srvIndex);
	}

	void FreeImGuiSrvDescriptor(
		[[maybe_unused]] ImGui_ImplDX12_InitInfo* info,
		[[maybe_unused]] D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle,
		[[maybe_unused]] D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle) {
		// SrvManager currently owns a linear descriptor allocator, so descriptors are kept for the app lifetime.
	}
}

} // namespace ReepEngine
#endif

namespace ReepEngine {

void ImGuiManager::Initialize([[maybe_unused]] WinApp* winApp, [[maybe_unused]] DirectXCommon* dxCommon) {
#ifdef USE_IMGUI
	dxCommon_ = dxCommon;

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	debugUiWorkspace::Initialize();

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
#ifdef IMGUI_HAS_DOCK
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
#endif
	ApplyStyle();

	ImGui_ImplWin32_Init(winApp->GetHwnd());

	ImGui_ImplDX12_InitInfo initInfo{};
	initInfo.Device = dxCommon->GetDevice();
	initInfo.CommandQueue = dxCommon->GetCommandQueue();
	initInfo.NumFramesInFlight = static_cast<int>(dxCommon->GetBackBufferCount());
	initInfo.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	initInfo.SrvDescriptorHeap = SrvManager::GetInstance()->GetSrvDescriptorHeap();
	initInfo.SrvDescriptorAllocFn = AllocateImGuiSrvDescriptor;
	initInfo.SrvDescriptorFreeFn = FreeImGuiSrvDescriptor;
	ImGui_ImplDX12_Init(&initInfo);

	{
		ImGuiIO& io = ImGui::GetIO();
		ImFontConfig fontCfg{};
		fontCfg.OversampleH = 2;
		fontCfg.OversampleV = 2;
		fontCfg.PixelSnapH = true;

		// Windows の場合の例（生文字列で書くとバックスラッシュをエスケープ不要）
		const char* fontPath = R"(C:\Windows\Fonts\meiryo.ttc)";

		ImFont* jpFont = io.Fonts->AddFontFromFileTTF(
			fontPath,
			18.0f, // ピクセルサイズは適宜調整
			&fontCfg,
			io.Fonts->GetGlyphRangesJapanese()
		);

		if (jpFont) {
			// 必要ならデフォルトフォントに設定
			io.FontDefault = jpFont;
			// DX12 バックエンド用にフォントアトラスの GPU テクスチャを作成
			ImGui_ImplDX12_CreateDeviceObjects();
		} else {
			// フォント読み込み失敗時はログや代替処理を追加してください
		}
	}
#endif
}

void ImGuiManager::Begin() {
#ifdef USE_IMGUI
	ImGui_ImplDX12_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
	BeginDockSpace();
#endif
}

void ImGuiManager::End() {
#ifdef USE_IMGUI
	ImGui::Render();
#endif
}

void ImGuiManager::Draw() {
#ifdef USE_IMGUI
	ImDrawData* drawData = ImGui::GetDrawData();
	if (!drawData || drawData->DisplaySize.x <= 0.0f || drawData->DisplaySize.y <= 0.0f) return;
	SrvManager* srvManager = SrvManager::GetInstance();
	auto* heap = srvManager->GetSrvDescriptorHeap();
	if (!heap) return;

	// The DX12 callback has no failure return. Only WantCreate consumes a slot,
	// and the backend processes this list synchronously before recording draws.
	uint32_t newTextures = 0;
	if (drawData->Textures) {
		for (const ImTextureData* texture : *drawData->Textures) {
			if (texture->Status == ImTextureStatus_WantCreate) ++newTextures;
		}
	}
	if (!srvManager->CanAllocate(newTextures)) return;

	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();

	ID3D12DescriptorHeap* descriptorHeaps[] = { heap };
	commandList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

	ImGui_ImplDX12_RenderDrawData(drawData, commandList);
#endif
}

void ImGuiManager::Finalize() {
#ifdef USE_IMGUI
	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	debugUiWorkspace::Shutdown();
#endif
}

#ifdef USE_IMGUI
void ImGuiManager::ApplyStyle() {
	ImGui::StyleColorsDark();

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 6.0f;
	style.ChildRounding = 4.0f;
	style.FrameRounding = 4.0f;
	style.PopupRounding = 4.0f;
	style.ScrollbarRounding = 6.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 4.0f;
	style.WindowBorderSize = 1.0f;
	style.FrameBorderSize = 0.0f;
	style.WindowPadding = ImVec2(10.0f, 8.0f);
	style.FramePadding = ImVec2(8.0f, 4.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);
}

void ImGuiManager::BeginDockSpace() {
	const RuntimeModeController* runtimeModeController = RuntimeModeController::GetActiveController();
	const bool drawDebugUi = !runtimeModeController || runtimeModeController->ShouldDrawDebugUi();

	const bool cinematic = SceneManager::GetInstance()->BlocksDebugUiForNextUpdate();
#ifdef IMGUI_HAS_DOCK
	const bool fullscreenScene = SceneManager::GetInstance()->UsesFullscreenScenePresentationForNextUpdate();
	ImGuiDockNodeFlags dockspaceFlags = ImGuiDockNodeFlags_None;
	ImGuiWindowFlags windowFlags =
		ImGuiWindowFlags_MenuBar |
		ImGuiWindowFlags_NoDocking |
		ImGuiWindowFlags_NoTitleBar |
		ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoNavFocus;

	if (cinematic) windowFlags &= ~ImGuiWindowFlags_MenuBar;
	if (fullscreenScene || (!drawDebugUi && runtimeModeController && runtimeModeController->ShouldKeepDockSpaceAlive())) {
		// Keep the editor layout, but do not cover the scene with host or dock-node backgrounds.
		dockspaceFlags |= ImGuiDockNodeFlags_KeepAliveOnly;
		windowFlags |= ImGuiWindowFlags_NoBackground;
	} else if (enableDockSpacePassthrough_) {
		dockspaceFlags |= ImGuiDockNodeFlags_PassthruCentralNode;
		windowFlags |= ImGuiWindowFlags_NoBackground;
	}

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

	ImGui::Begin("Main DockSpace", nullptr, windowFlags);
	ImGui::PopStyleVar(3);

	if (fullscreenScene) {
		// KeepAliveOnly does not create the usual central-node passthrough hole.
		// Let the fullscreen title receive clicks below the live menu bar, while
		// other ImGui windows/popups keep their normal mouse capture behavior.
		ImGuiWindow* host = ImGui::GetCurrentWindow();
		ImGui::SetWindowHitTestHole(host, host->InnerRect.Min, host->InnerRect.GetSize());
	}

	if (!cinematic && ImGui::BeginMenuBar()) {
		debugUiWorkspace::DrawMenu(drawDebugUi);
		if (ImGui::BeginMenu("表示")) {
			if (drawDebugUi) {
				ImGui::MenuItem("ImGuiデモ", nullptr, &showDemoWindow_);
				ImGui::Separator();
				ImGui::MenuItem("中央を透過", nullptr, &enableDockSpacePassthrough_);
			} else {
				ImGui::TextDisabled("Debug windows are hidden in Game Mode.");
			}
			ImGui::EndMenu();
		}
		RuntimeModeController::DrawActiveMenuBarImGui();
		ImGui::EndMenuBar();
	}

	ImGuiID dockspaceId = ImGui::GetID("MainDockSpaceID");
	ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), dockspaceFlags);
	ImGui::End();
#else
	if (!cinematic && ImGui::BeginMainMenuBar()) {
		debugUiWorkspace::DrawMenu(drawDebugUi);
		if (ImGui::BeginMenu("表示")) {
			if (drawDebugUi) {
				ImGui::MenuItem("ImGuiデモ", nullptr, &showDemoWindow_);
			} else {
				ImGui::TextDisabled("Debug windows are hidden in Game Mode.");
			}
			ImGui::TextDisabled("Docking requires Dear ImGui docking branch.");
			ImGui::EndMenu();
		}
		RuntimeModeController::DrawActiveMenuBarImGui();
		ImGui::EndMainMenuBar();
	}
#endif

	if (!cinematic && drawDebugUi && showDemoWindow_) {
		ImGui::ShowDemoWindow(&showDemoWindow_);
	}
}
#endif

} // namespace ReepEngine
