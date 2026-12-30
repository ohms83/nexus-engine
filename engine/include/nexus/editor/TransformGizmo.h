#pragma once

#include "nexus/NxsDefine.h"
#include <glm/glm.hpp>

NXS_NAMESPACE
{
    class SceneNode;

    namespace editor
    {
        //! World-space edits require a transform component and an invertible parent.
        bool CanApplyGizmoTransform(const SceneNode& node);
        //! Applies a world-space gizmo transform without losing parent-relative shear.
        bool ApplyGizmoTransform(SceneNode& node, const glm::mat4& worldTransform);
    }
}
