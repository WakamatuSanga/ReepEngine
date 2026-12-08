#pragma once

#include <cstdint>
#include <string>

class Camera;
class Player;
class PostEffectController;
class VolumetricCloudPass;

class BoostController {
public:
    enum class State {
        Idle,
        Boosting,
        Cooldown,
    };

    enum class InputKey {
        LeftShift,
        RightShift,
        B,
    };

public:
    BoostController();
    ~BoostController();

    void Initialize(VolumetricCloudPass* cloudPass);
    void Finalize();
    void BeginFrame(float unscaledDeltaTime, bool ordinaryGameplay, float realDeltaTime = -1.0f);
    float GetEvadeSweepFraction() const { return boostFrameFraction_; }
    float GetFrameAccelerationPower() const { return frameAccelerationPower_; }
    float GetAccelerationPower() const { return accelerationPower_; }
    void RefreshPresentation(float railAccelerationPower);
    void Cancel();
    void DrawImGui();
    void DrawEvadeSettingsImGui();

    void SetGameViewInputActive(bool isActive) { gameViewInputActive_ = isActive; }
    void SetCloudPass(VolumetricCloudPass* cloudPass) { cloudPass_ = cloudPass; }
    void SetPostEffectContext(Player* player, Camera* camera, PostEffectController* postEffectController);

    State GetState() const;
    bool IsBoosting() const { return GetState() == State::Boosting; }
    bool IsCoolingDown() const { return GetState() == State::Cooldown; }
    bool IsEvadeActive() const { return IsBoosting(); }
    float GetCooldownRemaining() const { return boostCooldownTimer_; }
    float GetCooldownDuration() const { return boostCooldown_; }
    float GetCurrentBoostPower() const { return currentBoostPower_; }
    float GetCurrentCloudBoostExtraSpeed() const { return currentCloudBoostExtraSpeed_; }
    float GetBoostGaugeRate() const;
    uint64_t GetBoostCount() const { return boostCount_; }

private:
    class Phase;
    bool PollBoostInput(bool canStart);
    void BeginBoost();
    void ResetBoost();
    void ClearActiveEffects();
    void PushMultiplierToCloud();
    void UpdateBoostPostEffect();
    bool ProjectPlayerToScreen(float& outX, float& outY) const;
    unsigned char ResolveInputKey() const;
    const char* GetStateName() const;
    const char* GetInputKeyName() const;
    static float SmoothStep(float value);
    static float Saturate(float value);

private:
    VolumetricCloudPass* cloudPass_ = nullptr;
    Player* player_ = nullptr;
    Camera* camera_ = nullptr;
    PostEffectController* postEffectController_ = nullptr;

    const Phase* phase_;
    InputKey boostInputKey_ = InputKey::LeftShift;
    bool enableBoost_ = true;
    bool gameViewInputActive_ = false;
    bool lastInputTriggered_ = false;
    bool lastCanBoost_ = false;

    float boostDuration_ = 0.20f;
    float boostCooldown_ = 3.0f;
    float boostTimer_ = 0.0f;
    float boostFrameFraction_ = 0.0f;
    float frameAccelerationPower_ = 0.0f;
    float accelerationPower_ = 0.0f;
    float boostCooldownTimer_ = 0.0f;
    float currentBoostPower_ = 0.0f;
    float maxCloudBoostExtraSpeed_ = 28.0f;
    float currentCloudBoostExtraSpeed_ = 0.0f;
    float lastBoostEffectCenterX_ = 0.5f;
    float lastBoostEffectCenterY_ = 0.5f;
    bool lastBoostEffectCenterValid_ = false;
    uint64_t boostCount_ = 0;
    std::string inputBlockedReason_ = "Not updated";
};
