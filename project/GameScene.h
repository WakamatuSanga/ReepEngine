#pragma once
#include "Engine/Animation/AnimationClip.h"
#include "Engine/Scene/IScene.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

enum class KrakenPreviewAssetMode : std::uint8_t;
namespace ReepEngine { class GltfSkinnedModel; }
class AimCorridorTargetingController;
class AimCorridorVisualController;
namespace ReepEngine { class BlenderLiveSync; }
class BoostController;
namespace ReepEngine {
class Camera;
class CloudVolume;
}
class CameraShakeController;
namespace ReepEngine {
class DirectXCommon;
class EditorCameraController;
}
class CombatEffectController;
class ImpactDistortionController;
class KrakenTentacleMidbossController;
class KrakenTentacleWaveEncounterController;
class KrakenChasePreview;
class KrakenBodyBattle;
class CombatSlowMotionController;
class EnemyAttackController;
class EnemyDefeatEffectController;
class EnemyBulletManager;
class EnemyLaserTelegraphController;
class CarrierMidbossController;
class EnemyManager;
class EnemySpawnActionBridge;
class EnemyWaveManager;
class EventActionDispatcher;
class GameOverFlowController;
class GpuParticleEffectPlayer;
namespace ReepEngine { class GpuParticleSystem; }
class GameplaySpeedLineController;
class InfluenceFieldManager;
namespace ReepEngine { class GameViewport; }
class GameSceneDebugGui;
namespace ReepEngine {
class LevelSceneRuntime;
class Model;
class Object3d;
}
class Player;
class PlayerDeathSequenceController;
class PlayerDamageFeedbackController;
class PlayerBulletEnemyCollision;
class PlayerBulletManager;
class PlayerBarrelRollRingController;
class PlayerBulletCancelEffectController;
class PlayerEnemyBulletCollision;
class PlayerJetExhaustController;
class PlayerLockOnTargetProvider;
class PlayerSonicBoostRingController;
class PlayerRailController;
class PlayerRailFlightVisualTiltController;
class PlayerEventTriggerBridge;
class PlayerHudController;
class PostEffectActionBridge;
class PostEffectController;
namespace ReepEngine { class PrimitiveEffectSystem; }
class ProjectileRailMotionAdapter;
class RailShooterEventActionBridge;
class RailShooterCameraRig;
namespace ReepEngine { class RuntimeModeController; }
class ScreenSpaceFakeShadowPass;
class SkinningEditor;
namespace ReepEngine { class Skybox; }
class StartupEnemySpawnController;
class StageStartSequenceController;
class StageCombatState;
class StageClearSequenceController;
namespace ReepEngine { class Sprite; }
class WarningUIController;
namespace ReepEngine { struct Skeleton; }

class GameScene : public ReepEngine::IScene {
public:
    explicit GameScene(bool particleContest = false);
    ~GameScene() override;
    void Initialize() override;
    void Update() override;
    void Draw() override;
    void Finalize() override;
    void PrepareForPresentation() override;
    void OnPresentationRevealed() override;
    void OnFramePresented() override;
    void DrawOverlay() override;
    bool UsesFullscreenScenePresentation() const override;
    bool BlocksDebugUiForPresentation() const override;
    bool IsParticleContestScene() const { return particleContest_; }
    bool IsParticleContestReady() const;

private:
    friend class GameSceneDebugGui;
    const bool particleContest_;
    bool presentationPrepared_ = false;
    std::unique_ptr<StageStartSequenceController> stageStart_;
    std::unique_ptr<StageCombatState> stageCombatState_;
    std::unique_ptr<StageClearSequenceController> stageClear_;
    void UpdateStageStartPresentation();
    void UpdateDeathPresentation();
    bool TryBeginStageClear();
    void UpdateStageClearPresentation();
    bool deathPresentationEntered_ = false;

    void InitializeSceneResources();
    void InitializeSkinningEditorPreview();
    void InitializeKrakenTentacleMidboss();
    void InitializeKrakenWaveFoundation();
    void InitializeKrakenTentacleWaveEncounter();
    void FinalizeSkinningEditorPreview();
    void FinalizeKrakenTentacleMidboss();
    void FinalizeKrakenWaveFoundation();
    void FinalizeKrakenTentacleWaveEncounter();
    void UpdateKrakenTentacleMidboss(float scaledDeltaTime);
    void PreUpdateKrakenTentacleWaveEncounter(float scaledDeltaTime);
    void PostKrakenUpdateKrakenTentacleWaveEncounter();
    void PostWaveUpdateKrakenTentacleWaveEncounter(float scaledDeltaTime);
    void DrawKrakenTentacleWaveEncounterImGui();
    void ResetKrakenTentacleWaveEncounter();
    bool TryBeginKrakenChaseAfterMidboss();
    bool StartKrakenChasePreview(const ReepEngine::Vector3* carrierEmergence = nullptr, bool damageTrial = false);
    void UpdateCarrierCapturePresentation(float deltaTime);
    bool IsKrakenChasePreviewActive() const;
    void BeginKrakenBodyBattle();
    void UpdateKrakenBodyBattle(float deltaTime);
    bool IsKrakenBodyBattleActive() const;
    void UpdateKrakenChasePreview(float deltaTime);
    void DrawKrakenChasePreview() const;
    void UpdateSceneScenery(float deltaTime);
    void DrawKrakenTentacleMidboss();
    void DrawKrakenTentacleMidbossDebug();
    void DrawKrakenTentacleMidbossImGui();
    void UpdateSceneRuntime();
    void DrawSceneRender();
    void FinalizeSceneResources();

    std::unique_ptr<ReepEngine::Camera> camera_;
    std::unique_ptr<ReepEngine::CloudVolume> cloudVolume_;
    std::unique_ptr<ReepEngine::Skybox> skybox_;
    std::unique_ptr<ReepEngine::Object3d> object3d_;       // フェンス用
    std::unique_ptr<ReepEngine::Object3d> object3dSphere_; // 球用
    std::unique_ptr<ReepEngine::PrimitiveEffectSystem> primitiveEffectSystem_;
    std::unique_ptr<ReepEngine::GpuParticleSystem> gpuParticleSystem_;
    std::unique_ptr<GameplaySpeedLineController> gameplaySpeedLineController_;
    std::unique_ptr<SkinningEditor> skinningEditor_;
    std::unique_ptr<ReepEngine::RuntimeModeController> runtimeModeController_;
    std::unique_ptr<ReepEngine::GameViewport> gameViewport_;
    std::unique_ptr<GameSceneDebugGui> debugGui_;
    std::unique_ptr<ReepEngine::EditorCameraController> editorCameraController_;
    std::unique_ptr<ReepEngine::LevelSceneRuntime> levelSceneRuntime_;
    std::unique_ptr<ReepEngine::BlenderLiveSync> blenderLiveSync_;
    std::unique_ptr<Player> player_;
    std::unique_ptr<PlayerDamageFeedbackController> playerDamageFeedbackController_;
    std::unique_ptr<PlayerHudController> playerHudController_;
    std::unique_ptr<AimCorridorVisualController> aimCorridorVisualController_;
    std::unique_ptr<AimCorridorTargetingController> aimCorridorTargetingController_;
    std::unique_ptr<BoostController> boostController_;
    std::unique_ptr<PlayerJetExhaustController> playerJetExhaustController_;
    std::unique_ptr<PlayerSonicBoostRingController> playerSonicBoostRingController_;
    std::unique_ptr<PlayerBarrelRollRingController> playerBarrelRollRingController_;
    std::unique_ptr<PlayerBulletCancelEffectController> playerBulletCancelEffectController_;
    std::unique_ptr<PlayerBulletManager> playerBulletManager_;
    std::unique_ptr<GpuParticleEffectPlayer> gpuParticleEffectPlayer_;
    std::unique_ptr<CombatEffectController> combatEffectController_;
    std::unique_ptr<CombatSlowMotionController> combatSlowMotionController_;
    std::unique_ptr<ImpactDistortionController> impactDistortionController_;
    std::unique_ptr<KrakenTentacleMidbossController> krakenTentacleMidboss_;
    std::unique_ptr<PlayerLockOnTargetProvider> playerLockOnTargetProvider_;
    std::unique_ptr<KrakenTentacleWaveEncounterController> krakenTentacleWaveEncounter_;
    std::unique_ptr<KrakenChasePreview> krakenChasePreview_;
    std::unique_ptr<KrakenBodyBattle> krakenBodyBattle_;
    bool krakenChaseAfterMidboss_ = false;
    bool krakenChaseStartRequested_ = false;
    bool carrierCaptureEntered_ = false;
    bool carrierEmergenceRequested_ = false;
    bool krakenChaseFromCarrier_ = false;
    std::unique_ptr<EnemyDefeatEffectController> enemyDefeatEffectController_;
    std::unique_ptr<EnemyManager> enemyManager_;
    std::unique_ptr<CarrierMidbossController> carrierMidboss_;
    std::unique_ptr<InfluenceFieldManager> influenceFieldManager_;
    std::unique_ptr<EnemyBulletManager> enemyBulletManager_;
    std::unique_ptr<EnemyLaserTelegraphController> enemyLaserTelegraphController_;
    std::unique_ptr<EnemyAttackController> enemyAttackController_;
    std::unique_ptr<PlayerBulletEnemyCollision> playerBulletEnemyCollision_;
    std::unique_ptr<PlayerEnemyBulletCollision> playerEnemyBulletCollision_;
    std::unique_ptr<CameraShakeController> cameraShakeController_;
    std::unique_ptr<PostEffectController> postEffectController_;
    std::unique_ptr<WarningUIController> warningUIController_;
    std::unique_ptr<PlayerDeathSequenceController> playerDeathSequenceController_;
    std::unique_ptr<GameOverFlowController> gameOverFlowController_;
    std::unique_ptr<PlayerRailController> playerRailController_;
    std::unique_ptr<PlayerEventTriggerBridge> playerEventTriggerBridge_;
    std::unique_ptr<EnemySpawnActionBridge> enemySpawnActionBridge_;
    std::unique_ptr<EnemyWaveManager> enemyWaveManager_;
    std::unique_ptr<PostEffectActionBridge> postEffectActionBridge_;
    std::unique_ptr<EventActionDispatcher> eventActionDispatcher_;
    std::unique_ptr<RailShooterCameraRig> railShooterCameraRig_;
    std::unique_ptr<ProjectileRailMotionAdapter> projectileRailMotionAdapter_;
    std::unique_ptr<PlayerRailFlightVisualTiltController> playerRailFlightVisualTiltController_;
    std::unique_ptr<RailShooterEventActionBridge> railShooterEventActionBridge_;
    std::unique_ptr<ScreenSpaceFakeShadowPass> screenSpaceFakeShadowPass_;
    std::unique_ptr<StartupEnemySpawnController> startupEnemySpawnController_;
    std::unique_ptr<ReepEngine::Skeleton> skinningPreviewSkeleton_;
    std::unique_ptr<ReepEngine::GltfSkinnedModel> skinningPreviewModel_;
    std::unique_ptr<ReepEngine::Object3d> skinningPreviewObject_;
    KrakenPreviewAssetMode skinningPreviewAssetMode_;
    std::unique_ptr<ReepEngine::GltfSkinnedModel> animatedCubeModel_;
    std::unique_ptr<ReepEngine::Object3d> animatedCubeObject_;
    std::unique_ptr<ReepEngine::Sprite> debugSprite_;
    std::vector<std::unique_ptr<ReepEngine::Object3d>> primitivePreviewObjects_;

    ReepEngine::Model* modelFence_ = nullptr;
    ReepEngine::Model* modelSphere_ = nullptr;
    uint32_t texIndexUvChecker_ = 0;
    uint32_t texIndexFence_ = 0;
    uint32_t texIndexMonsterBall_ = 0;
    uint32_t skyboxTextureIndex_ = 0;

    int currentModelTexture_ = 1;
    int currentParticleTexture_ = 0;
    int currentDissolveNoiseTexture_ = 0;
    int currentObjectDissolveMaskTexture_ = 0;
    int currentBlendMode_ = 0;
    int targetObjectIndex_ = 1; // 0=Fence, 1=Sphere

    bool isSkyboxVisible_ = true;
    bool isFenceVisible_ = true;
    bool isSphereVisible_ = true;
    bool isAnimatedCubeVisible_ = true;
    bool isSkinnedModelVisible_ = true;
    bool isParticleVisible_ = true;
    bool isVolumetricCloudVisible_ = true;
    bool isDebugSpriteVisible_ = true;
    bool isSkyboxFollowCamera_ = true;
    std::string skyboxTexturePath_ = "resources/skybox/skybox.dds";
    ReepEngine::Vector3 skyboxScale_ = { 100.0f, 100.0f, 100.0f };
    ReepEngine::Vector3 skyboxTranslate_ = { 0.0f, 0.0f, 0.0f };
    std::string particleTexturePath_ = "resources/obj/axis/uvChecker.png";
    std::string objectDissolveMaskTexturePath_ = "resources/postEffect/noise0.png";
    bool isSphereEnvironmentMapEnabled_ = true;
    float sphereEnvironmentMapIntensity_ = 1.0f;
    bool isObjectDissolveEnabled_ = false;
    float objectDissolveThreshold_ = 0.0f;
    float objectDissolveEdgeWidth_ = 0.05f;
    float objectDissolveEdgeGlowStrength_ = 0.5f;
    float objectDissolveEdgeNoiseStrength_ = 0.25f;
    std::array<float, 4> objectDissolveEdgeColor_ = { 1.0f, 0.5f, 0.1f, 1.0f };
    bool isObjectRandomEnabled_ = false;
    bool isObjectRandomPreview_ = true;
    float objectRandomIntensity_ = 1.0f;
    float objectRandomTime_ = 0.0f;
    bool isPrimitivePreviewVisible_ = true;
    ReepEngine::AnimationClip animatedCubeClip_{};
    float animatedCubeAnimationTime_ = 0.0f;
    bool hasAnimatedCubeAnimation_ = false;

    float layoutStartX_ = -1.4f;
    float layoutStartY_ = -0.8f;
    float layoutStartZ_ = 0.0f;
    float layoutStepX_ = 0.22f;
    float layoutStepY_ = 0.11f;
    float layoutStepZ_ = 0.05f;
    ReepEngine::VolumetricCloudPass::ProjectedBounds cloudProjectedBounds_{};

#ifdef USE_IMGUI
    const char* blendModeNames_[6] = { "Normal", "Add", "Subtract", "Multiply", "Screen", "None" };
    std::array<float, 2> gameViewTopLeft_ = { 0.0f, 0.0f };
    std::array<float, 2> gameViewSize_ = { 0.0f, 0.0f };
    std::array<float, 2> gameViewMouseLocal_ = { 0.0f, 0.0f };
    bool isGameViewHovered_ = false;
    bool isGameViewFocused_ = false;
#endif
};

