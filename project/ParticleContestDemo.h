#pragma once

#include <cstdint>
#include <string>
#include <string_view>

class AimCorridorTargetingController;
class EnemyManager;
namespace ReepEngine { class GameViewport; }

// One controller survives scene changes. It keeps handles and timing only;
// SceneManager, the wave manager and the combat owners perform the actions.
class ParticleContestDemo {
public:
    enum class Screen { kBusy, kTitle, kTitleDeparture, kGameIntro, kGame, kOther };
    enum class SceneAction { kNone, kStartFromTitle, kReturnToTitle };

    struct FireCommand {
        bool normalFire = false;
        std::string_view missileTarget;
    };

    SceneAction UpdateScreen(Screen screen, bool f8Pressed, float seconds, bool loadFailed);
    bool BlocksManualInput() const { return mode_ != Mode::kIdle; }
    bool IsAcquiringLock() const { return mode_ == Mode::kPlaying && step_ == Step::kLock; }
    FireCommand UpdateGameplay(float seconds, const EnemyManager& enemies,
        const AimCorridorTargetingController& targeting, ReepEngine::GameViewport& viewport);
    void RecordMissileLaunch(std::uint64_t projectileId);
    void RecordHit(const std::string_view& target, std::uint64_t projectileId, bool missile, bool lethal);

private:
    enum class Mode { kIdle, kDeparting, kPlaying, kReturning, kTitleWait };
    enum class Step { kAim, kFire, kDefeatBeat, kLock, kLaunch, kMissileFlight, kMissileBeat };

    SceneAction StartPass();
    FireCommand UpdateCombat(float seconds, bool onTarget, bool lockedOn);
    void ChangeMode(Mode mode);
    void ChangeStep(Step step);
    void Fail(const std::string_view& reason);

    Mode mode_ = Mode::kIdle;
    Step step_ = Step::kAim;
    bool armed_ = false;
    bool returnIssued_ = false;
    bool returnTimedOut_ = false;
    bool completedPass_ = false;
    int failures_ = 0;
    int normalDefeats_ = 0;
    unsigned pass_ = 0;
    float screenSeconds_ = 0.0f;
    float stepSeconds_ = 0.0f;
    float lockVisibleSeconds_ = 0.0f;
    float aimX_ = 0.5f;
    float aimY_ = 0.5f;
    std::string target_;
    std::uint64_t missileId_ = 0;
};
