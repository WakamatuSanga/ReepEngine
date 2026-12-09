#pragma once

namespace ReepEngine { class DirectXCommon; }
class GameScene;
namespace ReepEngine { class VolumetricCloudPass; }

struct GameSceneDebugGuiContext {
    GameScene* scene = nullptr;
};

class GameSceneDebugGui {
public:
    GameSceneDebugGui() = default;
    ~GameSceneDebugGui() = default;

    void Initialize(const GameSceneDebugGuiContext& context);
    void Initialize(GameScene* scene);
    void DrawImGui(ReepEngine::DirectXCommon* dxCommon, bool showDebugUi, ReepEngine::VolumetricCloudPass* volumetricCloudPass);

private:
    void ClearGameViewDebugState();
    void DrawGameViewImGui(ReepEngine::DirectXCommon* dxCommon);
    void DrawManagerDebugWindows(ReepEngine::DirectXCommon* dxCommon, ReepEngine::VolumetricCloudPass* volumetricCloudPass);
    void RefreshSkinningPreviewAfterEditorInput(bool refreshObjectTransform);
    enum class SceneTool { kSprite, kScene, kCamera, kCloud, kPost, kParticles, kObject, kVisibility, kSkinning };
    void DrawSceneToolContents(ReepEngine::DirectXCommon* dxCommon, ReepEngine::VolumetricCloudPass* volumetricCloudPass, SceneTool tool);

    GameScene* scene_ = nullptr;
};
