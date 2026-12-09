#include "Engine/Core/DebugUiWorkspace.h"
#include "Engine/Graphics/Effect/PrimitiveEffectSystem.h"
#include "Engine/Graphics/Effect/CylinderEffect.h"
#include "Engine/Graphics/Effect/IPrimitiveEffect.h"
#include "Engine/Graphics/Effect/RingEffect.h"
#include "Engine/Graphics/Effect/RotatingPlaneHitEffect.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <string>
#include <utility>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace ReepEngine {

namespace {
    std::string ToLowerString(std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
            });
        return text;
    }
}

PrimitiveEffectSystem::PrimitiveEffectSystem() = default;

PrimitiveEffectSystem::~PrimitiveEffectSystem() = default;

void PrimitiveEffectSystem::Initialize(Object3dCommon* object3dCommon, Camera* camera) {
    EffectList effects;
    effects[static_cast<std::size_t>(EffectKind::kHit)] = std::make_unique<RotatingPlaneHitEffect>();
    effects[static_cast<std::size_t>(EffectKind::kRing)] = std::make_unique<RingEffect>();
    effects[static_cast<std::size_t>(EffectKind::kCylinder)] = std::make_unique<CylinderEffect>();
    for (const auto& effect : effects) {
        effect->Initialize(object3dCommon, camera);
    }

    object3dCommon_ = object3dCommon;
    camera_ = camera;
    effects_ = std::move(effects);
}

void PrimitiveEffectSystem::Update(float deltaTime) {
    for (const auto& effect : effects_) {
        if (effect) {
            effect->Update(deltaTime, camera_);
        }
    }
}

void PrimitiveEffectSystem::Draw() {
    if (!isVisible_ || diagnosticSuppressed_ || !object3dCommon_) {
        return;
    }

    using BlendMode = Object3dCommon::BlendMode;
    const auto drawLayer = [this](BlendMode blendMode, std::initializer_list<EffectKind> kinds) {
        object3dCommon_->CommonDrawSetting(blendMode);
        for (EffectKind kind : kinds) {
            const auto& effect = effects_[static_cast<std::size_t>(kind)];
            effect->Draw();
        }
    };
    drawLayer(BlendMode::kNormal, {EffectKind::kHit, EffectKind::kRing});
    drawLayer(BlendMode::kAdd, {EffectKind::kCylinder});
    object3dCommon_->CommonDrawSetting(BlendMode::kNormal);
}

void PrimitiveEffectSystem::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::SetNextWindowSize(ImVec2(420, 520), ImGuiCond_Once);
    debugUiWorkspace::BeginPanel("Primitive Effect Debug / プリミティブエフェクト調整");
    ImGui::Checkbox("全体表示 (Show All)", &isVisible_);
    if (diagnosticSuppressed_) {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "影診断でPrimitive Effectが一時非表示です。");
    }

    const auto drawPanel = [this](EffectKind kind, const char* label) {
        const auto& effect = effects_[static_cast<std::size_t>(kind)];
        if (ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen) && effect) {
            effect->DrawImGui();
        }
    };
    drawPanel(EffectKind::kHit, "Plane回転ヒット (Rotating Plane Hit)");
    drawPanel(EffectKind::kRing, "Ringエフェクト (Ring Effect)");
    drawPanel(EffectKind::kCylinder, "Cylinderエフェクト (Cylinder Effect)");

    debugUiWorkspace::EndPanel();
#endif
}

size_t PrimitiveEffectSystem::GetEffectCount() const {
    return static_cast<size_t>(std::count_if(effects_.begin(), effects_.end(), [](const auto& effect) {
        return effect != nullptr;
    }));
}

void PrimitiveEffectSystem::PlayHitEffectAt(const Vector3& position) {
    PlayEffectAt(EffectKind::kHit, position);
}

void PrimitiveEffectSystem::PlayRingEffectAt(const Vector3& position) {
    PlayEffectAt(EffectKind::kRing, position);
}

void PrimitiveEffectSystem::PlayRingEffectAt(const Vector3& position, float scaleMultiplier, float alphaMultiplier) {
    PlayEffectAt(EffectKind::kRing, position, scaleMultiplier, alphaMultiplier);
}

void PrimitiveEffectSystem::PlayCylinderEffectAt(const Vector3& position) {
    PlayEffectAt(EffectKind::kCylinder, position);
}

void PrimitiveEffectSystem::PlayEffectAt(EffectKind kind, const Vector3& position,
    float scaleMultiplier, float alphaMultiplier) {
    const auto& effect = effects_[static_cast<std::size_t>(kind)];
    if (effect) {
        effect->PlayAt(position, {scaleMultiplier, alphaMultiplier});
    }
}

bool PrimitiveEffectSystem::PlayPresetAt(
    const std::string& effectType,
    const Vector3& position,
    std::string& resultMessage) {
    const std::string type = ToLowerString(effectType.empty() ? "hitring" : effectType);
    if (type == "hit") {
        PlayHitEffectAt(position);
        resultMessage = "Played Hit effect.";
        return true;
    }
    if (type == "ring") {
        PlayRingEffectAt(position);
        resultMessage = "Played Ring effect.";
        return true;
    }
    if (type == "cylinder") {
        PlayCylinderEffectAt(position);
        resultMessage = "Played Cylinder effect.";
        return true;
    }
    if (type == "hitring" || type == "hit_ring" || type == "hit+ring") {
        PlayHitEffectAt(position);
        PlayRingEffectAt(position);
        resultMessage = "Played HitRing effect.";
        return true;
    }

    PlayHitEffectAt(position);
    PlayRingEffectAt(position);
    resultMessage = "Unknown effectType, played HitRing fallback: " + effectType;
    return true;
}

void PrimitiveEffectSystem::SetVisible(bool isVisible) {
    isVisible_ = isVisible;
}

} // namespace ReepEngine
