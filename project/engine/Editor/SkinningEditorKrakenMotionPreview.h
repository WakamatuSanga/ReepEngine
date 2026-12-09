#pragma once

#include "Engine/Game/Boss/Kraken/KrakenTentaclePoseEvaluator.h"
#include "Matrix4x4.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ReepEngine {
class Camera;
class GltfSkinnedModel;
}
class SkinningEditorKrakenAttackMotion;
class SkinningEditorKrakenBoneColliderPhaseControl;
class SkinningEditorKrakenBoneColliderPreviewCollection;
struct KrakenTentacleAttackPoseResult;
namespace ReepEngine { struct Skeleton; }

class SkinningEditorKrakenMotionPreview {
public:
    enum class Mode {
        kManual,
        kIdleSway,
        kAttackSlamPreview,
    };

    using Chain = KrakenTentacleChain;

    struct BoundsSnapshot {
        bool isValid = false;
        ReepEngine::Vector3 min{};
        ReepEngine::Vector3 max{};
        ReepEngine::Vector3 size{};
    };

    struct Diagnostics {
        uint32_t paletteMatrixCount = 0;
        uint32_t nonFinitePaletteMatrixCount = 0;
        uint32_t identityPaletteMatrixCount = 0;
        uint32_t changedPaletteMatrixCount = 0;
        uint32_t weightReferencedJointCount = 0;
        uint32_t skinnedVertexCount = 0;
        uint32_t nonFiniteSkinnedVertexCount = 0;
        uint32_t verticesWithoutWeights = 0;
        uint32_t invalidJointInfluenceCount = 0;
        uint32_t nonFiniteWeightCount = 0;
        uint32_t invalidWeightSumVertexCount = 0;
        uint32_t maxPositiveInfluences = 0;
        BoundsSnapshot sourceBounds{};
        BoundsSnapshot skinnedBounds{};
        bool skeletonEnabled = false;
        bool paletteUpdateSucceeded = false;
        bool skinningUpdateSucceeded = false;
        bool boneOverlaySynchronized = false;
        bool abnormalBoundsDetected = false;
        bool safetyRecoveryOccurred = false;
        uint32_t safetyRecoveryCount = 0;
    };

    ~SkinningEditorKrakenMotionPreview();

    void SetTarget(ReepEngine::Skeleton* skeleton, ReepEngine::GltfSkinnedModel* model);
    void ClearTarget();
    void Update(
        float unscaledDeltaTime,
        int selectedJointIndex,
        const ReepEngine::Matrix4x4& previewWorldMatrix);
    void DrawImGui(int selectedJointIndex);
    void RefreshDiagnosticsAndRecover();
    void ReturnToBindPoseFromEditor();
    bool ShouldDrawBoneColliderDebugOverlay() const;
    void DrawBoneColliderDebugOverlay(
        const ReepEngine::Camera* camera,
        float viewX,
        float viewY,
        float viewWidth,
        float viewHeight) const;

    bool IsTarget(const ReepEngine::Skeleton* skeleton) const;
    bool IsProceduralActive() const;

private:
    struct BindLocalPose {
        ReepEngine::Vector3 translate{};
        ReepEngine::Vector3 rotate{};
        ReepEngine::Vector3 scale{ 1.0f, 1.0f, 1.0f };
    };

    struct AttackTipDiagnostics {
        bool valid = false;
        int jointIndex = -1;
        ReepEngine::Vector3 skeletonPosition{};
        ReepEngine::Vector3 worldPosition{};
        ReepEngine::Vector3 bindSkeletonPosition{};
        ReepEngine::Vector3 bindWorldPosition{};
        float distanceFromBind = 0.0f;
    };

    static constexpr const char* kExpectedRootName = "Kraken_Tentacle_Rig_Root";
    static constexpr std::size_t kExpectedJointCount = 41;

    void CaptureBindPose();
    bool DetectChains();
    bool ValidateBindPose() const;
    bool ValidateCurrentPose() const;
    void RestoreBindLocals();
    void ApplyCurrentPose();
    void ApplyManualPose();
    void ApplyIdleSwayPose();
    void ApplyAttackPose();
    void UpdateAttackMotion(float unscaledDeltaTime);
    void DrawAttackMotionImGui();
    void CaptureBindTipPositions();
    void RefreshAttackTipDiagnostics();
    void InitializeBoneColliderPreview();
    void ClearBoneColliderPreview();
    void RefreshBoneColliderPreview(bool forceRebuild = false);
    void DrawBoneColliderPreviewImGui();
    void DrawBoneColliderPhaseControlImGui();
    std::size_t ResolveBoneColliderChainIndex() const;
    void RefreshBoneColliderPhaseControl();
    void ReturnToBindPose(bool clearError);
    void SwitchToManual();
    void StartIdleSway();
    void UpdateSelectedChainFromJoint(int selectedJointIndex);
    void ResetIdleSettings();
    void CaptureBindPalette();
    void RefreshDiagnostics();
    uint32_t CountChangedPaletteMatrices(const std::vector<ReepEngine::Matrix4x4>& palette) const;
    bool IsBoundsAbnormal(const BoundsSnapshot& source, const BoundsSnapshot& skinned) const;
    void SetHierarchyError(const std::string& message);

    ReepEngine::Skeleton* skeleton_ = nullptr;
    ReepEngine::GltfSkinnedModel* model_ = nullptr;
    std::vector<BindLocalPose> bindPose_;
    std::vector<ReepEngine::Vector3> bindLocalEulerRadians_;
    std::vector<ReepEngine::Vector3> manualRotationDegrees_;
    KrakenTentacleIdlePoseResult idlePoseResult_{};
    std::vector<ReepEngine::Matrix4x4> bindPalette_;
    std::vector<ReepEngine::Vector3> bindChainTipSkeletonPositions_;
    std::vector<ReepEngine::Vector3> bindChainWeakPointSkeletonPositions_;
    std::vector<Chain> chains_;
    std::unique_ptr<SkinningEditorKrakenAttackMotion> attackMotion_;
    std::unique_ptr<KrakenTentacleAttackPoseResult> attackPoseResult_;
    std::unique_ptr<SkinningEditorKrakenBoneColliderPreviewCollection>
        boneColliderPreview_;
    std::unique_ptr<SkinningEditorKrakenBoneColliderPhaseControl>
        boneColliderPhaseControl_;
    Diagnostics diagnostics_{};
    AttackTipDiagnostics attackTipDiagnostics_{};
    std::string hierarchyError_;
    std::string runtimeError_;
    Mode mode_ = Mode::kManual;
    bool isPaused_ = true;
    bool rootRotationAllowed_ = false;
    bool applyAllChains_ = true;
    bool hierarchyValid_ = false;
    bool targetCompatible_ = false;
    bool recovering_ = false;
    int selectedChainIndex_ = 0;
    float motionTime_ = 0.0f;
    float frequencyHz_ = 0.35f;
    float rootAmplitudeDegrees_ = 3.0f;
    float tipAmplitudeDegrees_ = 15.0f;
    float secondaryAmplitudeDegrees_ = 6.0f;
    float chainPhaseRadians_ = 0.75f;
    float phaseAlongChainRadians_ = 0.55f;
    ReepEngine::Matrix4x4 previewWorldMatrix_ = ReepEngine::matrixMath::MakeIdentity4x4();
};
