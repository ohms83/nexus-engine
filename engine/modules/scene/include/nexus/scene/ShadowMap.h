#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/core/Identifier.h"
#include "nexus/graphics/RenderTarget.h"
#include "nexus/graphics/Mesh.h"
#include "nexus/container/Array.h"

NXS_NAMESPACE
{
    struct ShadowMesh
    {
        Ref<Mesh> mesh;
        glm::mat4 modelMatrix;
    };

    struct ShadowMap
    {
        //! Type of shadow map
        TextureKind mapType;
        //! Light space matrices. For the cube texture there are 6 matrices.
        Array<glm::mat4> lightSpaceMatrices;
        //! Offscreen shadow buffer for this map.
        Ref<RenderTarget> shadowBuffer;
        //! Light that casts this shadow.
        Identifier lightId;
    };
}