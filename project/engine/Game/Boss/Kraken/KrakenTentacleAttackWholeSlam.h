#pragma once

#include "Engine/Game/Boss/Kraken/KrakenTentaclePoseEvaluator.h"

#include <cstddef>
#include <cstdint>

namespace ReepEngine { struct Skeleton; }

// Small distributed lag, zero at phase boundaries and at the targeted Slam endpoint.
float EvaluateKrakenTentacleSlamFlex(
    KrakenTentacleAttackPreviewPhase phase, float progress, float upperPosition);

struct KrakenTentacleWholeSlamTargetSettings {
    float hingeGain = 1.0f;
    float minimumHingeDegrees = 0.0f;
    float maximumHingeDegrees = 85.0f;
};

struct KrakenTentacleWholeSlamPoseDiagnostics {
    ReepEngine::Vector3 pivotWorldPosition{};
    ReepEngine::Vector3 bindTipWorldPosition{};
    ReepEngine::Vector3 tipWorldPosition{};
    ReepEngine::Vector3 bindTentacleWorldDirection{};
    ReepEngine::Vector3 tentacleWorldDirection{};
    ReepEngine::Vector3 targetWorldDirection{};
    ReepEngine::Vector3 hingeWorldAxis{};
    ReepEngine::Vector3 hingeParentLocalAxis{};
    int pivotJointIndex = -1;
    int pivotParentJointIndex = -1;
    float targetAlignmentDegrees = 0.0f;
    float configuredWindupDegrees = -25.0f;
    float configuredSlamDegrees = 80.0f;
    float requiredHingeDegrees = 0.0f;
    float targetHingeDegrees = 0.0f;
    float fixedHingeOvershootDegrees = 0.0f;
    float targetHingeOvershootDegrees = 0.0f;
    float hingeGain = 1.0f;
    float minimumHingeDegrees = 0.0f;
    float maximumHingeDegrees = 85.0f;
    float slamProgress = 0.0f;
    float appliedMainHingeDegrees = 0.0f;
    float appliedUpperBendDegrees = 0.0f;
    bool targetValid = false;
    bool mainHingeApplied = false;
    bool finite = false;
    bool valid = false;
};

struct KrakenTentacleWholeSlamRuntimeDiagnostics {
    KrakenTentacleWholeSlamTargetSettings targetSettings{};
    KrakenTentacleWholeSlamPoseDiagnostics pose{};
    ReepEngine::Vector3 attackTargetWorldPosition{};
    std::uint64_t attackSequenceId = 0;
    std::uint64_t targetCaptureCount = 0;
    std::size_t chainIndex = 0;
    bool attackTargetSnapshotValid = false;
};

bool BuildKrakenTentacleWholeSlamPose(
    const KrakenTentacleAttackSettings& settings,
    const KrakenTentacleWholeSlamTargetSettings& targetSettings,
    KrakenTentacleAttackPreviewPhase phase,
    const KrakenTentacleAttackPoseTotals& totals,
    const std::vector<int>& chainJoints,
    const std::vector<ReepEngine::Vector3>& bindLocalEulerRadians,
    const ReepEngine::Skeleton& bindSkeleton,
    const ReepEngine::Matrix4x4& modelWorldMatrix,
    const ReepEngine::Vector3& attackTargetWorldPosition,
    KrakenTentacleAttackPoseResult& outPose,
    KrakenTentacleWholeSlamPoseDiagnostics& outDiagnostics);
