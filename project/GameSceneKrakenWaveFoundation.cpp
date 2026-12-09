#include "GameScene.h"

#include "Engine/Game/Boss/Kraken/KrakenTentacleWaveEncounterConfig.h"
#include "Engine/Game/RailShooter/EnemyWaveManager.h"

void GameScene::InitializeKrakenWaveFoundation() {
    if (!enemyWaveManager_) {
        return;
    }
    // 旧触手戦は個別のWave再生から動作を確認できる。
    if (enemyWaveManager_->ConfigureExternalWaveObjective(
        krakenTentacleWaveEncounterConfig::kTargetWaveId,
        EnemyWaveManager::ExternalObjectiveScope::kAllowManualWave)) {
        enemyWaveManager_->SetExternalWaveObjectiveCompleted(false);
    }
}

void GameScene::FinalizeKrakenWaveFoundation() {
    if (enemyWaveManager_) {
        enemyWaveManager_->ClearExternalWaveObjective();
    }
}
