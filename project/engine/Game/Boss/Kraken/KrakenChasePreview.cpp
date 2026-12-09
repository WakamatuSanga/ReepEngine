#include "KrakenChasePreview.h"
#include "KrakenBodyBattle.h"
#include "KrakenChaseTrialReaction.h"

#include "Engine/Animation/Skeleton.h"
#include "Engine/Core/DirectXCommon.h"
#include "Engine/Core/GameViewport.h"
#include "Engine/Core/SrvManager.h"
#include "Engine/Game/Camera/RailShooterCameraRig.h"
#include "Engine/Game/Player/PlayerBulletManager.h"
#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Cloud/CloudSceneryLayout.h"
#include "Engine/Graphics/Effect/LockedWingSmokePass.h"
#include "Engine/Graphics/Model/GltfSkeletonLoader.h"
#include "Engine/Graphics/Model/GltfSkinnedModel.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Particle/GpuParticleEffectData.h"
#include "Engine/Graphics/Particle/GpuParticleSystem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
constexpr float kInitialRiseDuration = 1.95f;
constexpr float kSingleCloudRiseDuration = 2.85f;
constexpr float kFinalDepartureDuration = 0.65f;
constexpr float kRouteEnd = 8.4f;
constexpr float kTrialRouteEnd = 10.8f;
constexpr float kTrialRetreatStart = 5.35f;
constexpr float kTrialRetreatDuration = 3.90f;
constexpr int kTrialRoarBurstCount = 7;
constexpr float kTrialRoarBurstInterval = 0.183f;
constexpr float kMaxTrialReactionStepSeconds = 1.0f / 15.0f;
constexpr int kExitEnd = 13;
constexpr int kRailSamplesPerSecond = 8;
constexpr float kGlide = 6.25f;
constexpr float kModelScale = 0.82f;
constexpr ReepEngine::Vector3 kHeadCenter{0.0f, 5.1f, 0.0f};
constexpr float kRefinedModelScale = 0.68f;
constexpr float kRadians = std::numbers::pi_v<float> / 180.0f;
constexpr float kTau = 2.0f * std::numbers::pi_v<float>;
constexpr float kParallelSwimStart = 5.30f;
constexpr float kSecondDepartureInterval = 1.84f;
constexpr float kFinCruiseSpeed = 4.60f;
constexpr float kChaseLeadGain = 33.6f;
constexpr float kCloudTurnStart = 6.55f;
constexpr float kMaximumApproachGapScale = 1.35f;
constexpr float kApproachLateralScale = 1.35f;
constexpr float kLateralDepartureStart = 6.55f;
constexpr float kFlankPoseFadeStart = 6.55f;
struct ChaseTimeWindow {
    float startSeconds;
    float endSeconds;
};
constexpr ChaseTimeWindow kClosePassApproach{4.15f, 5.35f};
constexpr ChaseTimeWindow kClosePassRelease{6.15f, 6.85f};
constexpr ChaseTimeWindow kSecondPassSurge{0.26f, 1.34f};
constexpr float kSecondPassSurgeDistance = 14.0f;

struct ChaseOffset {
    ChaseTimeWindow window;
    float distance;
};
constexpr ChaseOffset kTrialSweepLeft{{0.5f, 2.6f}, -10.0f};
constexpr ChaseOffset kTrialSweepRight{{2.75f, 5.6f}, 12.5f};
constexpr ChaseOffset kTrialClimb{{2.2f, 4.5f}, 2.0f};
constexpr ChaseOffset kTrialDescent{{5.7f, 9.0f}, 2.8f};
constexpr ChaseOffset kTrialApproach{{1.15f, 4.8f}, 16.0f};
constexpr ChaseOffset kTrialRetreatLeft{{0.50f, 4.05f}, 11.5f};
constexpr float kTrialInitialLead = 19.0f;
constexpr float kTrialRetreatLead = 24.0f;
constexpr ChaseTimeWindow kCarrierOpeningRise{.15f, .95f};
constexpr ChaseTimeWindow kCarrierOpeningFade{1.8f, 2.8f};
constexpr ChaseTimeWindow kCrossingOpeningRise{-1.18f, -0.47f};
constexpr ChaseTimeWindow kCrossingOpeningFade{-0.04f, 1.27f};

constexpr float kNominalCloudEntry = 9.60f;
constexpr float kCloudExitDuration = 6.40f;
constexpr int kRailSampleEnd = 37;
constexpr float kDiveRejoin = 3.10f;
constexpr float kNextParallel = 8.35f;
constexpr float kSecondEntrySpacing = 13.15f;
constexpr float kFinalParallelDuration = 1.75f;
constexpr float kExtendedTentacleLength = 1.45f;
constexpr const char* kSquidPath = "resources/final_boss/kraken_chase_squid.gltf";
constexpr size_t kFinRows = 37;
constexpr size_t kArmCount = 8;
constexpr size_t kArmSegments = 72;
constexpr float kOpeningLead = 0.53f;
constexpr float kCloudWakeDelay = 2.02f;
constexpr float kWispInterval = 1.0f / 15.0f;
constexpr size_t kWakeWispCount = 9;

float Ease(float from, float to, float time) {
    const float u = std::clamp((time - from) / (to - from), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

ReepEngine::Vector3 FrameAxis(const ReepEngine::Matrix4x4& frame, int axis) {
    return { frame.m[axis][0], frame.m[axis][1], frame.m[axis][2] };
}

ReepEngine::Vector3 RouteDisplacement(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

ReepEngine::Vector3 LerpPosition(const ReepEngine::Vector3& from, const ReepEngine::Vector3& to, float weight) {
    return { std::lerp(from.x, to.x, weight), std::lerp(from.y, to.y, weight),
        std::lerp(from.z, to.z, weight) };
}

float Dot(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

ReepEngine::Vector3 TransformPoint(const ReepEngine::Vector3& p, const ReepEngine::Matrix4x4& frame) {
    return {
        frame.m[3][0] + p.x * frame.m[0][0] + p.y * frame.m[1][0] + p.z * frame.m[2][0],
        frame.m[3][1] + p.x * frame.m[0][1] + p.y * frame.m[1][1] + p.z * frame.m[2][1],
        frame.m[3][2] + p.x * frame.m[0][2] + p.y * frame.m[1][2] + p.z * frame.m[2][2],
    };
}

struct CloudReturnRoute {
    ReepEngine::Matrix4x4 bankFrame{};
    ReepEngine::Vector3 radius{};
    float entryTime = 0.0f;
    float side = -1.0f;

    bool IsValid() const { return entryTime > 0.0f; }

    ReepEngine::Vector3 Position(float time, float railSpeed, float finAdvance) const {
        const float sinceEntry = time - entryTime;
        const float emerge = Ease(1.0f, 2.85f, sinceEntry);
        const float exit = Ease(4.25f, 7.2f, sinceEntry);
        const float lateral = radius.x * (0.03f + 1.03f * emerge) - 92.0f * exit;
        const float height = radius.y * (0.28f + 0.38f * emerge - 0.12f * Ease(3.5f, 4.6f, sinceEntry));
        return TransformPoint({ lateral, height, railSpeed * sinceEntry + 0.05f * radius.z + finAdvance }, bankFrame);
    }

    ReepEngine::Vector3 DivePosition(float time, float railSpeed, float strokeAdvance) const {
        const float elapsed = time - entryTime;
        const float rise = Ease(0.90f, 3.10f, elapsed);
        const float inward = -side * radius.x * (0.06f + 1.29f * rise);
        const float height = radius.y * (0.22f - 0.30f * Ease(-1.25f, 0.65f, elapsed)
            + 0.81f * rise - 0.12f * Ease(3.2f, 5.0f, elapsed));
        return TransformPoint({ inward, height, railSpeed * elapsed + 0.05f * radius.z + strokeAdvance }, bankFrame);
    }
};

CloudReturnRoute FindCloudReturnRoute(const ReepEngine::Camera& camera, const RailShooterCameraRig& rail,
    float railDistance, float railSpeed, float sideBankTravel, float nominalEntry = kNominalCloudEntry, size_t lane = 0) {
    const auto& settings = renderStyleComparison::GetCloudSettings();
    if (!rail.IsCameraRigActive() || !renderStyleComparison::IsTargetBackground()
        || renderStyleComparison::GetSettings().presentation.stage < 3
        || !settings.depthLayout || !settings.volumetricBanks || !settings.enableCumulus) return {};

    const float lookAhead = railSpeed * (std::max)(0.0f, nominalEntry - kNominalCloudEntry);
    // 追撃開始時の実際の雲の配置から、突入先を選ぶ。
    const auto layout = CloudSceneryLayout::Build(&camera, &rail, settings, {}, lookAhead, sideBankTravel);
    const float entryRailDistance = railDistance + railSpeed * nominalEntry;
    const auto entryFrame = rail.SampleSceneryFrame(entryRailDistance);
    const auto origin = FrameAxis(entryFrame, 3);
    const auto forward = FrameAxis(entryFrame, 2);
    const auto right = FrameAxis(entryFrame, 0);
    constexpr float kTargetGap = 63.0f;
    float bestError = 35.0f;
    CloudReturnRoute route;
    // The layout stores a left and a right bank at each rail station.
    const float side = lane == 0 ? -1.0f : 1.0f;
    for (size_t i = lane; i < layout.centers.size(); i += 2) {
        const auto& center = layout.centers[i];
        const auto& radius = layout.radii[i];
        const ReepEngine::Vector3 bankPosition{ center.x, center.y, center.z };
        const auto offset = RouteDisplacement(bankPosition, origin);
        const float gap = Dot(offset, forward);
        const float error = std::abs(gap - kTargetGap);
        if (radius.w <= 0.25f || side * Dot(offset, right) <= 11.0f || error >= bestError) continue;

        bestError = error;
        route.bankFrame = rail.SampleSceneryFrame(entryRailDistance + gap);
        route.bankFrame.m[3][0] = center.x;
        route.bankFrame.m[3][1] = center.y;
        route.bankFrame.m[3][2] = center.z;
        route.radius = { radius.x, radius.y, radius.z };
        route.entryTime = nominalEntry + std::clamp((gap - kTargetGap) / railSpeed, -1.0f, 1.1f);
        route.side = side;
    }
    return route;
}

float FinPhase(float time) {
    return kTau * (1.14f * time + 0.018f * std::sin(1.35f * time));
}

float FinThrustOffset(float time) {
    // Forward speed peaks during the downstroke of the fins.
    return 0.48f * (std::cos(-2.62f) - std::cos(FinPhase(time) - 2.62f));
}

float SwimLead(float time) {
    // Integrate a short symmetric speed ramp, then cruise at the preview's rate.
    constexpr float kRampTime = 0.45f;
    const auto distance = [](float elapsed) {
        const float u = std::clamp(elapsed / kRampTime, 0.0f, 1.0f);
        return kRampTime * u * u * u * (1.0f - 0.5f * u) + (std::max)(0.0f, elapsed - kRampTime);
    };
    const float elapsed = time - kParallelSwimStart;
    return kFinCruiseSpeed * (distance(elapsed) - distance(elapsed - kChaseLeadGain / kFinCruiseSpeed));
}

// Integrated speed reduction while the player closes the approach gap by 15.5 units.
float ApproachGap(float time) {
    constexpr float kStart = 2.28f, kEnd = 5.30f;
    constexpr float kMaxSlowdown = 6.10f, kTotalLoss = 15.5f;
    constexpr float kCloseTime = kEnd - kStart;
    constexpr float kRampTime = kCloseTime - kTotalLoss / kMaxSlowdown;
    const auto integral = [](float x) {
        if (x >= kRampTime) return kMaxSlowdown * (x - 0.5f * kRampTime);
        const float u = x / kRampTime;
        return kMaxSlowdown * kRampTime * u * u * u * (1.0f - 0.5f * u);
    };
    if (time <= kStart) return 47.0f;
    if (time >= kEnd) return 31.5f;
    const float u = time - kStart;
    const float loss = u <= 0.5f * kCloseTime ? integral(u) : kTotalLoss - integral(kCloseTime - u);
    return 47.0f - loss;
}

ReepEngine::Vector3 RouteRotation(float time) {
    const float yaw = -9.0f - 42.0f * Ease(0.6f, 2.15f, time) + 33.0f * Ease(2.95f, 4.4f, time)
        - 24.0f * Ease(4.63f, 5.65f, time) + 24.0f * Ease(6.25f, 7.4f, time);
    const float pitch = 11.0f * (1.0f - Ease(0.7f, 2.3f, time)) + 4.0f * Ease(6.3f, 7.5f, time);
    const float roll = -9.0f * Ease(0.8f, 2.0f, time) * (1.0f - Ease(3.3f, 4.9f, time));
    return { -pitch * kRadians, -yaw * kRadians, roll * kRadians };
}

void ApplyWorldTransform(ReepEngine::Object3d& object, const ReepEngine::Matrix4x4& world, float scale) {
    ReepEngine::Matrix4x4 rotation = ReepEngine::matrixMath::MakeIdentity4x4();
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            rotation.m[row][column] = world.m[row][column] / scale;
        }
    }
    object.SetScale({ scale, scale, scale });
    object.SetRotate(ReepEngine::matrixMath::ExtractEulerXYZ(rotation));
    object.SetTranslate({ world.m[3][0], world.m[3][1], world.m[3][2] });
    object.Update();
}

struct SkinnedPart {
    std::unique_ptr<ReepEngine::Skeleton> skeleton;
    std::unique_ptr<ReepEngine::GltfSkinnedModel> model;
    std::unique_ptr<ReepEngine::Object3d> object;

    bool Load(ReepEngine::ModelCommon& modelCommon, ReepEngine::Object3dCommon& objectCommon, ReepEngine::Camera& camera, const char* path) {
        skeleton = ReepEngine::GltfSkeletonLoader::LoadFromFile(path);
        if (!skeleton) return false;
        skeleton->UpdateWorldTransforms();
        model = std::make_unique<ReepEngine::GltfSkinnedModel>();
        if (!model->Initialize(&modelCommon, skeleton.get(), path)) return false;
        model->SetUseComputeOutputVertices(true);
        object = std::make_unique<ReepEngine::Object3d>();
        object->Initialize(&objectCommon);
        if (!object->IsValid()) return false;
        object->SetModel(model->GetModel());
        object->SetCamera(&camera);
        object->SetEnvironmentMapEnabled(false);
        return true;
    }

    void Draw(ReepEngine::Object3dCommon& common, bool cloudOccludable) const {
        model->DispatchComputeSkinning(common.GetDxCommon()->GetCommandList());
        if (cloudOccludable) common.CommonDrawCloudOccludableSetting();
        else common.CommonDrawSetting();
        object->Draw();
    }
};

struct SquidSwimRig {
    struct PoseJoint {
        size_t index{};
        ReepEngine::Matrix4x4 bind{};
    };

    struct Arm {
        std::array<PoseJoint, kArmSegments + 1> joints;
        float sectionLength{};
    };

    std::array<std::array<PoseJoint, kFinRows>, 2> fins;
    std::array<Arm, kArmCount> arms;

    bool Bind(const ReepEngine::Skeleton& skeleton) {
        const auto find = [&](const std::string& name, PoseJoint& joint) {
            const int index = skeleton.FindJointIndex(name);
            if (index < 0) return false;
            joint.index = static_cast<size_t>(index);
            joint.bind = skeleton.GetJoints()[joint.index].skeletonSpaceMatrix;
            return true;
        };
        for (size_t side = 0; side < fins.size(); ++side) {
            const std::string prefix = side == 0 ? "Fin_L_" : "Fin_R_";
            for (size_t row = 0; row < kFinRows; ++row) {
                if (!find(prefix + std::to_string(row), fins[side][row])) return false;
            }
        }
        for (size_t arm = 0; arm < arms.size(); ++arm) {
            const std::string prefix = "Arm_" + std::to_string(arm) + "_";
            auto& armRig = arms[arm];
            for (size_t segment = 0; segment < armRig.joints.size(); ++segment) {
                if (!find(prefix + std::to_string(segment), armRig.joints[segment])) return false;
            }
            const auto& first = armRig.joints.front().bind;
            const auto& last = armRig.joints.back().bind;
            const float length = Dot(RouteDisplacement(FrameAxis(last, 3), FrameAxis(first, 3)), FrameAxis(first, 2));
            if (!std::isfinite(length) || length <= 0.0f) return false;
            armRig.sectionLength = length / static_cast<float>(kArmSegments);
        }
        return true;
    }

    ReepEngine::Vector3 GetMouthCenter(const ReepEngine::Skeleton& skeleton) const {
        // The mouth has no joint. Use the center of the eight animated sockets.
        ReepEngine::Vector3 center{};
        for (const auto& arm : arms) {
            const auto root = FrameAxis(skeleton.GetJoints()[arm.joints.front().index].skeletonSpaceMatrix, 3);
            center.x += root.x;
            center.y += root.y;
            center.z += root.z;
        }
        const float count = static_cast<float>(arms.size());
        return {center.x / count, center.y / count, center.z / count};
    }

    void Apply(ReepEngine::Skeleton& skeleton, float time, float tentacleLength, float stagger = 0.0f, float spread = 0.0f) const {
        const float phase = FinPhase(time);
        for (size_t side = 0; side < fins.size(); ++side) {
            const float sign = side == 0 ? -1.0f : 1.0f;
            for (size_t row = 0; row < kFinRows; ++row) {
                const auto& joint = fins[side][row];
                const float axial = static_cast<float>(row) / static_cast<float>(kFinRows - 1);
                const float wave = phase - 2.60f * (1.0f - axial);
                const float pitch = 0.77f * std::sin(wave + sign * 0.11f)
                    * (0.83f + 0.17f * std::sin(std::numbers::pi_v<float> * axial));
                ReepEngine::Matrix4x4 bend = ReepEngine::matrixMath::MakeRotateY(sign * pitch);
                // Match the preview's small sweep along the mantle as the fin bends.
                bend.m[0][1] = sign * 0.13f * std::sin(wave - 0.7f);
                skeleton.SetJointSkeletonSpaceMatrix(joint.index, ReepEngine::matrixMath::Multipty(bend, joint.bind));
            }
        }
        for (size_t arm = 0; arm < arms.size(); ++arm) {
            ApplyArm(skeleton, arms[arm], kTau * 0.61f * time + 2.40f * static_cast<float>(arm), tentacleLength, stagger, spread);
        }
    }

private:
    static ReepEngine::Vector3 Unit(const ReepEngine::Vector3& v) {
        const float inverseLength = 1.0f / std::sqrt(Dot(v, v));
        return { v.x * inverseLength, v.y * inverseLength, v.z * inverseLength };
    }

    static void ApplyArm(ReepEngine::Skeleton& skeleton, const Arm& arm, float phase, float lengthScale,
        float stagger, float spread) {
        const float step = arm.sectionLength * lengthScale;
        float spreadX = 0.0f;
        float spreadY = 0.0f;
        float fanDelay = 0.0f;
        float fanWidth = 1.0f;
        if (spread > 0.0f) {
            const auto& root = arm.joints.front().bind;
            const auto socket = FrameAxis(root, 3);
            const float radius = std::hypot(socket.x, socket.z);
            if (radius > 0.001f) {
                const ReepEngine::Vector3 radial{socket.x / radius, 0.0f, socket.z / radius};
                spreadX = Dot(radial, FrameAxis(root, 0));
                spreadY = Dot(radial, FrameAxis(root, 1));
                // 左右の触手が時間差で開き、咆哮の向きに沿って流れる。
                fanDelay = 0.14f * (1.0f + radial.x);
                fanWidth = 0.78f - 0.32f * radial.x;
            }
        }
        ReepEngine::Vector3 previousTangent{ 0.0f, 0.0f, 1.0f };
        ReepEngine::Vector3 arc{};
        for (size_t segment = 0; segment < arm.joints.size(); ++segment) {
            const auto& joint = arm.joints[segment];
            const float along = static_cast<float>(segment) / static_cast<float>(kArmSegments);
            const float distance = static_cast<float>(segment) * arm.sectionLength;
            const float influence = Ease(0.0f, 0.42f, distance) * (0.84f + 0.16f * along);
            // The bend travels out from the socket, while the swim phase and arc length stay continuous.
            const float wave = phase - 5.8f * along - 1.0f * stagger * along * along;
            const float incoming = 0.43f * along + fanDelay;
            const float open = 1.50f * fanWidth * (1.0f - 0.38f * along * along)
                * Ease(incoming, incoming + 0.36f, spread);
            const auto tangent = Unit({0.40f * influence * std::sin(wave) + open * spreadX,
                0.35f * influence * std::cos(wave - 0.50f) + open * spreadY, 1.0f});
            if (segment != 0) {
                // Walk from the socket along the curve so the bend stays continuous.
                arc.x += 0.5f * step * (previousTangent.x + tangent.x);
                arc.y += 0.5f * step * (previousTangent.y + tangent.y);
                arc.z += 0.5f * step * (previousTangent.z + tangent.z);
            }
            previousTangent = tangent;
            const auto localX = Unit({ 1.0f - tangent.x * tangent.x,
                -tangent.x * tangent.y, -tangent.x * tangent.z });
            const auto localY = ReepEngine::matrixMath::Cross(tangent, localX);
            const ReepEngine::Matrix4x4 motion{ {
                { localX.x, localX.y, localX.z, 0.0f },
                { localY.x, localY.y, localY.z, 0.0f },
                { tangent.x, tangent.y, tangent.z, 0.0f },
                { arc.x, arc.y, arc.z - distance, 1.0f },
            } };
            skeleton.SetJointSkeletonSpaceMatrix(joint.index, ReepEngine::matrixMath::Multipty(motion, joint.bind));
        }
    }
};
}

struct KrakenChasePreview::Impl {
    SkinnedPart body;
    SquidSwimRig swimRig;
    ReepEngine::Object3dCommon* objectCommon = nullptr;
    const char* loadError = nullptr;
    bool loadAttempted = false;
    bool active = false;
    bool hasBattlePose = false;
    bool damageTrial = false;
    KrakenChaseTrialReaction reaction;
    std::unique_ptr<ReepEngine::GpuParticleSystem> roarWind;
    bool roarWindActive = false;
    int roarBurstCount = 0;
    ReepEngine::Vector3 trialMouth{};
    ReepEngine::Matrix4x4 trialPoseWorld{};
    float trialRetreatStartedAt = 0.0f;
    float time = 0.0f;
    float opacity = 0.0f;
    float speed = 0.0f;
    float playerForwardAtStart = 0.0f;
    bool fromCarrierCapture = false;
    ReepEngine::Vector3 emergenceOrigin{};
    ReepEngine::Vector3 emergenceOffset{};
    float emergenceLead = 0.0f;
    size_t emergenceWisps = 0;
    bool cloudRouteRequested = false;
    bool cloudRouteUnavailable = false;
    bool twoCyclesRequested = false;
    float tentacleLength = 1.0f;
    CloudReturnRoute cloudRoute;
    CloudReturnRoute secondCloudRoute;
    float secondDeparture = 0.0f;
    struct CloudCrossing {
        ReepEngine::Vector3 position{};
        ReepEngine::Vector3 direction{};
        float entryTime = 0.0f;
        size_t emittedWisps = 0;
    };
    std::array<CloudCrossing, 2> crossings{};
    std::unique_ptr<ReepEngine::LockedWingSmokePass> cloudWake;
    std::array<ReepEngine::Matrix4x4, kRailSampleEnd * kRailSamplesPerSecond + 1> nominalRailFrames{};

    bool HasTwoCycles() const { return secondCloudRoute.IsValid(); }
    bool UsesTrialChaseRoute() const { return damageTrial && !cloudRoute.IsValid(); }
    float RouteDepartureTime() const { return UsesTrialChaseRoute() ? kTrialRouteEnd : kRouteEnd; }

    float EndTime() const {
        if (HasTwoCycles()) return secondCloudRoute.entryTime + kNextParallel + kFinalParallelDuration;
        return cloudRoute.IsValid() ? cloudRoute.entryTime + kCloudExitDuration : static_cast<float>(kExitEnd);
    }

    bool TrialTargetExposed() const {
        if (time < kInitialRiseDuration || time >= EndTime()) return false;
        if (!cloudRoute.IsValid()) return time < RouteDepartureTime();
        if (time < kCloudTurnStart) return true;
        if (!HasTwoCycles()) return time >= cloudRoute.entryTime + kSingleCloudRiseDuration;
        if (time < secondDeparture) return time >= cloudRoute.entryTime + kDiveRejoin;
        return time >= secondCloudRoute.entryTime + kDiveRejoin
            && time < EndTime() - kFinalDepartureDuration;
    }

    void PrepareTrialWind() {
        if (roarWind) return;
        auto wind = std::make_unique<ReepEngine::GpuParticleSystem>();
        if (!wind->Initialize(objectCommon->GetDxCommon(), ReepEngine::SrvManager::GetInstance())
            || !wind->SetAfterCloudRendering()) return;

        ReepEngine::gpuParticle::ParticleEffectData effect;
        auto type = ReepEngine::gpuParticle::MakeDefaultParticleEffectType(0);
        type.name = "Kraken trial roar";
        type.texturePath = "resources/particle/gradationLine.png";
        type.baseColor = type.startColor = {0.78f, 0.91f, 1.0f, 0.83f};
        type.endColor = {0.72f, 0.89f, 1.0f, 0.0f};
        type.lifeTimeMin = 0.28f;
        type.lifeTimeMax = 0.53f;
        type.speedMin = 24.0f;
        type.speedMax = 43.0f;
        type.startScale = type.endScale = 1.0f;
        type.gravity = 0.0f;
        type.drag = 0.6f;
        type.streakLength = 1.45f;
        type.streakWidth = 0.060f;
        type.affectedByInfluenceField = false;
        type.affectedByRailFlow = false;
        effect.particleTypes.push_back(type);

        auto outerWind = type;
        outerWind.name = "Kraken roar wake";
        outerWind.baseColor = outerWind.startColor = {0.63f, 0.82f, 0.97f, 0.38f};
        outerWind.lifeTimeMin = 0.47f;
        outerWind.lifeTimeMax = 0.78f;
        outerWind.speedMin = 13.0f;
        outerWind.speedMax = 26.0f;
        outerWind.streakWidth = 0.092f;
        outerWind.streakLength = 1.08f;
        effect.particleTypes.push_back(outerWind);

        ReepEngine::gpuParticle::Emitter idle;
        idle.enabled = false;
        idle.emitCount = 0;
        effect.emitters.push_back(idle);
        effect.runtime.useFreeListEmit = true;
        effect.runtime.maxActiveParticles = 224;
        effect.runtime.maxEmitPerFrame = 72;
        wind->ApplyEffectData(effect);
        wind->SetCounterReadbackEnabled(false);
        roarWind = std::move(wind);
    }

    void StopTrialWind() {
        if (roarWindActive) roarWind->ResetParticlePool();
        roarWindActive = false;
        roarBurstCount = 0;
    }

    void QueueTrialRoarWind() {
        if (!roarWind) return;
        constexpr struct RoarEmission {
            int coreCount;
            int fanCount;
        } kOpeningRoar{19, 9}, kSustainedRoar{6, 3};
        constexpr float kFanStartRadians = -1.8f;
        constexpr float kFanSweepRadians = 3.6f;
        constexpr float kBaseFanSpread = 0.66f;
        constexpr float kPeakFanSpreadGain = 0.08f;
        const bool opening = roarBurstCount == 0;
        ReepEngine::gpuParticle::ParticleEffectData burst;
        // 実際の口の向きから、芯の風と扇状に広がる薄い風を出す。
        const auto axis = FrameAxis(trialPoseWorld, 1);
        const auto right = FrameAxis(trialPoseWorld, 0);
        const auto up = FrameAxis(trialPoseWorld, 2);
        const auto direction = [&](float aside, float rise) {
            return ReepEngine::Vector3{-axis.x + aside * right.x + rise * up.x,
                -axis.y + aside * right.y + rise * up.y, -axis.z + aside * right.z + rise * up.z};
        };
        ReepEngine::gpuParticle::Emitter core;
        core.shape = ReepEngine::gpuParticle::EmitterShape::kCone;
        core.direction = direction(0.14f, -0.03f);
        core.radius = 0.11f;
        core.coneHeight = 0.72f;
        core.emitCount = (opening ? kOpeningRoar : kSustainedRoar).coreCount;
        burst.emitters.push_back(core);

        auto outerWind = core;
        outerWind.particleTypeIndex = 1;
        outerWind.radius = 0.24f;
        outerWind.emitCount = (opening ? kOpeningRoar : kSustainedRoar).fanCount;
        const float spread = kBaseFanSpread + kPeakFanSpreadGain * reaction.GetPeakProgress();
        constexpr int kFanSections = 5;
        for (int i = 0; i < kFanSections; ++i) {
            const float angle = kFanStartRadians + kFanSweepRadians * static_cast<float>(i) / (kFanSections - 1);
            outerWind.direction = direction(0.23f + spread * std::cos(angle), spread * 0.75f * std::sin(angle));
            burst.emitters.push_back(outerWind);
        }
        if (roarWind->QueueBurst(burst, trialMouth)) {
            roarWindActive = true;
            ++roarBurstCount;
        }
    }

    void UpdateTrialWind(float dt, const ReepEngine::Camera& camera) {
        if (!roarWindActive) return;
        const float peakTime = reaction.GetPeakProgress() * KrakenChaseTrialReaction::kPeakDuration;
        if (roarBurstCount < kTrialRoarBurstCount && peakTime >= kTrialRoarBurstInterval * roarBurstCount) {
            QueueTrialRoarWind();
        }
        roarWind->SetDeltaTime(dt);
        roarWind->Update(&camera);
    }

    void SetTentacleLength(float ratio) {
        tentacleLength = ratio;
        if (active && time < EndTime()) ApplyPose();
    }

    bool Load(ReepEngine::ModelCommon& modelCommon, ReepEngine::Object3dCommon& common, ReepEngine::Camera& camera) {
        loadAttempted = true;
        if (!body.Load(modelCommon, common, camera, kSquidPath)) {
            loadError = kSquidPath;
            return false;
        }
        if (!swimRig.Bind(*body.skeleton)) {
            loadError = "Fin / Arm joints";
            return false;
        }
        objectCommon = &common;
        return true;
    }

    ReepEngine::Matrix4x4 SampleNominalRailFrame(float at) const {
        const float sample = at * kRailSamplesPerSecond;
        const size_t before = (std::min)(static_cast<size_t>(sample), nominalRailFrames.size() - 2);
        const float fraction = sample - static_cast<float>(before);
        const auto& a = nominalRailFrames[before].m;
        const auto& b = nominalRailFrames[before + 1].m;
        const ReepEngine::Vector3 forward{
            std::lerp(a[2][0], b[2][0], fraction), std::lerp(a[2][1], b[2][1], fraction),
            std::lerp(a[2][2], b[2][2], fraction),
        };
        const ReepEngine::Vector3 rotation{
            std::atan2(-forward.y, std::hypot(forward.x, forward.z)), std::atan2(forward.x, forward.z), 0.0f,
        };
        const ReepEngine::Vector3 position{
            std::lerp(a[3][0], b[3][0], fraction), std::lerp(a[3][1], b[3][1], fraction),
            std::lerp(a[3][2], b[3][2], fraction),
        };
        return ReepEngine::matrixMath::MakeAffine({ 1.0f, 1.0f, 1.0f }, rotation, position);
    }

    float ClosePass(float at) const {
        return Ease(kClosePassApproach.startSeconds, kClosePassApproach.endSeconds, at) * (1.0f - Ease(kClosePassRelease.startSeconds, kClosePassRelease.endSeconds, at));
    }

    ReepEngine::Vector3 ParallelPosition(float at, const ReepEngine::Matrix4x4& nominal, float side, float finAdvance) const {
        const float secondStroke = at - secondDeparture;
        const float surge = side == cloudRoute.side
            ? kSecondPassSurgeDistance * Ease(kSecondPassSurge.startSeconds, kSecondPassSurge.endSeconds, secondStroke) : 0.0f;
        const float gap = playerForwardAtStart + 35.0f + finAdvance + surge;
        return TransformPoint({ side * 4.8f, 3.1f, gap }, nominal);
    }

    ReepEngine::Vector3 SampleCloudCycle(float at, const CloudReturnRoute& route, float departure, float finAdvance,
        const ReepEngine::Vector3& approach, const ReepEngine::Vector3& parallel) const {
        const auto aroundBank = route.DivePosition(at, speed, finAdvance);
        if (at <= route.entryTime) {
            return LerpPosition(approach, aroundBank, Ease(departure, route.entryTime, at));
        }
        const float rejoin = Ease(route.entryTime + kDiveRejoin, route.entryTime + kNextParallel, at);
        return LerpPosition(aroundBank, parallel, rejoin);
    }

    ReepEngine::Vector3 FlightPosition(float at, const ReepEngine::Matrix4x4& nominal, float finAdvance) const {
        const float departureTime = RouteDepartureTime();
        const float exitTime = cloudRoute.IsValid() ? 0.0f : (std::max)(0.0f, at - departureTime);
        const float gapScale = (std::min)(kMaximumApproachGapScale, speed / kGlide * 0.85f);
        const float lateral = -0.6f + 8.2f * Ease(0.75f, 3.45f, at) - 2.8f * Ease(3.7f, 5.8f, at)
            + 4.1f * Ease(kLateralDepartureStart, departureTime, at) + 1.5f * exitTime * exitTime;
        const float height = -15.0f + 19.0f * Ease(0.0f, kInitialRiseDuration, at) - 0.9f * Ease(4.4f, 5.85f, at)
            + 1.1f * Ease(6.45f, departureTime, at)
            - 1.25f * ClosePass(at);
        const float separation = HasTwoCycles() ? 9.0f * Ease(3.90f, 5.20f, at)
            : cloudRoute.IsValid() ? 9.0f * Ease(5.36f, 5.93f, at) : 0.0f;
        const float forward = playerForwardAtStart + 24.0f + separation
            + (ApproachGap(at) - 31.5f) * gapScale + SwimLead(at) + finAdvance + 1.8f * exitTime * exitTime;
        const float captureLead = fromCarrierCapture ? emergenceLead * (1.0f - Ease(6.1f, 9.8f, at)) : 0.0f;
        ReepEngine::Vector3 railPosition{kApproachLateralScale * lateral, height, forward + captureLead};
        if (UsesTrialChaseRoute()) {
            // 遠方を左から回り込み、咆哮後は自機との間隔を広げる。
            railPosition.x += kTrialSweepLeft.distance * Ease(kTrialSweepLeft.window.startSeconds, kTrialSweepLeft.window.endSeconds, at)
                + kTrialSweepRight.distance * Ease(kTrialSweepRight.window.startSeconds, kTrialSweepRight.window.endSeconds, at);
            railPosition.y += kTrialClimb.distance * Ease(kTrialClimb.window.startSeconds, kTrialClimb.window.endSeconds, at)
                - kTrialDescent.distance * Ease(kTrialDescent.window.startSeconds, kTrialDescent.window.endSeconds, at);
            railPosition.z += kTrialInitialLead - kTrialApproach.distance * Ease(kTrialApproach.window.startSeconds, kTrialApproach.window.endSeconds, at);
            if (trialRetreatStartedAt > 0.0f) {
                railPosition.x -= kTrialRetreatLeft.distance * Ease(trialRetreatStartedAt + kTrialRetreatLeft.window.startSeconds,
                    trialRetreatStartedAt + kTrialRetreatLeft.window.endSeconds, at);
                railPosition.z += kTrialRetreatLead * Ease(trialRetreatStartedAt, trialRetreatStartedAt + kTrialRetreatDuration, at);
            }
        }
        auto approach = TransformPoint(railPosition, nominal);
        if (fromCarrierCapture) {
            const float weight = 1.0f - Ease(1.75f, 5.1f, at);
            approach = LerpPosition(approach, TransformPoint(emergenceOffset, nominal), weight);
            // 雲を抜けるまでは母艦が沈んだ地点を中心に、ひれの推進を徐々に追撃へつなぐ。
            approach.y += weight * (height + 15.0f);
            const auto front = FrameAxis(nominal, 2);
            const float lead = weight * (4.2f * Ease(.55f, 2.8f, at) + finAdvance);
            approach = {approach.x + front.x * lead, approach.y + front.y * lead, approach.z + front.z * lead};
        }
        if (!cloudRoute.IsValid()) return approach;

        if (HasTwoCycles()) {
            const auto firstParallel = ParallelPosition(at, nominal, cloudRoute.side, finAdvance);
            if (at < secondDeparture) {
                return SampleCloudCycle(at, cloudRoute, kCloudTurnStart, finAdvance, approach, firstParallel);
            }
            const auto secondParallel = ParallelPosition(at, nominal, secondCloudRoute.side, finAdvance);
            return SampleCloudCycle(at, secondCloudRoute, secondDeparture, finAdvance, firstParallel, secondParallel);
        }
        return LerpPosition(approach, cloudRoute.Position(at, speed, finAdvance), Ease(kCloudTurnStart, cloudRoute.entryTime, at));
    }

    ReepEngine::Vector3 FlightPosition(float at, const ReepEngine::Matrix4x4& nominal) const {
        return FlightPosition(at, nominal, FinThrustOffset(at));
    }

    ReepEngine::Vector3 FlightPosition(float at) const {
        return FlightPosition(at, SampleNominalRailFrame(at));
    }

    void PrepareCloudCrossings() {
        crossings = {};
        const std::array entries{ cloudRoute.entryTime, secondCloudRoute.entryTime };
        for (size_t i = 0; i < entries.size(); ++i) {
            if (entries[i] <= 0.0f) continue;
            auto& crossing = crossings[i];
            crossing.entryTime = entries[i];
            const float at = crossing.entryTime - kOpeningLead;
            crossing.position = FlightPosition(at);
            crossing.position.y += 1.1f;
            const auto travel = RouteDisplacement(FlightPosition(at + 0.06f), FlightPosition(at - 0.06f));
            const float length = std::hypot(travel.x, travel.y, travel.z);
            if (length > 0.0001f) crossing.direction = { travel.x / length, travel.y / length, travel.z / length };
        }
    }

    bool CloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const {
        if (!active || time >= EndTime()) return false;
        if (fromCarrierCapture && time < kCarrierOpeningFade.endSeconds) {
            const float strength = Ease(kCarrierOpeningRise.startSeconds, kCarrierOpeningRise.endSeconds, time) * (1.0f - Ease(kCarrierOpeningFade.startSeconds, kCarrierOpeningFade.endSeconds, time));
            if (strength > 0.0f) {
                centerRadius = {emergenceOrigin.x,emergenceOrigin.y - 2.0f,emergenceOrigin.z,5.5f + 4.3f * strength};
                directionStrength = {0,1,0,strength};
                return true;
            }
        }
        for (const auto& crossing : crossings) {
            if (crossing.entryTime <= 0.0f) continue;
            const float age = time - crossing.entryTime;
            const float opening = Ease(kCrossingOpeningRise.startSeconds, kCrossingOpeningRise.endSeconds, age);
            const float remaining = 1.0f - Ease(kCrossingOpeningFade.startSeconds, kCrossingOpeningFade.endSeconds, age);
            const float strength = opening * remaining;
            if (strength <= 0.0f) continue;
            const float radius = 11.0f * std::lerp(0.25f, 1.0f, opening) * std::lerp(0.22f, 1.0f, remaining);
            centerRadius = { crossing.position.x, crossing.position.y, crossing.position.z, radius };
            directionStrength = { crossing.direction.x, crossing.direction.y, crossing.direction.z, strength };
            return true;
        }
        return false;
    }

    void UpdateCloudWake(float elapsed) {
        if (!cloudWake || elapsed <= 0.0f) return;
        cloudWake->Update(elapsed);
        if (fromCarrierCapture) {
            for (; emergenceWisps < 14; ++emergenceWisps) {
                const float at = .85f + .105f * static_cast<float>(emergenceWisps);
                if (at > time) break;
                const auto bodyWorld = SampleBodyPose(at).world;
                const float azimuth = 2.40f * static_cast<float>(emergenceWisps);
                const auto p = TransformPoint({2.1f * std::cos(azimuth),2.5f,1.4f * std::sin(azimuth)},bodyWorld);
                cloudWake->EmitCloudWisp(p, {1.8f * std::cos(azimuth),.55f,1.6f * std::sin(azimuth)}, 4.65f, time-at);
            }
        }
        for (auto& crossing : crossings) {
            if (crossing.entryTime <= 0.0f) continue;
            const float start = crossing.entryTime + kCloudWakeDelay;
            for (auto& wisp = crossing.emittedWisps; wisp < kWakeWispCount; ++wisp) {
                const float at = start + static_cast<float>(wisp) * kWispInterval;
                if (at > time) break;
                // Sample the pose at emission time even when a frame spans several wisps.
                const auto bodyWorld = SampleBodyPose(at).world;
                const auto step = RouteDisplacement(FlightPosition(at), FlightPosition(at - 1.0f / 30.0f));
                const float phase = 1.72f * static_cast<float>(wisp);
                const float age = time - at;
                const auto mantle = TransformPoint({ 1.58f * std::cos(phase), 3.25f, 1.27f * std::sin(phase) }, bodyWorld);
                cloudWake->EmitCloudWisp(mantle, { step.x * 6.8f - 0.32f, step.y * 6.8f + 0.14f, step.z * 6.8f }, 4.55f, age);
                if (wisp % 2 != 0) {
                    const auto root = TransformPoint({ 0.85f * std::sin(phase), 0.44f, 0.65f }, bodyWorld);
                    cloudWake->EmitCloudWisp(root, { step.x * 3.6f - 0.48f, step.y * 3.6f + 0.22f, step.z * 3.6f }, 2.56f, age);
                }
            }
        }
    }

    ReepEngine::Vector3 CloudHeading(float at, const ReepEngine::Matrix4x4& nominal) const {
        constexpr float kStep = 0.025f;
        // Steer along the route independently of the short pulses of forward speed.
        const auto after = FlightPosition(at + kStep, SampleNominalRailFrame(at + kStep), 0.0f);
        const auto before = FlightPosition(at - kStep, SampleNominalRailFrame(at - kStep), 0.0f);
        const auto travel = RouteDisplacement(after, before);
        const float x = Dot(travel, FrameAxis(nominal, 0));
        const float y = Dot(travel, FrameAxis(nominal, 1));
        const float z = Dot(travel, FrameAxis(nominal, 2));
        return { -std::atan2(y, std::hypot(x, z)), std::atan2(x, z), 0.0f };
    }

    struct BodyPose {
        ReepEngine::Matrix4x4 world;
        float scale;
    };

    BodyPose SampleBodyPose(float at, float stagger = 0.0f) const {
        const auto nominal = SampleNominalRailFrame(at);
        const auto position = FlightPosition(at, nominal);
        auto orientation = RouteRotation(at);
        if (fromCarrierCapture) orientation.x -= .82f * (1.0f - Ease(.55f, 2.95f, at));
        const float flank = Ease(4.15f, 5.15f, at) * (1.0f - Ease(kFlankPoseFadeStart, 7.5f, at));
        const float headingBias = UsesTrialChaseRoute() ? 1.0f : Ease(kRouteEnd, 10.4f, at);
        orientation.y += kRadians * (14.0f * flank + 10.0f * headingBias);
        if (cloudRoute.IsValid() && at > kCloudTurnStart) {
            const float weight = Ease(kCloudTurnStart, kCloudTurnStart + 1.25f, at);
            const auto heading = CloudHeading(at, nominal);
            const auto earlier = CloudHeading(at - 0.35f, nominal);
            const float yawLag = std::remainder(earlier.y - heading.y, kTau) * weight;
            orientation.x = std::lerp(orientation.x, heading.x, weight);
            orientation.y = std::lerp(orientation.y, heading.y, weight);
            orientation.z = std::lerp(orientation.z, std::clamp(0.8f * yawLag, -0.42f, 0.42f), weight);
        }
        if (damageTrial) {
            const float aim = reaction.GetRoarSpread();
            const float peak = reaction.GetPeakProgress();
            const float exhale = std::sin(std::numbers::pi_v<float> * peak);
            const float returning = UsesTrialChaseRoute() && trialRetreatStartedAt > 0.0f
                ? Ease(trialRetreatStartedAt + 0.55f, trialRetreatStartedAt + 1.75f, at)
                    * (1.0f - Ease(trialRetreatStartedAt + 2.75f, trialRetreatStartedAt + 4.20f, at))
                : 0.0f;
            orientation.y -= 0.37f * aim + 0.18f * returning;
            orientation.x += -0.24f * aim + 0.21f * exhale;
            orientation.z -= 0.19f * aim + 0.13f * returning;
            if (UsesTrialChaseRoute()) {
                const float crossing = Ease(2.25f, 3.2f, at) * (1.0f - Ease(4.2f, 5.1f, at));
                orientation.y += 0.15f * crossing;
                orientation.z -= 0.22f * crossing;
            }
        }
        orientation.x -= 0.16f * stagger;
        orientation.z += 0.07f * stagger;
        // The exported model's mantle points along +Y. Rotate it into the
        // engine's +Z flight axis around the center of the head.
        const auto centerModel = ReepEngine::matrixMath::MakeTranslate({0.0f, -kHeadCenter.y, 0.0f});
        const auto bankTowardPlayer = ReepEngine::matrixMath::MakeRotateY(36.0f * flank * kRadians);
        const float departure = cloudRoute.IsValid() ? Ease(kCloudTurnStart, 7.15f, at) : 0.0f;
        const float scale = HasTwoCycles() ? kRefinedModelScale :
            kModelScale * (1.0f - (1.0f - departure) * 0.22f * ClosePass(at));
        const auto modelAxis = ReepEngine::matrixMath::MakeAffine({ scale, scale, scale },
            { (90.0f + 8.0f * flank) * kRadians, 0.0f, 0.0f }, {});
        const auto modelToFlight = ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::Multipty(centerModel, bankTowardPlayer), modelAxis);
        auto flightWorld = ReepEngine::matrixMath::Multipty(
            ReepEngine::matrixMath::MakeAffine({ 1.0f, 1.0f, 1.0f }, orientation, {}), nominal);
        flightWorld.m[3][0] = position.x;
        flightWorld.m[3][1] = position.y;
        flightWorld.m[3][2] = position.z;
        return { ReepEngine::matrixMath::Multipty(modelToFlight, flightWorld), scale };
    }

    void ApplyPose() {
        const float stagger = damageTrial ? reaction.GetStaggerWeight() : 0.0f;
        const float spread = damageTrial ? reaction.GetRoarSpread() : 0.0f;
        const auto pose = SampleBodyPose(time, stagger);
        const float exitFade = HasTwoCycles() ? 1.0f - Ease(EndTime() - kFinalDepartureDuration, EndTime(), time)
            : cloudRoute.IsValid() ? 1.0f : 1.0f - Ease(11.0f, kExitEnd, time);
        opacity = Ease(0.25f, 1.05f, time) * exitFade;
        swimRig.Apply(*body.skeleton, time, tentacleLength, stagger, spread);
        if (damageTrial) {
            trialMouth = TransformPoint(swimRig.GetMouthCenter(*body.skeleton), pose.world);
            trialPoseWorld = pose.world;
        }
        body.model->UpdateSkinning();
        body.model->SetOpacity(opacity);
        ApplyWorldTransform(*body.object, pose.world, pose.scale);
    }
};

KrakenChasePreview::KrakenChasePreview() : impl_(std::make_unique<Impl>()) {}
KrakenChasePreview::~KrakenChasePreview() = default;

bool KrakenChasePreview::Prepare(ReepEngine::ModelCommon& modelCommon, ReepEngine::Object3dCommon& objectCommon, ReepEngine::Camera& camera) {
    auto& state = *impl_;
    if (!state.loadAttempted) state.Load(modelCommon, objectCommon, camera);
    return state.objectCommon != nullptr;
}

bool KrakenChasePreview::Start(ReepEngine::ModelCommon& modelCommon, ReepEngine::Object3dCommon& objectCommon,
    ReepEngine::Camera& camera, const RailShooterCameraRig& rail, const ReepEngine::Vector3& playerPosition,
    float sideBankTravel, const ReepEngine::Vector3* carrierEmergence, bool damageTrial) {
    auto& state = *impl_;
    const auto frame = rail.GetProjectileRailFrame();
    const float railSpeed = rail.GetBaseRailSpeed() * rail.GetExistingRailSpeedScale();
    if (!frame.valid || !frame.gameModeActive || !(railSpeed > 0.0f)) return false;
    if (!Prepare(modelCommon, objectCommon, camera)) return false;

    // Snapshot the nominal rail path once, including its bends. Subsequent
    // player input, boosts and camera offsets cannot change this trajectory.
    for (size_t i = 0; i < state.nominalRailFrames.size(); ++i) {
        const float distance = frame.railDistance + railSpeed * static_cast<float>(i) / kRailSamplesPerSecond;
        state.nominalRailFrames[i] = rail.SampleSceneryFrame(distance);
    }
    const auto& basis = state.nominalRailFrames.front();
    const auto origin = FrameAxis(basis, 3);
    const auto forward = FrameAxis(basis, 2);
    state.playerForwardAtStart = Dot(RouteDisplacement(playerPosition, origin), forward);
    state.speed = railSpeed;
    state.fromCarrierCapture = carrierEmergence != nullptr;
    state.emergenceWisps = 0;
    state.emergenceLead = 0.0f;
    if (carrierEmergence) {
        state.emergenceOrigin = *carrierEmergence;
        const auto offset = RouteDisplacement(*carrierEmergence, origin);
        state.emergenceOffset = {Dot(offset, FrameAxis(basis, 0)), Dot(offset, FrameAxis(basis, 1)) - 15.0f,
            Dot(offset, forward)};
        state.emergenceLead = (std::max)(0.0f, state.emergenceOffset.z - state.playerForwardAtStart - 28.0f);
    }
    state.cloudRoute = state.cloudRouteRequested
        ? FindCloudReturnRoute(camera, rail, frame.railDistance, railSpeed, sideBankTravel)
        : CloudReturnRoute{};
    state.cloudRouteUnavailable = state.cloudRouteRequested && !state.cloudRoute.IsValid();
    state.secondCloudRoute = {};
    state.secondDeparture = 0.0f;
    if (state.twoCyclesRequested && state.cloudRoute.IsValid()) {
        state.secondCloudRoute = FindCloudReturnRoute(camera, rail, frame.railDistance, railSpeed, sideBankTravel,
            state.cloudRoute.entryTime + kSecondEntrySpacing, 1);
        const float nextDeparture = state.cloudRoute.entryTime + kNextParallel + 0.42f - kParallelSwimStart;
        state.secondDeparture = kParallelSwimStart
            + kSecondDepartureInterval * std::ceil(nextDeparture / kSecondDepartureInterval);
    }
    state.damageTrial = damageTrial;
    state.reaction = {};
    state.trialRetreatStartedAt = 0.0f;
    state.PrepareCloudCrossings();
    if ((state.fromCarrierCapture || state.cloudRoute.IsValid()) && !state.cloudWake) {
        state.cloudWake = std::make_unique<ReepEngine::LockedWingSmokePass>(
            *objectCommon.GetDxCommon(), *ReepEngine::SrvManager::GetInstance(), ReepEngine::LockedWingSmokePass::Style::kCloudWake);
    }
    if (state.cloudWake) state.cloudWake->Reset();
    state.time = 0.0f;
    state.active = true;
    state.hasBattlePose = false;
    state.StopTrialWind();
    if (damageTrial) state.PrepareTrialWind();
    state.ApplyPose();
    return true;
}

void KrakenChasePreview::Update(float deltaTime) {
    auto& state = *impl_;
    if (!state.active || state.time >= state.EndTime()) return;
    const float previous = state.time;
    state.time = (std::min)(state.time + deltaTime, state.EndTime());
    state.UpdateCloudWake(state.time - previous);
    if (!state.damageTrial && state.time < state.EndTime()) state.ApplyPose();
}

bool KrakenChasePreview::IsDamageTrialActive() const {
    return impl_->active && impl_->damageTrial;
}

void KrakenChasePreview::UpdateDamageTrial(float deltaTime, PlayerBulletManager& shots, ReepEngine::Camera& camera) {
    if (!IsDamageTrialActive()) return;
    auto& state = *impl_;
    const bool exposed = state.TrialTargetExposed();
    const float dt = std::clamp(deltaTime, 0.0f, kMaxTrialReactionStepSeconds);
    const bool enteredPeak = state.reaction.Advance(dt, exposed);
    if (state.reaction.CanAcceptDamage(exposed)) {
        const auto pose = state.SampleBodyPose(state.time);
        const auto center = TransformPoint(kHeadCenter, pose.world);
        const float radius = KrakenBodyBattle::kBodyRadius * pose.scale / kModelScale;
        int damage = 0;
        // The existing swept hit test consumes each normal shot once.
        while (state.reaction.CanAcceptDamage(exposed) &&
            shots.CheckHitAndKillFirstSphere(center, radius, nullptr, &damage, nullptr, nullptr, nullptr,
                nullptr, nullptr, PlayerBulletManager::PlayerProjectileType::kNormalShot)) {
            state.reaction.Hit(damage, exposed);
        }
    }
    using Phase = KrakenChaseTrialReaction::RoarPhase;
    const auto phase = state.reaction.GetPhase();
    // 攻撃が間に合えば咆哮の放出後に離れる。撃たない試走でも奥へ進む。
    if (state.UsesTrialChaseRoute() && state.trialRetreatStartedAt == 0.0f &&
        state.time >= kTrialRetreatStart && phase != Phase::kWindup && phase != Phase::kPeak) {
        state.trialRetreatStartedAt = state.time;
    }
    if (state.time < state.EndTime()) state.ApplyPose();
    if (enteredPeak && state.reaction.ConfirmRoar()) state.QueueTrialRoarWind();
    if (!state.reaction.CanAcceptDamage(exposed) || phase == Phase::kIdle) {
        state.StopTrialWind();
    } else {
        state.UpdateTrialWind(dt, camera);
    }
}

void KrakenChasePreview::DrawTrialRoarWind() const {
    const auto& state = *impl_;
    if (!IsDamageTrialActive() || !state.roarWindActive) return;
    auto* dx = state.objectCommon->GetDxCommon();
    const auto rtv = dx->GetRenderTextureRTV();
    const auto dsv = dx->GetDepthStencilView();
    dx->GetCommandList()->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
    state.roarWind->Draw();
}

void KrakenChasePreview::DrawTrialFocusLines(const ReepEngine::Camera& camera, const ReepEngine::GameViewport& viewport) const {
#ifdef USE_IMGUI
    if (!IsDamageTrialActive() || !ImGui::GetCurrentContext()) return;
    const float progress = impl_->reaction.GetWindupProgress();
    const auto& rect = viewport.GetGameViewportRect();
    if (progress <= 0.0f || rect.width <= 1.0f || rect.height <= 1.0f) return;
    const auto& m = camera.GetViewProjectionMatrix().m;
    const auto& p = impl_->trialMouth;
    const float clipW = p.x * m[0][3] + p.y * m[1][3] + p.z * m[2][3] + m[3][3];
    if (clipW <= 0.001f) return;
    const float clipX = p.x * m[0][0] + p.y * m[1][0] + p.z * m[2][0] + m[3][0];
    const float clipY = p.x * m[0][1] + p.y * m[1][1] + p.z * m[2][1] + m[3][1];
    const float mouthX = rect.left + rect.width * std::clamp(0.5f + 0.5f * clipX / clipW, 0.0f, 1.0f);
    const float mouthY = rect.top + rect.height * std::clamp(0.5f - 0.5f * clipY / clipW, 0.0f, 1.0f);
    const float alpha = 0.23f * Ease(0.15f, 0.65f, progress) * (1.0f - Ease(0.87f, 1.0f, progress));
    auto* lines = ImGui::GetForegroundDrawList();
    lines->PushClipRect({rect.left, rect.top}, {rect.left + rect.width, rect.top + rect.height}, true);
    constexpr int kFocusLineCount = 5;
    for (int i = 0; i < kFocusLineCount; ++i) {
        const float angle = (static_cast<float>(i) + 0.47f) * kTau / kFocusLineCount;
        const float x = std::cos(angle);
        const float y = std::sin(angle);
        const float edge = 0.495f / (std::max)(std::abs(x), std::abs(y));
        const float startX = rect.left + rect.width * (0.5f + x * edge);
        const float startY = rect.top + rect.height * (0.5f + y * edge);
        const float start = 0.015f + 0.095f * progress;
        const float end = start + 0.085f + 0.034f * static_cast<float>(i % 4);
        // Leave the center clear for the sight and projectiles.
        lines->AddLine({std::lerp(startX, mouthX, start), std::lerp(startY, mouthY, start)},
            {std::lerp(startX, mouthX, end), std::lerp(startY, mouthY, end)},
            ImGui::GetColorU32(ImVec4(0.75f, 0.92f, 1.0f, alpha)), i % 3 == 0 ? 1.55f : 0.9f);
    }
    lines->PopClipRect();
#else
    (void)camera;
    (void)viewport;
#endif
}

void KrakenChasePreview::SetBattlePose(const ReepEngine::Matrix4x4& railFrame, const ReepEngine::Vector3& center,
    float swimTime, float windup, float opacity) {
    auto& state = *impl_;
    if (!state.objectCommon) return;
    state.hasBattlePose = true;
    state.opacity = std::clamp(opacity, 0.0f, 1.0f);
    // 追撃と同じひれ・触手を使い、溜めの間は機首を起こして発射を予告する。
    const auto modelCenter = ReepEngine::matrixMath::MakeTranslate({0.0f, -5.1f, 0.0f});
    const float size = kModelScale;
    const auto modelAxis = ReepEngine::matrixMath::MakeAffine({size, size, size}, {90.0f * kRadians, 0.0f, 0.0f}, {});
    const ReepEngine::Vector3 angles{-0.24f * windup, 0.72f + 0.27f * std::sin(swimTime * 0.73f),
        0.09f * std::sin(swimTime * 0.73f)};
    auto flightWorld = ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::MakeAffine({1.0f, 1.0f, 1.0f}, angles, {}), railFrame);
    flightWorld.m[3][0] = center.x;
    flightWorld.m[3][1] = center.y;
    flightWorld.m[3][2] = center.z;
    state.swimRig.Apply(*state.body.skeleton, swimTime, state.tentacleLength);
    state.body.model->UpdateSkinning();
    state.body.model->SetOpacity(state.opacity);
    ApplyWorldTransform(*state.body.object, ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::Multipty(modelCenter, modelAxis), flightWorld), size);
}

void KrakenChasePreview::Draw() const {
    const auto& state = *impl_;
    if (state.hasBattlePose) {
        if (state.opacity > 0.0f) state.body.Draw(*state.objectCommon, true);
        return;
    }
    if (!state.active || state.time >= state.EndTime() || state.opacity <= 0.0f) return;
    const bool cloudOccludable = state.fromCarrierCapture || state.cloudRoute.IsValid();
    state.body.Draw(*state.objectCommon, cloudOccludable);
}

bool KrakenChasePreview::GetCloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const {
    return impl_->CloudOpening(centerRadius, directionStrength);
}

void KrakenChasePreview::DrawCloudWake(const ReepEngine::Camera& camera) const {
    const auto& state = *impl_;
    if (state.active && state.time < state.EndTime() && state.cloudWake) {
        state.cloudWake->Draw(camera);
    }
}

void KrakenChasePreview::ToggleTentacleLength() {
    const float next = impl_->tentacleLength == 1.0f ? kExtendedTentacleLength : 1.0f;
    impl_->SetTentacleLength(next);
}

void KrakenChasePreview::DrawImGui() {
#ifdef USE_IMGUI
    if (impl_->loadError) ImGui::Text("本体アセットの読み込みに失敗しました (%s)", impl_->loadError);
    auto& state = *impl_;
    ImGui::Checkbox("案C：奥の雲から再浮上（次回開始時）", &state.cloudRouteRequested);
    if (state.cloudRouteRequested) ImGui::Checkbox("雲の下を二周（次回開始時）", &state.twoCyclesRequested);
    if (ImGui::RadioButton("触手 1.00倍", state.tentacleLength == 1.0f)) state.SetTentacleLength(1.0f);
    ImGui::SameLine();
    if (ImGui::RadioButton("触手 1.45倍", state.tentacleLength == kExtendedTentacleLength)) {
        state.SetTentacleLength(kExtendedTentacleLength);
    }
    ImGui::TextUnformatted("同じ姿勢で比較するには Pause で停止して F8");
    if (!state.active) return;
    if (state.damageTrial) {
        using Phase = KrakenChaseTrialReaction::RoarPhase;
        const auto& reaction = state.reaction;
        const bool exposed = state.TrialTargetExposed();
        const char* status = reaction.GetHp() == 0 ? "HP 0"
            : state.time >= state.EndTime() ? "試走終了" : exposed ? "受付中" : "受付外";
        const char* roarPhase = reaction.GetPhase() == Phase::kWindup ? "溜め"
            : reaction.GetPhase() == Phase::kPeak ? "放出"
            : reaction.GetPhase() == Phase::kRecovery ? "復帰" : "待機";
        ImGui::Separator();
        ImGui::Text("F7 通常弾試走  HP %d / %d  確定ダメージ %d  %s",
            reaction.GetHp(), KrakenChaseTrialReaction::kMaxHp, reaction.GetTotalDamage(), status);
        ImGui::Text("ひるみ %d / %d  %s  %d 回", reaction.GetStaggerDamage(),
            KrakenChaseTrialReaction::kStaggerDamage, reaction.GetStaggerTime() > 0.0f ? "反応中"
            : reaction.GetCooldown() > 0.0f ? "再発待ち" : "待機", reaction.GetStaggerCount());
        ImGui::Text("咆哮 %d / %d  %s  %d / 1 回", reaction.GetRoarDamage(),
            KrakenChaseTrialReaction::kRoarDamage, roarPhase, reaction.GetRoarCount());
        ImGui::Separator();
    }

    if (state.cloudRouteUnavailable) {
        ImGui::TextUnformatted(state.UsesTrialChaseRoute()
            ? "利用できる立体雲が見つからないため、B案を再生中"
            : "利用できる立体雲が見つからないため、①を再生中");
    }
    const float time = state.time;
    if (state.twoCyclesRequested && state.cloudRoute.IsValid() && !state.HasTwoCycles()) {
        ImGui::TextUnformatted("改良候補に必要な奥の雲が見つからない場合は、案Cを再生します");
    }
    if (state.HasTwoCycles()) {
        const bool second = time >= state.secondDeparture;
        const auto& cycle = second ? state.secondCloudRoute : state.cloudRoute;
        const float departure = second ? state.secondDeparture : kCloudTurnStart;
        const float elapsed = time - cycle.entryTime;
        const char* phase = time >= state.EndTime() ? "検証終了・レール飛行中"
            : time < departure ? "並走・泳ぎ" : elapsed < 0.0f ? "斜め下へ潜行"
            : elapsed < 0.90f ? "雲の下を通過" : elapsed < kDiveRejoin ? "再浮上"
            : elapsed < kNextParallel ? "並走へ合流" : "遠方から並走";
        ImGui::Text("改良案 %d周目　%s  %.2f 秒", second ? 2 : 1, phase, time);
        return;
    }
    if (state.cloudRoute.IsValid() && time >= kCloudTurnStart) {
        const float sinceEntry = time - state.cloudRoute.entryTime;
        const char* phase = time >= state.EndTime() ? "検証終了・レール飛行中"
            : sinceEntry < 0.0f ? "奥の雲へ離脱" : sinceEntry < 1.0f ? "雲を通過"
            : sinceEntry < kSingleCloudRiseDuration ? "再浮上" : "遠方を飛行";
        ImGui::Text("案C　%s  %.2f 秒", phase, time);
        return;
    }
    if (state.UsesTrialChaseRoute()) {
        const char* phase = time >= state.EndTime() ? "検証終了・レール飛行中"
            : time < kInitialRiseDuration ? "遠方で浮上"
            : state.trialRetreatStartedAt > 0.0f ? "奥へ離脱" : "回り込み・並走";
        ImGui::Text("B案　%s  %.2f 秒", phase, time);
        return;
    }
    const char* phase = time < kInitialRiseDuration ? "浮上" : time < 4.4f ? "旋回・追撃"
        : time < kParallelSwimStart ? "並走" : time < kRouteEnd ? "ひれで前進"
        : time < kExitEnd ? "離脱" : "検証終了・レール飛行中";
    ImGui::Text("%s  %.2f 秒", phase, time);
#endif
}

bool KrakenChasePreview::IsActive() const { return impl_->active; }
bool KrakenChasePreview::IsFinished() const { return impl_->active && impl_->time >= impl_->EndTime(); }
void KrakenChasePreview::Stop() {
    impl_->active = false;
    impl_->damageTrial = false;
    impl_->reaction = {};
    impl_->StopTrialWind();
}
