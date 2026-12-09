#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstddef>
#include <string>

namespace ReepEngine { class Camera; }
class EnemyManager;
namespace ReepEngine { class LevelSceneRuntime; }

class StartupEnemySpawnController {
public:
    StartupEnemySpawnController();
    ~StartupEnemySpawnController();

    void Initialize(EnemyManager* enemyManager, ReepEngine::LevelSceneRuntime* levelSceneRuntime, const ReepEngine::Camera* camera);
    void Finalize();
    void Update(float deltaTime);
    void DrawImGui();

private:
    bool SpawnNow();
    bool TryFindSpawnPosition(ReepEngine::Vector3& outPosition, std::string& outSource) const;
    bool TryFindNamedSpawnPosition(const std::string& targetName, ReepEngine::Vector3& outPosition, std::string& outSource) const;
    ReepEngine::Vector3 AdjustStartupSpawnPosition(const ReepEngine::Vector3& basePosition);
    ReepEngine::Vector3 BuildFallbackPosition() const;
    void SetLastResult(const std::string& result);

    EnemyManager* enemyManager_ = nullptr;
    ReepEngine::LevelSceneRuntime* levelSceneRuntime_ = nullptr;
    const ReepEngine::Camera* camera_ = nullptr;

    // Diagnostic spawn is opt-in in every build; saved waves provide gameplay enemies.
    bool enableStartupEnemySpawn_ = false;
    bool spawnOnGameStart_ = true;
    bool hasSpawned_ = false;
    float spawnDelay_ = 0.2f;
    float elapsedTime_ = 0.0f;
    float startupSpawnDistance_ = 16.0f;
    float startupSpawnHeight_ = 2.0f;
    float startupSpawnSideOffset_ = 0.0f;
    float pullSpawnPointTowardCamera_ = 8.0f;
    bool useCameraRelativeStartupSpawn_ = true;
    bool overrideSpawnPointInRelease_ = true;
    std::string startupSpawnTargetName_ = "EnemySpawn_01";
    std::string lastSpawnSource_ = "(none)";
    std::string lastSpawnResult_ = "Not spawned";
    ReepEngine::Vector3 lastRawSpawnPosition_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 lastSpawnPosition_{ 0.0f, 0.0f, 0.0f };
    float lastRawCameraDistance_ = 0.0f;
    float lastAdjustedCameraDistance_ = 0.0f;
    bool lastUsedStartupAdjustment_ = false;
    size_t spawnCount_ = 0;
    size_t failedSpawnCount_ = 0;
};
