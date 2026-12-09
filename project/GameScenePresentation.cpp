#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "GameScene.h"
#include "Engine/Game/Boss/CarrierMidbossController.h"
#include "Engine/Game/Boss/Kraken/KrakenBodyBattle.h"
#include "Engine/Game/Boss/Kraken/KrakenChasePreview.h"
#include "MyGame.h"
#include "SceneManager.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/CloudVolume.h"
#include "Engine/Graphics/Model/ModelManager.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Skybox/Skybox.h"
#include "Engine/Graphics/Sprite/Sprite.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"
#include "Engine/Game/Player/PlayerJetExhaustController.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Game/Player/PlayerDamageFeedbackController.h"
#include "Engine/Game/UI/PlayerHudController.h"
#include "Engine/Level/LevelSceneRuntime.h"
#include "Engine/Game/Enemy/EnemyManager.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/RailShooter/EnemyWaveManager.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossController.h"
#include "Engine/Game/Targeting/AimCorridorTargetingController.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"
#include "Engine/Game/Player/PlayerRailFlightVisualTiltController.h"
#include <stdexcept>
#include "Engine/Core/FrameTimer.h"
#include "Engine/Core/SrvManager.h"
#include "Engine/Core/RuntimeModeController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/BoostController.h"
#include "Engine/Game/GameState/StageStartSequenceController.h"
#include "Engine/Game/GameState/StageClearSequenceController.h"
#include "Engine/Game/GameState/StageCombatState.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"
#include "Engine/Game/GameState/GameOverFlowController.h"
#include "Engine/Core/GameViewport.h"
#include "Engine/Input/Input.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

void GameScene::PrepareForPresentation() {
    // Title transitions call this after a fully covered Present; Restart uses
    // the same preparation before its first normal Update.
    // Upload commands complete with the existing first GameScene frame/fence,
    // before the Loading -> Reveal notification; no extra wait or dummy shot.
    if (presentationPrepared_) return;
    if (!levelSceneRuntime_ || !levelSceneRuntime_->PrepareForPresentation())
        throw std::runtime_error("Stage structure: " + (levelSceneRuntime_ ? levelSceneRuntime_->GetLastLoadStatus() : "missing runtime"));
    if (!enemyWaveManager_ || !enemyWaveManager_->PrepareForPresentation(levelSceneRuntime_->GetSceneData()))
        throw std::runtime_error("Stage wave dependencies could not be prepared");
    if (!particleContest_) {
        auto* game = MyGame::GetInstance();
        carrierMidboss_ = std::make_unique<CarrierMidbossController>();
        if (!carrierMidboss_->Initialize(*game->GetObject3dCommon(), *game->GetDxCommon(),
            *ReepEngine::SrvManager::GetInstance(), *camera_, *game->GetSpriteCommon(), *railShooterCameraRig_, *enemyWaveManager_,
            *enemyBulletManager_, *playerBulletManager_, *combatEffectController_, *player_, *playerEnemyBulletCollision_)) {
            throw std::runtime_error("Stage carrier assets could not be prepared");
        }
        if (!krakenChasePreview_) krakenChasePreview_ = std::make_unique<KrakenChasePreview>();
        auto* models = ReepEngine::ModelManager::GetInstance()->GetModelCommon();
        if (!models || !krakenChasePreview_->Prepare(*models, *game->GetObject3dCommon(), *camera_))
            throw std::runtime_error("Stage Kraken emergence model could not be prepared");
    }
    if (particleContest_) {
        std::string result;
        if (!enemyWaveManager_->StartParticleContestWave(result)) throw std::runtime_error(result);
    }
    if (!enemyManager_ || !enemyManager_->PrepareForPresentation())
        throw std::runtime_error("Stage enemy shared visual could not be prepared");
    if (!playerBulletManager_ || !playerBulletManager_->PrepareForPresentation()
        || !enemyBulletManager_ || !enemyBulletManager_->PrepareForPresentation())
        throw std::runtime_error("Stage projectile shared visuals could not be prepared");
    if (!combatEffectController_ || !combatEffectController_->PrepareForPresentation())
        throw std::runtime_error("Stage combat effects could not be prepared");
    if (!playerDeathSequenceController_ || !playerDeathSequenceController_->PrepareForPresentation())
        throw std::runtime_error("Stage death presentation could not be prepared");
    if (!gameOverFlowController_ || !gameOverFlowController_->PrepareForPresentation())
        throw std::runtime_error("Game Over Sprite menu could not be prepared");
    if (!krakenTentacleMidboss_ || !krakenTentacleMidboss_->IsInitialized())
        throw std::runtime_error("Stage Kraken skinned model could not be prepared");
    if (railShooterCameraRig_) railShooterCameraRig_->PrepareForPresentation();
    // These owners used to be created during the first normal Update.
    if (!aimCorridorVisualController_) {
        aimCorridorVisualController_ = std::make_unique<AimCorridorVisualController>();
        if (!aimCorridorVisualController_->Initialize(MyGame::GetInstance()->GetSpriteCommon(), player_.get(), camera_.get()))
            throw std::runtime_error("Stage reticle could not be prepared");
    }
    if (!aimCorridorTargetingController_) {
        aimCorridorTargetingController_ = std::make_unique<AimCorridorTargetingController>();
        if (!aimCorridorTargetingController_->Initialize(MyGame::GetInstance()->GetDxCommon(), playerLockOnTargetProvider_.get(), camera_.get(), aimCorridorVisualController_.get()))
            throw std::runtime_error("Stage target markers could not be prepared");
    }
    if (!playerRailFlightVisualTiltController_) {
        playerRailFlightVisualTiltController_ = std::make_unique<PlayerRailFlightVisualTiltController>();
        playerRailFlightVisualTiltController_->Initialize(player_.get(), railShooterCameraRig_.get());
    }
    // Render transforms only: no input, waves, rail events, shooting or gameplay clocks.
    // Player::Initialize already prepares the player's world and render transforms.
    camera_->Update();
    skybox_->SetTranslate(camera_->GetTranslate());
    skybox_->Update();
    if (object3d_) object3d_->Update();
    if (object3dSphere_) object3dSphere_->Update();
    if (animatedCubeObject_) animatedCubeObject_->Update();
    if (skinningPreviewObject_) skinningPreviewObject_->Update();
    for (auto& object : primitivePreviewObjects_) object->Update();
    if (debugSprite_) debugSprite_->Update();
    if (gpuParticleSystem_) {
        gpuParticleSystem_->SetDeltaTime(0.0f);
        gpuParticleSystem_->Update(camera_.get());
    }
    if (playerJetExhaustController_) playerJetExhaustController_->Update(0.0f);
    if (playerHudController_) playerHudController_->Update(0.0f);
    cloudProjectedBounds_ = MyGame::GetInstance()->GetVolumetricCloudPass()->BuildProjectedBounds(
        camera_.get(), cloudVolume_.get());
    // Resolve the ordinary initial framing with dt=0. No input, Wave or event simulation.
    if (railShooterCameraRig_) {
        // The introduction uses the same cloud and camera reference as the first flight frame.
        // StageStart owns Update until then, so selecting the rail here does not advance it.
        railShooterCameraRig_->StartConfiguredGameplayRail();
        railShooterCameraRig_->SetRuntimeContext(player_.get(), boostController_.get(), runtimeModeController_->IsGameMode());
        railShooterCameraRig_->Update(0);
        railShooterCameraRig_->UpdatePlayerFollow(0,0);
    }
    player_->RefreshCameraPresentation(0);
    renderStyleComparison::InitializeGameplay(*camera_);
    stageStart_ = std::make_unique<StageStartSequenceController>();
    stageStart_->Initialize(MyGame::GetInstance()->GetSpriteCommon(), camera_.get(), player_.get(),
        railShooterCameraRig_.get(), playerJetExhaustController_.get());
    stageClear_ = std::make_unique<StageClearSequenceController>();
    stageClear_->Initialize(MyGame::GetInstance()->GetSpriteCommon(), camera_.get(), player_.get(),
        playerJetExhaustController_.get(), gameViewport_.get(), MyGame::GetInstance()->GetInput());
    cloudProjectedBounds_ = MyGame::GetInstance()->GetVolumetricCloudPass()->BuildProjectedBounds(camera_.get(), cloudVolume_.get());
    if (playerHudController_) { playerHudController_->SetStartSequence(stageStart_.get()); playerHudController_->Update(0); }
    presentationPrepared_ = true;
}

bool GameScene::UsesFullscreenScenePresentation() const {
    return !stageStart_ || stageStart_->IsActive() || (stageClear_ && stageClear_->IsActive())
        || (carrierMidboss_ && carrierMidboss_->IsCaptureActive());
}
bool GameScene::BlocksDebugUiForPresentation() const { return UsesFullscreenScenePresentation(); }
void GameScene::OnPresentationRevealed() { if (stageStart_) stageStart_->OnPresentationRevealed(); }
void GameScene::OnFramePresented() {
    if (stageStart_) stageStart_->OnFramePresented();
    if (stageClear_) stageClear_->OnFramePresented();
}
void GameScene::DrawOverlay() {
    if (stageClear_ && stageClear_->IsActive()) {
        if (gameViewport_) gameViewport_->SetGameplayCursorHidden(false);
        stageClear_->DrawOverlay();
        return;
    }
    if (carrierMidboss_ && carrierMidboss_->IsCaptureLetterboxActive()) {
        carrierMidboss_->DrawCaptureLetterbox();
        if (gameViewport_) gameViewport_->SetGameplayCursorHidden(false);
        return;
    }
    if (playerHudController_) {
        const float bossHealth = IsKrakenBodyBattleActive() ? krakenBodyBattle_->GetHealthRate()
            : (carrierMidboss_ ? carrierMidboss_->GetHealthDisplayRate() : -1.0f);
        playerHudController_->SetMidbossHealthRate(bossHealth);
        if ((!stageStart_ || !stageStart_->IsActive()) && runtimeModeController_->IsDebugMode() && gameViewport_) {
            const auto& rect = gameViewport_->GetGameViewportRect();
            playerHudController_->DrawInRect(rect.left, rect.top, rect.width, rect.height);
        } else playerHudController_->Draw();
    }
    if (gameViewport_) {
        const bool trial = krakenChasePreview_ && krakenChasePreview_->IsDamageTrialActive();
        bool showMouseReticle = (trial || (stageCombatState_ && stageCombatState_->IsGameplayActive())) &&
            player_ && player_->IsEnabled() && playerBulletManager_ && playerBulletManager_->CanShowMouseAim() &&
            aimCorridorVisualController_ && !SceneManager::GetInstance()->UsesFullscreenScenePresentationForNextUpdate();
#ifdef USE_IMGUI
        if (showMouseReticle && !particleContest_ && ImGui::GetCurrentContext()) {
            const ImGuiIO& io = ImGui::GetIO();
            showMouseReticle = !io.MouseDrawCursor && !io.WantTextInput &&
                !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
        }
#endif
        gameViewport_->SetGameplayCursorHidden(showMouseReticle && aimCorridorVisualController_->DrawMouseReticle(*gameViewport_));
    }
    if (stageStart_) stageStart_->DrawOverlay();
    if (gameOverFlowController_) gameOverFlowController_->DrawOverlay();
}
void GameScene::UpdateStageStartPresentation() {
    MyGame::GetInstance()->GetInput()->SuppressLeftMouseUntilRelease();
    if (MyGame::GetInstance()->GetInput()->TriggerKey(DIK_PAUSE)) stageStart_->SetPaused(!stageStart_->IsPaused());
    const float dt = stageStart_->IsPaused() ? 0.0f : ReepEngine::FrameTimer::GetInstance().GetGameplayDeltaTime();
    stageStart_->Update(dt);
    if (playerHudController_) playerHudController_->Update(dt);
    camera_->Update();
    if (skybox_) { skybox_->SetTranslate(camera_->GetViewTranslate()); skybox_->Update(); }
    if (cloudVolume_) cloudVolume_->Update(dt);
    if (auto* clouds=MyGame::GetInstance()->GetVolumetricCloudPass()) {
        clouds->SetGameplayFlowActive(true);
        cloudProjectedBounds_=clouds->BuildProjectedBounds(camera_.get(),cloudVolume_.get());
    }
}
