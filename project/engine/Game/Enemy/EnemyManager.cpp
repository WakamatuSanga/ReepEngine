#include "Engine/Core/DebugUiWorkspace.h"
#include "EnemyManager.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Game/Player/Player.h"
#include "Enemy.h"
#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    constexpr float kMinVectorLength = 0.00001f;

    template<class EnemyPointer>
    std::vector<EnemyPointer> CollectActiveEnemies(const std::vector<std::unique_ptr<Enemy>>& enemies) {
        std::vector<EnemyPointer> activeEnemies;
        activeEnemies.reserve(enemies.size());
        for (const auto& enemy : enemies) {
            if (enemy && enemy->IsActive() && !enemy->IsDead()) {
                activeEnemies.push_back(enemy.get());
            }
        }
        return activeEnemies;
    }

    ReepEngine::Vector3 ScaleVector3(const ReepEngine::Vector3& value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    ReepEngine::Vector3 SubtractVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    }

    ReepEngine::Vector3 AddVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    float Length(const ReepEngine::Vector3& value) {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
        const float length = Length(value);
        if (length <= kMinVectorLength || !std::isfinite(length)) {
            return fallback;
        }
        return { value.x / length, value.y / length, value.z / length };
    }

    ReepEngine::Vector3 GetCameraForward(const ReepEngine::Camera& camera) {
        const ReepEngine::Matrix4x4& matrix = camera.GetWorldMatrix();
        return Normalize({ matrix.m[2][0], matrix.m[2][1], matrix.m[2][2] }, { 0.0f, 0.0f, 1.0f });
    }

    ReepEngine::Vector3 GetCameraRight(const ReepEngine::Camera& camera) {
        const ReepEngine::Matrix4x4& matrix = camera.GetWorldMatrix();
        return Normalize({ matrix.m[0][0], matrix.m[0][1], matrix.m[0][2] }, { 1.0f, 0.0f, 0.0f });
    }

    ReepEngine::Vector3 GetCameraUp(const ReepEngine::Camera& camera) {
        const ReepEngine::Matrix4x4& matrix = camera.GetWorldMatrix();
        return Normalize({ matrix.m[1][0], matrix.m[1][1], matrix.m[1][2] }, { 0.0f, 1.0f, 0.0f });
    }

    Enemy::AlignSmoothType ToEnemyAlignSmoothType(int index) {
        switch (index) {
        case 0:
            return Enemy::AlignSmoothType::kLinear;
        case 2:
            return Enemy::AlignSmoothType::kEaseOut;
        case 1:
        default:
            return Enemy::AlignSmoothType::kSmoothStep;
        }
    }
}

EnemyManager::EnemyManager() = default;

EnemyManager::~EnemyManager() = default;

void EnemyManager::Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera) {
    object3dCommon_ = object3dCommon;
    camera_ = camera;
}

bool EnemyManager::PrepareForPresentation() {
    return object3dCommon_ && camera_ && Enemy::PrepareSharedVisualResources();
}

void EnemyManager::Finalize() {
    DeleteAllEnemies();
    object3dCommon_ = nullptr;
    camera_ = nullptr;
    player_ = nullptr;
}

void EnemyManager::Update(float deltaTime) {
    for (std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy) {
            enemy->Update(deltaTime);
        }
    }

    if (autoRemoveDeadEnemies_) {
        RemoveDeadEnemies();
    }
}

void EnemyManager::Draw() {
    for (std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy) {
            enemy->Draw();
        }
    }
}

void EnemyManager::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(380.0f, 420.0f), ImGuiCond_FirstUseEver);
    if (!ReepEngine::debugUiWorkspace::BeginPanel("敵確認 (Enemy Debug)")) {
        ReepEngine::debugUiWorkspace::EndPanel();
        return;
    }

    ImGui::Text("Enemy Count: %zu", GetEnemyCount());
    ImGui::Text("Active Count: %zu", GetActiveCount());
    if (ImGui::Checkbox("敵HPを1にする（デバッグ）", &sDebugHpOneEnabled)) {
        for (const auto& enemy : enemies_) {
            if (enemy) {
                enemy->SetDebugHpOne(sDebugHpOneEnabled);
            }
        }
    }
    ImGui::Checkbox("Auto Remove Dead Enemies", &autoRemoveDeadEnemies_);
    ImGui::Checkbox("Spawn Faces Camera Opposite", &debugSpawnFaceCameraOpposite_);
    const ReepEngine::Vector3 defaultForward = GetDefaultSpawnForward();
    ImGui::Text("Default Spawn Forward: %.3f, %.3f, %.3f", defaultForward.x, defaultForward.y, defaultForward.z);
    ImGui::DragFloat3("Spawn Position", &debugSpawnPosition_.x, 0.05f, -100.0f, 100.0f, "%.2f");
    ImGui::DragFloat3("Spawn Rotation", &debugSpawnRotation_.x, 0.01f, -6.28318f, 6.28318f, "%.3f");
    ImGui::DragFloat3("Spawn Scale", &debugSpawnScale_.x, 0.01f, 0.001f, 20.0f, "%.3f");
    if (ImGui::DragFloat("Default Enemy Hit Radius", &defaultHitRadius_, 0.01f, 0.001f, 20.0f, "%.3f")) {
        defaultHitRadius_ = (std::max)(0.001f, defaultHitRadius_);
    }
    ImGui::Checkbox("横長Enemy Hit判定 (Use Ellipsoid Enemy Hit Shape)", &useEllipsoidHitShape_);
    if (ImGui::DragFloat3("Default Enemy Hit Scale", &defaultHitScale_.x, 0.01f, 0.1f, 10.0f, "%.2f")) {
        defaultHitScale_.x = (std::max)(defaultHitScale_.x, 0.1f);
        defaultHitScale_.y = (std::max)(defaultHitScale_.y, 0.1f);
        defaultHitScale_.z = (std::max)(defaultHitScale_.z, 0.1f);
    }
    if (ImGui::Button("Apply Hit Shape To All Enemies")) {
        ApplyDefaultHitShapeToAllEnemies();
    }
    ImGui::SeparatorText("敵出現演出 (Enemy Spawn Presentation)");
    ImGui::Checkbox("Camera基準の画面外Entry (Use Camera Relative Spawn Entry)", &useCameraRelativeSpawnEntry_);
    ImGui::DragFloat("Spawn Entry Height", &spawnEntryHeight_, 0.1f, 0.0f, 100.0f, "%.2f");
    ImGui::DragFloat("Spawn Entry Depth", &spawnEntryDepth_, 0.1f, -100.0f, 100.0f, "%.2f");
    ImGui::DragFloat("Spawn Entry Side Offset", &spawnEntrySideOffset_, 0.1f, -100.0f, 100.0f, "%.2f");
    ImGui::DragFloat("Spawn Duration", &spawnDuration_, 0.05f, 0.01f, 10.0f, "%.2f");
    ImGui::DragFloat("Spawn Spin Speed deg/sec", &spawnSpinSpeedDegrees_, 5.0f, -3600.0f, 3600.0f, "%.1f");
    ImGui::DragFloat("Spawn Attack Delay", &spawnAttackDelay_, 0.05f, 0.0f, 10.0f, "%.2f");
    ImGui::Checkbox("降下中にPlayerへ向く (Face Player During Spawn)", &spawnFacePlayerDuringSpawn_);
    ImGui::DragFloat("Face Player Start T", &spawnFacePlayerStartT_, 0.01f, 0.0f, 1.0f, "%.2f");
    ImGui::DragFloat("Face Player End T", &spawnFacePlayerEndT_, 0.01f, 0.0f, 1.0f, "%.2f");
    ImGui::DragFloat("Spin Fade Start T", &spawnSpinFadeStartT_, 0.01f, 0.0f, 1.0f, "%.2f");
    ImGui::DragFloat("Spin Fade End T", &spawnSpinFadeEndT_, 0.01f, 0.0f, 1.0f, "%.2f");
    ImGui::Checkbox("到着後に微調整 (Align After Spawn)", &spawnAlignAfterSpawn_);
    ImGui::DragFloat("向き直り時間 (Align Duration)", &spawnAlignDuration_, 0.02f, 0.01f, 3.0f, "%.2f");
    const char* alignSmoothTypes[] = { "Linear", "SmoothStep", "EaseOut" };
    ImGui::Combo("向き直り補間 (Align Smooth Type)", &spawnAlignSmoothType_, alignSmoothTypes, IM_ARRAYSIZE(alignSmoothTypes));
    ImGui::Checkbox("Spawn中は真下を向く (Spawn Facing Down)", &spawnFaceDownDuringSpawn_);
    ImGui::Checkbox("前方向軸でスピン (Spawn Spin Around Forward)", &spawnSpinAroundForward_);
    ImGui::Checkbox("Spawn完了時にPlayerを見る (Face Player On Complete)", &spawnFacePlayerOnComplete_);
    ImGui::Checkbox("Active時にPitchを戻す (Reset Pitch On Active)", &spawnResetPitchOnActive_);
    ImGui::Checkbox("Active時にRollを戻す (Reset Roll On Active)", &spawnResetRollOnActive_);
    ImGui::Checkbox("Spawn中も当たり判定ON (Enable Collision During Spawn)", &spawnCollisionDuringSpawn_);
    const ReepEngine::Vector3 spawnLookTarget = GetSpawnLookTarget();
    const ReepEngine::Vector3 previewStartPosition = BuildSpawnStartPosition(debugSpawnPosition_);
    ImGui::Text("Spawn Look Target: %.2f, %.2f, %.2f", spawnLookTarget.x, spawnLookTarget.y, spawnLookTarget.z);
    ImGui::Text("Preview Spawn Start: %.2f, %.2f, %.2f",
        previewStartPosition.x,
        previewStartPosition.y,
        previewStartPosition.z);
    if (ImGui::Checkbox("Use Lightweight Enemy Visual", &useLightweightEnemyVisual_)) {
        SetUseLightweightEnemyVisual(useLightweightEnemyVisual_);
    }

    if (ImGui::Button("Preview Spawn Animation")) {
        Enemy* enemy = debugSpawnFaceCameraOpposite_
            ? SpawnEnemy("Debug", debugSpawnPosition_, GetDefaultSpawnForward())
            : SpawnEnemy("Debug", debugSpawnPosition_);
        if (enemy) {
            if (!debugSpawnFaceCameraOpposite_) {
                enemy->SetRotation(debugSpawnRotation_);
            }
            enemy->SetScale(debugSpawnScale_);
            selectedEnemyIndex_ = static_cast<int>(enemies_.size()) - 1;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete All Enemies")) {
        DeleteAllEnemies();
    }
    if (ImGui::Button("Remove Dead Enemies")) {
        RemoveDeadEnemies();
    }

    ImGui::SeparatorText("敵一覧 (Enemy List)");
    if (enemies_.empty()) {
        ImGui::TextDisabled("No enemies.");
    } else {
        if (selectedEnemyIndex_ < 0 || selectedEnemyIndex_ >= static_cast<int>(enemies_.size())) {
            selectedEnemyIndex_ = 0;
        }
        for (int index = 0; index < static_cast<int>(enemies_.size()); ++index) {
            Enemy* enemy = enemies_[index].get();
            const std::string label =
                enemy
                    ? enemy->GetEnemyId() + " (" + enemy->GetEnemyType() + ")"
                    : "Enemy " + std::to_string(index);
            if (ImGui::Selectable(label.c_str(), selectedEnemyIndex_ == index)) {
                selectedEnemyIndex_ = index;
            }
        }
    }

    if (selectedEnemyIndex_ >= 0 && selectedEnemyIndex_ < static_cast<int>(enemies_.size())) {
        ImGui::SeparatorText("選択中Enemy情報 (Selected Enemy Info)");
        if (Enemy* selectedEnemy = enemies_[selectedEnemyIndex_].get()) {
            selectedEnemy->DrawImGui();
        }
    }

    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

Enemy* EnemyManager::SpawnEnemy(const std::string& enemyType, const ReepEngine::Vector3& position) {
    return SpawnEnemy(enemyType, position, GetDefaultSpawnForward());
}

Enemy* EnemyManager::SpawnEnemy(const std::string& enemyType, const ReepEngine::Vector3& position, const ReepEngine::Vector3& forward,
    int hitPoints, bool faceTravelDirection, bool animateSpawn) {
    if (!object3dCommon_ || !camera_) {
        return nullptr;
    }

    auto enemy = std::make_unique<Enemy>();
    enemy->Initialize(object3dCommon_, camera_, MakeEnemyId());
    if (hitPoints > 0) enemy->SetSpawnHitPoints(hitPoints);
    enemy->SetEnemyType(enemyType);
    enemy->SetUseLightweightVisual(useLightweightEnemyVisual_);
    enemy->SetHitRadius(defaultHitRadius_);
    enemy->SetHitScale(defaultHitScale_);
    enemy->SetUseEllipsoidHitShape(useEllipsoidHitShape_);
    const ReepEngine::Vector3 spawnLookTarget = GetSpawnLookTarget();
    enemy->SetSpawnPresentationOptions(
        spawnFaceDownDuringSpawn_,
        spawnFacePlayerOnComplete_ && !faceTravelDirection,
        spawnResetRollOnActive_,
        spawnResetPitchOnActive_,
        spawnCollisionDuringSpawn_,
        spawnSpinAroundForward_ ? Enemy::SpawnSpinAxisMode::kAroundForward : Enemy::SpawnSpinAxisMode::kAroundWorldY,
        spawnFacePlayerDuringSpawn_ && !faceTravelDirection,
        spawnFacePlayerStartT_,
        spawnFacePlayerEndT_,
        spawnSpinFadeStartT_,
        spawnSpinFadeEndT_,
        spawnAlignAfterSpawn_,
        spawnAlignDuration_,
        ToEnemyAlignSmoothType(spawnAlignSmoothType_),
        spawnLookTarget);
    if (spawnFacePlayerOnComplete_ && !faceTravelDirection) {
        enemy->SetForward(SubtractVector3(spawnLookTarget, position));
    } else {
        enemy->SetForward(forward);
    }
    if (animateSpawn) {
        enemy->StartSpawnAnimationFrom(
            BuildSpawnStartPosition(position),
            position,
            spawnDuration_,
            spawnSpinSpeedDegrees_,
            spawnAttackDelay_);
    } else {
        enemy->SetPosition(position);
    }
    Enemy* enemyPtr = enemy.get();
#ifdef USE_IMGUI
    enemy->SetDebugHpOne(sDebugHpOneEnabled);
#endif
    enemies_.push_back(std::move(enemy));
    return enemyPtr;
}

Enemy* EnemyManager::SpawnEnemyAt(const ReepEngine::Vector3& position) {
    return SpawnEnemyAt(position, "Default");
}

Enemy* EnemyManager::SpawnEnemyAt(const ReepEngine::Vector3& position, const std::string& enemyType) {
    return SpawnEnemy(enemyType, position);
}

Enemy* EnemyManager::SpawnEnemyAt(const ReepEngine::Vector3& position, const std::string& enemyType, const ReepEngine::Vector3& forward) {
    return SpawnEnemy(enemyType, position, forward);
}

void EnemyManager::DeleteAllEnemies() {
    for (std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy) {
            enemy->Finalize();
        }
    }
    enemies_.clear();
    selectedEnemyIndex_ = -1;
}

size_t EnemyManager::GetEnemyCount() const {
    return enemies_.size();
}

size_t EnemyManager::GetActiveCount() const {
    size_t activeCount = 0;
    for (const std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy && enemy->CanAttack()) {
            ++activeCount;
        }
    }
    return activeCount;
}

std::vector<ReepEngine::Vector3> EnemyManager::GetActiveEnemyPositions() const {
    std::vector<ReepEngine::Vector3> positions;
    positions.reserve(enemies_.size());
    for (const std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy && enemy->CanAttack()) {
            positions.push_back(enemy->GetPosition());
        }
    }
    return positions;
}

std::vector<const Enemy*> EnemyManager::GetActiveEnemies() const {
    return CollectActiveEnemies<const Enemy*>(enemies_);
}

std::vector<Enemy*> EnemyManager::GetActiveEnemiesForCombat() {
    return CollectActiveEnemies<Enemy*>(enemies_);
}

bool EnemyManager::OwnsEnemy(const Enemy* enemy) const {
    return std::any_of(enemies_.begin(), enemies_.end(), [enemy](const auto& entry) { return entry.get() == enemy; });
}

void EnemyManager::CollectTargetableEnemies(std::vector<EnemyTargetView>& outTargets) const {
    outTargets.clear();
    outTargets.reserve(enemies_.size());
    for (const std::unique_ptr<Enemy>& enemy : enemies_) {
        if (!enemy || !enemy->CanAttack()) {
            continue;
        }
        const std::string& enemyType = enemy->GetEnemyType();
        if (enemyType == "Debug" || enemyType == "debug") {
            continue;
        }
        const ReepEngine::Vector3& position = enemy->GetPosition();
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
            continue;
        }
        float radiusScale = 1.0f;
        if (enemy->IsUsingEllipsoidHitShape()) {
            const ReepEngine::Vector3& hitScale = enemy->GetHitScale();
            radiusScale = (std::max)({ std::abs(hitScale.x), std::abs(hitScale.y), std::abs(hitScale.z) });
        }
        const float worldRadius = enemy->GetHitRadius() * radiusScale;
        outTargets.push_back({ enemy->GetEnemyId(), enemyType, position,
            std::isfinite(worldRadius) && worldRadius > 0.0f ? worldRadius : 0.0f });
    }
}

bool EnemyManager::TryGetEnemyTargetSnapshot(
    const std::string_view& enemyId,
    EnemyTargetSnapshot& outSnapshot) const {
    outSnapshot = {};
    if (enemyId.empty()) {
        return false;
    }

    for (const std::unique_ptr<Enemy>& enemy : enemies_) {
        if (!enemy || enemy->GetEnemyId() != enemyId) {
            continue;
        }
        outSnapshot.worldPosition = enemy->GetPosition();
        outSnapshot.active = enemy->IsActive();
        outSnapshot.alive = !enemy->IsDead();
        outSnapshot.valid = outSnapshot.active
            && outSnapshot.alive
            && std::isfinite(outSnapshot.worldPosition.x)
            && std::isfinite(outSnapshot.worldPosition.y)
            && std::isfinite(outSnapshot.worldPosition.z);
        return true;
    }
    return false;
}

void EnemyManager::SetDefaultHitRadius(float hitRadius) {
    defaultHitRadius_ = (std::max)(0.001f, hitRadius);
}

void EnemyManager::SetDefaultHitScale(const ReepEngine::Vector3& hitScale) {
    defaultHitScale_ = {
        (std::max)(hitScale.x, 0.1f),
        (std::max)(hitScale.y, 0.1f),
        (std::max)(hitScale.z, 0.1f)
    };
}

void EnemyManager::SetUseEllipsoidHitShape(bool enabled) {
    useEllipsoidHitShape_ = enabled;
}

void EnemyManager::ApplyDefaultHitRadiusToAllEnemies() {
    for (std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy) {
            enemy->SetHitRadius(defaultHitRadius_);
    enemy->SetHitScale(defaultHitScale_);
    enemy->SetUseEllipsoidHitShape(useEllipsoidHitShape_);
        }
    }
}

void EnemyManager::ApplyDefaultHitShapeToAllEnemies() {
    for (std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy) {
            enemy->SetHitRadius(defaultHitRadius_);
            enemy->SetHitScale(defaultHitScale_);
            enemy->SetUseEllipsoidHitShape(useEllipsoidHitShape_);
        }
    }
}

void EnemyManager::SetUseLightweightEnemyVisual(bool useLightweightVisual) {
    useLightweightEnemyVisual_ = useLightweightVisual;
    for (std::unique_ptr<Enemy>& enemy : enemies_) {
        if (enemy) {
            enemy->SetUseLightweightVisual(useLightweightEnemyVisual_);
        }
    }
}

void EnemyManager::SetPlayer(Player* player) {
    player_ = player;
}

std::string EnemyManager::MakeEnemyId() {
    return "Enemy_" + std::to_string(nextEnemySerial_++);
}

ReepEngine::Vector3 EnemyManager::GetDefaultSpawnForward() const {
    if (!camera_) {
        return { 0.0f, 0.0f, -1.0f };
    }
    return ScaleVector3(GetCameraForward(*camera_), -1.0f);
}

ReepEngine::Vector3 EnemyManager::GetSpawnLookTarget() const {
    if (player_) {
        return player_->GetWorldPosition();
    }
    if (camera_) {
        return camera_->GetTranslate();
    }
    return { 0.0f, 0.0f, 0.0f };
}

ReepEngine::Vector3 EnemyManager::BuildSpawnStartPosition(const ReepEngine::Vector3& targetPosition) const {
    if (useCameraRelativeSpawnEntry_ && camera_) {
        const ReepEngine::Vector3 cameraUp = GetCameraUp(*camera_);
        const ReepEngine::Vector3 cameraForward = GetCameraForward(*camera_);
        const ReepEngine::Vector3 cameraRight = GetCameraRight(*camera_);
        return AddVector3(
            AddVector3(
                AddVector3(targetPosition, ScaleVector3(cameraUp, spawnEntryHeight_)),
                ScaleVector3(cameraForward, -spawnEntryDepth_)),
            ScaleVector3(cameraRight, spawnEntrySideOffset_));
    }

    return AddVector3(targetPosition, { 0.0f, spawnEntryHeight_, -spawnEntryDepth_ });
}

void EnemyManager::RemoveDeadEnemies() {
    enemies_.erase(
        std::remove_if(
            enemies_.begin(),
            enemies_.end(),
            [](const std::unique_ptr<Enemy>& enemy) {
                return !enemy || enemy->IsDead();
            }),
        enemies_.end());

    if (selectedEnemyIndex_ >= static_cast<int>(enemies_.size())) {
        selectedEnemyIndex_ = enemies_.empty() ? -1 : static_cast<int>(enemies_.size()) - 1;
    }
}

