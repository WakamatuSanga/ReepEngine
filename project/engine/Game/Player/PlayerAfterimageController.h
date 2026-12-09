#pragma once
#include <cstdint>
#include <memory>
#include <vector>
namespace ReepEngine {
class Camera;
class Model;
class Object3dCommon;
struct Transform;
}

class PlayerAfterimageController {
public:
    static constexpr int kSlotCount = 6;

    PlayerAfterimageController();
    ~PlayerAfterimageController();
    void Initialize(ReepEngine::Object3dCommon* common, ReepEngine::Camera* camera);
    void Update(float gameDeltaTime, bool active, bool rolling, ReepEngine::Model* model, const ReepEngine::Transform& pose);
    void RefreshCamera();
    void Draw();
    uint32_t GetDrawCount() const;
private:
    struct Slot;
    std::vector<std::unique_ptr<Slot>> slots_;
    ReepEngine::Object3dCommon* common_ = nullptr;
    float sampleTimer_ = 0;
    bool wasRolling_ = false;
};
