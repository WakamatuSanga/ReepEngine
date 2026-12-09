#include "RailShooterCameraRig.h"

#include "Engine/Game/RailShooter/RailPathRuntimeV2.h"
#include "Engine/Level/LevelRailRuntime.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kMinimumLengthSquared = 0.0000001f;
constexpr float kMinimumRailLength = 0.0001f;

float LengthSquared(const ReepEngine::Vector3& value) {
    return value.x * value.x + value.y * value.y + value.z * value.z;
}

bool IsFinite(const ReepEngine::Vector3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool IsUsableDirection(const ReepEngine::Vector3& value) {
    return IsFinite(value) && LengthSquared(value) > kMinimumLengthSquared;
}

ReepEngine::Vector3 Normalize(const ReepEngine::Vector3& value, const ReepEngine::Vector3& fallback) {
    if (!IsUsableDirection(value)) return fallback;
    const float inverseLength = 1.0f / std::sqrt(LengthSquared(value));
    return { value.x * inverseLength, value.y * inverseLength, value.z * inverseLength };
}

float WrapDistance(float distance, float totalLength) {
    if (totalLength <= kMinimumRailLength) return 0.0f;
    float wrapped = std::fmod(distance, totalLength);
    if (wrapped < 0.0f) wrapped += totalLength;
    return wrapped;
}
}

RailShooterCameraRig::RailFlightPoseSnapshot
RailShooterCameraRig::GetRailFlightPoseSnapshot(float lookAheadDistance) const {
    RailFlightPoseSnapshot snapshot;
    snapshot.railDistance = railDistance_;
    snapshot.railRevision = railRuntime_ ? railRuntime_->GetRebuildCount() : 0;
    snapshot.railIndex = selectedRailIndex_;
    snapshot.running =
        IsCameraRigActive() &&
        GetMode() == Mode::kRail &&
        autoPlay_;

    if (!IsCameraRigActive() ||
        GetMode() != Mode::kRail ||
        !currentEvaluationValid_ ||
        selectedRailId_.empty()) {
        return snapshot;
    }

    const bool loopEnabled = debugLoop_ || selectedRailLoop_;
    const float safeLookAhead = std::clamp(lookAheadDistance, 0.1f, 100.0f);
    bool resolved = false;

    if (!forceLegacyForward_ &&
        runtimeV2PoseValid_ &&
        runtimeV2Trial_ &&
        runtimeV2Trial_->IsValid()) {
        const float totalLength = runtimeV2Trial_->GetTotalLength();
        const float currentDistance = loopEnabled
            ? WrapDistance(railDistance_, totalLength)
            : std::clamp(railDistance_, 0.0f, totalLength);
        const float aheadDistance = loopEnabled
            ? WrapDistance(currentDistance + safeLookAhead, totalLength)
            : std::clamp(currentDistance + safeLookAhead, 0.0f, totalLength);
        const ReepEngine::RailPathSample currentSample = runtimeV2Trial_->SampleByDistance(currentDistance);
        const ReepEngine::RailPathSample aheadSample = runtimeV2Trial_->SampleByDistance(aheadDistance);
        if (currentSample.valid &&
            aheadSample.valid &&
            IsUsableDirection(currentSample.tangent) &&
            IsUsableDirection(aheadSample.tangent)) {
            snapshot.currentForward = Normalize(currentSample.tangent, snapshot.currentForward);
            snapshot.aheadForward = Normalize(aheadSample.tangent, snapshot.currentForward);
            snapshot.up = Normalize(railCameraPose_.up, { 0.0f, 1.0f, 0.0f });
            snapshot.runtimeV2Active = true;
            resolved = true;
        }
    }

    if (!resolved && railRuntime_) {
        const float totalLength = selectedRailTotalLength_;
        const float aheadDistance = loopEnabled
            ? WrapDistance(railDistance_ + safeLookAhead, totalLength)
            : std::clamp(railDistance_ + safeLookAhead, 0.0f, totalLength);
        const ReepEngine::LevelRailEvaluation current = railRuntime_->EvaluateByDistance(
            selectedRailId_, railDistance_, loopEnabled);
        const ReepEngine::LevelRailEvaluation ahead = railRuntime_->EvaluateByDistance(
            selectedRailId_, aheadDistance, loopEnabled);
        if (current.valid && ahead.valid &&
            IsUsableDirection(current.forward) &&
            IsUsableDirection(ahead.forward)) {
            snapshot.currentForward = Normalize(current.forward, snapshot.currentForward);
            snapshot.aheadForward = Normalize(ahead.forward, snapshot.currentForward);
            snapshot.up = { 0.0f, 1.0f, 0.0f };
            resolved = true;
        }
    }

    snapshot.valid = resolved &&
        IsUsableDirection(snapshot.currentForward) &&
        IsUsableDirection(snapshot.aheadForward) &&
        IsUsableDirection(snapshot.up);
    return snapshot;
}

float RailShooterCameraRig::GetSceneryDistance() const {
    if(GetMode()==Mode::kRail||GetMode()==Mode::kRailEndStopped)return railDistance_;
    if(GetMode()==Mode::kRailFinishedStraight&&!selectedRailId_.empty()){
        const float length=GetActiveRailTotalLength();const auto end=SampleSceneryFrame(length);const ReepEngine::Vector3 p{end.m[3][0],end.m[3][1],end.m[3][2]};
        return length+(currentPosition_.x-p.x)*currentForward_.x+(currentPosition_.y-p.y)*currentForward_.y+(currentPosition_.z-p.z)*currentForward_.z;
    }
    return currentPosition_.x*currentForward_.x+currentPosition_.y*currentForward_.y+currentPosition_.z*currentForward_.z;
}
ReepEngine::Matrix4x4 RailShooterCameraRig::SampleSceneryFrame(float absoluteDistance) const {
    ReepEngine::Vector3 p=currentPosition_,f=Normalize(currentForward_,{0,0,1});bool sampled=false;
    const bool rail=GetMode()!=Mode::kDisabled&&GetMode()!=Mode::kStraight&&!selectedRailId_.empty();
    const bool loop=debugLoop_||selectedRailLoop_;float total=GetActiveRailTotalLength(),at=absoluteDistance;
    if(rail&&total>kMinimumRailLength){
        at=loop?WrapDistance(absoluteDistance,total):std::clamp(absoluteDistance,0.f,total);
        if(!forceLegacyForward_&&runtimeV2PoseValid_&&runtimeV2Trial_&&runtimeV2Trial_->IsValid()){
            const auto point=runtimeV2Trial_->SampleByDistance(at);if(point.valid){p=point.position;f=Normalize(point.tangent,f);sampled=true;}
        }
        if(!sampled&&railRuntime_){const auto point=railRuntime_->EvaluateByDistance(selectedRailId_,at,loop);if(point.valid){p=point.position;f=Normalize(point.forward,f);sampled=true;}}
        if(sampled&&!loop){const float beyond=absoluteDistance-at;p={p.x+f.x*beyond,p.y+f.y*beyond,p.z+f.z*beyond};}
    }
    if(!sampled){const float d=absoluteDistance-(p.x*f.x+p.y*f.y+p.z*f.z);p={p.x+f.x*d,p.y+f.y*d,p.z+f.z*d};}
    const ReepEngine::Vector3 axis=std::fabs(f.y)<.95f?ReepEngine::Vector3{0,1,0}:ReepEngine::Vector3{1,0,0};
    const ReepEngine::Vector3 right=Normalize({axis.y*f.z-axis.z*f.y,axis.z*f.x-axis.x*f.z,axis.x*f.y-axis.y*f.x},{1,0,0});
    const ReepEngine::Vector3 up{f.y*right.z-f.z*right.y,f.z*right.x-f.x*right.z,f.x*right.y-f.y*right.x};
    auto result=ReepEngine::matrixMath::MakeIdentity4x4();const ReepEngine::Vector3 basis[]{right,up,f,p};for(int row=0;row<4;++row){result.m[row][0]=basis[row].x;result.m[row][1]=basis[row].y;result.m[row][2]=basis[row].z;}return result;
}
