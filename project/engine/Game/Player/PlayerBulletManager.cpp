#include "Engine/Game/Effect/ProjectileBeamVisual.h"
#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Engine/Core/DebugUiWorkspace.h"
#include "PlayerBulletManager.h"
#include "Engine/Game/Camera/CameraShakeController.h"
#include "LockedWingMissileExhaustController.h"
#include "MyGame.h"
#include "Engine/Core/FrameTimer.h"
#include "Engine/Core/GameViewport.h"
#include "Engine/Core/SrvManager.h"
#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/RailShooter/ProjectileRailMotionAdapter.h"
#include "Engine/Game/RailShooter/EnemyWaveManager.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Input/Input.h"
#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    constexpr float kMinVectorLength = 0.00001f;
    constexpr float kPi = 3.14159265358979323846f;

    ReepEngine::Vector3 AddVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    ReepEngine::Vector3 SubtractVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    }

    ReepEngine::Vector3 ScaleVector3(const ReepEngine::Vector3& value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    float DistanceSquared(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        const float x = lhs.x - rhs.x;
        const float y = lhs.y - rhs.y;
        const float z = lhs.z - rhs.z;
        return x * x + y * y + z * z;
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

    bool IsEditingImGuiText() {
#ifdef USE_IMGUI
        const ImGuiIO& io = ImGui::GetIO();
        return io.WantTextInput;
#else
        return false;
#endif
    }

}

PlayerBulletManager::PlayerBulletManager() = default;

PlayerBulletManager::~PlayerBulletManager() = default;

PlayerBulletManager::PlayerBulletInstance::PlayerBulletInstance() = default;
PlayerBulletManager::PlayerBulletInstance::~PlayerBulletInstance() = default;
PlayerBulletManager::PlayerBulletInstance::PlayerBulletInstance(PlayerBulletInstance&&) noexcept = default;
PlayerBulletManager::PlayerBulletInstance& PlayerBulletManager::PlayerBulletInstance::operator=(PlayerBulletInstance&&) noexcept = default;

void PlayerBulletManager::Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera, Player* player) {
    ClearAimCorridorContext();
    lockAmmo_ = kMaxLockAmmo;
    object3dCommon_ = object3dCommon;
    camera_ = camera;
    normalBeamVisual_=std::make_unique<ProjectileBeamVisual>();
    normalBeamVisual_->Initialize(object3dCommon_,camera_);
    player_ = player;
    fireTimer_ = fireInterval_;
    inputBlockedReason_ = "Initialized";
    if (camera_) {
        previousCameraPosition_ = camera_->GetTranslate();
        hasPreviousCameraPosition_ = true;
    }
    SyncModelPathBuffer();
    lockedWingMissileExhaustController_ =
        std::make_unique<LockedWingMissileExhaustController>();
    if (object3dCommon_) {
        lockedWingMissileExhaustController_->Initialize(
            object3dCommon_->GetDxCommon(),
            ReepEngine::SrvManager::GetInstance(),
            camera_);
    }
}

void PlayerBulletManager::Finalize() {
    normalBeamVisual_.reset();
    cameraShakeController_ = nullptr;
    DeleteAllBullets();
    ClearAimCorridorContext();
    if (lockedWingMissileExhaustController_) {
        lockedWingMissileExhaustController_->Finalize();
    }
    lockedWingMissileExhaustController_.reset();
    object3dCommon_ = nullptr;
    camera_ = nullptr;
    player_ = nullptr;
    gameViewport_ = nullptr;
    projectileRailMotionAdapter_ = nullptr;
}

std::uint64_t PlayerBulletManager::Update(float deltaTime, const AutomatedFire* automated) {
    return UpdateProjectiles(deltaTime, automated, true);
}

void PlayerBulletManager::UpdateNormalShotsOnly(float deltaTime) {
    UpdateProjectiles(deltaTime, nullptr, false);
}

std::uint64_t PlayerBulletManager::UpdateProjectiles(float deltaTime, const AutomatedFire* automated,
    bool allowMissiles) {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kPlayerUpdateMs);
    constexpr float kMaxPlayerBulletStepSeconds = 1.0f / 15.0f;
    const float safeDeltaTime = std::clamp(deltaTime, 0.0f, kMaxPlayerBulletStepSeconds);
    UpdateCameraVelocity(safeDeltaTime);
    UpdateViewportDebugState();
    UpdateLockedWingShotDiagnostics();
    // Keep fractional interval remainder during continuous fire.
    // Physics clamps its step separately; low FPS must not slow the fire clock.
    fireInterval_ = std::isfinite(fireInterval_) ? (std::max)(0.01f, fireInterval_) : 0.16f;
    fireTimer_ += std::isfinite(deltaTime) ? (std::max)(0.0f, deltaTime) : 0.0f;

    inputBlockedReason_ = "None";
    lastLeftClickPressed_ = false;
    lastLeftClickHeld_ = false;
    lastRightClickPressed_ = false;
    lastCanFire_ = false;
    lastImGuiTextInputActive_ = false;
    ReepEngine::Input* input = MyGame::GetInstance()->GetInput();
    if (automated) {
        lastLeftClickHeld_ = automated->normalFire;
        lastRightClickPressed_ = !automated->lockedTarget.empty();
    } else if (!input) {
        inputBlockedReason_ = "Input is missing";
    } else {
        lastLeftClickPressed_ = input->MouseTrigger(ReepEngine::Input::kMouseLeft);
        lastLeftClickHeld_ = input->MouseDown(ReepEngine::Input::kMouseLeft);
        lastRightClickPressed_ = input->MouseTrigger(ReepEngine::Input::kMouseRight);
    }

    const bool inputBlocked = automated ? ShouldBlockFireInput(true) :
        (!input || ShouldBlockFireInput(false) || !input->IsMouseStateValid());
    bool normalShotBlocked = inputBlocked;
    if (!normalShotBlocked && UsesMouseAim()) {
        if (!gameViewport_) {
            inputBlockedReason_ = "GameViewport is missing";
            normalShotBlocked = true;
        } else if (!gameViewport_->IsMouseInGameViewport()) {
            inputBlockedReason_ = "Mouse is outside GameViewport";
            normalShotBlocked = true;
        }
    }
    // A blocked/held button must be released before it can attack again.
    if (normalShotBlocked) {
        normalShotInputArmed_ = false;
    } else if (!lastLeftClickHeld_) {
        normalShotInputArmed_ = true;
    }
    if (inputBlocked) {
        missileInputArmed_ = false;
    } else if (automated || !input->MouseDown(ReepEngine::Input::kMouseRight)) {
        missileInputArmed_ = true;
    }
    const bool firing = !normalShotBlocked && (automated || normalShotInputArmed_) && lastLeftClickHeld_;
    if (!firing || lastLeftClickPressed_) {
        fireTimer_ = (std::min)(fireInterval_, fireTimer_);
    }
    if (firing) {
        lastCanFire_ = fireTimer_ >= fireInterval_;
        while (fireTimer_ >= fireInterval_) {
            FireFromPlayer();
            fireTimer_ -= fireInterval_;
            lastCanFire_ = false;
        }
    }
    std::uint64_t launchedMissile = 0;
    if (allowMissiles && !inputBlocked && (automated || missileInputArmed_) && lastRightClickPressed_) {
        const auto result = TrySpawnLockedWingShot(automated ? automated->lockedTarget : std::string_view{});
        if (result == LockedWingShotResult::kSpawned) launchedMissile = bullets_.back().runtimeId;
    }
    for (PlayerBulletInstance& instance : bullets_) {
        if (instance.bullet) {
            UpdateLockedWingShot(instance, safeDeltaTime);
            instance.bullet->Update(safeDeltaTime);
            UpdateLockedWingMissileExhaust(instance);
            if (projectileRailMotionAdapter_ && instance.bullet->IsDead()) {
                projectileRailMotionAdapter_->RecordDespawn(
                    ProjectileRailMotionAdapter::ProjectileKind::kPlayer, instance.bullet->GetDeathReason());
            }
        }
    }

    if (lockedWingMissileExhaustController_) {
        lockedWingMissileExhaustController_->Update(safeDeltaTime);
    }
    if (autoRemoveDeadBullets_) {
        RemoveDeadBullets();
    }
    return launchedMissile;
}

void PlayerBulletManager::Draw() {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kPlayerDrawMs);
    const bool beams=normalBeamVisual_&&normalBeamVisual_->IsReady()&&renderStyleComparison::IsTargetPresentation()&&renderStyleComparison::GetSettings().presentation.stage>=2;
    if(beams)normalBeamVisual_->Begin();
    for (PlayerBulletInstance& instance : bullets_) {
        if (instance.bullet) {
            if(beams&&instance.projectileType==PlayerProjectileType::kNormalShot)normalBeamVisual_->Add(*instance.bullet,true);
            else instance.bullet->Draw();
        }
    }

    if (showBulletCollisionRadius_) {
        for (PlayerBulletInstance& instance : bullets_) {
            if (instance.bullet) {
                instance.bullet->DrawRadius();
            }
        }
    }
    if (lockedWingMissileExhaustController_) {
        lockedWingMissileExhaustController_->Draw();
    }
}

void PlayerBulletManager::DrawAfterCloud(bool drawSmoke) {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kPlayerDrawMs);
    if (drawSmoke && lockedWingMissileExhaustController_) {
        lockedWingMissileExhaustController_->DrawSmoke();
    }
    if(normalBeamVisual_&&renderStyleComparison::IsTargetPresentation()&&renderStyleComparison::GetSettings().presentation.stage>=2)
        normalBeamVisual_->Draw(true);
}

void PlayerBulletManager::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(420.0f, 430.0f), ImGuiCond_FirstUseEver);
    if (!ReepEngine::debugUiWorkspace::BeginPanel("プレイヤーショット確認 (Player Shot Debug)")) {
        ReepEngine::debugUiWorkspace::EndPanel();
        return;
    }

    ImGui::Checkbox("Enable Player Shot", &enablePlayerShot_);
    ImGui::Text("Bullet Count: %zu", GetBulletCount());
    ImGui::Text("Active Count: %zu", GetActiveCount());
    ImGui::Text("Fired Bullet Count: %zu", firedBulletCount_);
    ImGui::TextWrapped("Input Blocked Reason: %s", inputBlockedReason_.c_str());
    ImGui::Text("Game View Input Active: %s", gameViewInputActive_ ? "true" : "false");
    ImGui::Text("ImGui Text Input Active: %s", lastImGuiTextInputActive_ ? "true" : "false");
    ImGui::Text("Left Click Pressed / Held: %s / %s",
        lastLeftClickPressed_ ? "true" : "false",
        lastLeftClickHeld_ ? "true" : "false");
    ImGui::Text("Can Fire Now: %s", lastCanFire_ ? "true" : "false");
    ImGui::Text("Right Click Pressed: %s", lastRightClickPressed_ ? "true" : "false");
    ImGui::TextDisabled("Hold left: normal fire / Press right: locked missile");
    DrawAimImGui();
    DrawLockedWingShotImGui();
    ImGui::SeparatorText("プレイヤー弾モデル向き補正 (Player Bullet Model Rotation Offset)");
    ImGui::TextUnformatted("Normal Bullet Forward Source: World Velocity");
    ImGui::Text("Player Bullet Forward Axis: +Z + offset");
    bool bulletRotationOffsetChanged = false;
    if (ImGui::Button("Yaw +90##PlayerBullet")) {
        playerBulletModelRotationOffset_.y += kPi * 0.5f;
        bulletRotationOffsetChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Yaw -90##PlayerBullet")) {
        playerBulletModelRotationOffset_.y -= kPi * 0.5f;
        bulletRotationOffsetChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Yaw 180##PlayerBullet")) {
        playerBulletModelRotationOffset_.y += kPi;
        bulletRotationOffsetChanged = true;
    }
    if (ImGui::Button("Pitch +90##PlayerBullet")) {
        playerBulletModelRotationOffset_.x += kPi * 0.5f;
        bulletRotationOffsetChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Pitch -90##PlayerBullet")) {
        playerBulletModelRotationOffset_.x -= kPi * 0.5f;
        bulletRotationOffsetChanged = true;
    }
    if (ImGui::Button("Reset Bullet Rotation Offset")) {
        playerBulletModelRotationOffset_ = { 0.0f, 0.0f, 0.0f };
        bulletRotationOffsetChanged = true;
    }
    bulletRotationOffsetChanged |= ImGui::DragFloat3(
        "Player Bullet Model Rotation Offset",
        &playerBulletModelRotationOffset_.x,
        0.01f,
        -6.28318f,
        6.28318f,
        "%.3f");
    if (bulletRotationOffsetChanged) {
        ApplyModelRotationOffsetToBullets();
    }
    ImGui::Text("Current Bullet Direction: %.3f, %.3f, %.3f", lastVisualDirection_.x, lastVisualDirection_.y, lastVisualDirection_.z);
    ImGui::Text("Current Bullet Rotation: %.3f, %.3f, %.3f",
        currentBulletRotation_.x,
        currentBulletRotation_.y,
        currentBulletRotation_.z);
    ImGui::SeparatorText("弾パラメータ (Bullet)");
    ImGui::DragFloat("Normal Bullet Speed", &normalBulletSpeed_, 0.1f, 0.0f, 200.0f, "%.2f");
    ImGui::DragFloat("Bullet Radius", &bulletRadius_, 0.01f, 0.001f, 20.0f, "%.3f");
    ImGui::Text("Normal Bullet Damage: 1");
    ImGui::DragInt("Missile Damage (Boss)", &bulletDamage_, 1.0f, 1, 999);
    ImGui::DragFloat("Fire Interval", &fireInterval_, 0.01f, 0.01f, 5.0f, "%.2f");
    ImGui::DragFloat("Bullet Life Time", &bulletLifeTime_, 0.05f, 0.1f, 30.0f, "%.2f");
    ImGui::Checkbox("Show Bullet Collision Radius", &showBulletCollisionRadius_);
    if (ImGui::Checkbox("Use Lightweight Bullet Visual", &useLightweightBulletVisual_)) {
        SetUseLightweightBulletVisual(useLightweightBulletVisual_);
    }
    ImGui::Checkbox("Auto Remove Dead Bullets", &autoRemoveDeadBullets_);
    if (ImGui::InputText("Bullet Model Path", modelPathBuffer_.data(), modelPathBuffer_.size())) {
        modelPath_ = modelPathBuffer_.data();
    }
    ImGui::DragFloat3("Bullet Model Scale", &defaultScale_.x, 0.01f, 0.001f, 20.0f, "%.3f");
    ImGui::DragFloat3("Bullet Model Rotation", &defaultRotation_.x, 0.01f, -6.28318f, 6.28318f, "%.3f");
    ImGui::Text("Last Fire Position: %.2f, %.2f, %.2f", lastFirePosition_.x, lastFirePosition_.y, lastFirePosition_.z);
    ImGui::Text("Last Fire Direction: %.2f, %.2f, %.2f", lastFireDirection_.x, lastFireDirection_.y, lastFireDirection_.z);
    if (ImGui::Button("Delete All Player Bullets")) {
        DeleteAllBullets();
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove Dead Player Bullets")) {
        RemoveDeadBullets();
    }

    ImGui::SeparatorText("プレイヤー弾一覧 (Player Bullet List)");
    if (bullets_.empty()) {
        ImGui::TextDisabled("No player bullets.");
    } else {
        if (selectedBulletIndex_ < 0 || selectedBulletIndex_ >= static_cast<int>(bullets_.size())) {
            selectedBulletIndex_ = 0;
        }
        for (int index = 0; index < static_cast<int>(bullets_.size()); ++index) {
            const std::string label = "Player Bullet " + std::to_string(index);
            if (ImGui::Selectable(label.c_str(), selectedBulletIndex_ == index)) {
                selectedBulletIndex_ = index;
            }
        }
    }
    if (selectedBulletIndex_ >= 0 && selectedBulletIndex_ < static_cast<int>(bullets_.size())) {
        ImGui::SeparatorText("選択中PlayerBullet情報 (Selected Player Bullet Info)");
        ImGui::Text("Damage: %d", bullets_[selectedBulletIndex_].damage);
        if (EnemyBullet* bullet = bullets_[selectedBulletIndex_].bullet.get()) {
            bullet->DrawImGui();
        }
    }
    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

void PlayerBulletManager::SetGameViewInputActive(bool isActive) {
    gameViewInputActive_ = isActive;
}

void PlayerBulletManager::SetGameViewport(ReepEngine::GameViewport* gameViewport) {
    gameViewport_ = gameViewport;
}

void PlayerBulletManager::SetUseLightweightBulletVisual(bool useLightweightVisual) {
    useLightweightBulletVisual_ = useLightweightVisual;
    for (PlayerBulletInstance& instance : bullets_) {
        if (instance.bullet) {
            instance.bullet->SetUseLightweightVisual(useLightweightBulletVisual_);
        }
    }
}

void PlayerBulletManager::DeleteAllBullets() {
    normalShotInputArmed_ = false;
    missileInputArmed_ = false;
    if (lockedWingMissileExhaustController_) {
        lockedWingMissileExhaustController_->Reset(false);
    }
    for (PlayerBulletInstance& instance : bullets_) {
        if (instance.bullet) {
            instance.bullet->Finalize();
        }
    }
    bullets_.clear();
    selectedBulletIndex_ = -1;
}

size_t PlayerBulletManager::GetBulletCount() const {
    return bullets_.size();
}

size_t PlayerBulletManager::GetActiveCount() const {
    size_t activeCount = 0;
    for (const PlayerBulletInstance& instance : bullets_) {
        if (instance.bullet && instance.bullet->IsActive() && !instance.bullet->IsDead()) {
            ++activeCount;
        }
    }
    return activeCount;
}

void PlayerBulletManager::FireFromPlayer() {
    if (!player_ || !camera_) {
        inputBlockedReason_ = "プレイヤーまたはカメラがありません";
        return;
    }

    const ReepEngine::Vector3 cameraForward = GetCameraForward(*camera_);
    const ReepEngine::Vector3 muzzleBase = player_->GetDisplayWorldPosition();
    ReepEngine::Vector3 cursorRayDirection{};
    const ReepEngine::Vector3 initialDirection = ResolveAimDirection(muzzleBase, cameraForward, cursorRayDirection);
    const ReepEngine::Vector3 startPosition = AddVector3(
        muzzleBase, ScaleVector3(initialDirection, muzzleOffset_ * renderStyleComparison::PlayerDisplayScale()));
    if (!lastAimFallbackUsed_ && enemyWaveManager_) {
        if (lastUsedAimMode_ == AimMode::kAimCorridor) {
            enemyWaveManager_->TryGetFormationAimPoint(aimCorridorVisualController_->GetMainReticleScreenRect(),
                startPosition, normalBulletSpeed_, bulletLifeTime_, lastAimPoint_);
        } else if (lastUsedAimMode_ == AimMode::kMouseRay || lastUsedAimMode_ == AimMode::kMouseAimPlane) {
            enemyWaveManager_->TryGetCursorAimPoint(cursorRayDirection, startPosition,
                normalBulletSpeed_, bulletLifeTime_, lastAimPoint_);
        }
    }
    const ReepEngine::Vector3 direction = ResolveFinalShotDirection(startPosition, initialDirection);
    if (!lastShotSpawnDataValid_) {
        inputBlockedReason_ = "発射口または目標が無効なため弾を生成しません";
        return;
    }

    ReepEngine::Vector3 velocity = ScaleVector3(direction, normalBulletSpeed_);
    if (!aimGameModeActive_ && lastUsedAimMode_ != AimMode::kAimCorridor && inheritCameraVelocity_) {
        velocity = AddVector3(velocity, ScaleVector3(cameraVelocity_, inheritCameraVelocityFactor_));
    }

    lastFirePosition_ = startPosition;
    lastFireDirection_ = Normalize(velocity, direction);
    lastMuzzlePosition_ = startPosition;
    lastShotVelocity_ = velocity;
    lastVisualDirection_ = lastFireDirection_;
    if (EnemyBullet* bullet = SpawnBullet(startPosition, velocity, 1)) {
        currentBulletRotation_ = bullet->GetVisualModelRotation();
        if (cameraShakeController_) cameraShakeController_->RequestGameplayShake(CameraShakeController::GameplayEvent::kShot);
        RecordAimShot();
        if (projectileRailMotionAdapter_) {
            projectileRailMotionAdapter_->RecordShot(
                ProjectileRailMotionAdapter::ProjectileKind::kPlayer,
                startPosition, lastAimPoint_, lastFireDirection_, velocity);
        }
    }
}

void PlayerBulletManager::RemoveDeadBullets() {
    for (PlayerBulletInstance& instance : bullets_) {
        if (!instance.bullet || instance.bullet->IsDead()) {
            UpdateLockedWingMissileExhaust(instance);
        }
    }
    bullets_.erase(
        std::remove_if(
            bullets_.begin(),
            bullets_.end(),
            [](const PlayerBulletInstance& instance) {
                return !instance.bullet || instance.bullet->IsDead();
            }),
        bullets_.end());

    if (selectedBulletIndex_ >= static_cast<int>(bullets_.size())) {
        selectedBulletIndex_ = bullets_.empty() ? -1 : static_cast<int>(bullets_.size()) - 1;
    }
}

void PlayerBulletManager::SyncModelPathBuffer() {
    std::fill(modelPathBuffer_.begin(), modelPathBuffer_.end(), '\0');
    const size_t copyLength = (std::min)(modelPath_.size(), modelPathBuffer_.size() - 1);
    std::copy_n(modelPath_.data(), copyLength, modelPathBuffer_.data());
}

void PlayerBulletManager::UpdateCameraVelocity(float deltaTime) {
    cameraVelocity_ = { 0.0f, 0.0f, 0.0f };
    if (!camera_) {
        hasPreviousCameraPosition_ = false;
        return;
    }

    const ReepEngine::Vector3 currentCameraPosition = camera_->GetTranslate();
    if (hasPreviousCameraPosition_ && deltaTime > kMinVectorLength) {
        cameraVelocity_ = ScaleVector3(SubtractVector3(currentCameraPosition, previousCameraPosition_), 1.0f / deltaTime);
    }
    previousCameraPosition_ = currentCameraPosition;
    hasPreviousCameraPosition_ = true;
}

void PlayerBulletManager::UpdateViewportDebugState() {
    mouseInGameView_ = false;
    mouseNdc_ = { 0.0f, 0.0f };
    mouseNormalized_ = { 0.0f, 0.0f };
    if (!gameViewport_) {
        return;
    }

    mouseInGameView_ = gameViewport_->IsMouseInGameViewport();
    mouseNdc_ = gameViewport_->GetMouseNdcInGameViewport();
    mouseNormalized_ = gameViewport_->GetMouseNormalizedInGameViewport();
}

void PlayerBulletManager::ApplyModelRotationOffsetToBullets() {
    for (PlayerBulletInstance& instance : bullets_) {
        if (instance.bullet) {
            instance.bullet->SetModelRotationOffset(playerBulletModelRotationOffset_);
        }
    }
}

bool PlayerBulletManager::ShouldBlockFireInput(bool automated) {
    if (!enablePlayerShot_) {
        inputBlockedReason_ = "Player shot disabled";
        return true;
    }
    if (!gameViewInputActive_) {
        inputBlockedReason_ = "Game View is not hovered/focused";
        return true;
    }
    lastImGuiTextInputActive_ = !automated && IsEditingImGuiText();
    if (lastImGuiTextInputActive_) {
        inputBlockedReason_ = "ImGui text input is active";
        return true;
    }
    if (!player_ || !camera_) {
        inputBlockedReason_ = "Player or Camera is missing";
        return true;
    }
    if (!player_->IsEnabled() || !aimPlayerAlive_) {
        inputBlockedReason_ = "Player is inactive";
        return true;
    }
    return false;
}

