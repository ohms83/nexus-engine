#include "nexus/graphics/TextureLoader.h"
#include "nexus/memory/CopyBuffer.h"
#include "nexus/task/FutureWaitingTask.h"
#include "nexus/task/TaskScheduler.h"

#include <future>
#include <ostream>

#include <stb_image.h>

USING_NAMESPACE_NXS;

namespace
{
    struct TextureLoadedData
    {
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{nullptr, &stbi_image_free};
        TextureDescription desc;
    };

    TextureLoadedData ProcessLoadFile(const std::string& path, const TextureColorSpace colorSpace)
    {
        TextureLoadedData result {};
        TextureDescription& desc = result.desc;

        const bool hdr = stbi_is_hdr(path.c_str()) != 0;
        stbi_set_flip_vertically_on_load_thread(hdr ? 1 : 0);
        if (hdr)
        {
            int fileChannels = 0;
            result.pixels.reset(reinterpret_cast<stbi_uc*>(
                stbi_loadf(path.c_str(), &desc.width, &desc.height, &fileChannels, 3)));
            desc.channels = 3;
            desc.format = PixelFormat::RGB_16F;
            desc.componentType = DataType::Float;
            desc.colorSpace = TextureColorSpace::Linear;
            stbi_set_flip_vertically_on_load_thread(0);
            if (result.pixels && colorSpace == TextureColorSpace::SRgb)
            {
                LOG_WARNING(LogResource, std::format("HDR texture '{}' is loaded as linear, not sRGB.", path));
            }
            return result;
        }

        result.pixels.reset(stbi_load(path.c_str(), &desc.width, &desc.height, &desc.channels, 0));
        if (!result.pixels) return result;

        switch (desc.channels)
        {
        case 1:
            desc.format = PixelFormat::Grey;
            break;
        case 2:
            desc.format = PixelFormat::RedGreen;
            break;
        case 3:
            desc.format = PixelFormat::RGB;
            break;
        case 4:
            desc.format = PixelFormat::RGBA;
            break;
        default:
            NXS_ASSERT_MSG(false, std::format("Texture loading failed! Unsupported pixel format. Texture={} NumChannel={}", path, desc.channels));
            break;
        }
        desc.componentType = DataType::UByte;
        desc.colorSpace = colorSpace;
        return result;
    }
}

Ref<Resource> TextureLoader::Load(const std::string& path, uint32_t id)
{
    return Load(path, id, UINT_CAST(TextureColorSpace::Linear));
}

Ref<Resource> TextureLoader::Load(const std::string& path, uint32_t id, const uint32_t variant)
{
    if (variant > UINT_CAST(TextureColorSpace::SRgb))
    {
        LOG_ERROR(LogResource, std::format("Invalid texture color-space variant {} for '{}'.", variant, path));
        return nullptr;
    }

    const auto colorSpace = CAST<TextureColorSpace>(variant);
    auto [pixels, desc] = ProcessLoadFile(path, colorSpace);
    if (!pixels)
    {
        LOG_ERROR(LogResource, std::format("Failed to load texture '{}'.", path));
        return nullptr;
    }

    const auto texture = NewRef<Texture>(path, id);
    texture->DescribeTexture(desc);
    if (!texture->AllocateGpuResource(pixels.get()))
    {
        LOG_ERROR(LogResource, std::format("Failed to upload texture '{}'.", path));
        return nullptr;
    }
    return PTR_CAST<Resource>(texture);
}

Ref<IResourceLoader::LoadResult> TextureLoader::LoadAsync(const std::string& path, uint32_t id, TaskScheduler& scheduler, Callback onFinishCallback)
{
    return LoadAsync(path, id, scheduler, UINT_CAST(TextureColorSpace::Linear), std::move(onFinishCallback));
}

Ref<IResourceLoader::LoadResult> TextureLoader::LoadAsync(
    const std::string& path,
    uint32_t id,
    TaskScheduler& scheduler,
    const uint32_t variant,
    Callback onFinishCallback)
{
    const auto result = NewRef<LoadResult>();
    result->path = path;
    if (variant > UINT_CAST(TextureColorSpace::SRgb))
    {
        result->error = std::format("Invalid texture color-space variant {}.", variant);
        result->status.store(LoadResult::Status::Failed);
        LOG_ERROR(LogResource, std::format("{} Texture='{}'.", result->error, path));
        onFinishCallback(nullptr);
        return result;
    }
    result->status.store(LoadResult::Status::Loading);

    const auto colorSpace = CAST<TextureColorSpace>(variant);
    std::future<TextureLoadedData> future = std::async(std::launch::async, [path, colorSpace]
    {
        return ProcessLoadFile(path, colorSpace);
    });

    const auto waitingTask = NewRef<FutureWaitingTask<TextureLoadedData>>(std::move(future), [onFinishCallback, path, id, result](const TextureLoadedData& loadedData)
    {
        if (!loadedData.pixels)
        {
            result->error = std::format("Failed to load texture '{}'.", path);
            LOG_ERROR(LogResource, result->error);
            result->status.store(LoadResult::Status::Failed);
            onFinishCallback(nullptr);
            return;
        }

        const auto texture = NewRef<Texture>(path, id);
        texture->DescribeTexture(loadedData.desc);
        if (!texture->AllocateGpuResource(loadedData.pixels.get()))
        {
            result->error = std::format("Failed to upload texture '{}'.", path);
            LOG_ERROR(LogResource, result->error);
            result->status.store(LoadResult::Status::Failed);
            onFinishCallback(nullptr);
            return;
        }

        result->resource = texture;
        result->status.store(LoadResult::Status::Ready);
        onFinishCallback(texture);
    }, [onFinishCallback, path, result](const std::string& error)
    {
        // A completion callback that throws must not be invoked a second time.
        if (result->status.load() != LoadResult::Status::Loading) throw;
        result->error = std::format("Failed to load texture '{}': {}", path, error);
        LOG_ERROR(LogResource, result->error);
        result->status.store(LoadResult::Status::Failed);
        onFinishCallback(nullptr);
    });

    scheduler.ScheduleTask(waitingTask);
    return result;
}
