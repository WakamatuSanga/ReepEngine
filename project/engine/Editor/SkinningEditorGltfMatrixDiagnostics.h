#pragma once

#include "KrakenPreviewAssetMode.h"
#include "SkinningEditorSkeletonComparison.h"
#include "Engine/Graphics/Model/GltfNodeMatrixDiagnostics.h"

namespace ReepEngine {

struct SkinningEditorGltfMatrixDiagnosticsState {
    KrakenPreviewAssetMode assetMode =
        KrakenPreviewAssetMode::kOriginalMatrix;
    KrakenPreviewAssetMode requestedAssetMode =
        KrakenPreviewAssetMode::kOriginalMatrix;
    GltfNodeMatrixDiagnostics nodeDiagnostics{};
    SkinningEditorSkeletonSnapshot originalSnapshot{};
    SkinningEditorSkeletonSnapshot compatibleSnapshot{};
    SkinningEditorSkeletonComparisonResult comparison{};
    bool hasNodeDiagnostics = false;
    bool hasPendingLoadRequest = false;
};

} // namespace ReepEngine
