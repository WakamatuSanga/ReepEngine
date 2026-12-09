#pragma once

#include "Engine/Graphics/Model/GltfSkinnedModelMaterialData.h"

namespace ReepEngine {

class GltfSkinnedModel;

struct SkinningEditorSkinnedMaterialDiagnosticsState {
    GltfSkinnedMaterialDiagnostics diagnostics{};
    const GltfSkinnedModel* activeModel = nullptr;
    bool hasDiagnostics = false;
};

} // namespace ReepEngine
