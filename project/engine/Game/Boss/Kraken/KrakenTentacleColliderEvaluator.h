#pragma once

#include "Matrix4x4.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ReepEngine { struct Skeleton; }

enum class KrakenColliderPreviewRole : std::uint8_t {
    kAttack,
    kDamage,
    kWeakPoint,
};

enum class KrakenColliderPhaseReason : std::uint8_t {
    kDamageAlwaysActive,
    kWeakPointAlwaysActive,
    kAttackSlamLateActive,
    kAttackImpactHoldActive,
    kColliderDisabled,
    kColliderInvalid,
    kMotionStateInvalid,
    kPreviewDisconnected,
    kSafetyRecovery,
    kNotAttackMotionMode,
    kAttackChainOutOfRange,
    kDifferentAttackChain,
    kWindupInactive,
    kWindupHoldInactive,
    kSlamBeforeThreshold,
    kInvalidSlamDuration,
    kImpactHoldDisabled,
    kLoopWaitInactive,
    kRecoveryInactive,
    kCompletedInactive,
    kUnknownPhase,
    kUnknownRole,
};

enum class KrakenTentacleColliderDefinitionError : std::uint8_t {
    kNone,
    kChainOutOfRange,
    kChainEmpty,
    kBindTipPositionNotFinite,
    kInvalidJointIndex,
};

struct KrakenTentacleCapsuleColliderDefinition {
    std::uint32_t colliderIndex = 0;
    std::uint32_t chainIndex = 0;
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kDamage;
    int startJointIndex = -1;
    int endJointIndex = -1;
    float normalizedStart = 0.0f;
    float normalizedEnd = 0.0f;
    float recommendedLocalRadius = 0.25f;
};

struct KrakenTentacleTipSphereColliderDefinition {
    std::uint32_t chainIndex = 0;
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kWeakPoint;
    int tipJointIndex = -1;
    float recommendedLocalRadius = 0.30f;
    ReepEngine::Vector3 bindTipSkeletonPosition{};
};

struct KrakenTentacleColliderDefinitionResult {
    std::vector<KrakenTentacleCapsuleColliderDefinition> capsules;
    KrakenTentacleTipSphereColliderDefinition tipSphere{};
    KrakenTentacleColliderDefinitionError error =
        KrakenTentacleColliderDefinitionError::kNone;
    bool valid = false;
};

struct KrakenTentacleCapsuleColliderEvaluation {
    ReepEngine::Vector3 worldStart{};
    ReepEngine::Vector3 worldEnd{};
    ReepEngine::Vector3 worldCenter{};
    ReepEngine::Vector3 worldDirection{ 0.0f, 1.0f, 0.0f };
    float worldLength = 0.0f;
    float worldRadius = 0.0f;
    bool startJointValid = false;
    bool endJointValid = false;
    bool positionsFinite = false;
    bool radiusFinite = false;
    bool radiusPositive = false;
    bool zeroLength = false;
    bool valid = false;
};

struct KrakenTentacleTipSphereColliderEvaluation {
    ReepEngine::Vector3 worldPosition{};
    ReepEngine::Vector3 bindWorldPosition{};
    float distanceFromBind = 0.0f;
    float worldRadius = 0.0f;
    bool jointValid = false;
    bool positionsFinite = false;
    bool radiusFinite = false;
    bool radiusPositive = false;
    bool valid = false;
};

enum class KrakenTentacleColliderAttackPhase : std::uint8_t {
    kWindup,
    kWindupHold,
    kSlam,
    kImpactHold,
    kRecovery,
    kCompleted,
    kInvalid = 0xff,
};

struct KrakenTentacleColliderPhaseState {
    KrakenTentacleColliderAttackPhase phase =
        KrakenTentacleColliderAttackPhase::kInvalid;
    std::size_t chainCount = 0;
    std::size_t selectedChainIndex = 0;
    float motionElapsedTime = 0.0f;
    float phaseElapsedTime = 0.0f;
    float phaseDuration = 0.0f;
    float phaseNormalizedTime = 0.0f;
    float slamDuration = 0.0f;
    bool connected = false;
    bool safetyRecovery = false;
    bool motionStateValid = false;
    bool attackMotionActive = false;
    bool waitingForLoop = false;
};

struct KrakenTentacleColliderPhaseSettings {
    float attackActiveStartRatio = 0.65f;
    bool impactHoldActive = true;
};

struct KrakenTentacleColliderPhaseContext {
    KrakenTentacleColliderPhaseState state{};
    KrakenTentacleColliderPhaseSettings settings{};
    float slamProgress = 0.0f;
    bool snapshotScalarsFinite = false;
    bool phaseKnown = false;
    bool selectedChainValid = false;
    bool slamDurationValid = false;
};

struct KrakenTentacleColliderPhaseEvaluation {
    bool active = false;
    KrakenColliderPhaseReason reason =
        KrakenColliderPhaseReason::kMotionStateInvalid;
};

// The weak point uses the same middle bone(s) as the central lock marker.
bool TryGetKrakenTentacleWeakPointSkeletonPosition(
    const ReepEngine::Skeleton& skeleton,
    const std::vector<int>& chainJoints,
    ReepEngine::Vector3& position);

KrakenTentacleColliderDefinitionResult
BuildKrakenTentacleColliderDefinitions(
    std::uint32_t detectedChainCount,
    std::uint32_t chainIndex,
    const std::vector<int>& chainJoints,
    int skeletonRootJointIndex,
    std::size_t skeletonJointCount,
    const ReepEngine::Vector3& bindTipSkeletonPosition);

KrakenTentacleCapsuleColliderEvaluation
EvaluateKrakenTentacleCapsuleCollider(
    const ReepEngine::Skeleton& skeleton,
    const ReepEngine::Matrix4x4& worldMatrix,
    int skeletonRootJointIndex,
    int startJointIndex,
    int endJointIndex,
    float localRadius,
    float radiusScale,
    float globalRadiusScale);

KrakenTentacleTipSphereColliderEvaluation
EvaluateKrakenTentacleTipSphereCollider(
    const ReepEngine::Skeleton& skeleton,
    const ReepEngine::Matrix4x4& worldMatrix,
    int skeletonRootJointIndex,
    const std::vector<int>& chainJoints,
    const ReepEngine::Vector3& bindTipSkeletonPosition,
    bool hasBindTipPosition,
    float localRadius,
    float radiusScale,
    float globalRadiusScale);

KrakenTentacleColliderPhaseSettings
SanitizeKrakenTentacleColliderPhaseSettings(
    const KrakenTentacleColliderPhaseSettings& settings);

KrakenTentacleColliderPhaseContext
BuildKrakenTentacleColliderPhaseContext(
    const KrakenTentacleColliderPhaseState& state,
    const KrakenTentacleColliderPhaseSettings& settings);

KrakenTentacleColliderPhaseEvaluation
EvaluateKrakenTentacleColliderPhase(
    KrakenColliderPreviewRole role,
    bool enabled,
    bool valid,
    std::size_t colliderChainIndex,
    const KrakenTentacleColliderPhaseContext& context);

const char* GetKrakenTentacleColliderDefinitionErrorJapaneseLabel(
    KrakenTentacleColliderDefinitionError error);
