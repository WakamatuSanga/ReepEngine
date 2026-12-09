#pragma once
#include <memory>
namespace ReepEngine { class Camera; }
class EnemyBullet;
namespace ReepEngine {
class Object3dCommon;
struct ProjectileHitBox;
}

// Presentation only. The bullet managers still own motion, collisions and lifetime.
class ProjectileBeamVisual {
public:
    ProjectileBeamVisual();
    ~ProjectileBeamVisual();
    bool Initialize(ReepEngine::Object3dCommon* common,const ReepEngine::Camera* camera);
    bool IsReady() const;
    void Begin();
    void Add(const EnemyBullet& bullet,bool player);
    static ReepEngine::ProjectileHitBox GetEnemyBodyHitBox(const EnemyBullet& bullet, float stepFraction);
    static float GetEnemyBodyLengthCapFraction(const EnemyBullet& bullet);
    void Draw(bool player);
private:
    struct State;
    std::unique_ptr<State> state_;
};
