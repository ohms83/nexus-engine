#pragma once

#include "nexus/resource/ResourceLoader.h"
#include "Texture.h"

NXS_NAMESPACE
{
    /**
     * @brief Implements IResourceLoader to load Texture resources.
     * Encapsulates file reading and GPU texture creation.
     * Radiance HDR images are loaded as linear RGB16F and flipped vertically for
     * equirectangular environment maps. An sRGB request for HDR is ignored with
     * a warning. Other image formats retain their row order.
     */
    class TextureLoader final : public IResourceLoader
    {
    public:
        MAYBE_UNUSED Ref<Resource> Load(const std::string& path, uint32_t id) override;
        MAYBE_UNUSED Ref<Resource> Load(const std::string& path, uint32_t id, uint32_t variant) override;
        MAYBE_UNUSED Ref<LoadResult> LoadAsync(const std::string& path, uint32_t id, TaskScheduler& scheduler, Callback onFinishCallback) override;
        MAYBE_UNUSED Ref<LoadResult> LoadAsync(
            const std::string& path,
            uint32_t id,
            TaskScheduler& scheduler,
            uint32_t variant,
            Callback onFinishCallback) override;
    };
}