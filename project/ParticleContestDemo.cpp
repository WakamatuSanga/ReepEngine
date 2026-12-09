#include "ParticleContestDemo.h"
#include "Engine/Utility/Logger.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr int kNormalDefeats = 3;
constexpr int kFailureLimit = 3;
constexpr float kTransitionTimeout = 30.0f;
constexpr float kAimOrFireTimeout = 8.0f;
constexpr float kMissileTimeout = 7.0f;
constexpr float kDefeatBeat = 1.1f;
constexpr float kLockBeat = 0.18f;
constexpr float kMissileBeat = 1.5f;
constexpr float kTitleBeat = 0.9f;

float SafeStep(float seconds, float maxStep) {
    return std::isfinite(seconds) ? std::clamp(seconds, 0.0f, maxStep) : 0.0f;
}
}

ParticleContestDemo::SceneAction ParticleContestDemo::StartPass() {
    ChangeMode(Mode::kDeparting);
    ChangeStep(Step::kAim);
    normalDefeats_ = 0;
    completedPass_ = false;
    returnIssued_ = false;
    returnTimedOut_ = false;
    target_.clear();
    missileId_ = 0;
    aimX_ = 0.5f;
    aimY_ = 0.5f;
    ReepEngine::logger::Log("[Particle Contest] Start pass " + std::to_string(++pass_));
    return SceneAction::kStartFromTitle;
}

ParticleContestDemo::SceneAction ParticleContestDemo::UpdateScreen(
    Screen screen, bool f8Pressed, float seconds, bool loadFailed) {
    const float dt = SafeStep(seconds, 0.25f);
    if (f8Pressed) {
        if (armed_) {
            armed_ = false;
            ReepEngine::logger::Log("[Particle Contest] Stopped by F8");
            if (mode_ != Mode::kReturning) ChangeMode(Mode::kReturning);
        } else if (mode_ == Mode::kIdle && screen == Screen::kTitle) {
            armed_ = true;
            failures_ = 0;
            pass_ = 0;
            return StartPass();
        }
    }

    if (mode_ == Mode::kDeparting) {
        screenSeconds_ += dt;
        if (screen == Screen::kGame) ChangeMode(Mode::kPlaying);
        else if (screen == Screen::kTitle && loadFailed) Fail("Stage preparation failed");
        else if (screen == Screen::kOther || screenSeconds_ >= kTransitionTimeout)
            Fail("The stage did not become playable");
    } else if (mode_ == Mode::kPlaying && screen != Screen::kGame) {
        Fail("Gameplay was interrupted");
    }

    if (mode_ == Mode::kReturning) {
        if (screen == Screen::kTitle) {
            if (completedPass_) {
                failures_ = 0;
                ReepEngine::logger::Log("[Particle Contest] Completed pass " + std::to_string(pass_) + " (title shown)");
                completedPass_ = false;
            }
            ChangeMode(armed_ ? Mode::kTitleWait : Mode::kIdle);
        } else {
            // A pending return is fulfilled only after the cloud transition
            // and the replacement scene's first presentation have finished.
            if (!returnIssued_ && screen != Screen::kBusy) {
                returnIssued_ = true;
                return SceneAction::kReturnToTitle;
            }
            screenSeconds_ += dt;
            if (!returnTimedOut_ && screenSeconds_ >= kTransitionTimeout) {
                armed_ = false;
                returnTimedOut_ = true;
                ReepEngine::logger::Log("[Particle Contest] Title return timed out. Waiting for a safe scene boundary.");
            }
        }
    } else if (mode_ == Mode::kTitleWait && screen == Screen::kTitle) {
        screenSeconds_ += dt;
        if (screenSeconds_ >= kTitleBeat) return StartPass();
    }
    return SceneAction::kNone;
}

ParticleContestDemo::FireCommand ParticleContestDemo::UpdateCombat(float seconds, bool onTarget, bool lockedOn) {
    if (mode_ != Mode::kPlaying) return {};
    const float dt = SafeStep(seconds, 0.1f);
    stepSeconds_ += dt;

    switch (step_) {
    case Step::kAim:
        if (onTarget) ChangeStep(normalDefeats_ < kNormalDefeats ? Step::kFire : Step::kLock);
        else if (stepSeconds_ >= kAimOrFireTimeout) Fail("No target in view or aim did not settle");
        break;
    case Step::kFire:
        if (stepSeconds_ >= kAimOrFireTimeout) Fail("Selected target was not defeated by normal fire");
        else return { onTarget, {} };
        break;
    case Step::kDefeatBeat:
        if (stepSeconds_ >= kDefeatBeat) {
            target_.clear();
            ChangeStep(Step::kAim);
        }
        break;
    case Step::kLock:
        lockVisibleSeconds_ = onTarget && lockedOn ? lockVisibleSeconds_ + dt : 0.0f;
        if (lockVisibleSeconds_ >= kLockBeat) {
            ReepEngine::logger::Log("[Particle Contest] Lock confirmed on " + target_);
            ChangeStep(Step::kLaunch);
            return { false, target_ };
        }
        if (stepSeconds_ >= kAimOrFireTimeout) Fail("Lock did not complete");
        break;
    case Step::kLaunch:
        Fail("Locked missile did not spawn");
        break;
    case Step::kMissileFlight:
        if (stepSeconds_ >= kMissileTimeout) Fail("Launched missile did not hit its target");
        break;
    case Step::kMissileBeat:
        if (stepSeconds_ >= kMissileBeat) {
            completedPass_ = true;
            ChangeMode(Mode::kReturning);
        }
        break;
    }
    return {};
}

void ParticleContestDemo::RecordMissileLaunch(std::uint64_t projectileId) {
    if (mode_ != Mode::kPlaying || step_ != Step::kLaunch || projectileId == 0) return;
    missileId_ = projectileId;
    ReepEngine::logger::Log("[Particle Contest] Missile " + std::to_string(projectileId) + " launched at " + target_);
    ChangeStep(Step::kMissileFlight);
}

void ParticleContestDemo::RecordHit(const std::string_view& target, std::uint64_t projectileId, bool missile, bool lethal) {
    if (mode_ != Mode::kPlaying || target != target_) return;
    if (step_ == Step::kFire && !missile && lethal) {
        ReepEngine::logger::Log("[Particle Contest] Normal defeat " + std::to_string(++normalDefeats_) + " (" + target_ + ")");
        ChangeStep(Step::kDefeatBeat);
    } else if (step_ == Step::kMissileFlight && missile && projectileId == missileId_) {
        ReepEngine::logger::Log("[Particle Contest] Missile " + std::to_string(projectileId) + " hit " + target_);
        ChangeStep(Step::kMissileBeat);
    }
}

void ParticleContestDemo::ChangeMode(Mode mode) {
    mode_ = mode;
    screenSeconds_ = 0.0f;
}

void ParticleContestDemo::ChangeStep(Step step) {
    step_ = step;
    stepSeconds_ = 0.0f;
    lockVisibleSeconds_ = 0.0f;
}

void ParticleContestDemo::Fail(const std::string_view& reason) {
    ++failures_;
    ReepEngine::logger::Log("[Particle Contest] Pass " + std::to_string(pass_) + " failed (" +
        std::to_string(failures_) + "/" + std::to_string(kFailureLimit) + "): " + std::string(reason));
    if (failures_ >= kFailureLimit) armed_ = false;
    ChangeMode(Mode::kReturning);
}
