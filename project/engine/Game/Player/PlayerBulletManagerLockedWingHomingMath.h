#pragma once

#include "Engine/Math/Matrix4x4.h"

namespace playerLockedWingHomingMath {

enum class RotateDirectionStatus {
    kSuccess,
    kInvalidCurrentDirection,
    kInvalidDesiredDirection,
    kInvalidMaximumTurn,
};

struct RotateDirectionResult {
    ReepEngine::Vector3 direction{ 0.0f, 0.0f, 1.0f };
    float directionDot = 1.0f;
    float angleRadians = 0.0f;
    float appliedTurnRadians = 0.0f;
    bool usedOppositeFallback = false;
    bool clampedByMaximumTurn = false;
    RotateDirectionStatus status = RotateDirectionStatus::kSuccess;
};

RotateDirectionResult RotateDirectionTowards(
    const ReepEngine::Vector3& currentDirection,
    const ReepEngine::Vector3& desiredDirection,
    float maximumTurnRadians,
    const ReepEngine::Vector3& preferredUp);

} // namespace playerLockedWingHomingMath
