#include "GameScene.h"
#include "Engine/Game/Boss/CarrierMidbossController.h"

#include "MyGame.h"
#include "Engine/Game/Boss/Kraken/KrakenBodyBattle.h"
#include "Engine/Game/Boss/Kraken/KrakenChasePreview.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleMidbossController.h"
#include "Engine/Game/Boss/Kraken/KrakenTentacleWaveEncounterController.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Collision/PlayerEnemyBulletCollision.h"
#include "Engine/Game/Effect/CombatSlowMotionController.h"
#include "Engine/Game/Effect/GameplaySpeedLineController.h"
#include "Engine/Game/Effect/PostEffectController.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/Enemy/EnemyManager.h"
#include "Engine/Game/GameState/StageCombatState.h"
#include "Engine/Game/Player/BoostController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Game/Player/PlayerJetExhaustController.h"
#include "Engine/Game/Targeting/PlayerLockOnTargetProvider.h"
#include "Engine/Game/UI/PlayerHudController.h"
#include "Engine/Graphics/Camera/Camera.h"

#include <algorithm>
#include <optional>
#include "Engine/Graphics/Cloud/VolumetricCloudPass.h"
#include "Engine/Graphics/Model/ModelManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

void GameScene::InitializeKrakenTentacleWaveEncounter() {
    FinalizeKrakenTentacleWaveEncounter();
    krakenTentacleWaveEncounter_ =
        std::make_unique<KrakenTentacleWaveEncounterController>();
    krakenTentacleWaveEncounter_->Initialize(
        enemyWaveManager_.get(),
        krakenTentacleMidboss_.get(),
        railShooterCameraRig_.get(),
        camera_.get());
}

void GameScene::PreUpdateKrakenTentacleWaveEncounter(
    float scaledDeltaTime) {
    if (krakenTentacleWaveEncounter_) {
        krakenTentacleWaveEncounter_->PreRailUpdate(scaledDeltaTime);
    }
}

void GameScene::PostKrakenUpdateKrakenTentacleWaveEncounter() {
    if (krakenTentacleWaveEncounter_) {
        krakenTentacleWaveEncounter_->PostKrakenUpdate();
    }
}

void GameScene::PostWaveUpdateKrakenTentacleWaveEncounter(
    float scaledDeltaTime) {
    if (krakenTentacleWaveEncounter_) {
        krakenTentacleWaveEncounter_->PostWaveUpdate(scaledDeltaTime);
    }
}

void GameScene::DrawKrakenTentacleWaveEncounterImGui() {
#ifdef USE_IMGUI
    ImGui::Checkbox("中ボス撃破後に本体追撃を試す", &krakenChaseAfterMidboss_);
    if (ImGui::Button(IsKrakenChasePreviewActive() ? "本体追撃をもう一度 (F7)" : "本体追撃を試走 (F7)")) {
        krakenChaseStartRequested_ = true;
    }
    if (!krakenChasePreview_) krakenChasePreview_ = std::make_unique<KrakenChasePreview>();
    krakenChasePreview_->DrawImGui();
    ImGui::Separator();
#endif
    if (krakenTentacleWaveEncounter_) {
        krakenTentacleWaveEncounter_->DrawImGui();
    }
}

bool GameScene::TryBeginKrakenChaseAfterMidboss() {
    return krakenChaseAfterMidboss_ && stageCombatState_ && stageCombatState_->IsGameplayActive()
        && krakenTentacleWaveEncounter_
        && krakenTentacleWaveEncounter_->GetState() == KrakenTentacleWaveEncounterState::kActive
        && krakenTentacleMidboss_ && krakenTentacleMidboss_->IsDefeatStarted()
        && StartKrakenChasePreview();
}

bool GameScene::StartKrakenChasePreview(const ReepEngine::Vector3* carrierEmergence, bool damageTrial) {
    if (!camera_ || !player_ || !railShooterCameraRig_) return false;
    auto* modelCommon = ReepEngine::ModelManager::GetInstance()->GetModelCommon();
    auto* objectCommon = MyGame::GetInstance()->GetObject3dCommon();
    if (!modelCommon || !objectCommon) return false;
    if (!krakenChasePreview_) krakenChasePreview_ = std::make_unique<KrakenChasePreview>();
    const auto* clouds = MyGame::GetInstance()->GetVolumetricCloudPass();
    const float sideBankTravel = clouds ? clouds->GetSideBankTravel() : 0.0f;
    if (!krakenChasePreview_->Start(*modelCommon, *objectCommon, *camera_, *railShooterCameraRig_,
        player_->GetWorldPosition(), sideBankTravel, carrierEmergence, damageTrial)) return false;

    krakenChaseAfterMidboss_ = false;
    krakenChaseFromCarrier_ = carrierEmergence != nullptr;
    if (!krakenChaseFromCarrier_) {
        if (carrierMidboss_) carrierMidboss_->Reset();
        ResetKrakenTentacleWaveEncounter();
    }
    if (boostController_) boostController_->Cancel();
    if (stageCombatState_) stageCombatState_->SetGameplayActive(false);
    if (playerBulletManager_) playerBulletManager_->DeleteAllBullets();
    if (enemyBulletManager_) enemyBulletManager_->DeleteAllBullets();
    if (enemyManager_) enemyManager_->DeleteAllEnemies();
    return true;
}

bool GameScene::IsKrakenChasePreviewActive() const {
    return krakenChasePreview_ && krakenChasePreview_->IsActive();
}

void GameScene::UpdateKrakenChasePreview(float deltaTime) {
    krakenChasePreview_->Update(deltaTime);
    if (krakenChaseFromCarrier_ && krakenChasePreview_->IsFinished()) {
        krakenChasePreview_->Stop();
        krakenChaseFromCarrier_ = false;
        BeginKrakenBodyBattle();
    }
}

void GameScene::BeginKrakenBodyBattle() {
    if (IsKrakenBodyBattleActive() || !krakenChasePreview_) return;
    krakenBodyBattle_ = std::make_unique<KrakenBodyBattle>();
    krakenBodyBattle_->Start();
    if (playerLockOnTargetProvider_) playerLockOnTargetProvider_->SetKrakenBodyBattle(krakenBodyBattle_.get());
}

bool GameScene::IsKrakenBodyBattleActive() const {
    return krakenBodyBattle_ && krakenBodyBattle_->IsActive();
}

void GameScene::UpdateKrakenBodyBattle(float deltaTime) {
    if (!IsKrakenBodyBattleActive()) return;
    krakenBodyBattle_->Update(deltaTime, *krakenChasePreview_, *railShooterCameraRig_, *player_,
        *playerBulletManager_, *enemyBulletManager_, *combatEffectController_, *stageCombatState_);
}

void GameScene::UpdateCarrierCapturePresentation(float deltaTime) {
    constexpr float kMaxCapturePresentationStepSeconds = 1.0f / 15.0f;
    const float dt = std::clamp(deltaTime, 0.0f, kMaxCapturePresentationStepSeconds);
    // 本戦の弾やロック状態を残さず、演出中のプレイヤー操作を止める。
    if (!carrierCaptureEntered_) {
        carrierCaptureEntered_ = true;
        carrierEmergenceRequested_ = false;
        if (stageCombatState_) stageCombatState_->SetGameplayActive(false);
        if (boostController_) boostController_->Cancel();
        if (combatSlowMotionController_) combatSlowMotionController_->Reset();
        if (gameplaySpeedLineController_) gameplaySpeedLineController_->Reset();
        if (playerJetExhaustController_) playerJetExhaustController_->ResetDisplayState();
        if (playerBulletManager_) playerBulletManager_->DeleteAllBullets();
        if (enemyBulletManager_) enemyBulletManager_->DeleteAllBullets();
        if (playerEnemyBulletCollision_) playerEnemyBulletCollision_->ResetPlayerSweep();
        if (player_) player_->SetGameViewInputActive(false);
    }

    const bool letterboxWasActive = carrierMidboss_->IsCaptureLetterboxActive();
    carrierMidboss_->AdvanceCapture(dt);
    const bool revealHud = letterboxWasActive && !carrierMidboss_->IsCaptureLetterboxActive();
    float chaseDelta = dt;
    if (!carrierEmergenceRequested_ && carrierMidboss_->IsCaptureEmergenceDue()) {
        carrierEmergenceRequested_ = true;
        const auto emergence = carrierMidboss_->GetCaptureEmergenceOrigin();
        // 浮上する本体の足元を、母艦が沈んだ雲の位置へ合わせる。
        if (StartKrakenChasePreview(&emergence)) {
            carrierMidboss_->ReleaseRailForKrakenChase();
            chaseDelta = 0.0f;
        }
    }

    std::optional<ReepEngine::Camera> followCamera;
    if (krakenChaseFromCarrier_ && railShooterCameraRig_) {
        railShooterCameraRig_->SetRuntimeContext(player_.get(), boostController_.get(), true, false, true);
        railShooterCameraRig_->Update(chaseDelta);
        railShooterCameraRig_->UpdatePlayerFollow(chaseDelta, chaseDelta);
        camera_->Update();
        followCamera = *camera_;
    }
    carrierMidboss_->UpdateCaptureVisuals(followCamera ? &*followCamera : nullptr);
    if (krakenChaseFromCarrier_) UpdateKrakenChasePreview(chaseDelta);
    if (player_) player_->RefreshCameraPresentation(0.0f);
    if (playerHudController_) {
        // 黒帯が引き終わる瞬間に一度だけ、ステージ開始時のHUD演出を再生する。
        if (revealHud) playerHudController_->ReplayEntrance();
        playerHudController_->Update(revealHud ? 0.0f : dt);
    }
    if (postEffectController_) postEffectController_->Update(dt, dt);
    UpdateSceneScenery(dt);
    if (!carrierMidboss_->IsCaptureActive()) {
        carrierCaptureEntered_ = false;
        // 追撃を開始できなかった場合も、母艦戦の後は本体戦へ進める。
        if (!krakenChaseFromCarrier_) BeginKrakenBodyBattle();
    }
}

void GameScene::DrawKrakenChasePreview() const {
    if (krakenChasePreview_) krakenChasePreview_->Draw();
}

void GameScene::ResetKrakenTentacleWaveEncounter() {
    if (krakenTentacleWaveEncounter_) {
        krakenTentacleWaveEncounter_->Reset();
    }
}

void GameScene::FinalizeKrakenTentacleWaveEncounter() {
    if (krakenTentacleWaveEncounter_) {
        krakenTentacleWaveEncounter_->Finalize();
    }
    krakenTentacleWaveEncounter_.reset();
}
