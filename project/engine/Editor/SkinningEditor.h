#pragma once
#include "Engine/Animation/AnimationClip.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

enum class KrakenPreviewAssetMode : std::uint8_t;
namespace ReepEngine {
class Camera;
class GltfSkinnedModel;
}
class SkinningEditorKrakenMotionPreview;
namespace ReepEngine {
struct GltfNodeMatrixDiagnostics;
struct GltfSkinnedMaterialDiagnostics;
struct GltfSkinnedPrimitiveDiagnostics;
struct SkinningEditorGltfMatrixDiagnosticsState;
struct SkinningEditorSkinnedMaterialDiagnosticsState;
struct SkinningEditorSkinnedPrimitiveDiagnosticsState;
struct SkinningEditorSkeletonSnapshot;
struct Skeleton;
}

class SkinningEditor {
public:
    struct BoundsInfo {
        bool isValid = false;
        ReepEngine::Vector3 min{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 max{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 size{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 center{ 0.0f, 0.0f, 0.0f };
    };

    struct TargetPreviewInfo {
        BoundsInfo sourceBounds{};
        BoundsInfo skinnedBounds{};
        ReepEngine::Vector3 rootNodeScale{ 1.0f, 1.0f, 1.0f };
        ReepEngine::Vector3 rootNodeTranslation{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 skeletonRootWorldScale{ 1.0f, 1.0f, 1.0f };
        ReepEngine::Vector3 skeletonRootWorldTranslation{ 0.0f, 0.0f, 0.0f };
        float previewScale = 1.0f;
        ReepEngine::Vector3 previewRotation{ 0.0f, 0.0f, 0.0f };
        ReepEngine::Vector3 defaultPreviewRotation{ 0.0f, 0.0f, 0.0f };
        std::string materialTexturePath;
        std::string resolvedTexturePath;
        uint32_t textureIndex = 0;
        bool usingWhiteFallback = false;
        bool usingUvCheckerFallback = false;
        int missingTextureCount = 0;
    };

    SkinningEditor();
    ~SkinningEditor();
    void Update(float unscaledDeltaTime);
    void DrawImGui();
    void DrawGizmo(const ReepEngine::Camera* camera);
    void DrawDebugOverlay(const ReepEngine::Camera* camera) const;

    void SetTarget(const std::string& label, ReepEngine::Skeleton* skeleton);
    void RegisterTarget(const std::string& label, ReepEngine::Skeleton* skeleton, const ReepEngine::AnimationClip* clip = nullptr);
    void RegisterTarget(
        const std::string& label,
        ReepEngine::Skeleton* skeleton,
        const ReepEngine::AnimationClip* clip,
        const std::string& targetType,
        const std::string& resolvedPath,
        const std::string& loadStatus,
        int boneCount,
        bool skinnedMeshLoaded,
        const TargetPreviewInfo& previewInfo = {});
    bool SelectTargetByLabel(const std::string& label);
    void ClearTarget();
    void ClearTargets();
    void SetClip(const ReepEngine::AnimationClip& clip, const std::string& statusMessage = {});
    void SetStatusMessage(const std::string& message);
    void SetGameViewRect(float x, float y, float width, float height);
    void ClearGameViewRect();
    void SetKrakenMotionPreviewTarget(ReepEngine::Skeleton* skeleton, ReepEngine::GltfSkinnedModel* model);
    void RefreshKrakenMotionPreviewDiagnostics();
    void SetKrakenGltfPreviewLoadResult(
        KrakenPreviewAssetMode assetMode,
        const ReepEngine::GltfNodeMatrixDiagnostics& diagnostics,
        const ReepEngine::SkinningEditorSkeletonSnapshot& snapshot);
    void SetKrakenSkinnedPrimitiveLoadResult(
        const ReepEngine::GltfSkinnedPrimitiveDiagnostics& diagnostics,
        const ReepEngine::GltfSkinnedModel* activeModel);
    void SetKrakenSkinnedMaterialLoadResult(
        const ReepEngine::GltfSkinnedMaterialDiagnostics& diagnostics,
        const ReepEngine::GltfSkinnedModel* activeModel);
    bool ConsumeKrakenGltfPreviewLoadRequest(
        KrakenPreviewAssetMode& assetMode);
    KrakenPreviewAssetMode GetKrakenPreviewAssetMode() const;

    void SetOpen(bool isOpen) { isOpen_ = isOpen; }
    bool IsOpen() const { return isOpen_; }
    int GetSelectedJointIndex() const { return selectedJointIndex_; }
    const ReepEngine::Skeleton* GetTargetSkeleton() const { return targetSkeleton_; }
    float GetActivePreviewScale() const;
    ReepEngine::Vector3 GetActivePreviewRotation() const;
    ReepEngine::Matrix4x4 GetActivePreviewWorldMatrix() const;
    bool IsGizmoInteracting() const { return isGizmoActive_ || isGizmoHovered_; }

private:
    static constexpr float kTimeEpsilon = 0.0001f;

    enum class GizmoOperation {
        kTranslate = 0,
        kRotate = 1,
        kScale = 2,
    };

    enum class GizmoSpace {
        kLocal = 0,
        kWorld = 1,
    };

    struct TargetEntry {
        std::string label;
        ReepEngine::Skeleton* skeleton = nullptr;
        ReepEngine::AnimationClip clip{};
        bool hasClip = false;
        std::string targetType = "preview";
        std::string resolvedPath;
        std::string loadStatus;
        int boneCount = 0;
        bool skinnedMeshLoaded = false;
        TargetPreviewInfo previewInfo{};
    };

    struct SelectedKeyHandle {
        std::string jointName;
        float time = 0.0f;
    };

    struct CopiedKeyData {
        std::string jointName;
        ReepEngine::Keyframe key{};
        float relativeTime = 0.0f;
    };

    struct TimelineSnapshot {
        ReepEngine::AnimationClip clip{};
        bool hasClip = false;
        float currentTime = 0.0f;
        int selectedJointIndex = -1;
        std::vector<SelectedKeyHandle> selectedKeys;
    };

    void DrawTimelineWindow();
    void DrawTransport();
    void DrawTimelineCanvas();
    void DrawSelectedJointKeys();
    void DrawSelectedKeyInspector();
    void ProcessTimelineShortcuts();
    void PushUndoSnapshot();
    void RestoreTimelineSnapshot(const TimelineSnapshot& snapshot);
    void UndoTimelineEdit();
    void RedoTimelineEdit();
    void AddKeyAtCurrentTime();
    void DeleteSelectedKey();
    void MoveSelectedKeyTime(float newTime);
    void MoveSelectedKeysByDelta(float deltaTime);
    void RefreshSelectionState();
    ReepEngine::JointTrack* GetSelectedJointTrack();
    const ReepEngine::JointTrack* GetSelectedJointTrack() const;
    float GetTimelineDuration() const;
    float TimeToScreenX(float time, float minX, float maxX) const;
    float ScreenXToTime(float screenX, float minX, float maxX) const;
    bool IsKeySelected(const std::string& jointName, float time) const;
    void ClearKeySelection();
    void SetSingleKeySelection(const std::string& jointName, float time);
    void ToggleKeySelection(const std::string& jointName, float time);
    void SyncPrimarySelectionFromSelectedKeys();
    void SelectAllKeys();
    void CopySelectedKeys();
    void PasteCopiedKeys();

    void CaptureCurrentPoseAsClip();
    void ApplyCurrentClipAtCurrentTime();
    void StopPlayback(bool resetTime);
    void SyncClipNameFromBuffer();
    std::string GetJsonPathOrDefault() const;
    bool SaveCurrentClipToJson(bool treatAsNewFile);
    bool LoadCurrentClipFromJson();
    void SetBufferText(std::array<char, 128>& buffer, const std::string& text);
    void SetPathBufferText(const std::string& text);
    void DeleteTargetAt(int targetIndex);
    void SyncTargetFromIndex();
    void StoreCurrentClipToCurrentTarget();
    std::string BuildTargetStatusMessage(const TargetEntry& target) const;

    void UpdateKrakenMotionPreview(float unscaledDeltaTime);
    void DrawKrakenMotionPreviewImGui();
    void DrawGltfNodeMatrixDiagnosticsImGui();
    void DrawSkinnedPrimitiveDiagnosticsImGui();
    void DrawSkinnedMaterialDiagnosticsImGui();
    void RequestKrakenPreviewAssetLoad(KrakenPreviewAssetMode assetMode);
    void ClearKrakenMotionPreviewTarget();
    bool IsKrakenMotionPreviewTarget() const;
    void BeginKrakenLegacyPoseEditingGuard() const;
    void EndKrakenLegacyPoseEditingGuard() const;
    bool isOpen_ = true;
    bool isTranslateGizmoEnabled_ = false;
    bool isGizmoActive_ = false;
    bool isGizmoHovered_ = false;
    bool showSkeletonDebugJoints_ = true;
    bool showSkeletonDebugLines_ = true;
    bool showJointLabels_ = false;
    bool showSelectedJointPanel_ = false;
    bool hasGameViewRect_ = false;
    float gameViewX_ = 0.0f;
    float gameViewY_ = 0.0f;
    float gameViewWidth_ = 0.0f;
    float gameViewHeight_ = 0.0f;
    GizmoOperation gizmoOperation_ = GizmoOperation::kTranslate;
    GizmoSpace gizmoSpace_ = GizmoSpace::kWorld;
    int gizmoActiveJointIndex_ = -1;
    std::vector<TargetEntry> targets_;
    int currentTargetIndex_ = -1;
    int syncedTargetIndex_ = -1;
    ReepEngine::Skeleton* targetSkeleton_ = nullptr;
    std::string targetLabel_ = "None";
    int selectedJointIndex_ = -1;
    int selectedTrackIndex_ = -1;
    int selectedKeyIndex_ = -1;
    bool isDraggingSelectedKey_ = false;
    bool isBoxSelecting_ = false;
    float boxSelectionStartX_ = 0.0f;
    float boxSelectionStartY_ = 0.0f;
    float boxSelectionCurrentX_ = 0.0f;
    float boxSelectionCurrentY_ = 0.0f;
    float draggedSelectionAnchorTime_ = 0.0f;
    float draggedSelectionPreviousTime_ = 0.0f;
    bool isSelectionDragHistoryCaptured_ = false;
    std::vector<SelectedKeyHandle> selectedKeys_;
    std::vector<CopiedKeyData> copiedKeys_;
    std::vector<TimelineSnapshot> undoStack_;
    std::vector<TimelineSnapshot> redoStack_;
    ReepEngine::AnimationClip currentClip_{};
    bool hasClip_ = false;
    bool isPlaying_ = false;
    bool isPaused_ = false;
    bool isLoop_ = true;
    float playbackSpeed_ = 1.0f;
    float currentTime_ = 0.0f;
    std::array<char, 128> clipNameBuffer_{};
    std::array<char, 260> jsonPathBuffer_{};
    std::string statusMessage_;
    std::unique_ptr<SkinningEditorKrakenMotionPreview> krakenMotionPreview_;
    std::unique_ptr<ReepEngine::SkinningEditorGltfMatrixDiagnosticsState>
        gltfMatrixDiagnosticsState_;
    std::unique_ptr<ReepEngine::SkinningEditorSkinnedPrimitiveDiagnosticsState>
        skinnedPrimitiveDiagnosticsState_;
    std::unique_ptr<ReepEngine::SkinningEditorSkinnedMaterialDiagnosticsState>
        skinnedMaterialDiagnosticsState_;
};
