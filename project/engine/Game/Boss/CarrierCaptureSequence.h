#pragma once

#include <memory>

namespace ReepEngine {
class Camera;
class DirectXCommon;
class Model;
class Object3dCommon;
class SpriteCommon;
class SrvManager;
struct Matrix4x4;
struct Vector3;
struct Vector4;
}

class CarrierCaptureSequence {
public:
    CarrierCaptureSequence();
    ~CarrierCaptureSequence();

    bool Initialize(ReepEngine::Object3dCommon& objects, ReepEngine::DirectXCommon& dx, ReepEngine::SrvManager& srv,
        ReepEngine::Camera& camera, ReepEngine::SpriteCommon& sprites, const ReepEngine::Model& hull, float hullScale);
    void Start(const ReepEngine::Vector3& position, const ReepEngine::Matrix4x4& rotation);
    void Reset();
    void Advance(float deltaTime);
    void Update(const ReepEngine::Camera* followCamera);
    void Draw() const;
    void DrawEffects() const;
    void DrawLetterbox() const;
    bool IsLetterboxActive() const;

    ReepEngine::Vector3 GetHullPosition() const;
    ReepEngine::Matrix4x4 GetHullRotation() const;
    ReepEngine::Vector3 GetEmergenceOrigin() const;
    bool GetCloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const;
    bool HasIntactHull() const;
    bool ShowsAircraft() const;
    bool IsEmergenceDue() const;
    bool IsFinished() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
