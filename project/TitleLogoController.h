#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
#include <memory>

namespace ReepEngine {
class Sprite;
class SpriteCommon;
}

class TitleLogoController {
public:
    struct LayerPose {
        ReepEngine::Vector2 position;
        ReepEngine::Vector2 size;
        float rotation;
        float opacity;
    };
    TitleLogoController();
    ~TitleLogoController();
    void Initialize(ReepEngine::SpriteCommon* common);
    void Update(float deltaTime, bool starting);
    void Draw();
    // Pure title layout, in the Sprite canvas coordinate system; trail/text/aircraft order.
    static std::array<LayerPose, 3> CalculateLayout(double time, double fadeElapsed,
        float width, float height);
    static LayerPose CalculateStartPromptLayout(float width, float height, float opacity);
private:
    ReepEngine::SpriteCommon* common_ = nullptr; // Owned by MyGame.
    std::array<std::unique_ptr<ReepEngine::Sprite>, 3> sprites_;
    std::unique_ptr<ReepEngine::Sprite> startPrompt_;
    double elapsed_ = 0.0;
    double fadeElapsed_ = -1.0;
};
