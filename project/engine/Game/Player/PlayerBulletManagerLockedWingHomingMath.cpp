#include "PlayerBulletManagerLockedWingHomingMath.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kMinimumVectorLength = 0.00001f;
constexpr float kMinimumAngle = 0.000001f;

ReepEngine::Vector3 Add(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

ReepEngine::Vector3 Scale(const ReepEngine::Vector3& value, float scale) {
    return { value.x * scale, value.y * scale, value.z * scale };
}

float Dot(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
}

ReepEngine::Vector3 Cross(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
    return {
        lhs.y * rhs.z - lhs.z * rhs.y,
        lhs.z * rhs.x - lhs.x * rhs.z,
        lhs.x * rhs.y - lhs.y * rhs.x,
    };
}

bool IsFinite(const ReepEngine::Vector3& value) {
    return std::isfinite(value.x)
        && std::isfinite(value.y)
        && std::isfinite(value.z);
}

bool TryNormalize(const ReepEngine::Vector3& value, ReepEngine::Vector3& normalized) {
    if (!IsFinite(value)) {
        return false;
    }
    const float lengthSquared = Dot(value, value);
    if (!std::isfinite(lengthSquared)
        || lengthSquared <= kMinimumVectorLength * kMinimumVectorLength) {
        return false;
    }
    normalized = Scale(value, 1.0f / std::sqrt(lengthSquared));
    return IsFinite(normalized);
}

bool TryMakeRotationAxis(
    const ReepEngine::Vector3& currentDirection,
    const ReepEngine::Vector3& referenceDirection,
    ReepEngine::Vector3& axis) {
    return TryNormalize(Cross(currentDirection, referenceDirection), axis);
}

bool TryMakeStableOppositeAxis(
    const ReepEngine::Vector3& currentDirection,
    const ReepEngine::Vector3& preferredUp,
    ReepEngine::Vector3& axis) {
    if (TryMakeRotationAxis(currentDirection, preferredUp, axis)) {
        return true;
    }
    if (TryMakeRotationAxis(
            currentDirection, { 0.0f, 1.0f, 0.0f }, axis)) {
        return true;
    }
    if (TryMakeRotationAxis(
            currentDirection, { 1.0f, 0.0f, 0.0f }, axis)) {
        return true;
    }
    return TryMakeRotationAxis(
        currentDirection, { 0.0f, 0.0f, 1.0f }, axis);
}

ReepEngine::Vector3 RotateAroundAxis(
    const ReepEngine::Vector3& direction,
    const ReepEngine::Vector3& axis,
    float angleRadians) {
    const float cosine = std::cos(angleRadians);
    const float sine = std::sin(angleRadians);
    return Add(
        Add(
            Scale(direction, cosine),
            Scale(Cross(axis, direction), sine)),
        Scale(axis, Dot(axis, direction) * (1.0f - cosine)));
}
} // namespace

namespace playerLockedWingHomingMath {

RotateDirectionResult RotateDirectionTowards(
    const ReepEngine::Vector3& currentDirection,
    const ReepEngine::Vector3& desiredDirection,
    float maximumTurnRadians,
    const ReepEngine::Vector3& preferredUp) {
    RotateDirectionResult result;
    ReepEngine::Vector3 current{};
    if (!TryNormalize(currentDirection, current)) {
        result.status = RotateDirectionStatus::kInvalidCurrentDirection;
        return result;
    }
    result.direction = current;

    ReepEngine::Vector3 desired{};
    if (!TryNormalize(desiredDirection, desired)) {
        result.status = RotateDirectionStatus::kInvalidDesiredDirection;
        return result;
    }
    if (!std::isfinite(maximumTurnRadians) || maximumTurnRadians < 0.0f) {
        result.status = RotateDirectionStatus::kInvalidMaximumTurn;
        return result;
    }

    result.directionDot = std::clamp(Dot(current, desired), -1.0f, 1.0f);
    result.angleRadians = std::acos(result.directionDot);
    if (result.angleRadians <= kMinimumAngle) {
        result.direction = desired;
        return result;
    }

    const float appliedTurn = (std::min)(
        maximumTurnRadians, result.angleRadians);
    result.appliedTurnRadians = appliedTurn;
    result.clampedByMaximumTurn =
        maximumTurnRadians + kMinimumAngle < result.angleRadians;
    if (!result.clampedByMaximumTurn) {
        result.direction = desired;
        return result;
    }
    if (appliedTurn <= kMinimumAngle) {
        return result;
    }

    ReepEngine::Vector3 axis{};
    if (!TryMakeRotationAxis(current, desired, axis)) {
        result.usedOppositeFallback = true;
        if (!TryMakeStableOppositeAxis(current, preferredUp, axis)) {
            result.status = RotateDirectionStatus::kInvalidCurrentDirection;
            return result;
        }
    }

    ReepEngine::Vector3 rotated{};
    if (!TryNormalize(
            RotateAroundAxis(current, axis, appliedTurn), rotated)) {
        result.status = RotateDirectionStatus::kInvalidCurrentDirection;
        return result;
    }
    result.direction = rotated;
    return result;
}

} // namespace playerLockedWingHomingMath
