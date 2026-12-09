#include "Engine/Game/GameState/StageCombatState.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"
#include "GameScene.h"
#include "MyGame.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "Engine/Core/RuntimeModeController.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Boss/Kraken/KrakenChasePreview.h"
#include "Engine/Game/GameState/StageStartSequenceController.h"
#include "Engine/Game/GameState/StageClearSequenceController.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Game/RailShooter/ProjectileRailMotionAdapter.h"
#include "Engine/Input/Input.h"

void GameScene::Initialize() {
    presentationPrepared_ = false;
    InitializeSceneResources();
    projectileRailMotionAdapter_ = std::make_unique<ProjectileRailMotionAdapter>();
    projectileRailMotionAdapter_->Initialize(railShooterCameraRig_.get());
    if (playerBulletManager_) {
        playerBulletManager_->SetProjectileRailMotionAdapter(projectileRailMotionAdapter_.get());
    }
    if (enemyBulletManager_) {
        enemyBulletManager_->SetProjectileRailMotionAdapter(projectileRailMotionAdapter_.get());
    }
}

void GameScene::Update() {
    if (stageStart_ && stageStart_->IsActive()) {
        if (MyGame::GetInstance()->GetInput()->TriggerKey(DIK_T)) {
            SceneManager::GetInstance()->ChangeScene(std::make_unique<TitleScene>());
            return;
        }
        UpdateStageStartPresentation();
        return;
    }
    if (stageCombatState_) {
        auto* input = MyGame::GetInstance()->GetInput();
        if (input->TriggerKey(DIK_PAUSE)) stageCombatState_->SetPaused(!stageCombatState_->IsPaused());
        ReepEngine::GpuParticleSystem::SetSimulationPaused(stageCombatState_->IsPaused());
        if (stageCombatState_->IsPaused()) {
#ifdef USE_IMGUI
            if (IsKrakenChasePreviewActive()) {
                if (input->TriggerKey(DIK_F8)) krakenChasePreview_->ToggleTentacleLength();
                if (gameViewport_) krakenChasePreview_->DrawTrialFocusLines(*camera_, *gameViewport_);
            }
#endif
            if (input->TriggerKey(DIK_T)) SceneManager::GetInstance()->ChangeScene(std::make_unique<TitleScene>());
            return;
        }
    }
    if (stageClear_ && stageClear_->IsActive()) {
        UpdateStageClearPresentation();
        return;
    }
    if (playerDeathSequenceController_ && playerDeathSequenceController_->IsActiveOrFinished()) {
        UpdateDeathPresentation();
        return;
    }
    if (auto* clouds = MyGame::GetInstance()->GetVolumetricCloudPass(); clouds && clouds->UpdateResolutionComparison()) return;
    deathPresentationEntered_ = false;
    UpdateSceneRuntime();
}

bool GameScene::IsParticleContestReady() const {
    return presentationPrepared_ && stageStart_ && !stageStart_->IsActive() &&
        runtimeModeController_ && runtimeModeController_->IsGameMode() &&
        (!railShooterCameraRig_ || !railShooterCameraRig_->IsGameplayPresentationActive()) &&
        (!stageCombatState_ || !stageCombatState_->IsPaused()) &&
        (!stageClear_ || !stageClear_->IsActive()) &&
        (!playerDeathSequenceController_ || !playerDeathSequenceController_->IsActiveOrFinished());
}

void GameScene::Draw() {
    DrawSceneRender();
}

void GameScene::Finalize() {
    if (playerDeathSequenceController_) playerDeathSequenceController_->Reset();
    ReepEngine::GpuParticleSystem::SetSimulationPaused(false);
    if (stageCombatState_) stageCombatState_->SetGameplayActive(false);
    if (stageStart_) stageStart_->Cancel();
    stageStart_.reset();
    stageClear_.reset();
    presentationPrepared_ = false;
    if (auto* clouds = MyGame::GetInstance()->GetVolumetricCloudPass()) clouds->EndResolutionComparison();
    if (projectileRailMotionAdapter_) {
        projectileRailMotionAdapter_->Finalize();
    }
    FinalizeSceneResources();
    projectileRailMotionAdapter_.reset();
    stageCombatState_.reset();
}
