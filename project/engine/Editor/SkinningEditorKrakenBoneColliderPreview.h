#pragma once

#include "Engine/Game/Boss/Kraken/KrakenTentacleColliderEvaluator.h"
#include "Matrix4x4.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ReepEngine { struct Skeleton; }

struct KrakenBoneColliderPreviewSettings {
    bool showPreview = true;
    bool showCapsules = true;
    bool showTipSphere = true;
    bool showOnlySelected = false;
    bool depthTest = false;
    bool showAllChains = false;
    bool showAttackColliders = true;
    bool showDamageColliders = true;
    bool showWeakPointColliders = true;
    float globalRadiusScale = 1.0f;
};

struct KrakenColliderPreviewPhaseState {
    bool previewVisible = true;
    bool phaseActive = false;
    bool gameplayRegistered = false;
    KrakenColliderPhaseReason phaseReason = KrakenColliderPhaseReason::kMotionStateInvalid;
    std::uint64_t lastPhaseTransitionFrame = ~std::uint64_t{0};
};

struct KrakenBoneColliderPreview : KrakenColliderPreviewPhaseState {
    std::uint32_t colliderIndex = 0;
    std::uint32_t chainIndex = 0;
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kDamage;
    int startJointIndex = -1;
    int endJointIndex = -1;
    float normalizedStart = 0.0f;
    float normalizedEnd = 0.0f;
    float recommendedLocalRadius = 0.25f;
    float localRadius = 0.25f;
    float radiusScale = 1.0f;
    float worldRadius = 0.0f;
    ReepEngine::Vector3 worldStart{};
    ReepEngine::Vector3 worldEnd{};
    ReepEngine::Vector3 worldCenter{};
    ReepEngine::Vector3 worldDirection{ 0.0f, 1.0f, 0.0f };
    float worldLength = 0.0f;
    bool enabled = true;
    bool valid = false;
};

struct KrakenTipSphereColliderPreview : KrakenColliderPreviewPhaseState {
    std::uint32_t chainIndex = 0;
    KrakenColliderPreviewRole role = KrakenColliderPreviewRole::kWeakPoint;
    int tipJointIndex = -1;
    float localRadius = 0.30f;
    float radiusScale = 1.0f;
    float worldRadius = 0.0f;
    ReepEngine::Vector3 worldPosition{};
    ReepEngine::Vector3 bindWorldPosition{};
    float distanceFromBind = 0.0f;
    bool enabled = true;
    bool valid = false;
};

struct KrakenBoneColliderPreviewDiagnostics {
    std::uint32_t chainCount = 0;
    std::uint32_t selectedChainIndex = 0;
    std::uint32_t chainBoneCount = 0;
    std::uint32_t capsuleCount = 0;
    std::uint32_t tipSphereCount = 0;
    std::uint32_t enabledColliderCount = 0;
    std::uint32_t disabledColliderCount = 0;
    std::uint32_t invalidJointIndexCount = 0;
    std::uint32_t zeroLengthCapsuleCount = 0;
    std::uint32_t nonFinitePositionCount = 0;
    std::uint32_t nonFiniteRadiusCount = 0;
    std::uint32_t nonPositiveRadiusCount = 0;
    std::uint32_t lastDebugDrawShapeCount = 0;
    std::uint64_t currentPoseUpdateCount = 0;
    std::uint64_t debugDrawCount = 0;
    std::uint64_t tipSphereUpdateCount = 0;
    bool currentPoseFollowing = false;
    std::string lastError;
    std::string lastWarning;
};

class SkinningEditorKrakenBoneColliderPreview {
public:
    void Reset();
    void Clear();
    bool Rebuild(
        std::uint32_t detectedChainCount,
        std::uint32_t chainIndex,
        const std::vector<int>& chainJoints,
        int skeletonRootJointIndex,
        std::size_t skeletonJointCount,
        const ReepEngine::Vector3& bindTipSkeletonPosition);
    void Update(
        const ReepEngine::Skeleton& skeleton,
        const ReepEngine::Matrix4x4& previewWorldMatrix);

    bool MatchesChain(
        std::uint32_t chainIndex,
        const std::vector<int>& chainJoints) const;
    void ResetRecommendedRadii();
    void SetAllEnabled(bool enabled);
    void SelectFirst();
    void SelectNext();
    void SetSelectedColliderIndex(std::size_t colliderIndex);
    void ResetDiagnostics();
    void RunDiagnostics(const ReepEngine::Skeleton& skeleton);
    void RecordDebugDraw(std::uint32_t shapeCount) const;

    void SetGlobalRadiusScale(float scale) { settings_.globalRadiusScale = scale; }
    const std::vector<KrakenBoneColliderPreview>& GetCapsules() const {
        return capsules_;
    }
    const KrakenTipSphereColliderPreview& GetTipSphere() const {
        return tipSphere_;
    }
    bool ApplyCapsuleEdit(std::size_t index, const KrakenBoneColliderPreview& edit);
    bool ApplyTipSphereEdit(const KrakenTipSphereColliderPreview& edit);
    void SetCapsulePhase(std::size_t index, const KrakenColliderPreviewPhaseState& phase);
    void SetTipSpherePhase(const KrakenColliderPreviewPhaseState& phase);
    const std::vector<int>& GetChainJoints() const { return chainJoints_; }
    const KrakenBoneColliderPreviewDiagnostics& GetDiagnostics() const {
        return diagnostics_;
    }
    std::size_t GetSelectedColliderIndex() const {
        return selectedColliderIndex_;
    }
    std::size_t GetSelectableColliderCount() const;
    bool IsTipSphereSelected() const;

private:
    bool SetCapsuleJointPair(std::size_t index, int startJointIndex, int endJointIndex);
    void RefreshDiagnostics(const ReepEngine::Skeleton& skeleton);
    void SetRebuildError(const std::string& message);

    KrakenBoneColliderPreviewSettings settings_{};
    std::vector<KrakenBoneColliderPreview> capsules_;
    KrakenTipSphereColliderPreview tipSphere_{};
    mutable KrakenBoneColliderPreviewDiagnostics diagnostics_{};
    std::vector<int> chainJoints_;
    ReepEngine::Vector3 bindTipSkeletonPosition_{};
    int skeletonRootJointIndex_ = -1;
    std::uint32_t detectedChainCount_ = 0;
    std::uint32_t selectedChainIndex_ = 0;
    std::size_t selectedColliderIndex_ = 0;
    bool hasBindTipPosition_ = false;
};

const char* GetKrakenColliderPreviewRoleJapaneseLabel(
    KrakenColliderPreviewRole role);
