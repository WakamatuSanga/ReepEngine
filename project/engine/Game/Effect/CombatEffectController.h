#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>
#include <string>

namespace ReepEngine { class Camera; }
class CameraShakeController;
class EnemyDefeatEffectController;
class GpuParticleEffectPlayer;
class Player;
namespace ReepEngine { class PrimitiveEffectSystem; }
class RailShooterCameraRig;
struct EnemyBreakupPose;

class CombatEffectController {
public:
    CombatEffectController();
    ~CombatEffectController();

    void Initialize(ReepEngine::PrimitiveEffectSystem* primitiveEffectSystem, GpuParticleEffectPlayer* gpuParticleEffectPlayer, Player* player);
    void Finalize();
    bool PrepareForPresentation();
    void SetCameraShakeController(CameraShakeController* controller) { cameraShakeController_ = controller; }
    void SetRailCameraRig(const RailShooterCameraRig* rig) { railCameraRig_ = rig; }
    void SetEnemyDefeatEffectController(EnemyDefeatEffectController* controller) { enemyDefeatEffectController_ = controller; }
    void Update(float deltaTime, const ReepEngine::Camera* camera);
    void Draw();
    void DrawAfterCloud();
    void DrawImGui();

    void PlayStage1EnemyHit(const ReepEngine::Vector3& hitPosition, const EnemyBreakupPose* defeatedEnemy = nullptr);
    void PlayPlayerBulletHitEnemy(const ReepEngine::Vector3& position);
    void PlayPlayerBulletHitEnemy(const ReepEngine::Vector3& position, bool lethalHit);
    void PlayPlayerBulletHitEnemy(
        const ReepEngine::Vector3& position,
        bool lethalHit,
        float runtimeScale);
    bool TryPlayPlayerBulletHitEnemy(
        const ReepEngine::Vector3& position,
        bool lethalHit,
        float runtimeScale);
    void PlayEnemyBulletHitPlayer(const ReepEngine::Vector3& position, float runtimeScale = 1);
    void PlayPlayerDeathExplosion(const ReepEngine::Vector3& position, float scale = 1,
        float brightness = 1, float amount = 1, float lifetime = 1);
    void PlayEnemyDeathExplosion(const ReepEngine::Vector3& position);

    bool IsEnabled() const { return enableCombatEffects_; }

private:
    bool PlayHitRing(
        const ReepEngine::Vector3& position,
        const char* effectType,
        float ringScale,
        float ringAlpha,
        bool ringEnabled, float particleScale = 1);
    void PlayExplosion(const ReepEngine::Vector3& position, const char* effectType,
        float scale = 1, float brightness = 1, float amount = 1, float lifetime = 1);
    bool PlayGpuEffectAt(const std::string& jsonPath, const ReepEngine::Vector3& position, const char* label);
    void RecordEffect(const char* effectType, const ReepEngine::Vector3& position, const char* result);

    ReepEngine::PrimitiveEffectSystem* primitiveEffectSystem_ = nullptr;
    GpuParticleEffectPlayer* gpuParticleEffectPlayer_ = nullptr;
    Player* player_ = nullptr;
    CameraShakeController* cameraShakeController_ = nullptr;
    const RailShooterCameraRig* railCameraRig_ = nullptr;
    EnemyDefeatEffectController* enemyDefeatEffectController_ = nullptr;
    ReepEngine::Vector3 lastEffectPosition_{ 0.0f, 0.0f, 0.0f };
    std::string lastEffectType_ = "None";
    std::string lastEffectResult_ = "Not initialized";
    uint64_t playerHitEffectCount_ = 0;
    uint64_t enemyHitEffectCount_ = 0;
    uint64_t playerDeathEffectCount_ = 0;
    uint64_t enemyDeathEffectCount_ = 0;
    bool enableCombatEffects_ = true;
    bool ensurePrimitiveEffectsVisible_ = true;
    bool enablePrimitiveRing_ = true;
    bool enablePrimitiveHit_ = false;
    bool enablePrimitiveCylinder_ = false;
    bool enableGpuParticleEffects_ = true;
    bool enableHitSparks_ = true;
    bool enableSmallExplosion_ = true;
    bool enableDeathExplosion_ = true;
    bool enableEnemyHitRing_ = true;
    float enemyHitRingScale_ = 0.35f;
    float enemyHitRingAlpha_ = 0.75f;
    float enemyDeathEffectScale_ = 1.0f;
    float playerHitRingScale_ = 1.0f;
    float playerDeathExplosionScale_ = 1.0f;
    std::string hitSparksJsonPath_ = "resources/effects/gpu/hit_sparks.json";
    std::string smallExplosionJsonPath_ = "resources/effects/gpu/small_explosion.json";
    std::string deathExplosionJsonPath_ = "resources/effects/gpu/death_explosion.json";
};
