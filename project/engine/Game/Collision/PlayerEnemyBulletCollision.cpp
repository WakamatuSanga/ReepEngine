#include "Engine/Core/DebugUiWorkspace.h"
#include "PlayerEnemyBulletCollision.h"
#include "Engine/Game/Player/BoostController.h"
#include "Engine/Core/FrameTimer.h"
#include "Engine/Game/Effect/CombatEffectController.h"
#include "Engine/Game/Effect/CombatSlowMotionController.h"
#include "Engine/Game/Effect/ImpactDistortionController.h"
#include "Engine/Game/Enemy/EnemyBulletManager.h"
#include "Engine/Game/GameState/PlayerDeathSequenceController.h"
#include "Engine/Game/Player/Player.h"
#include "Engine/Game/Player/PlayerBulletCancelEffectController.h"
#include "Engine/Game/Player/PlayerDamageFeedbackController.h"
#include <algorithm>

#ifdef USE_IMGUI
#include "Engine/Graphics/Camera/Camera.h"
#include "externals/imgui/imgui.h"
#include <array>
#include <cmath>
#include <numbers>

namespace {
    constexpr ImU32 kPlayerSphereColor = IM_COL32(78, 238, 255, 255);
    constexpr ImU32 kBulletBoundaryColor = IM_COL32(255, 176, 66, 255);
    constexpr ImU32 kOutline = IM_COL32(10, 23, 36, 225);
    constexpr std::array<ImU32, 3> kPlayerBoxColors{
        IM_COL32(104, 255, 128, 255), IM_COL32(143, 177, 255, 255), IM_COL32(204, 159, 255, 255)};
    constexpr ImU32 kEnemyBoxColor = IM_COL32(255, 94, 100, 255);
    constexpr ImU32 kCarrierBeamBoxColor = IM_COL32(252, 139, 255, 255);
    constexpr ImU32 kContactBoxColor = IM_COL32(255, 240, 114, 255);
    constexpr std::array<const char*, 3> kPartNames{"胴体", "左翼", "右翼"};

    ReepEngine::Vector3 Scale(const ReepEngine::Vector3& value, float factor) {
        return {value.x * factor, value.y * factor, value.z * factor};
    }

    float LengthSquared(const ReepEngine::Vector3& value) {
        return value.x * value.x + value.y * value.y + value.z * value.z;
    }

    ReepEngine::Vector3 ToViewPoint(const ReepEngine::Vector3& world, const ReepEngine::Matrix4x4& view) {
        const auto component = [&](int axis) {
            return world.x * view.m[0][axis] + world.y * view.m[1][axis]
                + world.z * view.m[2][axis] + view.m[3][axis];
        };
        return {component(0), component(1), component(2)};
    }

    struct ViewProjection {
        const ReepEngine::Camera& camera;
        ReepEngine::Vector2 origin;
        ReepEngine::Vector2 size;

        bool Project(const ReepEngine::Vector3& viewPoint, ImVec2& screen) const {
            if (viewPoint.z < camera.GetNearClip() || viewPoint.z > camera.GetFarClip()) return false;
            const auto& projection = camera.GetProjectionMatrix();
            const float x = viewPoint.x * projection.m[0][0] / viewPoint.z;
            const float y = viewPoint.y * projection.m[1][1] / viewPoint.z;
            screen = {origin.x + (0.5f + x * 0.5f) * size.x, origin.y + (0.5f - y * 0.5f) * size.y};
            return std::isfinite(screen.x) && std::isfinite(screen.y);
        }
    };

    void DrawBoxOutline(ImDrawList& draw, const ViewProjection& projection, const ReepEngine::ProjectileHitBox& box, ImU32 color) {
        const float nearDepth = projection.camera.GetNearClip();
        const float farDepth = projection.camera.GetFarClip();
        std::array<ReepEngine::Vector3, 8> corners{};
        for (unsigned index = 0; index < corners.size(); ++index) {
            corners[index] = ToViewPoint(box.GetCorner(index), projection.camera.GetViewMatrix());
        }
        const auto clipDepth = [](const ReepEngine::Vector3& a, const ReepEngine::Vector3& b, float depth) {
            const float fraction = (depth - a.z) / (b.z - a.z);
            return ReepEngine::Vector3{std::lerp(a.x, b.x, fraction), std::lerp(a.y, b.y, fraction), depth};
        };
        for (unsigned index = 0; index < corners.size(); ++index) {
            for (unsigned bit : {1u, 2u, 4u}) {
                if (index & bit) continue;
                ReepEngine::Vector3 a = corners[index];
                ReepEngine::Vector3 b = corners[index | bit];
                if (a.z > b.z) std::swap(a, b);
                if (b.z < nearDepth || a.z > farDepth) continue;
                if (a.z < nearDepth) a = clipDepth(a, b, nearDepth);
                if (b.z > farDepth) b = clipDepth(a, b, farDepth);
                ImVec2 from{}, to{};
                if (!projection.Project(a, from) || !projection.Project(b, to)) continue;
                draw.AddLine(from, to, kOutline, 3.5f);
                draw.AddLine(from, to, color, 1.7f);
            }
        }
    }

    void DrawSphereOutline(ImDrawList& draw, const ViewProjection& projection, const ReepEngine::Vector3& center,
        float radius, ImU32 color, bool dashed) {
        const float distanceSquared = LengthSquared(center);
        if (radius <= 0.0f || !std::isfinite(distanceSquared) || center.z + radius <= projection.camera.GetNearClip()) return;
        if (distanceSquared <= radius * radius) {
            // カメラが球の内側に入ったときはビューポートの縁で示す。
            const ImVec2 min{projection.origin.x + 2.0f, projection.origin.y + 2.0f};
            const ImVec2 max{projection.origin.x + projection.size.x - 2.0f, projection.origin.y + projection.size.y - 2.0f};
            draw.AddRect(min, max, color, 0.0f, 0, 2.0f);
            return;
        }

        // カメラから球に接する円を投影して、画面端でも球の輪郭を正しく重ねる。
        const float tangentScale = radius * radius / distanceSquared;
        const ReepEngine::Vector3 ringCenter = Scale(center, 1.0f - tangentScale);
        const float ringRadius = radius * std::sqrt(1.0f - tangentScale);
        const ReepEngine::Vector3 normal = Scale(center, 1.0f / std::sqrt(distanceSquared));
        const ReepEngine::Vector3 axis = std::abs(normal.y) < 0.9f ? ReepEngine::Vector3{0, 1, 0} : ReepEngine::Vector3{1, 0, 0};
        const ReepEngine::Vector3 right = ReepEngine::matrixMath::Cross(axis, normal);
        const ReepEngine::Vector3 u = Scale(right, 1.0f / std::sqrt(LengthSquared(right)));
        const ReepEngine::Vector3 v = ReepEngine::matrixMath::Cross(normal, u);

        constexpr int kSegments = 64;
        std::array<ImVec2, kSegments> points{};
        std::array<bool, kSegments> visible{};
        for (int i = 0; i < kSegments; ++i) {
            const float angle = (2.0f * std::numbers::pi_v<float> / kSegments) * i;
            const ReepEngine::Vector3 a = Scale(u, ringRadius * std::cos(angle));
            const ReepEngine::Vector3 b = Scale(v, ringRadius * std::sin(angle));
            visible[i] = projection.Project({ringCenter.x + a.x + b.x,
                ringCenter.y + a.y + b.y, ringCenter.z + a.z + b.z}, points[i]);
        }
        const auto stroke = [&](ImU32 tint, float width) {
            for (int i = 0; i < kSegments; ++i) {
                const int next = (i + 1) % kSegments;
                if (visible[i] && visible[next] && (!dashed || i % 8 < 5)) {
                    draw.AddLine(points[i], points[next], tint, width);
                }
            }
        };
        stroke(kOutline, 4.0f);
        stroke(color, 2.0f);
    }
}
#endif

PlayerEnemyBulletCollision::PlayerEnemyBulletCollision() = default;

PlayerEnemyBulletCollision::~PlayerEnemyBulletCollision() = default;

void PlayerEnemyBulletCollision::Initialize(
    Player* player,
    EnemyBulletManager* bulletManager,
    PlayerDeathSequenceController* deathSequence,
    CombatEffectController* combatEffectController) {
    player_ = player;
    bulletManager_ = bulletManager;
    deathSequence_ = deathSequence;
    combatEffectController_ = combatEffectController;
    lastBlockedReason_ = "Initialized";
    hasPreviousPlayerPosition_ = false;
#ifdef USE_IMGUI
    lastBoxContact_ = {};
    lastBoxContactFrame_ = 0;
    carrierBeamFrame_ = 0;
    lastCarrierBeamContact_ = {};
    lastCarrierBeamContactFrame_ = 0;
#endif
}

void PlayerEnemyBulletCollision::Finalize() {
    player_ = nullptr;
    bulletManager_ = nullptr;
    deathSequence_ = nullptr;
    combatEffectController_ = nullptr;
    bulletCancelEffectController_ = nullptr;
    slowMotionController_ = nullptr;
    impactDistortionController_ = nullptr;
    damageFeedbackController_ = nullptr;
    evadeController_ = nullptr;
    hasPreviousPlayerPosition_ = false;
}

void PlayerEnemyBulletCollision::SetBulletCancelEffectController(PlayerBulletCancelEffectController* controller) {
    bulletCancelEffectController_ = controller;
}

void PlayerEnemyBulletCollision::SetSlowMotionController(CombatSlowMotionController* controller) {
    slowMotionController_ = controller;
}

void PlayerEnemyBulletCollision::SetImpactDistortionController(ImpactDistortionController* controller) {
    impactDistortionController_ = controller;
}

void PlayerEnemyBulletCollision::SetDamageFeedbackController(PlayerDamageFeedbackController* controller) {
    damageFeedbackController_ = controller;
}
void PlayerEnemyBulletCollision::Update() {
    ReepEngine::FrameTimer::BulletScope measurement(ReepEngine::FrameTimer::BulletMetric::kPlayerHitMs);
    lastHit_ = false;
    lastBlockedByBarrelRoll_ = false;
    lastBlockedByDamageInvincible_ = false;
    lastBlockedReason_ = "None";
    if (!enableCollision_) {
        lastBlockedReason_ = "Collision disabled";
        return;
    }
    if (!player_ || !bulletManager_ || !deathSequence_) {
        lastBlockedReason_ = "Missing dependency";
        return;
    }
    if (deathSequence_->IsActiveOrFinished()) {
        lastBlockedReason_ = "Death sequence active";
        return;
    }

    lastPlayerPosition_ = player_->GetWorldPosition();
    const bool evading = evadeController_ && evadeController_->IsEvadeActive();
    const float evadeFraction = evading ? 1.0f : (evadeController_ ? evadeController_->GetEvadeSweepFraction() : 0.0f);
    const ReepEngine::Vector3 playerStart = hasPreviousPlayerPosition_ ? previousPlayerPosition_ : lastPlayerPosition_;
    const ReepEngine::Vector3 evadeEnd{std::lerp(playerStart.x, lastPlayerPosition_.x, evadeFraction),
        std::lerp(playerStart.y, lastPlayerPosition_.y, evadeFraction),
        std::lerp(playerStart.z, lastPlayerPosition_.z, evadeFraction)};
    const auto currentBoxes = player_->GetProjectileHitBoxes();
    PlayerProjectileBoxSweep boxSweep{hasPreviousPlayerPosition_ ? previousPlayerBoxes_ : currentBoxes, currentBoxes};
    if (!evading && evadeFraction > 0.0f) {
        // 終了フレームは、実時間の無敵区間が終わった位置から判定を再開する。
        for (size_t i = 0; i < boxSweep.start.parts.size(); ++i) {
            boxSweep.start.parts[i] = ReepEngine::InterpolateProjectileHitBox(boxSweep.start.parts[i], boxSweep.end.parts[i], evadeFraction);
        }
    }
    previousPlayerBoxes_ = currentBoxes;
    bulletManager_->EvaluateEvade(playerStart,
        evadeEnd, player_->GetHitRadius(), evading || evadeFraction > 0.0f, evadeFraction);
    previousPlayerPosition_ = lastPlayerPosition_;
    hasPreviousPlayerPosition_ = true;
    if (evading || evadeFraction >= 1.0f) { lastBlockedReason_ = "加速回避中：敵弾ダメージなし"; return; }
    lastPlayerHitRadius_ = player_->GetHitRadius();
    lastPlayerDamageReduction_ = player_->GetDamageReduction();
    PlayerProjectileHit hit;
    const bool contacted = bulletManager_->CheckPlayerHitAndConsumeBullet(
        evadeFraction > 0.0f ? evadeEnd : playerStart, lastPlayerPosition_, lastPlayerHitRadius_,
        &boxSweep, hit, player_->IsInvincible(), evadeFraction);
    lastDistance_ = hit.distance;
    lastRadiusSum_ = hit.radiusSum;
    lastBulletRadius_ = hit.bulletRadius;
    if (contacted) {
        lastHitPosition_ = hit.position;
#ifdef USE_IMGUI
        if (hit.playerPart >= 0) {
            lastBoxContact_ = hit;
            lastBoxContactFrame_ = ReepEngine::FrameTimer::GetInstance().GetFrameIndex();
        }
#endif
        lastHit_ = true;
        ++hitCount_;
        if (player_->IsInvincible()) {
            lastBlockedByBarrelRoll_ = true;
            ++barrelRollBlockCount_;
            lastBlockedReason_ = "Blocked by Barrel Roll";
            if (bulletCancelEffectController_) {
                bulletCancelEffectController_->SpawnCancelEffect(lastHitPosition_);
            }
            if (slowMotionController_) {
                slowMotionController_->TriggerBulletCancelSlowMotion(1);
            }
            if (impactDistortionController_) {
                impactDistortionController_->TriggerBulletCancel(lastHitPosition_);
            }
            if (player_->IsBarrelRollEffectEnabled() && combatEffectController_) {
                combatEffectController_->PlayEnemyBulletHitPlayer(lastHitPosition_);
            }
            return;
        }
        if (damageFeedbackController_ && damageFeedbackController_->IsInvincible()) {
            lastBlockedByDamageInvincible_ = true;
            lastBlockedReason_ = "Blocked by damage invincible";
            return;
        }

        bool shouldStartDeath = true;
        if (damageFeedbackController_) {
            const bool damageApplied = damageFeedbackController_->ApplyDamage(lastHitPosition_, 1);
            shouldStartDeath = damageApplied && damageFeedbackController_->IsDead();
            lastBlockedReason_ = damageApplied ? "Player damaged" : "Damage ignored";
        } else if (combatEffectController_) {
            combatEffectController_->PlayEnemyBulletHitPlayer(lastHitPosition_);
        }

        if (!shouldStartDeath) {
            return;
        }
        // One-shot route selection belongs to the death owner. Cinematic shots
        // are isolated from this normal collision manager.
        deathSequence_->StartDeathSequence();
    }
}

bool PlayerEnemyBulletCollision::TryDamageFromCarrierBeam(const ReepEngine::ProjectileHitBox& first,
    const ReepEngine::ProjectileHitBox& last, float liveStart, float liveEnd, bool damageAllowed) {
#ifdef USE_IMGUI
    // 照射中だけ現フレームの芯を表示する。無敵中や一度命中した後も表示は継続する。
    carrierBeamBox_ = last;
    carrierBeamFrame_ = ReepEngine::FrameTimer::GetInstance().GetFrameIndex();
#endif
    if (!damageAllowed || !enableCollision_ || !player_ || !damageFeedbackController_
        || liveEnd <= liveStart || player_->IsInvincible() || damageFeedbackController_->IsInvincible()
        || (deathSequence_ && deathSequence_->IsActiveOrFinished())) return false;

    const float evadeEnd = evadeController_ ? evadeController_->GetEvadeSweepFraction() : 0.0f;
    const float start = (std::max)(liveStart, evadeEnd);
    if (start >= liveEnd) return false;

    const auto current = player_->GetProjectileHitBoxes();
    const auto& previous = hasPreviousPlayerPosition_ ? previousPlayerBoxes_ : current;
    PlayerProjectileBoxSweep sweep;
    for (size_t i = 0; i < current.parts.size(); ++i) {
        sweep.start.parts[i] = ReepEngine::InterpolateProjectileHitBox(previous.parts[i], current.parts[i], start);
        sweep.end.parts[i] = ReepEngine::InterpolateProjectileHitBox(previous.parts[i], current.parts[i], liveEnd);
    }
    const auto beamStart = ReepEngine::InterpolateProjectileHitBox(first, last, (start - liveStart) / (liveEnd - liveStart));
    const auto contact = SweepProjectileAgainstPlayer(sweep.start, sweep.end, beamStart, last);
    if (!contact) return false;

    const auto beamAtHit = ReepEngine::InterpolateProjectileHitBox(beamStart, last, contact->fraction);
    const auto playerAtHit = ReepEngine::InterpolateProjectileHitBox(
        sweep.start.parts[contact->part], sweep.end.parts[contact->part], contact->fraction);
    const auto& axis = beamAtHit.axis[2];
    const ReepEngine::Vector3 offset{playerAtHit.center.x - beamAtHit.center.x, playerAtHit.center.y - beamAtHit.center.y,
        playerAtHit.center.z - beamAtHit.center.z};
    const float depth = std::clamp(offset.x * axis.x + offset.y * axis.y + offset.z * axis.z,
        -beamAtHit.halfSize.z, beamAtHit.halfSize.z);
    const ReepEngine::Vector3 hit{beamAtHit.center.x + axis.x * depth, beamAtHit.center.y + axis.y * depth,
        beamAtHit.center.z + axis.z * depth};
    if (!damageFeedbackController_->ApplyDamage(hit)) return false;
#ifdef USE_IMGUI
    lastCarrierBeamContact_.playerPart = static_cast<int>(contact->part);
    lastCarrierBeamContact_.playerBox = playerAtHit;
    lastCarrierBeamContact_.bulletBox = beamAtHit;
    lastCarrierBeamContactFrame_ = carrierBeamFrame_;
#endif
    return true;
}

#ifdef USE_IMGUI
void PlayerEnemyBulletCollision::DrawHitboxOverlay(const ReepEngine::Camera& camera, ImDrawList& drawList,
    const ReepEngine::Vector2& viewOrigin, const ReepEngine::Vector2& viewSize) const {
    if (!player_ || !player_->IsEnabled() || viewSize.x <= 4.0f || viewSize.y <= 4.0f) return;
    const bool showSphere = player_->IsHitRadiusOverlayEnabled();
    if (!showSphere && !showPlayerHitBoxes_ && !showEnemyHitBoxes_ && !showCarrierBeamHitBox_) return;

    const ViewProjection projection{camera, viewOrigin, viewSize};
    drawList.PushClipRect({viewOrigin.x, viewOrigin.y},
        {viewOrigin.x + viewSize.x, viewOrigin.y + viewSize.y}, true);
    if (showSphere) {
        // 球判定は比較表示と、球を使う攻撃の確認に引き続き使う。
        const float radius = (std::max)(0.0f, player_->GetHitRadius());
        const ReepEngine::Vector3 center = ToViewPoint(player_->GetWorldPosition(), camera.GetViewMatrix());
        if (showBulletCenterBoundary_ && bulletManager_) {
            DrawSphereOutline(drawList, projection, center,
                radius + bulletManager_->GetDefaultRadius(), kBulletBoundaryColor, true);
        }
        DrawSphereOutline(drawList, projection, center, radius, kPlayerSphereColor, false);
        ImVec2 projectedCenter{};
        if (projection.Project(center, projectedCenter)) {
            drawList.AddCircleFilled(projectedCenter, 4.0f, kOutline);
            drawList.AddCircleFilled(projectedCenter, 2.5f, kPlayerSphereColor);
        }
    }
    if (showPlayerHitBoxes_) {
        const auto boxes = player_->GetProjectileHitBoxes();
        for (size_t i = 0; i < boxes.parts.size(); ++i) {
            DrawBoxOutline(drawList, projection, boxes.parts[i], kPlayerBoxColors[i]);
        }
    }
    if (showEnemyHitBoxes_ && bulletManager_) {
        std::vector<ReepEngine::ProjectileHitBox> boxes;
        bulletManager_->CollectNormalBulletHitBoxes(boxes);
        for (const auto& box : boxes) DrawBoxOutline(drawList, projection, box, kEnemyBoxColor);
    }
    const auto frame = ReepEngine::FrameTimer::GetInstance().GetFrameIndex();
    if (showCarrierBeamHitBox_ && carrierBeamFrame_ != 0 && carrierBeamFrame_ == frame) {
        DrawBoxOutline(drawList, projection, carrierBeamBox_, kCarrierBeamBoxColor);
    }
    if (showCarrierBeamHitBox_ && lastCarrierBeamContact_.playerPart >= 0 && frame - lastCarrierBeamContactFrame_ < 30) {
        DrawBoxOutline(drawList, projection, lastCarrierBeamContact_.bulletBox, kContactBoxColor);
        if (showPlayerHitBoxes_) DrawBoxOutline(drawList, projection, lastCarrierBeamContact_.playerBox, kContactBoxColor);
    }
    // 弾が接触直後に消費されても、接触時点の双方の箱を約30フレーム残す。
    if (lastBoxContact_.playerPart >= 0 && ReepEngine::FrameTimer::GetInstance().GetFrameIndex() - lastBoxContactFrame_ < 30) {
        if (showPlayerHitBoxes_) DrawBoxOutline(drawList, projection, lastBoxContact_.playerBox, kContactBoxColor);
        if (showEnemyHitBoxes_) DrawBoxOutline(drawList, projection, lastBoxContact_.bulletBox, kContactBoxColor);
    }
    drawList.PopClipRect();
}
#endif

void PlayerEnemyBulletCollision::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(340.0f, 240.0f), ImGuiCond_FirstUseEver);
    if (!ReepEngine::debugUiWorkspace::BeginPanel("Player被弾確認 (Player Enemy Bullet Collision)")) {
        ReepEngine::debugUiWorkspace::EndPanel();
        return;
    }

    ImGui::Checkbox("Enable Collision", &enableCollision_);
    if (player_) {
        ImGui::Checkbox("自機の判定箱を表示（胴体・左翼・右翼）", &showPlayerHitBoxes_);
        ImGui::Checkbox("通常敵弾の芯の判定箱を表示", &showEnemyHitBoxes_);
        ImGui::Checkbox("母艦ビームの芯の判定箱を表示", &showCarrierBeamHitBox_);
        if (lastCarrierBeamContact_.playerPart >= 0) {
            ImGui::Text("母艦ビームの直近の命中  %s", kPartNames[static_cast<size_t>(lastCarrierBeamContact_.playerPart)]);
        }
        ImGui::TextWrapped("緑は胴体、青は左翼、紫は右翼、赤は通常敵弾の芯、桃色は母艦ビームの芯、黄は直近の接触。F1でゲーム表示に戻っても確認できます。");
        if (lastBoxContact_.playerPart >= 0) {
            ImGui::Text("直近の箱接触  %s  /  敵弾ID %llu",
                kPartNames[static_cast<size_t>(lastBoxContact_.playerPart)],
                static_cast<unsigned long long>(lastBoxContact_.bulletId));
        }
        ImGui::Separator();
        player_->DrawHitRadiusToggleImGui();
        const float radius = (std::max)(0.0f, player_->GetHitRadius());
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kPlayerSphereColor),
            "自機の判定半径  %.3f", radius);
        if (bulletManager_) {
            const float bulletRadius = bulletManager_->GetDefaultRadius();
            ImGui::BeginDisabled(!player_->IsHitRadiusOverlayEnabled());
            ImGui::Checkbox("球判定の接触範囲も表示（比較用）", &showBulletCenterBoundary_);
            ImGui::EndDisabled();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kBulletBoundaryColor),
                "自機 %.3f + 標準敵弾 %.3f = %.3f", radius, bulletRadius, radius + bulletRadius);
        }
        ImGui::TextWrapped("水色は自機の球。橙の点線は球どうしで判定した場合の接触距離です。");
        ImGui::Separator();
    }
    ImGui::Text("Last Hit: %s", lastHit_ ? "true" : "false");
    ImGui::Text("Blocked By Barrel Roll: %s", lastBlockedByBarrelRoll_ ? "true" : "false");
    ImGui::Text("Blocked By Damage Invincible: %s", lastBlockedByDamageInvincible_ ? "true" : "false");
    ImGui::Text("Hit Count: %llu", static_cast<unsigned long long>(hitCount_));
    ImGui::Text("Barrel Roll Block Count: %llu", static_cast<unsigned long long>(barrelRollBlockCount_));
    ImGui::Text("Last Distance: %.3f", lastDistance_);
    ImGui::Text("Last Radius Sum: %.3f", lastRadiusSum_);
    ImGui::Text("Player Radius at Last Check: %.3f", lastPlayerHitRadius_);
    ImGui::Text("Player Damage Reduction: %.3f", lastPlayerDamageReduction_);
    if (damageFeedbackController_) {
        ImGui::Text("Damage Feedback HP: %d / %d", damageFeedbackController_->GetHp(), damageFeedbackController_->GetMaxHp());
        ImGui::Text("Damage Feedback Invincible: %s", damageFeedbackController_->IsInvincible() ? "true" : "false");
    }
    ImGui::Text("Bullet Radius: %.3f", lastBulletRadius_);
    ImGui::Text("Player Position: %.2f, %.2f, %.2f", lastPlayerPosition_.x, lastPlayerPosition_.y, lastPlayerPosition_.z);
    ImGui::Text("Last Hit Position: %.2f, %.2f, %.2f", lastHitPosition_.x, lastHitPosition_.y, lastHitPosition_.z);
    ImGui::TextWrapped("Blocked Reason: %s", lastBlockedReason_);

    ReepEngine::debugUiWorkspace::EndPanel();
#endif
}

