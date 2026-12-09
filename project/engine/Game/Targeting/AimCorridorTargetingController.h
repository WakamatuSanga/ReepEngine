#pragma once

#include "Engine/math/Matrix4x4.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class AimCorridorTargetMarkerRenderer;
class AimCorridorVisualController;
class Camera;
class DirectXCommon;
class GameViewport;
class PlayerLockOnTargetProvider;
enum class PlayerLockOnTargetKind : uint8_t;
struct PlayerLockOnTargetSnapshot;

class AimCorridorTargetingController {
public:
    enum class AimLockState : uint8_t {
        None,
        Candidate,
        Acquiring,
        Locked,
    };

    AimCorridorTargetingController();
    ~AimCorridorTargetingController();

    bool Initialize(
        DirectXCommon* dxCommon,
        const PlayerLockOnTargetProvider* targetProvider,
        Camera* camera,
        AimCorridorVisualController* visualController);
    void Finalize();
    void Reset();
    void SetGameModeActive(bool active);
    void SetPlayerAlive(bool alive);
    void SetLockAmmoAvailable(bool available);
    void SetMouseAimViewport(const GameViewport* viewport, bool acquisitionActive);
    void Update(float scaledDeltaTime, float unscaledDeltaTime);
    void Draw();
    void DrawImGui();
    void DrawKrakenNaturalLockDiagnosticsImGui() const;

    bool HasCandidate() const { return !candidateTargetId_.empty(); }
    bool HasLockedTarget() const { return !lockedTargetId_.empty() && GetLockState() == AimLockState::Locked; }
    const std::string& GetCandidateTargetId() const { return candidateTargetId_; }
    const std::string& GetLockedTargetId() const { return lockedTargetId_; }
    float GetLockProgress() const { return lockProgress_; }
    AimLockState GetLockState() const;
    const Vector3& GetLockedTargetWorldPosition() const { return lockedTargetWorldPosition_; }
    const Vector3& GetLockedTargetAimPosition() const { return lockedTargetAimPosition_; }
    bool TryGetLockedTargetSnapshot(PlayerLockOnTargetSnapshot& outSnapshot) const;
    std::vector<PlayerLockOnTargetSnapshot> GetLockedTargetSnapshots() const;
    void ReleaseFiredTarget(const std::string& targetId);
    bool IsUsingTargetProvider(
        const PlayerLockOnTargetProvider* provider) const {
        return provider != nullptr && targetProvider_ == provider;
    }
    bool ProjectWorldToScreen(const Vector3& worldPosition, Vector2& screenUv, float& clipW) const;

private:
    static constexpr int kCandidateCountLowerBound = 1;
    static constexpr int kCandidateCountUpperBound = 32;
    static constexpr float kSoftAssistScaleLowerBound = 1.0f;
    static constexpr float kSoftAssistScaleUpperBound = 2.5f;
    static constexpr float kFallbackWorldRadiusLowerBound = 0.01f;
    static constexpr float kFallbackWorldRadiusUpperBound = 100.0f;
    static constexpr float kMinScreenRadiusLowerBound = 0.001f;
    static constexpr float kMinScreenRadiusUpperBound = 0.1f;
    static constexpr float kMinTargetDepthLowerBound = 0.01f;
    static constexpr float kMinTargetDepthUpperBound = 1000.0f;
    static constexpr float kHoldSecondsLowerBound = 0.0f;
    static constexpr float kHoldSecondsUpperBound = 2.0f;
    static constexpr float kSwitchMarginLowerBound = 0.0f;
    static constexpr float kSwitchMarginUpperBound = 1.0f;
    static constexpr float kDepthScoreWeightLowerBound = 0.0f;
    static constexpr float kDepthScoreWeightUpperBound = 1.0f;
    static constexpr float kVisibleRectBonusLowerBound = 0.0f;
    static constexpr float kVisibleRectBonusUpperBound = 1.0f;
    static constexpr float kAcquireSecondsLowerBound = 0.2f;
    static constexpr float kAcquireSecondsUpperBound = 3.0f;
    static constexpr float kLockGraceSecondsLowerBound = 0.0f;
    static constexpr float kLockGraceSecondsUpperBound = 2.0f;
    static constexpr float kMaxScreenRadiusUpperBound = 0.5f;
    static constexpr float kMaxTargetDepthUpperBound = 5000.0f;
    static constexpr float kMinimumSoftRectUvHalfSize = 0.00001f;

    struct HeldLock {
        std::string targetId;
        std::unique_ptr<AimCorridorTargetMarkerRenderer> marker;
    };
    bool IsTargetHeld(const std::string& targetId) const;
    void UpdateHeldLocks();
    struct ScreenRect {
        Vector2 center{};
        Vector2 halfSize{};
        Vector2 minimum{};
        Vector2 maximum{};
        bool valid = false;
    };

    struct ProjectedTarget {
        std::string runtimeId;
        Vector3 worldPosition{};
        Vector3 markerWorldPosition{};
        Vector2 screenUv{};
        Vector2 screenRadius{};
        Vector2 boundsMinimum{};
        Vector2 boundsMaximum{};
        float clipW = 0.0f;
        float cameraDepth = 0.0f;
        float score = 0.0f;
        PlayerLockOnTargetKind targetKind{};
        uint32_t subTargetIndex = 0;
        bool overlapsVisibleRect = false;
        bool overlapsSoftRect = false;
        bool projectionValid = false;
    };

    struct KrakenNaturalLockTargetDiagnostic {
        std::string targetId{};
        std::string projectionFailureReason = "未評価";
        std::string rejectionReason = "未評価";
        Vector3 worldPosition{};
        Vector3 cameraPosition{};
        Vector3 cameraForward{};
        Vector3 cameraSpacePosition{};
        Vector3 clipPosition{};
        Vector2 ndcPosition{};
        Vector2 screenUv{};
        Vector2 screenRadius{};
        float worldRadius = 0.0f;
        float clipW = 0.0f;
        float viewDepth = 0.0f;
        float screenDistance = 0.0f;
        float lockAllowedDistance = 0.0f;
        float candidateScore = 0.0f;
        std::size_t providerCandidateIndex = 0;
        std::uint64_t sourceColliderId = 0;
        uint32_t chainIndex = 0;
        bool sourceReceived = false;
        bool providerAdded = false;
        bool alive = false;
        bool targetable = false;
        bool valid = false;
        bool cameraFront = false;
        bool viewportInside = false;
        bool projectionValid = false;
        bool corridorInside = false;
        bool candidateSelected = false;
    };

    void ClampParameters();
    void ProjectTargets();
    bool ProjectKrakenTarget(const PlayerLockOnTargetSnapshot& source,
        ProjectedTarget& target, KrakenNaturalLockTargetDiagnostic& diagnostic) const;
    void UpdateSelection(float scaledDeltaTime);
    class AcquisitionState;
    void SetLockState(AimLockState state);
    const AcquisitionState& SwitchCandidate(const ProjectedTarget& target, const char* reason);
    void ClearTarget(bool countLockBreak, const char* reason);
    void PublishVisualState(float unscaledDeltaTime);
    const ProjectedTarget* FindProjectedTarget(const std::string& runtimeId) const;
    const ProjectedTarget* FindBestCandidate() const;
    static bool RectsOverlap(
        const Vector2& lhsMinimum,
        const Vector2& lhsMaximum,
        const Vector2& rhsMinimum,
        const Vector2& rhsMaximum);
    static bool CircleOverlapsBounds(const ScreenRect& circle, const Vector2& minimum, const Vector2& maximum);

    DirectXCommon* dxCommon_ = nullptr;
    const PlayerLockOnTargetProvider* targetProvider_ = nullptr;
    Camera* camera_ = nullptr;
    const GameViewport* mouseAimViewport_ = nullptr;
    bool mouseAcquisitionActive_ = false;
    AimCorridorVisualController* visualController_ = nullptr;
    std::unique_ptr<AimCorridorTargetMarkerRenderer> markerRenderer_;
    std::vector<HeldLock> heldLocks_;

    std::vector<PlayerLockOnTargetSnapshot> targetSnapshots_;
    std::vector<ProjectedTarget> projectedTargets_;
    std::vector<KrakenNaturalLockTargetDiagnostic>
        krakenNaturalLockDiagnostics_;
    ScreenRect visibleRect_{};
    ScreenRect softRect_{};
    ProjectedTarget currentTarget_{};
    bool currentTargetValid_ = false;

    std::string candidateTargetId_;
    std::string lockedTargetId_;
    std::string bestCandidateId_;
    std::string lastSwitchReason_ = "対象なし";
    Vector3 lockedTargetWorldPosition_{};
    Vector3 lockedTargetAimPosition_{};
    const AcquisitionState* acquisitionState_;
    float currentCandidateScore_ = 0.0f;
    float bestCandidateScore_ = 0.0f;
    float lockElapsed_ = 0.0f;
    float lockProgress_ = 0.0f;
    float targetHoldElapsed_ = 0.0f;
    float breakGraceElapsed_ = 0.0f;
    float lockedHoldElapsed_ = 0.0f;

    float softAssistScale_ = 1.60f;
    float fallbackWorldRadius_ = 1.50f;
    float minimumScreenRadius_ = 0.008f;
    float maximumScreenRadius_ = 0.25f;
    float minimumTargetDepth_ = 0.50f;
    float maximumTargetDepth_ = 250.0f;
    float depthScoreWeight_ = 0.12f;
    float visibleRectBonus_ = 0.15f;
    float targetHoldTime_ = 0.20f;
    float targetSwitchMargin_ = 0.15f;
    static constexpr float kDefaultLockAcquireTime = 0.55f;
    float lockAcquireTime_ = kDefaultLockAcquireTime;
    float lockBreakGraceTime_ = 0.25f;
    int maximumCandidateCount_ = 32;
    int candidateCount_ = 0;
    uint32_t lockCompletedCount_ = 0;
    uint32_t lockBreakCount_ = 0;
    uint32_t krakenAcquireResetCount_ = 0;
    uint32_t krakenCandidateSwitchCount_ = 0;
    uint32_t krakenImmediateUnlockCount_ = 0;
    std::string lastKrakenUnlockReason_ = "なし";

    int debugForcedState_ = -1;
    bool showCandidateBounds_ = false;
    bool showVisibleRect_ = false;
    bool showSoftRect_ = false;
    bool showTargetCenter_ = false;
    bool showTargetRadius_ = false;
    bool showDecisionReason_ = true;
    bool considerEnemyBounds_ = true;
    bool enabled_ = true;
    bool gameModeActive_ = false;
    bool playerAlive_ = true;
    bool lockAmmoAvailable_ = true;
    bool initialized_ = false;
};
