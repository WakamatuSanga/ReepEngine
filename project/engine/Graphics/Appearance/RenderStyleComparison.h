#pragma once
#include "Engine/Math/Matrix4x4.h"
#include <cstdint>

namespace ReepEngine { class Camera; }
namespace renderStyleComparison {
enum class Mode { kOriginal, kAircraft, kAircraftAndBackground };
enum class Target : uint32_t { kNone, kPlayer, kNormalEnemy, kBackgroundModel };
enum class Candidate { kInitial, kEmphasized, kCloudSeaTarget };
enum class CloudVariant { kPrevious, kRefined, kAdjusted, kDepth };
enum class BeamVariant { kPrevious, kAdjusted, kDepth, kDepthLegacy, kCoreBloom };
enum class CoreBloomStrength { kNone, kWeak, kStrong };
enum class Diagnostic { kNone, kTargetColor, kLightDirection };
struct SurfaceSettings {
    float strength=.65f; int levels=3; float softness=.08f, shadowFloor=.35f;
    ReepEngine::Vector3 shadowColor{.65f,.75f,.90f};
    float highlightStrength=.18f, highlightWidth=.15f, rimStrength=.10f, rimPower=3;
    ReepEngine::Vector3 rimColor{.70f,.85f,1};
    float shadowThreshold=.32f, lightThreshold=.68f, middleBrightness=.5f;
    bool emphasizedBands=false;
    float bandExponent=8;
};
struct CandidateSettings {
    SurfaceSettings aircraft;
    SurfaceSettings background{.35f,3,.20f,.55f,{.72f,.80f,.92f},.05f,.22f,.02f,3,{.75f,.85f,1}};
    float skyStrength=.22f;
    ReepEngine::Vector3 skyZenith{.12f,.40f,.77f},skyHorizon{.56f,.76f,.94f};
    float cloudStrength=.25f;
    ReepEngine::Vector3 cloudShadow{.72f,.82f,1},cloudHighlight{1.02f,1.015f,1};
    float cloudContrast=0;
};
struct CloudCompositionSettings {
    bool enableCumulus=true,enableSea=true;
    float strength=1,tileSize=155,towerHeight=46,baseHeight=-31,scale=1,towerCoverage=.82f;
    ReepEngine::Vector2 worldOffset{};
    ReepEngine::Vector3 shadowColor{.13f,.34f,.65f},lightColor{1,.99f,.92f};
    float seaBelow=34,seaThickness=44,seaWidth=150,seaDepth=205,seaDensity=.62f;
    float resolution=.25f,viewSteps=1;
    float macroRelief=5.5f,mediumRelief=1.8f,fineRelief=.20f;
    float layoutVariation=.9f,bankFill=.65f;
    float seaNoiseMultiplier=1.4f,seaCoreWidth=.065f,seaShadowLift=.30f;
    ReepEngine::Vector3 seaShadowColor{.22f,.47f,.76f},seaLightColor{1,.99f,.94f};
    int farTraceSteps=48;
    bool depthLayout=false,volumetricBanks=true;
    float bankSpacing=52, corridorHalfWidth=13, bankScale=1, bankDensity=1;
    float nearVolumeRange=105,highCloudStrength=.26f;
    int depthFarSteps=48;
    int seaShapeMode=1;
    float seaShadeContrast=1;
};
CloudCompositionSettings MakeRefinedCloudSettings();
CloudCompositionSettings MakeAdjustedCloudSettings();
CloudCompositionSettings MakeDepthCloudSettings();
struct NormalBeamSettings {
    bool opaqueCore=false;
    float opacity=.90f,brightness=1.25f,haloOpacity=.10f;
    bool solidPrism=false;
    float widthScale=1.75f,lengthScale=1.15f,coreWhiteness=.72f,trailRatio=.30f;
    bool energyProfile=false;
    float coreWidth=.34f,enemyCoreWidth=.16f,enemyCoreWhiteness=.30f,coreBrightness=1.75f;
    ReepEngine::Vector3 playerColorSRGB{1,.88f,.02f},enemyColorSRGB{1,.035f,.015f};
};
NormalBeamSettings MakeLaserBeamSettings();
NormalBeamSettings MakeCoreBloomBeamSettings();
struct TargetSettings {
    int stage=3; // 1: aircraft/light/color, 2: normal shots, 3: distant composition
    float playerScale=1.10f, outlinePixels=1.0f;
    ReepEngine::Vector3 sunTravelDirection{-.52f,-.78f,.35f},sunColor{1,.97f,.91f};
    float playerBeamLength=.65f, playerBeamWidth=.045f;
    float enemyBeamLength=.55f, enemyBeamWidth=.060f;
    float outerFlameScale=.62f,outerFlameAlpha=.90f;
    CloudCompositionSettings clouds;
    CloudVariant cloudVariant=CloudVariant::kPrevious;
    CloudCompositionSettings refinedClouds=MakeRefinedCloudSettings();
    CloudCompositionSettings adjustedClouds=MakeAdjustedCloudSettings();
    CloudCompositionSettings depthClouds=MakeDepthCloudSettings();
    BeamVariant beamVariant=BeamVariant::kPrevious;
    NormalBeamSettings previousBeams;
    NormalBeamSettings adjustedBeams{true,.98f,1.55f,.10f};
    NormalBeamSettings depthBeams=MakeLaserBeamSettings();
    NormalBeamSettings legacyDepthBeams{true,.90f,1.30f,.16f,true,1.75f,1.15f,.72f,.30f};
    NormalBeamSettings coreBloomBeams=MakeCoreBloomBeamSettings();
    CoreBloomStrength coreBloomStrength=CoreBloomStrength::kWeak;
};
CandidateSettings MakeEmphasizedCandidate();
CandidateSettings MakeTargetCandidate();
struct Settings {
    Mode mode=Mode::kOriginal;
    Candidate candidate=Candidate::kInitial;
    Diagnostic diagnostic=Diagnostic::kNone;
    bool player=true,normalEnemies=true,backgroundModels=true;
    CandidateSettings initial,emphasized=MakeEmphasizedCandidate(),target=MakeTargetCandidate();
    TargetSettings presentation;
};
struct SurfaceData { ReepEngine::Vector4 control{},shadow{},highlight{},rim{},bands{},sun{},sunColor{}; };
struct BackgroundData { ReepEngine::Vector4 control{},zenith{},horizon{},cloudShadow{},cloudHighlight{},sun{},sunColor{},cumulus{},cumulusExtra{},cumulusDistribution{},seaShape{},cumulusShadow{},cumulusLight{},cloudRelief{},cloudLayout{},seaRefinement{},seaContour{},depthControl{},depthStyle{}; };
const Settings& GetSettings();
const CloudCompositionSettings& GetCloudSettings();
const NormalBeamSettings& GetNormalBeamSettings();
bool IsRefinedClouds();
bool IsTargetPresentation();
bool IsTargetBackground();
float PlayerDisplayScale();
float AircraftOutlinePixels(Target target);
// Capture the configured ordinary view once; rail/camera rotation never recaptures it.
void InitializeGameplay(const ReepEngine::Camera& reference);
void CaptureSunFromCamera(const ReepEngine::Camera& reference);
SurfaceData ResolveSurface(Target target);
BackgroundData ResolveBackground();
void DrawImGui();
void DrawCloudImGui();
class GameDrawScope {
public:
    GameDrawScope(); ~GameDrawScope();
    GameDrawScope(const GameDrawScope&)=delete;
    GameDrawScope& operator=(const GameDrawScope&)=delete;
private: bool previous_;
};
}
