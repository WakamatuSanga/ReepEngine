#pragma once
#include "Engine/Math/Matrix4x4.h"

#include <memory>

namespace ReepEngine { class Camera; }
class EnemyManager;
class Player;
namespace ReepEngine {
class Sprite;
class SpriteCommon;
}

class ScreenSpaceFakeShadowPass {
public:
    enum class ShadowMode {
        kOff,
        kBlob,
        kScreenSpaceSilhouette,
        kDebugArtifactPreview,
    };

    enum class TargetMode {
        kPlayer,
        kEnemy,
        kBoth,
    };

    ScreenSpaceFakeShadowPass();
    ~ScreenSpaceFakeShadowPass();

    void Initialize(ReepEngine::SpriteCommon* spriteCommon);
    void SetTargets(const Player* player, const EnemyManager* enemyManager);
    void SetRenderTargetSize(float width, float height);
    void SetDebugMode(bool isDebugMode);
    void Draw(const ReepEngine::Camera* camera);
    void DrawImGui();

    bool IsEnabled() const { return enabled_; }

private:
    struct ProjectedShadow {
        ReepEngine::Vector2 center{};
        float alpha = 0.0f;
        bool visible = false;
    };

    ProjectedShadow ProjectWorldPosition(const ReepEngine::Camera* camera, const ReepEngine::Vector3& worldPosition) const;
    void DrawBlob(const ProjectedShadow& projected, float targetScale);
    void DrawTargetShadow(const ReepEngine::Camera* camera, const ReepEngine::Vector3& worldPosition, float targetScale);
    const char* GetModeName() const;
    const char* GetTargetName() const;

    ReepEngine::SpriteCommon* spriteCommon_ = nullptr;
    const Player* player_ = nullptr;
    const EnemyManager* enemyManager_ = nullptr;
    std::unique_ptr<ReepEngine::Sprite> blobSprite_;

    bool enabled_ = true;
    bool useGameModeOnly_ = false;
    bool fadeNearScreenEdge_ = true;
    bool showShadowDebug_ = false;
    bool isDebugMode_ = true;
    ShadowMode shadowMode_ = ShadowMode::kBlob;
    TargetMode targetMode_ = TargetMode::kPlayer;
    ReepEngine::Vector2 renderTargetSize_{ 1280.0f, 720.0f };
    ReepEngine::Vector2 shadowOffset_{ 22.0f, 28.0f };
    ReepEngine::Vector2 shadowBaseSize_{ 150.0f, 58.0f };
    ReepEngine::Vector4 shadowColor_{ 0.02f, 0.04f, 0.08f, 0.38f };
    float shadowScale_ = 1.0f;
    float enemyShadowScale_ = 0.82f;
    float shadowAlpha_ = 0.55f;
    float shadowSoftness_ = 0.65f;
    float edgeFadePixels_ = 110.0f;
    int visibleShadowCount_ = 0;
    int clippedShadowCount_ = 0;
    ReepEngine::Vector2 lastPlayerShadowPosition_{};
    float lastPlayerShadowAlpha_ = 0.0f;
    const char* lastReason_ = "Not drawn yet";
};
