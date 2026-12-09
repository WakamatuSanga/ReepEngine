#pragma once
#include <optional>
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class AimCorridorTargetingController;
class AimCorridorVisualController;
class ProjectileBeamVisual;
namespace ReepEngine { class Camera; }
class CameraShakeController;
class EnemyBullet;
class EnemyWaveManager;
namespace ReepEngine { class GameViewport; }
class LockedWingMissileExhaustController;
namespace ReepEngine { class Object3dCommon; }
class Player;
class PlayerLockOnTargetProvider;
class ProjectileRailMotionAdapter;
class StageCombatState;
enum class PlayerLockOnTargetKind : uint8_t;

class PlayerBulletManager {
public:
    void SetCameraShakeController(CameraShakeController* controller) { cameraShakeController_ = controller; }
    enum class AimMode {
        kCameraForward,
        kMouseRay,
        kMouseAimPlane,
        kAimCorridor,
    };

    enum class PlayerProjectileType : uint8_t {
        kNormalShot,
        kLockedWingShot,
    };

    struct AutomatedFire {
        bool normalFire = false;
        std::string_view lockedTarget;
    };

    enum class PlayerProjectileKillReason : uint8_t {
        kKrakenBodyHit,
        kKrakenWeakPointHit,
    };

    struct LockedWingSweep {
        std::array<ReepEngine::Vector3, 18> points{};
        size_t count = 0;
    };

    struct PlayerBulletCollisionSnapshot {
        uint64_t runtimeId = 0;
        ReepEngine::Vector3 worldPosition{};
        ReepEngine::Vector3 velocity{};
        float radius = 0.0f;
        float lifeTime = 0.0f;
        float elapsedTime = 0.0f;
        int damage = 1;
        PlayerProjectileType projectileType = PlayerProjectileType::kNormalShot;
        std::string lockedTargetId;
        uint8_t launchPhase = 0;
        bool active = false;
        bool killed = false;
        bool homingReady = false;
        bool exhaustEnabled = false;
        LockedWingSweep lockedWingSweep;
    };

    enum class WingSide : uint8_t {
        kLeft,
        kRight,
    };

    enum class LockedWingLaunchPhase : uint8_t {
        kEjectionDrop,
        kPreIgnitionHold,
        kIgnitionRamp,
        kCruise,
    };

    PlayerBulletManager();
    ~PlayerBulletManager();

    void Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera, Player* player);
    bool PrepareForPresentation();
    void Finalize();
    std::uint64_t Update(float deltaTime, const AutomatedFire* automated = nullptr);
    void UpdateNormalShotsOnly(float deltaTime);
    void Draw();
    void DrawAfterCloud(bool drawSmoke);
    void DrawImGui();

    void SetGameViewInputActive(bool isActive);
    bool UsesMouseAim() const { return aimMode_ == AimMode::kMouseRay || aimMode_ == AimMode::kMouseAimPlane; }
    bool CanShowMouseAim() const { return UsesMouseAim() && gameViewInputActive_ && enablePlayerShot_; }
    void SetGameViewport(ReepEngine::GameViewport* gameViewport);
    void SetUseLightweightBulletVisual(bool useLightweightVisual);
    void SetAimRuntimeContext(
        AimCorridorVisualController* visualController,
        AimCorridorTargetingController* targetingController,
        const PlayerLockOnTargetProvider* targetProvider,
        bool gameModeActive,
        bool playerAlive);
    void ClearAimCorridorContext();
    static constexpr int kMaxLockAmmo = 5;
    int GetLockAmmo() const { return lockAmmo_; }
    void RecoverLockAmmo();
    void SetCombatState(StageCombatState* state) { combatState_ = state; }
    void NotifyKrakenDefeated(uint64_t sequence);
    void SetProjectileRailMotionAdapter(ProjectileRailMotionAdapter* adapter) { projectileRailMotionAdapter_ = adapter; }
    void SetEnemyWaveManager(const EnemyWaveManager* waves) { enemyWaveManager_ = waves; }
    EnemyBullet* SpawnBullet(const ReepEngine::Vector3& position, const ReepEngine::Vector3& velocity, int damage);
    void DeleteAllBullets();
    bool CheckHitAndKillFirstEllipsoid(
        const ReepEngine::Vector3& center,
        float radius,
        const ReepEngine::Vector3& axisScale,
        ReepEngine::Vector3* hitPosition,
        int* damage,
        float* lastDistance,
        float* lastRadiusSum,
        float* lastBulletRadius, PlayerProjectileType* projectileType = nullptr,
        std::uint64_t* projectileId = nullptr);
    bool CheckHitAndKillFirstSphere(
        const ReepEngine::Vector3& center,
        float radius,
        ReepEngine::Vector3* hitPosition,
        int* damage,
        float* lastDistance,
        float* lastRadiusSum,
        float* lastBulletRadius, PlayerProjectileType* projectileType = nullptr,
        std::uint64_t* projectileId = nullptr,
        std::optional<PlayerProjectileType> requiredType = std::nullopt);
    std::vector<PlayerBulletCollisionSnapshot> GetActiveCollisionSnapshots() const;
    bool TryKillProjectileByRuntimeId(
        std::uint64_t runtimeId,
        PlayerProjectileKillReason reason);
    size_t GetBulletCount() const;
    size_t GetActiveCount() const;
    size_t GetFiredBulletCount() const { return firedBulletCount_; }
    const ReepEngine::Vector3& GetLastAimPoint() const { return lastAimPoint_; }
    const ReepEngine::Vector3& GetLastAimDirection() const { return lastAimDirection_; }
    const ReepEngine::Vector3& GetLastMuzzlePosition() const { return lastMuzzlePosition_; }
    void DrawKrakenNaturalLockHomingDiagnosticsImGui() const;

private:
    std::uint64_t UpdateProjectiles(float deltaTime, const AutomatedFire* automated, bool allowMissiles);

    enum class LockedWingShotResult : uint8_t {
        kNotRequested,
        kSpawned,
        kSpawnFailed,
    };

    struct LockedTargetValidation {
        std::string targetId;
        bool targetingControllerAvailable = false;
        bool lockStateLocked = false;
        bool targetIdValid = false;
        bool alive = false;
        bool targetable = false;
        bool cameraFront = false;
        bool valid = false;
    };

    struct LockOnTargetProviderDiagnostics {
        std::string targetId{};
        ReepEngine::Vector3 worldPosition{};
        PlayerLockOnTargetKind kind{};
        bool querySucceeded = false;
        bool alive = false;
        bool targetable = false;
        bool valid = false;
    };

    enum class LockedWingTargetLostReason : uint8_t {
        kNone,
        kMissingTargetId,
        kTargetProviderUnavailable,
        kTargetRemoved,
        kTargetDead,
        kTargetInactive,
        kNonFiniteTarget,
        kNonFiniteDirection,
    };

    static constexpr float kDefaultWingDropSeconds = 0.06f;
    static constexpr float kMinWingDropSeconds = 0.01f;
    static constexpr float kMaxWingDropSeconds = 0.30f;
    static constexpr float kDefaultWingDropDistance = 0.20f;
    static constexpr float kMinWingDropDistance = 0.01f;
    static constexpr float kMaxWingDropDistance = 2.0f;
    static constexpr float kDefaultWingHoldSeconds = 0.24f;
    static constexpr float kMinWingHoldSeconds = 0.15f;
    static constexpr float kMaxWingHoldSeconds = 0.50f;
    static constexpr float kDefaultWingIgnitionRampSeconds = 0.15f;
    static constexpr float kMinWingIgnitionRampSeconds = 0.01f;
    static constexpr float kMaxWingIgnitionRampSeconds = 0.50f;

    struct LockedWingLaunchState {
        std::string lockedTargetId;
        ReepEngine::Vector3 currentFlightDirection{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 visualFlightDirection{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 currentEjectionDownDirection{ 0.0f, -1.0f, 0.0f };
        ReepEngine::Vector3 centerPosition{};
        ReepEngine::Vector3 helixRight{};
        ReepEngine::Vector3 endVelocity{};
        LockedWingSweep sweep;
        ReepEngine::Vector3 targetWorldPosition{};
        ReepEngine::Vector3 desiredDirection{ 0.0f, 0.0f, 1.0f };
        uint64_t sequence = 0;
        uint64_t exhaustHandle = 0;
        float totalElapsed = 0.0f;
        float ejectionDropDuration = kDefaultWingDropSeconds;
        float ejectionDropDistance = kDefaultWingDropDistance;
        float preIgnitionHoldDuration = kDefaultWingHoldSeconds;
        float ignitionRampDuration = kDefaultWingIgnitionRampSeconds;
        float baseBulletSpeed = 0.0f;
        float helixLength = 0.0f;
        float helixProgressDistance = 0.0f;
        float previousHelixTargetDistance = 0.0f;
        float closestHelixTargetDistance = 0.0f;
        float currentSpeedRate = 0.0f;
        float targetDistance = -1.0f;
        float targetRadius = 0.0f;
        float directionDot = 1.0f;
        float angleErrorDegrees = 0.0f;
        float frameTurnDegrees = 0.0f;
        float maximumFrameTurnDegrees = 0.0f;
        WingSide launchWing = WingSide::kLeft;
        LockedWingLaunchPhase phase = LockedWingLaunchPhase::kEjectionDrop;
        LockedWingTargetLostReason targetLostReason =
            LockedWingTargetLostReason::kNone;
        bool firstUpdate = true;
        bool exhaustEnabled = false;
        bool ignitionStarted = false;
        bool homingReady = false;
        bool homingEnabled = false;
        bool homingStarted = false;
        bool targetQuerySucceeded = false;
        bool targetAlive = false;
        bool targetLost = false;
        bool targetLostStraightRecorded = false;
        bool exhaustFollowingDirection = false;
    };

    static constexpr float kLockedWingCruiseSpeedMultiplier = 1.6f;

    struct PlayerBulletInstance {
        PlayerBulletInstance();
        ~PlayerBulletInstance();
        PlayerBulletInstance(PlayerBulletInstance&&) noexcept;
        PlayerBulletInstance& operator=(PlayerBulletInstance&&) noexcept;
        std::unique_ptr<EnemyBullet> bullet;
        std::unique_ptr<LockedWingLaunchState> lockedWingLaunch;
        uint64_t runtimeId = 0;
        int damage = 1;
        PlayerProjectileType projectileType = PlayerProjectileType::kNormalShot;
    };

    void FireFromPlayer();
    uint64_t AllocateBulletRuntimeId();
    LockedWingShotResult TrySpawnLockedWingShot(const std::string_view& onlyTarget = {});
    LockedWingShotResult SpawnLockedWingShot(
        WingSide wing, const std::string& targetId, bool forcedTest);
    LockedTargetValidation ValidateLockedTarget() const;
    ReepEngine::Vector3 ResolveLockedWingLaunchDirection() const;
    ReepEngine::Vector3 ResolveLockedWingEjectionDownDirection() const;
    void UpdateLockedWingShot(PlayerBulletInstance& instance, float scaledDeltaTime);
    void UpdateLockedWingHoming(
        PlayerBulletInstance& instance,
        float cruiseDeltaTime);
    ReepEngine::Vector3 AdvanceLockedWingHelix(
        LockedWingLaunchState& state, const ReepEngine::Vector3& previousDirection,
        const ReepEngine::Vector3& previousPosition, float cruiseDeltaTime);
    static ReepEngine::Vector3 GetClosestProjectileStepPosition(
        const PlayerBulletInstance& instance, const ReepEngine::Vector3& center, const ReepEngine::Vector3& axes);
    static ReepEngine::Vector3 GetProjectileImpactPosition(const PlayerBulletInstance& instance,
        const ReepEngine::Vector3& center, const ReepEngine::Vector3& axes, const ReepEngine::Vector3& closestPosition);
    void UpdateLockedWingMissileExhaust(PlayerBulletInstance& instance);
    void UpdateLockedWingShotDiagnostics();
    void ResetLockedWingHomingDiagnostics(bool resetStatistics);
    void RefreshLockOnTargetProviderDiagnostics();
    void RecordLockedWingHomingHit(const PlayerBulletInstance& instance);
    void ResetLockedWingShotState(bool resetStatistics);
    void ClearLockedWingShotForceState();
    void DrawLockedWingShotImGui();
    void DrawLockedWingMissileLaunchImGui();
    void DrawLockedWingMissileIgnitionImGui();
    void DrawLockOnTargetProviderImGui();
    void DrawLockedWingHomingImGui();
    void RemoveDeadBullets();
    void SyncModelPathBuffer();
    void UpdateCameraVelocity(float deltaTime);
    void UpdateViewportDebugState();
    void ApplyModelRotationOffsetToBullets();
    ReepEngine::Vector3 ResolveAimDirection(const ReepEngine::Vector3& muzzleBasePosition, const ReepEngine::Vector3& cameraForward,
        ReepEngine::Vector3& cursorRayDirection);
    ReepEngine::Vector3 ResolveFinalShotDirection(
        const ReepEngine::Vector3& muzzleWorldPosition,
        const ReepEngine::Vector3& fallbackDirection);
    void DrawAimImGui();
    void ResetAimDiagnostics();
    void RecordAimShot();
    bool ShouldBlockFireInput(bool automated);

    std::unique_ptr<ProjectileBeamVisual> normalBeamVisual_;
    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    int lockAmmo_ = kMaxLockAmmo;
    StageCombatState* combatState_ = nullptr;
    CameraShakeController* cameraShakeController_ = nullptr;
    Player* player_ = nullptr;
    ReepEngine::GameViewport* gameViewport_ = nullptr;
    ProjectileRailMotionAdapter* projectileRailMotionAdapter_ = nullptr;
    const EnemyWaveManager* enemyWaveManager_ = nullptr;
    std::unique_ptr<LockedWingMissileExhaustController> lockedWingMissileExhaustController_;
    const PlayerLockOnTargetProvider* targetProvider_ = nullptr;
    AimCorridorVisualController* aimCorridorVisualController_ = nullptr;
    AimCorridorTargetingController* aimCorridorTargetingController_ = nullptr;
    std::vector<PlayerBulletInstance> bullets_;
    std::array<char, 260> modelPathBuffer_{};
    std::string modelPath_ = "resources/EnemyBullet/EnemyBullet.obj";
    std::string inputBlockedReason_ = "Not initialized";
    std::string lastShotFallbackReason_ = "なし";
    ReepEngine::Vector3 defaultScale_{ 0.35f, 0.35f, 0.35f };
    ReepEngine::Vector3 defaultRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 playerBulletModelRotationOffset_{ 0.0f, 4.71238899f, 0.0f };
    ReepEngine::Vector3 lastFirePosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastFireDirection_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 lastShotVelocity_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastVisualDirection_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 lastAimPoint_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastAimDirection_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 lastMuzzlePosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 cameraVelocity_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 previousCameraPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 currentBulletRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector2 mouseNdc_{ 0.0f, 0.0f };
    ReepEngine::Vector2 mouseNormalized_{ 0.0f, 0.0f };
    float normalBulletSpeed_ = 40.0f;
    float bulletRadius_ = 0.16f;
    float bulletLifeTime_ = 3.0f;
    float fireInterval_ = 0.16f;
    float fireTimer_ = 0.0f;
    float muzzleOffset_ = 0.5f;
    float aimDistance_ = 30.0f;
    float inheritCameraVelocityFactor_ = 0.5f;
    float lastShotDirectionLength_ = 0.0f;
    int bulletDamage_ = 1;
    int selectedBulletIndex_ = -1;
    static constexpr AimMode kDefaultNormalShotAimMode = AimMode::kMouseAimPlane;
    AimMode aimMode_ = kDefaultNormalShotAimMode;
    AimMode lastUsedAimMode_ = kDefaultNormalShotAimMode;
    bool enablePlayerShot_ = true;
    bool gameViewInputActive_ = false;
    bool showBulletCollisionRadius_ = false;
    bool useLightweightBulletVisual_ = false;
    bool autoRemoveDeadBullets_ = true;
    bool inheritCameraVelocity_ = true;
    bool mouseInGameView_ = false;
    bool hasPreviousCameraPosition_ = false;
    bool lastLeftClickPressed_ = false;
    bool lastLeftClickHeld_ = false;
    bool lastRightClickPressed_ = false;
    bool normalShotInputArmed_ = false;
    bool missileInputArmed_ = false;
    bool lastCanFire_ = false;
    bool lastImGuiTextInputActive_ = false;
    bool aimRuntimeStateInitialized_ = false;
    bool aimGameModeActive_ = false;
    bool aimPlayerAlive_ = true;
    bool debugAimModeForced_ = false;
    bool lastAimFallbackUsed_ = false;
    bool lastShotSpawnDataValid_ = false;
    size_t firedBulletCount_ = 0;
    uint64_t nextBulletRuntimeId_ = 1;
    size_t cursorAimVisualUseCount_ = 0;
    size_t cursorAimStandardShotCount_ = 0;
    size_t aimCorridorShotCount_ = 0;
    size_t straightForwardShotCount_ = 0;

    LockedTargetValidation lockedTargetValidation_{};
    LockOnTargetProviderDiagnostics lockOnTargetProviderDiagnostics_{};
    ReepEngine::Vector3 leftLockedWingLocalOffset_{ -1.0f, -0.35f, -0.33f };
    ReepEngine::Vector3 rightLockedWingLocalOffset_{ 1.0f, -0.35f, -0.33f };
    ReepEngine::Vector3 leftLockedWingWorldPosition_{};
    ReepEngine::Vector3 rightLockedWingWorldPosition_{};
    ReepEngine::Vector3 lastLockedWingLaunchDirection_{ 0.0f, 0.0f, 1.0f };
    ReepEngine::Vector3 lastLockedWingEjectionDownDirection_{ 0.0f, -1.0f, 0.0f };
    ReepEngine::Vector3 lastLockedWingRelativeVelocity_{};
    std::string lastLockedWingTargetId_;
    std::string lastLockedWingStatus_ = "未実行";
    float lockedWingEjectionDropDuration_ = kDefaultWingDropSeconds;
    float lockedWingEjectionDropDistance_ = kDefaultWingDropDistance;
    float lockedWingPreIgnitionHoldDuration_ = kDefaultWingHoldSeconds;
    float lockedWingIgnitionRampDuration_ = kDefaultWingIgnitionRampSeconds;
    float lastLockedWingLaunchElapsed_ = 0.0f;
    float lastLockedWingSpeedRate_ = 0.0f;
    float lastLockedWingCurrentSpeed_ = 0.0f;
    WingSide nextLockedShotWing_ = WingSide::kLeft;
    WingSide lastLockedShotWing_ = WingSide::kLeft;
    WingSide forcedLockedShotWing_ = WingSide::kLeft;
    LockedWingLaunchPhase lastLockedWingLaunchPhase_ = LockedWingLaunchPhase::kEjectionDrop;
    bool lockedWingShotEnabled_ = true;
    bool hasLastLockedShotWing_ = false;
    bool lockedWingForceTestPending_ = false;
    bool hasLastLockedWingLaunchPhase_ = false;
    bool lastLockedWingExhaustEnabled_ = false;
    bool lastLockedWingIgnitionStarted_ = false;
    bool lastLockedWingHomingReady_ = false;
    bool lastLockedWingHomingEnabled_ = false;
    bool lockedWingHomingEnabled_ = true;
    float lockedWingHomingTurnRateDegreesPerSecond_ = 360.0f;
    float lockedWingHomingMinimumTargetDistance_ = 0.05f;
    uint64_t lockedWingSequenceCounter_ = 0;
    uint64_t lastLockedWingShotSequence_ = 0;
    size_t lockedWingShotCount_ = 0;
    size_t leftLockedWingShotCount_ = 0;
    size_t rightLockedWingShotCount_ = 0;
    size_t lockedWingTargetInvalidFallbackCount_ = 0;
    size_t lockedWingSpawnFailureCount_ = 0;
    size_t lockedWingAlternationErrorCount_ = 0;
    size_t lockedWingEjectionDropStartCount_ = 0;
    size_t lockedWingPreIgnitionHoldStartCount_ = 0;
    size_t lockedWingIgnitionStartCount_ = 0;
    size_t lockedWingCruiseTransitionCount_ = 0;
    size_t lockedWingDirectionFallbackCount_ = 0;
    size_t lockedWingNonFiniteVelocityCount_ = 0;
    size_t lockedWingHomingStartCount_ = 0;
    size_t lockedWingHomingUpdateCount_ = 0;
    size_t lockedWingTargetQuerySuccessCount_ = 0;
    size_t lockedWingTargetQueryFailureCount_ = 0;
    size_t lockedWingTargetDeathCount_ = 0;
    size_t lockedWingTargetRemovalCount_ = 0;
    size_t lockedWingNonFiniteTargetCount_ = 0;
    size_t lockedWingNonFiniteDirectionCount_ = 0;
    size_t lockedWingOppositeFallbackCount_ = 0;
    size_t lockedWingMaximumTurnClampCount_ = 0;
    size_t lockedWingHomingHitCount_ = 0;
    size_t lockedWingTargetLostStraightCount_ = 0;
    size_t lockedWingTargetSwitchCount_ = 0;
    size_t normalShotHomingApplyCount_ = 0;
};
