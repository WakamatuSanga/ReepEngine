#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace ReepEngine {

namespace gltfFileIo {
inline std::string ResolveRelativePath(const std::string& baseFilePath, const std::string& relativePath) {
    return (std::filesystem::path(baseFilePath).parent_path() / std::filesystem::path(relativePath)).generic_string();
}

inline bool LoadFileToString(const std::string& filePath, std::string& outText) {
    std::ifstream stream{ std::filesystem::path(filePath) };
    if (!stream.is_open()) {
        return false;
    }

    std::ostringstream buffer;
    buffer << stream.rdbuf();
    outText = buffer.str();
    return true;
}

inline bool LoadBinaryFile(const std::string& filePath, std::vector<uint8_t>& outBinary) {
    std::ifstream stream{ std::filesystem::path(filePath), std::ios::binary };
    if (!stream.is_open()) {
        return false;
    }

    stream.seekg(0, std::ios::end);
    std::streamoff byteLength = stream.tellg();
    if (byteLength <= 0) {
        outBinary.clear();
        return true;
    }
    stream.seekg(0, std::ios::beg);

    outBinary.resize(static_cast<size_t>(byteLength));
    stream.read(reinterpret_cast<char*>(outBinary.data()), byteLength);
    return stream.good() || stream.eof();
}
}

} // namespace ReepEngine
