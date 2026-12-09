#pragma once

#include "Engine/Graphics/Model/GltfSkinnedModelPrimitiveData.h"

namespace ReepEngine {

class GltfSkinnedModel;

struct SkinningEditorSkinnedPrimitiveDiagnosticsState {
    GltfSkinnedPrimitiveDiagnostics diagnostics{};
    const GltfSkinnedModel* activeModel = nullptr;
    bool hasDiagnostics = false;
};

} // namespace ReepEngine
