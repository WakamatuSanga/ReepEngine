#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ReepEngine { class Camera; }
class Enemy;
namespace ReepEngine { class Object3dCommon; }
class Player;

struct EnemyTargetView {
    std::string runtimeId;
    std::string enemyType;
    ReepEngine::Vector3 worldPosition{};
    float worldRadius = 0.0f;
};

struct EnemyTargetSnapshot {
    ReepEngine::Vector3 worldPosition{};
    bool active = false;
    bool alive = false;
    bool valid = false;
};

class EnemyManager {
public:
    EnemyManager();
    ~EnemyManager();

    void Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera);
    void Finalize();
    bool PrepareForPresentation();
    void Update(float deltaTime);
    void Draw();
    void DrawImGui();
#ifdef USE_IMGUI
    static bool IsDebugHpOneEnabled() { return sDebugHpOneEnabled; }
#endif

    Enemy* SpawnEnemy(const std::string& enemyType = "Default", const ReepEngine::Vector3& position = { 0.0f, 0.0f, 10.0f });
    Enemy* SpawnEnemy(const std::string& enemyType, const ReepEngine::Vector3& position, const ReepEngine::Vector3& forward,
        int hitPoints = 0, bool faceTravelDirection = false, bool animateSpawn = true);
    Enemy* SpawnEnemyAt(const ReepEngine::Vector3& position);
    Enemy* SpawnEnemyAt(const ReepEngine::Vector3& position, const std::string& enemyType);
    Enemy* SpawnEnemyAt(const ReepEngine::Vector3& position, const std::string& enemyType, const ReepEngine::Vector3& forward);
    void DeleteAllEnemies();
    size_t GetEnemyCount() const;
    size_t GetActiveCount() const;
    std::vector<ReepEngine::Vector3> GetActiveEnemyPositions() const;
    std::vector<const Enemy*> GetActiveEnemies() const;
    std::vector<Enemy*> GetActiveEnemiesForCombat();
    bool OwnsEnemy(const Enemy* enemy) const;
    void CollectTargetableEnemies(std::vector<EnemyTargetView>& outTargets) const;
    bool TryGetEnemyTargetSnapshot(
        const std::string_view& enemyId,
        EnemyTargetSnapshot& outSnapshot) const;
    void SetDefaultHitRadius(float hitRadius);
    void SetDefaultHitScale(const ReepEngine::Vector3& hitScale);
    void SetUseEllipsoidHitShape(bool enabled);
    void ApplyDefaultHitRadiusToAllEnemies();
    void ApplyDefaultHitShapeToAllEnemies();
    float GetDefaultHitRadius() const { return defaultHitRadius_; }
    const ReepEngine::Vector3& GetDefaultHitScale() const { return defaultHitScale_; }
    bool IsUsingEllipsoidHitShape() const { return useEllipsoidHitShape_; }
    void SetUseLightweightEnemyVisual(bool useLightweightVisual);
    void SetPlayer(Player* player);

private:
    std::string MakeEnemyId();
    void RemoveDeadEnemies();
    ReepEngine::Vector3 GetDefaultSpawnForward() const;
    ReepEngine::Vector3 GetSpawnLookTarget() const;
    ReepEngine::Vector3 BuildSpawnStartPosition(const ReepEngine::Vector3& targetPosition) const;

    ReepEngine::Object3dCommon* object3dCommon_ = nullptr;
    ReepEngine::Camera* camera_ = nullptr;
    Player* player_ = nullptr;
    std::vector<std::unique_ptr<Enemy>> enemies_;
    uint32_t nextEnemySerial_ = 1;
    int selectedEnemyIndex_ = -1;
    bool autoRemoveDeadEnemies_ = false;
#ifdef USE_IMGUI
    // Process-local only: preserve the checkbox across scene restarts.
    inline static bool sDebugHpOneEnabled = false;
#endif
    bool debugSpawnFaceCameraOpposite_ = true;
    ReepEngine::Vector3 debugSpawnPosition_{ 0.0f, 0.0f, 10.0f };
    ReepEngine::Vector3 debugSpawnRotation_{ 0.0f, 0.0f, 0.0f };
    ReepEngine::Vector3 debugSpawnScale_{ 0.8f, 0.8f, 0.8f };
    float defaultHitRadius_ = 0.6f;
    ReepEngine::Vector3 defaultHitScale_{ 1.6f, 1.0f, 1.0f };
    bool useEllipsoidHitShape_ = true;
    float spawnEntryHeight_ = 12.0f;
    float spawnEntryDepth_ = 8.0f;
    float spawnEntrySideOffset_ = 0.0f;
    float spawnDuration_ = 1.0f;
    float spawnSpinSpeedDegrees_ = 720.0f;
    float spawnAttackDelay_ = 1.0f;
    float spawnFacePlayerStartT_ = 0.35f;
    float spawnFacePlayerEndT_ = 0.95f;
    float spawnSpinFadeStartT_ = 0.25f;
    float spawnSpinFadeEndT_ = 0.85f;
    float spawnAlignDuration_ = 0.2f;
    bool useLightweightEnemyVisual_ = false;
    bool useCameraRelativeSpawnEntry_ = true;
    bool spawnFaceDownDuringSpawn_ = true;
    bool spawnFacePlayerOnComplete_ = true;
    bool spawnResetRollOnActive_ = true;
    bool spawnResetPitchOnActive_ = true;
    bool spawnCollisionDuringSpawn_ = false;
    bool spawnSpinAroundForward_ = true;
    bool spawnFacePlayerDuringSpawn_ = true;
    bool spawnAlignAfterSpawn_ = true;
    int spawnAlignSmoothType_ = 1;
};
