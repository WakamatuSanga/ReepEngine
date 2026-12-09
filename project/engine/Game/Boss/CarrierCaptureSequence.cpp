#include "CarrierCaptureSequence.h"

#include "Engine/Core/DirectXCommon.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Effect/LockedWingSmokePass.h"
#include "Engine/Graphics/Model/Model.h"
#include "Engine/Graphics/Model/ModelManager.h"
#include "Engine/Graphics/Object3d/Object3d.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Sprite/Sprite.h"
#include "Engine/Graphics/Sprite/SpriteCommon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace {
constexpr float kSideCut = 2.15f;
constexpr float kBreakTime = 5.65f;
constexpr float kHullSinkStart = 6.20f;
constexpr float kSinkEnd = 9.40f;
constexpr float kLowerCut = 9.65f;
constexpr float kEmergenceTime = 10.15f;
constexpr float kReturnStart = 12.45f;
constexpr float kAircraftReturnTime = 13.55f;
constexpr float kEnd = 14.05f;
constexpr struct CaptureEffectSchedule {
    float firstWispSeconds;
    float firstSmokeSeconds;
    float wispIntervalSeconds;
    float smokeIntervalSeconds;
    float lastSmokeSeconds;
} kCaptureEffects{.82f, kBreakTime + .21f, .17f, .49f, 8.55f};

constexpr struct HullMotion {
    float gripStartSeconds;
    float gripEndSeconds;
    float gripDrop;
    ReepEngine::Vector3 sinkOffset;
    ReepEngine::Vector3 gripRotation;
    ReepEngine::Vector3 sinkRotation;
} kHullMotion{3.5f, 5.5f, -.45f, {-1.6f, 24.0f, 2.2f},
    {-.09f, .035f, .115f}, {.30f, 0.0f, .29f}};

constexpr struct SideCameraMotion {
    float pushEndSeconds;
    float sinkFollowStartSeconds;
    float breakJoltSeconds;
    ReepEngine::Vector3 position;
    ReepEngine::Vector3 motion;
    ReepEngine::Vector3 focus;
    float focusDrop;
    float joltHeight;
    int joltFrequency;
    float fovRadians;
} kSideCamera{6.2f, 6.35f, .47f, {-17.8f, 12.7f, -33.8f}, {2.4f, 5.1f, 2.6f},
    {0, -2.0f, 0}, 6.4f, .21f, 89, .51f};

constexpr struct LowerCameraMotion {
    float riseEndSeconds;
    ReepEngine::Vector3 position;
    ReepEngine::Vector3 riseOffset;
    ReepEngine::Vector3 focus;
    ReepEngine::Vector3 focusRiseOffset;
    float fovRadians;
} kLowerCamera{12.6f, {12.8f, 4.0f, -28.5f}, {1.5f, 3.8f, 3.8f},
    {0, -3.7f, 2.6f}, {0, 9.2f, 4.0f}, .53f};

constexpr struct ArmMotion {
    float appearanceSeconds;
    float gripStartSeconds;
    float gripEndSeconds;
    float growthSeconds;
    float followStart;
    float followEnd;
    float waveTimeRate;
    float waveLengthRate;
} kArmMotion{.68f, 3.35f, 5.32f, 2.9f, .18f, .66f, 4.6f, 7.2f};

constexpr struct DebrisMotion {
    float crackSeconds;
    float sinkBlendStartSeconds;
    float pullStartAgeSeconds;
    float pullEndAgeSeconds;
    float fadeStartAgeSeconds;
    float expireAgeSeconds;
} kDebrisMotion{.75f, 6.25f, .34f, 3.42f, 3.0f, 3.55f};

struct CloudOpeningWindow {
    float openStartSeconds;
    float openEndSeconds;
    float closeStartSeconds;
    float closeEndSeconds;
};
constexpr CloudOpeningWindow kLiftOpening{.75f, 1.9f, 2.0f, 3.7f};
constexpr CloudOpeningWindow kSinkOpening{6.6f, 7.55f, 8.8f, 9.75f};
constexpr float kMinimumCloudOpeningStrength = .001f;
constexpr ReepEngine::Vector3 kCloudOpeningOffset{0, -8.0f, 0};
constexpr float kCloudOpeningBaseRadius = 7.5f;
constexpr float kCloudOpeningRadiusGain = 4.2f;

constexpr struct LetterboxSettings {
    float heightRatio;
    float enterSeconds;
    float exitSeconds;
} kLetterbox{1.0f / 6.0f, 0.36f, 0.42f};
constexpr float kLetterboxEnd = kReturnStart + kLetterbox.exitSeconds;
constexpr float kTau = 2.0f * std::numbers::pi_v<float>;
constexpr std::size_t kArmCount = 4;
constexpr std::size_t kRings = 34;
constexpr std::size_t kRingSides = 12;
constexpr std::size_t kCups = 9;
constexpr std::size_t kCupSides = 8;
constexpr std::size_t kCupRings = 3;
constexpr std::size_t kHullChunks = 5;
constexpr std::size_t kFlyingShards = 22;
constexpr float kFlashTimes[]{kBreakTime, 5.84f, 6.04f, 6.23f};
constexpr ReepEngine::Vector3 kFlashPoints[]{{-5.0f,5.5f,-6.0f}, {-1.5f,5.0f,1.0f}, {-2.0f,4.9f,7.8f}, {5.0f,3.8f,-10.0f}};

float Ease(float first, float last, float t) {
    const float x = std::clamp((t - first) / (last - first), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// 黒帯は捕縛ムービーの時計だけで進め、カメラが戻り始めると同時に引く。
float LetterboxHeight(float viewportHeight, float time) {
    if (time <= 0.0f || time >= kLetterboxEnd || viewportHeight <= 0.0f) return 0.0f;
    const float enter = Ease(0.0f, kLetterbox.enterSeconds, time);
    const float exit = Ease(kReturnStart, kLetterboxEnd, time);
    // 補間の途中で0pxに丸まっても、終了フレームまでは黒帯を1px残す。
    constexpr float kMinimumVisibleBarPixels = 1.0f;
    return (std::max)(kMinimumVisibleBarPixels, std::round(viewportHeight * kLetterbox.heightRatio * enter * (1.0f - exit)));
}

ReepEngine::Vector3 Add(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
ReepEngine::Vector3 Sub(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
ReepEngine::Vector3 Scale(const ReepEngine::Vector3& v, float f) { return {v.x * f, v.y * f, v.z * f}; }
float Dot(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
ReepEngine::Vector3 Mix(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b, float u) { return Add(a, Scale(Sub(b, a), u)); }

ReepEngine::Vector3 Unit(const ReepEngine::Vector3& v, const ReepEngine::Vector3& fallback = {0, 1, 0}) {
    const float size = std::sqrt(Dot(v, v));
    return size > .0001f ? Scale(v, 1.0f / size) : fallback;
}

ReepEngine::Vector3 Axis(const ReepEngine::Matrix4x4& m, int row) { return {m.m[row][0], m.m[row][1], m.m[row][2]}; }
ReepEngine::Vector3 Rotate(const ReepEngine::Vector3& v, const ReepEngine::Matrix4x4& m) {
    return Add(Scale(Axis(m, 0), v.x), Add(Scale(Axis(m, 1), v.y), Scale(Axis(m, 2), v.z)));
}

ReepEngine::Vector3 LookAt(const ReepEngine::Vector3& origin, const ReepEngine::Vector3& target) {
    const auto toward = Sub(target, origin);
    return {-std::atan2(toward.y, std::hypot(toward.x, toward.z)), std::atan2(toward.x, toward.z), 0.0f};
}

ReepEngine::Vector3 MixAngles(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b, float u) {
    return {a.x + std::remainder(b.x - a.x, kTau) * u, a.y + std::remainder(b.y - a.y, kTau) * u,
        a.z + std::remainder(b.z - a.z, kTau) * u};
}

ReepEngine::Vector3 Cubic(const std::array<ReepEngine::Vector3, 9>& points, float u) {
    const float index = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(points.size() - 1);
    const auto i = (std::min)(static_cast<std::size_t>(index), points.size() - 2);
    const float t = index - static_cast<float>(i);
    const auto a = points[i ? i - 1 : i];
    const auto b = points[i];
    const auto c = points[i + 1];
    const auto d = points[(std::min)(i + 2, points.size() - 1)];
    const auto square = Add(Sub(Scale(a, 2), Scale(b, 5)), Sub(Scale(c, 4), d));
    const auto cube = Add(Sub(Scale(b, 3), a), Sub(d, Scale(c, 3)));
    return Add(b, Scale(Add(Scale(Sub(c, a), t), Add(Scale(square, t * t), Scale(cube, t * t * t))), .5f));
}

void ConnectRings(ReepEngine::Model::ModelData& data, std::size_t base, std::size_t rings, std::size_t sides) {
    for (std::size_t row = 0; row + 1 < rings; ++row) {
        for (std::size_t side = 0; side < sides; ++side) {
            const auto a = static_cast<uint32_t>(base + row * sides + side);
            const auto b = static_cast<uint32_t>(base + row * sides + (side + 1) % sides);
            data.indices.insert(data.indices.end(), {a, b, a + static_cast<uint32_t>(sides),
                b, b + static_cast<uint32_t>(sides), a + static_cast<uint32_t>(sides)});
        }
    }
}

void WriteVertex(ReepEngine::Model::VertexData& vertex, const ReepEngine::Vector3& p, const ReepEngine::Vector3& normal, float u, float v) {
    vertex = {{p.x, p.y, p.z, 1.0f}, {u, v}, normal};
}

struct Actor {
    std::unique_ptr<ReepEngine::Model> model;
    std::unique_ptr<ReepEngine::Object3d> object;

    bool Initialize(ReepEngine::ModelCommon& models, ReepEngine::Object3dCommon& objects, ReepEngine::Camera& camera, const ReepEngine::Model::ModelData& mesh) {
        model = std::make_unique<ReepEngine::Model>();
        model->Initialize(&models, mesh);
        object = std::make_unique<ReepEngine::Object3d>();
        object->Initialize(&objects);
        if (!object->IsValid() || !model->HasMaterial()) return false;
        object->SetCamera(&camera);
        object->SetModel(model.get());
        object->SetEnvironmentMapEnabled(false);
        return true;
    }

    void Pose(float scale, const ReepEngine::Vector3& position, const ReepEngine::Matrix4x4& rotation) const {
        object->SetTransform({{scale, scale, scale}, ReepEngine::matrixMath::ExtractEulerXYZ(rotation), position});
        object->Update();
    }
};

constexpr std::array<float, kArmCount> kArmLengthwise{-9.0f, -5.0f, 4.0f, 8.0f};
constexpr std::array<float, kArmCount> kArmDelay{0.0f, .26f, .66f, .99f};

std::array<ReepEngine::Vector3, 9> ArmPath(float side, float z, float squeeze) {
    // 根元から伸びた触手が船体側面を回り、甲板を越えて反対側へ巻き付く。
    return {{{side * 15.0f, -22.0f, z - 3.0f}, {side * 13.2f, -11.0f, z - 1.0f},
        {side * 10.5f, -3.9f, z}, {side * (9.6f - .8f * squeeze), 1.65f, z + .8f},
        {side * 7.3f, 4.9f - .45f * squeeze, z + 1.2f}, {side * 2.8f, 4.5f - .43f * squeeze, z + 1.7f},
        {-side * 1.35f, 3.9f - .55f * squeeze, z + 2.0f},
        {-side * 4.8f, 2.9f, z + 2.6f}, {-side * 6.0f, .85f, z + 3.15f}}};
}

struct RingBasis {
    ReepEngine::Vector3 center;
    ReepEngine::Vector3 tangent;
    ReepEngine::Vector3 across;
    ReepEngine::Vector3 radial;
    float radius;
};

std::size_t HullChunkIndex(const ReepEngine::Vector3& centroid) {
    const float seam = centroid.z + .22f * centroid.x;
    if (seam > 6.4f) return 0;
    if (seam >= -5.7f) return 1;
    if (centroid.x < -3.7f) return 2;
    if (centroid.x > 3.7f) return 4;
    return 3;
}

ReepEngine::Vector3 Position(const ReepEngine::Model::VertexData& v) { return {v.position.x, v.position.y, v.position.z}; }

ReepEngine::Model::ModelData MakeShardMesh() {
    ReepEngine::Model::ModelData shape;
    const std::array<ReepEngine::Vector3, 5> points{{{-.9f,-.18f,-.48f},{.67f,-.12f,-.54f},{.71f,-.14f,.43f},
        {-.42f,-.20f,.72f},{-.16f,.30f,-.16f}}};
    constexpr unsigned kFaces[][3]{{0,4,1},{1,4,2},{2,4,3},{3,4,0},{0,1,2},{0,2,3}};
    for (const auto& face : kFaces) {
        const auto a = points[face[0]], b = points[face[1]], c = points[face[2]];
        const auto normal = Unit(ReepEngine::matrixMath::Cross(Sub(b, a), Sub(c, a)));
        for (const auto p : {a, b, c}) {
            ReepEngine::Model::VertexData v{};
            WriteVertex(v, p, normal, 0, 0);
            shape.vertices.push_back(v);
        }
    }
    return shape;
}
} // namespace

struct CarrierCaptureSequence::Impl {
    struct Chunk { Actor actor; ReepEngine::Vector3 pivot{}; };
    struct Shard { std::unique_ptr<ReepEngine::Object3d> object; ReepEngine::Vector3 start, velocity, spin; float size, delay; bool visible = false; };
    ReepEngine::Object3dCommon* objects = nullptr;
    ReepEngine::Camera* camera = nullptr;
    ReepEngine::SpriteCommon* overlaySprites = nullptr;
    std::array<ReepEngine::Sprite, 2> letterbox;
    Actor arms;
    Actor cups;
    std::vector<ReepEngine::Model::VertexData> armVertices;
    std::vector<ReepEngine::Model::VertexData> cupVertices;
    std::array<Chunk, kHullChunks> chunks;
    std::array<Shard, kFlyingShards> shards;
    std::unique_ptr<ReepEngine::Model> shardMaterial;
    std::unique_ptr<ReepEngine::Model> emberMaterial;
    std::unique_ptr<ReepEngine::LockedWingSmokePass> smoke;
    std::unique_ptr<ReepEngine::LockedWingSmokePass> flames;
    std::unique_ptr<ReepEngine::LockedWingSmokePass> wake;
    ReepEngine::Camera originalCamera;
    ReepEngine::Vector3 origin{};
    ReepEngine::Vector3 hullPosition{};
    ReepEngine::Matrix4x4 basis{};
    ReepEngine::Matrix4x4 hullRotation{};
    float scale = 1.0f;
    float time = 0.0f;
    float previousTime = 0.0f;
    float nextWisp = kCaptureEffects.firstWispSeconds;
    float nextSmoke = kCaptureEffects.firstSmokeSeconds;
    std::size_t nextFlash = 0;
    std::size_t wispCount = 0;
    bool visibleArms = false;

    ReepEngine::Vector3 FromOrigin(const ReepEngine::Vector3& p) const { return Add(origin, Rotate(p, basis)); }
    ReepEngine::Vector3 FromHull(const ReepEngine::Vector3& p) const { return Add(hullPosition, Rotate(Scale(p, scale), hullRotation)); }

    bool PrepareArms(ReepEngine::ModelCommon& models) {
        ReepEngine::Model::ModelData skin;
        skin.vertices.resize(kArmCount * kRings * kRingSides);
        skin.material.textureFilePath = "resources/textures/kraken_albedo.png";
        for (std::size_t i = 0; i < kArmCount; ++i) ConnectRings(skin, i * kRings * kRingSides, kRings, kRingSides);
        if (!arms.Initialize(models, *objects, *camera, skin)) return false;
        arms.model->SetMaterialAppearance({.73f,.58f,.78f,1.0f}, true, 0.0f);
        armVertices = std::move(skin.vertices);

        ReepEngine::Model::ModelData rings;
        rings.vertices.resize(kArmCount * kCups * kCupRings * kCupSides);
        for (std::size_t i = 0; i < kArmCount * kCups; ++i) {
            ConnectRings(rings, i * kCupRings * kCupSides, kCupRings, kCupSides);
        }
        if (!cups.Initialize(models, *objects, *camera, rings)) return false;
        cups.model->SetMaterialAppearance({.51f,.29f,.52f,1.0f}, true, 0.0f);
        cupVertices = std::move(rings.vertices);
        return true;
    }

    bool PrepareChunks(ReepEngine::ModelCommon& models, const ReepEngine::Model& hull) {
        std::array<ReepEngine::Model::ModelData, kHullChunks> meshes;
        const auto& vertices = hull.GetVertices();
        // OBJの三角形を実モデルのUVと法線ごと分け、船首・中央・艦尾を別々に引き込めるようにする。
        if (vertices.size() % 3 != 0) return false;
        for (std::size_t i = 0; i < vertices.size(); i += 3) {
            const auto centroid = Scale(Add(Position(vertices[i]), Add(Position(vertices[i+1]), Position(vertices[i+2]))), 1.0f / 3.0f);
            auto& mesh = meshes[HullChunkIndex(centroid)];
            mesh.vertices.insert(mesh.vertices.end(), vertices.begin() + i, vertices.begin() + i + 3);
        }
        for (std::size_t i = 0; i < chunks.size(); ++i) {
            auto& chunk = chunks[i];
            auto& mesh = meshes[i];
            if (mesh.vertices.empty()) return false;
            mesh.material.textureFilePath = "resources/midboss/carrier/VerticalLaunchCarrier_baseColor.png";
            for (const auto& v : mesh.vertices) chunk.pivot = Add(chunk.pivot, Position(v));
            chunk.pivot = Scale(chunk.pivot, 1.0f / static_cast<float>(mesh.vertices.size()));
            for (auto& v : mesh.vertices) {
                const auto local = Sub(Position(v), chunk.pivot);
                v.position = {local.x, local.y, local.z, 1.0f};
            }
            if (!chunk.actor.Initialize(models, *objects, *camera, mesh)) return false;
        }
        return true;
    }

    bool PrepareShards(ReepEngine::ModelCommon& models) {
        const auto mesh = MakeShardMesh();
        shardMaterial = std::make_unique<ReepEngine::Model>();
        shardMaterial->Initialize(&models, mesh);
        shardMaterial->SetMaterialAppearance({.18f,.24f,.29f,1.0f}, true, 0.0f);
        emberMaterial = std::make_unique<ReepEngine::Model>();
        emberMaterial->Initialize(&models, mesh);
        emberMaterial->SetMaterialAppearance({1.0f,.45f,.075f,1.0f}, false, 0.0f);
        for (std::size_t i = 0; i < shards.size(); ++i) {
            auto& shard = shards[i];
            const float seed = static_cast<float>(i);
            const float angle = 2.40f * seed;
            shard.start = {5.9f * std::cos(angle), 1.8f + .7f * std::sin(seed * 1.6f), 12.0f * std::sin(angle)};
            shard.velocity = {4.0f * std::cos(angle), 2.6f + .18f * seed, 5.4f * std::sin(angle)};
            shard.spin = {1.0f + .12f * seed, -.8f + .24f * seed, 1.28f * std::sin(angle)};
            shard.size = i < kFlyingShards / 2 ? .48f + .28f * std::sin(seed * 3.2f) : .15f;
            shard.delay = .047f * static_cast<float>(i % 8);
            shard.object = std::make_unique<ReepEngine::Object3d>();
            shard.object->Initialize(objects);
            if (!shard.object->IsValid()) return false;
            shard.object->SetCamera(camera);
            shard.object->SetEnvironmentMapEnabled(false);
            shard.object->SetModel(i < kFlyingShards / 2 ? shardMaterial.get() : emberMaterial.get());
        }
        return true;
    }

    void PoseHull() {
        const float grip = Ease(kHullMotion.gripStartSeconds, kHullMotion.gripEndSeconds, time);
        const float drag = Ease(kHullSinkStart, kSinkEnd, time);
        hullPosition = FromOrigin({kHullMotion.sinkOffset.x * drag, kHullMotion.gripDrop * grip - kHullMotion.sinkOffset.y * drag,
            kHullMotion.sinkOffset.z * drag});
        hullRotation = ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::MakeAffine({1,1,1},
            {kHullMotion.gripRotation.x * grip + kHullMotion.sinkRotation.x * drag, kHullMotion.gripRotation.y * grip,
                kHullMotion.gripRotation.z * grip + kHullMotion.sinkRotation.z * drag}, {}), basis);
    }

    void PoseCamera(const ReepEngine::Camera* followCamera) const {
        float fov = originalCamera.GetFovY();
        ReepEngine::Vector3 position = originalCamera.GetViewTranslate();
        ReepEngine::Vector3 angles{
            originalCamera.GetRotate().x + originalCamera.GetViewRotationOffset().x,
            originalCamera.GetRotate().y + originalCamera.GetViewRotationOffset().y,
            originalCamera.GetRotate().z + originalCamera.GetViewRotationOffset().z};
        if (time >= kSideCut && time < kLowerCut) {
            const float push = Ease(kSideCut, kSideCamera.pushEndSeconds, time);
            const float drag = Ease(kSideCamera.sinkFollowStartSeconds, kSinkEnd, time);
            const float jolt = (1.0f - Ease(kBreakTime, kBreakTime + kSideCamera.breakJoltSeconds, time)) * (time >= kBreakTime ? 1.0f : 0.0f);
            position = FromOrigin({kSideCamera.position.x + kSideCamera.motion.x * push,
                kSideCamera.position.y - kSideCamera.motion.y * drag + kSideCamera.joltHeight * jolt * std::sin(time * kSideCamera.joltFrequency),
                kSideCamera.position.z - kSideCamera.motion.z * push});
            angles = LookAt(position, FromOrigin({kSideCamera.focus.x, kSideCamera.focus.y - kSideCamera.focusDrop * drag, kSideCamera.focus.z}));
            fov = kSideCamera.fovRadians;
        } else if (time >= kLowerCut) {
            const float rise = Ease(kEmergenceTime, kLowerCamera.riseEndSeconds, time);
            const auto target = GetEmergenceOrigin();
            position = Add(target, Rotate({kLowerCamera.position.x - kLowerCamera.riseOffset.x * rise,
                kLowerCamera.position.y + kLowerCamera.riseOffset.y * rise, kLowerCamera.position.z - kLowerCamera.riseOffset.z * rise}, basis));
            angles = LookAt(position, Add(target, Rotate({kLowerCamera.focus.x, kLowerCamera.focus.y + kLowerCamera.focusRiseOffset.y * rise,
                kLowerCamera.focus.z + kLowerCamera.focusRiseOffset.z * rise}, basis)));
            fov = kLowerCamera.fovRadians;
            const auto& follow = followCamera ? *followCamera : originalCamera;
            const float fade = Ease(kReturnStart, kEnd, time);
            position = Mix(position, follow.GetViewTranslate(), fade);
            angles = MixAngles(angles, Add(follow.GetRotate(), follow.GetViewRotationOffset()), fade);
            fov = std::lerp(fov, follow.GetFovY(), fade);
        }
        camera->SetViewRotationOffset({});
        camera->SetViewTranslationOffset({});
        camera->SetRotate(angles);
        camera->SetTranslate(position);
        camera->SetFovY(fov);
        camera->Update();
    }

    void PoseArms() {
        visibleArms = time >= kArmMotion.appearanceSeconds && time < kLowerCut;
        if (!visibleArms) return;
        const float grip = Ease(kArmMotion.gripStartSeconds, kArmMotion.gripEndSeconds, time);
        const float pull = Ease(kHullSinkStart, kSinkEnd, time);
        for (std::size_t arm = 0; arm < kArmCount; ++arm) {
            const float side = arm % 2 == 0 ? -1.0f : 1.0f;
            const float start = kArmMotion.appearanceSeconds + kArmDelay[arm];
            const float growth = Ease(start, start + kArmMotion.growthSeconds, time);
            const auto controls = ArmPath(side, kArmLengthwise[arm], grip);
            const auto sample = [&](float u) {
                auto p = Cubic(controls, u);
                const float wave = (1.0f - grip) * std::sin(time * kArmMotion.waveTimeRate - u * kArmMotion.waveLengthRate + arm);
                p.x += .45f * wave * std::sin(u * std::numbers::pi_v<float>);
                p.y -= 2.1f * (1.0f - grip) * std::sin(u * 2.6f);
                // 巻き付いた先は船体と一緒に沈み、根元は雲の下に残る。
                const auto local = Scale(p, scale);
                const float follow = .38f + .62f * Ease(kArmMotion.followStart, kArmMotion.followEnd, u);
                return Mix(FromOrigin(local), FromHull(p), follow);
            };
            std::array<RingBasis, kRings> rings{};
            for (std::size_t row = 0; row < kRings; ++row) {
                const float s = static_cast<float>(row) / static_cast<float>(kRings - 1);
                const float u = std::lerp(.045f, 1.0f, growth) * s;
                const auto p = sample(u);
                const auto along = Unit(Sub(sample((std::min)(1.0f, u+.009f)), sample((std::max)(0.0f, u-.009f))));
                const ReepEngine::Vector3 axial{0,0,1};
                const auto across = Unit(Sub(axial, Scale(along, Dot(axial, along))), {1,0,0});
                const auto radial = Unit(ReepEngine::matrixMath::Cross(along, across));
                const float radius = scale * (1.54f * std::pow(1.0f - s, .66f) + .055f)
                    * growth * (1.0f - .18f * pull);
                rings[row] = {p, along, across, radial, radius};
                for (std::size_t j = 0; j < kRingSides; ++j) {
                    const float wrap = static_cast<float>(j) / static_cast<float>(kRingSides);
                    const float a = kTau * wrap;
                    const auto normal = Add(Scale(across, std::cos(a)), Scale(radial, std::sin(a)));
                    auto& v = armVertices[(arm * kRings + row) * kRingSides + j];
                    WriteVertex(v, Add(p, Scale(normal, radius)), normal, wrap, s + .07f * static_cast<float>(arm));
                }
            }
            for (std::size_t cupIndex = 0; cupIndex < kCups; ++cupIndex) {
                const auto& ring = rings[11 + 2 * cupIndex];
                const auto outward = Scale(ring.radial, side > 0 ? 1.0f : -1.0f);
                const auto cross = Unit(ReepEngine::matrixMath::Cross(outward, ring.tangent));
                constexpr float kRadius[]{.43f,.46f,.26f};
                constexpr float kElevation[]{.84f,1.12f,1.03f};
                const auto base = (arm * kCups + cupIndex) * kCupRings * kCupSides;
                for (std::size_t rim = 0; rim < kCupRings; ++rim) {
                    for (std::size_t j = 0; j < kCupSides; ++j) {
                        const float angle = kTau * static_cast<float>(j) / static_cast<float>(kCupSides);
                        const auto radial = Add(Scale(ring.tangent, std::cos(angle)), Scale(cross, std::sin(angle)));
                        const auto p = Add(ring.center, Scale(Add(Scale(outward, kElevation[rim]), Scale(radial, kRadius[rim])), ring.radius));
                        WriteVertex(cupVertices[base + rim * kCupSides + j], p, Unit(Add(outward, radial)), 0, 0);
                    }
                }
            }
        }
        arms.model->SetVertices(armVertices);
        cups.model->SetVertices(cupVertices);
        const auto identity = ReepEngine::matrixMath::MakeIdentity4x4();
        arms.Pose(1.0f, {}, identity);
        cups.Pose(1.0f, {}, identity);
    }

    void PoseDebris() {
        if (time < kBreakTime || time >= kLowerCut) return;
        const float crack = Ease(kBreakTime, kBreakTime + kDebrisMotion.crackSeconds, time);
        const float drag = Ease(kDebrisMotion.sinkBlendStartSeconds, kSinkEnd, time);
        constexpr ReepEngine::Vector3 kSeparation[]{{-.9f,1.25f,4.2f}, {.35f,.6f,.15f}, {-4.2f,1.28f,-2.8f},
            {0,-1.0f,-3.85f},{4.3f,1.5f,-2.55f}};
        for (std::size_t i = 0; i < chunks.size(); ++i) {
            const auto offset = Scale(kSeparation[i], crack * (1.0f + .15f * drag));
            const auto roll = ReepEngine::matrixMath::MakeAffine({1,1,1}, {-.095f * offset.z, .045f * offset.x, -.085f * offset.x}, {});
            chunks[i].actor.Pose(scale, FromHull(Add(chunks[i].pivot, offset)), ReepEngine::matrixMath::Multipty(roll, hullRotation));
        }
        for (auto& shard : shards) {
            const float age = time - kBreakTime - shard.delay;
            shard.visible = age > 0.0f && age < kDebrisMotion.expireAgeSeconds;
            if (!shard.visible) continue;
            const float pulled = Ease(kDebrisMotion.pullStartAgeSeconds, kDebrisMotion.pullEndAgeSeconds, age);
            auto ballistic = Add(shard.start, Scale(shard.velocity, (std::min)(age, 1.3f)));
            ballistic.y -= 3.25f * age * age;
            const auto grip = Add(shard.start, {-.8f, -32.5f * pulled, 1.8f * pulled});
            const auto p = Mix(ballistic, grip, .76f * pulled);
            const float s = shard.size * scale * (1.0f - Ease(kDebrisMotion.fadeStartAgeSeconds, kDebrisMotion.expireAgeSeconds, age));
            const auto rotation = ReepEngine::matrixMath::Multipty(ReepEngine::matrixMath::MakeAffine({1,1,1}, Scale(shard.spin, age), {}), basis);
            shard.object->SetTransform({{s,s,s},ReepEngine::matrixMath::ExtractEulerXYZ(rotation),FromOrigin(Scale(p, scale))});
            shard.object->Update();
        }
    }

    void UpdateEffects() {
        const float dt = time - previousTime;
        flames->Update(dt);
        smoke->Update(dt);
        wake->Update(dt);
        while (nextFlash < std::size(kFlashTimes) && time >= kFlashTimes[nextFlash]) {
            const auto center = FromHull(kFlashPoints[nextFlash]);
            flames->EmitBurst(center, 1.9f);
            flames->EmitBurst(Add(center, Rotate({.7f,.7f,-.8f},basis)), 1.63f);
            if (nextFlash == 0) flames->EmitBurst(Add(center, Rotate({-1.4f,1.2f,.3f},basis)), 1.9f);
            ++nextFlash;
        }
        // 残った火と黒煙の発生点を船体片と一緒に下げ、雲の下へ消す。
        while (time >= nextSmoke && nextSmoke <= kCaptureEffects.lastSmokeSeconds) {
            const auto offset = kFlashPoints[static_cast<std::size_t>(nextSmoke * 5) % std::size(kFlashPoints)];
            smoke->EmitBurst(FromHull(offset), nextSmoke < 6.0f ? 3.0f : 2.5f);
            nextSmoke += kCaptureEffects.smokeIntervalSeconds;
        }
        while (time >= nextWisp && nextWisp < kSinkEnd) {
            if (nextWisp <= 2.35f || nextWisp >= 6.6f) {
                const float angle = 2.40f * static_cast<float>(wispCount++);
                const float radius = nextWisp <= 2.35f ? 7.1f : 5.7f;
                const auto p = FromOrigin({radius * std::cos(angle), -8.1f, 4.9f * std::sin(angle)});
                wake->EmitCloudWisp(p, Rotate({2.3f * std::cos(angle), .46f, 1.8f * std::sin(angle)},basis), 3.9f, time-nextWisp);
            }
            nextWisp += kCaptureEffects.wispIntervalSeconds;
        }
    }

    ReepEngine::Vector3 GetEmergenceOrigin() const { return FromOrigin({-.9f, -3.5f, 5.5f}); }
};

CarrierCaptureSequence::CarrierCaptureSequence() : impl_(std::make_unique<Impl>()) {}
CarrierCaptureSequence::~CarrierCaptureSequence() = default;

bool CarrierCaptureSequence::Initialize(ReepEngine::Object3dCommon& objects, ReepEngine::DirectXCommon& dx, ReepEngine::SrvManager& srv,
    ReepEngine::Camera& camera, ReepEngine::SpriteCommon& sprites, const ReepEngine::Model& hull, float hullScale) {
    auto& s = *impl_;
    auto* models = ReepEngine::ModelManager::GetInstance()->GetModelCommon();
    if (!models) return false;
    s.objects = &objects;
    s.camera = &camera;
    s.scale = hullScale;
    s.smoke = std::make_unique<ReepEngine::LockedWingSmokePass>(dx, srv, ReepEngine::LockedWingSmokePass::Style::kHeavyBurst);
    s.flames = std::make_unique<ReepEngine::LockedWingSmokePass>(dx, srv, ReepEngine::LockedWingSmokePass::Style::kFlameBurst);
    s.wake = std::make_unique<ReepEngine::LockedWingSmokePass>(dx, srv, ReepEngine::LockedWingSmokePass::Style::kCloudWake);
    if (!s.PrepareArms(*models) || !s.PrepareChunks(*models, hull) || !s.PrepareShards(*models)) return false;
    s.overlaySprites = &sprites;
    for (auto& bar : s.letterbox) {
        bar.Initialize(&sprites);
        bar.SetTexture("resources/human/white.png");
        bar.SetColor({0.0f, 0.0f, 0.0f, 1.0f});
    }
    return true;
}

void CarrierCaptureSequence::Start(const ReepEngine::Vector3& position, const ReepEngine::Matrix4x4& rotation) {
    Reset();
    auto& s = *impl_;
    s.origin = position;
    s.basis = rotation;
    s.originalCamera = *s.camera;
    s.PoseHull();
}

void CarrierCaptureSequence::Reset() {
    auto& s = *impl_;
    s.time = s.previousTime = 0.0f;
    s.nextWisp = kCaptureEffects.firstWispSeconds;
    s.nextSmoke = kCaptureEffects.firstSmokeSeconds;
    s.nextFlash = s.wispCount = 0;
    s.visibleArms = false;
    if (s.flames) s.flames->Reset();
    if (s.smoke) s.smoke->Reset();
    if (s.wake) s.wake->Reset();
}

void CarrierCaptureSequence::Advance(float deltaTime) {
    auto& s = *impl_;
    s.previousTime = s.time;
    s.time = (std::min)(kEnd, s.time + std::clamp(deltaTime, 0.0f, .10f));
}

void CarrierCaptureSequence::Update(const ReepEngine::Camera* followCamera) {
    auto& s = *impl_;
    s.PoseCamera(followCamera);
    s.PoseHull();
    s.PoseArms();
    s.PoseDebris();
    s.UpdateEffects();
}

void CarrierCaptureSequence::Draw() const {
    auto& s = *impl_;
    if (s.time >= kLowerCut) return;
    s.objects->CommonDrawCloudOccludableSetting();
    if (s.visibleArms) {
        s.arms.object->Draw();
        s.cups.object->Draw();
    }
    if (s.time < kBreakTime) return;
    if (s.time < kHullSinkStart) s.objects->CommonDrawSetting();
    for (auto& chunk : s.chunks) chunk.actor.object->Draw();
    for (auto& shard : s.shards) if (shard.visible) shard.object->Draw();
}

void CarrierCaptureSequence::DrawEffects() const {
    auto& s = *impl_;
    s.flames->Draw(*s.camera);
    s.smoke->Draw(*s.camera);
    s.wake->Draw(*s.camera);
}

bool CarrierCaptureSequence::IsLetterboxActive() const {
    return impl_->time < kLetterboxEnd;
}

void CarrierCaptureSequence::DrawLetterbox() const {
    auto& s = *impl_;
    if (!s.overlaySprites || !IsLetterboxActive()) return;
    auto* dx = s.overlaySprites->GetDxCommon();
    // 捕縛中はフルスクリーン表示なので、ポスト処理後のバックバッファを基準にする。
    const auto viewport = dx->GetBackBufferViewport();
    const float height = LetterboxHeight(viewport.Height, s.time);
    if (height <= 0.0f || viewport.Width <= 0.0f) return;

    const auto scissor = dx->GetBackBufferScissorRect();
    auto* commandList = dx->GetCommandList();
    commandList->RSSetViewports(1, &viewport);
    commandList->RSSetScissorRects(1, &scissor);
    s.overlaySprites->CommonDrawSetting(true);

    const std::array<float, 2> tops{0.0f, viewport.Height - height};
    for (std::size_t i = 0; i < s.letterbox.size(); ++i) {
        auto& bar = s.letterbox[i];
        bar.SetCanvasSize({viewport.Width, viewport.Height});
        bar.SetPosition({0.0f, tops[i]});
        bar.SetSize({viewport.Width, height});
        bar.Update();
        bar.Draw();
    }
}

ReepEngine::Vector3 CarrierCaptureSequence::GetHullPosition() const { return impl_->hullPosition; }
ReepEngine::Matrix4x4 CarrierCaptureSequence::GetHullRotation() const { return impl_->hullRotation; }
ReepEngine::Vector3 CarrierCaptureSequence::GetEmergenceOrigin() const { return impl_->GetEmergenceOrigin(); }

bool CarrierCaptureSequence::GetCloudOpening(ReepEngine::Vector4& centerRadius, ReepEngine::Vector4& directionStrength) const {
    auto& s = *impl_;
    const float lift = Ease(kLiftOpening.openStartSeconds, kLiftOpening.openEndSeconds, s.time)
        * (1.0f - Ease(kLiftOpening.closeStartSeconds, kLiftOpening.closeEndSeconds, s.time));
    const float sink = Ease(kSinkOpening.openStartSeconds, kSinkOpening.openEndSeconds, s.time)
        * (1.0f - Ease(kSinkOpening.closeStartSeconds, kSinkOpening.closeEndSeconds, s.time));
    const float strength = (std::max)(lift, sink);
    if (strength <= kMinimumCloudOpeningStrength) return false;
    const auto p = s.FromOrigin(kCloudOpeningOffset);
    const auto up = Axis(s.basis, 1);
    centerRadius = {p.x,p.y,p.z,kCloudOpeningBaseRadius + kCloudOpeningRadiusGain * strength};
    directionStrength = {up.x,up.y,up.z,strength};
    return true;
}

bool CarrierCaptureSequence::HasIntactHull() const { return impl_->time < kBreakTime; }
bool CarrierCaptureSequence::ShowsAircraft() const { return impl_->time < kSideCut || impl_->time >= kAircraftReturnTime; }
bool CarrierCaptureSequence::IsEmergenceDue() const { return impl_->time >= kEmergenceTime; }
bool CarrierCaptureSequence::IsFinished() const { return impl_->time >= kEnd; }
