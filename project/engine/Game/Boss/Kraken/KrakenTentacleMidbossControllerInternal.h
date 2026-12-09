#pragma once

#include "Engine/Game/Boss/Kraken/KrakenTentacleColliderEvaluator.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleAttackDamage.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleAttackReachDiagnostics.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleAttackWholeSlam.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossController.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossHealth.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossDefeat.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossEffectController.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossProjectileDamage.h"
#include "Engine/Game/Boss/Kraken/KrakenTentaclePoseEvaluator.h"
#include "Matrix4x4.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ReepEngine {
class BeamBatchRenderer;
class Camera;
}
class CombatEffectController;
class EnemyDefeatEffectController;
namespace ReepEngine {
class GltfSkinnedModel;
class ModelCommon;
class Object3d;
class Object3dCommon;
}
class ImpactDistortionController;
class Player;
class PlayerBulletManager;
class PlayerDamageFeedbackController;
class PlayerDeathSequenceController;
namespace ReepEngine { struct Skeleton; }

struct KrakenTentacleMidbossBindLocalPose {
    ReepEngine::Vector3 translate{};
    ReepEngine::Vector3 rotate{};
    ReepEngine::Vector3 scale{ 1.0f, 1.0f, 1.0f };
};

struct KrakenTentacleMidbossBoneSnapshot {
    int jointIndex = -1;
    int parentIndex = -1;
    std::size_t chainIndex = static_cast<std::size_t>(-1);
    ReepEngine::Vector3 worldPosition{};
    bool isRoot = false;
    bool valid = false;
};

struct KrakenTentacleMidbossCapsuleSnapshot {
    std::uint64_t colliderId = 0;
    std::uint64_t lastRegisteredFrame = 0;
    std::uint64_t registrationGeneration = 0;
    std::uint32_t chainIndex = 0;
    std::uint32_t colliderIndex = 0;
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kDamage;
    int startJointIndex = -1;
    int endJointIndex = -1;
    ReepEngine::Vector3 worldStart{};
    ReepEngine::Vector3 worldEnd{};
    ReepEngine::Vector3 worldCenter{};
    float worldRadius = 0.0f;
    float worldLength = 0.0f;
    bool enabled = true;
    bool valid = false;
    bool zeroLength = false;
    bool phaseActive = false;
    bool queryTarget = false;
    bool gameplayRegistered = false;
    bool registrationFailed = false;
    KrakenColliderPhaseReason phaseReason =
        KrakenColliderPhaseReason::kMotionStateInvalid;
};

struct KrakenTentacleMidbossTipSnapshot {
    std::uint64_t colliderId = 0;
    std::uint64_t lastRegisteredFrame = 0;
    std::uint64_t registrationGeneration = 0;
    std::uint32_t chainIndex = 0;
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kWeakPoint;
    int jointIndex = -1;
    ReepEngine::Vector3 worldPosition{};
    ReepEngine::Vector3 chainTipWorldPosition{}; // Bone tip for reach/effect diagnostics, not a weak point.
    ReepEngine::Vector3 bindWorldPosition{};
    float worldRadius = 0.0f;
    float distanceFromBind = 0.0f;
    bool enabled = true;
    bool valid = false;
    bool phaseActive = false;
    bool queryTarget = false;
    bool gameplayRegistered = false;
    bool registrationFailed = false;
    KrakenColliderPhaseReason phaseReason =
        KrakenColliderPhaseReason::kMotionStateInvalid;
};

struct KrakenTentacleMidbossBoundsSnapshot {
    bool valid = false;
    ReepEngine::Vector3 minimum{};
    ReepEngine::Vector3 maximum{};
    ReepEngine::Vector3 size{};
    ReepEngine::Vector3 center{};
};

struct KrakenTentaclePlacementSettings {
    float forwardOffset = 15.5f;
    float rightOffset = 1.0f;
    float upOffset = -15.5f;
    float uniformScale = 2.20f;
    float modelFacingYawOffset = 0.0f;
};

struct KrakenTentaclePlacementDiagnostics {
    KrakenTentacleMidbossBoundsSnapshot worldBounds{};
    ReepEngine::Vector3 modelForward{};
    ReepEngine::Vector3 cameraForward{};
    ReepEngine::Vector3 bossToPlayerDirection{};
    ReepEngine::Vector3 screenBoundsMinimum{};
    ReepEngine::Vector3 screenBoundsMaximum{};
    ReepEngine::Vector3 attackCapsuleStart{};
    ReepEngine::Vector3 attackCapsuleEnd{};
    ReepEngine::Vector3 playerSphereCenter{};
    float lastFacingYaw = 0.0f;
    float forwardDot = 0.0f;
    float bossPlayerDistance = 0.0f;
    float bossCameraDistance = 0.0f;
    float screenHeightOccupancy = 0.0f;
    float rootSideScreenY = 0.0f;
    float nearPlaneDistance = 0.0f;
    float attackCapsuleRadius = 0.0f;
    float playerSphereRadius = 0.0f;
    float attackClosestDistance = 0.0f;
    float attackCombinedRadius = 0.0f;
    std::uint64_t facingApplyCount = 0;
    std::uint32_t attackReachChainMask = 0;
    bool facingValid = false;
    bool screenBoundsValid = false;
    bool rootSideHidden = false;
    bool nearPlaneWarning = false;
    bool attackReachValid = false;
    bool attackOverlap = false;
};

enum class KrakenTentacleCollisionTargetKind : std::uint8_t {
    kPlayer,
    kPlayerBullet,
};

enum class KrakenTentacleCollisionTransition : std::uint8_t {
    kEnter,
    kStay,
    kExit,
};

enum class KrakenTentacleCollisionProjectileType : std::uint8_t {
    kNone,
    kNormalShot,
    kLockedWingShot,
};

struct KrakenTentacleCollisionPairKey {
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kDamage;
    KrakenTentacleCollisionTargetKind targetKind =
        KrakenTentacleCollisionTargetKind::kPlayerBullet;
    std::uint32_t chainIndex = 0;
    std::uint32_t colliderIndex = 0;
    std::uint64_t targetRuntimeId = 0;
};

struct KrakenTentacleCollisionPairSnapshot {
    KrakenTentacleCollisionPairKey key{};
    KrakenTentacleCollisionProjectileType projectileType =
        KrakenTentacleCollisionProjectileType::kNone;
    float projectileDamage = 0.0f;
    ReepEngine::Vector3 colliderClosestPosition{};
    ReepEngine::Vector3 targetWorldPosition{};
    float centerDistance = 0.0f;
    float radiusSum = 0.0f;
};

struct KrakenTentacleCollisionEventSnapshot {
    KrakenTentacleCollisionPairSnapshot pair{};
    KrakenTentacleCollisionTransition transition =
        KrakenTentacleCollisionTransition::kEnter;
};

struct KrakenTentacleAttackDamageDiagnostics {
    KrakenAttackDamageResult lastResult = KrakenAttackDamageResult::kNone;
    std::uint64_t attackStartCount = 0;
    std::uint64_t damageAttemptCount = 0;
    std::uint64_t damageAppliedCount = 0;
    std::uint64_t invincibilityRejectionCount = 0;
    std::uint64_t barrelRollRejectionCount = 0;
    std::uint64_t damageInvincibilityRejectionCount = 0;
    std::uint64_t playerDeathRejectionCount = 0;
    std::uint64_t contextUnavailableCount = 0;
    std::uint64_t damageApiRejectionCount = 0;
    std::uint64_t sameAttackHitSuppressionCount = 0;
    std::uint64_t stayDamageSuppressionCount = 0;
    std::uint64_t exitDamageSuppressionCount = 0;
    std::uint64_t reenterDamageSuppressionCount = 0;
    std::uint64_t sameFrameSuppressionCount = 0;
    std::uint64_t oldEventRejectionCount = 0;
    std::uint64_t chainMismatchRejectionCount = 0;
    std::uint64_t phaseMismatchRejectionCount = 0;
    std::uint64_t lastEnterFrame = 0;
    std::uint64_t lastColliderId = 0;
    std::uint32_t maximumDamageCountPerAttack = 0;
    std::uint32_t currentDamageCount = 0;
    float lastPenetrationDepth = 0.0f;
    ReepEngine::Vector3 lastClosestPoint{};
    int hpBefore = -1;
    int hpAfter = -1;
    bool playerConnected = false;
    bool playerAlive = false;
    bool damageAcceptable = false;
    bool damageInvincible = false;
    bool barrelRollInvincible = false;
    bool respawnInvincible = false;
    bool attackPhaseActive = false;
};

struct KrakenTentacleCollisionRoleDiagnostics {
    std::size_t currentIntersectionCount = 0;
    std::size_t frameIntersectionCount = 0;
    std::size_t frameEnterCount = 0;
    std::size_t frameStayCount = 0;
    std::size_t frameExitCount = 0;
    std::uint64_t totalIntersectionCount = 0;
    std::uint64_t cumulativeIntersectionFrameCount = 0;
    std::uint64_t totalEnterCount = 0;
    std::uint64_t totalStayCount = 0;
    std::uint64_t totalExitCount = 0;
    std::uint64_t lastTargetRuntimeId = 0;
    std::uint64_t lastIntersectionFrameIndex = 0;
    std::uint32_t lastColliderId = 0;
    std::uint32_t lastChainIndex = 0;
    float lastIntersectionRuntimeTime = 0.0f;
    float lastPenetrationDepth = 0.0f;
    KrakenTentacleCollisionProjectileType lastProjectileType =
        KrakenTentacleCollisionProjectileType::kNone;
    bool hasLastIntersection = false;
};

struct KrakenTentacleMidbossDiagnostics {
    std::size_t meshCount = 0;
    std::size_t primitiveCount = 0;
    std::size_t materialCount = 0;
    std::size_t vertexCount = 0;
    std::size_t indexCount = 0;
    std::size_t triangleCount = 0;
    std::size_t jointCount = 0;
    std::size_t paletteCount = 0;
    std::size_t drawCallCount = 0;
    std::size_t materialBindingCount = 0;
    std::size_t cpuSkinningUpdateCount = 0;
    std::size_t computeDispatchCount = 0;
    std::size_t nonFinitePaletteCount = 0;
    std::size_t nonFiniteSkinnedVertexCount = 0;
    std::size_t weightlessVertexCount = 0;
    std::size_t invalidJointInfluenceCount = 0;
    std::size_t colliderCount = 0;
    std::size_t attackColliderCount = 0;
    std::size_t damageColliderCount = 0;
    std::size_t weakPointCount = 0;
    std::size_t phaseActiveCount = 0;
    std::size_t gameplayRegisteredCount = 0;
    std::size_t invalidColliderJointCount = 0;
    std::size_t zeroLengthColliderCount = 0;
    std::size_t nonFiniteColliderCount = 0;
    std::size_t playerCollisionSnapshotCount = 0;
    std::size_t playerBulletCollisionSnapshotCount = 0;
    std::size_t collisionQueryTargetCount = 0;
    std::size_t queryTargetAttackColliderCount = 0;
    std::size_t queryTargetDamageColliderCount = 0;
    std::size_t queryTargetWeakPointCount = 0;
    std::size_t playerBulletSnapshotValidCount = 0;
    std::size_t playerBulletSnapshotInvalidCount = 0;
    std::size_t normalShotSnapshotCount = 0;
    std::size_t lockedWingShotSnapshotCount = 0;
    std::size_t invalidBulletDamageSnapshotCount = 0;
    std::size_t stableRuntimeIdDuplicateCount = 0;
    std::size_t maximumConcurrentBulletSnapshotCount = 0;
    std::size_t collisionQueryCandidatePairCount = 0;
    std::size_t duplicateCollisionPairCount = 0;
    std::size_t staleCollisionPairCount = 0;
    std::size_t invalidPlayerSnapshotCount = 0;
    std::size_t invalidBulletSnapshotCount = 0;
    std::size_t nonFiniteSphereCount = 0;
    std::size_t bulletSnapshotMutationCount = 0;
    std::size_t collisionQueryTestCount = 0;
    std::size_t invalidCollisionQueryCount = 0;
    std::size_t currentCollisionPairCount = 0;
    std::size_t currentAttackPlayerPairCount = 0;
    std::size_t currentDamageBulletPairCount = 0;
    std::size_t currentWeakPointBulletPairCount = 0;
    std::size_t collisionEnterCount = 0;
    std::size_t collisionStayCount = 0;
    std::size_t collisionExitCount = 0;
    std::size_t bodyAndWeakPointSameBulletCount = 0;
    std::uint64_t collisionQueryFrameCount = 0;
    std::uint64_t totalCollisionQueryTestCount = 0;
    std::uint64_t totalCollisionEnterCount = 0;
    std::uint64_t totalCollisionStayCount = 0;
    std::uint64_t totalCollisionExitCount = 0;
    std::uint64_t totalBodyAndWeakPointSameBulletCount = 0;
    std::uint64_t duplicateCollisionQueryCount = 0;
    std::uint64_t lastPlayerBulletRuntimeId = 0;
    std::uint64_t playerHpChangeRequestCount = 0;
    std::uint64_t playerInvincibilityRequestCount = 0;
    std::uint64_t bulletKillRequestCount = 0;
    std::uint64_t bulletLifetimeChangeRequestCount = 0;
    std::uint64_t midbossHpChangeRequestCount = 0;
    std::uint64_t lastCollisionQueryFrameIndex = ~std::uint64_t{ 0 };
    KrakenTentacleCollisionRoleDiagnostics attackPlayerCollision{};
    KrakenTentacleCollisionRoleDiagnostics damageBulletCollision{};
    KrakenTentacleCollisionRoleDiagnostics weakPointBulletCollision{};
    std::size_t safetyRecoveryCount = 0;
    std::size_t modelLoadFailureCount = 0;
    std::size_t attackStartRejectedCount = 0;
    std::size_t outOfRangeChainCount = 0;
    KrakenColliderPhaseReason lastPhaseReason =
        KrakenColliderPhaseReason::kMotionStateInvalid;
    KrakenTentacleMidbossBoundsSnapshot sourceBounds{};
    KrakenTentacleMidbossBoundsSnapshot skinnedBounds{};
    bool boundsAbnormal = false;
    bool collisionQueryContextConnected = false;
    bool playerCollisionSnapshotValid = false;
    bool playerAlive = false;
    bool playerCollisionEnabled = false;
    bool bulletSnapshotUnchanged = true;
    bool gameplayRegistrationObserved = false;
    ReepEngine::Vector3 playerCollisionCenter{};
    float playerCollisionRadius = 0.0f;
};

enum class KrakenTentacleMidbossPendingCommand : std::uint8_t {
    kNone,
    kShow,
    kHide,
    kReturnToIdle,
    kStartAttack,
    kStopAttack,
    kReturnToBindPose,
    kResetState,
    kResetRuntime,
    kForceDefeat,
    kRecoverDefeat,
    kRestoreDefeatPosition,
    kTestBodyHitEffect,
    kTestWeakPointHitEffect,
    kTestDefeatEffect,
    kFacePlayer,
    kPlaceInFrontOfCamera,
    kResetAttackReachDiagnostics,
    kApplyRecommendedAttackPose,
    kResetDefeatVisibilityDiagnostics,
};

struct KrakenTentacleMidbossController::Impl {
    Impl();
    ~Impl();

    bool Initialize(ReepEngine::ModelCommon* modelCommon, ReepEngine::Object3dCommon* object3dCommon);
    bool FailInitialization(const std::string& message);
    void SetCamera(ReepEngine::Camera* camera);
    void SetCollisionQueryContext(
        const Player* playerValue,
        const PlayerBulletManager* playerBulletManagerValue,
        bool playerAliveValue);
    void SetAttackDamageContext(
        PlayerDamageFeedbackController* damageFeedbackControllerValue,
        PlayerDeathSequenceController* deathSequenceControllerValue,
        CombatEffectController* combatEffectControllerValue);
    void SetProjectileDamageContext(
        PlayerBulletManager* playerBulletManagerValue);
    void SetEffectContext(
        CombatEffectController* combatEffectControllerValue,
        EnemyDefeatEffectController* defeatEffectControllerValue,
        ImpactDistortionController* impactDistortionControllerValue);
    void Update(float scaledDeltaTime);
    void UpdateCollisionQuery();
    void UpdateProjectileDamage();
    void UpdateAttackDamage();
    void Draw();
    void DrawDebug(float viewX, float viewY, float viewWidth, float viewHeight) const;
    void DrawImGui();
    void Reset();
    void Finalize();

    bool ValidateLoadedAsset();
    bool CaptureBindPoseAndChains();
    bool RebuildColliderDefinitions();
    bool RestoreBindPose();
    bool ApplyCurrentPose();
    bool ValidateCurrentPose() const;
    bool UpdateCurrentPoseAndSkinning();
    void UpdateObjectTransform();
    void RefreshBoneSnapshots();
    void RefreshColliderSnapshots();
    void RefreshCollisionRegistrationState();
    void ResetCollisionQueryState(bool resetCumulativeDiagnostics);
    void DrawCollisionQueryImGui();
    void DrawAttackDamageImGui();
    void DrawProjectileDamageImGui();
    void DrawDefeatImGui();
    void DrawEffectImGui();
    void DrawAttackReachDiagnosticsImGui();
    void DrawWholeSlamDiagnosticsImGui();
    std::vector<KrakenProjectileEnterEvent>
        GetProjectileEnterEventsThisFrame() const;
    void ResetProjectileDamageState(bool resetSettings);
    void HealProjectileDamageHealth();
    bool BeginDefeat();
    bool CaptureDefeatFrozenPose();
    bool ApplyDefeatFrozenPose();
    void PrepareStageClearRetreat();
    void ApplyStageClearRetreatPose();
    bool UpdateDefeatMotion(float deltaTime);
    void ResetDefeatState(bool resetSettings, bool restoreWorldPosition);
    void RecoverFromDefeat();
    void AbortDefeatForHide();
    void ForceDefeatForDebug();
    void RestoreDefeatStartPosition();
    void ProcessDefeatEffectTest(bool weakPoint, bool defeatEffect);
    KrakenTentacleEffectPositionCandidates BuildHitEffectPositionCandidates(
        const KrakenProjectileEnterEvent& event) const;
    KrakenTentacleEffectPositionCandidates
        BuildDefeatEffectPositionCandidates() const;
    std::vector<KrakenAttackPlayerEnterEvent>
        GetAttackPlayerEnterEventsThisFrame() const;
    void BeginAttackDamageSequence();
    void InvalidateAttackDamageSequence();
    void ResetAttackDamageState(bool resetSettings, bool resetSequenceCounter);
    bool IsAttackDamagePhaseActive() const;
    void RefreshSkinningDiagnostics();
    void RefreshDrawDiagnostics();
    void RefreshPlacementDiagnostics();
    void RefreshAttackReachDiagnostics();
    void ProcessPendingCommand();
    void AdvanceState(float deltaTime);
    void EnterState(KrakenTentacleMidbossState state);
    void EnterHidden(const std::string& errorMessage, bool safetyRecovery);
    bool Show();
    void Hide();
    bool StartAttack(KrakenTentacleMidbossState initialState = KrakenTentacleMidbossState::kWindup);
    bool StartSweep();
    bool IsSweepState() const;
    bool SuppressSweepTarget(std::size_t chainIndex) const;
    bool CaptureSweepBand();
    bool ApplySweepPose();
    void DrawSweepWarning();
    void DrawSweepImGui();
    void StopAttack();
    void ReturnToIdle();
    void ReturnToBindPose();
    void ResetStateOnly();
    bool PlaceInFrontOfCamera(bool captureBase = true);
    void ApplyPendingPlacement();
    void DrawPlacementImGui();
    bool FacePlayer();
    void ApplyRecommendedPlacementSettings();
    void ApplyRecommendedAttackPoseSettings();
    void ResetAttackReachDiagnostics();
    bool CaptureAttackTargetSnapshot();
    void ClearAttackTargetSnapshot();
    void ResetWholeSlamDiagnostics();
    bool ApplyWholeSlamPoseToSkeleton(
        ReepEngine::Skeleton& targetSkeleton,
        std::size_t chainIndex,
        KrakenTentacleAttackPreviewPhase phase, float phaseTime, float poseIdleTime,
        const KrakenTentacleAttackPoseTotals& totals,
        const ReepEngine::Vector3& attackTarget,
        KrakenTentacleWholeSlamPoseDiagnostics* poseDiagnostics) const;
    void ResetDefeatVisibilityDiagnostics();

    KrakenTentacleAttackPreviewPhase GetAttackPhase() const;
    KrakenTentacleColliderAttackPhase GetColliderAttackPhase() const;
    float GetCurrentStateDuration() const;
    float GetSlamProgress() const;
    bool IsAttackState() const;
    bool IsDefeatState() const;
    bool IsVisible() const;

    // Ownership order is intentional. Reverse destruction releases Object,
    // then Model, then the Skeleton borrowed by the model.
    std::unique_ptr<ReepEngine::Skeleton> skeleton;
    std::unique_ptr<ReepEngine::GltfSkinnedModel> model;
    std::unique_ptr<ReepEngine::Object3d> object;

    ReepEngine::Object3dCommon* object3dCommon = nullptr;
    ReepEngine::Camera* camera = nullptr;
    const Player* collisionPlayer = nullptr;
    const PlayerBulletManager* collisionPlayerBulletManager = nullptr;
    PlayerBulletManager* projectileDamageBulletManager = nullptr;
    PlayerDamageFeedbackController* damageFeedbackController = nullptr;
    PlayerDeathSequenceController* deathSequenceController = nullptr;
    CombatEffectController* attackDamageEffectController = nullptr;
    bool collisionPlayerAlive = false;

    std::vector<KrakenTentacleMidbossBindLocalPose> bindPose;
    std::vector<ReepEngine::Vector3> bindLocalEulerRadians;
    std::vector<ReepEngine::Vector3> attackEntryPose;
    std::vector<KrakenTentacleChain> chains;
    std::vector<KrakenTentacleColliderDefinitionResult> colliderDefinitions;
    std::vector<KrakenTentacleMidbossBoneSnapshot> boneSnapshots;
    std::vector<KrakenTentacleMidbossCapsuleSnapshot> capsuleSnapshots;
    std::vector<KrakenTentacleMidbossTipSnapshot> tipSnapshots;
    std::vector<KrakenTentacleCollisionPairSnapshot>
        previousCollisionPairs;
    std::vector<KrakenTentacleCollisionPairSnapshot>
        currentCollisionPairs;
    std::vector<KrakenTentacleCollisionEventSnapshot>
        collisionFrameEvents;

    KrakenTentacleIdlePoseSettings idleSettings{};
    KrakenTentacleAttackSettings attackSettings{};
    KrakenTentacleColliderPhaseSettings colliderPhaseSettings{};
    KrakenTentacleMidbossDiagnostics diagnostics{};
    KrakenTentacleAttackDamageDiagnostics attackDamageDiagnostics{};
    KrakenTentacleMidbossHealth health{};
#ifdef USE_IMGUI
    bool debugHpOneEnabled = false;
#endif
    KrakenProjectileDamageDiagnostics projectileDamageDiagnostics{};
    KrakenTentacleDefeatSettings defeatSettings{};
    struct ClearRetreatArm {
        ReepEngine::Vector3 localSink{};
        float delay = 0.0f;
        bool visible = false;
    };
    std::vector<ClearRetreatArm> clearRetreatArms;
    float clearRetreatDuration = 0.0f;
    float clearRetreatElapsed = 0.0f;
    KrakenTentacleDefeatDiagnostics defeatDiagnostics{};
    // Session-only tuning survives Restart, including controller recreation.
    inline static KrakenTentaclePlacementSettings sPlacementSettings{};
    ReepEngine::Matrix4x4 placementBaseCameraWorld{};
    bool placementBaseValid = false;
    bool placementChangePending = false;
    KrakenTentaclePlacementDiagnostics placementDiagnostics{};
    KrakenTentacleAttackReachDiagnostics attackReachDiagnostics{};
    KrakenTentacleWholeSlamRuntimeDiagnostics wholeSlamDiagnostics{};
    struct SweepSettings {
        float pull = 0.25f;
        float warning = 0.85f;
        float strike = 0.35f;
        float withdraw = 0.22f;
        float counter = 1.45f;
        float restore = 0.28f;
        float bandHalfHeight = 0.48f;
    };
    static SweepSettings sSweepSettings;
    struct SweepRuntime {
        struct WarningEdge {
            float ndcY = 0.0f;
            float ndcDepth = 0.0f;
        };
        SweepSettings settings{};
        ReepEngine::Vector3 bandCenter{};
        ReepEngine::Vector3 right{};
        ReepEngine::Vector3 up{};
        WarningEdge warningTop{};
        WarningEdge warningBottom{};
        float entrySide = 1.0f;
        float launchX = 0.0f;
        float strikeEndX = 0.0f;
        float withdrawOffsetX = 0.0f;
        float damageStart = 0.0f;
        float damageEnd = 0.0f;
        ReepEngine::Vector3 previousStart{}, previousEnd{}, previousPlayer{};
        bool hasPreviousContactPose = false;
    } sweep;
    std::unique_ptr<ReepEngine::BeamBatchRenderer> sweepWarningRenderer;
    KrakenTentacleMidbossEffectController effectController{};
    KrakenTentacleMidbossPendingCommand pendingCommand =
        KrakenTentacleMidbossPendingCommand::kNone;

    KrakenTentacleMidbossState state = KrakenTentacleMidbossState::kHidden;
    std::size_t selectedAttackChainIndex = 0;
    float stateElapsedTime = 0.0f;
    float totalActiveTime = 0.0f;
    float idleTime = 0.0f;
    float attackElapsedTime = 0.0f;
    float lastScaledDeltaTime = 0.0f;

    ReepEngine::Vector3 worldPosition{};
    ReepEngine::Vector3 worldRotation{};
    float entranceVisualOffsetY = 0.0f;
    float entranceRiseDistance = 0.0f;
    bool entranceActive = false;
    ReepEngine::Vector3 worldScale{ 1.0f, 1.0f, 1.0f };
    ReepEngine::Matrix4x4 worldMatrix{};
    float colliderRadiusScale = 1.0f;
    float colliderGlobalRadiusScale = 1.0f;
    std::uint64_t collisionRegistrationGeneration = 1;
    KrakenAttackSequenceId attackSequenceCounter = 0;
    KrakenAttackSequenceId currentAttackSequenceId = 0;
    std::uint64_t lastProcessedAttackDamageQueryFrame = 0;
    std::uint64_t lastProcessedProjectileDamageFrame =
        ~std::uint64_t{ 0 };
    int attackDamage = 1;

    std::string requestedAssetPath;
    std::string resolvedAssetPath;
    std::string rootName;
    std::string lastError;
    std::string lastWarning;
    std::string lastCollisionQueryWarning;

    std::vector<std::uint64_t> consumedProjectileIds;
    std::vector<KrakenProjectileEnterEvent>
        aggregatedProjectileEventsThisFrame;
    std::vector<KrakenTentacleMidbossBindLocalPose> defeatFrozenPose;

    ReepEngine::Vector3 defeatStartWorldPosition{};
    std::uint64_t defeatSequenceId = 0;

    bool initialized = false;
    bool modelLoaded = false;
    bool skeletonValid = false;
    bool safetyStopped = false;
    bool idleSwayEnabled = true;
    bool showBones = false;
    bool showJoints = false;
    bool showColliders = false;
    bool showAttackColliders = true;
    bool showDamageColliders = true;
    bool showWeakPoints = true;
    bool showSelectedChainOnly = false;
    bool collisionQueryEnabled = true;
    bool attackDamageEnabled = false;
    bool projectileDamageEnabled = false;
    bool waveEncounterControlActive = false;
    bool projectileKillInProgress = false;
    bool projectileDamageFinalizing = false;
    bool defeatStarted = false;
    bool defeatCompleted = false;
    bool defeatFrozenPoseValid = false;
    bool defeatStartWorldPositionValid = false;
    bool defeatBeganThisUpdate = false;
    bool defeatFinalizing = false;
    bool hitAttemptConsumedThisAttack = false;
    bool damageAppliedThisAttack = false;
    bool damageBlockedThisAttack = false;
    bool exitObservedAfterHitAttempt = false;
};
