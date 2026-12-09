#include "ModelCommon.h"
#include <cassert>

namespace ReepEngine {

void ModelCommon::Initialize(DirectXCommon* dxCommon) {
    assert(dxCommon);
    dxCommon_ = dxCommon;
}

} // namespace ReepEngine
