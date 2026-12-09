#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <cstdint>
#include <memory>

namespace ReepEngine {
class Camera;
class DirectXCommon;
}
class LockedWingMissileExhaustController;
namespace ReepEngine {
class Object3d;
class Object3dCommon;
class SrvManager;
}

// Display only: no gameplay bullets, targets, or collision registration.
class TitleMissilePresentation {
public:
    TitleMissilePresentation();
    ~TitleMissilePresentation();
    void Initialize(ReepEngine::Object3dCommon* objectCommon, ReepEngine::DirectXCommon* dxCommon,
        ReepEngine::SrvManager* srvManager, ReepEngine::Camera* camera);
    void Finalize();
    void Update(float deltaTime, const ReepEngine::Transform& aircraftTransform);
    void DrawModels();
    void DrawExhaust();

private:
    struct Missile {
        std::unique_ptr<ReepEngine::Object3d> object;
        ReepEngine::Vector3 position{};
        ReepEngine::Vector3 forward{ 0.0f, 0.0f, 1.0f };
        float age = 0.0f;
        uint64_t exhaustHandle = 0;
        bool active = false;
    };
    void Launch(const ReepEngine::Transform& aircraftTransform);

    ReepEngine::Object3dCommon* objectCommon_ = nullptr;
    std::unique_ptr<LockedWingMissileExhaustController> exhaust_;
    std::array<Missile, 4> missiles_{};
    float nextLaunchRemaining_ = 0.0f;
};
