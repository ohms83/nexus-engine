#include "nexus/graphics/Model.h"
#include "nexus/debug/LogDispatcher.h"

#include "tracy/Tracy.hpp"

#include <sstream>

USING_NAMESPACE_NXS;

DEFINE_LOG(Model);

void Model::AddMesh(const Ref<Mesh>& mesh, const glm::vec3& offset)
{
    m_meshes.push_back(mesh);
    m_meshOffsets.push_back(offset);
}

void Model::SetBoundingBox(const glm::vec3& position, const glm::vec3& boxExt)
{
    m_box.center = position;
    m_box.extent = boxExt;
}

void Model::SetBoundingSphere(const glm::vec3& center, float radius)
{
    m_sphere.center = center;
    m_sphere.radius = radius;
}

std::string Model::DumpStats() const
{
    std::stringstream output;
    output << std::format("Model: Path={} Num Mesh={}\n", GetPath(), m_meshes.size());

    for (const auto mesh : m_meshes)
    {
        output << std::format("  Mesh: Name={} Vertex={} Polygons={} Texture Count={}\n",
            mesh->GetName(),
            mesh->GetVertexBuffer()->VertexCount(),
            mesh->GetIndexBuffer()->NumPolygons(),
            mesh->GetMaterial()->TextureCount());
    }

    return output.str();
}
void Model::ComputeBounds()
{
    m_box.extent = m_box.center = glm::vec3(0.0f);
    for (size_t i = 0; i < m_meshes.size(); ++i)
    {
        const auto& mesh = m_meshes[i];
        mesh->ComputeBounds();
        auto box = mesh->GetBox();
        box.center += m_meshOffsets[i];
        m_box.Union(box);
    }

    SetBoundingSphere(m_box.center, glm::length(m_box.extent));
}