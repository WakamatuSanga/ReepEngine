#include "MyGame.h"
#include "Engine/Audio/Audio.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Core/FrameTimer.h"
#include "Engine/Core/GpuTimestampProfiler.h"
#include "Engine/Core/ImGuiManager.h"
#include "Engine/Core/SrvManager.h"
#include "Engine/Core/WinApp.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Engine/Graphics/Model/ModelManager.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Particle/ParticleManager.h"
#include "Engine/Graphics/Skybox/SkyboxCommon.h"
#include "Engine/Graphics/Sprite/SpriteCommon.h"
#include "Engine/Graphics/Texture/TextureManager.h"
#include "Engine/Input/Input.h"
#include "SceneManager.h"
#include "TitleScene.h"

std::unique_ptr<MyGame> MyGame::instance_ = nullptr;

MyGame::MyGame(ConstructionKey) {}
MyGame::~MyGame() = default;

MyGame* MyGame::GetInstance() {
    if (!instance_) {
        instance_ = std::make_unique<MyGame>(ConstructionKey{});
    }
    return instance_.get();
}

void MyGame::Initialize() {
    winApp_ = std::make_unique<WinApp>();
    winApp_->Initialize();
#ifndef USE_IMGUI
    winApp_->SetFullscreen(true);
#endif

    dxCommon_ = std::make_unique<DirectXCommon>();
    dxCommon_->Initialize(winApp_.get());

    srvManager_ = SrvManager::GetInstance();
    if (!srvManager_->Initialize(dxCommon_.get()) || !dxCommon_->CreateRenderTexture(srvManager_)) {
        throw SrvDescriptorUnavailable("Shared SRV heap cannot initialize the render targets");
    }

    imguiManager_ = std::make_unique<ImGuiManager>();
    imguiManager_->Initialize(winApp_.get(), dxCommon_.get());

    texManager_ = TextureManager::GetInstance();
    texManager_->Initialize(dxCommon_.get(), srvManager_);

    spriteCommon_ = std::make_unique<SpriteCommon>();
    spriteCommon_->Initialize(dxCommon_.get());

    object3dCommon_ = std::make_unique<Object3dCommon>();
    object3dCommon_->Initialize(dxCommon_.get());

    skyboxCommon_ = std::make_unique<SkyboxCommon>();
    skyboxCommon_->Initialize(dxCommon_.get());

    volumetricCloudPass_ = std::make_unique<VolumetricCloudPass>();
    volumetricCloudPass_->Initialize(dxCommon_.get(), srvManager_);

    modelManager_ = ModelManager::GetInstance();
    modelManager_->Initialize(dxCommon_.get());

    input_ = std::make_unique<Input>();
    input_->Initialize(winApp_.get());

    particleManager_ = ParticleManager::GetInstance();
    particleManager_->Initialize(dxCommon_.get(), srvManager_);

    audio_ = Audio::GetInstance();
    audio_->Initialize();

    // 事前ロード
    modelManager_->LoadModel("resources/obj/fence/fence.obj");
    modelManager_->LoadModel("resources/obj/sphere/sphere.obj");
    texManager_->LoadTexture("resources/obj/fence/fence.png");
    texManager_->LoadTexture("resources/obj/axis/uvChecker.png");
    texManager_->LoadTexture("resources/postEffect/noise0.png");
    texManager_->LoadTexture("resources/postEffect/noise1.png");
    dxCommon_->SetDissolveNoiseTextureIndex(
        texManager_->GetTextureIndexByFilePath("resources/postEffect/noise0.png"));
    audio_->LoadAudio("resources/sounds/Alarm01.mp3");

    SceneManager::GetInstance()->ChangeScene(std::make_unique<TitleScene>());
}

void MyGame::Finalize() {
    SceneManager::GetInstance()->Finalize();
    if (dxCommon_) dxCommon_->Finalize();

    if (texManager_) texManager_->ReleaseIntermediateResources();
    if (particleManager_) particleManager_->Finalize();
    if (imguiManager_) imguiManager_->Finalize();
    if (texManager_) texManager_->Finalize();
    if (modelManager_) modelManager_->Finalize();

    if (audio_) {
        audio_->Finalize();
    }
}

void MyGame::Run() {
    while (true) {
        {
            // This lies before the next BeginFrame, so it belongs to the
            // frame interval that is about to finish.
            FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::MessagesMs);
            if (winApp_->ProcessMessage()) break;
        }
        Update();
        Draw();
    }
}

void MyGame::Update() {
    FrameTimer::GetInstance().BeginFrame();
    // Update also records particle/other GPU compute work on the DIRECT list.
    // Start before it; the timestamp executes on GPU only after submission.
    dxCommon_->GetGpuProfiler().BeginFrame(dxCommon_->GetCommandList(),
        dxCommon_->GetRenderTextureWidth(), dxCommon_->GetRenderTextureHeight());
    FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::GameUpdateMs);
    imguiManager_->Begin();
    input_->Update();
    SceneManager::GetInstance()->Update();
    imguiManager_->End();
}

void MyGame::Draw() {
    {
        FrameTimer::BulletScope measurement(FrameTimer::BulletMetric::RenderCommandsMs);
        dxCommon_->PreDraw();
        srvManager_->PreDraw();
        SceneManager::GetInstance()->Draw();
        dxCommon_->PrepareSwapChainForImGui();
        dxCommon_->CopyRenderTextureToSwapChain();
        dxCommon_->PrepareRenderTextureForImGui();
        imguiManager_->Draw();
        SceneManager::GetInstance()->DrawTransitionOverlay();
        dxCommon_->RestoreRenderTextureAfterImGui();
    }
    dxCommon_->PostDraw();
    SceneManager::GetInstance()->OnFramePresented();
}
