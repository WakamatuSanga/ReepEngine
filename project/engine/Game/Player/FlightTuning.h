#pragma once

// Gameplay-only settings. Missing JSON members retain these defaults.
struct FlightTuning {
    // 自機の両脇に雲や敵機の動きを見渡せる余白を確保する初期距離。
    float cameraDistance = 2.00f;
    float viewExpansion = 1.28f;
    float cameraRoll = 0.052f;
    float cameraPitch = 0.010f;
    float cameraInputDelay = 0.060f;
    float cameraRollTime = 0.120f;
    float cameraPitchTime = 0.18f;
    float bank = 0.30f;
    float bankTime = 0.07f;
    float windRate = 70.0f;
    float windSpeed = 28.0f;
    float windLength = 0.75f;
    float windWidth = 0.025f;
    float windAlpha = 0.70f;
    float windBoost = 1.65f;
    float rollDuration = 0.30f;
    float ghostLifetime = 0.135f;
    float ghostAlpha = 0.27f;
    float boostDuration = 3.80f;
    float boostRampSeconds = 0.18f;
    float boostCooldown = 3.0f;
    float vignette = 0.48f;
    // 前進速度の引き上げに合わせ、通常飛行で横を流れる雲の速さを上げる。
    float cloudSpeed = 68.0f;
    float defeatAmplitude = 0.60f;
    float defeatDuration = 0.28f;
    float cancelAmplitude = 0.30f;
    float cancelDuration = 0.18f;
    float explosionAmplitude = 0.5f;
    float explosionDuration = 0.20f;
    float shakeLimit = 0.65f;

    static const FlightTuning& Get();
    static void LoadOnce();
    static void DrawImGui();
    static void DrawBoostCooldownImGui();
    static bool Load(const char* path);
    static bool Save(const char* path);
};
