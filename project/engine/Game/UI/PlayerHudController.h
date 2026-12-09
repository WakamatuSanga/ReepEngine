#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
class BoostController;
class PlayerBulletManager;
class PlayerDamageFeedbackController;
class PlayerDeathSequenceController;
class StageCombatState;
class StageStartSequenceController;
class EnemyWaveManager;
class RailShooterCameraRig;
namespace ReepEngine {
class Sprite;
class SpriteCommon;
}

// Read-only presentation. Score, ammunition, HP, progress and cooldown stay with their owners.
class PlayerHudController {
public:
    PlayerHudController();
    ~PlayerHudController();
    void Initialize(ReepEngine::SpriteCommon*, PlayerDamageFeedbackController*, PlayerBulletManager*, BoostController*);
    void BindState(StageCombatState*, EnemyWaveManager*, RailShooterCameraRig*);
    void SetStartSequence(const StageStartSequenceController* sequence) { sequence_ = sequence; }
    void SetDeathSequence(const PlayerDeathSequenceController* sequence) { death_ = sequence; }
    void Finalize();
    void Reset();
    void SetMidbossHealthRate(float rate) { midbossHealthRate_ = rate; }
    void SetGameModeActive(bool active) { gameMode_ = active; }
    void ReplayEntrance();
    void Update(float unscaledDeltaTime);
    void Draw();
    void DrawInRect(float left, float top, float width, float height);
    void DrawImGui();
private:
    struct Part { uint32_t texture = 0; ReepEngine::Vector2 position{}; ReepEngine::Vector2 size{}; };
    void DrawPart(const std::string&, int group, float alpha, float fill = 1.0f);
    void DrawItem(uint32_t texture, ReepEngine::Vector2 position, ReepEngine::Vector2 size, int group, float alpha,
        ReepEngine::Vector2 uvOrigin = {}, ReepEngine::Vector2 uvSize = {}, bool frame = false, float rotation = 0.0f,
        const ReepEngine::Vector3& tint = {1.0f, 1.0f, 1.0f});
    void DrawOvertakeCue();
    void DrawNumber(const std::string&, ReepEngine::Vector2 baseline, bool smallDigits, int group, bool right = false);
    void DrawGroup(int group);
    void DrawSystemErrors(int group);
    ReepEngine::Vector2 Map(ReepEngine::Vector2 position, int group) const;
    ReepEngine::SpriteCommon* sprites_ = nullptr;
    PlayerDamageFeedbackController* damage_ = nullptr;
    PlayerBulletManager* bullets_ = nullptr;
    BoostController* boost_ = nullptr;
    StageCombatState* combat_ = nullptr;
    EnemyWaveManager* waves_ = nullptr;
    RailShooterCameraRig* rig_ = nullptr;
    const StageStartSequenceController* sequence_ = nullptr;
    const PlayerDeathSequenceController* death_ = nullptr;
    std::unordered_map<std::string, Part> parts_;
    // Every submitted draw owns its constants/vertices until the existing frame fence.
    std::array<std::unique_ptr<ReepEngine::Sprite>, 96> pool_;
    size_t used_ = 0;
    uint32_t framesTexture_ = 0;
    uint32_t whiteTexture_ = 0;
    uint32_t errorTexture_ = 0;
    uint32_t cautionArrowTexture_ = 0;
    uint32_t rearTurretChargeTexture_ = 0;
    ReepEngine::Vector2 rearTurretChargeTextureSize_{};
    ReepEngine::Vector2 errorTextureSize_{};
    int errorCount_ = 24;
    float errorTextScale_ = 1;
    float errorBlinkSpeed_ = 5;
    float errorJitter_ = 6;
    float errorAlpha_ = 1;
    ReepEngine::Vector3 errorColor_{1, .14f, .07f};
    bool enabled_ = true;
    bool reducedMotion_ = false;
    bool gameMode_ = true;
    float panelScale_ = 1.0f;
    float frameAlpha_ = 1.0f;
    float textAlpha_ = 1.0f;
    float midbossHealthRate_ = -1.0f;
    std::optional<float> entranceReplayElapsed_;
    float topReveal_ = 0;
    float bottomReveal_ = 0;
    float ammoPulse_ = 0;
    int previousAmmo_ = 5;
    float left_ = 0, top_ = 0, width_ = 1280, height_ = 720, scale_ = 1;
    float groupAlpha_ = 1;
    float jitter_ = 0;
};
