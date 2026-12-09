#pragma once

#include "Matrix4x4.h"

struct KrakenTentacleCollisionQueryResult {
    ReepEngine::Vector3 closestPoint{};
    float centerDistance = 0.0f;
    float radiusSum = 0.0f;
    bool valid = false;
    bool intersecting = false;
};

// Let an incoming projectile reach a weak sphere recessed inside a damage capsule.
bool ShouldDeferKrakenBodyHitForWeakPoint(
    const KrakenTentacleCollisionQueryResult& bodyHit,
    const ReepEngine::Vector3& projectilePosition,
    const ReepEngine::Vector3& projectileVelocity,
    float projectileRadius,
    const ReepEngine::Vector3& weakPointCenter,
    float weakPointRadius);

KrakenTentacleCollisionQueryResult QueryKrakenCapsuleSphereIntersection(
    const ReepEngine::Vector3& capsuleStart,
    const ReepEngine::Vector3& capsuleEnd,
    float capsuleRadius,
    const ReepEngine::Vector3& sphereCenter,
    float sphereRadius);

KrakenTentacleCollisionQueryResult QueryKrakenSphereSphereIntersection(
    const ReepEngine::Vector3& firstCenter,
    float firstRadius,
    const ReepEngine::Vector3& secondCenter,
    float secondRadius);

KrakenTentacleCollisionQueryResult QueryKrakenCapsuleSweptSphereIntersection(
    const ReepEngine::Vector3& capsuleStart, const ReepEngine::Vector3& capsuleEnd, float capsuleRadius,
    const ReepEngine::Vector3& sweepStart, const ReepEngine::Vector3& sweepEnd, float sphereRadius);

KrakenTentacleCollisionQueryResult QueryKrakenMovingCapsuleSphereIntersection(
    const ReepEngine::Vector3& previousStart, const ReepEngine::Vector3& previousEnd,
    const ReepEngine::Vector3& currentStart, const ReepEngine::Vector3& currentEnd, float capsuleRadius,
    const ReepEngine::Vector3& previousSphere, const ReepEngine::Vector3& currentSphere, float sphereRadius);
