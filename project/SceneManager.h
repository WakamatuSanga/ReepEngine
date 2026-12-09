#pragma once
#include <memory>
#include <string>
namespace ReepEngine { class IScene; }
class TitleCloudTransition;
class ParticleContestDemo;

// シーンを管理するクラス
class SceneManager {
    friend struct std::default_delete<SceneManager>;

    class ConstructionKey {
        friend class SceneManager;
        ConstructionKey() = default;
    };

public:
    explicit SceneManager(ConstructionKey);
    static SceneManager* GetInstance();

    void Update();
    void Draw();
    void Finalize();
    void DrawTransitionOverlay();
    void OnFramePresented();
    void ChangeSceneWithTitleClouds(std::unique_ptr<ReepEngine::IScene> newScene);
    void PreloadTitleCloudTransition();
    void ShowTitleCloudTransitionSettings();
    const std::string& GetLastPreparationError() const { return lastPreparationError_; }
    ParticleContestDemo& GetParticleContestDemo() { return *particleContestDemo_; }

    // 次のシーンを予約する (unique_ptrで所有権ごと受け取る)
    void ChangeScene(std::unique_ptr<ReepEngine::IScene> newScene);

    bool BlocksDebugUiForNextUpdate() const;
    bool UsesFullscreenScenePresentationForNextUpdate() const;

private:
    ~SceneManager();
    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

private:
    static std::unique_ptr<SceneManager> sInstance;

    std::unique_ptr<ReepEngine::IScene> currentScene_; // 現在のシーン
    std::unique_ptr<ReepEngine::IScene> nextScene_;    // 次のシーン(切り替え予約用)
    std::unique_ptr<ReepEngine::IScene> transitionScene_;
    std::unique_ptr<TitleCloudTransition> titleTransition_;
    std::unique_ptr<ParticleContestDemo> particleContestDemo_;
    bool testTransition_ = false;
    bool presentationRevealPending_ = false;
    std::unique_ptr<ReepEngine::IScene> failedPreparationScene_;
    std::string lastPreparationError_;
    bool IsTitleTransitionActive() const;
    void UpdateParticleContestDemo();
};
