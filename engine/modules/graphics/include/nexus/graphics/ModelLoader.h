//
// Created by nutta on 8/18/2025.
//

#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/resource/ResourceLoader.h"

#include "RenderingInterface.h"
#include "Material.h"
#include "Model.h"
#include "Mesh.h"

#include <filesystem>
#include <string>

#include <string>

namespace Assimp { class Importer; }
struct aiScene;

namespace nxs::detail
{
    const aiScene* ReadModelScene(Assimp::Importer& importer, const std::string& path);
}

NXS_NAMESPACE
{
    class ResourceManager;

    class ModelLoader final : public IResourceLoader
    {
    public:
        explicit ModelLoader(const Ref<ResourceManager>& resourceManager);

        /**
         * @brief Attempts to load a resource from the given path.
         * This method encapsulates the entire loading process for a specific resource type,
         * including file I/O, parsing, and initialization (e.g., GPU upload for textures).
         * @param path The path to the resource file.
         * @param id The unique resource ID.
         * @return A Ref to the loaded IResource on success, or nullptr on failure.
         */
        MAYBE_UNUSED Ref<Resource> Load(const std::string& path, uint32_t id) override;

        MAYBE_UNUSED Ref<LoadResult> LoadAsync(
            const std::string& path,
            uint32_t id,
            TaskScheduler& scheduler,
            Callback onFinishCallback) override;

    private:
        void ProcessNode(const Ref<Model>& model, const aiNode* node, const aiScene* scene, std::filesystem::path directory);
        void ProcessMesh(const Ref<Model>& model, const aiMesh* mesh, const aiScene* scene, const std::filesystem::path&) const;
        void ProcessMaterial(
            const Ref<Mesh>& newMesh,
            const aiMesh* mesh,
            const aiScene* scene,
            const std::filesystem::path&,
            const std::string& modelPath) const;
        void ProcessTextures(const Ref<Material>& newMat, const aiMaterial* material, const std::filesystem::path&) const;
        void ComputeBoundingVolume(const Ref<Model>& model);

        Ref<ResourceManager> m_resourceManager;
    };
}
