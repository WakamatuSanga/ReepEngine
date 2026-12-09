#pragma once
#include "Engine/Animation/AnimationClip.h"
#include <string>

namespace ReepEngine {

struct Skeleton;

class GltfAnimationLoader {
public:
    static bool LoadFirstClipFromFile(const std::string& filePath, const Skeleton& referenceSkeleton, AnimationClip& outClip);
    static bool LoadFirstNodeClipFromFile(const std::string& filePath, AnimationClip& outClip);
};

} // namespace ReepEngine
