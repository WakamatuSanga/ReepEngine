#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <array>
namespace ReepEngine { class Camera; }
class RailShooterCameraRig;
namespace renderStyleComparison {struct CloudCompositionSettings;}
// Stateless shared layout: absolute rail stations and reproducible seeds.
struct CloudSceneryLayout {
    static constexpr size_t kBankCount=16;
    std::array<ReepEngine::Vector4,kBankCount> centers{},radii{};
    float referenceY=0;
    static CloudSceneryLayout Build(const ReepEngine::Camera*,const RailShooterCameraRig*,const renderStyleComparison::CloudCompositionSettings&,const ReepEngine::Vector3& integratedFlow = {}, float railLookAhead = 0.0f, float sideBankTravel = 0.0f);
};
