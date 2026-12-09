#pragma once
#include <array>
#include <vector>

namespace ReepEngine {
struct Vector3;
struct Transform;
struct Skeleton;
}
struct KrakenTentacleChain;
namespace ReepEngine { class Camera; }
ReepEngine::Vector3 PlaceTitleForegroundCloud(const ReepEngine::Camera& camera, const ReepEngine::Transform& aircraft, const ReepEngine::Vector3& halfExtents);
// Title-only screen layout; omitted JSON fields use these defaults.
struct TitleForegroundSideSettings {
    float centerX;
    float rootY = 1.10f;
    float height = 1.03f;
    float width = 1.0f;
    float yaw;
    float lean = 0.0f;
};
struct TitleForegroundLayoutSettings {
    std::array<TitleForegroundSideSettings, 2> sides{{
        {0.065f, 1.10f, 1.03f, 1.0f, 0.90f, 0.0f},
        {0.935f, 1.10f, 1.03f, 1.0f, -0.90f, 0.0f}
    }};
};
const TitleForegroundLayoutSettings& GetTitleForegroundLayoutSettings();
bool SetTitleForegroundLayoutSettings(const TitleForegroundLayoutSettings& settings);
bool LoadTitleForegroundLayoutSettings(const char* path);
bool SaveTitleForegroundLayoutSettings(const char* path);
// Rest locals are immutable; every pose is evaluated from them, never accumulated.
bool BuildTitleForegroundPose(ReepEngine::Skeleton& skeleton, const std::vector<ReepEngine::Transform>& rest,
    const std::vector<KrakenTentacleChain>& chains, float time,
    const std::array<float, 2>& rise, float aspect, float fov);
