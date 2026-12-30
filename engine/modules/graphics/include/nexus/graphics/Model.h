#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/resource/Resource.h"
#include "nexus/geom/Box.h"
#include "nexus/geom/Sphere.h"
#include "Mesh.h"
#include "RenderSystem.h"

#include "nexus/container/Array.h"

struct aiMaterial;
struct aiMesh;
struct aiScene;
struct aiNode;

NXS_NAMESPACE
{
    class Model final : public Resource
    {
    public:
        explicit Model(std::string path, const uint32_t resourceId)
            : Resource(std::move(path), resourceId)
        {
        }

        static Ref<Model> CreateFromMesh(std::string name, Ref<Mesh> mesh)
        {
            auto model = NewRef<Model>(std::move(name), 0);
            model->AddMesh(mesh);
            model->ComputeBounds();
            return model;
        }

        ~Model() override = default;

        //! The offset places the mesh's local origin in model space; it defaults to zero.
        void AddMesh(const Ref<Mesh>& mesh, const glm::vec3& offset = glm::vec3(0.0f));

        const Array<Ref<Mesh>>& GetMeshes() const
        {
            return m_meshes;
        }

        //! Returns the model-space origin of the mesh at the same index in GetMeshes().
        NODISCARD const glm::vec3& GetMeshOffset(size_t index) const
        {
            return m_meshOffsets.at(index);
        }

        void SetBoundingBox(const glm::vec3& position, const glm::vec3& boxExt);

        const Box& GetBoundingBox() const
        {
            return m_box;
        }

        void SetBoundingSphere(const glm::vec3& center, float radius);

        const Sphere& GetBoundingSphere() const
        {
            return m_sphere;
        }

        void ComputeBounds();

        std::string DumpStats() const;

    private:
        Array<Ref<Mesh>> m_meshes;
        Array<glm::vec3> m_meshOffsets;
        //! The smallest bounding sphere that can cover the entire model.
        Sphere m_sphere {};
        //! The smallest bounding-box's that can cover the entire model.
        Box m_box;
    };
}