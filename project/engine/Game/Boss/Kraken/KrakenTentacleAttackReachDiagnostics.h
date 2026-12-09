#pragma once

#include "Matrix4x4.h"

#include <array>
#include <cstddef>
#include <cstdint>

constexpr std::size_t kKrakenTentacleReachChainCount = 4;

enum class KrakenTentacleReachPoseSample : std::uint8_t {
    kBind,
    kWindup,
    kSlamStart,
    kSlamThreeQuarter,
    kSlamThreshold,
    kSlamEnd,
    kImpactHold,
    kRecovery,
    kCount,
};

struct KrakenTentacleReachPhaseDiagnostics {
    ReepEngine::Vector3 tipWorldPosition{};
    ReepEngine::Vector3 finalMovableBoneWorldPosition{};
    ReepEngine::Vector3 attackCapsuleStart{};
    ReepEngine::Vector3 attackCapsuleEnd{};
    ReepEngine::Vector3 attackCapsuleDirection{};
    ReepEngine::Vector3 nearestPlayerPosition{};
    float playerCenterDistance = 0.0f;
    float movementRegionDistance = 0.0f;
    bool valid = false;
};

struct KrakenTentacleReachChainDiagnostics {
    std::array<KrakenTentacleReachPhaseDiagnostics,
        static_cast<std::size_t>(KrakenTentacleReachPoseSample::kCount)>
        phaseSamples{};
    ReepEngine::Vector3 rootWorldPosition{};
    ReepEngine::Vector3 currentTipWorldPosition{};
    ReepEngine::Vector3 currentFinalMovableBoneWorldPosition{};
    ReepEngine::Vector3 currentAttackCapsuleStart{};
    ReepEngine::Vector3 currentAttackCapsuleEnd{};
    ReepEngine::Vector3 currentAttackCapsuleDirection{};
    ReepEngine::Vector3 bindToSlamTipDirection{};
    ReepEngine::Vector3 bindTipToPlayerDirection{};
    ReepEngine::Vector3 nearestReachablePlayerPosition{};
    ReepEngine::Vector3 farthestReachablePlayerPosition{};
    float tipPlayerDirectionDot = 0.0f;
    float minimumActiveDistance = 0.0f;
    float maximumActiveDistance = 0.0f;
    float combinedRadius = 0.0f;
    float attackCapsuleRadius = 0.0f;
    bool currentValid = false;
    bool predictionValid = false;
    bool reachesMovementRegion = false;
    bool avoidableInMovementRegion = false;
};

struct KrakenTentacleAttackReachDiagnostics {
    std::array<KrakenTentacleReachChainDiagnostics,
        kKrakenTentacleReachChainCount> chains{};
    ReepEngine::Vector3 playerMovementMinimum{};
    ReepEngine::Vector3 playerMovementMaximum{};
    ReepEngine::Vector3 playerMovementCenter{};
    ReepEngine::Vector3 playerMovementLeft{};
    ReepEngine::Vector3 playerMovementRight{};
    ReepEngine::Vector3 playerMovementTop{};
    ReepEngine::Vector3 playerMovementBottom{};
    ReepEngine::Vector3 cameraRight{};
    ReepEngine::Vector3 cameraUp{};
    ReepEngine::Vector3 predictedAttackTargetPosition{};
    ReepEngine::Matrix4x4 predictionWorldMatrix{};
    float playerMoveLimitX = 0.0f;
    float playerMoveLimitY = 0.0f;
    float playerRadius = 0.0f;
    float predictedPrimarySign = 0.0f;
    float predictedSecondarySign = 0.0f;
    float predictedSlamPrimaryDegrees = 0.0f;
    float predictedSlamSecondaryDegrees = 0.0f;
    float predictedTipBias = 0.0f;
    std::uint32_t predictedFixedLeadingBoneCount = 0;
    std::uint32_t reachableChainMask = 0;
    std::uint32_t avoidableChainMask = 0;
    bool playerMovementRegionValid = false;
    bool predictionValid = false;
};
