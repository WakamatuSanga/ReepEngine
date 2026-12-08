#pragma once

#include <memory>

class Camera;
class DirectXCommon;
class Model;
class Object3dCommon;
class SpriteCommon;
class SrvManager;
struct Matrix4x4;
struct Vector3;
struct Vector4;

class CarrierCaptureSequence {
public:
    CarrierCaptureSequence();
    ~CarrierCaptureSequence();

    bool Initialize(Object3dCommon& objects, DirectXCommon& dx, SrvManager& srv,
        Camera& camera, SpriteCommon& sprites, const Model& hull, float hullScale);
    void Start(const Vector3& position, const Matrix4x4& rotation);
    void Reset();
    void Advance(float deltaTime);
    void Update(const Camera* followCamera);
    void Draw() const;
    void DrawEffects() const;
    void DrawLetterbox() const;
    bool IsLetterboxActive() const;

    Vector3 GetHullPosition() const;
    Matrix4x4 GetHullRotation() const;
    Vector3 GetEmergenceOrigin() const;
    bool GetCloudOpening(Vector4& centerRadius, Vector4& directionStrength) const;
    bool HasIntactHull() const;
    bool ShowsAircraft() const;
    bool IsEmergenceDue() const;
    bool IsFinished() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
