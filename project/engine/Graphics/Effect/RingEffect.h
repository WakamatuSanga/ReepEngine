#pragma once
#include "Engine/Graphics/Effect/IPrimitiveEffect.h"
#include "Engine/Graphics/Effect/PrimitiveEffectTypes.h"
#include <cstdint>
#include <memory>

namespace ReepEngine {

class Model;
class Object3d;
class Object3dCommon;

class RingEffect : public IPrimitiveEffect {
public:
    RingEffect();
    ~RingEffect() override;

    void Initialize(Object3dCommon* object3dCommon, Camera* camera) override;
    void Play();
    void PlayAt(const Vector3& position, PlaybackOptions options) override;
    void Stop();
    void Update(float deltaTime, const Camera* camera) override;
    void Draw() override;
    void DrawImGui() override;

    void SetVisible(bool isVisible) { isVisible_ = isVisible; }
    bool IsVisible() const { return isVisible_; }

private:
    void RebuildModelIfNeeded();
    void ApplyMaterial(float alpha);
    float GetInnerRadius() const;

    Object3d* object3d_ = nullptr;
    std::unique_ptr<Object3d> ownedObject_;
    Model* ringModel_ = nullptr;
    RingEffectSettings settings_{};
    uint32_t textureIndex_ = 0;
    bool isUsingDefaultTexture_ = true;
    bool isVisible_ = true;
    bool isPlaying_ = true;
    bool isModelDirty_ = true;
    float playScaleMultiplier_ = 1.0f;
    float playAlphaMultiplier_ = 1.0f;
    float elapsedTime_ = 0.0f;
};

} // namespace ReepEngine
