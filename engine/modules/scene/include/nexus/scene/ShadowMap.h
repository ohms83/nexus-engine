#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/graphics/RenderTarget.h"
#include "nexus/container/Array.h"

NXS_NAMESPACE
{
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