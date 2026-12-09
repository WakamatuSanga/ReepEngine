#include "ProjectileHitBox.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace ReepEngine {

namespace {
using namespace DirectX;

float Dot(const Vector3& a, const Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector3 Scale(const Vector3& v, float s) { return {v.x * s, v.y * s, v.z * s}; }
Vector3 Subtract(const Vector3& a, const Vector3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float Length(const Vector3& v) { return std::sqrt(Dot(v, v)); }

Vector3 Lerp(const Vector3& a, const Vector3& b, float t) {
    return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t)};
}

Vector3 Unit(const Vector3& v, const Vector3& fallback) {
    const float length = Length(v);
    return length > 0.000001f ? Scale(v, 1.0f / length) : fallback;
}

float ProjectHalfSize(const Vector3& direction, const std::array<Vector3, 3>& axes, const Vector3& halfSize) {
    return std::abs(Dot(direction, axes[0])) * halfSize.x
         + std::abs(Dot(direction, axes[1])) * halfSize.y
         + std::abs(Dot(direction, axes[2])) * halfSize.z;
}

XMVECTOR RotationOf(const ProjectileHitBox& box) {
    const auto& a = box.axis;
    return XMQuaternionNormalize(XMQuaternionRotationMatrix(XMMatrixSet(
        a[0].x, a[0].y, a[0].z, 0.0f,
        a[1].x, a[1].y, a[1].z, 0.0f,
        a[2].x, a[2].y, a[2].z, 0.0f,
        0.0f,   0.0f,   0.0f,   1.0f)));
}

struct BoxMotion {
    const ProjectileHitBox& first;
    const ProjectileHitBox& last;
    XMVECTOR firstRotation;
    XMVECTOR lastRotation;
    float angularTravel;
    float radius;

    BoxMotion(const ProjectileHitBox& start, const ProjectileHitBox& end)
        : first(start), last(end), firstRotation(RotationOf(start)), lastRotation(RotationOf(end)),
          radius((std::max)(Length(start.halfSize), Length(end.halfSize))) {
        const XMVECTOR relative = XMQuaternionMultiply(XMQuaternionConjugate(firstRotation), lastRotation);
        angularTravel = 2.0f * std::atan2(XMVectorGetX(XMVector3Length(relative)), std::abs(XMVectorGetW(relative)));
    }

    ProjectileHitBox At(float t) const {
        if (t <= 0.0f) return first;
        if (t >= 1.0f) return last;
        ProjectileHitBox box{Lerp(first.center, last.center, t), Lerp(first.halfSize, last.halfSize, t), first.axis};
        if (angularTravel > 0.000001f) {
            const auto rotation = XMMatrixRotationQuaternion(XMQuaternionSlerp(firstRotation, lastRotation, t));
            for (size_t axis = 0; axis < box.axis.size(); ++axis) {
                const auto row = rotation.r[axis];
                box.axis[axis] = {XMVectorGetX(row), XMVectorGetY(row), XMVectorGetZ(row)};
            }
        }
        return box;
    }
};

struct SweepInterval {
    float first = 0.0f;
    float last = 1.0f;

    // 分離軸上の片側条件。等号は接触として扱う。
    bool Clip(float start, float end) {
        if (start > 0.0f && end > 0.0f) return false;
        if (start > 0.0f) first = (std::max)(first, start / (start - end));
        if (end > 0.0f) last = (std::min)(last, start / (start - end));
        return first <= last;
    }
};

std::optional<float> FindContact(const BoxMotion& a, const BoxMotion& b, float start, float end) {
    constexpr float kContactTolerance = 0.0001f;
    const float middle = (start + end) * 0.5f;
    const auto boxA = a.At(middle);
    const auto boxB = b.At(middle);
    const Vector3 from = Lerp(Subtract(b.first.center, a.first.center), Subtract(b.last.center, a.last.center), start);
    const Vector3 to = Lerp(Subtract(b.first.center, a.first.center), Subtract(b.last.center, a.last.center), end);
    const Vector3 firstA = Lerp(a.first.halfSize, a.last.halfSize, start);
    const Vector3 lastA = Lerp(a.first.halfSize, a.last.halfSize, end);
    const Vector3 firstB = Lerp(b.first.halfSize, b.last.halfSize, start);
    const Vector3 lastB = Lerp(b.first.halfSize, b.last.halfSize, end);

    // 中点の姿勢で連続SATをかけ、回転による頂点の最大移動量を加えて候補を絞る。
    // 平行移動は速度で刻まず、時刻の区間を直接解くので高速弾も拾う。
    const float angularPadding = (end - start) * 0.5f * (a.angularTravel * a.radius + b.angularTravel * b.radius);
    SweepInterval interval;
    const auto clipAxis = [&](const Vector3& rawAxis) {
        const float length = Length(rawAxis);
        if (length <= 0.000001f) return true;
        const Vector3 axis = Scale(rawAxis, 1.0f / length);
        const float p0 = Dot(from, axis);
        const float p1 = Dot(to, axis);
        const float r0 = ProjectHalfSize(axis, boxA.axis, firstA) + ProjectHalfSize(axis, boxB.axis, firstB) + angularPadding;
        const float r1 = ProjectHalfSize(axis, boxA.axis, lastA) + ProjectHalfSize(axis, boxB.axis, lastB) + angularPadding;
        return interval.Clip(p0 - r0, p1 - r1) && interval.Clip(-p0 - r0, -p1 - r1);
    };
    for (const auto& axis : boxA.axis) if (!clipAxis(axis)) return std::nullopt;
    for (const auto& axis : boxB.axis) if (!clipAxis(axis)) return std::nullopt;
    for (const auto& axisA : boxA.axis) {
        for (const auto& axisB : boxB.axis) {
            if (!clipAxis(matrixMath::Cross(axisA, axisB))) return std::nullopt;
        }
    }

    if (angularPadding <= kContactTolerance || middle <= start || middle >= end) {
        return std::lerp(start, end, interval.first);
    }
    if (interval.first <= 0.5f) {
        if (const auto contact = FindContact(a, b, start, middle)) return contact;
    }
    if (interval.last >= 0.5f) return FindContact(a, b, middle, end);
    return std::nullopt;
}
} // namespace

ProjectileHitBox MakeProjectileHitBox(const Matrix4x4& boxToWorld, const Vector3& halfSize) {
    const auto& m = boxToWorld.m;
    const std::array<Vector3, 3> basis{{{m[0][0], m[0][1], m[0][2]},
        {m[1][0], m[1][1], m[1][2]}, {m[2][0], m[2][1], m[2][2]}}};
    const Vector3 x = Unit(basis[0], {1, 0, 0});
    const Vector3 y = Unit(Subtract(basis[1], Scale(x, Dot(x, basis[1]))), {0, 1, 0});
    const Vector3 z = matrixMath::Cross(x, y);
    // 非一様スケールでは斜めの翼箱がせん断するため、変換後の頂点をこの直交基底で包む。
    return {{m[3][0], m[3][1], m[3][2]},
        {ProjectHalfSize(x, basis, halfSize), ProjectHalfSize(y, basis, halfSize), ProjectHalfSize(z, basis, halfSize)},
        {x, y, z}};
}

ProjectileHitBox InterpolateProjectileHitBox(const ProjectileHitBox& first, const ProjectileHitBox& last, float t) {
    return BoxMotion(first, last).At(t);
}

std::optional<float> SweepProjectileHitBoxes(const ProjectileHitBox& firstA, const ProjectileHitBox& lastA,
    const ProjectileHitBox& firstB, const ProjectileHitBox& lastB) {
    const Vector3 start = Subtract(firstB.center, firstA.center);
    const Vector3 end = Subtract(lastB.center, lastA.center);
    const Vector3 travel = Subtract(end, start);
    const float lengthSquared = Dot(travel, travel);
    const float t = lengthSquared > 0.0f ? std::clamp(-Dot(start, travel) / lengthSquared, 0.0f, 1.0f) : 0.0f;
    const Vector3 closest = Lerp(start, end, t);
    // 球は候補を絞るためだけに使い、各箱の角まで含める。
    const float radius = (std::max)(Length(firstA.halfSize), Length(lastA.halfSize))
        + (std::max)(Length(firstB.halfSize), Length(lastB.halfSize)) + 0.0001f;
    if (Dot(closest, closest) > radius * radius) return std::nullopt;
    return FindContact(BoxMotion(firstA, lastA), BoxMotion(firstB, lastB), 0.0f, 1.0f);
}

Vector3 ProjectileHitBox::GetCorner(unsigned index) const {
    const Vector3 signedSize{index & 1u ? halfSize.x : -halfSize.x, index & 2u ? halfSize.y : -halfSize.y,
        index & 4u ? halfSize.z : -halfSize.z};
    return {center.x + axis[0].x * signedSize.x + axis[1].x * signedSize.y + axis[2].x * signedSize.z,
        center.y + axis[0].y * signedSize.x + axis[1].y * signedSize.y + axis[2].y * signedSize.z,
        center.z + axis[0].z * signedSize.x + axis[1].z * signedSize.y + axis[2].z * signedSize.z};
}

} // namespace ReepEngine

std::optional<PlayerBoxContact> SweepProjectileAgainstPlayer(const PlayerProjectileHitBoxes& firstPlayer,
    const PlayerProjectileHitBoxes& lastPlayer, const ReepEngine::ProjectileHitBox& first, const ReepEngine::ProjectileHitBox& last) {
    std::optional<PlayerBoxContact> earliest;
    for (size_t i = 0; i < firstPlayer.parts.size(); ++i) {
        const auto fraction = ReepEngine::SweepProjectileHitBoxes(firstPlayer.parts[i], lastPlayer.parts[i], first, last);
        if (fraction && (!earliest || *fraction < earliest->fraction)) {
            earliest = PlayerBoxContact{*fraction, i};
        }
    }
    return earliest;
}
