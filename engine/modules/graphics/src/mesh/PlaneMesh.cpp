//
// Created by nutta on 7/22/2025.
//

#include "nexus/graphics/Mesh.h"
#include "nexus/graphics/GpuResourceFactory.h"
#include "nexus/container/Array.h"
#include "nexus/graphics/RenderingInterface.h"
#include "nexus/memory/CopyBuffer.h"

USING_NAMESPACE_NXS;

namespace
{
    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec4 tangent;
        glm::vec2 texCoord;
    };
}

Ref<Mesh> PrimitiveMesh::CreatePlane(
    std::string name,
    float width, float height,
    const IGpuResourceFactory& gpuResourceFactory,
    float uvScale,
    Ref<Material> material)
{
    Array<Vertex> vertices = {
        // Position                             Normal                Tangent                  Texcoord0
        {{-0.5f * width, 0.0f, -0.5f * height}, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, -1.0f }, uvScale * glm::vec2(0.0f, 0.0f)},
        {{-0.5f * width, 0.0f,  0.5f * height}, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, -1.0f }, uvScale * glm::vec2(0.0f, 1.0f)},
        {{ 0.5f * width, 0.0f,  0.5f * height}, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, -1.0f }, uvScale * glm::vec2(1.0f, 1.0f)},
        {{ 0.5f * width, 0.0f, -0.5f * height}, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, -1.0f }, uvScale * glm::vec2(1.0f, 0.0f)},
    };
    auto vertexData = std::make_shared<CopyBuffer>();
    vertexData->CopyData(
        R_CAST<uint8_t*>(vertices.data()),
        sizeof(Vertex) * vertices.size());

    Ref<VertexBuffer> vertexBuffer;
    vertexBuffer = gpuResourceFactory.CreateVertexBuffer();
    vertexBuffer->Begin()
        .SetVertices(vertexData)
        .SetUsage(BufferUsage::StaticDraw)
        .AddAttribute(VertexAttribute {VertexAttribute::Type::Position, DataType::Float, 3})
        .AddAttribute(VertexAttribute {VertexAttribute::Type::Normal, DataType::Float, 3})
        .AddAttribute(VertexAttribute {VertexAttribute::Type::Tangent, DataType::Float, 4})
        .AddAttribute(VertexAttribute {VertexAttribute::Type::TexCoord0, DataType::Float, 2})
    .Build();

    Array<uint32_t> indices = {
        0, 1, 2,
        0, 2, 3,
    };

    auto indexData = std::make_shared<CopyBuffer>();
    indexData->CopyData(
        R_CAST<uint8_t*>(indices.data()),
        sizeof(uint32_t) * indices.size());
    Ref<IndexBuffer> indexBuffer;
    indexBuffer = gpuResourceFactory.CreateIndexBuffer();
    indexBuffer->Begin()
        .SetIndices(indexData, FrontFace::CounterClockWise)
        .SetUsage(BufferUsage::StaticDraw)
        .SetDrawMode(DrawMode::Triangle)
    .Build();

    auto mesh = std::make_shared<Mesh>(std::move(name));
    mesh->SetVertexBuffer(vertexBuffer);
    mesh->SetIndexBuffer(indexBuffer);
    mesh->SetMaterial(material);
    mesh->ComputeBounds();
    return mesh;
}