#include "Engine/Game/GameState/StageCombatState.h"
#include "GameScene.h"
#include "Engine/Game/Boss/CarrierMidbossController.h"
#include "MyGame.h"
#include "ParticleContestDemo.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "Engine/Animation/Skeleton.h"
#include "Engine/Audio/Audio.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Core/FrameTimer.h"
#include "Engine/Core/GameViewport.h"
#include "Engine/Core/RuntimeModeController.h"
#include "Engine/Editor/BlenderSync/BlenderLiveSync.h"
#include "Engine/Editor/Camera/EditorCameraController.h"
#include "Engine/Editor/SkinningEditor.h"
#include "Engine/Game/Camera/CameraShakeController.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleWaveEncounterController.h"
#include "Engine/Game/Collision/PlayerBulletEnemyCollision.h"
#include "Engine/Game/Collision/PlayerEnemyBulletCollision.h"
#include "Engine/Game/DebugGui/GameSceneDebugGui.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Effect/GameplaySpeedLineController.h"
#include "Engine/Game/Effect/CombatSlowMotionController.h"
#include "Engine/Game/Effect/ImpactDistortionController.h"
#include "Engine/Game/Effect/GpuParticleEffectPlayer.h"
#include "Engine/Game/Effect/PostEffectController.h"
#include "Engine/Game/Enemy/EnemyAttackController.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/Enemy/EnemyDefeatEffectController.h"
#include "Engine/Game/Enemy/EnemyLaserTelegraphController.h"
#include "Engine/Game/Enemy/EnemyManager.h"
#include "Engine/Game/Field/InfluenceFieldManager.h"
#include "Engine/Game/GameState/GameOverFlowController.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"
#include "Engine/Game/Player/BoostController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/PlayerDamageFeedbackController.h"
#include "Engine/Game/Player/PlayerBarrelRollRingController.h"
#include "Engine/Game/Player/PlayerBulletCancelEffectController.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Game/Player/PlayerJetExhaustController.h"
#include "Engine/Game/Player/PlayerRailController.h"
#include "Engine/Game/Player/PlayerRailFlightVisualTiltController.h"
#include "Engine/Game/Player/PlayerSonicBoostRingController.h"
#include "Engine/Game/RailShooter/EnemyWaveManager.h"
#include "Engine/Game/RailShooter/EventActionDispatcher.h"
#include "Engine/Game/RailShooter/PlayerEventTriggerBridge.h"
#include "Engine/Game/RailShooter/ProjectileRailMotionAdapter.h"
#include "Engine/Game/RailShooter/StartupEnemySpawnController.h"
#include "Engine/Game/Targeting/AimCorridorTargetingController.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"
#include "Engine/Game/Boss/Kraken/KrakenChasePreview.h"
#include "Engine/Game/UI/PlayerHudController.h"
#include "Engine/Game/UI/WarningUIController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/CloudVolume.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Engine/Graphics/Model/GltfSkinnedModel.h"
#include "Engine/Graphics/Effect/PrimitiveEffectSystem.h"
#include "Engine/Graphics/Model/Model.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"
#include "Engine/Graphics/Particle/ParticleManager.h"
#include "Engine/Graphics/Shadow/ScreenSpaceFakeShadowPass.h"
#include "Engine/Graphics/Skybox/Skybox.h"
#include "Engine/Graphics/Sprite/Sprite.h"
#include "Engine/Input/Input.h"
#include "Engine/Level/LevelSceneRuntime.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string_view>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

void GameScene::UpdateSceneRuntime() {
    auto input = MyGame::GetInstance()->GetInput();
    auto* contestDemo = particleContest_ ? &SceneManager::GetInstance()->GetParticleContestDemo() : nullptr;
    auto particleManager = ReepEngine::ParticleManager::GetInstance();
    auto volumetricCloudPass = MyGame::GetInstance()->GetVolumetricCloudPass();
    auto dxCommon = MyGame::GetInstance()->GetDxCommon();
    auto audio = ReepEngine::Audio::GetInstance();
    const ReepEngine::FrameTimer& frameTimer = ReepEngine::FrameTimer::GetInstance();
    const float unscaledDeltaTime = frameTimer.GetGameplayDeltaTime();
    float gameplayDeltaTime = unscaledDeltaTime;
    ReepEngine::RuntimeModeController::ShadowLikeDebugSettings shadowDebugSettings{};
    bool cameraProjectionUpdated = false;

    if (input->PushKey(DIK_T)) {
        SceneManager::GetInstance()->ChangeScene(std::make_unique<TitleScene>());
        return;
    }
    if (carrierMidboss_ && carrierMidboss_->IsCaptureActive()) {
        UpdateCarrierCapturePresentation(unscaledDeltaTime);
        return;
    }
    if (runtimeModeController_) {
        runtimeModeController_->BeginCameraModeSwitchDiagnostics(camera_.get());
        runtimeModeController_->Update(input);
        shadowDebugSettings = runtimeModeController_->GetShadowLikeDebugSettings();
        if (dxCommon) {
            dxCommon->SetOffscreenRenderScale(runtimeModeController_->GetDesiredRenderScale());
            dxCommon->SetRenderScaleClearColorTestEnabled(shadowDebugSettings.clearColorTest);
        }
    }
    if (blenderLiveSync_) {
        blenderLiveSync_->Update();
    }
    if (cameraShakeController_) {
        cameraShakeController_->BeginFrame(camera_.get());
    }

    const bool isDeathSequenceActive = playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished();
    const bool isGameMode = runtimeModeController_ ? runtimeModeController_->IsGameMode() : true;
    const bool isCameraRigActive = railShooterCameraRig_ && railShooterCameraRig_->IsCameraRigActive() &&
        (isGameMode || !railShooterCameraRig_->IsConfiguredGameplayRailActive());
    if (railShooterCameraRig_ && railShooterCameraRig_->IsConfiguredGameplayRailActive() &&
        isGameMode != railShooterCameraRig_->UsesGameplayComposition()) {
        if (playerBulletManager_) playerBulletManager_->DeleteAllBullets();
        if (enemyBulletManager_) enemyBulletManager_->DeleteAllBullets();
        if (playerEnemyBulletCollision_) playerEnemyBulletCollision_->ResetPlayerSweep();
    }
    if (enemyWaveManager_) {
        enemyWaveManager_->SetGameModeActive(isGameMode);
    }
    if (isGameMode && runtimeModeController_ && runtimeModeController_->ShouldAutoApplyGameModePerformancePreset() && volumetricCloudPass) {
        volumetricCloudPass->ApplyGameModePerformancePreset();
    }
    if (volumetricCloudPass) {
        volumetricCloudPass->SetDiagnosticDisableComposite(shadowDebugSettings.disableCloudComposite);
        volumetricCloudPass->SetDiagnosticDisableDepthAwareUpsample(shadowDebugSettings.disableDepthAwareUpsample);
    }
    if (primitiveEffectSystem_) {
        primitiveEffectSystem_->SetDiagnosticSuppressed(
            shadowDebugSettings.disableEffects || shadowDebugSettings.disablePrimitiveEffect);
    }
    if (postEffectController_) {
        postEffectController_->SetDiagnosticSuppressed(shadowDebugSettings.disablePostEffects);
    }
    ReepEngine::Model::SetGlobalPbrLightingDisabled(shadowDebugSettings.disablePbrLighting);
    const bool shouldDrawLevelDebug = runtimeModeController_ ? runtimeModeController_->ShouldDrawLevelDebug() : false;
    const bool shouldDrawEventDebug = runtimeModeController_ ? runtimeModeController_->ShouldDrawEventDebug() : false;
    const bool shouldDrawRailDebug = runtimeModeController_ ? runtimeModeController_->ShouldDrawRailDebug() : false;
    if (gameViewport_) {
        if (dxCommon && dxCommon->GetFinalOutputTextureResource()) {
            const D3D12_RESOURCE_DESC desc = dxCommon->GetFinalOutputTextureResource()->GetDesc();
            gameViewport_->SetRenderTargetSize(static_cast<float>(desc.Width), static_cast<float>(desc.Height));
        }
        gameViewport_->BeginFrame(isGameMode);
        const ReepEngine::GameViewport::Rect& viewportRect = gameViewport_->GetGameViewportRect();
        if (viewportRect.height > 1.0f) {
            camera_->SetAspectRatio(viewportRect.width / viewportRect.height);
            camera_->Update();
            cameraProjectionUpdated = true;
        }
    }
    if (screenSpaceFakeShadowPass_) {
        if (dxCommon) {
            screenSpaceFakeShadowPass_->SetRenderTargetSize(
                static_cast<float>(dxCommon->GetRenderTextureWidth()),
                static_cast<float>(dxCommon->GetRenderTextureHeight()));
        }
        screenSpaceFakeShadowPass_->SetDebugMode(runtimeModeController_ ? runtimeModeController_->IsDebugMode() : false);
    }
#ifdef USE_IMGUI
    const bool shouldShowPlayerActionDebugVisuals =
        !runtimeModeController_ || runtimeModeController_->ShouldDrawDebugUi();
    const ImGuiIO& imguiIO = ImGui::GetIO();
    const bool isGizmoInteracting = skinningEditor_ && skinningEditor_->IsGizmoInteracting();
    const bool isImGuiInputActive = imguiIO.WantTextInput || ImGui::IsAnyItemActive();
    const bool isGameViewportMouse = gameViewport_ && gameViewport_->IsMouseInGameViewport();
    const bool isGameplayInputEditing = imguiIO.WantTextInput || (ImGui::IsAnyItemActive() && !isGameViewportMouse);
    const bool gameViewHovered = gameViewport_ ? gameViewport_->IsGameViewHovered() : isGameMode;
    const bool gameViewFocused = gameViewport_ ? gameViewport_->IsGameViewFocused() : isGameMode;
    if (editorCameraController_) {
        editorCameraController_->Update(
            unscaledDeltaTime,
            input,
            gameViewHovered,
            gameViewFocused,
            isImGuiInputActive,
            isGizmoInteracting,
            isCameraRigActive || isGameMode);
    }
    const bool canUseGameInput =
        gameViewport_
            ? gameViewport_->IsGameInputActive(
                isGameplayInputEditing,
                editorCameraController_ && editorCameraController_->IsRightMouseFlyActive(),
                isGizmoInteracting || isDeathSequenceActive)
            : ((isGameMode || gameViewHovered || gameViewFocused) && !isGizmoInteracting && !isDeathSequenceActive);
#else
    constexpr bool kShowPlayerActionDebugVisualsWithoutImGui = false;
    const bool shouldShowPlayerActionDebugVisuals = kShowPlayerActionDebugVisualsWithoutImGui;
    if (gameViewport_) {
        gameViewport_->BeginFrame(true);
        const ReepEngine::GameViewport::Rect& viewportRect = gameViewport_->GetGameViewportRect();
        if (viewportRect.height > 1.0f) {
            camera_->SetAspectRatio(viewportRect.width / viewportRect.height);
            camera_->Update();
            cameraProjectionUpdated = true;
        }
    }
    if (editorCameraController_) {
        editorCameraController_->Update(
            unscaledDeltaTime,
            input,
            true,
            true,
            false,
            false,
            true);
    }
    const bool canUseGameInput =
        gameViewport_
            ? gameViewport_->IsGameInputActive(
                false,
                editorCameraController_ && editorCameraController_->IsRightMouseFlyActive(),
                isDeathSequenceActive)
            : (!(editorCameraController_ && editorCameraController_->IsRightMouseFlyActive()) && !isDeathSequenceActive);
#endif
    if (player_) {
        player_->SetGameViewInputActive(canUseGameInput);
        player_->SetActionDebugVisualsEnabled(shouldShowPlayerActionDebugVisuals);
    }
    if (playerBulletManager_) {
        playerBulletManager_->SetGameViewInputActive(canUseGameInput);
    }
    if (boostController_) {
        boostController_->SetGameViewInputActive(canUseGameInput);
    }
    if (runtimeModeController_) {
        runtimeModeController_->EndCameraModeSwitchDiagnostics(camera_.get(), cameraProjectionUpdated);
    }

    const bool chasePreviewActive = IsKrakenChasePreviewActive();
    const bool krakenCombatActive = krakenTentacleWaveEncounter_ &&
        krakenTentacleWaveEncounter_->GetState() == KrakenTentacleWaveEncounterState::kActive;
    const bool presentationBeforeUpdate = isDeathSequenceActive
        || (krakenTentacleWaveEncounter_ && krakenTentacleWaveEncounter_->IsDedicatedCameraPresentationActive())
        || (!krakenCombatActive && railShooterCameraRig_ && railShooterCameraRig_->IsGameplayPresentationActive());
    const bool ordinaryCombat = isGameMode && !presentationBeforeUpdate && !chasePreviewActive
        && !(enemyWaveManager_ && enemyWaveManager_->IsStageComplete());
    if (stageCombatState_) stageCombatState_->SetGameplayActive(ordinaryCombat);
    if (boostController_) boostController_->BeginFrame(unscaledDeltaTime,
        ordinaryCombat || (chasePreviewActive && isGameMode), frameTimer.GetRawDeltaTime());
    if (combatSlowMotionController_) {
        if (presentationBeforeUpdate || chasePreviewActive) combatSlowMotionController_->Reset();
        combatSlowMotionController_->Update(unscaledDeltaTime);
    }
    // 戦闘の時間効果は従来どおり使用し、回避加速はレール進行にだけ適用する。
    const float combatScale = combatSlowMotionController_ ? combatSlowMotionController_->GetTimeScale() : 1.0f;
    gameplayDeltaTime = unscaledDeltaTime * combatScale;
    if (volumetricCloudPass) volumetricCloudPass->SetGameplayFlowActive(isGameMode);
    const float effectDeltaTime = combatSlowMotionController_ && !combatSlowMotionController_->ShouldUseScaledDeltaForEffects()
        ? unscaledDeltaTime : gameplayDeltaTime;

    if (input->PushKey(DIK_0)) audio->PlayAudio("resources/sounds/Alarm01.mp3");

    if (!chasePreviewActive) PreUpdateKrakenTentacleWaveEncounter(gameplayDeltaTime);
    const bool dedicatedCameraPresentation = isDeathSequenceActive ||
        (krakenTentacleWaveEncounter_ && krakenTentacleWaveEncounter_->IsDedicatedCameraPresentationActive());
    if (railShooterCameraRig_) {
        railShooterCameraRig_->SetRuntimeContext(player_.get(), boostController_.get(), isGameMode,
            dedicatedCameraPresentation,
            isDeathSequenceActive || (krakenTentacleWaveEncounter_ && krakenTentacleWaveEncounter_->ShouldSuppressPlayerAttitude()));
        railShooterCameraRig_->Update(gameplayDeltaTime);
    }
    if (cameraShakeController_) {
        cameraShakeController_->SetGameplayEventsEnabled(isGameMode && !dedicatedCameraPresentation && !chasePreviewActive
            && !(railShooterCameraRig_ && railShooterCameraRig_->IsGameplayPresentationActive()));
    }
    const bool gameplayCameraFollow = railShooterCameraRig_ && railShooterCameraRig_->UsesGameplayComposition();
    if (projectileRailMotionAdapter_) {
        projectileRailMotionAdapter_->BeginFrame();
    }
    if (cameraShakeController_ && !gameplayCameraFollow) {
        cameraShakeController_->UpdateAndApply(gameplayDeltaTime, camera_.get());
    }
    if (levelSceneRuntime_) {
        levelSceneRuntime_->SetCameraRigPreviewState(
            isCameraRigActive,
            !shouldDrawRailDebug || (railShooterCameraRig_ && railShooterCameraRig_->ShouldHideRailDebugWhileActive()),
            !shouldDrawRailDebug || (railShooterCameraRig_ && railShooterCameraRig_->ShouldHideRailPointsWhileActive()),
            !shouldDrawEventDebug || (railShooterCameraRig_ && railShooterCameraRig_->ShouldHideEventDebugWhileActive()),
            !shouldDrawLevelDebug || (railShooterCameraRig_ && railShooterCameraRig_->IsGameplayPreviewModeEnabled()));
    }
    camera_->Update();
    if (playerRailController_ && !gameplayCameraFollow) {
        playerRailController_->Update(gameplayDeltaTime);
    }
    if (!playerRailFlightVisualTiltController_ && player_ && railShooterCameraRig_) {
        playerRailFlightVisualTiltController_ =
            std::make_unique<PlayerRailFlightVisualTiltController>();
        playerRailFlightVisualTiltController_->Initialize(
            player_.get(), railShooterCameraRig_.get());
    }
    if (playerRailFlightVisualTiltController_) {
        playerRailFlightVisualTiltController_->Update(
            gameplayDeltaTime, isGameMode, !isDeathSequenceActive);
    }
    if (playerBulletCancelEffectController_) {
        playerBulletCancelEffectController_->BeginFrame();
    }
    if (enemyDefeatEffectController_) {
        enemyDefeatEffectController_->BeginFrame();
    }
    if (impactDistortionController_) {
        impactDistortionController_->BeginFrame();
    }
    if (player_) {
        player_->Update(gameplayDeltaTime);
    }
    if (playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished()) { UpdateDeathPresentation(); return; }
    // Finalize the render camera after movement, before exhaust, reticle, locks
    // and shots consume it. The rail itself is advanced only once above.
    if (railShooterCameraRig_) {
        railShooterCameraRig_->UpdatePlayerFollow(gameplayDeltaTime, frameTimer.GetRawDeltaTime());
    }
    if (cameraShakeController_ && gameplayCameraFollow) {
        cameraShakeController_->UpdateAndApply(gameplayDeltaTime, camera_.get());
    }
    camera_->Update();
    if (player_ && gameplayCameraFollow) {
        player_->RefreshCameraPresentation(gameplayDeltaTime);
    }
    if (playerDamageFeedbackController_) {
        playerDamageFeedbackController_->Update(gameplayDeltaTime);
    }
    if (boostController_) {
        boostController_->RefreshPresentation(railShooterCameraRig_ ? railShooterCameraRig_->GetAppliedBoostPower() : 0.0f);
    }
    if (playerSonicBoostRingController_) {
        playerSonicBoostRingController_->SetDebugVisualsEnabled(shouldDrawLevelDebug);
        playerSonicBoostRingController_->Update(effectDeltaTime);
    }
    if (playerBarrelRollRingController_) {
        playerBarrelRollRingController_->Update(effectDeltaTime);
    }
    if (playerBulletCancelEffectController_) {
        playerBulletCancelEffectController_->Update(effectDeltaTime);
    }
    if (playerJetExhaustController_) {
        playerJetExhaustController_->SetDebugVisualsEnabled(shouldDrawLevelDebug);
        playerJetExhaustController_->SetPlayerAlive(!(playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished()));
        playerJetExhaustController_->Update(effectDeltaTime);
    }
    bool chasePreviewStarted = false;
#ifdef USE_IMGUI
    if (!contestDemo && isGameMode && !krakenChaseFromCarrier_ && !IsKrakenBodyBattleActive() &&
        (krakenChaseStartRequested_ || input->TriggerKey(DIK_F7))) {
        krakenChaseStartRequested_ = false;
        chasePreviewStarted = StartKrakenChasePreview(nullptr, true);
    }
#endif
    if (chasePreviewActive || chasePreviewStarted) {
        if (!chasePreviewStarted) UpdateKrakenChasePreview(isGameMode ? unscaledDeltaTime : 0.0f);
        if (isGameMode && krakenChasePreview_->IsDamageTrialActive() && playerBulletManager_) {
            if (aimCorridorVisualController_) {
                aimCorridorVisualController_->SetGameModeActive(true);
                aimCorridorVisualController_->SetPlayerAlive(true);
                aimCorridorVisualController_->Update(unscaledDeltaTime);
            }
            // F7 uses the normal aiming and shot input without running the stage encounter.
            playerBulletManager_->SetAimRuntimeContext(aimCorridorVisualController_.get(), nullptr, nullptr, true, true);
            playerBulletManager_->UpdateNormalShotsOnly(unscaledDeltaTime);
            krakenChasePreview_->UpdateDamageTrial(unscaledDeltaTime, *playerBulletManager_, *camera_);
        }
        if (playerHudController_) {
            playerHudController_->SetGameModeActive(isGameMode);
            playerHudController_->Update(unscaledDeltaTime);
        }
        if (postEffectController_) postEffectController_->Update(gameplayDeltaTime, unscaledDeltaTime);
        if (gameplaySpeedLineController_) {
            gameplaySpeedLineController_->Update(effectDeltaTime,
                isGameMode && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle);
        }
        UpdateSceneScenery(gameplayDeltaTime);
#ifdef USE_IMGUI
        if (debugGui_) debugGui_->DrawImGui(dxCommon,
            !runtimeModeController_ || runtimeModeController_->ShouldDrawDebugUi(), volumetricCloudPass);
        if (gameViewport_) krakenChasePreview_->DrawTrialFocusLines(*camera_, *gameViewport_);
#endif
        return;
    }
    const bool isPlayerAliveForAim =
        !(playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished());
    if (!aimCorridorVisualController_) {
        aimCorridorVisualController_ = std::make_unique<AimCorridorVisualController>();
        aimCorridorVisualController_->Initialize(MyGame::GetInstance()->GetSpriteCommon(), player_.get(), camera_.get());
    }
    if (!aimCorridorTargetingController_ && aimCorridorVisualController_) {
        aimCorridorTargetingController_ = std::make_unique<AimCorridorTargetingController>();
        aimCorridorTargetingController_->Initialize(
            dxCommon, playerLockOnTargetProvider_.get(), camera_.get(), aimCorridorVisualController_.get());
    }
    if (aimCorridorVisualController_) {
        aimCorridorVisualController_->SetGameModeActive(isGameMode);
        aimCorridorVisualController_->SetPlayerAlive(isPlayerAliveForAim);
        aimCorridorVisualController_->Update(unscaledDeltaTime);
    }
    if (playerBulletManager_) {
        playerBulletManager_->SetAimRuntimeContext(
            aimCorridorVisualController_.get(), aimCorridorTargetingController_.get(), playerLockOnTargetProvider_.get(),
            isGameMode, isPlayerAliveForAim);
    }
    if (playerBulletManager_) {
        PlayerBulletManager::AutomatedFire automated;
        if (contestDemo && ordinaryCombat && aimCorridorTargetingController_ && enemyManager_ && gameViewport_) {
            const auto command = contestDemo->UpdateGameplay(gameplayDeltaTime, *enemyManager_,
                *aimCorridorTargetingController_, *gameViewport_);
            automated = { command.normalFire, command.missileTarget };
            playerBulletManager_->SetGameViewInputActive(gameViewport_->IsMouseInGameViewport());
        }
        const auto launched = playerBulletManager_->Update(gameplayDeltaTime, contestDemo ? &automated : nullptr);
        if (contestDemo && launched) contestDemo->RecordMissileLaunch(launched);
    }
    if (startupEnemySpawnController_ && !contestDemo) {
        startupEnemySpawnController_->Update(gameplayDeltaTime);
    }
    if (enemyManager_) {
        enemyManager_->Update(gameplayDeltaTime);
    }
    UpdateKrakenTentacleMidboss(gameplayDeltaTime);
    if (ordinaryCombat) UpdateKrakenBodyBattle(gameplayDeltaTime);
    if (playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished()) { UpdateDeathPresentation(); return; }
    if (TryBeginKrakenChaseAfterMidboss() || TryBeginStageClear()) return;
    PostKrakenUpdateKrakenTentacleWaveEncounter();
    if (influenceFieldManager_) {
        influenceFieldManager_->SetDebugVisualsEnabled(shouldDrawLevelDebug);
        influenceFieldManager_->Update(gameplayDeltaTime);
    }
    if (playerBulletEnemyCollision_) {
        playerBulletEnemyCollision_->Update(contestDemo);
    }
    if (carrierMidboss_) {
        carrierMidboss_->Update(gameplayDeltaTime, ordinaryCombat);
        if (carrierMidboss_->IsCaptureActive()) {
            UpdateCarrierCapturePresentation(0.0f);
            return;
        }
    }
    if (enemyAttackController_ && !contestDemo) {
        enemyAttackController_->Update(gameplayDeltaTime);
    }
    if (enemyBulletManager_) {
        enemyBulletManager_->Update(gameplayDeltaTime);
    }
    if (playerEnemyBulletCollision_) {
        playerEnemyBulletCollision_->Update();
    }
    if (playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished()) {
        UpdateDeathPresentation();
        return;
    }
    if (playerHudController_) {
        playerHudController_->SetGameModeActive(isGameMode);
        playerHudController_->Update(unscaledDeltaTime);
    }
    if (aimCorridorTargetingController_) {
        aimCorridorTargetingController_->SetGameModeActive(isGameMode);
        aimCorridorTargetingController_->SetPlayerAlive(isPlayerAliveForAim);
        auto* mouseViewport = playerBulletManager_ && playerBulletManager_->UsesMouseAim() ? gameViewport_.get() : nullptr;
        bool mouseAcquisition = ordinaryCombat && mouseViewport && player_ && player_->IsEnabled() &&
            playerBulletManager_->CanShowMouseAim();
        if (contestDemo) {
            mouseAcquisition = mouseAcquisition && contestDemo->IsAcquiringLock();
        } else {
            mouseAcquisition = mouseAcquisition && mouseViewport->IsGameWindowActive();
#ifdef USE_IMGUI
            mouseAcquisition = mouseAcquisition && !imguiIO.MouseDrawCursor && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
#endif
        }
        aimCorridorTargetingController_->SetMouseAimViewport(mouseViewport, mouseAcquisition);
        aimCorridorTargetingController_->Update(gameplayDeltaTime, unscaledDeltaTime);
    }
    if (impactDistortionController_) {
        impactDistortionController_->Update(effectDeltaTime);
    }
    if (combatEffectController_) {
        combatEffectController_->Update(effectDeltaTime, camera_.get());
    }
    if (enemyDefeatEffectController_) {
        enemyDefeatEffectController_->Update(effectDeltaTime);
    }
    if (postEffectController_) {
        postEffectController_->Update(gameplayDeltaTime, unscaledDeltaTime);
    }
    if (warningUIController_) {
        warningUIController_->Update(unscaledDeltaTime);
    }
    if (gameOverFlowController_) {
        gameOverFlowController_->Update();
    }
    if (playerEventTriggerBridge_ && !contestDemo) {
        playerEventTriggerBridge_->Update(railShooterCameraRig_ && railShooterCameraRig_->GetLastBoostRailAdvance() > 0.0f);
    }
    if (levelSceneRuntime_) {
        levelSceneRuntime_->Update(gameplayDeltaTime);
    }
    if (eventActionDispatcher_ && !contestDemo) {
        eventActionDispatcher_->Update();
    }
    if (enemyWaveManager_) {
        // 母艦戦のウェーブを本体戦が終わるまで完了扱いにしない。
        const auto heldWave = IsKrakenBodyBattleActive() ? std::string_view{CarrierMidbossController::kBattleWaveId}
            : (carrierMidboss_ ? carrierMidboss_->GetHeldWaveId() : std::string_view{});
        enemyWaveManager_->Update(gameplayDeltaTime, heldWave);
    }
    PostWaveUpdateKrakenTentacleWaveEncounter(gameplayDeltaTime);
    if (stageCombatState_) stageCombatState_->UpdateProgress(gameplayDeltaTime, isGameMode && !presentationBeforeUpdate
        && !(playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished())
        && !(enemyWaveManager_ && enemyWaveManager_->IsStageComplete()));
    if ((playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished())
        || (krakenTentacleWaveEncounter_ && krakenTentacleWaveEncounter_->IsDedicatedCameraPresentationActive())) {
        if (boostController_) boostController_->Cancel();
        if (cameraShakeController_) cameraShakeController_->SetGameplayEventsEnabled(false);
    }
    if (gameplaySpeedLineController_) {
        gameplaySpeedLineController_->Update(effectDeltaTime, isGameMode
            && !(playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished())
            && !(krakenTentacleWaveEncounter_ && krakenTentacleWaveEncounter_->IsDedicatedCameraPresentationActive())
            && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle);
    }
    if (enemyLaserTelegraphController_) {
        enemyLaserTelegraphController_->Update(gameplayDeltaTime);
    }
    UpdateSceneScenery(gameplayDeltaTime);
    objectRandomTime_ += gameplayDeltaTime;
    if (animatedCubeObject_ && hasAnimatedCubeAnimation_) {
        animatedCubeAnimationTime_ += gameplayDeltaTime;
        const float duration = (std::max)(animatedCubeClip_.duration, 0.0001f);
        if (animatedCubeAnimationTime_ >= duration) {
            animatedCubeAnimationTime_ = std::fmod(animatedCubeAnimationTime_, duration);
        }

        if (const ReepEngine::JointTrack* animatedCubeTrack = FindJointTrack(animatedCubeClip_, "AnimatedCube")) {
            if (!animatedCubeTrack->translate.keyframes.empty()) {
                animatedCubeObject_->SetTranslate(ReepEngine::CalculateValue(animatedCubeTrack->translate.keyframes, animatedCubeAnimationTime_));
            }
            if (!animatedCubeTrack->rotate.keyframes.empty()) {
                ReepEngine::Quaternion rotation = ReepEngine::CalculateValue(animatedCubeTrack->rotate.keyframes, animatedCubeAnimationTime_);
                animatedCubeObject_->SetRotate(ReepEngine::ConvertQuaternionToEulerXYZ(rotation));
            }
            if (!animatedCubeTrack->scale.keyframes.empty()) {
                animatedCubeObject_->SetScale(ReepEngine::CalculateValue(animatedCubeTrack->scale.keyframes, animatedCubeAnimationTime_));
            }
        }
    }

    object3dSphere_->SetEnvironmentMapEnabled(isSphereEnvironmentMapEnabled_);
    object3dSphere_->SetEnvironmentMapIntensity(sphereEnvironmentMapIntensity_);
    object3dSphere_->SetDissolveEnabled(isObjectDissolveEnabled_);
    object3dSphere_->SetDissolveThreshold(objectDissolveThreshold_);
    object3dSphere_->SetDissolveEdgeWidth(objectDissolveEdgeWidth_);
    object3dSphere_->SetDissolveEdgeGlowStrength(objectDissolveEdgeGlowStrength_);
    object3dSphere_->SetDissolveEdgeNoiseStrength(objectDissolveEdgeNoiseStrength_);
    object3dSphere_->SetDissolveEdgeColor({
        objectDissolveEdgeColor_[0],
        objectDissolveEdgeColor_[1],
        objectDissolveEdgeColor_[2],
        objectDissolveEdgeColor_[3]
        });
    object3dSphere_->SetRandomEnabled(isObjectRandomEnabled_);
    object3dSphere_->SetRandomPreview(isObjectRandomPreview_);
    object3dSphere_->SetRandomIntensity(objectRandomIntensity_);
    object3dSphere_->SetRandomTime(objectRandomTime_);
    object3d_->Update();
    object3dSphere_->Update();
    if (animatedCubeObject_) {
        animatedCubeObject_->Update();
    }

    const ReepEngine::Skeleton* activeSkinningTarget = skinningEditor_ ? skinningEditor_->GetTargetSkeleton() : nullptr;
    const float activeSkinnedPreviewScale = skinningEditor_ ? skinningEditor_->GetActivePreviewScale() : 1.0f;
    const ReepEngine::Vector3 activeSkinnedPreviewRotation = skinningEditor_ ? skinningEditor_->GetActivePreviewRotation() : ReepEngine::Vector3{ 0.0f, 0.0f, 0.0f };
    auto applyActiveSkinnedPreviewTransform = [&](ReepEngine::Object3d* object, const ReepEngine::Skeleton* skeleton) {
        if (object && activeSkinningTarget == skeleton) {
            object->SetScale({ activeSkinnedPreviewScale, activeSkinnedPreviewScale, activeSkinnedPreviewScale });
            object->SetRotate(activeSkinnedPreviewRotation);
        }
    };
    applyActiveSkinnedPreviewTransform(skinningPreviewObject_.get(), skinningPreviewSkeleton_.get());
    if (skinningPreviewObject_) {
        skinningPreviewObject_->Update();
    }
    for (auto& primitivePreviewObject : primitivePreviewObjects_) {
        primitivePreviewObject->Update();
    }
    if (primitiveEffectSystem_) {
        primitiveEffectSystem_->Update(effectDeltaTime);
    }
    debugSprite_->Update();

    if (input->PushKey(DIK_H)) {
        particleManager->Emit("Hit", object3dSphere_->GetTransform().translate, 0);
    }

    if (input->TriggerKey(DIK_P)) {
        particleManager->Emit(particleTexturePath_, object3dSphere_->GetTransform().translate, 1);
    }

    particleManager->Update(camera_.get(), effectDeltaTime);
    if (shouldDrawLevelDebug && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle && gpuParticleSystem_) {
        gpuParticleSystem_->SetDeltaTime(effectDeltaTime);
        gpuParticleSystem_->Update(camera_.get());
    }
    if (shouldDrawLevelDebug && skinningEditor_) {
        if (skinningPreviewSkeleton_) {
            skinningPreviewSkeleton_->UpdateWorldTransforms();
        }
        skinningEditor_->Update(unscaledDeltaTime);
#ifndef USE_IMGUI
        if (skinningPreviewModel_) {
            skinningEditor_->RefreshKrakenMotionPreviewDiagnostics();
        }
#endif
    }

    if (runtimeModeController_) {
        ReepEngine::RuntimeModeController::PerformanceStats stats{};
        if (dxCommon) {
            stats.renderTextureWidth = dxCommon->GetRenderTextureWidth();
            stats.renderTextureHeight = dxCommon->GetRenderTextureHeight();
            stats.depthTextureWidth = dxCommon->GetDepthBufferWidth();
            stats.depthTextureHeight = dxCommon->GetDepthBufferHeight();
            stats.internalRenderScale = dxCommon->GetOffscreenRenderScale();
            stats.presentInterval = dxCommon->GetPresentInterval();
            stats.fixedFpsWaitEnabled = dxCommon->IsFixedFpsWaitEnabled();
            const D3D12_VIEWPORT offscreenViewport = dxCommon->GetOffscreenViewport();
            const D3D12_RECT offscreenScissor = dxCommon->GetOffscreenScissorRect();
            const D3D12_VIEWPORT backBufferViewport = dxCommon->GetBackBufferViewport();
            const D3D12_RECT backBufferScissor = dxCommon->GetBackBufferScissorRect();
            stats.currentViewportWidth = offscreenViewport.Width;
            stats.currentViewportHeight = offscreenViewport.Height;
            stats.currentScissorWidth = static_cast<int>(offscreenScissor.right - offscreenScissor.left);
            stats.currentScissorHeight = static_cast<int>(offscreenScissor.bottom - offscreenScissor.top);
            stats.backBufferViewportWidth = backBufferViewport.Width;
            stats.backBufferViewportHeight = backBufferViewport.Height;
            stats.backBufferScissorWidth = static_cast<int>(backBufferScissor.right - backBufferScissor.left);
            stats.backBufferScissorHeight = static_cast<int>(backBufferScissor.bottom - backBufferScissor.top);
        }
        if (gameViewport_) {
            const ReepEngine::GameViewport::Rect& rect = gameViewport_->GetGameViewportRect();
            stats.gameViewportWidth = rect.width;
            stats.gameViewportHeight = rect.height;
        }
        if (volumetricCloudPass) {
            stats.cloudEnabled = volumetricCloudPass->IsEnabled() && isVolumetricCloudVisible_;
            stats.cloudResolutionScale = volumetricCloudPass->GetCloudResolutionScale();
            stats.lowResolutionCloudEnabled = volumetricCloudPass->IsLowResolutionCloudEnabled();
            stats.cloudCompositeEnabled = volumetricCloudPass->IsCloudCompositeEnabled();
            stats.depthAwareCloudUpsampleEnabled = volumetricCloudPass->IsDepthAwareUpsampleEnabled();
        }
        if (ReepEngine::WinApp* winApp = MyGame::GetInstance()->GetWinApp()) {
            stats.windowWidth = winApp->GetClientWidth();
            stats.windowHeight = winApp->GetClientHeight();
        }
        stats.activeEnemyCount = enemyManager_ ? enemyManager_->GetActiveCount() : 0;
        stats.enemyBulletCount = enemyBulletManager_ ? enemyBulletManager_->GetActiveCount() : 0;
        stats.playerBulletCount = playerBulletManager_ ? playerBulletManager_->GetActiveCount() : 0;
        stats.primitiveEffectCount = primitiveEffectSystem_ ? primitiveEffectSystem_->GetEffectCount() : 0;
        stats.gpuParticleActiveEstimate =
            (gameplaySpeedLineController_ ? gameplaySpeedLineController_->GetActiveParticleEstimate() : 0u) +
            (gpuParticleSystem_ ? gpuParticleSystem_->GetActiveCountEstimate() : 0u) +
            (gpuParticleEffectPlayer_ ? gpuParticleEffectPlayer_->GetActiveParticleEstimate() : 0u);
        runtimeModeController_->SetPerformanceStats(stats);
    }

#ifdef USE_IMGUI
    const bool showDebugUi = !runtimeModeController_ || runtimeModeController_->ShouldDrawDebugUi();
    if (debugGui_ && !contestDemo) {
        debugGui_->DrawImGui(dxCommon, showDebugUi, volumetricCloudPass);
    }
#endif

    if (volumetricCloudPass && cloudVolume_) {
        cloudProjectedBounds_ = volumetricCloudPass->BuildProjectedBounds(camera_.get(), cloudVolume_.get());
    } else {
        cloudProjectedBounds_ = {};
    }
}

void GameScene::UpdateSceneScenery(float deltaTime) {
    if (cloudVolume_) cloudVolume_->Update(deltaTime);
    const auto* clouds = MyGame::GetInstance()->GetVolumetricCloudPass();
    cloudProjectedBounds_ = clouds && cloudVolume_ ? clouds->BuildProjectedBounds(camera_.get(), cloudVolume_.get())
        : ReepEngine::VolumetricCloudPass::ProjectedBounds{};

    if (isSkyboxFollowCamera_) skyboxTranslate_ = camera_->GetTranslate();
    skybox_->SetCamera(camera_.get());
    skybox_->SetScale(skyboxScale_);
    skybox_->SetTranslate(skyboxTranslate_);
    skybox_->Update();
}

