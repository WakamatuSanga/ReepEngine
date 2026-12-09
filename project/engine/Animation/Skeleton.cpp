#include "Skeleton.h"
#include "Engine/Math/Matrix4x4.h"
#include "AnimationClip.h"
#include <cmath>
#include <utility>

namespace ReepEngine {

namespace {
    Quaternion NormalizeQuaternion(const Quaternion& quaternion) {
        float length = std::sqrt(
            (quaternion.x * quaternion.x) +
            (quaternion.y * quaternion.y) +
            (quaternion.z * quaternion.z) +
            (quaternion.w * quaternion.w));
        if (length <= 0.000001f) {
            return {};
        }

        float invLength = 1.0f / length;
        return {
            quaternion.x * invLength,
            quaternion.y * invLength,
            quaternion.z * invLength,
            quaternion.w * invLength
        };
    }

    Quaternion MultiplyQuaternion(const Quaternion& lhs, const Quaternion& rhs) {
        return NormalizeQuaternion({
            (lhs.w * rhs.x) + (lhs.x * rhs.w) + (lhs.y * rhs.z) - (lhs.z * rhs.y),
            (lhs.w * rhs.y) - (lhs.x * rhs.z) + (lhs.y * rhs.w) + (lhs.z * rhs.x),
            (lhs.w * rhs.z) + (lhs.x * rhs.y) - (lhs.y * rhs.x) + (lhs.z * rhs.w),
            (lhs.w * rhs.w) - (lhs.x * rhs.x) - (lhs.y * rhs.y) - (lhs.z * rhs.z)
            });
    }

    Quaternion ConvertEulerXYZToQuaternion(const Vector3& euler) {
        float halfX = euler.x * 0.5f;
        float halfY = euler.y * 0.5f;
        float halfZ = euler.z * 0.5f;
        Quaternion rotateX{ std::sin(halfX), 0.0f, 0.0f, std::cos(halfX) };
        Quaternion rotateY{ 0.0f, std::sin(halfY), 0.0f, std::cos(halfY) };
        Quaternion rotateZ{ 0.0f, 0.0f, std::sin(halfZ), std::cos(halfZ) };
        return MultiplyQuaternion(MultiplyQuaternion(rotateX, rotateY), rotateZ);
    }

    Matrix4x4 MakeQuaternionRotationMatrix(const Quaternion& quaternion) {
        Quaternion q = NormalizeQuaternion(quaternion);
        return matrixMath::MakeRotationFromUnitQuaternion(q);
    }

    Matrix4x4 MakeAffineMatrix(const QuaternionTransform& transform) {
        Matrix4x4 scaleMatrix = matrixMath::MakeScale(transform.scale);
        Matrix4x4 rotationMatrix = MakeQuaternionRotationMatrix(transform.rotate);
        Matrix4x4 translateMatrix = matrixMath::MakeTranslate(transform.translate);
        return matrixMath::Multipty(matrixMath::Multipty(scaleMatrix, rotationMatrix), translateMatrix);
    }

    bool IsZeroMatrix(const Matrix4x4& matrix) {
        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < 4; ++column) {
                if (std::fabs(matrix.m[row][column]) > 0.000001f) {
                    return false;
                }
            }
        }
        return true;
    }

    void CreateJoint(const Node& node, const std::optional<int32_t>& parent, std::vector<Joint>& joints) {
        const int32_t index = static_cast<int32_t>(joints.size());
        Joint joint{};
        joint.name = node.name;
        joint.transform = node.transform;
        joint.localMatrix = IsZeroMatrix(node.localMatrix) ? MakeAffineMatrix(node.transform) : node.localMatrix;
        joint.skeletonSpaceMatrix = matrixMath::MakeIdentity4x4();
        joint.parentIndex = parent.value_or(-1);
        joint.localTranslate = node.transform.translate;
        joint.localRotate = ConvertQuaternionToEulerXYZ(node.transform.rotate);
        joint.localScale = node.transform.scale;
        joint.sourceNodeTranslation = node.transform.translate;
        joint.sourceNodeScale = node.transform.scale;
        joints.push_back(std::move(joint));

        for (const Node& child : node.children) {
            CreateJoint(child, index, joints);
        }
    }
}

Skeleton CreateSkeleton(const Node& rootNode) {
    std::vector<Joint> joints;
    CreateJoint(rootNode, std::nullopt, joints);
    return Skeleton(rootNode.name, std::move(joints));
}

Skeleton::Skeleton(std::string name, std::vector<Joint> joints)
    : skeletonName(std::move(name)), jointList(std::move(joints)) {
    for (Joint& joint : jointList) {
        joint.children.clear();
    }
    for (size_t index = 0; index < jointList.size(); ++index) {
        Joint& joint = jointList[index];
        joint.index = static_cast<int32_t>(index);
        joint.parent = joint.parentIndex >= 0 ? std::optional<int32_t>{joint.parentIndex} : std::nullopt;
        if (joint.parentIndex < 0 && rootIndex < 0) {
            rootIndex = joint.index;
        }
        if (joint.parentIndex >= 0 && static_cast<size_t>(joint.parentIndex) < jointList.size()) {
            jointList[static_cast<size_t>(joint.parentIndex)].children.push_back(joint.index);
        }
        if (!joint.name.empty()) {
            jointIndexByName[joint.name] = joint.index;
        }
    }
    if (rootIndex < 0 && !jointList.empty()) {
        rootIndex = 0;
    }
    UpdateWorldTransforms();
}

int32_t Skeleton::FindJointIndex(const std::string& name) const {
    const auto match = jointIndexByName.find(name);
    return match == jointIndexByName.end() ? -1 : match->second;
}

void Skeleton::SetJointLocalTransform(size_t index, const Transform& transform) {
    if (index >= jointList.size()) return;
    Joint& joint = jointList[index];
    joint.localScale = transform.scale;
    joint.localRotate = transform.rotate;
    joint.localTranslate = transform.translate;
}

void Skeleton::SetJointLocalRotation(size_t index, const Vector3& rotation) {
    if (index < jointList.size()) jointList[index].localRotate = rotation;
}

void Skeleton::SetJointLocalTranslation(size_t index, const Vector3& translation) {
    if (index < jointList.size()) jointList[index].localTranslate = translation;
}

void Skeleton::SetJointSkeletonSpaceMatrix(size_t index, const Matrix4x4& matrix) {
    if (index >= jointList.size()) return;
    Joint& joint = jointList[index];
    joint.skeletonSpaceMatrix = matrix;
    joint.worldMatrix = joint.skeletonSpaceMatrix;
    joint.worldTranslate = { joint.worldMatrix.m[3][0], joint.worldMatrix.m[3][1], joint.worldMatrix.m[3][2] };
}

void Skeleton::ApplyJointWorldAdjustment(size_t index, const Matrix4x4& adjustment) {
    if (index < jointList.size()) {
        SetJointSkeletonSpaceMatrix(index, matrixMath::Multipty(jointList[index].skeletonSpaceMatrix, adjustment));
    }
}

void Skeleton::UpdateWorldTransforms() {
    for (Joint& joint : jointList) {
        joint.transform.translate = joint.localTranslate;
        joint.transform.rotate = ConvertEulerXYZToQuaternion(joint.localRotate);
        joint.transform.scale = joint.localScale;
        joint.localMatrix = matrixMath::MakeAffine(
            joint.localScale,
            joint.localRotate,
            joint.localTranslate);

        if (joint.parentIndex < 0 || joint.parentIndex >= static_cast<int>(jointList.size())) {
            joint.skeletonSpaceMatrix = joint.localMatrix;
        } else {
            joint.skeletonSpaceMatrix = matrixMath::Multipty(
                joint.localMatrix,
                jointList[static_cast<size_t>(joint.parentIndex)].skeletonSpaceMatrix);
        }

        joint.worldMatrix = joint.skeletonSpaceMatrix;
        joint.worldTranslate = {
            joint.worldMatrix.m[3][0],
            joint.worldMatrix.m[3][1],
            joint.worldMatrix.m[3][2]
        };
    }
}

void ApplyAnimation(Skeleton& skeleton, const AnimationClip& animation, float animationTime) {
    ApplyAnimationClipAtTime(animation, skeleton, animationTime);
}

} // namespace ReepEngine
