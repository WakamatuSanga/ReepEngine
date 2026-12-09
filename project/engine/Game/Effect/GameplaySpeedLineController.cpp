#include "GameplaySpeedLineController.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Player/FlightTuning.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Graphics/Particle/GpuParticleEffectData.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
constexpr float kSpawnAhead = 8.0f;
constexpr float kDespawnBehind = 0.5f;
}

GameplaySpeedLineController::GameplaySpeedLineController() = default;
GameplaySpeedLineController::~GameplaySpeedLineController() = default;

bool GameplaySpeedLineController::Initialize(ReepEngine::DirectXCommon* dxCommon, ReepEngine::SrvManager* srvManager,
    ReepEngine::Camera* camera, RailShooterCameraRig* rig) {
    Finalize();
    camera_ = camera;
    rig_ = rig;
    particles_ = std::make_unique<ReepEngine::GpuParticleSystem>();
    if (!particles_->Initialize(dxCommon, srvManager)) {
        Finalize();
        return false;
    }
    dxCommon_ = dxCommon;
    if (!particles_->SetAfterCloudRendering()) { Finalize(); return false; }
    ReepEngine::gpuParticle::ParticleEffectData effect;
    auto type = ReepEngine::gpuParticle::MakeDefaultParticleEffectType(0);
    type.name = "Gameplay wind";
    type.texturePath = "resources/particle/gradationLine.png";
    type.baseColor = { 0.55f, 0.82f, 1.0f, 0.70f };
    type.startColor = type.baseColor;
    type.endColor = { 0.55f, 0.82f, 1.0f, 0.0f };
    type.startScale = type.endScale = 1.0f;
    type.lifeTimeMin = 0.45f;
    type.lifeTimeMax = 0.55f;
    // Rail Flow supplies speed; this tiny velocity supplies the ribbon's axis.
    type.speedMin = type.speedMax = 0.01f;
    type.gravity = type.drag = 0.0f;
    type.affectedByInfluenceField = false;
    type.affectedByRailFlow = true;
    type.streakLength = 0.9f;
    type.streakWidth = 0.012f;
    effect.particleTypes.push_back(type);
    ReepEngine::gpuParticle::Emitter emitter;
    emitter.position = { 0, 0, kSpawnAhead };
    emitter.direction = { 0, 0, -1 };
    emitter.shape = ReepEngine::gpuParticle::EmitterShape::kBox;
    emitter.boxSize = { 1.5f, 0.90f, 0.20f };
    emitter.emitCount = 0;
    emitter.emitInterval = 0;
    emitter.emissionRate = FlightTuning::Get().windRate;
    effect.emitters.push_back(emitter);
    emitter.emissionRate = 0.0f;
    for (int i = 0; i < 4; ++i) effect.emitters.push_back(emitter);
    effect.runtime.useFreeListEmit = effect.runtime.generateUnusedList = true;
    effect.runtime.useDeadList = effect.runtime.autoRecycleDeadList = effect.runtime.autoReuseDeadParticles = true;
    effect.runtime.maxActiveParticles = kMaxParticles;
    effect.runtime.maxEmitPerFrame = kMaxEmitPerFrame;
    particles_->ApplyEffectData(effect);
    particles_->SetCounterReadbackEnabled(false);
    Reset();
    return true;
}

void GameplaySpeedLineController::Finalize() {
    particles_.reset();
    dxCommon_ = nullptr;
    camera_ = nullptr;
    rig_ = nullptr;
    active_ = false;
    seed_ = 1;
}

void GameplaySpeedLineController::Reset() {
    active_ = false;
    if (particles_) particles_->ResetParticlePool();
}

void GameplaySpeedLineController::Update(float deltaTime, bool ordinaryGameplayActive) {
    if (!particles_ || !camera_ || !rig_) return;
    const bool shouldRun = ordinaryGameplayActive && rig_->UsesGameplayComposition()
        && !rig_->IsGameplayPresentationActive();
    if (!shouldRun) {
        if (active_) Reset();
        return;
    }
    active_ = true;
    const float power = rig_->GetAppliedBoostPower();
    ReepEngine::gpuParticle::Emitter emitter = particles_->GetState().emitters.front();
    emitter.randomSeed = seed_++;
    const auto& tuning = FlightTuning::Get();
    const float strength = 1.0f + (tuning.windBoost - 1.0f) * power;
    const float halfY = kSpawnAhead * std::tan(camera_->GetFovY() * 0.5f);
    const float halfX = halfY * camera_->GetAspectRatio();
    emitter.emissionRate = tuning.windRate;
    emitter.boxSize = { halfX * 0.85f, halfY * 0.85f, 0.2f };
    particles_->SetEmitterRuntime(0, emitter);

    // 加速で増える粒子は四辺に置き、照準と敵弾が集まる中央を覆わない。
    const std::array<ReepEngine::Vector2, 4> edges{{{-0.88f, 0.0f}, {0.88f, 0.0f}, {0.0f, -0.88f}, {0.0f, 0.88f}}};
    emitter.emissionRate = tuning.windRate * (strength - 1.0f) / static_cast<float>(edges.size());
    for (size_t i = 0; i < edges.size(); ++i) {
        const bool side = i < 2;
        emitter.position = {edges[i].x * halfX, edges[i].y * halfY, kSpawnAhead};
        emitter.boxSize = {halfX * (side ? 0.24f : 1.52f), halfY * (side ? 2.0f : 0.24f), 0.2f};
        emitter.randomSeed = seed_++;
        particles_->SetEmitterRuntime(i + 1, emitter);
    }
    auto type = particles_->GetState().particleTypes.front();
    type.streakLength = tuning.windLength * strength;
    type.streakWidth = tuning.windWidth;
    type.baseColor.w = type.startColor.w = tuning.windAlpha;
    particles_->SetParticleTypeRuntime(0, type);
    // Simulate within the unshaken rail frame, render through the final camera.
    particles_->SetRailParticleFlow(true, {}, { 0, 0, -1 }, tuning.windSpeed * strength,
        1.0f, kSpawnAhead + 0.2f, kDespawnBehind);
    particles_->SetDeltaTime(std::clamp(deltaTime, 0.0f, ReepEngine::gpuParticle::kMaxSimulationStepSeconds));
    particles_->Update(camera_, &rig_->GetGameplayReferenceFrame());
}

void GameplaySpeedLineController::Draw() {
    if (active_ && particles_ && dxCommon_) {
        const auto rtv = dxCommon_->GetRenderTextureRTV();
        const auto dsv = dxCommon_->GetDepthStencilView();
        dxCommon_->GetCommandList()->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        particles_->Draw();
    }
}

uint32_t GameplaySpeedLineController::GetActiveParticleEstimate() const {
    return active_ && particles_ ? particles_->GetActiveCountEstimate() : 0;
}
