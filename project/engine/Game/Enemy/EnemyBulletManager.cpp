#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Engine/Game/Effect/ProjectileBeamVisual.h"
#include "Engine/Core/DebugUiWorkspace.h"
#include "EnemyBulletManager.h"
#include "EnemyBullet.h"
#include "Engine/Game/Collision/ProjectileHitBox.h"
#include "Engine/Game/GameState/StageCombatState.h"
#include "Engine/Core/FrameTimer.h"
#include "Engine/Game/RailShooter/ProjectileRailMotionAdapter.h"
#include "Engine/Utility/Logger.h"
#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    constexpr float kPi = 3.14159265358979323846f;

    float DistanceSquared(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        const float x = lhs.x - rhs.x;
        const float y = lhs.y - rhs.y;
        const float z = lhs.z - rhs.z;
        return x * x + y * y + z * z;
    }
}

EnemyBulletManager::EnemyBulletManager() = default;

EnemyBulletManager::~EnemyBulletManager() = default;

void EnemyBulletManager::Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera) {
    object3dCommon_ = object3dCommon;
    camera_ = camera;
    normalBeamVisual_=std::make_unique<ProjectileBeamVisual>();
    normalBeamVisual_->Initialize(object3dCommon_,camera_);
    if (!object3dCommon_) {
        ReepEngine::logger::Log("[EnemyBulletManager] Initialize warning: Object3dCommon is null");
    }
    if (!camera_) {
        ReepEngine::logger::Log("[EnemyBulletManager] Initialize warning: Camera is null");
    }
}

bool EnemyBulletManager::PrepareForPresentation() {
    return object3dCommon_ && camera_ && EnemyBullet::PrepareSharedVisualResources();
}

void EnemyBulletManager::Finalize() {
    normalBeamVisual_.reset();
    DeleteAllBullets();
    object3dCommon_ = nullptr;
    camera_ = nullptr;
    projectileRailMotionAdapter_ = nullptr;
}

void EnemyBulletManager::Update(float deltaTime) {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kEnemyUpdateMs);
    for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (bullet) {
            bullet->Update(deltaTime);
            if (projectileRailMotionAdapter_ && bullet->IsDead()) {
                projectileRailMotionAdapter_->RecordDespawn(
                    ProjectileRailMotionAdapter::ProjectileKind::kEnemy, bullet->GetDeathReason());
            }
        }
    }

    if (autoRemoveDeadBullets_) {
        RemoveDeadBullets();
    }
}

bool EnemyBulletManager::UsesNormalBeamVisual() const {
    return normalBeamVisual_ && normalBeamVisual_->IsReady() && renderStyleComparison::IsTargetPresentation()
        && renderStyleComparison::GetSettings().presentation.stage >= 2;
}

void EnemyBulletManager::Draw() {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kEnemyDrawMs);
    const bool beams = UsesNormalBeamVisual();
    if(beams)normalBeamVisual_->Begin();
    for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (bullet) {
            if(beams)normalBeamVisual_->Add(*bullet,false);else bullet->Draw();
        }
    }


    if (showEnemyBulletRadius_) {
        for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
            if (bullet) {
                bullet->DrawRadius();
            }
        }
    }
}

void EnemyBulletManager::DrawAfterCloud() {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kEnemyDrawMs);
    if (UsesNormalBeamVisual()) normalBeamVisual_->Draw(false);
}

void EnemyBulletManager::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(380.0f, 360.0f), ImGuiCond_FirstUseEver);
    if (!ReepEngine::debugUiWorkspace::BeginPanel("敵弾確認 (Enemy Bullet Debug)")) {
        ReepEngine::debugUiWorkspace::EndPanel();
        return;
    }

    ImGui::Text("Bullet Count: %zu", GetBulletCount());
    ImGui::Text("Active Count: %zu", GetActiveCount());
    ImGui::Checkbox("Auto Remove Dead Bullets", &autoRemoveDeadBullets_);
    ImGui::DragFloat3("Default Scale", &defaultScale_.x, 0.01f, 0.001f, 20.0f, "%.3f");
    ImGui::DragFloat3("Default Rotation", &defaultRotation_.x, 0.01f, -6.28318f, 6.28318f, "%.3f");
    ImGui::SeparatorText("敵弾モデル向き補正 (Enemy Bullet Model Rotation Offset)");
    bool rotationOffsetChanged = false;
    if (ImGui::Button("Yaw +90##EnemyBulletDefault")) {
        defaultModelRotationOffset_.y += kPi * 0.5f;
        rotationOffsetChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Yaw -90##EnemyBulletDefault")) {
        defaultModelRotationOffset_.y -= kPi * 0.5f;
        rotationOffsetChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Yaw 180##EnemyBulletDefault")) {
        defaultModelRotationOffset_.y += kPi;
        rotationOffsetChanged = true;
    }
    if (ImGui::Button("Pitch +90##EnemyBulletDefault")) {
        defaultModelRotationOffset_.x += kPi * 0.5f;
        rotationOffsetChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Pitch -90##EnemyBulletDefault")) {
        defaultModelRotationOffset_.x -= kPi * 0.5f;
        rotationOffsetChanged = true;
    }
    if (ImGui::Button("向き補正リセット##EnemyBulletDefault")) {
        defaultModelRotationOffset_ = { 0.0f, 0.0f, 0.0f };
        rotationOffsetChanged = true;
    }
    rotationOffsetChanged |= ImGui::DragFloat3(
        "Enemy Bullet Model Rotation Offset",
        &defaultModelRotationOffset_.x,
        0.01f,
        -6.28318f,
        6.28318f,
        "%.3f");
    if (rotationOffsetChanged) {
        ApplyModelRotationOffsetToAllBullets();
    }
    ImGui::Text("Enemy Bullet Forward Axis: +Z + offset");
    ImGui::Checkbox("Show EnemyBullet Radius", &showEnemyBulletRadius_);
    if (ImGui::Checkbox("Use Lightweight Bullet Visual", &useLightweightBulletVisual_)) {
        SetUseLightweightBulletVisual(useLightweightBulletVisual_);
    }
    ImGui::DragFloat("EnemyBullet Radius", &defaultRadius_, 0.01f, 0.001f, 20.0f, "%.3f");
    if (ImGui::Button("Bullet Radius Small")) {
        defaultRadius_ = 0.10f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Bullet Radius Normal")) {
        defaultRadius_ = 0.15f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Bullet Radius Large")) {
        defaultRadius_ = 0.25f;
    }
    if (ImGui::Button("Delete All Bullets")) {
        DeleteAllBullets();
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove Dead Bullets")) {
        RemoveDeadBullets();
    }

    ImGui::SeparatorText("弾一覧 (Bullet List)");
    if (bullets_.empty()) {
        ImGui::TextDisabled("No bullets.");
    } else {
        if (selectedBulletIndex_ < 0 || selectedBulletIndex_ >= static_cast<int>(bullets_.size())) {
            selectedBulletIndex_ = 0;
        }
        for (int index = 0; index < static_cast<int>(bullets_.size()); ++index) {
            const std::string label = "Bullet " + std::to_string(index);
            if (ImGui::Selectable(label.c_str(), selectedBulletIndex_ == index)) {
                selectedBulletIndex_ = index;
            }
        }
    }

    if (selectedBulletIndex_ >= 0 && selectedBulletIndex_ < static_cast<int>(bullets_.size())) {
        ImGui::SeparatorText("選択中Bullet情報 (Selected Bullet Info)");
        if (EnemyBullet* bullet = bullets_[selectedBulletIndex_].get()) {
            bullet->DrawImGui();
        }
    }

    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

EnemyBullet* EnemyBulletManager::SpawnBullet(const ReepEngine::Vector3& position, const ReepEngine::Vector3& velocity, HitShape shape) {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kEnemySpawnMs);
    if (!object3dCommon_ || !camera_) {
        ReepEngine::logger::Log("[EnemyBulletManager] SpawnBullet skipped: Object3dCommon or Camera is null");
        return nullptr;
    }

    auto bullet = std::make_unique<EnemyBullet>();
    if (!bullet->Initialize(object3dCommon_, camera_)) {
        ReepEngine::logger::Log("[EnemyBulletManager] SpawnBullet failed: EnemyBullet initialize failed");
        return nullptr;
    }
    bullet->SetPosition(position);
    bullet->SetVelocity(velocity);
    bullet->SetScale(defaultScale_);
    bullet->SetRotation(defaultRotation_);
    bullet->SetModelRotationOffset(defaultModelRotationOffset_);
    bullet->SetRadius(defaultRadius_);
    bullet->SetUsesBodyHitBox(shape == HitShape::kBodyBox);
    bullet->SetUseLightweightVisual(useLightweightBulletVisual_);

    bullet->SetCombatLifetimeId(++nextCombatLifetimeId_);
    EnemyBullet* bulletPtr = bullet.get();
    bullets_.push_back(std::move(bullet));
    ReepEngine::FrameTimer::GetInstance().AddBulletMetric(ReepEngine::FrameTimer::BulletMetric::kEnemySpawnCount);
    return bulletPtr;
}

void EnemyBulletManager::RecordProjectileShot(
    const ReepEngine::Vector3& muzzle,
    const ReepEngine::Vector3& target,
    const ReepEngine::Vector3& direction,
    const ReepEngine::Vector3& relativeVelocity) {
    if (projectileRailMotionAdapter_) {
        projectileRailMotionAdapter_->RecordShot(
            ProjectileRailMotionAdapter::ProjectileKind::kEnemy,
            muzzle, target, direction, relativeVelocity);
    }
}

void EnemyBulletManager::DeleteAllBullets() {
    for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (bullet) {
            bullet->Finalize();
        }
    }
    bullets_.clear();
    selectedBulletIndex_ = -1;
}

void EnemyBulletManager::SetUseLightweightBulletVisual(bool useLightweightVisual) {
    useLightweightBulletVisual_ = useLightweightVisual;
    for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (bullet) {
            bullet->SetUseLightweightVisual(useLightweightBulletVisual_);
        }
    }
}

void EnemyBulletManager::ApplyModelRotationOffsetToAllBullets() {
    for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (bullet) {
            bullet->SetModelRotationOffset(defaultModelRotationOffset_);
        }
    }
}

size_t EnemyBulletManager::ClearBulletsInRadius(const ReepEngine::Vector3& center, float radius) {
    return ClearBulletsInRadius(center, radius, nullptr, 0);
}

size_t EnemyBulletManager::ClearBulletsInRadius(
    const ReepEngine::Vector3& center,
    float radius,
    std::vector<ReepEngine::Vector3>* clearedPositions,
    size_t maxRecordedPositions) {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kCancelHitMs);
    const float safeRadius = (std::max)(0.0f, radius);
    size_t clearedCount = 0;
    for (std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (!bullet || !bullet->IsActive() || bullet->IsDead()) {
            continue;
        }

        const float combinedRadius = safeRadius + bullet->GetRadius();
        if (bullet->IsCancelable() && DistanceSquared(center, bullet->GetPosition()) <= combinedRadius * combinedRadius) {
            if (clearedPositions && clearedPositions->size() < maxRecordedPositions) {
                clearedPositions->push_back(bullet->GetPosition());
            }
            if (combatState_) combatState_->RecordBulletCancel(*bullet);
            bullet->Kill("範囲消去");
            ++clearedCount;
        }
    }
    return clearedCount;
}

bool EnemyBulletManager::CheckHitAndKillFirstSphere(const ReepEngine::Vector3& center, float radius, ReepEngine::Vector3* hitPosition) {
    return CheckHitAndKillFirstSweptSphere(center, center, radius, hitPosition, nullptr, nullptr, nullptr, false, 1.0f);
}


ReepEngine::ProjectileHitBox EnemyBulletManager::GetNormalBulletHitBox(const EnemyBullet& bullet, float fraction, bool beamBody) const {
    return beamBody ? ProjectileBeamVisual::GetEnemyBodyHitBox(bullet, fraction) : bullet.GetModelHitBox(fraction);
}

#ifdef USE_IMGUI
void EnemyBulletManager::CollectNormalBulletHitBoxes(std::vector<ReepEngine::ProjectileHitBox>& boxes) const {
    const bool beamBody = UsesNormalBeamVisual();
    for (const auto& bullet : bullets_) {
        if (bullet && bullet->UsesBodyHitBox() && bullet->IsActive() && !bullet->IsDead()) {
            boxes.push_back(GetNormalBulletHitBox(*bullet, 1.0f, beamBody));
        }
    }
}
#endif

bool EnemyBulletManager::FindNormalBulletContact(const EnemyBullet& bullet, const PlayerProjectileBoxSweep& playerBoxes,
    float startFraction, PlayerProjectileHit& hit) const {
    const bool beamBody = UsesNormalBeamVisual();
    const auto sweepSegment = [&](float from, float to, const PlayerProjectileHitBoxes& fromBoxes,
        const PlayerProjectileHitBoxes& toBoxes) {
        const auto bulletStart = GetNormalBulletHitBox(bullet, from, beamBody);
        const auto bulletEnd = GetNormalBulletHitBox(bullet, to, beamBody);
        const auto contact = SweepProjectileAgainstPlayer(fromBoxes, toBoxes, bulletStart, bulletEnd);
        if (!contact) return false;

        hit = {};
        hit.playerPart = static_cast<int>(contact->part);
        const auto contactBox = ReepEngine::InterpolateProjectileHitBox(bulletStart, bulletEnd, contact->fraction);
        hit.position = contactBox.center;
#ifdef USE_IMGUI
        hit.bulletId = bullet.GetCombatLifetimeId();
        hit.playerBox = ReepEngine::InterpolateProjectileHitBox(
            fromBoxes.parts[contact->part], toBoxes.parts[contact->part], contact->fraction);
        hit.bulletBox = contactBox;
#endif
        return true;
    };

    // 弾が発射直後に伸びきるフレームでは、長さが変わる区間と一定の区間を分ける。
    const float cap = beamBody ? ProjectileBeamVisual::GetEnemyBodyLengthCapFraction(bullet) : 1.0f;
    if (cap > startFraction && cap < 1.0f) {
        PlayerProjectileHitBoxes middle;
        const float t = (cap - startFraction) / (1.0f - startFraction);
        for (size_t i = 0; i < middle.parts.size(); ++i) {
            middle.parts[i] = ReepEngine::InterpolateProjectileHitBox(playerBoxes.start.parts[i], playerBoxes.end.parts[i], t);
        }
        if (sweepSegment(startFraction, cap, playerBoxes.start, middle)) return true;
        return sweepSegment(cap, 1.0f, middle, playerBoxes.end);
    }
    return sweepSegment(startFraction, 1.0f, playerBoxes.start, playerBoxes.end);
}

bool EnemyBulletManager::CheckHitAndKillFirstSweptSphere(
    const ReepEngine::Vector3& startCenter, const ReepEngine::Vector3& center, float radius, ReepEngine::Vector3* hitPosition,
    float* lastDistance, float* lastRadiusSum, float* lastBulletRadius, bool playerCanceled, float startFraction) {
    PlayerProjectileHit hit;
    const bool contacted = CheckPlayerHitAndConsumeBullet(startCenter, center, radius, nullptr, hit, playerCanceled, startFraction);
    if (hitPosition && contacted) *hitPosition = hit.position;
    if (lastDistance) *lastDistance = hit.distance;
    if (lastRadiusSum) *lastRadiusSum = hit.radiusSum;
    if (lastBulletRadius) *lastBulletRadius = hit.bulletRadius;
    return contacted;
}

bool EnemyBulletManager::CheckPlayerHitAndConsumeBullet(const ReepEngine::Vector3& startCenter, const ReepEngine::Vector3& center,
    float radius, const PlayerProjectileBoxSweep* playerBoxes, PlayerProjectileHit& hit,
    bool playerCanceled, float startFraction) {
    const float safeRadius = (std::max)(0.0f, radius);
    hit = {};
    hit.radiusSum = safeRadius;
    for (const auto& bullet : bullets_) {
        if (!bullet || !bullet->IsActive() || bullet->IsDead()) continue;

        if (playerBoxes && bullet->UsesBodyHitBox()) {
            if (!FindNormalBulletContact(*bullet, *playerBoxes, startFraction, hit)) continue;
        } else {
            const float combinedRadius = safeRadius + bullet->GetRadius();
            const float closestFraction = bullet->GetClosestStepFraction(startCenter, center, {1.0f, 1.0f, 1.0f}, startFraction);
            const float playerFraction = startFraction < 1.0f ? (closestFraction - startFraction) / (1.0f - startFraction) : 1.0f;
            const ReepEngine::Vector3 closestCenter{std::lerp(startCenter.x, center.x, playerFraction),
                std::lerp(startCenter.y, center.y, playerFraction), std::lerp(startCenter.z, center.z, playerFraction)};
            const ReepEngine::Vector3 closestBullet = bullet->GetStepPosition(closestFraction);
            const float distanceSquared = DistanceSquared(closestCenter, closestBullet);
            hit.distance = std::sqrt(distanceSquared);
            hit.radiusSum = combinedRadius;
            hit.bulletRadius = bullet->GetRadius();
            if (!(distanceSquared <= combinedRadius * combinedRadius)) continue;
            hit.position = closestBullet;
        }

        // 胴体と翼にまたがる弾も、一発分の既存被弾・弾消去処理へ渡す。
        if (bullet->IsCancelable()) {
            if (playerCanceled && combatState_) combatState_->RecordBulletCancel(*bullet);
            bullet->Kill("Playerとの衝突");
        }
        return true;
    }
    return false;
}

size_t EnemyBulletManager::GetBulletCount() const {
    return bullets_.size();
}

size_t EnemyBulletManager::GetActiveCount() const {
    size_t activeCount = 0;
    for (const std::unique_ptr<EnemyBullet>& bullet : bullets_) {
        if (bullet && bullet->IsActive() && !bullet->IsDead()) {
            ++activeCount;
        }
    }
    return activeCount;
}

void EnemyBulletManager::RemoveDeadBullets() {
    bullets_.erase(
        std::remove_if(
            bullets_.begin(),
            bullets_.end(),
            [](const std::unique_ptr<EnemyBullet>& bullet) {
                return !bullet || bullet->IsDead();
            }),
        bullets_.end());

    if (selectedBulletIndex_ >= static_cast<int>(bullets_.size())) {
        selectedBulletIndex_ = bullets_.empty() ? -1 : static_cast<int>(bullets_.size()) - 1;
    }
}


void EnemyBulletManager::EvaluateEvade(const ReepEngine::Vector3& previousPlayer, const ReepEngine::Vector3& player, float radius, bool active,
    float bulletStepFraction) {
    const float outerScale = StageCombatState::GetNearMissScale();
    for (auto& bullet : bullets_) {
        if (!bullet || bullet->IsDead() || !bullet->IsActive()) continue;
        if (!active) { bullet->SetNearMissArmed(false); continue; }
        const auto& a = bullet->GetPreviousPosition();
        const auto& b = bullet->GetPosition();
        const ReepEngine::Vector3 start{a.x-previousPlayer.x, a.y-previousPlayer.y, a.z-previousPlayer.z};
        const ReepEngine::Vector3 end{std::lerp(a.x, b.x, bulletStepFraction)-player.x,
            std::lerp(a.y, b.y, bulletStepFraction)-player.y, std::lerp(a.z, b.z, bulletStepFraction)-player.z};
        const ReepEngine::Vector3 step{end.x-start.x, end.y-start.y, end.z-start.z};
        const float length2 = step.x*step.x + step.y*step.y + step.z*step.z;
        const float t = length2 > .0000001f ? std::clamp(-(start.x*step.x+start.y*step.y+start.z*step.z)/length2, 0.0f, 1.0f) : 0;
        const ReepEngine::Vector3 closest{start.x+step.x*t,start.y+step.y*t,start.z+step.z*t};
        const float minimum2 = closest.x*closest.x+closest.y*closest.y+closest.z*closest.z;
        const float inner = (std::max)(0.0f, radius) + bullet->GetRadius();
        const float outer = inner * outerScale;
        if (minimum2 <= inner*inner) {
            bullet->SetNearMissArmed(false);
            if (combatState_) combatState_->RecordEvade(*bullet);
            if (bullet->IsCancelable()) bullet->Kill("加速回避接触");
            continue;
        }
        if (minimum2 <= outer*outer) bullet->SetNearMissArmed(true);
        const float end2 = end.x*end.x+end.y*end.y+end.z*end.z;
        if (bullet->IsNearMissArmed() && end2 > outer*outer) {
            bullet->SetNearMissArmed(false);
            if (combatState_) combatState_->RecordEvade(*bullet);
        }
    }
}
