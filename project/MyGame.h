#pragma once

#include <memory>

namespace ReepEngine {
class Audio;
class DirectXCommon;
class ImGuiManager;
class Input;
class ModelManager;
class Object3dCommon;
class ParticleManager;
class SkyboxCommon;
class SpriteCommon;
class SrvManager;
class TextureManager;
class VolumetricCloudPass;
class WinApp;
}

// ゲームエンジン全体を管理するクラス（シングルトン化）
class MyGame {
    friend struct std::default_delete<MyGame>;

    class ConstructionKey {
        friend class MyGame;
        ConstructionKey() = default;
    };

public:
    explicit MyGame(ConstructionKey);
    static MyGame* GetInstance();

    // 初期化、実行、終了
    void Initialize();
    void Finalize();
    void Run();

    // 各シーンから基盤システムへアクセスするためのゲッター
    ReepEngine::Input* GetInput() const { return input_.get(); } // .get()で生ポインタを返す
    ReepEngine::WinApp* GetWinApp() const { return winApp_.get(); }
    ReepEngine::DirectXCommon* GetDxCommon() const { return dxCommon_.get(); }
    ReepEngine::Object3dCommon* GetObject3dCommon() const { return object3dCommon_.get(); }
    ReepEngine::SkyboxCommon* GetSkyboxCommon() const { return skyboxCommon_.get(); }
    ReepEngine::SpriteCommon* GetSpriteCommon() const { return spriteCommon_.get(); }
    ReepEngine::VolumetricCloudPass* GetVolumetricCloudPass() const { return volumetricCloudPass_.get(); }

private:
    ~MyGame();
    MyGame(const MyGame&) = delete;
    MyGame& operator=(const MyGame&) = delete;

    // シングルトンインスタンスも unique_ptr で管理して自動解放
    static std::unique_ptr<MyGame> sInstance;

    // 毎フレームの更新と描画
    void Update();
    void Draw();

private:
    // --- 基盤システム (所有権を持つため unique_ptr) ---
    std::unique_ptr<ReepEngine::WinApp> winApp_;
    std::unique_ptr<ReepEngine::DirectXCommon> dxCommon_;
    std::unique_ptr<ReepEngine::ImGuiManager> imguiManager_;
    std::unique_ptr<ReepEngine::SpriteCommon> spriteCommon_;
    std::unique_ptr<ReepEngine::Object3dCommon> object3dCommon_;
    std::unique_ptr<ReepEngine::SkyboxCommon> skyboxCommon_;
    std::unique_ptr<ReepEngine::VolumetricCloudPass> volumetricCloudPass_;
    std::unique_ptr<ReepEngine::Input> input_;

    // --- マネージャーへの参照 (所有権を持たないため 生ポインタ でOK) ---
    ReepEngine::SrvManager* srvManager_ = nullptr;
    ReepEngine::TextureManager* texManager_ = nullptr;
    ReepEngine::ModelManager* modelManager_ = nullptr;
    ReepEngine::ParticleManager* particleManager_ = nullptr;
    ReepEngine::Audio* audio_ = nullptr;
};
