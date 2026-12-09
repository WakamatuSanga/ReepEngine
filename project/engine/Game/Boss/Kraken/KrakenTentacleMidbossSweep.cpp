#include "KrakenTentacleMidbossControllerInternal.h"

#include "Engine/Game/Player/Player.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include "Engine/Graphics/Primitive/BeamBatchRenderer.h"

#include <algorithm>
#include <cmath>
#include <random>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace {
ReepEngine::Vector3 Add(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

ReepEngine::Vector3 Subtract(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

ReepEngine::Vector3 Scale(const ReepEngine::Vector3& v, float factor) {
    return {v.x * factor, v.y * factor, v.z * factor};
}

float Dot(const ReepEngine::Vector3& a, const ReepEngine::Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& v, const ReepEngine::Vector3& fallback) {
    const float length = std::sqrt(Dot(v, v));
    return std::isfinite(length) && length > 0.00001f ? Scale(v, 1.0f / length) : fallback;
}

bool TryGetBandXAtNdc(const ReepEngine::Matrix4x4& viewProjection, const ReepEngine::Vector3& center,
    const ReepEngine::Vector3& right, float ndc, float& bandX) {
    const ReepEngine::Vector3 clipX{viewProjection.m[0][0], viewProjection.m[1][0], viewProjection.m[2][0]};
    const ReepEngine::Vector3 clipW{viewProjection.m[0][3], viewProjection.m[1][3], viewProjection.m[2][3]};
    const float centerClipX = Dot(center, clipX) + viewProjection.m[3][0];
    const float centerClipW = Dot(center, clipW) + viewProjection.m[3][3];
    const float rightClipW = Dot(right, clipW);
    const float divisor = Dot(right, clipX) - ndc * rightClipW;
    if (std::abs(divisor) <= 0.00001f) return false;
    bandX = (ndc * centerClipW - centerClipX) / divisor;
    return std::isfinite(bandX) && centerClipW + bandX * rightClipW > 0.0f;
}

}

KrakenTentacleMidbossController::Impl::SweepSettings
    KrakenTentacleMidbossController::Impl::sSweepSettings{};

bool KrakenTentacleMidbossController::Impl::IsSweepState() const {
    return state == KrakenTentacleMidbossState::kSweepPull ||
        state == KrakenTentacleMidbossState::kSweepWarning ||
        state == KrakenTentacleMidbossState::kSweepStrike ||
        state == KrakenTentacleMidbossState::kSweepWithdraw ||
        state == KrakenTentacleMidbossState::kSweepCounter ||
        state == KrakenTentacleMidbossState::kSweepReturn;
}

bool KrakenTentacleMidbossController::Impl::SuppressSweepTarget(std::size_t chainIndex) const {
    return chainIndex == selectedAttackChainIndex && IsSweepState();
}

bool KrakenTentacleMidbossController::Impl::StartSweep() {
    if (state != KrakenTentacleMidbossState::kIdle || !collisionPlayer ||
        !collisionPlayerAlive || chains.empty() || !camera) {
        return false;
    }

    static std::minstd_rand sRandom{std::random_device{}()};
    std::uniform_int_distribution<std::size_t> chooseChain(0, chains.size() - 1);
    const auto previousChain = selectedAttackChainIndex;
    selectedAttackChainIndex = chooseChain(sRandom);
    if (!StartAttack(KrakenTentacleMidbossState::kSweepPull)) {
        selectedAttackChainIndex = previousChain;
        return false;
    }
    sweep = {};
    sweep.settings = sSweepSettings;
    // The authored idle order across the screen is 04, 03, 02, 01.
    sweep.entrySide = selectedAttackChainIndex < chains.size() / 2 ? 1.0f : -1.0f;
    return true;
}

bool KrakenTentacleMidbossController::Impl::CaptureSweepBand() {
    if (!collisionPlayer || !collisionPlayerAlive || !camera) {
        return false;
    }
    const Player& player = *collisionPlayer;
    const ReepEngine::Matrix4x4& cameraWorld = camera->GetWorldMatrix();
    const ReepEngine::Vector3 cameraUp{cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2]};
    const ReepEngine::Vector3 forward = player.GetBaseForward();
    const float depth = player.GetGameplayReferenceDistance();
    const bool viewport = player.UsesGameplayViewport();
    const ReepEngine::Vector3 center = viewport ? player.GetGameplayViewportPoint({}, depth) : player.GetBasePosition();
    const ReepEngine::Vector3 vertical = viewport
        ? Subtract(player.GetGameplayViewportPoint({0.0f, 1.0f}, depth),
            player.GetGameplayViewportPoint({0.0f, -1.0f}, depth))
        : cameraUp;
    const ReepEngine::Vector3 right = Normalize(ReepEngine::matrixMath::Cross(vertical, forward), {1.0f, 0.0f, 0.0f});
    const ReepEngine::Vector3 up = Normalize(ReepEngine::matrixMath::Cross(forward, right), {0.0f, 1.0f, 0.0f});

    float left = -player.GetMoveLimitX(), rightEdge = player.GetMoveLimitX();
    float bottom = -player.GetMoveLimitY(), top = player.GetMoveLimitY();
    if (viewport) {
        left = bottom = 0.0f;
        rightEdge = top = 0.0f;
        for (float x : {-1.0f, 1.0f}) {
            for (float y : {-1.0f, 1.0f}) {
                const ReepEngine::Vector3 offset = Subtract(player.GetGameplayViewportPoint({x, y}, depth), center);
                left = (std::min)(left, Dot(offset, right));
                rightEdge = (std::max)(rightEdge, Dot(offset, right));
                bottom = (std::min)(bottom, Dot(offset, up));
                top = (std::max)(top, Dot(offset, up));
            }
        }
    }
    const float height = Dot(Subtract(player.GetWorldPosition(), center), up);
    if (!std::isfinite(height) || rightEdge - left < 0.8f || top - bottom < 0.6f) {
        return false;
    }

    sweep.settings.bandHalfHeight = (std::min)(sweep.settings.bandHalfHeight, (top - bottom) * 0.26f);
    sweep.bandCenter = Add(center, Scale(up, std::clamp(height, bottom + 0.05f, top - 0.05f)));
    sweep.right = right;
    sweep.up = up;
    // Project the attack capsule's vertical bounds once, at the start of the warning.
    const auto& viewProjection = camera->GetViewProjectionMatrix();
    const ReepEngine::Vector3 halfHeight = Scale(up, sweep.settings.bandHalfHeight);
    if (!ReepEngine::BeamBatchRenderer::TryProjectWarningEdge(viewProjection, Add(sweep.bandCenter, halfHeight),
            sweep.warningTop.ndcY, sweep.warningTop.ndcDepth) ||
        !ReepEngine::BeamBatchRenderer::TryProjectWarningEdge(viewProjection, Subtract(sweep.bandCenter, halfHeight),
            sweep.warningBottom.ndcY, sweep.warningBottom.ndcDepth) ||
        sweep.warningTop.ndcY <= sweep.warningBottom.ndcY) {
        return false;
    }
    // Keep the launch beyond the view edge, independently of the drawn band.
    const bool fromRight = sweep.entrySide > 0.0f;
    float launchEdge = fromRight ? rightEdge : left;
    float projectedEdge = 0.0f;
    if (TryGetBandXAtNdc(viewProjection, sweep.bandCenter,
            right, sweep.entrySide * 1.12f, projectedEdge)) {
        launchEdge = fromRight ? (std::max)(launchEdge, projectedEdge)
            : (std::min)(launchEdge, projectedEdge);
    }
    constexpr float kLaunchClearance = 0.65f;
    sweep.launchX = launchEdge + sweep.entrySide * kLaunchClearance;
    sweep.strikeEndX = fromRight ? left : rightEdge;
    return true;
}

void KrakenTentacleMidbossController::DrawAfterCloud() {
    if (impl_) impl_->DrawSweepWarning();
}

void KrakenTentacleMidbossController::Impl::DrawSweepWarning() {
    if (state != KrakenTentacleMidbossState::kSweepWarning || !IsVisible() ||
        health.IsDefeatPending() || !camera || !object3dCommon) {
        return;
    }
    if (!sweepWarningRenderer) {
        sweepWarningRenderer = std::make_unique<ReepEngine::BeamBatchRenderer>();
        sweepWarningRenderer->Initialize(object3dCommon->GetDxCommon(), true, true, 6);
    }

    const auto& top = sweep.warningTop;
    const auto& bottom = sweep.warningBottom;
    sweepWarningRenderer->DrawSweepWarningBand(*camera, {top.ndcY, top.ndcDepth},
        {bottom.ndcY, bottom.ndcDepth}, stateElapsedTime, sweep.settings.warning);
}

void KrakenTentacleMidbossController::Impl::DrawSweepImGui() {
#ifdef USE_IMGUI
    if (ImGui::CollapsingHeader("横薙ぎ")) {
        ImGui::SliderFloat("引き込み時間", &sSweepSettings.pull, 0.15f, 0.50f, "%.2f 秒");
        ImGui::SliderFloat("予告時間", &sSweepSettings.warning, 0.65f, 1.5f, "%.2f 秒");
        ImGui::SliderFloat("薙ぎ時間", &sSweepSettings.strike, 0.22f, 0.65f, "%.2f 秒");
        ImGui::SliderFloat("薙ぎ後に隠れる時間", &sSweepSettings.withdraw, 0.15f, 0.50f, "%.2f 秒");
        ImGui::SliderFloat("反撃時間", &sSweepSettings.counter, 0.70f, 2.50f, "%.2f 秒");
        ImGui::SliderFloat("待機姿勢への復帰時間", &sSweepSettings.restore, 0.15f, 0.55f, "%.2f 秒");
        ImGui::SliderFloat("予告帯の半幅", &sSweepSettings.bandHalfHeight, 0.34f, 0.52f, "%.2f");
        ImGui::TextUnformatted("調整は次の横薙ぎから反映されます。");
    }
#endif
}
