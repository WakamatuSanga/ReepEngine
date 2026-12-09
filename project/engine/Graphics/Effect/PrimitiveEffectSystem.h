#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include <string>

namespace ReepEngine {

class Camera;
class Object3dCommon;
class IPrimitiveEffect;
struct Vector3;

class PrimitiveEffectSystem {
public:
    PrimitiveEffectSystem();
    ~PrimitiveEffectSystem();

    void Initialize(Object3dCommon* object3dCommon, Camera* camera);
    void Update(float deltaTime);
    void Draw();
    void DrawImGui();
    size_t GetEffectCount() const;

    void PlayHitEffectAt(const Vector3& position);
    void PlayRingEffectAt(const Vector3& position);
    void PlayRingEffectAt(const Vector3& position, float scaleMultiplier, float alphaMultiplier = 1.0f);
    void PlayCylinderEffectAt(const Vector3& position);
    bool PlayPresetAt(const std::string& effectType, const Vector3& position, std::string& resultMessage);

    void SetVisible(bool isVisible);
    bool IsVisible() const { return isVisible_; }
    void SetDiagnosticSuppressed(bool isSuppressed) { diagnosticSuppressed_ = isSuppressed; }
    bool IsDiagnosticSuppressed() const { return diagnosticSuppressed_; }

private:
    enum class EffectKind : std::size_t { kHit, kRing, kCylinder, kCount };
    using EffectList = std::array<std::unique_ptr<IPrimitiveEffect>, static_cast<std::size_t>(EffectKind::kCount)>;

    void PlayEffectAt(EffectKind kind, const Vector3& position,
        float scaleMultiplier = 1.0f, float alphaMultiplier = 1.0f);

    Object3dCommon* object3dCommon_ = nullptr;
    Camera* camera_ = nullptr;
    EffectList effects_{};
    bool isVisible_ = true;
    bool diagnosticSuppressed_ = false;
};

} // namespace ReepEngine
