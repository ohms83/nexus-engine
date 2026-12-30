#include "nexus/editor/TransformGizmo.h"
#include "nexus/scene/SceneNode.h"
#include "nexus/scene/component/TransformComponent.h"

#include <cmath>

USING_NAMESPACE_NXS;

namespace
{
    bool IsFinite(const glm::mat4& transform)
    {
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                if (!std::isfinite(transform[column][row])) return false;
            }
        }
        return true;
    }
}

bool editor::CanApplyGizmoTransform(const SceneNode& node)
{
    if (!node.GetComponent<TransformComponent>()) return false;
    const auto parent = node.GetParent();
    if (!parent) return true;

    const auto parentTransform = parent->GetGlobalTransform();
    if (!IsFinite(parentTransform)) return false;
    const glm::mat3 basis(parentTransform);
    const float volume = glm::length(basis[0]) * glm::length(basis[1]) * glm::length(basis[2]);
    const float determinant = glm::determinant(basis);
    return std::isfinite(volume) && std::isfinite(determinant) &&
        volume > 0.0f && std::abs(determinant) > volume * 0.000001f;
}

bool editor::ApplyGizmoTransform(SceneNode& node, const glm::mat4& worldTransform)
{
    if (!CanApplyGizmoTransform(node) || !IsFinite(worldTransform)) return false;
    const auto parent = node.GetParent();
    const auto localTransform = parent ? glm::inverse(parent->GetGlobalTransform()) * worldTransform : worldTransform;
    if (!IsFinite(localTransform)) return false;
    node.SetLocalTransform(localTransform);
    return true;
}
