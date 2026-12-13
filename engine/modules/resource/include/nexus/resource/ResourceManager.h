//
// Created by nutta on 7/9/2025.
//
#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <typeindex>
#include <type_traits>
#include <concepts>

#include "nexus/NxsDefine.h"
#include "nexus/core/Hasher.h"
#include "nexus/container/Array.h"
#include "nexus/container/Dict.h"

#include "Resource.h"
#include "ResourceLoader.h"
#include "nexus/task/OneshotTask.h"

NXS_NAMESPACE
{
    class TaskScheduler;

    class ResourceManager
    {
    public:
        /**< A mapping of resource paths to shared pointers of a base IResource type */
        using ResourceMap = std::unordered_map<uint32_t, Ref<Resource>>;
        using ResourceMapIterator = ResourceMap::iterator;
        using ResourceMapConstIterator = ResourceMap::const_iterator;
        using ResourceMapList = Dict<std::type_index, ResourceMap>;
        using CacheResult = std::pair<ResourceMapIterator, bool>;
        /**
         * @brief A mapping of resource type to their respective loaders.
         */
        using LoaderMap = std::unordered_map<std::type_index, Ptr<IResourceLoader>>;

        virtual ~ResourceManager() = default;
        /**
         * @brief Registers a resource loader for a specific resource type.
         * 
         * Loaders are responsible for knowing how to load specific resource types.
         * Must be called for each resource type before attempting to load it.
         * 
         * @param type The std::type_index of the resource type.
         * @param loader A unique_ptr to the IResourceLoader instance.
         */
        void RegisterLoader(std::type_index type, Ptr<IResourceLoader> loader);

        /**
         * @brief Retrieves a resource from the cache, loading and caching it if necessary.
         *
         * The resource is identified by its type and the hash of its path. If it is not already
         * cached, the loader registered for @p type is used to load it.
         *
         * @param type The resource type used to select the cache and registered loader.
         * @param path The resource path used as its cache key and passed to the loader.
         * @param loaderVariant An optional loader-specific variant included in the cache identity.
         * @return A pair containing an iterator to the resource and a flag indicating success.
         * The flag is true when the resource was already cached or was loaded successfully;
         * it is false if no loader is registered or loading fails.
         */
        MAYBE_UNUSED CacheResult Cache(std::type_index type, const std::string& path, uint32_t loaderVariant = 0);

        /**
         * @brief Retrieves the loader registered for a resource type.
         *
         * @param type The resource type whose loader to retrieve.
         * @return A non-owning pointer to the registered loader, or @c nullptr if no loader
         * is registered for @p type.
         */
        IResourceLoader* GetLoader(std::type_index type);

        /**
         * @brief Create an empty resource.
         * 
         * @tparam T The type of resource to create (must derive from IResource).
         * @param name The unique name (identifier) of the resource.
         * @return A std::shared_ptr to the newly created resource, or nullptr if it already exists.
         */
        template<typename Type>
        requires std::derived_from<Type, Resource>
        NODISCARD Ref<Type> Create(const std::string& name)
        {
            if (auto cached_resource = Find(typeid(Type), name); cached_resource != ResourceMapEnd)
            {
                return PTR_CAST<Type>(cached_resource->second);
            }

            auto& mutex = m_mutexMap[typeid(Type)];
            std::lock_guard<std::mutex> lock(mutex); // For thread-safety
            const auto id = m_hasher.Hash32(name);
            auto& cacheMap = GetResourceMap(typeid(Type));
            auto new_resource = std::make_shared<Type>(name, id);
            cacheMap[id] = new_resource;
            return new_resource;
        }

        /**
         * @brief Retrieves a resource of type T from the manager.
         * If the resource is already cached, it's returned immediately.
         * Otherwise, the appropriate loader is invoked to load it.
         *
         * @tparam T The type of resource to retrieve (must derive from IResource).
         * @param path The unique path (identifier) of the resource.
         * @param loaderVariant An optional loader-specific variant included in the cache identity.
         * @return A std::shared_ptr to the loaded resource, or nullptr if loading fails or type mismatches.
         */
        template<typename Type>
        requires std::derived_from<Type, Resource>
        NODISCARD Ref<Type> Get(const std::string& path, uint32_t loaderVariant = 0)
        {
            const auto cached = Cache(typeid(Type), path, loaderVariant);
            return cached.second ? PTR_CAST<Type>(cached.first->second) : nullptr;
        }

        /**
         * @brief Retrieves a resource of the specified type from the manager.
         * If the resource is already cached, it's returned immediately.
         * Otherwise, the appropriate loader is invoked to load it.
         * 
         * @param type The type of resource to retrieve (must derive from IResource).
         * @param path The unique path (identifier) of the resource.
         * @param loaderVariant An optional loader-specific variant included in the cache identity.
         * @return A std::shared_ptr to the loaded resource, or nullptr if loading fails or type mismatches.
         */
        Ref<Resource> GetResource(std::type_index type, const std::string& path, uint32_t loaderVariant = 0);

        /**
         * @brief Find a resource of the specified type from the manager.
         * 
         * @param type The type of resource to find (must derive from IResource).
         * @param path The unique path (identifier) of the resource.
         * @return A resource iterator pointing to the found resource, or @c ResourceMapEnd if not found. 
         */
        ResourceMapConstIterator Find(std::type_index type, const std::string& path, uint32_t loaderVariant = 0) const;

        /**
         * @brief Check whether a resource of the specified type exists in the manager.
         * 
         * @param type The type of resource to check (must derive from IResource).
         * @param path The unique path (identifier) of the resource.
         * @return True if the resource exists in the cache, false otherwise.
         */
        NODISCARD bool IsExist(std::type_index type, const std::string& path, uint32_t loaderVariant = 0) const
        {
            if (auto itr = m_cacheMaps.find(type); itr != m_cacheMaps.end())
            {
                return itr->second.contains(GetResourceId(path, loaderVariant));
            }
            return false;
        }

        /**
         * @brief Requests a resource to be loaded asynchronously.
         *
         * This function initiates an asynchronous loading process for a resource from the specified path.
         * It first checks for a cached version of the resource. If it's already in the cache, it
         * returns a ready-to-use resource immediately. If not, it checks if the resource is
         * currently loading. If so, it returns the existing loading task's @c LoadResult.
         * Otherwise, it starts a new asynchronous loading operation via a registered resource loader
         * and schedules a periodic task to monitor its status.
         *
         * @tparam Type The type of the resource to be loaded.
         * @param path The file path to the resource.
         * @param scheduler A reference to the TaskScheduler to manage the asynchronous task.
         * @param loaderVariant An optional loader-specific variant included in the cache identity.
         * @return A Ref to an @c IResourceLoader::LoadResult object that can be used to monitor the
         * loading status of the requested resource. Returns @c nullptr if no loader is
         * registered for the specified resource type.
         * @note This function is thread-safe as it uses a mutex to protect access to the list of
         * currently loading resources.
         */
        MAYBE_UNUSED Ref<IResourceLoader::LoadResult> GetResourceAsync(
            std::type_index type,
            const std::string& path,
            TaskScheduler& scheduler,
            uint32_t loaderVariant = 0);

        /**
         * @brief Unloads a specific resource from the cache.
         * The resource's destructor will be called when its shared_ptr reference count drops to zero.
         * @param path The path of the resource to unload.
         * @return True if the resource was found and removed from cache, false otherwise.
         */
        bool Unload(std::type_index type, const std::string& path, uint32_t loaderVariant = 0);

        //! Release all the resources that no one else but the manager is holding (ref count = 1).
        void PurgeUnused(std::type_index type);

        /**
         * @brief Clears all resources from the cache.
         * All resources will be destroyed when their shared_ptr ref counts drop to zero.
         */
        void EmptyCache()
        {
            for (auto& [type, cacheMap] : m_cacheMaps)
            {
                std::lock_guard<std::mutex> lock(m_mutexMap[type]); // For thread-safety
                cacheMap.clear();
            }
            m_cacheMaps.clear();
        }

        /**
         * @brief Sentinel iterator used to indicate that a resource was not found.
         *
         * Resource lookup functions return this value when the requested resource is absent.
         */
        static const ResourceMapIterator ResourceMapEnd;

    protected:
        ResourceMap& GetResourceMap(std::type_index type);

        uint32_t GetResourceId(const std::string& path, uint32_t loaderVariant) const;

        Hasher m_hasher;
        ResourceMapList m_cacheMaps;
        LoaderMap m_loaders;
        //! A list of resources that are currently loading.
        Array<Ref<IResourceLoader::LoadResult>> m_loadingResources;
        //! Mutex for thread-safe access to the resource mapes
        mutable Dict<std::type_index, std::mutex> m_mutexMap;
    };
}