#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "GameScene.h"
#include "Engine/Game/Boss/CarrierMidbossController.h"
#include "MyGame.h"
#include "Engine/Game/GameState/StageStartSequenceController.h"
#include "Engine/Game/GameState/StageClearSequenceController.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Core/GpuTimestampProfiler.h"
#include "Engine/Core/RuntimeModeController.h"
#include "Engine/Editor/SkinningEditor.h"
#include "Engine/Game/Boss/Kraken/KrakenChasePreview.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossController.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Effect/GameplaySpeedLineController.h"
#include "Engine/Game/Effect/ImpactDistortionController.h"
#include "Engine/Game/Effect/PostEffectController.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/Enemy/EnemyDefeatEffectController.h"
#include "Engine/Game/Enemy/EnemyLaserTelegraphController.h"
#include "Engine/Game/Enemy/EnemyManager.h"
#include "Engine/Game/Field/InfluenceFieldManager.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/PlayerDamageFeedbackController.h"
#include "Engine/Game/Player/PlayerBarrelRollRingController.h"
#include "Engine/Game/Player/PlayerBulletCancelEffectController.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Game/Player/PlayerJetExhaustController.h"
#include "Engine/Game/Player/PlayerSonicBoostRingController.h"
#include "Engine/Game/Targeting/AimCorridorTargetingController.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"
#include "Engine/Game/UI/PlayerHudController.h"
#include "Engine/Game/UI/WarningUIController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/CloudVolume.h"
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Engine/Graphics/Effect/PrimitiveEffectSystem.h"
#include "Engine/Graphics/Model/GltfSkinnedModel.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"
#include "Engine/Graphics/Particle/ParticleManager.h"
#include "Engine/Graphics/Shadow/ScreenSpaceFakeShadowPass.h"
#include "Engine/Graphics/Skybox/Skybox.h"
#include "Engine/Graphics/Sprite/Sprite.h"
#include "Engine/Level/LevelSceneRuntime.h"

void GameScene::DrawSceneRender() {
    renderStyleComparison::GameDrawScope styleScope;
    auto dxCommon = MyGame::GetInstance()->GetDxCommon();
    auto object3dCommon = MyGame::GetInstance()->GetObject3dCommon();
    auto skyboxCommon = MyGame::GetInstance()->GetSkyboxCommon();
    auto volumetricCloudPass = MyGame::GetInstance()->GetVolumetricCloudPass();
    auto particleManager = ReepEngine::ParticleManager::GetInstance();
    auto spriteCommon = MyGame::GetInstance()->GetSpriteCommon();
    const bool stageStartActive = stageStart_ && stageStart_->IsActive();
    const bool clearActive = stageClear_ && stageClear_->IsActive();
    const bool deathActive = playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished();
    const bool carrierCaptureActive = carrierMidboss_ && carrierMidboss_->IsCaptureActive();
    const bool aircraftVisible = (!carrierCaptureActive || carrierMidboss_->ShowsCaptureAircraft()) &&
        (!stageStartActive || stageStart_->IsAircraftVisible()) &&
        (!deathActive || playerDeathSequenceController_->IsAircraftVisible()) &&
        (!clearActive || stageClear_->IsAircraftVisible());
    const bool chasePreviewActive = IsKrakenChasePreviewActive();
    const bool trialVisible = chasePreviewActive && krakenChasePreview_->IsDamageTrialActive() && !clearActive && !deathActive;
    const bool combatVisible = !clearActive && !deathActive && !chasePreviewActive && !carrierCaptureActive;
    const bool effectsVisible = !carrierCaptureActive && !chasePreviewActive && (!clearActive || (aircraftVisible && !stageClear_->IsResultBackground()));
    const bool shouldDrawDebugVisuals =
        !stageStartActive && combatVisible && runtimeModeController_ ? runtimeModeController_->ShouldDrawLevelDebug() : false;
    const ReepEngine::RuntimeModeController::ShadowLikeDebugSettings shadowDebugSettings =
        runtimeModeController_ ? runtimeModeController_->GetShadowLikeDebugSettings() : ReepEngine::RuntimeModeController::ShadowLikeDebugSettings{};

    auto& profiler = dxCommon->GetGpuProfiler();
    const auto mainToken = profiler.Begin(dxCommon->GetCommandList(), ReepEngine::GpuTimestampProfiler::Stage::kMainScene, {});
    if(volumetricCloudPass)volumetricCloudPass->PrepareSceneryFlow(camera_.get(),cloudVolume_.get());
    if (isSkyboxVisible_) {
        skyboxCommon->CommonDrawSetting();
        const auto skyToken=profiler.Begin(dxCommon->GetCommandList(),ReepEngine::GpuTimestampProfiler::Stage::kBackground,{});
        skybox_->Draw();
        profiler.End(dxCommon->GetCommandList(),skyToken);
    }

    ID3D12GraphicsCommandList* commandList = dxCommon->GetCommandList();
    if (shouldDrawDebugVisuals && skinningPreviewModel_) {
        skinningPreviewModel_->DispatchComputeSkinning(commandList);
    }

    object3dCommon->CommonDrawSetting((ReepEngine::Object3dCommon::BlendMode)currentBlendMode_);

    if (shouldDrawDebugVisuals && isFenceVisible_) {
        object3d_->Draw();
    }
    if (shouldDrawDebugVisuals && isSphereVisible_) {
        object3dSphere_->Draw();
    }
    if (shouldDrawDebugVisuals && isAnimatedCubeVisible_ && animatedCubeObject_) {
        animatedCubeObject_->Draw();
    }
    const ReepEngine::Skeleton* activeSkinningTarget = skinningEditor_ ? skinningEditor_->GetTargetSkeleton() : nullptr;
    if (shouldDrawDebugVisuals &&
        isSkinnedModelVisible_ &&
        skinningPreviewObject_ &&
        activeSkinningTarget == skinningPreviewSkeleton_.get()) {
        skinningPreviewObject_->Draw();
    }
    if (shouldDrawDebugVisuals && isPrimitivePreviewVisible_) {
        for (auto& primitivePreviewObject : primitivePreviewObjects_) {
            primitivePreviewObject->Draw();
        }
    }
    if (shouldDrawDebugVisuals && levelSceneRuntime_) {
        levelSceneRuntime_->Draw();
    }
    const auto aircraftToken=profiler.Begin(commandList,ReepEngine::GpuTimestampProfiler::Stage::kAircraft,{});
    if (player_ && aircraftVisible) {
        player_->Draw();
    }
    profiler.End(commandList,aircraftToken);
    if (playerBulletManager_ && (combatVisible || trialVisible)) {
        playerBulletManager_->Draw();
    }
    const auto enemyAircraftToken=profiler.Begin(commandList,ReepEngine::GpuTimestampProfiler::Stage::kAircraft,{});
    if (carrierMidboss_ && (combatVisible || carrierCaptureActive)) carrierMidboss_->Draw();
    if (enemyManager_ && combatVisible) {
        enemyManager_->Draw();
    }
    profiler.End(commandList,enemyAircraftToken);
    if (enemyBulletManager_ && combatVisible) {
        enemyBulletManager_->Draw();
    }
    if (enemyLaserTelegraphController_ && combatVisible && !shadowDebugSettings.disableEffects) {
        enemyLaserTelegraphController_->Draw();
    }
    if (!clearActive && influenceFieldManager_) {
        influenceFieldManager_->DrawDebug();
    }
    if (!chasePreviewActive && !deathActive && (!clearActive || stageClear_->NeedsTentacleUpdate())) DrawKrakenTentacleMidboss();
    if (!clearActive && !deathActive) DrawKrakenChasePreview();
    if (deathActive) playerDeathSequenceController_->Draw();
    if (!stageStartActive && combatVisible && screenSpaceFakeShadowPass_ && !shadowDebugSettings.disableFakeShadow) {
        screenSpaceFakeShadowPass_->Draw(camera_.get());
    }
    if (effectsVisible && primitiveEffectSystem_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disablePrimitiveEffect) {
        primitiveEffectSystem_->Draw();
    }
    if (effectsVisible && combatEffectController_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle) {
        combatEffectController_->Draw();
    }
    if (aircraftVisible && playerJetExhaustController_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle) {
        playerJetExhaustController_->Draw();
    }
    if (!clearActive && !carrierCaptureActive && playerSonicBoostRingController_ && !shadowDebugSettings.disableEffects) {
        playerSonicBoostRingController_->Draw();
    }
    if (!clearActive && !carrierCaptureActive && playerBarrelRollRingController_ && !shadowDebugSettings.disableEffects) {
        playerBarrelRollRingController_->Draw();
    }
    if (!clearActive && !carrierCaptureActive && playerBulletCancelEffectController_ && !shadowDebugSettings.disableEffects) {
        playerBulletCancelEffectController_->Draw();
    }
    if (effectsVisible && enemyDefeatEffectController_ && !shadowDebugSettings.disableEffects) {
        enemyDefeatEffectController_->Draw();
    }

    profiler.End(commandList, mainToken);
    if (volumetricCloudPass) {
        ReepEngine::Vector4 centerRadius{}, directionStrength{};
        if (!shadowDebugSettings.disableEffects) {
            const bool captureOpening = carrierCaptureActive &&
                carrierMidboss_->GetCaptureCloudOpening(centerRadius, directionStrength);
            if (!captureOpening && krakenChasePreview_) krakenChasePreview_->GetCloudOpening(centerRadius, directionStrength);
        }
        volumetricCloudPass->SetTransientCloudOpening(centerRadius, directionStrength);
        volumetricCloudPass->MarkGpuScene();
    }
    if (isVolumetricCloudVisible_ && !shadowDebugSettings.disableClouds && volumetricCloudPass && cloudVolume_) {
        if (cloudProjectedBounds_.isVisible && !cloudProjectedBounds_.isPassSkipped) {
            dxCommon->TransitionDepthBuffer(
                D3D12_RESOURCE_STATE_DEPTH_WRITE,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            volumetricCloudPass->Render(camera_.get(), cloudVolume_.get(), cloudProjectedBounds_);
            dxCommon->TransitionDepthBuffer(
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                D3D12_RESOURCE_STATE_DEPTH_WRITE);

            ID3D12GraphicsCommandList* commandList = dxCommon->GetCommandList();
            D3D12_CPU_DESCRIPTOR_HANDLE sceneRTV = dxCommon->GetRenderTextureRTV();
            D3D12_CPU_DESCRIPTOR_HANDLE depthStencilView = dxCommon->GetDepthStencilView();
            commandList->OMSetRenderTargets(1, &sceneRTV, FALSE, &depthStencilView);
        } else {
            volumetricCloudPass->RecordGpuSkipped(!volumetricCloudPass->IsEnabled() || volumetricCloudPass->GetForceMode() == ReepEngine::VolumetricCloudPass::ForceMode::kForceSkip);
        }
    } else if (volumetricCloudPass) {
        volumetricCloudPass->RecordGpuSkipped(true);
    }

    const auto afterToken = profiler.Begin(commandList, ReepEngine::GpuTimestampProfiler::Stage::kAfterCloud, {});
    if (krakenChasePreview_ && camera_ && cloudVolume_ && volumetricCloudPass && volumetricCloudPass->IsEnabled()
        && volumetricCloudPass->GetForceMode() != ReepEngine::VolumetricCloudPass::ForceMode::kForceSkip
        && isVolumetricCloudVisible_ && !shadowDebugSettings.disableClouds && !shadowDebugSettings.disableEffects) {
        krakenChasePreview_->DrawCloudWake(*camera_);
    }
    if (clearActive) stageClear_->DrawDepartureEffects();
    if (carrierMidboss_ && (combatVisible || carrierCaptureActive) && !shadowDebugSettings.disableEffects) {
        carrierMidboss_->DrawEffects();
    }
    if (combatVisible && krakenTentacleMidboss_) krakenTentacleMidboss_->DrawAfterCloud();
    if ((combatVisible || trialVisible) && playerBulletManager_) {
        playerBulletManager_->DrawAfterCloud(!shadowDebugSettings.disableEffects);
    }
    if (combatVisible && enemyBulletManager_) enemyBulletManager_->DrawAfterCloud();
    if (trialVisible && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle) {
        krakenChasePreview_->DrawTrialRoarWind();
    }
    if (!clearActive && gameplaySpeedLineController_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle) {
        gameplaySpeedLineController_->Draw();
    }
    if ((combatVisible || chasePreviewActive) && player_ && !shadowDebugSettings.disableEffects) {
        auto rtv = dxCommon->GetRenderTextureRTV();
        auto dsv = dxCommon->GetDepthStencilView();
        dxCommon->GetCommandList()->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        player_->DrawAfterimages();
    }
    if (aircraftVisible && playerJetExhaustController_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle) {
        playerJetExhaustController_->DrawAfterCloud();
    }
    if (!clearActive && !carrierCaptureActive && playerSonicBoostRingController_ && !shadowDebugSettings.disableEffects) {
        playerSonicBoostRingController_->DrawAfterCloud();
    }
    if (!clearActive && !carrierCaptureActive && playerBarrelRollRingController_ && !shadowDebugSettings.disableEffects) {
        playerBarrelRollRingController_->DrawAfterCloud();
    }
    if (!clearActive && !carrierCaptureActive && playerBulletCancelEffectController_ && !shadowDebugSettings.disableEffects) {
        playerBulletCancelEffectController_->DrawAfterCloud();
    }
    if (effectsVisible && enemyDefeatEffectController_ && !shadowDebugSettings.disableEffects) {
        enemyDefeatEffectController_->DrawAfterCloud();
    }
    if (effectsVisible && combatEffectController_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle) {
        combatEffectController_->DrawAfterCloud();
    }
    if (enemyLaserTelegraphController_ && combatVisible && !shadowDebugSettings.disableEffects) {
        enemyLaserTelegraphController_->DrawAfterCloud();
    }

    if (shouldDrawDebugVisuals && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disableGpuParticle && gpuParticleSystem_) {
        gpuParticleSystem_->Draw();
    }

    if (!stageStartActive && !clearActive && isParticleVisible_ && !shadowDebugSettings.disableEffects) {
        particleManager->Draw();
    }

    if (effectsVisible && impactDistortionController_ && !shadowDebugSettings.disableEffects && !shadowDebugSettings.disablePostEffects) {
        impactDistortionController_->Draw();
    }
    if (!stageStartActive && (combatVisible || trialVisible) && aimCorridorVisualController_) {
        aimCorridorVisualController_->Draw(playerBulletManager_ && playerBulletManager_->UsesMouseAim());
    }
    if (!stageStartActive && combatVisible && aimCorridorTargetingController_) {
        aimCorridorTargetingController_->Draw();
    }

    spriteCommon->CommonDrawSetting();
    if (!stageStartActive && !clearActive && playerDamageFeedbackController_) {
        playerDamageFeedbackController_->Draw();
    }
    // HUD is composited in DrawOverlay after world post effects, before cloud transitions.
    if (shouldDrawDebugVisuals && isDebugSpriteVisible_) {
        debugSprite_->Draw();
    }
    if (!clearActive && postEffectController_) {
        postEffectController_->Draw();
    }
    if (!clearActive && !chasePreviewActive && warningUIController_) {
        warningUIController_->Draw();
    }
    profiler.End(commandList, afterToken);
}
