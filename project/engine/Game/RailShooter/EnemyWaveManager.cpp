#include "EnemyWaveManager.h"
#include "EnemyWaveData.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Enemy/Enemy.h"
#include "Engine/Game/Enemy/EnemyManager.h"
#include "Engine/Game/Enemy/EnemyLaserTelegraphController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/RailShooter/EnemyWaveLoader.h"
#include "Engine/Game/UI/AimCorridorVisualController.h"
#include "Engine/Game/UI/WarningUIController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Level/LevelEventRuntime.h"
#include "Engine/Level/LevelSceneData.h"
#include <unordered_set>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <optional>
#include <utility>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
    constexpr float kOvertakeStartingLane = 0.32f;
    constexpr float kOvertakeStartingY = -0.085f;
    constexpr float kOvertakeTravelInitialGain = 1.45f;
    constexpr float kOvertakeTravelFalloff = 0.45f;
    constexpr float kOvertakeVerticalBobAmplitude = 0.008f;
    constexpr float kOvertakeVerticalBobRate = 1.9f;

    constexpr size_t kMaxWaveLogCount = 128;
    constexpr float kMinVectorLength = 0.00001f;
    constexpr std::string_view kRailOvertakePattern = "RailOvertake";
    constexpr float kOvertakeWarningLead = 0.45f;
    constexpr float kOvertakeWarningEnd = 1.16f;

    float GetFormationEntryLane(float screenX) {
        constexpr float kOffscreenEntryLane = 1.65f;
        return screenX < 0.0f ? -kOffscreenEntryLane : kOffscreenEntryLane;
    }

    ReepEngine::Vector3 AddVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    ReepEngine::Vector3 SubtractVector3(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    }

    ReepEngine::Vector3 ScaleVector3(const ReepEngine::Vector3& value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    float Length(const ReepEngine::Vector3& value) {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    float Dot(const ReepEngine::Vector3& lhs, const ReepEngine::Vector3& rhs) {
        return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
    }

    ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
        const float length = Length(value);
        if (length <= kMinVectorLength || !std::isfinite(length)) {
            return fallback;
        }
        return { value.x / length, value.y / length, value.z / length };
    }

    bool TryIntersectEnemy(const Enemy& enemy, const ReepEngine::Vector3& origin,
        const ReepEngine::Vector3& direction, float& distance, float aimPadding = 0.0f) {
        const ReepEngine::Vector3 scale = enemy.IsUsingEllipsoidHitShape()
            ? enemy.GetHitScale() : ReepEngine::Vector3{1.0f, 1.0f, 1.0f};
        const float radius = enemy.GetHitRadius();
        const ReepEngine::Vector3 axes{scale.x * radius + aimPadding,
            scale.y * radius + aimPadding, scale.z * radius + aimPadding};
        const ReepEngine::Vector3 delta = SubtractVector3(origin, enemy.GetPosition());
        const ReepEngine::Vector3 offset{delta.x / axes.x, delta.y / axes.y, delta.z / axes.z};
        const ReepEngine::Vector3 ray{direction.x / axes.x, direction.y / axes.y, direction.z / axes.z};
        const float a = Dot(ray, ray);
        const float b = Dot(offset, ray);
        const float discriminant = b * b - a * (Dot(offset, offset) - 1.0f);
        if (!std::isfinite(discriminant) || discriminant < 0.0f || a <= 0.0f) return false;
        const float root = std::sqrt(discriminant);
        if (-b + root < 0.0f) return false;
        distance = (std::max)(0.0f, (-b - root) / a);
        return std::isfinite(distance);
    }

    template <typename PredictPosition>
    bool TryGetShotIntercept(const PredictPosition& predict, const ReepEngine::Vector3& muzzle,
        float bulletSpeed, float horizon, ReepEngine::Vector3& aimPoint) {
        if (horizon <= 0.0f) return false;
        const auto canReach = [&](float time) {
            const std::optional<ReepEngine::Vector3> point = predict(time);
            return point && Length(SubtractVector3(*point, muzzle)) <= bulletSpeed * time;
        };
        // A drone can cross the shot's reach before leaving it again during a lane change.
        constexpr int kInterceptSearchSamples = 12;
        constexpr int kInterceptRefinementSteps = 12;
        float early = 0.0f;
        float late = 0.0f;
        for (int sample = 1; sample <= kInterceptSearchSamples; ++sample) {
            late = horizon * (static_cast<float>(sample) / kInterceptSearchSamples);
            if (canReach(late)) break;
            early = late;
        }
        if (early == late) return false;
        for (int iteration = 0; iteration < kInterceptRefinementSteps; ++iteration) {
            const float time = 0.5f * (early + late);
            if (canReach(time)) late = time;
            else early = time;
        }
        const std::optional<ReepEngine::Vector3> point = predict(late);
        if (!point) return false;
        aimPoint = *point;
        return true;
    }

    std::optional<ReepEngine::Vector3> GetCursorPointAtEnemyDepth(const ReepEngine::Vector3& enemyPosition,
        const ReepEngine::Vector3& eye, const ReepEngine::Vector3& rayDirection, const ReepEngine::Vector3& viewForward,
        float depthPerUnit, const ReepEngine::Vector3& muzzle, const ReepEngine::Vector3& playerForward) {
        const float enemyDepth = Dot(SubtractVector3(enemyPosition, eye), viewForward);
        const float forwardTravel = Dot(SubtractVector3(enemyPosition, muzzle), viewForward);
        if (!std::isfinite(forwardTravel) || forwardTravel <= kMinVectorLength) return std::nullopt;

        const ReepEngine::Vector3 cursorPoint = AddVector3(eye, ScaleVector3(rayDirection, enemyDepth / depthPerUnit));
        const ReepEngine::Vector3 shot = SubtractVector3(cursorPoint, muzzle);
        const float forward = Dot(shot, playerForward);
        const ReepEngine::Vector3 side = SubtractVector3(shot, ScaleVector3(playerForward, forward));
        const float sideLength = Length(side);
        const float angle = std::atan2(sideLength, forward);
        constexpr float kRadians = std::numbers::pi_v<float> / 180.0f;
        constexpr float kSoftLimitStart = 22.0f * kRadians;
        constexpr float kMaxAngle = 32.0f * kRadians;
        if (angle <= kSoftLimitStart) return cursorPoint;
        if (sideLength <= kMinVectorLength) return std::nullopt;

        // The tangent at the start of the limit matches the unrestricted shot.
        const float span = kMaxAngle - kSoftLimitStart;
        const float limitedAngle = kSoftLimitStart + span * std::tanh((angle - kSoftLimitStart) / span);
        const ReepEngine::Vector3 direction = AddVector3(ScaleVector3(playerForward, std::cos(limitedAngle)),
            ScaleVector3(side, std::sin(limitedAngle) / sideLength));
        const float depthRate = Dot(direction, viewForward);
        if (depthRate <= kMinVectorLength) return std::nullopt;
        return AddVector3(muzzle, ScaleVector3(direction, forwardTravel / depthRate));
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

    std::vector<std::filesystem::path> BuildWavePathCandidates(const std::string& waveId) {
        std::filesystem::path requested = waveId;
        if (!requested.has_extension()) {
            requested += ".json";
        }

        return {
            std::filesystem::path("resources/waves") / requested,
            std::filesystem::path("project/resources/waves") / requested,
            std::filesystem::path("../resources/waves") / requested,
            std::filesystem::path("../../resources/waves") / requested,
            std::filesystem::path("../../../resources/waves") / requested,
            std::filesystem::path("../../project/resources/waves") / requested,
            std::filesystem::path("../../../project/resources/waves") / requested,
            requested,
        };
    }
}

struct EnemyWaveManager::MovementFrame {
    float deltaTime;
    ReepEngine::Vector3 approachTarget;
    ReepEngine::Vector3 cameraForward;
    ReepEngine::Vector3 cameraRight;
    ReepEngine::Vector3 cameraUp;
    ReepEngine::Vector3 cameraPosition;
};

class EnemyWaveManager::WaveMovement {
public:
    virtual ~WaveMovement() = default;
    virtual void Update(EnemyWaveManager& waves, WaveEnemyRuntime& runtime, const MovementFrame& frame) const = 0;
};

class EnemyWaveManager::ApproachMovement final : public WaveMovement {
public:
    void Update(EnemyWaveManager& waves, WaveEnemyRuntime& runtime, const MovementFrame& frame) const override {
        Enemy& enemy = *runtime.enemy;
        if (!enemy.CanAttack()) return;

        const ReepEngine::Vector3 enemyPosition = enemy.GetPosition();
        if (waves.camera_) {
            const ReepEngine::Vector3 fromCamera = SubtractVector3(enemyPosition, frame.cameraPosition);
            const float depth = Dot(fromCamera, frame.cameraForward);
            const float side = Dot(fromCamera, frame.cameraRight);
            const float height = Dot(fromCamera, frame.cameraUp);
            if (depth < -5.0f || depth > 180.0f || std::fabs(side) > 90.0f ||
                std::fabs(height) > 70.0f || Length(fromCamera) > 220.0f) {
                waves.EscapeWaveEnemy(runtime);
                return;
            }
        }

        const bool straightApproach = waves.IsStraightApproachMovePattern(runtime.movePattern);
        const bool homingApproach = waves.IsHomingApproachMovePattern(runtime.movePattern);
        if (!straightApproach && !homingApproach) return;

        const ReepEngine::Vector3 fallbackForward = waves.camera_ ? ScaleVector3(frame.cameraForward, -1.0f) : enemy.GetForward();
        ReepEngine::Vector3 direction;
        if (straightApproach) {
            if (!runtime.hasLockedApproachDirection) {
                runtime.lockedApproachDirection = Normalize(SubtractVector3(frame.approachTarget, enemyPosition), fallbackForward);
                runtime.hasLockedApproachDirection = true;
                waves.lastLockedApproachDirection_ = runtime.lockedApproachDirection;
                enemy.SetForward(runtime.lockedApproachDirection);
            }
            direction = runtime.lockedApproachDirection;
        } else {
            const ReepEngine::Vector3 toTarget = SubtractVector3(frame.approachTarget, enemyPosition);
            if (Length(toTarget) <= (std::max)(0.0f, waves.approachStopDistance_) + kMinVectorLength) return;
            direction = Normalize(toTarget, fallbackForward);
            enemy.SetForward(direction);
        }
        const float speed = (std::max)(0.0f, waves.approachSpeed_);
        enemy.SetPosition(AddVector3(enemyPosition, ScaleVector3(direction, speed * frame.deltaTime)));
    }
};

class EnemyWaveManager::ScreenAnchorMovement final : public WaveMovement {
public:
    explicit ScreenAnchorMovement(const WaveMovement& fallback) : fallback_(fallback) {}

    void Update(EnemyWaveManager& waves, WaveEnemyRuntime& runtime, const MovementFrame& frame) const override {
        if (!waves.screenAnchorEnabled_) {
            fallback_.Update(waves, runtime, frame);
            return;
        }
        ++waves.screenAnchorEnemyCount_;
        waves.UpdateScreenAnchorEnemy(runtime, frame.deltaTime);
    }

private:
    const WaveMovement& fallback_;
};

class EnemyWaveManager::RailFormationMovement final : public WaveMovement {
public:
    void Update(EnemyWaveManager& waves, WaveEnemyRuntime& runtime, const MovementFrame& frame) const override {
        waves.UpdateRailFormation(runtime, frame.deltaTime);
    }
};

const EnemyWaveManager::WaveMovement& EnemyWaveManager::SelectMovement(const WaveEnemyRuntime& runtime) const {
    // Only the behavior is shared. Each enemy keeps its own movement and laser timers.
    static const ApproachMovement kApproach;
    static const ScreenAnchorMovement kScreenAnchor(kApproach);
    static const RailFormationMovement kRailFormation;
    if (IsScreenAnchorMovePattern(runtime.movePattern)) return kScreenAnchor;
    if (runtime.railFormation) return kRailFormation;
    return kApproach;
}

EnemyWaveManager::EnemyWaveManager() = default;

EnemyWaveManager::~EnemyWaveManager() = default;

void EnemyWaveManager::Initialize(EnemyManager* enemyManager, const ReepEngine::Camera* camera) {
    InitializeWaveFoundationState();
    enemyManager_ = enemyManager;
    camera_ = camera;
    ResetManualWaveBuffer();

    std::string result;
    if (LoadWaveById("wave_001", result)) {
        AddLog("Loaded default wave: " + result);
    } else {
        AddLog("Default wave not loaded: " + result);
    }
    if (LoadWaveById("wave_002", result)) {
        AddLog("Loaded optional wave: " + result);
    } else {
        AddLog("Optional wave_002 not loaded yet: " + result);
    }
    LoadStep9AWaves();
    initialized_ = true;
}

bool EnemyWaveManager::PrepareForPresentation(const ReepEngine::LevelSceneData& sceneData) {
    std::vector<std::string> pending;
    if (autoStartWaveOnGameMode_) pending.push_back(autoStartWaveId_);
    const auto collect = [&](const auto& self, const ReepEngine::LevelObject& object) -> void {
        for (const auto& action : object.eventFlag.objectActions) {
            std::string type = action.actionType;
            std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (type == "spawnwave") pending.push_back(!action.waveId.empty() ? action.waveId :
                !action.targetObjectName.empty() ? action.targetObjectName : action.targetObjectId);
        }
        for (const auto& child : object.children) self(self, child);
    };
    for (const auto& object : sceneData.objects) collect(collect, object);
    std::unordered_set<std::string> visited;
    while (!pending.empty()) {
        std::string id = TrimWaveText(pending.back());
        pending.pop_back();
        if (id.empty() || !visited.insert(id).second) continue;
        std::string result;
        if (!LoadWaveById(id, result)) { lastResult_ = result; return false; }
        const auto found = waveIndexById_.find(id);
        if (found == waveIndexById_.end() || found->second >= waves_.size()) return false;
        const auto& wave = waves_[found->second];
        if (!wave.nextWaveId.empty()) pending.push_back(wave.nextWaveId);
        // enemyType/attackPattern select behavior, not asset paths in the current format.
        // All live entries use Enemy/EnemyBullet shared visuals and the common FX owner.
    }
    return true;
}

bool EnemyWaveManager::StartParticleContestWave(std::string& result) {
    constexpr size_t kTargetCount = 4;
    const auto base = waveIndexById_.find("wave_001");
    if (base == waveIndexById_.end() || waves_[base->second].enemies.size() < kTargetCount) {
        result = "Particle Contest needs four ordinary targets from wave_001";
        return false;
    }

    EnemyWaveDefinition demoWave = waves_[base->second];
    demoWave.waveId = "particle_contest";
    demoWave.name = "Particle Contest";
    demoWave.nextWaveId.clear();
    demoWave.enemies.resize(kTargetCount);
    for (auto& target : demoWave.enemies) {
        // Keep the original enemy and HP. Extend the formation hold so the
        // reticle and the homing missile can follow a target on a slow frame.
        target.anchorHold = 45.0f;
        target.formationApproachDepth = 0.0f;
        target.formationForwardSpeed = 0.0f;
    }
    demoWave.enemies.back().depth = 42.0f;
    demoWave.enemies.back().screenX = 0.15f;
    demoWave.enemies.back().screenY = 0.36f;
    const size_t index = waves_.size();
    waveIndexById_[demoWave.waveId] = index;
    waves_.push_back(std::move(demoWave));
    autoStartWaveOnGameMode_ = false;
    return StartWaveNow(index, result, false);
}

void EnemyWaveManager::Finalize() {
    finalizing_ = true;
    enemyManager_ = nullptr;
    camera_ = nullptr;
    player_ = nullptr;
    railRig_ = nullptr;
    warningUIController_ = nullptr;
    waves_.clear();
    waveIndexById_.clear();
    activeWaves_.clear();
    waveEnemies_.clear();
    waveLog_.clear();
    ClearPendingStartWarning();
    ClearPendingNextWave();
    gameModeWasActive_ = false;
    FinalizeWaveFoundationState();
}

void EnemyWaveManager::SetGameModeActive(bool isGameMode) {
    if (!isGameMode && gameModeWasActive_) {
        StopAllWaves();
    }
    if (isGameMode && !gameModeWasActive_ && autoStartWaveOnGameMode_) {
        std::string result;
        if (RestartAutoStartWave(result)) {
            ++lastGameModeAutoStartCount_;
        }
        lastResult_ = result;
    }
    gameModeWasActive_ = isGameMode;
}

void EnemyWaveManager::Update(float deltaTime, const std::string_view& heldWaveId) {
    if (heldWaveId_ != heldWaveId) heldWaveId_ = heldWaveId;
    if (!enabled_ || !enemyManager_) {
        return;
    }

    UpdatePendingStartWarning(deltaTime);

    for (ActiveWave& activeWave : activeWaves_) {
        if (activeWave.stopped || activeWave.waveIndex >= waves_.size()) {
            activeWave.stopped = true;
            continue;
        }

        const EnemyWaveDefinition& wave = waves_[activeWave.waveIndex];
        lastWaveEnemyCount_ = wave.enemies.size();
        activeWave.elapsedTime += deltaTime;
        lastWaveElapsedTime_ = activeWave.elapsedTime;
        lastWaveSpawnedCount_ = activeWave.spawnedCount;
        if (activeWave.elapsedTime < 0.0f) {
            continue;
        }

        for (size_t i = 0; i < wave.enemies.size(); ++i) {
            if (i >= activeWave.spawned.size() || activeWave.spawned[i]) {
                continue;
            }

            const EnemyWaveSpawnEntry& spawn = wave.enemies[i];
            if (activeWave.elapsedTime < spawn.spawnTime) {
                continue;
            }

            const bool isOvertake = spawn.movePattern == kRailOvertakePattern;
            const bool isRailFormation = spawn.movePattern == "RailFormation" || isOvertake;
            const bool followsRail = isRailFormation && railRig_ && railRig_->HasGameplayRail();
            const bool entersFromSide = isRailFormation && spawn.formationEntryDuration > 0.0f;
            const float railDistance = followsRail ? railRig_->GetSceneryDistance() : 0.0f;
            const float spawnX = entersFromSide ? GetFormationEntryLane(spawn.screenX) : spawn.screenX;
            ReepEngine::Vector3 spawnForward{};
            ReepEngine::Vector3 spawnPosition{};
            if (isOvertake) {
                spawnPosition = ComputeOvertakePosition(railDistance, spawn.screenX, spawn.screenY, spawn.depth,
                    spawn.anchorHold + spawn.anchorExitDuration, 0.0f, &spawnForward);
            } else if (followsRail) {
                spawnPosition = ComputeRailPosition(railDistance + spawn.depth, spawnX, spawn.screenY, &spawnForward);
            } else {
                spawnPosition = entersFromSide
                    ? ComputeAnchorPosition(spawnX, spawn.screenY, spawn.depth) : ComputeSpawnPosition(spawn);
                spawnForward = ComputeSpawnForward(spawnPosition);
            }
            activeWave.spawned[i] = true;
            ++activeWave.spawnedCount;
            lastWaveSpawnedCount_ = activeWave.spawnedCount;

            if (Enemy* spawnedEnemy = enemyManager_->SpawnEnemy(spawn.enemyType, spawnPosition, spawnForward,
                spawn.hitPoints, followsRail || isOvertake, !isOvertake)) {
                if (IsScreenAnchorMovePattern(spawn.movePattern)) {
                    ConfigureScreenAnchorSpawn(spawnedEnemy, spawn, spawnPosition);
                }
                RegisterWaveEnemy(spawnedEnemy, spawn, activeWave.waveIndex, railDistance, spawnPosition);
                ++spawnedEnemyCount_;
                lastWaveSpawnedCount_ = activeWave.spawnedCount;
                lastSpawnPosition_ = spawnPosition;
                AddLog(
                    "Spawned enemy from wave=" + wave.waveId +
                    " type=" + spawn.enemyType +
                    " move=" + spawn.movePattern +
                    " attack=" + spawn.attackPattern +
                    " pos=(" + std::to_string(spawnPosition.x) + ", " +
                    std::to_string(spawnPosition.y) + ", " +
                    std::to_string(spawnPosition.z) + ")");
            } else {
                ++activeWave.endedCount;
                ++activeWave.escapedCount;
                AddLog("Enemy spawn failed in wave=" + wave.waveId + " type=" + spawn.enemyType);
            }
        }

        if (activeWave.spawnedCount >= wave.enemies.size() && !activeWave.allSpawnsScheduled) {
            activeWave.allSpawnsScheduled = true;
            AddLog("Wave scheduled all enemies: " + wave.waveId);
        }
    }

    UpdateWaveEnemyMovement(deltaTime);
    RefreshCurrentWaveDiagnostics();
    UpdateWaveProgression(deltaTime);

    activeWaves_.erase(
        std::remove_if(activeWaves_.begin(), activeWaves_.end(), [](const ActiveWave& wave) { return wave.stopped; }),
        activeWaves_.end());
    RefreshCurrentWaveDiagnostics();
}

bool EnemyWaveManager::HandleSpawnWaveAction(const ReepEngine::FiredEventAction& action, std::string& resultMessage) {
    if (!enabled_) {
        resultMessage = "EnemyWaveManager is disabled.";
        ++failedWaveCount_;
        return false;
    }

    const std::string waveId = ResolveWaveIdFromAction(action);
    if (waveId.empty()) {
        resultMessage = "SpawnWave missing waveId or targetObjectName.";
        ++failedWaveCount_;
        AddLog("SpawnWave failed: " + resultMessage);
        return false;
    }

    return PlayWave(waveId, resultMessage);
}

bool EnemyWaveManager::PlayWave(const std::string& waveId, std::string& resultMessage) {
    const std::string trimmedWaveId = TrimWaveText(waveId);
    lastWaveId_ = trimmedWaveId.empty() ? "(none)" : trimmedWaveId;

    if (!enemyManager_) {
        resultMessage = "EnemyManager is missing.";
        lastResult_ = resultMessage;
        ++failedWaveCount_;
        AddLog("SpawnWave failed: " + resultMessage);
        return false;
    }
    if (trimmedWaveId.empty()) {
        resultMessage = "waveId is empty.";
        lastResult_ = resultMessage;
        ++failedWaveCount_;
        AddLog("SpawnWave failed: " + resultMessage);
        return false;
    }

    if (pendingNextWaveActive_ && pendingNextWaveId_ == trimmedWaveId) {
        ClearPendingNextWave();
    }

    if (!IsWaveLoaded(trimmedWaveId)) {
        if (!autoLoadMissingWave_ || !LoadWaveById(trimmedWaveId, resultMessage)) {
            lastResult_ = resultMessage;
            ++failedWaveCount_;
            AddLog("SpawnWave failed: " + resultMessage);
            return false;
        }
    }

    const auto it = waveIndexById_.find(trimmedWaveId);
    if (it == waveIndexById_.end() || it->second >= waves_.size()) {
        resultMessage = "Loaded wave index is invalid: " + trimmedWaveId;
        lastResult_ = resultMessage;
        ++failedWaveCount_;
        AddLog("SpawnWave failed: " + resultMessage);
        return false;
    }

    const EnemyWaveDefinition& wave = waves_[it->second];
    if (wave.showWarningOnStart && wave.waitForWarningBeforeSpawn) {
        return QueueWaveStartWarning(it->second, resultMessage);
    }

    return StartWaveNow(it->second, resultMessage, true);
}

void EnemyWaveManager::StopAllWaves() {
    activeWaves_.clear();
    ClearPendingStartWarning();
    ClearPendingNextWave();
    ClearTrackedWaveEnemies();
    if (warningUIController_) {
        warningUIController_->HideWarning();
    }
    completedStageWaves_.clear();
    ResetWaveFoundationForRestart();
    AddLog("Stopped all active waves and tracked wave enemies.");
}

bool EnemyWaveManager::LoadWaveById(const std::string& waveId, std::string& resultMessage) {
    if (IsWaveLoaded(waveId)) {
        resultMessage = "Wave already loaded: " + waveId;
        return true;
    }

    for (const std::filesystem::path& candidate : BuildWavePathCandidates(waveId)) {
        if (std::filesystem::exists(candidate)) {
            return LoadWaveFile(candidate.string(), resultMessage);
        }
    }

    resultMessage = "Wave file not found for waveId=" + waveId;
    return false;
}

bool EnemyWaveManager::LoadWaveFile(const std::string& filePath, std::string& resultMessage) {
    EnemyWaveDefinition wave;
    if (!EnemyWaveLoader::LoadFromFile(filePath, wave, resultMessage)) {
        return false;
    }

    const auto existing = waveIndexById_.find(wave.waveId);
    if (existing != waveIndexById_.end() && existing->second < waves_.size()) {
        ++waveDuplicateIdCount_;
        waves_[existing->second] = std::move(wave);
    } else {
        waveIndexById_[wave.waveId] = waves_.size();
        waves_.push_back(std::move(wave));
    }
    return true;
}

bool EnemyWaveManager::IsWaveLoaded(const std::string& waveId) const {
    return waveIndexById_.find(waveId) != waveIndexById_.end();
}

std::string EnemyWaveManager::ResolveWaveIdFromAction(const ReepEngine::FiredEventAction& action) const {
    if (!action.waveId.empty()) {
        return action.waveId;
    }
    if (!action.targetObjectName.empty()) {
        return action.targetObjectName;
    }
    if (!action.targetObjectId.empty()) {
        return action.targetObjectId;
    }
    return {};
}

ReepEngine::Vector3 EnemyWaveManager::ComputeSpawnPosition(const EnemyWaveSpawnEntry& spawn) const {
    if (IsScreenAnchorMovePattern(spawn.movePattern)) return ComputeAnchorPosition(spawn.screenX, spawn.screenY, spawn.depth);
    return ComputeScreenPosition(spawn.screenX, spawn.screenY, spawn.depth);
}

ReepEngine::Vector3 EnemyWaveManager::ComputeAnchorPosition(float screenX, float screenY, float depth, float railLag) const {
    if (!railRig_ || !railRig_->UsesGameplayComposition()) return ComputeScreenPosition(screenX, screenY, depth);
    return TransformAnchorPosition(GetWaveAnchorFrame(railLag), screenX, screenY, depth);
}

float EnemyWaveManager::GetBoostRailLag(const WaveEnemyRuntime& runtime) const {
    return railRig_ && railRig_->HasGameplayRail()
        ? static_cast<float>(railRig_->GetTotalBoostRailAdvance() - runtime.boostRailAdvanceAtSpawn) : 0.0f;
}

ReepEngine::Matrix4x4 EnemyWaveManager::GetWaveAnchorFrame(float railLag) const {
    const auto& reference = railRig_->GetGameplayReferenceFrame();
    if (railLag <= 0.0f) return reference;
    // 既出機は出現後の加速分を受け取らず、配置基準の姿勢は同じレールから取得する。
    const float currentDistance = railRig_->GetSceneryDistance();
    const auto fromRail = ReepEngine::matrixMath::Multipty(reference, ReepEngine::matrixMath::Inverse(railRig_->SampleSceneryFrame(currentDistance)));
    return ReepEngine::matrixMath::Multipty(fromRail, railRig_->SampleSceneryFrame(currentDistance - railLag));
}

ReepEngine::Vector3 EnemyWaveManager::TransformAnchorPosition(const ReepEngine::Matrix4x4& frame, float screenX, float screenY, float depth) const {
    const ReepEngine::Vector3 right{frame.m[0][0], frame.m[0][1], frame.m[0][2]};
    const ReepEngine::Vector3 up{frame.m[1][0], frame.m[1][1], frame.m[1][2]};
    const ReepEngine::Vector3 forward{frame.m[2][0], frame.m[2][1], frame.m[2][2]};
    const ReepEngine::Vector3 origin{frame.m[3][0], frame.m[3][1], frame.m[3][2]};
    return AddVector3(AddVector3(origin, ScaleVector3(forward, depth)),
        AddVector3(ScaleVector3(right, screenX * spawnWidth_), ScaleVector3(up, screenY * spawnHeight_)));
}

ReepEngine::Vector3 EnemyWaveManager::ComputeRailPosition(float distance, float screenX, float screenY, ReepEngine::Vector3* forward) const {
    const auto frame = railRig_->SampleSceneryFrame(distance);
    if (forward) *forward = {frame.m[2][0], frame.m[2][1], frame.m[2][2]};
    const ReepEngine::Vector3 right{frame.m[0][0], frame.m[0][1], frame.m[0][2]};
    const ReepEngine::Vector3 up{frame.m[1][0], frame.m[1][1], frame.m[1][2]};
    const ReepEngine::Vector3 origin{frame.m[3][0], frame.m[3][1], frame.m[3][2]};
    return AddVector3(origin, AddVector3(ScaleVector3(right, screenX * spawnWidth_), ScaleVector3(up, screenY * spawnHeight_)));
}

ReepEngine::Vector3 EnemyWaveManager::ComputeScreenPosition(float screenX, float screenY, float depth) const {
    if (!camera_) {
        return { screenX * spawnWidth_, screenY * spawnHeight_, depth };
    }

    const ReepEngine::Vector3 cameraPosition = camera_->GetTranslate();
    const ReepEngine::Vector3 cameraForward = GetCameraForward(*camera_);
    const ReepEngine::Vector3 cameraRight = GetCameraRight(*camera_);
    const ReepEngine::Vector3 cameraUp = GetCameraUp(*camera_);

    return AddVector3(
        AddVector3(
            AddVector3(cameraPosition, ScaleVector3(cameraForward, depth)),
            ScaleVector3(cameraRight, screenX * spawnWidth_)),
        ScaleVector3(cameraUp, screenY * spawnHeight_));
}

ReepEngine::Vector3 EnemyWaveManager::ComputeSpawnForward(const ReepEngine::Vector3& spawnPosition) const {
    if (!camera_) {
        return { 0.0f, 0.0f, -1.0f };
    }
    return Normalize(SubtractVector3(camera_->GetTranslate(), spawnPosition), ScaleVector3(GetCameraForward(*camera_), -1.0f));
}

ReepEngine::Vector3 EnemyWaveManager::ResolveApproachTarget() const {
    if (player_) {
        return player_->GetWorldPosition();
    }
    if (camera_) {
        return camera_->GetTranslate();
    }
    return { 0.0f, 0.0f, 0.0f };
}

bool EnemyWaveManager::LaunchFormationEnemy(const ReepEngine::Vector3& hatch, const ReepEngine::Vector2& lane, float depth, float approachDepth) {
    if (!enemyManager_ || !railRig_ || !railRig_->HasGameplayRail()) return false;
    auto* activeWave = FindActiveWave(currentWaveIndex_);
    if (!activeWave) return false;

    // 発進後は既存のレール編隊と同じ移動・攻撃・離脱処理に合流する。
    EnemyWaveSpawnEntry spawn;
    spawn.enemyType = "StraightDrone";
    spawn.movePattern = "RailFormation";
    spawn.screenX = lane.x;
    spawn.screenY = lane.y;
    spawn.depth = depth;
    spawn.hitPoints = 5;
    spawn.formationApproachDepth = approachDepth;
    spawn.formationForwardSpeed = -3.0f;
    spawn.anchorHold = 5.2f;
    spawn.anchorExitDuration = 1.1f;
    spawn.shotStartDelay = .8f;
    spawn.shotInterval = 1.8f;
    const float railDistance = railRig_->GetSceneryDistance();
    ReepEngine::Vector3 forward{};
    const ReepEngine::Vector3 target = ComputeRailPosition(railDistance + depth, spawn.screenX, spawn.screenY, &forward);
    auto* enemy = enemyManager_->SpawnEnemy(spawn.enemyType, target, forward, spawn.hitPoints, true);
    if (!enemy) return false;
    enemy->StartCarrierLaunch(hatch, target);
    RegisterWaveEnemy(enemy, spawn, activeWave->waveIndex, railDistance, target, .70f);
    ++activeWave->spawnedCount;
    ++spawnedEnemyCount_;
    return true;
}

void EnemyWaveManager::RegisterWaveEnemy(Enemy* enemy, const EnemyWaveSpawnEntry& spawn, size_t waveIndex,
    float railDistance, const ReepEngine::Vector3& spawnPosition, float formationLaneScaleFloor) {
    if (!enemy) {
        return;
    }
    WaveEnemyRuntime runtime;
    runtime.enemy = enemy;
    runtime.waveIndex = waveIndex;
    runtime.movePattern = spawn.movePattern;
    runtime.attackPattern = spawn.attackPattern;
    runtime.screenX = spawn.screenX;
    runtime.screenY = spawn.screenY;
    runtime.depth = spawn.depth;
    runtime.spawnScreenY = spawn.spawnScreenY;
    runtime.dropDuration = spawn.dropDuration;
    runtime.enemyScale = spawn.enemyScale;
    runtime.rotationDuringDrop = spawn.rotationDuringDrop;
    runtime.railOvertake = spawn.movePattern == kRailOvertakePattern;
    runtime.railFormation = spawn.movePattern == "RailFormation" || runtime.railOvertake;
    runtime.formationForwardSpeed = spawn.formationForwardSpeed;
    runtime.formationApproachDepth = spawn.formationApproachDepth;
    runtime.formationLaneScaleFloor = formationLaneScaleFloor;
    runtime.formationEntryDuration = spawn.formationEntryDuration;
    runtime.railDistance = railDistance;
    runtime.boostRailAdvanceAtSpawn = railRig_ ? railRig_->GetTotalBoostRailAdvance() : 0.0;
    runtime.railPosition = spawnPosition;
    runtime.anchorHold = spawn.anchorHold;
    runtime.anchorExitDuration = spawn.anchorExitDuration;
    runtime.movement = &SelectMovement(runtime);
    if (runtime.railOvertake) {
        enemy->SetRearTurretShot(spawn.shotStartDelay);
    } else {
        enemy->SetShotTiming(spawn.shotStartDelay, spawn.shotInterval);
    }
    waveEnemies_.push_back(std::move(runtime));
}

void EnemyWaveManager::UpdateWaveEnemyMovement(float deltaTime) {
    if (waveEnemies_.empty() || !enemyManager_) {
        return;
    }

    const auto aliveEnemies = enemyManager_->GetActiveEnemies();
    auto isAlive = [&aliveEnemies](const Enemy* enemy) {
        return enemy && std::find(aliveEnemies.begin(), aliveEnemies.end(), enemy) != aliveEnemies.end();
        };
    for (WaveEnemyRuntime& runtime : waveEnemies_) {
        if (!isAlive(runtime.enemy)) {
            if (laserController_) {
                laserController_->ClearOwner(runtime.enemy);
            }
            const bool died = runtime.enemy && enemyManager_->OwnsEnemy(runtime.enemy) && runtime.enemy->IsDead();
            MarkWaveEnemyEnded(runtime, died ? WaveEnemyEndReason::kDead : WaveEnemyEndReason::kEscaped);
        }
    }
    waveEnemies_.erase(
        std::remove_if(waveEnemies_.begin(), waveEnemies_.end(), [](const WaveEnemyRuntime& runtime) { return runtime.ended; }),
        waveEnemies_.end());

    const MovementFrame frame{
        std::clamp(deltaTime, 0.0f, 1.0f / 15.0f),
        ResolveApproachTarget(),
        camera_ ? GetCameraForward(*camera_) : ReepEngine::Vector3{ 0.0f, 0.0f, 1.0f },
        camera_ ? GetCameraRight(*camera_) : ReepEngine::Vector3{ 1.0f, 0.0f, 0.0f },
        camera_ ? GetCameraUp(*camera_) : ReepEngine::Vector3{ 0.0f, 1.0f, 0.0f },
        camera_ ? camera_->GetTranslate() : ReepEngine::Vector3{},
    };
    screenAnchorEnemyCount_ = 0;

    for (WaveEnemyRuntime& runtime : waveEnemies_) {
        if (runtime.enemy && !runtime.ended) {
            runtime.movement->Update(*this, runtime, frame);
        }
    }

    for (WaveEnemyRuntime& runtime : waveEnemies_) {
        if (!runtime.ended && (!runtime.enemy || runtime.enemy->IsDead())) {
            MarkWaveEnemyEnded(runtime, WaveEnemyEndReason::kDead);
        }
    }
    waveEnemies_.erase(
        std::remove_if(waveEnemies_.begin(), waveEnemies_.end(), [](const WaveEnemyRuntime& runtime) { return runtime.ended || !runtime.enemy || runtime.enemy->IsDead(); }),
        waveEnemies_.end());
}

EnemyWaveManager::OvertakeCue EnemyWaveManager::GetOvertakeCue() const {
    // まだ見えない敵の側だけを知らせ、画面内に入る頃に矢印を消す。
    for (const auto& active : activeWaves_) {
        if (active.stopped || active.waveIndex >= waves_.size()) continue;
        for (const auto& spawn : waves_[active.waveIndex].enemies) {
            if (spawn.movePattern != kRailOvertakePattern) continue;
            const float age = active.elapsedTime - spawn.spawnTime;
            if (age < -kOvertakeWarningLead || age >= kOvertakeWarningEnd) continue;

            constexpr float kFade = 0.16f;
            const float alpha = std::clamp((std::min)(age + kOvertakeWarningLead, kOvertakeWarningEnd - age) / kFade, 0.0f, 1.0f);
            const auto kind = spawn.screenX < 0.0f ? OvertakeCue::Kind::kLeftEntry : OvertakeCue::Kind::kRightEntry;
            return {kind, {spawn.screenX < 0.0f ? 0.055f : 0.945f, 0.64f}, alpha};
        }
    }

    if (!camera_ || !enemyManager_) return {};
    const auto& viewProjection = camera_->GetViewProjectionMatrix();
    for (const auto& runtime : waveEnemies_) {
        if (!runtime.railOvertake || runtime.ended || !runtime.enemy || !enemyManager_->OwnsEnemy(runtime.enemy)) continue;
        const float charge = runtime.enemy->GetRearTurretCharge();
        if (charge <= 0.0f) continue;

        const ReepEngine::Vector3 point = runtime.enemy->GetShotOrigin();
        const auto clip = [&](int axis) {
            return point.x * viewProjection.m[0][axis] + point.y * viewProjection.m[1][axis]
                + point.z * viewProjection.m[2][axis] + viewProjection.m[3][axis];
        };
        const float w = clip(3);
        if (w <= kMinVectorLength) continue;
        const ReepEngine::Vector2 ndc{clip(0) / w, clip(1) / w};
        if (std::fabs(ndc.x) >= 1.0f || std::fabs(ndc.y) >= 1.0f) continue;

        return {OvertakeCue::Kind::kRearTurret, {0.5f + ndc.x * 0.5f, 0.5f - ndc.y * 0.5f}, charge};
    }
    return {};
}

ReepEngine::Vector3 EnemyWaveManager::ComputeOvertakePosition(float railDistance, float screenX, float screenY, float depth,
    float travelDuration, float age, ReepEngine::Vector3* forward) const {
    // 後方から前方へ抜けたあとも前進を続け、遠ざかってから退出する。
    constexpr float kRearDepth = -1.5f;
    const float t = std::clamp(age / (std::max)(0.1f, travelDuration), 0.0f, 1.0f);
    const float travel = t * (kOvertakeTravelInitialGain - kOvertakeTravelFalloff * t);
    const float side = screenX < 0.0f ? -1.0f : 1.0f;
    const float x = std::lerp(side * kOvertakeStartingLane, screenX, travel);
    const float y = std::lerp(kOvertakeStartingY, screenY, travel) + kOvertakeVerticalBobAmplitude * std::sin(age * kOvertakeVerticalBobRate);
    const float z = std::lerp(kRearDepth, depth, travel);

    ReepEngine::Vector3 position{};
    ReepEngine::Vector3 railForward{};
    ReepEngine::Vector3 right{};
    if (railRig_ && railRig_->HasGameplayRail()) {
        // レールに沿って曲がるときも機首と進行方向をそろえる。
        const auto frame = railRig_->SampleSceneryFrame(railDistance + z);
        position = TransformAnchorPosition(frame, x, y, 0.0f);
        railForward = {frame.m[2][0], frame.m[2][1], frame.m[2][2]};
        right = {frame.m[0][0], frame.m[0][1], frame.m[0][2]};
    } else {
        position = ComputeAnchorPosition(x, y, z);
        railForward = camera_ ? GetCameraForward(*camera_) : ReepEngine::Vector3{0.0f, 0.0f, 1.0f};
        right = camera_ ? GetCameraRight(*camera_) : ReepEngine::Vector3{1.0f, 0.0f, 0.0f};
    }
    if (forward) {
        const float lateralHeading = (screenX - side * kOvertakeStartingLane) * spawnWidth_ / (std::max)(1.0f, depth - kRearDepth);
        *forward = Normalize(AddVector3(railForward, ScaleVector3(right, lateralHeading)), railForward);
    }
    return position;
}

ReepEngine::Vector3 EnemyWaveManager::ComputeFormationPosition(const WaveEnemyRuntime& runtime, float railDistance,
    float age, ReepEngine::Vector3* forward) const {
    if (runtime.railOvertake) {
        return ComputeOvertakePosition(railDistance, runtime.screenX, runtime.screenY, runtime.depth,
            runtime.anchorHold + runtime.anchorExitDuration, age, forward);
    }
    const float exitTime = std::clamp((age - runtime.anchorHold) / runtime.anchorExitDuration, 0.0f, 1.0f);
    const float exitBlend = exitTime * exitTime;
    const float exitSide = runtime.screenX < 0.0f ? -1.0f : 1.0f;
    float laneScale = 1.0f;
    float depth = std::lerp(runtime.depth, runtime.depth * 0.5f, exitBlend) + runtime.formationForwardSpeed * age;
    if (runtime.formationApproachDepth > 0.0f && runtime.formationApproachDepth < runtime.depth && runtime.anchorHold > 0.0f) {
        // Reach the approach depth before peeling away. Match the initial drift and ease to a stop.
        const float approachDuration = runtime.anchorHold * 0.85f;
        const float t = std::clamp(age / approachDuration, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        const float initialTravel = std::clamp(-runtime.formationForwardSpeed * approachDuration,
            0.0f, runtime.depth - runtime.formationApproachDepth);
        depth = std::lerp(runtime.depth, runtime.formationApproachDepth, smooth) - initialTravel * t * (1.0f - t) * (1.0f - t);
        // Tighten the lanes in proportion to depth so the drones stay in view as they close.
        // 発艦した編隊は接近しても左右の空域を分け、照準付近への集中を防ぐ。
        laneScale = (std::max)(depth / runtime.depth, runtime.formationLaneScaleFloor);
    }
    float laneX = runtime.screenX * laneScale;
    if (age < runtime.formationEntryDuration) {
        const float remaining = 1.0f - age / runtime.formationEntryDuration;
        laneX = std::lerp(laneX, GetFormationEntryLane(runtime.screenX), remaining * remaining);
    }
    const float x = std::lerp(laneX, exitSide * 1.45f, exitBlend);
    const float y = runtime.screenY * laneScale + 0.35f * exitBlend;
    if (railRig_ && railRig_->HasGameplayRail()) {
        return ComputeRailPosition(railDistance + depth, x, y, forward);
    }
    if (forward) *forward = camera_ ? GetCameraForward(*camera_) : ReepEngine::Vector3{0.0f, 0.0f, 1.0f};
    return ComputeAnchorPosition(x, y, depth);
}

void EnemyWaveManager::UpdateRailFormation(WaveEnemyRuntime& runtime, float deltaTime) {
    Enemy& enemy = *runtime.enemy;
    const bool flying = enemy.CanAttack();
    if (flying) runtime.anchorAge += deltaTime;
    if (runtime.anchorAge >= runtime.anchorHold + runtime.anchorExitDuration) {
        EscapeWaveEnemy(runtime);
        return;
    }
    runtime.railDistance = railRig_ && railRig_->HasGameplayRail()
        ? railRig_->GetSceneryDistance() - GetBoostRailLag(runtime) : 0.0f;
    ReepEngine::Vector3 forward{};
    const ReepEngine::Vector3 position = ComputeFormationPosition(runtime, runtime.railDistance, runtime.anchorAge, &forward);
    if (flying && runtime.railOvertake) {
        // 追い越し後は小さなバンクと高度補正で飛行感を残す。発砲時も機首はそのまま。
        const float age = runtime.anchorAge;
        const float side = runtime.screenX < 0.0f ? -1.0f : 1.0f;
        const float bank = side * (0.10f * std::exp(-0.75f * age) + 0.024f * std::sin(1.9f * age));
        enemy.SetFlightPose(position, forward, 0.019f * std::sin(age * 1.9f), bank);
    } else if (flying) {
        enemy.SetPosition(position);
        enemy.SetForward(forward);
    } else {
        enemy.TranslateSpawnPath(SubtractVector3(position, runtime.railPosition));
    }
    runtime.railPosition = position;
}

bool EnemyWaveManager::TryGetFormationAimPoint(const AimReticleScreenRect& reticle, const ReepEngine::Vector3& muzzle,
    float bulletSpeed, float bulletLifetime, ReepEngine::Vector3& aimPoint) const {
    if (!reticle.valid || reticle.halfSizeUV.x <= 0.0f || reticle.halfSizeUV.y <= 0.0f
        || !camera_ || !enemyManager_ || !railRig_ || !railRig_->HasGameplayRail()
        || !std::isfinite(bulletSpeed) || bulletSpeed <= 0.0f
        || !std::isfinite(bulletLifetime) || bulletLifetime <= 0.0f) return false;
    const auto& projection = camera_->GetViewProjectionMatrix();
    const float railSpeed = railRig_->GetProjectileRailFrame().running ? railRig_->GetUnboostedRailSpeed() : 0.0f;
    float bestScore = 1.0f;
    bool found = false;
    for (const auto& runtime : waveEnemies_) {
        const Enemy* enemy = runtime.enemy;
        if (!runtime.railFormation || runtime.ended || !enemy || !enemyManager_->OwnsEnemy(enemy) || !enemy->CanAttack()) continue;
        const ReepEngine::Vector3 position = enemy->GetPosition();
        const auto clip = [&projection, &position](int axis) {
            return position.x * projection.m[0][axis] + position.y * projection.m[1][axis]
                + position.z * projection.m[2][axis] + projection.m[3][axis];
        };
        const float w = clip(3);
        if (w <= kMinVectorLength) continue;
        const ReepEngine::Vector2 uv{0.5f + 0.5f * clip(0) / w, 0.5f - 0.5f * clip(1) / w};
        const float score = (std::max)(std::fabs(uv.x - reticle.centerUV.x) / reticle.halfSizeUV.x,
            std::fabs(uv.y - reticle.centerUV.y) / reticle.halfSizeUV.y);
        if (!std::isfinite(score) || score >= bestScore) continue;

        // Solve the flight time once against the same path the formation uses.
        // Subsequent camera or rail changes cannot steer an already fired round.
        const auto predict = [&](float time) {
            return ComputeFormationPosition(runtime, runtime.railDistance + railSpeed * time, runtime.anchorAge + time);
        };
        const float horizon = (std::min)(bulletLifetime, runtime.anchorHold + runtime.anchorExitDuration - runtime.anchorAge);
        if (TryGetShotIntercept(predict, muzzle, bulletSpeed, horizon, aimPoint)) {
            bestScore = score;
            found = true;
        }
    }
    return found;
}

bool EnemyWaveManager::TryGetCursorAimPoint(const ReepEngine::Vector3& rayDirection, const ReepEngine::Vector3& muzzle,
    float bulletSpeed, float bulletLifetime, ReepEngine::Vector3& aimPoint) const {
    if (!camera_ || !enemyManager_ || !std::isfinite(bulletSpeed) || bulletSpeed <= 0.0f ||
        !std::isfinite(bulletLifetime) || bulletLifetime <= 0.0f) return false;

    const auto& viewWorld = camera_->GetViewWorldMatrix();
    const ReepEngine::Vector3 viewForward{viewWorld.m[2][0], viewWorld.m[2][1], viewWorld.m[2][2]};
    const float depthPerUnit = Dot(rayDirection, viewForward);
    if (!std::isfinite(depthPerUnit) || depthPerUnit <= kMinVectorLength) return false;
    const ReepEngine::Vector3 eye = camera_->GetViewTranslate();
    const ReepEngine::Vector3 rayOrigin = AddVector3(eye,
        ScaleVector3(rayDirection, camera_->GetNearClip() / depthPerUnit));
    const float rayLength = (camera_->GetFarClip() - camera_->GetNearClip()) / depthPerUnit;
    float nearest = rayLength;
    const Enemy* target = nullptr;
    const auto activeEnemies = enemyManager_->GetActiveEnemies();
    for (const Enemy* enemy : activeEnemies) {
        float distance = 0.0f;
        if (enemy->CanAttack() && TryIntersectEnemy(*enemy, rayOrigin, rayDirection, distance) && distance < nearest) {
            nearest = distance;
            target = enemy;
        }
    }
    if (!target) {
        // Convert 12 pixels at 720p to a world-space margin at each enemy's depth.
        constexpr float kAimMarginPixels = 12.0f;
        constexpr float kAimReferenceHeightPixels = 720.0f;
        constexpr float kAimMarginNdc = 2.0f * kAimMarginPixels / kAimReferenceHeightPixels;
        const float marginPerDepth = kAimMarginNdc / camera_->GetProjectionMatrix().m[1][1];
        float bestMarginFraction = 1.0f;
        for (const Enemy* enemy : activeEnemies) {
            if (!enemy->CanAttack()) continue;
            const float depth = Dot(SubtractVector3(enemy->GetPosition(), eye), viewForward);
            if (depth < camera_->GetNearClip() || depth > camera_->GetFarClip()) continue;

            const float padding = depth * marginPerDepth;
            float distance = 0.0f;
            if (!TryIntersectEnemy(*enemy, rayOrigin, rayDirection, distance, padding * bestMarginFraction) ||
                distance >= rayLength) continue;

            // The least extra padding needed is the screen-space miss distance.
            float outside = 0.0f;
            float inside = bestMarginFraction;
            for (int iteration = 0; iteration < 6; ++iteration) {
                const float fraction = 0.5f * (outside + inside);
                float hitDistance = 0.0f;
                if (TryIntersectEnemy(*enemy, rayOrigin, rayDirection, hitDistance, padding * fraction) &&
                    hitDistance < rayLength) {
                    inside = fraction;
                } else {
                    outside = fraction;
                }
            }
            if (!target || inside < bestMarginFraction || distance < nearest) {
                bestMarginFraction = inside;
                nearest = distance;
                target = enemy;
            }
        }
    }
    const bool useEnemyDepthOnly = target == nullptr;
    if (useEnemyDepthOnly) {
        const ReepEngine::Vector3 viewRight{viewWorld.m[0][0], viewWorld.m[0][1], viewWorld.m[0][2]};
        const ReepEngine::Vector3 viewUp{viewWorld.m[1][0], viewWorld.m[1][1], viewWorld.m[1][2]};
        const auto& projection = camera_->GetProjectionMatrix();
        const float cursorX = Dot(rayDirection, viewRight) * projection.m[0][0] / depthPerUnit;
        const float cursorY = Dot(rayDirection, viewUp) * projection.m[1][1] / depthPerUnit;
        const float muzzleDepth = Dot(SubtractVector3(muzzle, eye), viewForward);
        const float aspect = camera_->GetAspectRatio();
        float bestScore = (std::numeric_limits<float>::max)();
        float bestDepth = camera_->GetFarClip();
        for (const Enemy* enemy : activeEnemies) {
            if (!enemy->CanAttack()) continue;
            const ReepEngine::Vector3 offset = SubtractVector3(enemy->GetPosition(), eye);
            const float depth = Dot(offset, viewForward);
            if (depth <= (std::max)(muzzleDepth, camera_->GetNearClip()) || depth >= camera_->GetFarClip()) continue;
            const float screenX = Dot(offset, viewRight) * projection.m[0][0] / depth;
            const float screenY = Dot(offset, viewUp) * projection.m[1][1] / depth;
            if (std::abs(screenX) > 1.0f || std::abs(screenY) > 1.0f) continue;

            const float x = (screenX - cursorX) * aspect;
            const float y = screenY - cursorY;
            const float score = x * x + y * y;
            if (score < bestScore || (score == bestScore && depth < bestDepth)) {
                bestScore = score;
                bestDepth = depth;
                target = enemy;
            }
        }
    }
    if (!target) return false;

    const ReepEngine::Vector3 playerForward = player_
        ? Normalize(player_->GetBaseForward(), viewForward) : viewForward;
    const auto tryIntercept = [&](const auto& predict, float horizon) {
        if (!useEnemyDepthOnly) return TryGetShotIntercept(predict, muzzle, bulletSpeed, horizon, aimPoint);
        const auto predictCursorPoint = [&](float time) {
            return GetCursorPointAtEnemyDepth(predict(time), eye, rayDirection, viewForward,
                depthPerUnit, muzzle, playerForward);
        };
        return TryGetShotIntercept(predictCursorPoint, muzzle, bulletSpeed, horizon, aimPoint);
    };

    const auto tracked = std::find_if(waveEnemies_.begin(), waveEnemies_.end(),
        [target](const WaveEnemyRuntime& runtime) { return !runtime.ended && runtime.enemy == target; });
    const float railSpeed = railRig_ && railRig_->GetProjectileRailFrame().running ? railRig_->GetUnboostedRailSpeed() : 0.0f;
    if (tracked != waveEnemies_.end()) {
        const auto& runtime = *tracked;
        if (runtime.railFormation) {
            const auto predict = [&](float time) {
                return ComputeFormationPosition(runtime, runtime.railDistance + railSpeed * time, runtime.anchorAge + time);
            };
            const float remaining = runtime.anchorHold + runtime.anchorExitDuration - runtime.anchorAge;
            return tryIntercept(predict, (std::min)(bulletLifetime, remaining));
        }
        if (screenAnchorEnabled_ && IsScreenAnchorMovePattern(runtime.movePattern)) {
            const bool canExit = runtime.anchorExiting || runtime.anchorHold > 0.0f;
            const float timeToExit = runtime.anchorExiting ? -runtime.anchorExitAge : GetScreenAnchorTimeUntilExit(runtime);
            const bool movingFrame = railSpeed > 0.0f && railRig_->UsesGameplayComposition();
            const float lag = GetBoostRailLag(runtime);
            const float currentDistance = movingFrame ? railRig_->GetSceneryDistance() - lag : 0.0f;
            ReepEngine::Matrix4x4 anchorFromRail{};
            if (movingFrame) {
                anchorFromRail = ReepEngine::matrixMath::Multipty(GetWaveAnchorFrame(lag),
                    ReepEngine::matrixMath::Inverse(railRig_->SampleSceneryFrame(currentDistance)));
            }
            const auto predict = [&](float time) {
                const ReepEngine::Vector2 lane = ComputeScreenAnchorLane(runtime, canExit ? time - timeToExit : 0.0f);
                if (!movingFrame) return ComputeAnchorPosition(lane.x, lane.y, runtime.depth, lag);

                // Carry the stable anchor frame along the future rail, including its offset.
                const auto frame = ReepEngine::matrixMath::Multipty(anchorFromRail,
                    railRig_->SampleSceneryFrame(currentDistance + railSpeed * time));
                return TransformAnchorPosition(frame, lane.x, lane.y, runtime.depth);
            };
            const float horizon = canExit ? (std::min)(bulletLifetime, timeToExit + runtime.anchorExitDuration) : bulletLifetime;
            return tryIntercept(predict, horizon);
        }
    }

    ReepEngine::Vector3 velocity = target->GetVelocity();
    if (tracked != waveEnemies_.end() && IsStraightApproachMovePattern(tracked->movePattern)) {
        const ReepEngine::Vector3 direction = tracked->hasLockedApproachDirection ? tracked->lockedApproachDirection
            : Normalize(SubtractVector3(ResolveApproachTarget(), target->GetPosition()), target->GetForward());
        velocity = AddVector3(velocity, ScaleVector3(direction, (std::max)(0.0f, approachSpeed_)));
    }
    const auto predict = [&](float time) {
        return AddVector3(target->GetPosition(), ScaleVector3(velocity, time));
    };
    return tryIntercept(predict, bulletLifetime);
}

void EnemyWaveManager::EscapeWaveEnemy(WaveEnemyRuntime& runtime) {
    MarkWaveEnemyEnded(runtime, WaveEnemyEndReason::kEscaped);
    if (laserController_) laserController_->ClearOwner(runtime.enemy);
    runtime.enemy->Kill();
    runtime.enemy = nullptr;
    ++despawnedOutOfCameraCount_;
}

void EnemyWaveManager::ClearTrackedWaveEnemies() {
    if (!enemyManager_) {
        waveEnemies_.clear();
        return;
    }

    const auto aliveEnemies = enemyManager_->GetActiveEnemies();
    for (const WaveEnemyRuntime& runtime : waveEnemies_) {
        if (laserController_) {
            laserController_->ClearOwner(runtime.enemy);
        }
        if (runtime.enemy && std::find(aliveEnemies.begin(), aliveEnemies.end(), runtime.enemy) != aliveEnemies.end()) {
            runtime.enemy->Kill();
        }
    }
    waveEnemies_.clear();
}

std::string EnemyWaveManager::TrimWaveText(const std::string& value) {
    const auto begin = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) { return std::isspace(ch) != 0; });
    const auto end = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) { return std::isspace(ch) != 0; }).base();
    if (begin >= end) {
        return {};
    }
    return std::string(begin, end);
}

std::string EnemyWaveManager::NormalizePattern(const std::string& pattern) {
    std::string normalized = TrimWaveText(pattern);
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return normalized;
}

bool EnemyWaveManager::IsHomingApproachMovePattern(const std::string& movePattern) const {
    const std::string normalized = NormalizePattern(movePattern);
    return normalized == "approachplayer" || normalized == "approach_player" || normalized == "approach-player";
}

bool EnemyWaveManager::IsStraightApproachMovePattern(const std::string& movePattern) const {
    const std::string normalized = NormalizePattern(movePattern);
    return normalized == "straightapproach" || normalized == "straight_approach" ||
        normalized == "forwardapproach" || normalized == "lockedforwardapproach";
}

bool EnemyWaveManager::RestartAutoStartWave(std::string& resultMessage) {
    if (!enabled_) {
        resultMessage = "GameMode auto wave skipped: EnemyWaveManager is disabled.";
        AddLog(resultMessage);
        return false;
    }

    StopAllWaves();
    const bool started = PlayWave(autoStartWaveId_, resultMessage);
    AddLog(std::string("GameMode auto start wave: ") + resultMessage);
    return started;
}

void EnemyWaveManager::AddLog(const std::string& message) {
    waveLog_.push_back(message);
    if (waveLog_.size() > kMaxWaveLogCount) {
        waveLog_.erase(waveLog_.begin(), waveLog_.begin() + (waveLog_.size() - kMaxWaveLogCount));
    }
}

void EnemyWaveManager::ResetManualWaveBuffer() {
    manualWaveIdBuffer_.fill('\0');
    constexpr const char* kDefaultWaveId = "wave_001";
    for (size_t i = 0; kDefaultWaveId[i] != '\0' && i + 1 < manualWaveIdBuffer_.size(); ++i) {
        manualWaveIdBuffer_[i] = kDefaultWaveId[i];
    }
}
