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
    Idle() : LaunchState(Phase::kIdle) {}

    const LaunchState& Start(TitleLaunchSequence& sequence, float aircraftYaw) const override {
        sequence.elapsed_ = 0.0f;
        sequence.startYaw_ = sequence.yaw_;
        sequence.turnAngle_ = std::remainder(aircraftYaw - sequence.startYaw_, kTwoPi);
        sequence.alignDuration_ = kAlignSeconds;
        return For(Phase::kAlign);
    }

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.yaw_ = std::remainder(sequence.yaw_ + kTwoPi * deltaTime / kOrbitSeconds, kTwoPi);
        return *this;
    }
};

class TitleLaunchSequence::LaunchState::Align final : public LaunchState {
public:
    Align() : LaunchState(Phase::kAlign) {}

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.elapsed_ += deltaTime;
        const float t = sequence.GetAlignmentProgress();
        // Keep the orbit's angular velocity at entry and reach the nearest rear heading.
        sequence.yaw_ = sequence.startYaw_ + sequence.turnAngle_ * t * t * (3.0f - 2.0f * t) +
            (kTwoPi / kOrbitSeconds) * sequence.alignDuration_ * t * (1.0f - t) * (1.0f - t);
        if (sequence.elapsed_ >= sequence.alignDuration_) {
            sequence.yaw_ = sequence.startYaw_ + sequence.turnAngle_;
            sequence.elapsed_ = 0.0f;
            return For(Phase::kFly);
        }
        return *this;
    }
};

class TitleLaunchSequence::LaunchState::Fly final : public LaunchState {
public:
    Fly() : LaunchState(Phase::kFly) {}

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.elapsed_ += deltaTime;
        return sequence.elapsed_ >= kFlySeconds ? For(Phase::kCover) : *this;
    }
};

class TitleLaunchSequence::LaunchState::Cover final : public LaunchState {
public:
    Cover() : LaunchState(Phase::kCover) {}

    const LaunchState& Update(TitleLaunchSequence& sequence, float deltaTime) const override {
        sequence.elapsed_ += deltaTime;
        return *this;
    }
};

const TitleLaunchSequence::LaunchState& TitleLaunchSequence::LaunchState::For(Phase phase) {
    static const Idle kIdle;
    static const Align kAlign;
    static const Fly kFly;
    static const Cover kCover;
    switch (phase) {
    case Phase::kIdle: return kIdle;
    case Phase::kAlign: return kAlign;
    case Phase::kFly: return kFly;
    case Phase::kCover: return kCover;
    }
    return kIdle;
}

TitleLaunchSequence::TitleLaunchSequence() : state_(&LaunchState::For(Phase::kIdle)) {}

void TitleLaunchSequence::Start(float aircraftYaw) {
    state_ = &state_->Start(*this, aircraftYaw);
}

void TitleLaunchSequence::Update(float deltaTime) {
    state_ = &state_->Update(*this, (std::max)(0.0f, deltaTime));
}

TitleLaunchSequence::Phase TitleLaunchSequence::GetPhase() const { return state_->GetPhase(); }

float TitleLaunchSequence::GetAlignmentProgress() const {
    const auto phase = GetPhase();
    if (phase == Phase::kIdle) return 0.0f;
    return phase == Phase::kAlign ? std::clamp(elapsed_ / alignDuration_, 0.0f, 1.0f) : 1.0f;
}

float TitleLaunchSequence::GetFlightProgress() const {
    const auto phase = GetPhase();
    return phase == Phase::kFly || phase == Phase::kCover ? std::clamp(elapsed_ / kFlySeconds, 0.0f, 1.0f) : 0.0f;
}

float TitleLaunchSequence::GetFlightDistance() const {
    const auto phase = GetPhase();
    if (phase != Phase::kFly && phase != Phase::kCover) return 0.0f;
    const float t = elapsed_ / kFlySeconds;
    // Accelerate from rest, then continue at the final speed under cloud cover.
    return kFlightDistance * (t <= 1.0f ? t * t : 1.0f + 2.0f * (t - 1.0f));
}
