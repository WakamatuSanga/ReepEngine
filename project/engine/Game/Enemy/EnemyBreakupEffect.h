#pragma once

#include "Engine/Math/Matrix4x4.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace ReepEngine {
class Camera;
class Model;
class Object3d;
class Object3dCommon;
}

struct EnemyBreakupPose {
    ReepEngine::Transform transform{};
    ReepEngine::Vector3 velocity{};
    bool boxVisual = false;
};

class EnemyBreakupEffect {
public:
    EnemyBreakupEffect(ReepEngine::Object3dCommon* objects, ReepEngine::Camera* camera);
    ~EnemyBreakupEffect();

    bool Prepare();
    bool Spawn(const EnemyBreakupPose& pose);
    void SetWind(const ReepEngine::Vector3& direction) { wind_ = direction; }
    void Update(float deltaTime);
    void Draw();
    void DrawImGui();

private:
    static constexpr size_t kFragmentCount = 3;
    static constexpr size_t kCapacity = 24;

    struct Fragment {
        std::unique_ptr<ReepEngine::Object3d> object;
        ReepEngine::Vector3 position{};
        ReepEngine::Vector3 velocity{};
    };

    struct Breakup {
        std::array<Fragment, kFragmentCount> fragments;
        EnemyBreakupPose pose{};
        ReepEngine::Matrix4x4 orientation{};
        ReepEngine::Vector3 windVelocity{};
        float age = 0.0f;
        bool active = false;
        bool firstUpdate = false;
    };

    void UpdateFragment(Breakup& breakup, size_t index, float previousAge, const ReepEngine::Vector3& windDisplacement);

    ReepEngine::Object3dCommon* objects_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    std::array<ReepEngine::Model*, kFragmentCount> shells_{};
    std::array<ReepEngine::Model*, kFragmentCount> cutFaces_{};
    ReepEngine::Model* box_ = nullptr;
    std::array<Breakup, kCapacity> breakups_{};
    ReepEngine::Vector3 wind_{};
    uint64_t droppedCount_ = 0;
    bool prepared_ = false;
};
