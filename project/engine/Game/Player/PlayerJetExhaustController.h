#pragma once

#include "Engine/Math/Matrix4x4.h"

#include <cstdint>
#include <memory>
#include <string>

class BoostController;
namespace ReepEngine {
class Camera;
class DirectXCommon;
class GpuParticleSystem;
class Model;
class Object3d;
class Object3dCommon;
}
class Player;
class PlayerJetExhaustBeamCore;
namespace ReepEngine { class SrvManager; }

class PlayerJetExhaustController {
public:
    PlayerJetExhaustController();
    ~PlayerJetExhaustController();

    bool Initialize(
        ReepEngine::Object3dCommon* object3dCommon,
        ReepEngine::Camera* camera,
        Player* player,
        BoostController* boostController,
        ReepEngine::DirectXCommon* dxCommon,
        ReepEngine::SrvManager* srvManager);
    void Finalize();
    void Update(float deltaTime);
    // Display-only callers may initialize with a null Player; no gameplay input is used.
    void UpdateDisplay(float deltaTime, const ReepEngine::Transform& transform, float referenceModelScale,
        float displayBoost = 0.0f, float opacity = 1.0f, bool nozzleLocalParticles = false);
    void SetDisplayCamera(ReepEngine::Camera* camera) { if (!player_) camera_ = camera; }
    // Reset only this exhaust's particles and beam geometry at a hidden relocation.
    void ResetDisplayState();
    struct DisplayBounds { float backwardReach; float radialReach; };
    DisplayBounds GetUnboostedDisplayBounds() const;
    void Draw();
    void DrawAfterCloud();
    void DrawImGui();

    void SetPlayerAlive(bool isAlive) { isPlayerAlive_ = isAlive; }
    void SetDebugVisualsEnabled(bool isEnabled) { debugVisualsEnabled_ = isEnabled; }

private:
    void UpdateVisualPose(float deltaTime, const ReepEngine::Vector3& position, const ReepEngine::Vector3& rotation,
        const ReepEngine::Vector3& forward, const ReepEngine::Vector3& nozzleScale, float boostPower);
    bool LoadPreset();
    void ApplyRuntimeSettings(float deltaTime);
    void UpdateDebugObjects();
    void EnsureDebugObjects();
    void ResetToRecommendedSettings();
    void ApplyCurrentTunedPreset();
    void ApplyLightweightPreset();
    void NormalizeFlameRanges();
    float LimitEmissionRateForFrame(float emissionRate, uint32_t maxEmitPerFrame, float deltaTime) const;
    void DrawLayer(bool afterCloudLayer);

    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    Player* player_ = nullptr;
    BoostController* boostController_ = nullptr;
    ReepEngine::DirectXCommon* dxCommon_ = nullptr;
    ReepEngine::SrvManager* srvManager_ = nullptr;

    std::unique_ptr<ReepEngine::GpuParticleSystem> particleSystem_;
    std::unique_ptr<PlayerJetExhaustBeamCore> beamCore_;
    std::unique_ptr<ReepEngine::Object3d> nozzleDebugObject_;
    std::unique_ptr<ReepEngine::Object3d> directionDebugObject_;
    ReepEngine::Model* nozzleDebugModel_ = nullptr;
    ReepEngine::Model* directionDebugModel_ = nullptr;

    std::string presetPath_ = "resources/effects/gpu/player_jet_exhaust.json";
    std::string loadStatus_ = "Not initialized";

    bool enableJetExhaust_ = true;
    bool hideWhenPlayerDead_ = true;
    bool isPlayerAlive_ = true;
    bool showDebugVisuals_ = false;
    bool debugVisualsEnabled_ = false;
    bool invertExhaustDirection_ = false;
    bool affectedByRailFlow_ = false;
    bool drawAfterCloud_ = true;
    bool showAfterCloudLayerDebug_ = false;
    bool generateUnusedList_ = true;
    bool useDeadList_ = true;
    bool autoReuseDeadParticles_ = true;
    bool autoReadbackPoolCounters_ = false;
    bool showPoolWarning_ = true;

    uint32_t maxActiveExhaustParticles_ = 1024;
    uint32_t maxEmitPerFrame_ = 64;
    uint32_t maxOuterEmitPerFrame_ = 64;
    uint32_t maxCoreEmitPerFrame_ = 16;

    float currentCoreSpawnRate_ = 0.0f;
    float currentOuterSpawnRate_ = 0.0f;

    float nozzleBackOffset_ = 0.22f;
    float nozzleUpOffset_ = -0.02f;
    float nozzleSideOffset_ = 0.0f;
    float coneAngleDegrees_ = 10.1f;
    float emitterConeHeight_ = 0.160f;
    float spawnRate_ = 260.0f;
    float outerSpawnRate_ = 2003.0f;
    float exhaustSpeed_ = 12.0f;
    float outerExhaustSpeed_ = 3.8f;
    float lifeTimeMin_ = 0.16f;
    float lifeTimeMax_ = 0.28f;
    float outerLifeTimeMin_ = 0.010f;
    float outerLifeTimeMax_ = 0.390f;
    float coreStartSize_ = 0.055f;
    float coreEndSize_ = 0.020f;
    float outerStartSize_ = 0.032f;
    float outerEndSize_ = 0.18f;
    float brightness_ = 1.21f;
    float boostLengthMultiplier_ = 1.8f;
    float boostSpeedMultiplier_ = 1.65f;
    float boostSpawnRateMultiplier_ = 1.75f;
    float boostBrightnessMultiplier_ = 1.55f;
    float boostSmoothSpeed_ = 12.0f;
    float railFlowScale_ = 0.0f;
    float debugDirectionLength_ = 0.9f;
    float afterCloudAlphaScale_ = 1.00f;
    float afterCloudBrightnessScale_ = 0.69f;
    float outerParticleScale_ = 2.00f;
    float outerParticleAlphaScale_ = 0.38f;

    float smoothedBoostPower_ = 0.0f;
    float displayOpacity_ = 1.0f;
    bool displayLocalParticles_ = false;
    float currentLengthMultiplier_ = 1.0f;
    float currentSpeedMultiplier_ = 1.0f;
    float currentSpawnRateMultiplier_ = 1.0f;
    float currentBrightness_ = 1.0f;
    uint64_t updateCount_ = 0;
    ReepEngine::Vector3 currentNozzlePosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 currentExhaustDirection_{ 0.0f, 0.0f, -1.0f };
};



