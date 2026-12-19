//
// Created by nutta on 7/26/2025.
//

#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/container/Array.h"
#include "nexus/core/Color.h"
#include "nexus/graphics/RenderCommand.h"

NXS_NAMESPACE
{
    class RenderSystem;

    //! Gizmo operations are serialized; drawing may be called from worker threads.
    //! Init, Destroy and CreateRenderCommands require the graphics-context thread.
    //! Init must precede drawing, and all drawing must finish before Destroy.
    //! Console registry access and Gizmos initialization/teardown must not overlap.
    //! Line-size writes are synchronized with drawing; callers must synchronize
    //! other console reads and writes themselves.
    //! Callers must keep the RenderSystem alive and synchronize access to outCommands.
    class Gizmos
    {
    public:
        static void Init(const  RenderSystem& renderSystem, float lineSize = 4);
        static void Destroy();
        //! Clear gizmos data from the last frame.
        static void Clear();
        //! Upload this frame's gizmos to the GPU and append one draw command per primitive type.
        //! Called by the overlay render pass.
        static void CreateRenderCommands(Array<RenderCommand>& outCommands, RenderSystem& renderSystem);
        static void DrawPoint(
            const glm::vec3& position,
            const Color3F& color,
            float size = 10);
        static void DrawLine(
            const glm::vec3& start,
            const glm::vec3& end,
            const Color3F& color);
        static void DrawLocalAxes(
            const glm::vec3& position,
            const glm::quat& rotation = glm::quat(1, 0, 0, 0),
            float axisLength = 1,
            const std::array<Color3F, 3>& axisColors = {Color3F::Red, Color3F::Green, Color3F::Blue});
        static void DrawOutlineBox(
            const glm::vec3& center,
            const glm::vec3& extent,
            const glm::mat4& transform = glm::mat4(1),
            const Color3F& color = Color3F::Red);
        static void DrawOutlineSphere(
            const glm::vec3& position,
            float radius,
            const glm::mat4& transform = glm::mat4(1),
            uint32_t numSegments = 36,
            //! Thye color of Latitude-line along x-y plane
            const Color3F& xyLatColor = Color3F::Red,
            //! Thye color of Latitude-line along y-z plane
            const Color3F& yzLatColor = Color3F::Green,
            //! Longtitude-line's color
            const Color3F& longColor = Color3F::Yellow);
        //! Draw the transformed X, Y, and Z basis vectors in red, green, and blue.
        //! Their lengths and directions include the transform's scale and shear.
        static void DrawTransformGizmo(const glm::mat4x3& globalTransform);
    };
}
