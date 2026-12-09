#pragma once

// Title-only timings and path distances. No gameplay input or simulation.
class TitleLaunchSequence {
public:
    enum class Phase { kIdle, kAlign, kFly, kCover };
    static constexpr float kOrbitSeconds = 60.0f;
    static constexpr float kAlignSeconds = 0.45f;
    static constexpr float kFlySeconds = 0.8f;
    static constexpr float kInitialYaw = 0.70f;
    static constexpr float kFlightDistance = 36.0f;
    static constexpr float kTwoPi = 6.28318530718f;

    TitleLaunchSequence();
    void Start(float aircraftYaw);
    void Update(float deltaTime);
    Phase GetPhase() const;
    float GetAlignmentProgress() const;
    float GetFlightProgress() const;
    float GetFlightDistance() const;

    float yaw_ = kInitialYaw;
private:
    class LaunchState;
    const LaunchState* state_;

    float elapsed_ = 0.0f;
    float startYaw_ = 0.0f;
    float turnAngle_ = 0.0f;
    float alignDuration_ = kAlignSeconds;
};
