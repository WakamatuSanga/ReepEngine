#pragma once

#include "Engine/Math/Matrix4x4.h"

#include <cstdint>
#include <memory>

class AimCorridorVisualRenderer;
namespace ReepEngine {
class Camera;
class DirectXCommon;
}

class AimCorridorTargetMarkerRenderer {
public:
    AimCorridorTargetMarkerRenderer();
    ~AimCorridorTargetMarkerRenderer();

    bool Initialize(ReepEngine::DirectXCommon* dxCommon, ReepEngine::Camera* camera);
    void Finalize();
    void Reset();
    void Update(
        float unscaledDeltaTime,
        bool targetVisible,
        const ReepEngine::Vector3& targetWorldPosition,
        const ReepEngine::Vector2& targetScreenRadius,
        float cameraDepth);
    void Draw();
    void DrawImGuiSection();

    bool IsEnabled() const { return enabled_; }
    float GetCurrentPixelSize() const { return currentPixelSize_; }
    float GetCurrentAlpha() const { return currentAlpha_; }
    uint32_t GetLastDrawCount() const { return lastDrawCount_; }

private:
    ReepEngine::DirectXCommon* dxCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    std::unique_ptr<AimCorridorVisualRenderer> renderer_;

    ReepEngine::Vector3 centerWorld_{};
    ReepEngine::Vector3 cameraRight_{ 1.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 cameraUp_{ 0.0f, 1.0f, 0.0f };
    float worldWidth_ = 0.0f;
    float worldHeight_ = 0.0f;
    float currentPixelSize_ = 0.0f;
    float currentAlpha_ = 0.0f;
    float pulsePhase_ = 0.0f;
    float rotation_ = 0.0f;

    float markerScale_ = 1.30f;
    float minimumPixelSize_ = 80.0f;
    float maximumPixelSize_ = 220.0f;
    float fallbackPixelSize_ = 110.0f;
    float baseAlpha_ = 0.82f;
    float coreIntensity_ = 1.05f;
    float glowIntensity_ = 0.45f;
    float glowAlpha_ = 0.24f;
    float pulseRate_ = 2.0f;
    float pulseAmount_ = 0.04f;
    float fadeInTime_ = 0.10f;

    bool initialized_ = false;
    bool enabled_ = true;
    bool drawable_ = false;
    uint32_t lastDrawCount_ = 0;
};
