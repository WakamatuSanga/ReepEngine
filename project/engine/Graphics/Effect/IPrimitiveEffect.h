#pragma once

namespace ReepEngine {

class Camera;
class Object3dCommon;
struct Vector3;

class IPrimitiveEffect {
public:
    struct PlaybackOptions {
        float scaleMultiplier = 1.0f;
        float alphaMultiplier = 1.0f;
    };

    virtual ~IPrimitiveEffect() = default;

    virtual void Initialize(Object3dCommon* object3dCommon, Camera* camera) = 0;
    virtual void PlayAt(const Vector3& position, PlaybackOptions options) = 0;
    virtual void Update(float deltaTime, const Camera* camera) = 0;
    virtual void Draw() = 0;
    virtual void DrawImGui() = 0;
};

} // namespace ReepEngine
