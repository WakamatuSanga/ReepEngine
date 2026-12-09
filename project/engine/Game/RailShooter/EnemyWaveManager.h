#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ReepEngine { class Camera; }
struct AimReticleScreenRect;
class Enemy;
class EnemyLaserTelegraphController;
class EnemyManager;
class Player;
class RailShooterCameraRig;
class WarningUIController;
struct EnemyWaveDefinition;
struct EnemyWaveSpawnEntry;
namespace ReepEngine {
struct FiredEventAction;
struct LevelSceneData;
}

class EnemyWaveManager {
public:
    EnemyWaveManager();
    ~EnemyWaveManager();

    void Initialize(EnemyManager* enemyManager, const ReepEngine::Camera* camera);
    void Reset();
    bool PrepareForPresentation(const ReepEngine::LevelSceneData& sceneData);
    bool StartParticleContestWave(std::string& result);
    void Finalize();
    void Update(float deltaTime, const std::string_view& heldWaveId = {});
    bool LaunchFormationEnemy(const ReepEngine::Vector3& hatch, const ReepEngine::Vector2& lane, float depth, float approachDepth);
    void DrawImGui();

    struct OvertakeCue {
        enum class Kind { kNone, kLeftEntry, kRightEntry, kRearTurret };
        Kind kind = Kind::kNone;
        ReepEngine::Vector2 uv{};
        float alpha = 0.0f;
    };
    OvertakeCue GetOvertakeCue() const;

    void SetPlayer(const Player* player) { player_ = player; }
    void SetRailRig(const RailShooterCameraRig* rig) { railRig_ = rig; }
    void SetLaserTelegraphController(EnemyLaserTelegraphController* laserController) { laserController_ = laserController; }
    void SetWarningUIController(WarningUIController* warningUIController) { warningUIController_ = warningUIController; }
    void SetGameModeActive(bool isGameMode);

    bool HandleSpawnWaveAction(const ReepEngine::FiredEventAction& action, std::string& resultMessage);
    bool PlayWave(const std::string& waveId, std::string& resultMessage);
    void StopAllWaves();

    size_t GetLoadedWaveCount() const;
    size_t GetActiveWaveCount() const { return activeWaves_.size(); }

    static constexpr size_t kInvalidWaveIndex =
        (std::numeric_limits<size_t>::max)();
    const std::string& GetCurrentWaveId() const;
    uint64_t GetCurrentWaveRevision() const { return currentWaveRevision_; }
    bool IsCurrentWave(const std::string_view& waveId) const;
    bool TryGetFormationAimPoint(const AimReticleScreenRect& reticle, const ReepEngine::Vector3& muzzle,
        float bulletSpeed, float bulletLifetime, ReepEngine::Vector3& aimPoint) const;
    bool TryGetCursorAimPoint(const ReepEngine::Vector3& rayDirection, const ReepEngine::Vector3& muzzle,
        float bulletSpeed, float bulletLifetime, ReepEngine::Vector3& aimPoint) const;
    bool IsWaitingForStartWarning(const std::string_view& waveId) const {
        return pendingStartWarningActive_ && pendingStartWaveId_ == waveId;
    }
    size_t GetCurrentWaveIndex() const { return currentWaveIndex_; }

    enum class ExternalObjectiveScope { kStageRoute, kAllowManualWave };
    bool ConfigureExternalWaveObjective(const std::string_view& targetWaveId,
        ExternalObjectiveScope scope = ExternalObjectiveScope::kStageRoute);
    bool SetExternalWaveObjectiveCompleted(bool completed);
    void ClearExternalWaveObjective();
    bool IsExternalWaveObjectiveConfigured() const;
    bool IsExternalWaveObjectiveCompleted() const;
    bool IsCurrentWaveBlockedByExternalObjective() const;
    const std::string& GetExternalWaveObjectiveTargetWaveId() const;
    uint64_t GetExternalWaveObjectiveCompletionRevision() const;
    uint64_t GetExternalWaveObjectiveBlockedCompletionCount() const;
    uint64_t GetExternalWaveObjectiveCompletionPublishCount() const;
    uint64_t GetExternalWaveObjectiveDuplicatePublishSuppressionCount() const;

    float GetStageProgress() const;
    bool IsStageComplete() const { return GetStageProgress() >= 1.0f; }
    bool ValidateWaveResources();
    bool HasLoadedWave(const std::string_view& waveId) const;
    size_t GetWaveDuplicateIdCount() const { return waveDuplicateIdCount_; }
    size_t GetUnresolvedNextWaveCount() const { return unresolvedNextWaveCount_; }
    size_t GetWaveChainCycleCount() const { return waveChainCycleCount_; }

private:
    enum class LaserState {
        kWaiting,
        kWarningTracking,
        kWarningLocked,
        kBeam,
        kCooldown,
    };
    class LaserPhase;
    struct LaserFrame;
    static const LaserPhase& InitialLaserPhase();

    enum class WaveEnemyEndReason {
        kUnknown,
        kDead,
        kEscaped,
    };

    struct ActiveWave {
        size_t waveIndex = 0;
        float elapsedTime = 0.0f;
        std::vector<bool> spawned;
        size_t spawnedCount = 0;
        size_t endedCount = 0;
        size_t deadCount = 0;
        size_t escapedCount = 0;
        bool allSpawnsScheduled = false;
        bool completionQueued = false;
        bool stopped = false;
    };

    struct MovementFrame;
    class WaveMovement;
    class ApproachMovement;
    class ScreenAnchorMovement;
    class RailFormationMovement;

    struct WaveEnemyRuntime {
        Enemy* enemy = nullptr;
        const WaveMovement* movement = nullptr;
        size_t waveIndex = 0;
        std::string movePattern;
        std::string attackPattern;
        float screenX = 0.0f;
        float screenY = 0.0f;
        float depth = 80.0f;
        float spawnScreenY = 0.95f;
        float dropDuration = 0.6f;
        float enemyScale = 1.4f;
        float rotationDuringDrop = 720.0f;
        float railDistance = 0.0f;
        double boostRailAdvanceAtSpawn = 0.0;
        bool railFormation = false;
        bool railOvertake = false;
        float formationForwardSpeed = 0.0f;
        float formationApproachDepth = 0.0f;
        float formationLaneScaleFloor = 0.0f;
        float formationEntryDuration = 0.0f;
        ReepEngine::Vector3 railPosition{};
        float anchorHold = 0.0f;
        float anchorAge = 0.0f;
        float anchorExitDuration = 0.8f;
        float anchorExitAge = 0.0f;
        bool anchorExiting = false;
        ReepEngine::Vector3 lockedApproachDirection{ 0.0f, 0.0f, -1.0f };
        ReepEngine::Vector3 lockedLaserDirection{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 lockedLaserTargetPosition{ 0.0f, 0.0f, 0.0f };
        bool hasLockedApproachDirection = false;
        bool laserAimLocked = false;
        bool ended = false;
        WaveEnemyEndReason endReason = WaveEnemyEndReason::kUnknown;
        const LaserPhase* laserPhase = &InitialLaserPhase();
        float laserTimer = 0.0f;
    };

    struct ExternalWaveObjectiveState {
        std::string targetWaveId;
        uint64_t completionRevision = 0;
        uint64_t blockedCompletionCount = 0;
        uint64_t completionPublishCount = 0;
        uint64_t duplicatePublishSuppressionCount = 0;
        bool configured = false;
        bool completed = false;
    };

    bool LoadWaveById(const std::string& waveId, std::string& resultMessage);
    bool LoadWaveFile(const std::string& filePath, std::string& resultMessage);
    bool IsWaveLoaded(const std::string& waveId) const;
    std::string ResolveWaveIdFromAction(const ReepEngine::FiredEventAction& action) const;
    ReepEngine::Vector3 ComputeSpawnPosition(const EnemyWaveSpawnEntry& spawn) const;
    ReepEngine::Vector3 ComputeScreenPosition(float screenX, float screenY, float depth) const;
    ReepEngine::Vector3 ComputeAnchorPosition(float screenX, float screenY, float depth, float railLag = 0.0f) const;
    float GetBoostRailLag(const WaveEnemyRuntime& runtime) const;
    ReepEngine::Matrix4x4 GetWaveAnchorFrame(float railLag) const;
    ReepEngine::Vector3 TransformAnchorPosition(const ReepEngine::Matrix4x4& frame, float screenX, float screenY, float depth) const;
    static ReepEngine::Vector2 ComputeScreenAnchorLane(const WaveEnemyRuntime& runtime, float exitAge);
    float GetScreenAnchorTimeUntilExit(const WaveEnemyRuntime& runtime) const;
    ReepEngine::Vector3 ComputeRailPosition(float distance, float screenX, float screenY, ReepEngine::Vector3* forward = nullptr) const;
    ReepEngine::Vector3 ComputeFormationPosition(const WaveEnemyRuntime& runtime, float railDistance, float age,
        ReepEngine::Vector3* forward = nullptr) const;
    void UpdateRailFormation(WaveEnemyRuntime& runtime, float deltaTime);
    ReepEngine::Vector3 ComputeOvertakePosition(float railDistance, float screenX, float screenY, float depth,
        float travelDuration, float age, ReepEngine::Vector3* forward = nullptr) const;
    ReepEngine::Vector3 ComputeSpawnForward(const ReepEngine::Vector3& spawnPosition) const;
    ReepEngine::Vector3 ResolveApproachTarget() const;
    void RegisterWaveEnemy(Enemy* enemy, const EnemyWaveSpawnEntry& spawn, size_t waveIndex,
        float railDistance, const ReepEngine::Vector3& spawnPosition, float formationLaneScaleFloor = 0.0f);
    const WaveMovement& SelectMovement(const WaveEnemyRuntime& runtime) const;
    void UpdateWaveEnemyMovement(float deltaTime);
    void UpdateScreenAnchorEnemy(WaveEnemyRuntime& runtime, float deltaTime);
    void EscapeWaveEnemy(WaveEnemyRuntime& runtime);
    void ClearTrackedWaveEnemies();
    void ConfigureScreenAnchorSpawn(Enemy* enemy, const EnemyWaveSpawnEntry& spawn, const ReepEngine::Vector3& targetPosition);
    void UpdateLaserTelegraph(WaveEnemyRuntime& runtime, float deltaTime);
    ReepEngine::Vector3 ComputeLaserDirection(const Enemy& enemy) const;
    ReepEngine::Vector3 ComputeLaserTargetPosition(const Enemy& enemy) const;
    static std::string TrimWaveText(const std::string& value);
    static std::string NormalizePattern(const std::string& pattern);
    bool IsHomingApproachMovePattern(const std::string& movePattern) const;
    bool IsStraightApproachMovePattern(const std::string& movePattern) const;
    bool IsScreenAnchorMovePattern(const std::string& movePattern) const;
    bool IsLaserTelegraphAttackPattern(const std::string& attackPattern) const;
    bool RestartAutoStartWave(std::string& resultMessage);
    bool QueueWaveStartWarning(size_t waveIndex, std::string& resultMessage);
    bool StartWaveNow(size_t waveIndex, std::string& resultMessage, bool showStartWarning);
    void NotifyWaveStartWarning(const EnemyWaveDefinition& wave);
    void UpdatePendingStartWarning(float deltaTime);
    void ClearPendingStartWarning();
    void UpdateWaveProgression(float deltaTime);
    void MarkWaveEnemyEnded(WaveEnemyRuntime& runtime, WaveEnemyEndReason reason);
    ActiveWave* FindActiveWave(size_t waveIndex);
    bool IsWaveCurrentlyActive(const std::string& waveId) const;
    void ClearPendingNextWave();
    void InitializeWaveFoundationState();
    void FinalizeWaveFoundationState();
    void ResetWaveFoundationForRestart();
    void LoadStep9AWaves();
    void PublishCurrentWaveStart(size_t waveIndex);
    void RefreshCurrentWaveDiagnostics();
    bool DoesExternalObjectiveAllowCompletion(const std::string_view& waveId) const;
    bool PassExternalObjectiveCompletionGate(const std::string_view& waveId);
    bool IsWaveReachableFromAutoStart(const std::string_view& waveId) const;
    void DrawProgressionObjectiveImGui();
    void ResetFoundationDiagnostics();
    static const char* ToWaveEndReasonText(WaveEnemyEndReason reason);
    void AddLog(const std::string& message);
    void ResetManualWaveBuffer();

    EnemyManager* enemyManager_ = nullptr;
    const ReepEngine::Camera* camera_ = nullptr;
    const Player* player_ = nullptr;
    const RailShooterCameraRig* railRig_ = nullptr;
    EnemyLaserTelegraphController* laserController_ = nullptr;
    WarningUIController* warningUIController_ = nullptr;
    std::vector<EnemyWaveDefinition> waves_;
    std::unordered_set<std::string> completedStageWaves_;
    std::unordered_map<std::string, size_t> waveIndexById_;
    std::vector<ActiveWave> activeWaves_;
    std::vector<WaveEnemyRuntime> waveEnemies_;
    std::vector<std::string> waveLog_;
    std::string lastWaveId_ = "(none)";
    std::string lastResult_ = "(none)";
    std::string lastCompletedWaveId_ = "(none)";
    std::string lastCompletedReason_ = "(none)";
    std::string lastStartedWaveId_ = "(none)";
    std::string lastWaveWarningText_ = "(none)";
    std::string pendingStartWaveId_;
    std::string pendingNextWaveId_;
    std::string currentWaveId_;
    std::string heldWaveId_;
    std::string currentWaveNextWaveId_;
    std::string lastConfiguredExternalObjectiveWaveId_;
    std::string lastExternalObjectiveError_ = "なし";
    std::string lastWaveValidationResult_ = "未検証";
    ReepEngine::Vector3 lastSpawnPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastScreenAnchorPosition_{ 0.0f, 0.0f, 0.0f };
    float lastWaveElapsedTime_ = 0.0f;
    float pendingNextWaveTimer_ = 0.0f;
    float lastWaveWarningDuration_ = 0.0f;
    float pendingStartWarningTimer_ = 0.0f;
    float pendingStartWarningDuration_ = 0.0f;
    float pendingStartPostDelay_ = 0.0f;
    size_t pendingStartWaveIndex_ = 0;
    size_t lastWaveSpawnedCount_ = 0;
    size_t lastWaveEnemyCount_ = 0;
    size_t currentWaveIndex_ = kInvalidWaveIndex;
    size_t currentWaveSpawnCount_ = 0;
    size_t currentWaveScheduledSpawnCount_ = 0;
    size_t currentWaveActiveEnemyCount_ = 0;
    size_t waveDuplicateIdCount_ = 0;
    size_t unresolvedNextWaveCount_ = 0;
    size_t waveChainCycleCount_ = 0;
    size_t waveValidationCount_ = 0;
    std::array<char, 64> manualWaveIdBuffer_{};
    bool enabled_ = true;
    bool autoLoadMissingWave_ = true;
    bool autoStartWaveOnGameMode_ = true;
    bool autoProgressEnabled_ = true;
    bool pendingNextWaveActive_ = false;
    bool lastStartedWaveShowWarning_ = false;
    bool lastStartedWaveWaitForWarning_ = false;
    bool pendingStartWarningActive_ = false;
    bool gameModeWasActive_ = false;
    bool screenAnchorEnabled_ = true;
    bool currentWaveDataValid_ = false;
    bool currentWaveBaseComplete_ = false;
    bool currentWaveFinalComplete_ = false;
    bool waveResourcesValid_ = false;
    bool emptyTargetWaveBlockObserved_ = false;
    bool initialized_ = false;
    bool finalizing_ = false;
    std::string autoStartWaveId_ = "wave_001";
    float spawnWidth_ = 20.0f;
    float spawnHeight_ = 12.0f;
    float approachSpeed_ = 3.0f;
    float approachStopDistance_ = 6.0f;
    float screenAnchorDropDuration_ = 0.6f;
    float screenAnchorSpawnScreenY_ = 0.95f;
    float screenAnchorEnemyScale_ = 1.45f;
    float screenAnchorRotationDuringDrop_ = 720.0f;
    float firstWarningDelay_ = 0.4f;
    float leftFirstWarningDelay_ = 0.4f;
    float rightFirstWarningDelay_ = 0.55f;
    float laserCooldown_ = 1.45f;
    ReepEngine::Vector3 lastLockedApproachDirection_{ 0.0f, 0.0f, -1.0f };
    size_t startedWaveCount_ = 0;
    size_t waveStartWarningCount_ = 0;
    size_t failedWaveCount_ = 0;
    size_t spawnedEnemyCount_ = 0;
    size_t lastGameModeAutoStartCount_ = 0;
    size_t despawnedOutOfCameraCount_ = 0;
    size_t screenAnchorEnemyCount_ = 0;
    uint64_t currentWaveRevision_ = 0;
    ExternalWaveObjectiveState externalWaveObjective_{};
};
