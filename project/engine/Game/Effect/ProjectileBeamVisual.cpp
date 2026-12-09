#include "Engine/Core/GpuTimestampProfiler.h"
#include "ProjectileBeamVisual.h"
#include "Engine/Game/Enemy/EnemyBullet.h"
#include "Engine/Game/Collision/ProjectileHitBox.h"
#include "Engine/Graphics/Primitive/BeamBatchRenderer.h"
#include "Engine/Graphics/Appearance/RenderStyleComparison.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Object3d/Object3dCommon.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
ReepEngine::Vector3 Sum(const ReepEngine::Vector3& a,const ReepEngine::Vector3& b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
ReepEngine::Vector3 Mul(const ReepEngine::Vector3& a,float b){return {a.x*b,a.y*b,a.z*b};}
ReepEngine::Vector3 Sub(const ReepEngine::Vector3& a,const ReepEngine::Vector3& b){return Sum(a,Mul(b,-1));}
float Length(const ReepEngine::Vector3& a){return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}
ReepEngine::Vector3 Cross(const ReepEngine::Vector3& a,const ReepEngine::Vector3& b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
ReepEngine::Vector3 Unit(const ReepEngine::Vector3& a,const ReepEngine::Vector3& fallback){const float n=Length(a);return n>.00001f?Mul(a,1/n):fallback;}

struct BeamBody {
    float speed;
    float requestedLength;
    float length;
    float width;
    float coreSize;
    float traveled;
    ReepEngine::Vector3 head;
    ReepEngine::Vector3 forward;
};

constexpr float kNewShotLength = 0.035f;

BeamBody DescribeBody(const EnemyBullet& bullet, bool player, float fraction) {
    const auto& laser = renderStyleComparison::GetNormalBeamSettings();
    const auto& settings = renderStyleComparison::GetSettings().presentation;
    const auto velocity = bullet.GetVelocity();
    const float speed = Length(velocity);
    const float requested = std::clamp((player ? settings.playerBeamLength : settings.enemyBeamLength)
        * (laser.solidPrism ? laser.lengthScale : 1.0f), 0.05f, 3.0f);
    const float width = std::clamp((player ? settings.playerBeamWidth : settings.enemyBeamWidth)
        * (laser.solidPrism ? laser.widthScale : 1.0f), 0.005f, 0.3f);
    const float coreScale = laser.energyProfile
        ? std::clamp(player ? laser.coreWidth : laser.enemyCoreWidth, 0.08f, 0.38f) : 0.34f;
    const float traveled = bullet.GetStepElapsedTime(fraction) * speed + kNewShotLength;
    return {speed, requested, (std::min)(requested, (std::max)(kNewShotLength, traveled)),
        width, width * coreScale, traveled, bullet.GetStepPosition(fraction), Unit(velocity, {0, 0, 1})};
}

ReepEngine::Vector3 BeamRight(const ReepEngine::Vector3& forward) {
    const ReepEngine::Vector3 axis = std::abs(forward.y) < 0.9f ? ReepEngine::Vector3{0, 1, 0} : ReepEngine::Vector3{1, 0, 0};
    return Unit(Cross(axis, forward), {1, 0, 0});
}

float CoreBloomOpacity(renderStyleComparison::CoreBloomStrength strength) {
    switch (strength) {
    case renderStyleComparison::CoreBloomStrength::kWeak: return .10f;
    case renderStyleComparison::CoreBloomStrength::kStrong: return .22f;
    case renderStyleComparison::CoreBloomStrength::kNone: return 0.f;
    }
    return 0.f;
}
}
struct ProjectileBeamVisual::State {
    ReepEngine::Object3dCommon* common=nullptr;
    const ReepEngine::Camera* camera=nullptr;
    ReepEngine::BeamBatchRenderer renderer,solidRenderer,bodyRenderer;
    std::vector<ReepEngine::BeamBatchRenderer::Vertex> vertices;
    std::vector<ReepEngine::BeamBatchRenderer::Vertex> cores,bodies,solids;
    size_t shotCount=0;
    bool ready=false;
};
ProjectileBeamVisual::ProjectileBeamVisual():state_(std::make_unique<State>()){}
ProjectileBeamVisual::~ProjectileBeamVisual()=default;
bool ProjectileBeamVisual::Initialize(ReepEngine::Object3dCommon* common,const ReepEngine::Camera* camera){
    auto& s=*state_;s.common=common;s.camera=camera;s.vertices.reserve(4096*12);s.cores.reserve(4096*36);s.bodies.reserve(4096*36);s.solids.reserve(4096*72);
    s.ready=common&&camera&&s.renderer.Initialize(common->GetDxCommon(),true,true,4096*12)&&s.solidRenderer.Initialize(common->GetDxCommon(),true,true,4096*72)&&s.bodyRenderer.Initialize(common->GetDxCommon(),true,true,4096*36);return s.ready;
}
bool ProjectileBeamVisual::IsReady()const{return state_->ready;}
void ProjectileBeamVisual::Begin(){auto& s=*state_;s.vertices.clear();s.cores.clear();s.bodies.clear();s.shotCount=0;}
ReepEngine::ProjectileHitBox ProjectileBeamVisual::GetEnemyBodyHitBox(const EnemyBullet& bullet, float stepFraction) {
    const auto body = DescribeBody(bullet, false, stepFraction);
    const auto& laser = renderStyleComparison::GetNormalBeamSettings();
    // 角柱描画では中央の芯だけを使う。板ポリゴン表示の設定では中央の細い帯が芯。
    const float halfWidth = (laser.solidPrism ? body.coreSize : body.width) * 0.5f;
    const float halfLength = body.length * (laser.solidPrism ? 0.475f : 0.5f);
    const auto right = BeamRight(body.forward);
    const auto up = Cross(body.forward, right);
    // 芯プリズムと同じ太さ・端の切り詰めを使う。中心はどちらの表示方式でも同じ。
    return {Sub(body.head, Mul(body.forward, body.length * 0.5f)),
        {halfWidth, halfWidth, halfLength}, {right, up, body.forward}};
}

float ProjectileBeamVisual::GetEnemyBodyLengthCapFraction(const EnemyBullet& bullet) {
    const auto body = DescribeBody(bullet, false, 1.0f);
    const float startTravel = bullet.GetStepElapsedTime(0.0f) * body.speed + kNewShotLength;
    if (startTravel >= body.requestedLength || body.traveled <= body.requestedLength) return 1.0f;
    return (body.requestedLength - startTravel) / (body.traveled - startTravel);
}

void ProjectileBeamVisual::Add(const EnemyBullet& bullet,bool player){
    auto& s=*state_;if(!s.ready||!bullet.IsActive()||bullet.IsDead()||s.shotCount>=4096)return;
    const auto body = DescribeBody(bullet, player, 1.0f);
    if (!std::isfinite(body.speed) || body.speed <= .00001f) return;
    ++s.shotCount;
    const auto& laser = renderStyleComparison::GetNormalBeamSettings();
    const auto& settings = renderStyleComparison::GetSettings().presentation;
    const auto head = body.head;
    const auto forward = body.forward;
    const auto x = BeamRight(forward);
    // The camera can turn the ribbon about the flight axis, with a perpendicular fallback when seen end-on.
    const auto side = Unit(Cross(forward, Sub(s.camera->GetViewTranslate(), head)), x);
    const float length = body.length;
    const auto tail = Sub(head, Mul(forward, length));
    const float width = body.width;
    if(laser.solidPrism){
        // A least-aligned world axis gives a finite square section at every angle.
        // Only the auxiliary halo/trail faces the camera.
        const auto y=Unit(Cross(forward,x),{0,1,0});
        auto prism=[&](std::vector<ReepEngine::BeamBatchRenderer::Vertex>& vertices,float w,float inset,float layer){
            const auto a=Sum(tail,Mul(forward,inset)),b=Sub(head,Mul(forward,inset));
            ReepEngine::Vector3 corners[8];for(int z=0;z<2;++z)for(int v=0;v<2;++v)for(int u=0;u<2;++u)corners[z*4+v*2+u]=Sum(z?b:a,Sum(Mul(x,(u?.5f:-.5f)*w),Mul(y,(v?.5f:-.5f)*w)));
            const int faces[6][4]={{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3}};
            const ReepEngine::Vector3 normals[6]={Mul(forward,-1),forward,Mul(x,-1),x,Mul(y,-1),y};
            for(int face=0;face<6;++face){const auto& f=faces[face];const auto n=normals[face];
                auto vertex=[&](int index,ReepEngine::Vector2 oldUv){
                    ReepEngine::Vector2 uv=oldUv;
                    if(laser.energyProfile){
                        const float u=static_cast<float>((index>>2)&1);
                        const float v=static_cast<float>((index>>(face<4?1:0))&1);
                        uv=face<2?ReepEngine::Vector2{static_cast<float>(index&1),static_cast<float>((index>>1)&1)}:ReepEngine::Vector2{u,v};
                    }
                    return ReepEngine::BeamBatchRenderer::Vertex{corners[index],uv,n,layer+(laser.energyProfile&&face<2?2.f:0.f)};
                };
                vertices.insert(vertices.end(),{vertex(f[0],{0,0}),vertex(f[1],{1,0}),vertex(f[2],{1,1}),vertex(f[0],{0,0}),vertex(f[2],{1,1}),vertex(f[3],{0,1})});
            }
        };
        const float coreSize = body.coreSize;
        const float coreInset = length * .025f;
        prism(s.cores, coreSize, coreInset, 1);
        auto glow=[&](const ReepEngine::Vector3& a,const ReepEngine::Vector3& b,float w,float v=0){auto h=Mul(side,w*.5f);s.vertices.insert(s.vertices.end(),{{Sub(a,h),{0,v}},{Sum(a,h),{0,v+1}},{Sum(b,h),{1,v+1}},{Sub(a,h),{0,v}},{Sum(b,h),{1,v+1}},{Sub(b,h),{1,v}}});};
        if (settings.beamVariant == renderStyleComparison::BeamVariant::kCoreBloom) {
            if (settings.coreBloomStrength != renderStyleComparison::CoreBloomStrength::kNone) {
                const auto inset = Mul(forward, coreInset);
                const float haloScale = settings.coreBloomStrength == renderStyleComparison::CoreBloomStrength::kStrong ? 6.f : 4.5f;
                glow(Sum(tail, inset), Sub(head, inset), coreSize * haloScale);
            }
            return;
        }
        prism(s.bodies,width,0,0);
        glow(tail,head,width*(laser.energyProfile?2.6f:1.8f));
        const float trail=(std::min)(body.requestedLength*std::clamp(laser.trailRatio,0.f,.45f),
            (std::max)(0.f,body.traveled-length));
        if(trail>.001f)glow(Sub(tail,Mul(forward,trail)),tail,width*(laser.energyProfile?1.f:.75f),laser.energyProfile?2.f:0.f);
        return;
    }
    const bool opaque=renderStyleComparison::GetNormalBeamSettings().opaqueCore;
    auto quad=[&](float w,float v){const auto half=Mul(side,w*.5f);const auto a=Sub(tail,half),b=Sum(tail,half),c=Sum(head,half),d=Sub(head,half);
        s.vertices.insert(s.vertices.end(),{{a,{0,v}},{b,{0,v+1}},{c,{1,v+1}},{a,{0,v}},{c,{1,v+1}},{d,{1,v}}});};
    quad(width*2.1f,opaque?2.f:0.f);quad(width,0);
}
void ProjectileBeamVisual::Draw(bool player){
    auto& s=*state_;if(!s.ready||(s.vertices.empty()&&s.cores.empty()))return;
    auto* dx=s.common->GetDxCommon();auto& profiler=dx->GetGpuProfiler();
    const auto token=profiler.Begin(dx->GetCommandList(),ReepEngine::GpuTimestampProfiler::Stage::kNormalShots,{});
    const auto& b=renderStyleComparison::GetNormalBeamSettings();
    if(b.solidPrism&&b.energyProfile){
        auto linear=[](float value){value=std::clamp(value,0.f,1.f);return value<=.04045f?value/12.92f:std::pow((value+.055f)/1.055f,2.4f);};
        const auto hue=player?b.playerColorSRGB:b.enemyColorSRGB;
        const ReepEngine::Vector4 colorCore{linear(hue.x),linear(hue.y),linear(hue.z),b.coreBrightness};
        const float white=player?b.coreWhiteness:b.enemyCoreWhiteness;
        const float coreWidth=player?b.coreWidth:b.enemyCoreWidth;
        const float glowBudget=1/std::sqrt((std::max)(1.f,static_cast<float>(s.shotCount)/16.f));
        const auto& settings = renderStyleComparison::GetSettings().presentation;
        const bool coreBloom = settings.beamVariant == renderStyleComparison::BeamVariant::kCoreBloom;
        const float haloOpacity = coreBloom ? CoreBloomOpacity(settings.coreBloomStrength) : b.haloOpacity;
        s.renderer.Draw(s.vertices,s.camera,b.brightness,haloOpacity*glowBudget,0,2.5f,.3f,0,player?14u:15u,.3f,&colorCore);
        if (!coreBloom) {
            s.bodyRenderer.Draw(s.bodies,s.camera,b.brightness,b.opacity,white,coreWidth,.3f,0,player?16u:17u,.3f,&colorCore);
        }
        s.solidRenderer.Draw(s.cores,s.camera,b.brightness,1,white,coreWidth,.3f,0,player?10u:11u,.3f,&colorCore);
    }else if(b.solidPrism){
        s.solids.clear();s.solids.insert(s.solids.end(),s.cores.begin(),s.cores.end());s.solids.insert(s.solids.end(),s.bodies.begin(),s.bodies.end());
        s.solidRenderer.Draw(s.solids,s.camera,b.brightness,b.opacity,b.coreWhiteness,2.5f,.3f,0,player?8u:9u);
        const float glowBudget=1/std::sqrt((std::max)(1.f,static_cast<float>(s.shotCount)/16.f));
        s.renderer.Draw(s.vertices,s.camera,b.brightness,b.haloOpacity*glowBudget,0,2.5f,.3f,0,player?12u:13u);
    }else s.renderer.Draw(s.vertices,s.camera,b.brightness,b.opacity,b.opaqueCore?b.haloOpacity:0,2.5f,.3f,0,b.opaqueCore?(player?6u:7u):(player?4u:5u));
    profiler.End(dx->GetCommandList(),token);
    s.common->CommonDrawSetting(ReepEngine::Object3dCommon::BlendMode::kNormal);
}
