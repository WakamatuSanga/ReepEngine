#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

class BoostController;
namespace ReepEngine {
class Camera;
class LevelRailRuntime;
class LevelSceneRuntime;
}
class Player;
namespace ReepEngine {
class RailPathRuntimeV2;
struct LevelRailEvaluation;
}

class RailShooterCameraRig {
public:
    enum class Mode {
        kDisabled,
        kStraight,
        kRail,
        kRailFinishedStraight,
        kRailEndStopped,
    };

    enum class CameraRailStartMode {
        kFromRailStart,
        kClosestPointFromCurrentCamera,
        kBlendFromCurrentCameraToRail,
    };

    enum class RailEndBehavior {
        kStopAtEnd,
        kContinueStraight,
        kRestoreCamera,
    };

    enum class ClosestPointFallback {
        kDoNotStart,
        kFromRailStart,
    };

    struct RailFlightPoseSnapshot {
        ReepEngine::Vector3 currentForward{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 aheadForward{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 up{ 0.0f, 1.0f, 0.0f };
        float railDistance = 0.0f;
        uint64_t railRevision = 0;
        int railIndex = -1;
        bool runtimeV2Active = false;
        bool running = false;
        bool valid = false;
    };

    struct ProjectileRailFrame {
        ReepEngine::Vector3 position{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 right{ 1.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 up{ 0.0f, 1.0f, 0.0f };
        ReepEngine::Vector3 forward{ 0.0f, 0.0f, 1.0f };
        float railDistance = 0.0f;
        uint64_t railRevision = 0;
        uint64_t continuityRevision = 0;
        int railIndex = -1;
        bool railActive = false;
        bool running = false;
        bool runtimeV2Active = false;
        bool gameModeActive = false;
        bool valid = false;
    };

    RailShooterCameraRig();
    ~RailShooterCameraRig();

    void Initialize(ReepEngine::Camera* camera, ReepEngine::LevelRailRuntime* railRuntime);
    void SetLevelSceneRuntime(const ReepEngine::LevelSceneRuntime* levelSceneRuntime);
    void SetRuntimeContext(Player* player, BoostController* boostController, bool gameModeActive,
        bool presentationOverrideActive = false, bool suppressPlayerAttitude = false);
    bool UsesGameplayComposition() const;
    const ReepEngine::Vector3& GetBaseForward() const { return currentForward_; }
    const ReepEngine::Matrix4x4& GetGameplayReferenceFrame() const { return gameplayReferenceFrame_; }
    bool IsGameplayPresentationActive() const;
    void SetStageStartPresentationActive(bool active) { stageStartPresentationActive_ = active; }
    void UpdatePlayerFollow(float deltaTime, float unscaledDeltaTime = -1.0f);
    void ResetGameplayInputHistory(bool resetRotation = true);
    void Finalize();
    void Update(float deltaTime);
    void PrepareForPresentation();
    void DrawImGui();

    // Read-only scenery sampling; never changes rail progression or camera pose.
    float GetSceneryDistance() const;
    ReepEngine::Matrix4x4 SampleSceneryFrame(float absoluteDistance) const;
    void StartConfiguredGameplayRail();
    bool IsConfiguredGameplayRailActive() const { return gameplayStartRailActive_; }
    bool HasGameplayRail() const {
        return IsCameraRigActive() && (GetMode() == Mode::kRail || GetMode() == Mode::kRailFinishedStraight || GetMode() == Mode::kRailEndStopped);
    }
    bool IsCameraRigActive() const;
    RailFlightPoseSnapshot GetRailFlightPoseSnapshot(float lookAheadDistance) const;
    ProjectileRailFrame GetProjectileRailFrame() const;
    bool IsControllingCamera() const { return IsCameraRigActive(); }
    bool StartRailByKey(const std::string& railKey, std::string& resultMessage);
    bool StartRailByKey(
        const std::string& railKey,
        CameraRailStartMode startMode,
        std::string& resultMessage);
    void StopAndRestoreCamera();
    bool IsGameplayPreviewModeEnabled() const { return gameplayPreviewMode_; }
    bool ShouldHideRailDebugWhileActive() const { return hideRailDebugWhileActive_ || gameplayPreviewMode_; }
    bool ShouldHideRailPointsWhileActive() const { return hideRailPointsWhileActive_ || gameplayPreviewMode_; }
    bool ShouldHideEventDebugWhileActive() const { return hideEventDebugWhileActive_ || gameplayPreviewMode_; }
    bool SetExternalEncounterRailSpeedMultiplier(float multiplier);
    float GetExternalEncounterRailSpeedMultiplier() const;
    float GetBaseRailSpeed() const;
    float GetExistingRailSpeedScale() const;
    float GetBoostRailSpeedMultiplier() const;
    float GetEffectiveRailSpeed() const;
    float GetRailDistance() const;
    float GetStageRailProgress() const { return railT_; }
    bool HasStageRailProgress() const { return IsCameraRigActive() && GetActiveRailTotalLength() > 0.001f; }
    float GetLastRailAdvance() const;
    float GetUnboostedRailSpeed() const;
    float GetLastBoostRailAdvance() const { return lastBoostRailAdvance_; }
    double GetTotalBoostRailAdvance() const { return totalBoostRailAdvance_; }
    float GetAppliedBoostPower() const { return appliedBoostPower_; }

private:
    class ModeState;
    class RailMode;

    Mode GetMode() const;
    void SetMode(Mode mode);

    struct RailCameraPose {
        ReepEngine::Vector3 position{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 aheadPosition{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 forward{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 up{ 0.0f, 1.0f, 0.0f };
        float railDistance = 0.0f;
        bool valid = false;
    };

    void SyncSelectedRailDefaults();
    bool FetchSelectedRailInfo();
    void UpdateStraight(float deltaTime);
    void UpdateRail(float deltaTime);
    bool AdvanceRailPose(float deltaTime);
    bool UpdateRailBlend(float deltaTime);
    void UpdateRailFinishedStraight(float deltaTime);
    void ApplyInitialCameraFromLevel();
    void ApplyToCamera(float followDeltaTime = 0.0f);
    void CaptureCameraPose();
    void CaptureDebugHomeCamera();
    void RestoreDebugHomeCamera();
    void SaveDebugHomeCameraIfNeeded();
    ReepEngine::Vector3 SmoothCameraForward(const ReepEngine::Vector3& targetForward, float deltaTime);
    void ResetCameraRig();
    void ResetCameraRigAndRestoreCamera();
    void StartRail();
    void StopRail();
    bool StartRailByKeyWithSource(
        const std::string& railKey,
        CameraRailStartMode startMode,
        const std::string& startSource,
        std::string& resultMessage);
    bool EnsureRuntimeV2Trial();
    RailCameraPose BuildRailCameraPose(
        float railDistance, bool loopEnabled, const ReepEngine::LevelRailEvaluation& legacyEvaluation);
    bool ApplyRuntimeV2Pose(
        const ReepEngine::LevelRailEvaluation& legacyEvaluation, float deltaTime, bool loopEnabled);
    bool BuildRuntimeV2VisualPose();
    bool BuildGameplayVisualPose(float followDeltaTime);
    void ResetRuntimeV2PoseState(bool clearRuntime);
    void ForceResyncRuntimeV2Pose();
    void InvalidateProjectileRailContinuity();
    void UpdateBoostRailSpeed(float deltaTime, bool advancing);
    void ResetBoostRailSpeedState();
    void ClearRuntimeV2ForceTests();
    void DrawRuntimeV2TrialImGui();
    float GetActiveRailTotalLength() const;
    static float ComputePitchDegrees(const ReepEngine::Vector3& forward);

    bool stageStartPresentationActive_ = false;
    bool gameplayStartRailAttempted_ = false;
    bool gameplayStartRailActive_ = false;
    ReepEngine::Camera* camera_ = nullptr;
    ReepEngine::LevelRailRuntime* railRuntime_ = nullptr;
    const ReepEngine::LevelSceneRuntime* levelSceneRuntime_ = nullptr;
    Player* player_ = nullptr;
    BoostController* boostController_ = nullptr;
    std::unique_ptr<ReepEngine::RailPathRuntimeV2> runtimeV2Trial_;
    RailCameraPose railCameraPose_{};
    std::string selectedRailId_;
    std::string selectedRailName_;
    std::string selectedRailType_;
    std::string previousRailId_;
    ReepEngine::Vector3 currentPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 currentForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 currentUp_{ 0.0f, 1.0f, 0.0f };
    ReepEngine::Vector3 currentRight_{ 1.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 projectileRailPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 projectileRailForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 projectileRailUp_{ 0.0f, 1.0f, 0.0f };
    ReepEngine::Vector3 projectileRailRight_{ 1.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 savedCameraPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 savedCameraRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 blendStartPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 blendStartForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 blendTargetPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 blendTargetForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 lastClosestWorldPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastBlendStartCameraPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 lastBlendTargetRailPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 visualCameraPosition_{ 0.0f, 0.0f, -10.0f };
    ReepEngine::Vector3 visualCameraForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 gameplayCameraRotation_{};
    ReepEngine::Matrix4x4 gameplayReferenceFrame_{};
    ReepEngine::Vector2 playerFollowOffset_{};
    ReepEngine::Vector2 playerLookInput_{};
    struct PilotInputSample { double time = 0; ReepEngine::Vector2 input{}; };
    std::array<PilotInputSample, 128> pilotInputHistory_{};
    size_t pilotHistoryBegin_ = 0;
    size_t pilotHistoryCount_ = 0;
    double pilotInputClock_ = 0;
    ReepEngine::Vector2 pilotLastInput_{};
    ReepEngine::Vector2 pilotDelayedInput_{};
    bool playerFollowInitialized_ = false;
    bool gameplayBaseInitialized_ = false;
    bool presentationOverrideActive_ = false;
    bool presentationReturnActive_ = false;
    float gameplayCameraDistance_ = 1.68f;
    float gameplayBaseFovY_ = 0.45f;
    float gameplayCameraHeight_ = 0.18f;
    float gameplayCameraPitchDegrees_ = 0.0f;
    float playerFollowTime_ = 0.12f;
    float playerLookTime_ = 0.18f;
    float gameplayCameraYawDegrees_ = 2.0f;
    float gameplayCameraPitchLimitDegrees_ = 1.0f;
    size_t currentSegmentIndex_ = 0;
    size_t selectedRailPointCount_ = 0;
    size_t selectedRailSampledPointCount_ = 0;
    size_t lastClosestSampledPointCount_ = 0;
    size_t railCount_ = 0;
    int selectedRailIndex_ = 0;
    int previousSelectedRailIndex_ = -1;
    float railDistance_ = 0.0f;
    float railT_ = 0.0f;
    float railSpeed_ = 5.0f;
    float straightSpeed_ = 5.0f;
    float effectiveRailSpeed_ = 5.0f;
    float existingRailSpeedScale_ = 1.0f;
    static constexpr float kDefaultBoostRailMultiplier = 1.50f;
    static constexpr float kMinBoostRailMultiplier = 1.0f;
    static constexpr float kMaxBoostRailMultiplier = 2.0f;
    float boostRailSpeedMultiplier_ = kDefaultBoostRailMultiplier;
    float currentRailSpeedMultiplier_ = 1.0f;
    float externalEncounterRailSpeedMultiplier_ = 1.0f;
    float targetRailSpeedMultiplier_ = 1.0f;
    float selectedRailTotalLength_ = 0.0f;
    float railBlendTime_ = 0.5f;
    float railBlendElapsed_ = 0.0f;
    float lastStartDistance_ = 0.0f;
    float lastClosestRailDistance_ = 0.0f;
    float lastClosestRailPathDistance_ = 0.0f;
    float lastCameraToRailDistance_ = 0.0f;
    float lastBlendTargetDistance_ = 0.0f;
    float lastBlendProgress_ = 0.0f;
    float lastBlendTime_ = 0.0f;
    float lastStartDistanceRatio_ = 0.0f;
    float lastPreviousRailDistance_ = 0.0f;
    float maxAttachDistance_ = 50.0f;
    float nearEndWarningRatio_ = 0.9f;
    float runtimeV2LookAheadDistance_ = 5.0f;
    float cameraLookDistance_ = 10.0f;
    float lastRailAdvance_ = 0.0f;
    float lastBoostRailAdvance_ = 0.0f;
    double totalBoostRailAdvance_ = 0.0;
    float appliedBoostPower_ = 0.0f;
    float railCameraForwardDot_ = 1.0f;
    float railPlayerForwardDot_ = 1.0f;
    float cameraPitchDegrees_ = 0.0f;
    float playerPitchDegrees_ = 0.0f;
    uint64_t runtimeV2BuiltRebuildCount_ = 0;
    uint64_t runtimeV2PoseApplyCount_ = 0;
    uint64_t legacyPoseApplyCount_ = 0;
    uint64_t gameModePoseSyncCount_ = 0;
    uint64_t initialCameraRailPoseOverwriteCount_ = 0;
    uint64_t boostMultiplierApplyCount_ = 0;
    uint64_t projectileRailContinuityRevision_ = 0;
    bool enableCameraRig_ = false;
    bool useCameraRig_ = true;
    bool autoPlay_ = false;
    bool debugLoop_ = false;
    bool selectedRailLoop_ = false;
    bool currentEvaluationValid_ = false;
    bool railEndReached_ = false;
    bool wasCameraRigActive_ = false;
    bool hasSavedCameraPose_ = false;
    bool lastClosestValid_ = false;
    bool lastBlendValid_ = false;
    bool lastStartEvaluationValid_ = false;
    bool lastStartedNearEnd_ = false;
    bool lastFallbackUsed_ = false;
    bool lastClosestTooFar_ = false;
    bool lastRailDirectionReversed_ = false;
    bool selectedRailReverseDirection_ = false;
    bool restoreCameraOnStop_ = true;
    bool restoreCameraOnDisable_ = true;
    bool enableCameraForwardSmoothing_ = true;
    bool hasSmoothedForward_ = false;
    bool gameplayPreviewMode_ = false;
    bool hideRailDebugWhileActive_ = true;
    bool hideRailPointsWhileActive_ = true;
    bool hideEventDebugWhileActive_ = true;
    bool enableAngledPlayerCamera_ = true;
    bool useVisualCameraForwardOnly_ = true;
    bool showCameraCompositionDebug_ = false;
    bool railBlendActive_ = false;
    bool autoApplyInitialCameraOnLoad_ = false;
    bool hasAppliedInitialCameraOnce_ = false;
    bool enableRuntimeV2Trial_ = true;
    bool runtimeV2PoseValid_ = false;
    bool runtimeV2BuildSucceeded_ = false;
    bool hasPreviousRailForward_ = false;
    bool forceLegacyForward_ = false;
    bool forceRuntimeV2Forward_ = false;
    bool forceBoostRailSpeed_ = false;
    bool forceBoostRailSpeedOff_ = false;
    bool boostControllerActive_ = false;
    bool boostStateActive_ = false;
    bool gameModeActive_ = false;
    bool runtimeContextInitialized_ = false;
    bool pendingGameModePoseSync_ = false;
    bool boostDoubleApplicationDetected_ = false;
    bool enemyBoostCompensationExists_ = false;
    float forwardSmoothStrength_ = 10.0f;
    float cameraHeightOffset_ = 1.2f;
    float cameraSideOffset_ = 0.0f;
    float lookDownAngleDeg_ = 6.0f;
    float lookAtYOffset_ = -0.4f;
    float playerScreenYOffset_ = -0.2f;
    float compositionLookAhead_ = 10.0f;
    const ModeState* modeState_;
    CameraRailStartMode railStartMode_ = CameraRailStartMode::kBlendFromCurrentCameraToRail;
    RailEndBehavior railEndBehavior_ = RailEndBehavior::kStopAtEnd;
    ClosestPointFallback closestPointFallback_ = ClosestPointFallback::kFromRailStart;
    std::array<char, 128> manualStartRailKeyBuffer_{};
    std::string lastStartCameraRailTarget_ = "(none)";
    std::string lastResolvedRailId_ = "(none)";
    std::string lastResolvedRailName_ = "(none)";
    std::string lastStartMode_ = "(none)";
    std::string lastRequestedStartMode_ = "(none)";
    std::string lastActualStartMode_ = "(none)";
    std::string lastStartSource_ = "(none)";
    std::string lastStartWarning_ = "(none)";
    std::string lastStartResult_ = "(none)";
    std::string lastInitialCameraResult_ = "(none)";
    std::string runtimeV2BuiltRailId_;
    std::string runtimeV2BuildResult_ = "未構築";
    std::string forwardFallbackReason_ = "未評価";
    std::string activePoseSource_ = "未評価";
    ReepEngine::Vector3 previousRailForward_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 cameraLookTarget_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 playerDisplayForward_{ 0.0f, 0.0f, 1.0f };
};
