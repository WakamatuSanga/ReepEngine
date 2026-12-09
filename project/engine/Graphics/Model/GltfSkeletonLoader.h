#pragma once
#include <memory>
#include <string>

namespace ReepEngine {

struct Skeleton;
struct GltfNodeMatrixDiagnostics;

class GltfSkeletonLoader {
public:
    static std::unique_ptr<Skeleton> LoadFromFile(
        const std::string& filePath,
        GltfNodeMatrixDiagnostics* diagnostics = nullptr);
};

} // namespace ReepEngine
