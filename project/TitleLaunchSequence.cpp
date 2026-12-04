#include "TitleLaunchSequence.h"

#include <algorithm>
#include <cmath>

// タイトルの出撃演出を、待機・向き調整・飛行・雲による画面切替に分ける。
class TitleLaunchSequence::LaunchState {
public:
    explicit LaunchState(Phase phase) : phase_(phase) {}
    virtual ~LaunchState() = default;

    Phase GetPhase() const { return phase_; }
    virtual const LaunchState& Start(TitleLaunchSequence&, float) const { return *this; }
    virtual const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const = 0;

    static const LaunchState& For(Phase phase);

private:
    class Idle;
    class Align;
    class Fly;
    class Cover;
    Phase phase_;
};

class TitleLaunchSequence::LaunchState::Idle final : public LaunchState {
public:
    Idle() : LaunchState(Phase::Idle) {}

    const LaunchState& Start(TitleLaunchSequence& sequence, float aircraftYaw) const override {
        sequence.elapsed_ = 0.0f;
        sequence.startYaw = sequence.yaw;
        sequence.turnAngle = std::remainder(aircraftYaw - sequence.startYaw, kTwoPi);
        sequence.alignDuration = kAlignSeconds;
        return For(Phase::Align);
    }

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.yaw = std::remainder(sequence.yaw + kTwoPi * deltaTime / kOrbitSeconds, kTwoPi);
        return *this;
    }
};

class TitleLaunchSequence::LaunchState::Align final : public LaunchState {
public:
    Align() : LaunchState(Phase::Align) {}

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.elapsed_ += deltaTime;
        const float t = sequence.GetAlignmentProgress();
        // Keep the orbit's angular velocity at entry and reach the nearest rear heading.
        sequence.yaw = sequence.startYaw + sequence.turnAngle * t * t * (3.0f - 2.0f * t) +
            (kTwoPi / kOrbitSeconds) * sequence.alignDuration * t * (1.0f - t) * (1.0f - t);
        if (sequence.elapsed_ >= sequence.alignDuration) {
            sequence.yaw = sequence.startYaw + sequence.turnAngle;
            sequence.elapsed_ = 0.0f;
            return For(Phase::Fly);
        }
        return *this;
    }
};

class TitleLaunchSequence::LaunchState::Fly final : public LaunchState {
public:
    Fly() : LaunchState(Phase::Fly) {}

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.elapsed_ += deltaTime;
        return sequence.elapsed_ >= kFlySeconds ? For(Phase::Cover) : *this;
    }
};

class TitleLaunchSequence::LaunchState::Cover final : public LaunchState {
public:
    Cover() : LaunchState(Phase::Cover) {}

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.elapsed_ += deltaTime;
        return *this;
    }
};

const TitleLaunchSequence::LaunchState& TitleLaunchSequence::LaunchState::For(Phase phase) {
    static const Idle idle;
    static const Align align;
    static const Fly fly;
    static const Cover cover;
    switch (phase) {
    case Phase::Idle: return idle;
    case Phase::Align: return align;
    case Phase::Fly: return fly;
    case Phase::Cover: return cover;
    }
    return idle;
}

TitleLaunchSequence::TitleLaunchSequence() : state_(&LaunchState::For(Phase::Idle)) {}

void TitleLaunchSequence::Start(float aircraftYaw) {
    state_ = &state_->Start(*this, aircraftYaw);
}

void TitleLaunchSequence::Update(float deltaTime) {
    state_ = &state_->Update(*this, (std::max)(0.0f, deltaTime));
}

TitleLaunchSequence::Phase TitleLaunchSequence::GetPhase() const { return state_->GetPhase(); }

float TitleLaunchSequence::GetAlignmentProgress() const {
    const auto phase = GetPhase();
    if (phase == Phase::Idle) return 0.0f;
    return phase == Phase::Align ? std::clamp(elapsed_ / alignDuration, 0.0f, 1.0f) : 1.0f;
}

float TitleLaunchSequence::GetFlightProgress() const {
    const auto phase = GetPhase();
    return phase == Phase::Fly || phase == Phase::Cover ? std::clamp(elapsed_ / kFlySeconds, 0.0f, 1.0f) : 0.0f;
}

float TitleLaunchSequence::GetFlightDistance() const {
    const auto phase = GetPhase();
    if (phase != Phase::Fly && phase != Phase::Cover) return 0.0f;
    const float t = elapsed_ / kFlySeconds;
    // Accelerate from rest, then continue at the final speed under cloud cover.
    return kFlightDistance * (t <= 1.0f ? t * t : 1.0f + 2.0f * (t - 1.0f));
}
