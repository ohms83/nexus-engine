#pragma once

#include "nexus/graphics/TextureProxy.h"

NXS_NAMESPACE
{
    namespace GL
    {
        Ref<TextureProxy> ConvertEquirectangularToCube(Ref<const TextureProxy> panorama, int32_t faceSize);
    }
}
