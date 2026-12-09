#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Engine/Utility/ResourcePath.h"
#include "Enemy.h"
#include "EnemyBreakupEffect.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Model/Model.h"
#include "Engine/Graphics/Model/ModelManager.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Texture/TextureManager.h"
#include <algorithm>
#include <cmath>
#include <filesystem>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    constexpr float kPi = 3.14159265358979323846f;

    std::string ToGenericString(const std::filesystem::path& path) {
        return path.lexically_normal().generic_string();
    }

    ReepEngine::Model* LoadSharedFileModel(const std::string& resolvedPath, bool isDefaultFighter, std::string& texturePath) {
        if (resolvedPath.empty()) return nullptr;
        auto* models = ReepEngine::ModelManager::GetInstance();
        models->LoadModel(resolvedPath);
        ReepEngine::Model* model = models->FindModel(resolvedPath);
        if (model) {
            const std::filesystem::path modelFile(resolvedPath);
            // B案は機体の配色をまとめた専用テクスチャを同じフォルダに置く。
            texturePath = ToGenericString(isDefaultFighter
                ? modelFile.parent_path() / (modelFile.stem().string() + "_baseColor.png")
                : modelFile.parent_path() / "textures" / "Material.003_baseColor.png");
            if (!std::filesystem::exists(texturePath)) texturePath = ReepEngine::resourcePath::ResolveModelPath("resources/obj/axis/uvChecker.png");
            if (!texturePath.empty()) {
                auto* textures = ReepEngine::TextureManager::GetInstance();
                textures->LoadTexture(texturePath);
                model->SetTextureIndex(textures->GetTextureIndexByFilePath(texturePath));
            }
        }
        return model;
    }

    ReepEngine::Vector3 AddVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    ReepEngine::Vector3 ScaleVector3(const ReepEngine::Vector3& value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    ReepEngine::Vector3 SubtractVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    }

    float Length(const ReepEngine::Vector3& value) {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
        const float length = Length(value);
        if (length <= 0.00001f || !std::isfinite(length)) {
            return fallback;
        }
        return { value.x / length, value.y / length, value.z / length };
    }

    ReepEngine::Vector3 MakeYawRotationFromForward(const ReepEngine::Vector3& forward) {
        const ReepEngine::Vector3 normalized = Normalize({ forward.x, 0.0f, forward.z }, { 0.0f, 0.0f, -1.0f });
        return { 0.0f, std::atan2(normalized.x, normalized.z), 0.0f };
    }

    ReepEngine::Vector3 GetCameraForward(const ReepEngine::Camera& camera) {
        const ReepEngine::Matrix4x4& matrix = camera.GetWorldMatrix();
        return Normalize({ matrix.m[2][0], matrix.m[2][1], matrix.m[2][2] }, { 0.0f, 0.0f, 1.0f });
    }

    ReepEngine::Vector3 LerpVector3(const ReepEngine::Vector3& start, const ReepEngine::Vector3& end, float t) {
        return { start.x + (end.x - start.x) * t, start.y + (end.y - start.y) * t, start.z + (end.z - start.z) * t };
    }

    float EaseOutCubic(float t) {
        const float clamped = std::clamp(t, 0.0f, 1.0f);
        const float inv = 1.0f - clamped;
        return 1.0f - inv * inv * inv;
    }

    float SmoothStep(float t) {
        const float clamped = std::clamp(t, 0.0f, 1.0f);
        return clamped * clamped * (3.0f - 2.0f * clamped);
    }

    float Remap01(float value, float start, float end) {
        if (end <= start + 0.0001f) {
            return value >= end ? 1.0f : 0.0f;
        }
        return std::clamp((value - start) / (end - start), 0.0f, 1.0f);
    }

    float NormalizeAngle(float angle) {
        while (angle > kPi) {
            angle -= kPi * 2.0f;
        }
        while (angle < -kPi) {
            angle += kPi * 2.0f;
        }
        return angle;
    }

    float LerpAngle(float start, float end, float t) {
        return start + NormalizeAngle(end - start) * t;
    }

    ReepEngine::Vector3 LerpEulerShortest(const ReepEngine::Vector3& start, const ReepEngine::Vector3& end, float t) {
        return { LerpAngle(start.x, end.x, t), LerpAngle(start.y, end.y, t), LerpAngle(start.z, end.z, t) };
    }

    const char* ToStateLabel(Enemy::State state) {
        switch (state) {
        case Enemy::State::kSpawning:
            return "Spawning";
        case Enemy::State::kAligningToPlayer:
            return "AligningToPlayer";
        case Enemy::State::kActive:
            return "Active";
        case Enemy::State::kDead:
            return "Dead";
        default:
            return "Unknown";
        }
    }
}

// 出現から撃破までの更新と遷移は、現在の状態が決める。
class Enemy::LifecycleState {
public:
    virtual ~LifecycleState() = default;
    virtual State GetState() const = 0;
    virtual const LifecycleState& Update(Enemy& enemy, float deltaTime) const = 0;
    virtual bool CanAttack() const { return false; }
    virtual bool CanReceivePlayerBullet(const Enemy&) const { return false; }
    virtual bool UsesSpawnVisualRotation() const { return false; }

    static const LifecycleState& For(State state);

private:
    class Spawning;
    class Aligning;
    class Active;
    class Dead;
};

class Enemy::LifecycleState::Spawning final : public LifecycleState {
public:
    State GetState() const override { return State::kSpawning; }
    bool CanReceivePlayerBullet(const Enemy& enemy) const override { return enemy.enableCollisionDuringSpawn_; }
    bool UsesSpawnVisualRotation() const override { return true; }

    const LifecycleState& Update(Enemy& enemy, float deltaTime) const override {
        enemy.UpdateSpawnAnimation(deltaTime);
        if (enemy.currentSpawnT_ < 1.0f) return *this;

        enemy.PrepareAlignment();
        if (!enemy.alignAfterSpawn_ || enemy.alignDuration_ <= 0.0001f) {
            enemy.ApplySpawnCompleteFacing();
            return For(State::kActive);
        }
        return For(State::kAligningToPlayer);
    }
};

class Enemy::LifecycleState::Aligning final : public LifecycleState {
public:
    State GetState() const override { return State::kAligningToPlayer; }
    bool UsesSpawnVisualRotation() const override { return true; }

    const LifecycleState& Update(Enemy& enemy, float deltaTime) const override {
        enemy.UpdateAlignToPlayer(deltaTime);
        if (enemy.alignElapsed_ >= enemy.alignDuration_ + enemy.spawnAttackDelay_) {
            enemy.ApplySpawnCompleteFacing();
            return For(State::kActive);
        }
        return *this;
    }
};

class Enemy::LifecycleState::Active final : public LifecycleState {
public:
    State GetState() const override { return State::kActive; }
    bool CanAttack() const override { return true; }
    bool CanReceivePlayerBullet(const Enemy&) const override { return true; }

    const LifecycleState& Update(Enemy& enemy, float deltaTime) const override {
        enemy.position_ = AddVector3(enemy.position_, ScaleVector3(enemy.velocity_, deltaTime));
        return *this;
    }
};

class Enemy::LifecycleState::Dead final : public LifecycleState {
public:
    State GetState() const override { return State::kDead; }
    const LifecycleState& Update(Enemy&, float) const override { return *this; }
};

const Enemy::LifecycleState& Enemy::LifecycleState::For(State state) {
    static const Spawning kSpawning;
    static const Aligning kAligning;
    static const Active kActive;
    static const Dead kDead;

    switch (state) {
    case State::kSpawning: return kSpawning;
    case State::kAligningToPlayer: return kAligning;
    case State::kDead: return kDead;
    case State::kActive: return kActive;
    }
    return kActive;
}

Enemy::Enemy() : lifecycle_(&LifecycleState::For(State::kActive)) {}

Enemy::State Enemy::GetState() const { return lifecycle_->GetState(); }

bool Enemy::CanAttack() const {
    return isActive_ && !isDead_ && lifecycle_->CanAttack();
}

bool Enemy::CanReceivePlayerBullet() const {
    return isActive_ && !isDead_ && lifecycle_->CanReceivePlayerBullet(*this);
}

Enemy::~Enemy() = default;

bool Enemy::PrepareSharedVisualResources(const std::string& modelPath) {
    std::string texturePath;
    ReepEngine::Model* model = LoadSharedFileModel(ReepEngine::resourcePath::ResolveModelPath(modelPath), modelPath == kDefaultModelPath, texturePath);
    return model && model->GetVertexCount() > 0 && !texturePath.empty();
}

void Enemy::Initialize(ReepEngine::Object3dCommon* object3dCommon, ReepEngine::Camera* camera, const std::string& enemyId) {
    object3dCommon_ = object3dCommon;
    camera_ = camera;
    enemyId_ = enemyId;
    defeatRewardClaimed_ = false;
    isActive_ = true;
    isDead_ = false;
    lifecycle_ = &LifecycleState::For(State::kActive);
    hp_ = 10;
    previousMotionPosition_ = position_;
    worldMotionVelocity_ = {};

    object_ = std::make_unique<ReepEngine::Object3d>();
    object_->Initialize(object3dCommon_);
    object_->SetCamera(camera_);
    object_->SetStyleTarget(renderStyleComparison::Target::kNormalEnemy);
    object_->SetEnvironmentMapEnabled(false);

    LoadModel();
    UpdateObjectTransform();
    object_->Update();
}

void Enemy::Finalize() {
    object_.reset();
    model_ = nullptr;
}

void Enemy::Update(float deltaTime) {
    if (!object_ || !isActive_ || isDead_) {
        return;
    }

    constexpr float kMaxEnemyStepSeconds = 1.0f / 15.0f;
    const float safeDeltaTime = std::clamp(deltaTime, 0.0f, kMaxEnemyStepSeconds);
    lifecycle_ = &lifecycle_->Update(*this, safeDeltaTime);
    worldMotionVelocity_ = safeDeltaTime > 0.0f
        ? ScaleVector3(SubtractVector3(position_, previousMotionPosition_), 1.0f / safeDeltaTime)
        : ReepEngine::Vector3{};
    previousMotionPosition_ = position_;
    UpdateObjectTransform();
    object_->Update();
}

void Enemy::Draw() {
    if (!object3dCommon_ || !object_ || !model_ || !isActive_ || isDead_) {
        return;
    }

    object3dCommon_->CommonDrawSetting(ReepEngine::Object3dCommon::BlendMode::kNormal);
    object_->Draw();
}

EnemyBreakupPose Enemy::CaptureBreakupPose() const {
    return { { scale_, visualModelRotation_, position_ }, worldMotionVelocity_,
        useFallbackModel_ || modelPath_ != kDefaultModelPath };
}

void Enemy::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::Text("Enemy ID: %s", enemyId_.c_str());
    ImGui::Text("Enemy Type: %s", enemyType_.c_str());
    ImGui::Text("State: %s", ToStateLabel(GetState()));
    ImGui::Text("Can Attack: %s", CanAttack() ? "true" : "false");
    ImGui::Text("Can Receive Player Bullet: %s", CanReceivePlayerBullet() ? "true" : "false");
    ImGui::Text("Aligning To Player: %s", GetState() == State::kAligningToPlayer ? "true" : "false");
    ImGui::TextWrapped("Model Path: %s", modelPath_.c_str());
    ImGui::TextWrapped("Resolved Model Path: %s", resolvedModelPath_.empty() ? "(none)" : resolvedModelPath_.c_str());
    ImGui::TextWrapped("Texture Path: %s", texturePath_.empty() ? "(none)" : texturePath_.c_str());
    ImGui::TextWrapped("Load Status: %s", loadStatus_.c_str());
    ImGui::Text("Fallback: %s", useFallbackModel_ ? "true" : "false");
    ImGui::Text("Model Stats: vertices=%zu indices=%zu materials=%zu",
        model_ ? model_->GetVertexCount() : 0,
        model_ ? model_->GetIndexCount() : 0,
        model_ ? model_->GetMaterialCount() : 0);
    if (model_) {
        model_->DrawPbrMaterialImGui();
    }
    ImGui::Checkbox("Active", &isActive_);
    if (ImGui::Checkbox("Use Lightweight Enemy Visual", &useLightweightVisual_)) {
        LoadModel();
    }
    ImGui::Text("Dead: %s", isDead_ ? "true" : "false");
    ImGui::DragFloat3("Position", &position_.x, 0.05f, -100.0f, 100.0f, "%.2f");
    ImGui::DragFloat3("Rotation", &rotation_.x, 0.01f, -6.28318f, 6.28318f, "%.3f");
    ImGui::SeparatorText("敵出現状態 (Enemy Spawn State)");
    ImGui::Text("Current Spawn T: %.3f / Align T: %.3f", currentSpawnT_, currentAlignT_);
    ImGui::Text("Spawn Facing Blend / Current Spawn Facing Weight: %.3f", currentSpawnFacingWeight_);
    ImGui::Text("Current Spin Weight: %.3f", currentSpinWeight_);
    ImGui::Text("Spawn Start Position: %.2f, %.2f, %.2f", spawnStartPosition_.x, spawnStartPosition_.y, spawnStartPosition_.z);
    ImGui::Text("Spawn Target Position: %.2f, %.2f, %.2f", spawnTargetPosition_.x, spawnTargetPosition_.y, spawnTargetPosition_.z);
    ImGui::Text("Spawn Look Target: %.2f, %.2f, %.2f", spawnLookTarget_.x, spawnLookTarget_.y, spawnLookTarget_.z);
    ImGui::Text("Spawn Spin Axis: %s",
        spawnSpinAxisMode_ == SpawnSpinAxisMode::kAroundForward ? "AroundForward" : "AroundWorldY");
    ImGui::Text("Align Smooth Type: %s",
        alignSmoothType_ == AlignSmoothType::kLinear ? "Linear" :
        alignSmoothType_ == AlignSmoothType::kEaseOut ? "EaseOut" : "SmoothStep");
    ImGui::Text("Spawn Visual Rotation: %.3f, %.3f, %.3f", spawnVisualRotation_.x, spawnVisualRotation_.y, spawnVisualRotation_.z);
    ImGui::Text("Align Start Rotation: %.3f, %.3f, %.3f", alignStartRotation_.x, alignStartRotation_.y, alignStartRotation_.z);
    ImGui::Text("Align Target Rotation: %.3f, %.3f, %.3f", alignTargetRotation_.x, alignTargetRotation_.y, alignTargetRotation_.z);
    ImGui::Text("Active Final Rotation: %.3f, %.3f, %.3f", activeFinalRotation_.x, activeFinalRotation_.y, activeFinalRotation_.z);
    ImGui::Text("Current Visual Rotation: %.3f, %.3f, %.3f", visualModelRotation_.x, visualModelRotation_.y, visualModelRotation_.z);
    ImGui::SeparatorText("敵モデル向き補正 (Enemy Model Rotation Offset)");
    ImGui::Text("Enemy Forward: %.3f, %.3f, %.3f", desiredForward_.x, desiredForward_.y, desiredForward_.z);
    ImGui::Text("Final Spawn Rotation: %.3f, %.3f, %.3f", finalSpawnRotation_.x, finalSpawnRotation_.y, finalSpawnRotation_.z);
    if (ImGui::Button("Face Camera Opposite")) {
        if (camera_) {
            const ReepEngine::Vector3 cameraForward = GetCameraForward(*camera_);
            SetForward(ScaleVector3(cameraForward, -1.0f));
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Look At Camera")) {
        if (camera_) {
            LookAt(camera_->GetTranslate());
        }
    }
    if (ImGui::Button("Yaw +90")) {
        modelRotationOffset_.y += kPi * 0.5f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Yaw -90")) {
        modelRotationOffset_.y -= kPi * 0.5f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Yaw 180")) {
        modelRotationOffset_.y += kPi;
    }
    if (ImGui::Button("向き補正リセット")) {
        modelRotationOffset_ = { 0.0f, 0.0f, 0.0f };
    }
    ImGui::DragFloat3("Enemy Model Rotation Offset", &modelRotationOffset_.x, 0.01f, -6.28318f, 6.28318f, "%.3f");
    ImGui::Text("Current Model Rotation: %.3f, %.3f, %.3f", visualModelRotation_.x, visualModelRotation_.y, visualModelRotation_.z);
    ImGui::DragFloat3("Scale", &scale_.x, 0.01f, 0.001f, 20.0f, "%.3f");
    ImGui::DragFloat3("Velocity", &velocity_.x, 0.01f, -100.0f, 100.0f, "%.2f");
    ImGui::DragFloat("Enemy Hit Radius", &hitRadius_, 0.01f, 0.001f, 20.0f, "%.3f");
    ImGui::Checkbox("横長Hit判定を使う (Use Ellipsoid Hit Shape)", &useEllipsoidHitShape_);
    ImGui::DragFloat3("Enemy Hit Scale", &hitScale_.x, 0.01f, 0.1f, 10.0f, "%.2f");
    ImGui::Checkbox("Enemy Hit Shape Debug", &showHitShapeDebug_);
    hitScale_.x = (std::max)(hitScale_.x, 0.1f);
    hitScale_.y = (std::max)(hitScale_.y, 0.1f);
    hitScale_.z = (std::max)(hitScale_.z, 0.1f);
    ImGui::DragInt("HP", &hp_, 1.0f, 0, 999);
    if (ImGui::Button("Reload Model")) {
        LoadModel();
    }
    ImGui::SameLine();
    if (ImGui::Button("Kill")) {
        Kill();
    }
    ImGui::SameLine();
    if (ImGui::Button("Revive")) {
        Revive(10);
    }
    UpdateObjectTransform();
    if (object_) {
        object_->Update();
    }
#endif
}

void Enemy::SetEnemyId(const std::string& enemyId) {
    enemyId_ = enemyId;
}

void Enemy::SetEnemyType(const std::string& enemyType) {
    enemyType_ = enemyType;
}

void Enemy::SetPosition(const ReepEngine::Vector3& position) {
    position_ = position;
    UpdateObjectTransform();
}

void Enemy::TranslateSpawnPath(const ReepEngine::Vector3& delta) {
    spawnStartPosition_ = AddVector3(spawnStartPosition_, delta);
    spawnTargetPosition_ = AddVector3(spawnTargetPosition_, delta);
    SetPosition(AddVector3(position_, delta));
}

void Enemy::SetRotation(const ReepEngine::Vector3& rotation) {
    rotation_ = rotation;
    finalSpawnRotation_ = rotation_;
    UpdateObjectTransform();
}

void Enemy::SetFlightPose(const ReepEngine::Vector3& position, const ReepEngine::Vector3& forward, float pitch, float bank) {
    position_ = position;
    desiredForward_ = Normalize(forward, desiredForward_);
    rotation_ = MakeYawRotationFromForward(desiredForward_);
    rotation_.x = pitch;
    rotation_.z = bank;
    UpdateObjectTransform();
}

void Enemy::SetScale(const ReepEngine::Vector3& scale) {
    scale_ = scale;
    UpdateObjectTransform();
}

void Enemy::SetVelocity(const ReepEngine::Vector3& velocity) {
    velocity_ = velocity;
}

void Enemy::SetForward(const ReepEngine::Vector3& forward) {
    desiredForward_ = Normalize(forward, desiredForward_);
    rotation_ = MakeYawRotationFromForward(desiredForward_);
    finalSpawnRotation_ = rotation_;
    UpdateObjectTransform();
}

void Enemy::LookAt(const ReepEngine::Vector3& targetPosition) {
    SetForward(SubtractVector3(targetPosition, position_));
}

void Enemy::SetUseLightweightVisual(bool useLightweightVisual) {
    if (useLightweightVisual_ == useLightweightVisual) {
        return;
    }
    useLightweightVisual_ = useLightweightVisual;
    LoadModel();
}

void Enemy::SetModelPath(const std::string& modelPath) {
    modelPath_ = modelPath;
    LoadModel();
}

void Enemy::SetSpawnPresentationOptions(
    bool faceDownDuringSpawn, bool facePlayerOnComplete, bool resetRollOnActive, bool resetPitchOnActive,
    bool enableCollisionDuringSpawn, SpawnSpinAxisMode spinAxisMode, bool facePlayerDuringSpawn,
    float facePlayerStartT, float facePlayerEndT, float spinFadeStartT, float spinFadeEndT,
    bool alignAfterSpawn, float alignDuration, AlignSmoothType alignSmoothType, const ReepEngine::Vector3& lookTarget) {
    spawnFaceDownDuringSpawn_ = faceDownDuringSpawn;
    spawnFacePlayerOnComplete_ = facePlayerOnComplete;
    spawnResetRollOnActive_ = resetRollOnActive;
    spawnResetPitchOnActive_ = resetPitchOnActive;
    enableCollisionDuringSpawn_ = enableCollisionDuringSpawn;
    spawnSpinAxisMode_ = spinAxisMode;
    facePlayerDuringSpawn_ = facePlayerDuringSpawn;
    spawnFacePlayerStartT_ = std::clamp(facePlayerStartT, 0.0f, 1.0f);
    spawnFacePlayerEndT_ = std::clamp((std::max)(facePlayerEndT, spawnFacePlayerStartT_ + 0.01f), 0.0f, 1.0f);
    spawnSpinFadeStartT_ = std::clamp(spinFadeStartT, 0.0f, 1.0f);
    spawnSpinFadeEndT_ = std::clamp((std::max)(spinFadeEndT, spawnSpinFadeStartT_ + 0.01f), 0.0f, 1.0f);
    alignAfterSpawn_ = alignAfterSpawn;
    alignDuration_ = (std::max)(0.01f, alignDuration);
    alignSmoothType_ = alignSmoothType;
    spawnLookTarget_ = lookTarget;
}

void Enemy::StartSpawnAnimation(
    const ReepEngine::Vector3& targetPosition,
    float spawnHeight,
    float spawnDuration,
    float spawnSpinSpeedDegrees,
    float spawnAttackDelay) {
    StartSpawnAnimationFrom(
        AddVector3(targetPosition, { 0.0f, (std::max)(0.0f, spawnHeight), 0.0f }),
        targetPosition,
        spawnDuration,
        spawnSpinSpeedDegrees,
        spawnAttackDelay);
}

void Enemy::StartCarrierLaunch(const ReepEngine::Vector3& hatch, const ReepEngine::Vector3& formationPosition) {
    // ハッチから上へ発進する機体には通常編隊の急降下演出を使わない。
    spawnFaceDownDuringSpawn_ = false;
    alignAfterSpawn_ = false;
    enableCollisionDuringSpawn_ = false;
    StartSpawnAnimationFrom(hatch, formationPosition, .82f, 0.0f, 0.0f);
    carrierLaunch_ = true;
}

void Enemy::StartSpawnAnimationFrom(
    const ReepEngine::Vector3& startPosition,
    const ReepEngine::Vector3& targetPosition,
    float spawnDuration,
    float spawnSpinSpeedDegrees,
    float spawnAttackDelay) {
    carrierLaunch_ = false;
    spawnTargetPosition_ = targetPosition;
    spawnStartPosition_ = startPosition;
    spawnDuration_ = (std::max)(0.01f, spawnDuration);
    spawnAttackDelay_ = (std::max)(0.0f, spawnAttackDelay);
    spawnSpinSpeedRadians_ = spawnSpinSpeedDegrees * kPi / 180.0f;
    spawnElapsed_ = 0.0f;
    currentSpawnT_ = 0.0f;
    currentSpawnFacingWeight_ = 0.0f;
    currentSpinWeight_ = 1.0f;
    spawnSpinAngle_ = 0.0f;
    alignElapsed_ = 0.0f;
    currentAlignT_ = 0.0f;
    finalSpawnRotation_ = rotation_;
    activeFinalRotation_ = rotation_;
    alignStartRotation_ = rotation_;
    alignTargetRotation_ = ComputeFlightVisualRotation(rotation_);
    position_ = spawnStartPosition_;
    previousMotionPosition_ = position_;
    worldMotionVelocity_ = {};
    lifecycle_ = &LifecycleState::For(State::kSpawning);
    isActive_ = true;
    isDead_ = false;
    UpdateObjectTransform();
}

void Enemy::SetRearTurretShot(float delay) {
    rearTurretShot_ = true;
    nextShotTime_ = (std::max)(0.0f, delay);
}

float Enemy::GetRearTurretCharge() const {
    constexpr float kChargeSeconds = 0.40f;
    if (!rearTurretShot_ || !CanAttack() || nextShotTime_ < 0.0f) return 0.0f;
    return std::clamp(1.0f - nextShotTime_ / kChargeSeconds, 0.0f, 1.0f);
}

ReepEngine::Vector3 Enemy::GetShotOrigin() const {
    if (!rearTurretShot_) return position_;

    // B案の機体後方、胴体の下にある砲塔を弾と予告光の共通座標にする。
    ReepEngine::Vector3 muzzle = SubtractVector3(position_, ScaleVector3(desiredForward_, 0.72f * scale_.z));
    muzzle.y -= 0.48f * scale_.y;
    return muzzle;
}

bool Enemy::AdvanceShotTiming(float deltaTime, bool groupShotDue, float defaultInterval) {
    if (nextShotTime_ < 0.0f) {
        return !rearTurretShot_ && groupShotDue;
    }
    if (deltaTime <= 0.0f) return false;
    nextShotTime_ -= deltaTime;
    if (nextShotTime_ > 0.0f) return false;
    nextShotTime_ = rearTurretShot_ ? -1.0f : (shotInterval_ > 0.0f ? shotInterval_ : defaultInterval);
    return true;
}

void Enemy::Damage(int amount) {
    if (amount <= 0 || isDead_) {
        return;
    }

    hp_ = (std::max)(0, hp_ - amount);
    if (hp_ <= 0) {
        Kill();
    }
}

void Enemy::Kill() {
#ifdef USE_IMGUI
    debugOriginalHp_ = 0;
#endif
    isDead_ = true;
    isActive_ = false;
    lifecycle_ = &LifecycleState::For(State::kDead);
}

void Enemy::Revive(int hp) {
    hp_ = (std::max)(1, hp);
    isDead_ = false;
    isActive_ = true;
    lifecycle_ = &LifecycleState::For(State::kActive);
    previousMotionPosition_ = position_;
    worldMotionVelocity_ = {};
}

void Enemy::LoadModel() {
    useFallbackModel_ = false;
    resolvedModelPath_ = ReepEngine::resourcePath::ResolveModelPath(modelPath_);
    texturePath_.clear();
    model_ = nullptr;

    ReepEngine::ModelManager* modelManager = ReepEngine::ModelManager::GetInstance();
    if (useLightweightVisual_) {
        model_ = modelManager->CreateBox("EnemyLightweightBox");
        useFallbackModel_ = true;
        loadStatus_ = "Using lightweight enemy primitive.";
    } else if (!resolvedModelPath_.empty()) {
        model_ = LoadSharedFileModel(resolvedModelPath_, modelPath_ == kDefaultModelPath, texturePath_);
        if (model_) {
            loadStatus_ =
                !texturePath_.empty() && std::filesystem::path(texturePath_).filename() != "uvChecker.png"
                ? "Enemy model loaded."
                : "Enemy model loaded. Texture missing, using fallback texture.";
        }
    }

    if (!model_) {
        model_ = modelManager->CreateBox("EnemyFallbackBox");
        useFallbackModel_ = true;
        loadStatus_ = "Enemy model missing. Using fallback box.";
    }

    if (object_) {
        object_->SetModel(model_);
    }
}

void Enemy::UpdateObjectTransform() {
    if (!object_) {
        return;
    }

    object_->SetTranslate(position_);
    if (spawnFaceDownDuringSpawn_ && lifecycle_->UsesSpawnVisualRotation()) {
        visualModelRotation_ = rotation_;
    } else {
        visualModelRotation_ = ComputeFlightVisualRotation(rotation_);
    }
    object_->SetRotate(visualModelRotation_);
    object_->SetScale(scale_);
    object_->Update();
}

void Enemy::UpdateSpawnAnimation(float deltaTime) {
    spawnElapsed_ += deltaTime;
    currentSpawnT_ = std::clamp(spawnElapsed_ / spawnDuration_, 0.0f, 1.0f);
    const float moveT = EaseOutCubic(currentSpawnT_);
    const float horizontalT = carrierLaunch_ ? EaseOutCubic(Remap01(currentSpawnT_, .26f, 1.0f)) : moveT;
    position_ = LerpVector3(spawnStartPosition_, spawnTargetPosition_, horizontalT);
    position_.y = std::lerp(spawnStartPosition_.y, spawnTargetPosition_.y, moveT);
    const float arc = std::sin(SmoothStep(currentSpawnT_) * kPi) * (carrierLaunch_ ? 2.6f : spawnGlideArcHeight_);
    position_.y += arc;
    currentSpawnFacingWeight_ = facePlayerDuringSpawn_ ? SmoothStep(Remap01(currentSpawnT_, spawnFacePlayerStartT_, spawnFacePlayerEndT_)) : 0.0f;
    currentSpinWeight_ = 1.0f - SmoothStep(Remap01(currentSpawnT_, spawnSpinFadeStartT_, spawnSpinFadeEndT_));
    spawnSpinAngle_ += spawnSpinSpeedRadians_ * currentSpinWeight_ * deltaTime;

    if (currentSpawnT_ < 1.0f && spawnFaceDownDuringSpawn_) {
        const ReepEngine::Vector3 downRotation = MakeSpawnFacingDownVisualRotation(spawnSpinAngle_);
        const ReepEngine::Vector3 targetRotation = ComputeFlightVisualRotation(ComputePlayerFacingRotation());
        rotation_ = LerpEulerShortest(downRotation, targetRotation, currentSpawnFacingWeight_);
        spawnVisualRotation_ = rotation_;
    }
}

void Enemy::PrepareAlignment() {
    position_ = spawnTargetPosition_;
    activeFinalRotation_ = ComputePlayerFacingRotation();
    finalSpawnRotation_ = activeFinalRotation_;
    alignStartRotation_ = rotation_;
    alignTargetRotation_ = spawnFaceDownDuringSpawn_ ? ComputeFlightVisualRotation(activeFinalRotation_) : activeFinalRotation_;
    alignElapsed_ = 0.0f;
    currentAlignT_ = 0.0f;
}

void Enemy::UpdateAlignToPlayer(float deltaTime) {
    alignElapsed_ += deltaTime;
    const float rawT = std::clamp(alignElapsed_ / alignDuration_, 0.0f, 1.0f);
    currentAlignT_ = rawT;
    const float easedT = ApplyAlignCurve(rawT);
    rotation_ = LerpEulerShortest(alignStartRotation_, alignTargetRotation_, easedT);
    position_ = spawnTargetPosition_;
}

void Enemy::ApplySpawnCompleteFacing() {
    activeFinalRotation_ = ComputePlayerFacingRotation();
    rotation_ = activeFinalRotation_;
    desiredForward_ = Normalize({ std::sin(rotation_.y), 0.0f, std::cos(rotation_.y) }, desiredForward_);
    if (spawnResetPitchOnActive_) {
        rotation_.x = 0.0f;
    }
    if (spawnResetRollOnActive_) {
        rotation_.z = 0.0f;
    }
    finalSpawnRotation_ = rotation_;
    activeFinalRotation_ = rotation_;
    alignTargetRotation_ = spawnFaceDownDuringSpawn_ ? ComputeFlightVisualRotation(activeFinalRotation_) : activeFinalRotation_;
}

ReepEngine::Vector3 Enemy::MakeSpawnFacingDownVisualRotation(float spinAngle) const {
    if (spawnSpinAxisMode_ == SpawnSpinAxisMode::kAroundWorldY) {
        return { kPi * 0.5f, spinAngle, 0.0f };
    }

    // The fighter mesh is corrected for gameplay with a yaw offset. During entry we
    // use a direct visual rotation so the corrected model points downward and
    // spins around its nose instead of orbiting sideways.
    return { spinAngle, 0.0f, -kPi * 0.5f };
}

ReepEngine::Vector3 Enemy::ComputePlayerFacingRotation() const {
    ReepEngine::Vector3 forward = desiredForward_;
    if (spawnFacePlayerOnComplete_) {
        forward = SubtractVector3(spawnLookTarget_, position_);
    }
    forward.y = 0.0f;
    return MakeYawRotationFromForward(forward);
}

ReepEngine::Vector3 Enemy::ComputeFlightVisualRotation(const ReepEngine::Vector3& rotation) const {
    ReepEngine::Vector3 visualRotation = AddVector3(rotation, modelRotationOffset_);
    // B案の機首が逆を向かないよう、飛行姿勢にだけ180度の補正を加える。
    if (!useFallbackModel_ && modelPath_ == kDefaultModelPath) {
        visualRotation.y -= kPi;
    }
    return visualRotation;
}

float Enemy::ApplyAlignCurve(float t) const {
    switch (alignSmoothType_) {
    case AlignSmoothType::kLinear:
        return std::clamp(t, 0.0f, 1.0f);
    case AlignSmoothType::kEaseOut:
        return EaseOutCubic(t);
    case AlignSmoothType::kSmoothStep:
    default:
        return SmoothStep(t);
    }
}

