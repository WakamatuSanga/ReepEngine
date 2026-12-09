#include "CarrierMidbossController.h"
#include "CarrierCaptureSequence.h"

#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Game/Collision/PlayerEnemyBulletCollision.h"
#include "Engine/Game/RailShooter/EnemyWaveManager.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Effect/LockedWingSmokePass.h"
#include "Engine/Graphics/Model/Model.h"
#include "Engine/Graphics/Model/ModelManager.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Primitive/BeamBatchRenderer.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <string>
#include <vector>

namespace {
constexpr float kScale = 0.64f;
constexpr float kCatchDepth = 54.0f;
constexpr float kBattleApproachTime = 2.0f;
constexpr float kPatrolFirstShotTime = 3.1f;
constexpr float kPatrolCannonRecovery = 8.5f;
constexpr int kArmorHp = 100;
constexpr int kCaptureArmorHp = kArmorHp / 5;
constexpr int kSweepUnlockHp = 70;
constexpr int kHeavyBeamUnlockHp = 40;
constexpr float kCannonChargeTime = .85f;
constexpr int kBurstRounds = 10;
constexpr float kBurstWindup = 0.42f;
constexpr float kBurstInterval = 0.12f;
constexpr float kBurstSpeed = 38.0f;
constexpr float kHeavyBeamChargeTime = 1.55f;
constexpr float kHeavyBeamTime = 0.82f;
constexpr float kSweepChargeTime = 1.25f;
constexpr float kSweepTime = .62f;
constexpr float kSweepHalfWidth = 3.6f;
constexpr float kSweepWarningHalfHeight = .48f;
constexpr float kSweepEndScale = 1.09f;
constexpr float kSweepGlowHalfWidth = 0.30f;
constexpr float kSweepCoreHalfWidth = 0.065f;
constexpr float kShellSpeed = 32.0f;
constexpr float kEntranceYaw = 10.0f * std::numbers::pi_v<float> / 180.0f;
constexpr float kMaxSteeringBank = 9.0f * std::numbers::pi_v<float> / 180.0f;
constexpr ReepEngine::Vector3 kSternMuzzle{-0.30f, 2.91f, -15.60f};
constexpr char kModelFolder[] = "resources/midboss/carrier/";

struct Point {
    float time;
    float x;
    float y;
    float depth;
};

struct RouteSample {
    Point point;
    float lateralSpeed = 0.0f;
};

// 右へ去る前の潜行と、次の区間の雲下からの浮上を連続した座標でつなぐ。
constexpr Point kRevealRoute[]{
    {0.0f, -92.0f, -10.0f, 100.0f},
    {2.2f, -31.0f, -0.5f,  96.0f},
    {3.4f,  -5.0f,  1.5f,  91.0f},
    {6.8f,  -5.0f,  1.3f,  97.0f},
    {9.4f,  25.0f, -7.0f, 104.0f},
    {12.2f, 76.0f, -31.0f, 110.0f},
};
constexpr Point kCloudLoopRoute[]{
    {0.0f, 76.0f, -31.0f, 110.0f},
    {2.2f, 14.0f, -33.0f, 105.0f},
    {4.1f, 10.0f,  -0.2f, 93.0f},
    {6.5f,  4.5f,   0.5f, 94.0f},
    {8.1f,  6.0f,  -0.2f, 94.0f},
    {10.9f, 66.0f, -29.0f, 103.0f},
    {13.4f, -9.0f, -33.0f, 98.0f},
};
constexpr Point kPatrolCenter{0.0f, -6.0f, 1.1f, 96.0f};
constexpr Point kCombatPosition{0.0f, 1.5f, 0.4f, kCatchDepth};
constexpr Point kPatrolEntryRoute[]{
    {0.0f,  -9.0f, -33.0f, 98.0f},
    {3.3f,  -7.0f,   0.0f, 87.0f},
    {6.7f,  -4.0f,   0.7f, 90.0f},
    {10.2f, kPatrolCenter.x, kPatrolCenter.y, kPatrolCenter.depth},
};

struct Door {
    const char* model;
    ReepEngine::Vector3 pivot;
    float direction;
};
constexpr Door kDoors[]{
    {"CarrierHatch01Port.obj",      { 2.680f, 2.752f,  4.930f}, -1.0f},
    {"CarrierHatch01Starboard.obj", {-2.680f, 2.752f,  4.930f},  1.0f},
    {"CarrierHatch02Port.obj",      {-0.735f, 2.642f, -2.100f}, -1.0f},
    {"CarrierHatch02Starboard.obj", {-5.565f, 2.642f, -2.100f},  1.0f},
    {"CarrierHatch03Port.obj",      { 5.565f, 2.642f, -2.100f}, -1.0f},
    {"CarrierHatch03Starboard.obj", { 0.735f, 2.642f, -2.100f},  1.0f},
};
constexpr ReepEngine::Vector3 kHatchCenters[]{{0, 2.73f, 4.93f}, {-3.15f, 2.62f, -2.10f}, {3.15f, 2.62f, -2.10f}};
struct Launch {
    float time;
    std::size_t hatch;
    ReepEngine::Vector2 lane;
    float approachDepth;
};
// 発艦の間隔とレーンを分け、砲弾が来る時間と画面の一か所に重ねない。
constexpr Launch kRevealLaunches[]{
    {3.75f, 0, {-.68f, .06f}, 23.0f},
    {4.27f, 0, {-.36f, .18f}, 26.0f},
    {5.55f, 2, { .34f, .41f}, 24.0f},
    {6.15f, 2, { .70f, .26f}, 28.0f},
};
constexpr Launch kCloudLoopLaunches[]{
    {7.00f, 2, { .62f, .39f}, 25.0f},
    {7.58f, 2, { .32f, .16f}, 28.0f},
};
constexpr Launch kPatrolEntryLaunches[]{
    {4.05f, 1, {-.58f, .40f}, 25.0f},
    {4.65f, 1, { .54f, .12f}, 27.0f},
};

ReepEngine::Vector3 Add(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
ReepEngine::Vector3 Subtract(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
ReepEngine::Vector3 Scale(const ReepEngine::Vector3& a, float scale) {
    return {a.x * scale, a.y * scale, a.z * scale};
}
float Dot(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

ReepEngine::Vector3 Unit(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
    const float lengthSquared = Dot(value, value);
    return lengthSquared > 0.000001f ? Scale(value, 1.0f / std::sqrt(lengthSquared)) : fallback;
}

float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// レール前方に距離を保ち、通常敵と同じ画面内でゆっくり上下左右に漂う。
RouteSample SamplePatrol(float age) {
    constexpr float kLateralRate = .34f;
    constexpr float kLateralAmplitude = 7.0f;
    auto point = kPatrolCenter;
    point.x += kLateralAmplitude * (1.0f - std::cos(age * kLateralRate));
    point.y += .85f * (1.0f - std::cos(age * .77f));
    point.depth += 3.6f * (1.0f - std::cos(age * .24f));
    return {point, kLateralAmplitude * kLateralRate * std::sin(age * kLateralRate)};
}

RouteSample Sample(const std::span<const Point>& route, float age) {
    for (std::size_t i = 1; i < route.size(); ++i) {
        const Point& from = route[i - 1];
        const Point& to = route[i];
        if (age <= to.time) {
            const float duration = to.time - from.time;
            const float t = std::clamp((age - from.time) / duration, 0.0f, 1.0f);
            const float eased = Smooth(t);
            const float lateralSpeed = (to.x - from.x) / duration * 6.0f * t * (1.0f - t);
            return {{age, std::lerp(from.x, to.x, eased), std::lerp(from.y, to.y, eased),
                std::lerp(from.depth, to.depth, eased)}, lateralSpeed};
        }
    }
    return {route.back()};
}

std::unique_ptr<ReepEngine::Object3d> MakeAircraftPart(ReepEngine::Object3dCommon& common, ReepEngine::Camera& camera, const char* file, ReepEngine::Model*& partModel) {
    auto& models = *ReepEngine::ModelManager::GetInstance();
    const std::string path = std::string(kModelFolder) + file;
    models.LoadModel(path);
    auto* model = models.FindModel(path);
    if (!model || model->GetVertexCount() == 0 || !model->HasMaterial()) return {};
    auto part = std::make_unique<ReepEngine::Object3d>();
    part->Initialize(&common);
    if (!part->IsValid()) return {};
    part->SetCamera(&camera);
    part->SetModel(model);
    partModel = model;
    part->SetEnvironmentMapEnabled(false);
    return part;
}
} // namespace

struct CarrierMidbossController::ChasePass {
    std::span<const Point> route;
    std::span<const Launch> launches;
    float cannonTime;
    Phase next;
};

const CarrierMidbossController::ChasePass* CarrierMidbossController::GetChasePass() const {
    static constexpr ChasePass kReveal{kRevealRoute, kRevealLaunches, -1.0f, Phase::kCloudLoop};
    static constexpr ChasePass kLoop{kCloudLoopRoute, kCloudLoopLaunches, 4.15f, Phase::kPatrolEntry};
    static constexpr ChasePass kPatrolEntry{kPatrolEntryRoute, kPatrolEntryLaunches, 7.55f, Phase::kPatrol};
    switch (phase_) {
    case Phase::kReveal: return &kReveal;
    case Phase::kCloudLoop: return &kLoop;
    case Phase::kPatrolEntry: return &kPatrolEntry;
    default: return nullptr;
    }
}

CarrierMidbossController::CarrierMidbossController() = default;
CarrierMidbossController::~CarrierMidbossController() = default;

bool CarrierMidbossController::Initialize(ReepEngine::Object3dCommon& objects, ReepEngine::DirectXCommon& dx, ReepEngine::SrvManager& srv, ReepEngine::Camera& camera, ReepEngine::SpriteCommon& sprites,
    RailShooterCameraRig& rail, EnemyWaveManager& waves, EnemyBulletManager& enemyBullets,
    PlayerBulletManager& playerBullets, CombatEffectController& effects, const Player& player,
    PlayerEnemyBulletCollision& playerCollision) {
    objects_ = &objects;
    camera_ = &camera;
    rail_ = &rail;
    waves_ = &waves;
    enemyBullets_ = &enemyBullets;
    playerBullets_ = &playerBullets;
    effects_ = &effects;
    player_ = &player;
    playerCollision_ = &playerCollision;
    hull_ = MakeAircraftPart(objects, camera, "VerticalLaunchCarrierHull.obj", hullModel_);
    if (!hull_) return false;
    for (std::size_t i = 0; i < hatches_.size(); ++i) {
        hatches_[i] = MakeAircraftPart(objects, camera, kDoors[i].model, hatchModels_[i]);
        if (!hatches_[i]) return false;
    }
    attackRenderer_ = std::make_unique<ReepEngine::BeamBatchRenderer>();
    if (!attackRenderer_->Initialize(&dx, true, true, 36)) return false;
    launchSmoke_ = std::make_unique<ReepEngine::LockedWingSmokePass>(dx, srv, ReepEngine::LockedWingSmokePass::Style::kBurst);
    muzzleFlame_ = std::make_unique<ReepEngine::LockedWingSmokePass>(dx, srv, ReepEngine::LockedWingSmokePass::Style::kFlameBurst);
    capture_ = std::make_unique<CarrierCaptureSequence>();
    if (!capture_->Initialize(objects, dx, srv, camera, sprites, *hullModel_, kScale)) return false;
    prepared_ = true;
    Reset();
    return true;
}

void CarrierMidbossController::Reset() {
    SetRailHold(false);
    SetPhase(Phase::kWaiting);
    waveRevision_ = 0;
    // ステージの初期化時に、装甲と母艦の飛行・演出状態を戻す。
    patrolTimeAtBattleStart_ = 0.0f;
    nextLaunch_ = 0;
    hp_ = kArmorHp;
    visible_ = false;
    hullOpacity_ = 0.0f;
    heavyRightHalf_ = false;
    if (launchSmoke_) launchSmoke_->Reset();
    if (muzzleFlame_) muzzleFlame_->Reset();
    if (capture_) capture_->Reset();
}

void CarrierMidbossController::SetPhase(Phase phase) {
    phase_ = phase;
    phaseTime_ = 0.0f;
    nextLaunch_ = 0;
    if (const auto* pass = GetChasePass()) {
        nextAttackTime_ = pass->cannonTime;
    } else if (phase == Phase::kPatrol) {
        nextAttackTime_ = kPatrolFirstShotTime;
    } else {
        nextAttackTime_ = phase == Phase::kCombat ? 1.0f : -1.0f;
    }
    burstRounds_ = 0;
    attack_ = Attack::kNone;
    lastAttack_ = Attack::kNone;
    lastBeam_ = Attack::kNone;
    attackCue_ = AttackCue::kNone;
    beamHit_ = false;
    if (phase == Phase::kCombat) SetRailHold(true);
    if (phase == Phase::kFinished) {
        visible_ = false;
        SetRailHold(false);
    }
}

void CarrierMidbossController::SetRailHold(bool hold) {
    if (!rail_ || hold == railHeld_) return;
    // カメラの画角はそのまま、交戦中のレール進行だけを一時停止する。
    if (hold) savedRailMultiplier_ = rail_->GetExternalEncounterRailSpeedMultiplier();
    rail_->SetExternalEncounterRailSpeedMultiplier(hold ? 0.0f : savedRailMultiplier_);
    railHeld_ = hold;
}

std::string_view CarrierMidbossController::GetHeldWaveId() const {
    if (!prepared_) return {};
    // WARNING終了フレームに公開される本戦を、公開前から完了保留にする。
    const bool battle = waves_->IsCurrentWave(kBattleWaveId) || waves_->IsWaitingForStartWarning(kBattleWaveId);
    const std::string_view waveId = battle ? kBattleWaveId : kWaveId;
    const auto releasePhase = battle ? Phase::kFinished : Phase::kPatrol;
    if (phase_ == releasePhase && waves_->IsCurrentWave(waveId) &&
        waveRevision_ == waves_->GetCurrentWaveRevision()) return {};
    return waveId;
}

float CarrierMidbossController::GetHealthDisplayRate() const {
    const bool thresholdShot = IsCaptureActive() && !capture_->IsEmergenceDue() && capture_->ShowsAircraft();
    return phase_ == Phase::kCombat || thresholdShot ? static_cast<float>(hp_) / kArmorHp : -1.0f;
}

bool CarrierMidbossController::IsCaptureActive() const { return phase_ == Phase::kCapture; }
bool CarrierMidbossController::IsCaptureLetterboxActive() const {
    return IsCaptureActive() && capture_->IsLetterboxActive();
}

void CarrierMidbossController::DrawCaptureLetterbox() const {
    if (IsCaptureLetterboxActive()) capture_->DrawLetterbox();
}
bool CarrierMidbossController::ShowsCaptureAircraft() const { return !IsCaptureActive() || capture_->ShowsAircraft(); }
bool CarrierMidbossController::IsCaptureEmergenceDue() const { return IsCaptureActive() && capture_->IsEmergenceDue(); }

ReepEngine::Vector3 CarrierMidbossController::GetCaptureEmergenceOrigin() const { return capture_->GetEmergenceOrigin(); }

bool CarrierMidbossController::GetCaptureCloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const {
    return IsCaptureActive() && capture_->GetCloudOpening(centerRadius, directionStrength);
}

void CarrierMidbossController::AdvanceCapture(float deltaTime) {
    if (IsCaptureActive()) capture_->Advance(deltaTime);
}

void CarrierMidbossController::UpdateCaptureVisuals(const ReepEngine::Camera* followCamera) {
    if (!IsCaptureActive()) return;
    capture_->Update(followCamera);
    visible_ = capture_->HasIntactHull();
    if (visible_) {
        position_ = capture_->GetHullPosition();
        hullRotation_ = capture_->GetHullRotation();
        hull_->SetTransform({{kScale,kScale,kScale},ReepEngine::matrixMath::ExtractEulerXYZ(hullRotation_),position_});
        hull_->Update();
        UpdateHatches();
    }
    if (capture_->IsFinished()) SetPhase(Phase::kFinished);
}

void CarrierMidbossController::ReleaseRailForKrakenChase() {
    if (IsCaptureActive()) SetRailHold(false);
}

void CarrierMidbossController::Update(float deltaTime, bool gameplayActive) {
    if (!prepared_ || IsCaptureActive()) return;
    const float dt = std::clamp(deltaTime, 0.0f, 0.1f);
    const bool pursuit = waves_->IsCurrentWave(kWaveId);
    const bool battle = waves_->IsCurrentWave(kBattleWaveId);
    const bool battleWarning = waves_->IsWaitingForStartWarning(kBattleWaveId);
    const bool fighterWave = waves_->IsCurrentWave("wave_002") || waves_->IsCurrentWave("wave_003");
    const auto revision = waves_->GetCurrentWaveRevision();
    // 次ウェーブを待つ間にも、遠方にいる同じ母艦の位置を連続させる。
    const bool betweenWaves = phase_ == Phase::kPatrol && revision != 0 && waves_->GetCurrentWaveId().empty();
    const bool patrol = fighterWave || battleWarning || betweenWaves;
    if (phase_ == Phase::kFinished && ((!pursuit && !battle && !fighterWave) || waveRevision_ == revision)) {
        return;
    }
    if (!pursuit && !battle && !patrol) {
        if (phase_ != Phase::kWaiting) Reset();
        return;
    }
    if (!gameplayActive || !rail_->GetProjectileRailFrame().valid) return;
    if (pursuit && waveRevision_ != revision) {
        Reset();
        waveRevision_ = revision;
        SetPhase(Phase::kReveal);
    } else if (battle && waveRevision_ != revision) {
        // WARNINGの直前まで漂っていた船体位置から、傷や煙の状態を引き継いで接近する。
        if (phase_ == Phase::kPatrol) patrolTimeAtBattleStart_ = phaseTime_;
        else Reset();
        waveRevision_ = revision;
        SetPhase(Phase::kBattleApproach);
    } else if (!pursuit && !battle && phase_ != Phase::kPatrol) {
        Reset();
        SetPhase(Phase::kPatrol);
    }
    phaseTime_ += dt;
    if (const auto* pass = GetChasePass(); pass && phaseTime_ >= pass->route.back().time) {
        const float remainder = phaseTime_ - pass->route.back().time;
        SetPhase(pass->next);
        phaseTime_ = remainder;
    } else if (phase_ == Phase::kBattleApproach && phaseTime_ >= kBattleApproachTime) {
        const float remainder = phaseTime_ - kBattleApproachTime;
        SetPhase(Phase::kCombat);
        phaseTime_ = remainder;
    }
    UpdatePose();
    UpdateHatches();
    if (GetChasePass()) {
        UpdateLaunches();
        UpdateAttack(dt);
    } else if (phase_ == Phase::kCombat || (phase_ == Phase::kPatrol && fighterWave && !battleWarning)) {
        UpdateAttack(dt);
    }
    UpdateHullHits();
    if (visible_) launchSmoke_->Update(dt);
    else launchSmoke_->Reset();
    muzzleFlame_->Update(dt);
}

void CarrierMidbossController::UpdatePose() {
    const auto railFrame = rail_->GetProjectileRailFrame();
    RouteSample sample{kCombatPosition};
    auto& point = sample.point;
    if (const auto* pass = GetChasePass()) {
        sample = Sample(pass->route, phaseTime_);
    } else if (phase_ == Phase::kPatrol) {
        sample = SamplePatrol(phaseTime_);
    } else if (phase_ == Phase::kBattleApproach) {
        const auto patrol = SamplePatrol(patrolTimeAtBattleStart_ + phaseTime_);
        const float fraction = phaseTime_ / kBattleApproachTime;
        const float blend = Smooth(fraction);
        point.x = std::lerp(patrol.point.x, point.x, blend);
        point.y = std::lerp(patrol.point.y, point.y, blend);
        point.depth = std::lerp(patrol.point.depth, point.depth, blend);
        sample.lateralSpeed = (1.0f - blend) * patrol.lateralSpeed +
            (kCombatPosition.x - patrol.point.x) * 6.0f * fraction * (1.0f - fraction) / kBattleApproachTime;
    } else if (phase_ == Phase::kCombat) {
        point.y += std::sin(phaseTime_ * 1.2f) * .20f;
    } else {
        return;
    }
    depth_ = point.depth;
    // 雲による遮蔽にフェードを重ね、完全に潜ってから描画を止める。
    hullOpacity_ = Smooth((point.y + 25.0f) / 16.0f);
    visible_ = hullOpacity_ > .0001f;
    position_ = Add(railFrame.position, Add(Scale(railFrame.right, point.x),
        Add(Scale(railFrame.up, point.y), Scale(railFrame.forward, point.depth))));
    // 艦首はレール前方へ向けたまま横移動し、登場時のわずかな斜め向きだけを戻す。
    const float entranceYaw = phase_ == Phase::kReveal
        ? kEntranceYaw * (1.0f - Smooth((phaseTime_ - .95f) / 1.5f))
        : 0.0f;
    const float yaw = std::atan2(railFrame.forward.x, railFrame.forward.z) + entranceYaw;
    // 横移動の速さに合わせて艦首を軸に傾け、横移動が止まると水平へ戻す。
    const float bank = -kMaxSteeringBank * std::tanh(sample.lateralSpeed / 10.0f);
    hullRotation_ = ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::MakeRotateZ(bank), ReepEngine::matrixMath::MakeRotateY(yaw));
    const ReepEngine::Vector3 rotation = ReepEngine::matrixMath::ExtractEulerXYZ(hullRotation_);
    hull_->SetTransform({{kScale, kScale, kScale}, rotation, position_});
    hull_->Update();
}

ReepEngine::Vector3 CarrierMidbossController::HullPoint(const ReepEngine::Vector3& local) const {
    return Add(position_, Scale({
        local.x * hullRotation_.m[0][0] + local.y * hullRotation_.m[1][0] + local.z * hullRotation_.m[2][0],
        local.x * hullRotation_.m[0][1] + local.y * hullRotation_.m[1][1] + local.z * hullRotation_.m[2][1],
        local.x * hullRotation_.m[0][2] + local.y * hullRotation_.m[1][2] + local.z * hullRotation_.m[2][2]}, kScale));
}

void CarrierMidbossController::UpdateHatches() {
    const auto* pass = GetChasePass();
    for (std::size_t i = 0; i < hatches_.size(); ++i) {
        const auto& door = kDoors[i];
        const auto cell = i / 2;
        float firstLaunch = 0.0f;
        float lastLaunch = 0.0f;
        if (pass) {
            for (const auto& launch : pass->launches) {
                if (launch.hatch != cell) continue;
                if (firstLaunch == 0.0f) firstLaunch = launch.time;
                lastLaunch = launch.time;
            }
        }
        const float open = firstLaunch > 0.0f ? Smooth((phaseTime_ - firstLaunch + .66f) / .52f) : 0.0f;
        const float close = Smooth((phaseTime_ - lastLaunch - .18f) / .62f);
        const float angle = 1.85f * door.direction * open * (1.0f - close);
        const auto rotation = ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::MakeRotateZ(angle), hullRotation_);
        hatches_[i]->SetTransform({{kScale, kScale, kScale}, ReepEngine::matrixMath::ExtractEulerXYZ(rotation), HullPoint(door.pivot)});
        hatches_[i]->Update();
    }
}

void CarrierMidbossController::UpdateLaunches() {
    const auto* pass = GetChasePass();
    if (!pass) return;
    while (nextLaunch_ < pass->launches.size() && phaseTime_ >= pass->launches[nextLaunch_].time) {
        const auto& launch = pass->launches[nextLaunch_++];
        if (hullOpacity_ < .80f) continue;

        const auto hatch = HullPoint(kHatchCenters[launch.hatch]);
        const float targetDepth = depth_ - 2.0f + (launch.approachDepth - 22.0f) * .4f;
        if (waves_->LaunchFormationEnemy(hatch, launch.lane, targetDepth, launch.approachDepth)) {
            launchSmoke_->EmitBurst(hatch, 1.25f);
        }
    }
}

ReepEngine::Vector3 CarrierMidbossController::ResolveCannonTarget(const ReepEngine::Vector3& muzzle) const {
    const auto frame = rail_->GetProjectileRailFrame();
    if (!frame.running) return cannonTarget_;
    const float speed = rail_->GetEffectiveRailSpeed();
    const auto movedTarget = Add(cannonTarget_, Scale(frame.forward, frame.railDistance - cannonAimRailDistance_));
    const auto delta = Subtract(movedTarget, muzzle);
    const float travelTime = std::sqrt(Dot(delta, delta)) / (kShellSpeed + speed);
    return Add(movedTarget, Scale(frame.forward, speed * travelTime));
}

CarrierMidbossController::Attack CarrierMidbossController::SelectCombatAttack() const {
    // 装甲が減るほど攻撃を解禁する。ビームの間には連射と回避後の間を必ず置く。
    if (lastAttack_ != Attack::kBurst || hp_ > kSweepUnlockHp) return Attack::kBurst;
    if (hp_ <= kHeavyBeamUnlockHp && lastBeam_ != Attack::kHeavyBeam) return Attack::kHeavyBeam;
    return Attack::kSweep;
}

void CarrierMidbossController::BeginAttack(Attack attack, const ReepEngine::Vector3& muzzle) {
    attack_ = attack;
    cannonTarget_ = player_->GetWorldPosition();
    const auto frame = rail_->GetProjectileRailFrame();
    cannonAimRailDistance_ = frame.railDistance;
    cueOrigin_ = muzzle;
    beamHit_ = false;
    burstRounds_ = 0;
    if (attack == Attack::kSweep) CaptureSweepWarning(frame.up);
    if (attack == Attack::kHeavyBeam) CaptureHeavyBeam(muzzle);
}

void CarrierMidbossController::FinishAttack(float recovery) {
    lastAttack_ = attack_;
    if (attack_ == Attack::kSweep || attack_ == Attack::kHeavyBeam) lastBeam_ = attack_;
    attack_ = Attack::kNone;
    nextAttackTime_ = recovery > 0.0f ? phaseTime_ + recovery : -1.0f;
}

void CarrierMidbossController::UpdateAttack(float deltaTime) {
    const bool wasSweeping = attackCue_ == AttackCue::kSweepBeam;
    attackCue_ = AttackCue::kNone;
    if (nextAttackTime_ < 0.0f || phaseTime_ < nextAttackTime_ || hullOpacity_ < .75f) return;

    const auto muzzle = HullPoint(kSternMuzzle);
    if (attack_ == Attack::kNone) {
        BeginAttack(phase_ == Phase::kCombat ? SelectCombatAttack() : Attack::kPursuitCannon, muzzle);
    }
    const float age = phaseTime_ - nextAttackTime_;
    switch (attack_) {
    case Attack::kPursuitCannon:
        if (age < kCannonChargeTime) return;
        FireCannon(muzzle, ResolveCannonTarget(muzzle), attack_);
        FinishAttack(phase_ == Phase::kPatrol ? kPatrolCannonRecovery : 0.0f);
        break;
    case Attack::kBurst:
        UpdateBurst(age);
        if (burstRounds_ >= kBurstRounds) FinishAttack(1.55f);
        break;
    case Attack::kSweep:
        if (age < kSweepChargeTime) {
            cueOrigin_ = muzzle;
            attackCue_ = AttackCue::kSweepAim;
            return;
        }
        UpdateSweep(muzzle, age - kSweepChargeTime, deltaTime, wasSweeping);
        if (age >= kSweepChargeTime + kSweepTime) FinishAttack(1.45f);
        break;
    case Attack::kHeavyBeam:
        if (age < kHeavyBeamChargeTime) {
            attackCue_ = AttackCue::kHeavyAim;
            return;
        }
        UpdateHeavyBeam(age - kHeavyBeamChargeTime, deltaTime);
        if (age >= kHeavyBeamChargeTime + kHeavyBeamTime) FinishAttack(1.70f);
        break;
    case Attack::kNone:
        break;
    }
}

void CarrierMidbossController::UpdateBurst(float age) {
    while (burstRounds_ < kBurstRounds && age >= kBurstWindup + kBurstInterval * burstRounds_) {
        // 左右の発射点を交互に使い、発射時の自機位置に狙いを定める。
        const float gunOffset = burstRounds_ % 2 == 0 ? -.78f : .78f;
        const auto muzzle = HullPoint(Add(kSternMuzzle, {gunOffset, 0, 0}));
        FireCannon(muzzle, player_->GetWorldPosition(), Attack::kBurst);
        ++burstRounds_;
    }
}

void CarrierMidbossController::FireCannon(const ReepEngine::Vector3& muzzle, const ReepEngine::Vector3& target, Attack attack) {
    const auto delta = Subtract(target, muzzle);
    const float length = std::sqrt(Dot(delta, delta));
    if (length <= .001f) return;
    const auto direction = Scale(delta, 1.0f / length);
    const bool burst = attack == Attack::kBurst;
    const auto velocity = Scale(direction, burst ? kBurstSpeed : kShellSpeed);
    const auto shape = burst ? EnemyBulletManager::HitShape::kBodyBox : EnemyBulletManager::HitShape::kSphere;
    auto* bullet = enemyBullets_->SpawnBullet(muzzle, velocity, shape);
    if (!bullet) return;
    if (!burst) {
        bullet->SetRadius(.34f);
        bullet->SetScale({.58f, .58f, .58f});
    }
    enemyBullets_->RecordProjectileShot(muzzle, target, direction, velocity);
    // 連射の小さな炎は二発ごとに出し、発射点が煙で隠れるのを防ぐ。
    if (!burst || burstRounds_ % 2 == 0) {
        muzzleFlame_->EmitBurst(Add(muzzle, Scale(direction, .52f)), burst ? .46f : .70f);
    }
}

void CarrierMidbossController::CaptureSweepWarning(const ReepEngine::Vector3& up) {
    // 触手の横薙ぎと同じ赤い帯を、自機を狙った高さで画面の左右端まで表示する。
    float warningHalfHeight = kSweepWarningHalfHeight;
    if (player_->UsesGameplayViewport()) {
        const float depth = player_->GetGameplayReferenceDistance();
        const auto top = player_->GetGameplayViewportPoint({0.0f, 1.0f}, depth);
        const auto bottom = player_->GetGameplayViewportPoint({0.0f, -1.0f}, depth);
        warningHalfHeight = (std::min)(warningHalfHeight, .26f * std::abs(Dot(Subtract(top, bottom), up)));
    }
    const auto halfHeight = Scale(up, warningHalfHeight);
    const auto& projection = camera_->GetViewProjectionMatrix();
    if (!ReepEngine::BeamBatchRenderer::TryProjectWarningEdge(projection, Add(cannonTarget_, halfHeight),
        sweepWarningTop_.x, sweepWarningTop_.y) ||
        !ReepEngine::BeamBatchRenderer::TryProjectWarningEdge(projection, Subtract(cannonTarget_, halfHeight),
        sweepWarningBottom_.x, sweepWarningBottom_.y)) {
        sweepWarningTop_ = {};
        sweepWarningBottom_ = {};
    }
}

void CarrierMidbossController::UpdateSweep(const ReepEngine::Vector3& muzzle, float elapsed, float deltaTime, bool wasFiring) {
    if (deltaTime <= 0.0f) {
        if (wasFiring && elapsed < kSweepTime) attackCue_ = AttackCue::kSweepBeam;
        return;
    }
    const float previousAge = elapsed - deltaTime;
    const float liveStart = std::clamp(-previousAge / deltaTime, 0.0f, 1.0f);
    const float liveEnd = std::clamp((kSweepTime - previousAge) / deltaTime, 0.0f, 1.0f);
    if (liveEnd <= liveStart) return;

    const auto frame = rail_->GetProjectileRailFrame();
    const auto& view = camera_->GetViewWorldMatrix();
    const ReepEngine::Vector3 viewForward{view.m[2][0], view.m[2][1], view.m[2][2]};
    const ReepEngine::Vector3 previousMuzzle = cueOrigin_;
    const auto beamAt = [&](float fraction) {
        const auto origin = Add(previousMuzzle, Scale(Subtract(muzzle, previousMuzzle), fraction));
        const float t = std::clamp((previousAge + deltaTime * fraction) / kSweepTime, 0.0f, 1.0f);
        const auto target = Add(cannonTarget_, Scale(frame.right, std::lerp(-kSweepHalfWidth, kSweepHalfWidth, t)));
        const auto ray = Subtract(target, origin);
        const float length = std::sqrt(Dot(ray, ray));
        const ReepEngine::Vector3 direction = length > 0.0001f ? Scale(ray, 1.0f / length) : Scale(frame.forward, -1.0f);
        auto side = ReepEngine::matrixMath::Cross(direction, viewForward);
        if (Dot(side, side) < 0.000001f) side = ReepEngine::matrixMath::Cross(frame.up, direction);
        side = Scale(side, 1.0f / std::sqrt(Dot(side, side)));
        // 四角断面の軸の符号を揃え、カメラ正面を通っても補間中に一回転しないようにする。
        if (wasFiring && Dot(side, sweepBox_.axis[0]) < 0.0f) side = Scale(side, -1.0f);
        const float halfLength = 0.5f * length * kSweepEndScale;
        return ReepEngine::ProjectileHitBox{Add(origin, Scale(direction, halfLength)),
            {kSweepCoreHalfWidth, kSweepCoreHalfWidth, halfLength},
            {side, ReepEngine::matrixMath::Cross(direction, side), direction}};
    };
    const auto first = wasFiring ? sweepBox_ : beamAt(liveStart);
    sweepBox_ = beamAt(liveEnd);
    cueOrigin_ = Add(previousMuzzle, Scale(Subtract(muzzle, previousMuzzle), liveEnd));
    attackCue_ = AttackCue::kSweepBeam;

    // 自機3箱と現在通過した芯のみを照合。成功した照射は次の攻撃まで追加ダメージを出さない。
    if (playerCollision_->TryDamageFromCarrierBeam(first, sweepBox_, liveStart, liveEnd, !beamHit_)) {
        beamHit_ = true;
    }
}

void CarrierMidbossController::CaptureHeavyBeam(const ReepEngine::Vector3& muzzle) {
    const float playerX = player_->GetGameplayViewportNdc().x;
    if (std::abs(playerX) > .025f) heavyRightHalf_ = playerX > 0.0f;
    else heavyRightHalf_ = !heavyRightHalf_;

    const auto frame = rail_->GetProjectileRailFrame();
    const float depth = player_->GetGameplayReferenceDistance();
    const float side = heavyRightHalf_ ? 1.0f : -1.0f;
    const auto target = player_->GetGameplayViewportPoint({.5f * side, 0.0f}, depth);
    const auto halfEdge = player_->GetGameplayViewportPoint({side, 0.0f}, depth);
    const auto top = player_->GetGameplayViewportPoint({.5f * side, 1.0f}, depth);
    const auto sideDelta = Subtract(halfEdge, target);
    const auto upDelta = Subtract(top, target);
    const auto ray = Subtract(target, muzzle);
    const auto direction = Unit(ray, Scale(frame.forward, -1.0f));
    const auto right = Unit(Subtract(frame.right, Scale(direction, Dot(frame.right, direction))), frame.right);
    const auto up = ReepEngine::matrixMath::Cross(direction, right);
    const float halfLength = 0.5f * std::sqrt(Dot(ray, ray)) * kSweepEndScale;
    // 予告時点の位置と向きを最後まで保持する。中央線側に回避の余白を残す。
    heavyBeamBox_ = {Add(muzzle, Scale(direction, halfLength)),
        {.91f * std::sqrt(Dot(sideDelta, sideDelta)), .94f * std::sqrt(Dot(upDelta, upDelta)), halfLength},
        {right, up, direction}};
}

void CarrierMidbossController::UpdateHeavyBeam(float age, float deltaTime) {
    if (deltaTime <= 0.0f) {
        if (age < kHeavyBeamTime) attackCue_ = AttackCue::kHeavyBeam;
        return;
    }
    const float previousAge = age - deltaTime;
    const float liveStart = std::clamp(-previousAge / deltaTime, 0.0f, 1.0f);
    const float liveEnd = std::clamp((kHeavyBeamTime - previousAge) / deltaTime, 0.0f, 1.0f);
    if (liveEnd <= liveStart) return;
    attackCue_ = AttackCue::kHeavyBeam;
    if (playerCollision_->TryDamageFromCarrierBeam(heavyBeamBox_, heavyBeamBox_, liveStart, liveEnd, !beamHit_)) {
        beamHit_ = true;
    }
}

void CarrierMidbossController::DrawHeavyBeam() const {
    constexpr unsigned kFaces[][4]{{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 4, 6, 2},
        {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}};
    std::vector<ReepEngine::BeamBatchRenderer::Vertex> vertices;
    vertices.reserve(36);
    for (const auto& face : kFaces) {
        const auto vertex = [&](unsigned index) {
            const ReepEngine::Vector2 uv{(index & 4) ? 1.0f : 0.0f, (index & 2) ? 1.0f : 0.0f};
            return ReepEngine::BeamBatchRenderer::Vertex{heavyBeamBox_.GetCorner(index), uv};
        };
        vertices.insert(vertices.end(), {vertex(face[0]), vertex(face[1]), vertex(face[2]),
            vertex(face[0]), vertex(face[2]), vertex(face[3])});
    }
    const ReepEngine::Vector4 tint{.48f, .12f, .90f, 1.0f};
    attackRenderer_->Draw(vertices, camera_, 1.32f, .46f, 0.0f, 2.5f, .3f, phaseTime_,
        ReepEngine::BeamBatchRenderer::kCarrierHeavyBeamMode, 0.0f, &tint);
}

void CarrierMidbossController::DrawAttackCue() const {
    if (attackCue_ == AttackCue::kSweepAim) {
        attackRenderer_->DrawSweepWarningBand(*camera_, sweepWarningTop_, sweepWarningBottom_,
            phaseTime_ - nextAttackTime_, kSweepChargeTime);
        return;
    }
    if (attackCue_ == AttackCue::kHeavyAim) {
        attackRenderer_->DrawHalfScreenWarning(*camera_, heavyRightHalf_, phaseTime_ - nextAttackTime_, kHeavyBeamChargeTime);
        return;
    }
    if (attackCue_ == AttackCue::kHeavyBeam) {
        DrawHeavyBeam();
        return;
    }
    if (attackCue_ != AttackCue::kSweepBeam) return;

    const auto end = Add(sweepBox_.center, Scale(sweepBox_.axis[2], sweepBox_.halfSize.z));
    const auto side = Scale(sweepBox_.axis[0], kSweepGlowHalfWidth);
    const auto a = Subtract(cueOrigin_, side), b = Add(cueOrigin_, side);
    const auto c = Add(end, side), d = Subtract(end, side);
    const std::vector<ReepEngine::BeamBatchRenderer::Vertex> vertices{
        {a, {0, 0}}, {b, {0, 1}}, {c, {1, 1}}, {a, {0, 0}}, {c, {1, 1}}, {d, {1, 0}},
    };
    // シェーダーの明るい芯と判定箱の半幅を同じ値から作る。
    const ReepEngine::Vector4 tint{.67f, .23f, 1.0f, kSweepCoreHalfWidth / kSweepGlowHalfWidth};
    attackRenderer_->Draw(vertices, camera_, 1.45f, .95f, 0.0f, 2.5f, .3f, phaseTime_,
        ReepEngine::BeamBatchRenderer::kCarrierSweepBeamMode, 0.0f, &tint);
}

void CarrierMidbossController::UpdateHullHits() {
    if (hullOpacity_ < .30f) return;
    // 船体に沿って複数の判定を置き、回頭時も雲の上下で命中位置を揃える。
    constexpr struct HullSection { float z; float radius; } kSections[]{
        {14.0f, 3.0f}, {9.0f, 4.4f}, {3.0f, 5.5f}, {-3.0f, 5.7f}, {-9.0f, 5.0f}, {-14.0f, 4.2f}
    };
    for (const auto& section : kSections) {
        const auto center = HullPoint({0, .15f, section.z});
        const float radius = section.radius * kScale;
        ReepEngine::Vector3 hit{};
        int damage = 0;
        if (!playerBullets_->CheckHitAndKillFirstEllipsoid(center, radius, {1.0f, .54f, 1.0f},
            &hit, &damage, nullptr, nullptr, nullptr)) continue;
        effects_->PlayPlayerBulletHitEnemy(hit, false, 1.35f);
        if (phase_ != Phase::kCombat) continue;
        hp_ = (std::max)(kCaptureArmorHp, hp_ - (std::max)(1, damage));
        // 大きなダメージで閾値をまたいでも、HP20%で捕縛ムービーへ一度だけ切り替える。
        if (hp_ == kCaptureArmorHp) {
            capture_->Start(position_, hullRotation_);
            SetPhase(Phase::kCapture);
            break;
        }
    }
}

void CarrierMidbossController::Draw() const {
    if (IsCaptureActive()) capture_->Draw();
    if (!visible_) return;
    // 締め付けを見せる間は本体の輪郭を保ち、沈む破片には通常の雲の遮蔽を戻す。
    if (IsCaptureActive()) objects_->CommonDrawSetting();
    else objects_->CommonDrawCloudOccludableSetting();
    hullModel_->SetMaterialOpacity(hullOpacity_);
    hull_->Draw();
    for (std::size_t i = 0; i < hatches_.size(); ++i) {
        hatchModels_[i]->SetMaterialOpacity(hullOpacity_);
        hatches_[i]->Draw();
    }
}

void CarrierMidbossController::DrawEffects() const {
    if (IsCaptureActive()) {
        capture_->DrawEffects();
        return;
    }
    if (phase_ == Phase::kWaiting) return;
    if (phase_ != Phase::kFinished) {
        launchSmoke_->Draw(*camera_);
        muzzleFlame_->Draw(*camera_);
        DrawAttackCue();
    }
}
