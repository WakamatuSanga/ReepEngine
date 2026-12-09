#pragma once

#include <array>
#include <filesystem>
#include <string>

namespace ReepEngine {

namespace resourcePath {
template <typename Exists>
std::filesystem::path FindInProject(const std::string& path, Exists exists) {
    const std::array<std::filesystem::path, 6> basePaths = {
        std::filesystem::path{},
        std::filesystem::path{ "project" },
        std::filesystem::path{ ".." } / "project",
        std::filesystem::path{ ".." } / ".." / "project",
        std::filesystem::path{ ".." } / ".." / ".." / "project",
        std::filesystem::path{ ".." } / ".." / ".." / ".." / "project",
    };

    for (const auto& root : basePaths) {
        const auto candidate = root.empty() ? std::filesystem::path(path) : root / path;
        if (exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

inline std::filesystem::path FindInProject(const std::string& path) {
    return FindInProject(path, [](const auto& candidate) { return std::filesystem::exists(candidate); });
}

inline std::string ResolveModelPath(const std::string& path) {
    const auto candidate = FindInProject(path);
    return candidate.lexically_normal().generic_string();
}
}

} // namespace ReepEngine
