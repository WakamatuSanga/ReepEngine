#include "TitleForegroundPresentation.h"
#include "Engine/Core/DebugUiWorkspace.h"
#include "TitleForegroundMotion.h"
#include "TitleForegroundPose.h"
#include "Engine/Animation/Skeleton.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleChainUtility.h"
#include "Engine/Graphics/Model/GltfSkeletonLoader.h"
#include "Engine/Graphics/Model/GltfSkinnedModel.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/CloudVolume.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Engine/Core/SrvManager.h"
#include "Engine/Core/WinApp.h"
#include "Engine/Utility/Logger.h"
#include <array>
#include <filesystem>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    using namespace titleForegroundMotion;
    constexpr const char* kLayoutPath = "resources/ui/title_foreground.json";
    const char* gLayoutStatus = "タイトル専用です。保存で次回起動にも適用します。";
    std::string AssetPath() {
        for (const char* base : { "", "project/", "../project/", "../../project/", "../../../project/" }) {
            const auto path = std::filesystem::path(base) / "resources/midboss/kraken_midboss_tentacles.gltf";
            if (std::filesystem::exists(path)) return path.generic_string();
        }
        return {};
    }
}

struct TitleForegroundPresentation::Impl {
    ReepEngine::Camera* camera = nullptr;
    ReepEngine::Object3dCommon* objects = nullptr;
    std::unique_ptr<ReepEngine::Skeleton> skeleton;
    std::unique_ptr<ReepEngine::GltfSkinnedModel> model;
    std::unique_ptr<ReepEngine::Object3d> object;
    std::unique_ptr<ReepEngine::CloudVolume> cloud;
    std::unique_ptr<ReepEngine::VolumetricCloudPass> cloudPass;
    ReepEngine::Camera cloudCamera;
    ReepEngine::Matrix4x4 frame = ReepEngine::matrixMath::MakeIdentity4x4();
    float cloudAlpha = 1.0f;
    std::vector<ReepEngine::Transform> rest;
    std::vector<KrakenTentacleChain> chains;
    ReepEngine::Vector3 framePosition{}, frameRotation{};
    float aspect = 1.0f, fov = 0.65f, time = 0.0f, departure = -1.0f;
    std::array<float, 2> rise{}, departingRise{};
    bool poseVisible = false;
    bool settingsVisible = false;

    void CaptureFrame() {
        frame = camera->GetWorldMatrix();
        framePosition = camera->GetTranslate();
        frameRotation = camera->GetRotate();
        aspect = camera->GetAspectRatio();
        fov = camera->GetFovY();
    }

};

TitleForegroundPresentation::TitleForegroundPresentation() = default;
TitleForegroundPresentation::~TitleForegroundPresentation() = default;

bool TitleForegroundPresentation::Initialize(ReepEngine::ModelCommon* modelCommon, ReepEngine::Object3dCommon* objects,
    ReepEngine::Camera* camera, const ReepEngine::CloudVolume* background) {
    impl_ = std::make_unique<Impl>();
    auto& p = *impl_;
    if (!modelCommon || !objects || !camera || !background) return false;
    p.camera = camera; p.objects = objects;
    static const bool sLoaded = LoadTitleForegroundLayoutSettings(kLayoutPath); (void)sLoaded;
    const auto path = AssetPath();
    p.skeleton = ReepEngine::GltfSkeletonLoader::LoadFromFile(path);
    std::string error;
    if (!p.skeleton || !DetectKrakenTentacleChains(*p.skeleton, p.chains, error) || p.chains.size() != 4) {
        ReepEngine::logger::Log("[TitleForeground] Skeleton initialization failed: " + error);
        impl_.reset(); return false;
    }
    for (const auto& j : p.skeleton->GetJoints()) p.rest.push_back({ j.localScale, j.localRotate, j.localTranslate });
    p.model = std::make_unique<ReepEngine::GltfSkinnedModel>();
    if (!p.model->Initialize(modelCommon, p.skeleton.get(), path)) {
        ReepEngine::logger::Log("[TitleForeground] Model initialization failed.");
        impl_.reset(); return false;
    }
    p.model->SetUseComputeOutputVertices(true);
    p.object = std::make_unique<ReepEngine::Object3d>();
    p.object->Initialize(objects);
    p.object->SetModel(p.model->GetModel());
    p.object->SetCamera(camera);
    p.object->SetEnvironmentMapEnabled(false);
    p.cloud = std::make_unique<ReepEngine::CloudVolume>();
    p.cloudPass = std::make_unique<ReepEngine::VolumetricCloudPass>();
    p.cloudPass->Initialize(objects->GetDxCommon(), ReepEngine::SrvManager::GetInstance());
    p.cloudPass->ConfigureTitleForegroundCopy(camera, background, p.cloud.get());
    p.cloudAlpha = p.cloud->GetParameters().color.w;
    p.CaptureFrame();
    return true;
}

void TitleForegroundPresentation::BeginDeparture() {
    if (!impl_ || impl_->departure >= 0.0f) return;
    // Freeze before the camera moves. The model does not chase it.
    impl_->CaptureFrame();
    impl_->departure = 0.0f;
    impl_->departingRise = impl_->rise;
}

void TitleForegroundPresentation::Update(float deltaTime, const ReepEngine::Transform& aircraft) {
    if (!impl_) return;
    auto& p = *impl_;
    const float dt = std::isfinite(deltaTime) ? (std::max)(0.0f, deltaTime) : 0.0f;
    if (p.departure >= 0.0f) p.departure += dt;
    else { p.time += dt; p.CaptureFrame(); }
    // Reconstruct the existing depth texture in this volume's coordinate frame.
    // Freeze the frame on click, so neither tentacles nor clouds chase the camera.
    p.cloudCamera.SetRenderCoordinateFrame(*p.camera, p.frame);
    if (p.departure < 0.0f) {
        const auto center = PlaceTitleForegroundCloud(*p.camera, aircraft, p.cloud->GetParameters().halfExtents);
        const auto& origin = p.cloudCamera.GetTranslate();
        p.cloud->SetCenter({center.x + origin.x, center.y + origin.y, center.z + origin.z});
    }
    p.cloud->SetOpacity(p.cloudAlpha * (p.departure < 0.0f ? 1.0f : 1.0f - Smooth(p.departure / kCloudExitSeconds)));
    for (int side = 0; side < 2; ++side) p.rise[side] = p.departure < 0.0f ? Rise(p.time, side)
        : p.departingRise[side] * (1.0f - Smooth(p.departure / kRetreatSeconds));
    const float opacity = p.departure < 0.0f ? 1.0f : 1.0f - Smooth(p.departure / kTentacleFadeSeconds);
    p.model->SetOpacity(opacity);
    p.poseVisible = opacity > 0.0f && (p.rise[0] > 0.0f || p.rise[1] > 0.0f);
    if (p.poseVisible) {
        p.poseVisible = BuildTitleForegroundPose(*p.skeleton, p.rest, p.chains, p.time, p.rise, p.aspect, p.fov);
        if (p.poseVisible) {
            p.model->UpdateSkinning();
            p.object->SetTranslate(p.framePosition);
            p.object->SetRotate(p.frameRotation);
            p.object->Update();
        }
    }
}

void TitleForegroundPresentation::ShowSettings() { if (impl_) impl_->settingsVisible = true; }
void TitleForegroundPresentation::DrawImGui() {
#ifdef USE_IMGUI
    if (!impl_ || !impl_->settingsVisible) return;
    if (ReepEngine::debugUiWorkspace::BeginPanel("タイトルの触手・調整", &impl_->settingsVisible)) {
        if (ImGui::Button("設定を保存")) gLayoutStatus = SaveTitleForegroundLayoutSettings(kLayoutPath) ? "保存しました。" : "保存できませんでした。";
        ImGui::SameLine();
        if (ImGui::Button("設定を読み込む")) gLayoutStatus = LoadTitleForegroundLayoutSettings(kLayoutPath) ? "読み込みました。" : "ファイルがないか読み込めませんでした。";
        ImGui::SameLine();
        if (ImGui::Button("初期値へ戻す")) SetTitleForegroundLayoutSettings({});
        auto settings = GetTitleForegroundLayoutSettings();
        bool edited = false;
        ImGui::TextWrapped("%s", gLayoutStatus);
        ImGui::TextWrapped("根元は下の雲へ隠し、左右端に配置します。狭い画面では横幅を補正します。調整後はロゴ・機体・開始文字の見え方を確認してください。");
        for (int side = 0; side < 2; ++side) {
            auto& s = settings.sides[side];
            ImGui::PushID(side);
            ImGui::SeparatorText(side == 0 ? "左の触手" : "右の触手");
            edited |= ImGui::SliderFloat("横位置(画面比)", &s.centerX, side == 0 ? .03f : .88f, side == 0 ? .12f : .97f);
            edited |= ImGui::SliderFloat("根元の高さ(画面下=1)", &s.rootY, 1.04f, 1.20f);
            edited |= ImGui::SliderFloat("高さ倍率", &s.height, .88f, 1.15f);
            edited |= ImGui::SliderFloat("横幅倍率", &s.width, .65f, 1.10f);
            edited |= ImGui::SliderFloat("向き・左右(rad)", &s.yaw, -1.2f, 1.2f);
            edited |= ImGui::SliderFloat("向き・傾き(rad)", &s.lean, -.06f, .06f);
            ImGui::PopID();
        }
        if (edited) SetTitleForegroundLayoutSettings(settings);
    }
    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

void TitleForegroundPresentation::DrawTentacles() {
    if (!impl_ || !impl_->poseVisible) return;
    auto& p = *impl_;
    p.model->DispatchComputeSkinning(p.objects->GetDxCommon()->GetCommandList());
    p.objects->CommonDrawSetting(ReepEngine::Object3dCommon::BlendMode::kNormal);
    p.object->Draw();
}

void TitleForegroundPresentation::DrawClouds() {
    if (!impl_) return;
    auto& p = *impl_;
    p.cloudPass->MarkGpuScene();
    if (p.cloud->GetParameters().color.w <= 0.0f) { p.cloudPass->RecordGpuSkipped(true); return; }
    auto bounds = p.cloudPass->BuildProjectedBounds(&p.cloudCamera, p.cloud.get());
    if (!bounds.isVisible || bounds.isPassSkipped) {
        p.cloudPass->RecordGpuSkipped(!p.cloudPass->IsEnabled() || p.cloudPass->GetForceMode() == ReepEngine::VolumetricCloudPass::ForceMode::kForceSkip);
        return;
    }
    if (p.departure < 0.0f) {
        // This translated box crosses the near plane, so the general AABB path
        // falls back to fullscreen. Its known top edge gives a tighter safe rect.
        const auto& volume = p.cloud->GetParameters();
        const float top = volume.center.y + volume.halfExtents.y - p.cloudCamera.GetTranslate().y;
        const float edge = 0.5f - top / (2.0f*kCloudFarFace*std::tan(p.fov*0.5f));
        const LONG firstRow = std::clamp(static_cast<LONG>(std::floor(edge*ReepEngine::WinApp::kClientHeight))-2,
            0L, static_cast<LONG>(ReepEngine::WinApp::kClientHeight-1));
        bounds.scissorRect = { 0, firstRow, ReepEngine::WinApp::kClientWidth, ReepEngine::WinApp::kClientHeight };
        bounds.useFullScreenScissor = false;
        bounds.scissorAreaRatio = 1.0f - static_cast<float>(firstRow)/ReepEngine::WinApp::kClientHeight;
    }
    auto* dx = p.objects->GetDxCommon();
    dx->TransitionDepthBuffer(D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    p.cloudPass->Render(&p.cloudCamera, p.cloud.get(), bounds);
    dx->TransitionDepthBuffer(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    const auto rtv = dx->GetRenderTextureRTV();
    const auto dsv = dx->GetDepthStencilView();
    dx->GetCommandList()->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
}
