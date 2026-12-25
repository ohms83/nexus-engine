//
// Created by nutta on 7/26/2025.
//

#include "nexus/graphics/debug/Gizmos.h"
#include "nexus/container/Array.h"
#include "nexus/graphics/RenderSystem.h"
#include "nexus/graphics/GpuResourceFactory.h"
#include "nexus/math/Math.h"
#include "nexus/memory/BorrowBuffer.h"
#include "nexus/console/ConsoleCommand.h"

#include "tracy/Tracy.hpp"

#include <mutex>

USING_NAMESPACE_NXS;

DEFINE_LOG(Gizmos);

namespace 
{
    struct Vertex
    {
        glm::vec3 pos;
        glm::vec3 color;
        float size = 1;
        glm::vec3 otherPos;
        float side = 0;
        float endpoint = 0;
    };

    class VertexData
    {
    public:
        VertexData(size_t maxSize, const IGpuResourceFactory& gpuResourceFactory, const DrawMode drawMode)
            : m_drawMode(drawMode)
            , m_gpuResourceFactory(gpuResourceFactory)
            , m_newMaxVertex(maxSize)
            , m_newMaxIndex(maxSize)
        {
            GenerateBuffers();
        }

        void GenerateBuffers()
        {
            if (m_newMaxVertex > 0)
            {
                LOG_DEBUG(LogGizmos, std::format("Resizing vertex buffer from {} to {}", m_maxVertex, m_newMaxVertex));
                m_vertices.reserve(m_newMaxVertex);
                m_maxVertex = m_newMaxVertex;
                m_newMaxVertex = 0;

                auto* data = R_CAST<uint8_t*>(m_vertices.data());
                uint64_t bufferSize = sizeof(Vertex) * m_vertices.capacity();
                const auto buffer = NewRef<BorrowBuffer>(data, bufferSize);
                m_vertexBuffer = m_gpuResourceFactory.CreateVertexBuffer();
                m_vertexBuffer->Begin()
                    .SetVertices(buffer)
                    .SetUsage(BufferUsage::DynamicDraw)
                    .AddAttribute(VertexAttribute::VertexPosition3D)
                    .AddAttribute(VertexAttribute::VertexColor0)
                    .AddAttribute({VertexAttribute::Type::Color1, DataType::Float, 1})
                    .AddAttribute({VertexAttribute::Type::TexCoord0, DataType::Float, 3, 4})
                    .AddAttribute({VertexAttribute::Type::TexCoord1, DataType::Float, 1, 5})
                    .AddAttribute({VertexAttribute::Type::TexCoord2, DataType::Float, 1, 6})
                .Build();
            }

            if (m_newMaxIndex > 0)
            {
                LOG_DEBUG(LogGizmos, std::format("Resizing index buffer from {} to {}", m_maxIndex, m_newMaxIndex));
                m_indices.reserve(m_newMaxIndex);
                m_maxIndex = m_newMaxIndex;
                m_newMaxIndex = 0;

                auto* data = R_CAST<uint8_t*>(m_indices.data());
                const uint64_t bufferSize = sizeof(uint32_t) * m_indices.capacity();
                const auto buffer = NewRef<BorrowBuffer>(data, bufferSize);
                m_indexBuffer = m_gpuResourceFactory.CreateIndexBuffer();
                m_indexBuffer->Begin()
                    .SetIndices(buffer, FrontFace::CounterClockWise)
                    .SetUsage(BufferUsage::DynamicDraw)
                    .SetDrawMode(m_drawMode)
                .Build();
            }
        }

        void AddLine(
            const glm::vec3& start,
            const glm::vec3& end,
            const glm::vec3& color,
            float width)
        {
            const auto startIndex = NumVertex();
            AddVertex(start, color, width, end, 1, 0);
            AddVertex(start, color, width, end, -1, 0);
            AddVertex(start, color, width, end, 1, 1);
            AddVertex(start, color, width, end, -1, 1);

            if (startIndex == 0)
            {
                for (uint32_t index = 0; index < 4; ++index)
                {
                    AddIndex(CAST<uint32_t>(startIndex) + index);
                }
            }
            else
            {
                // Degenerate triangles join each quad into the existing triangle strip.
                AddIndex(CAST<uint32_t>(startIndex - 1));
                AddIndex(CAST<uint32_t>(startIndex));
                AddIndex(CAST<uint32_t>(startIndex));
                for (uint32_t index = 1; index < 4; ++index)
                {
                    AddIndex(CAST<uint32_t>(startIndex) + index);
                }
            }
        }

        void AddVertex(
            const glm::vec3& pos,
            const glm::vec3& color,
            float size,
            const glm::vec3& otherPos = glm::vec3(0),
            float side = 0,
            float endpoint = 0)
        {
            m_vertices.push_back(Vertex{pos, color, size, otherPos, side, endpoint});

            if (m_vertices.capacity() > m_maxVertex)
            {
                // The vertex buffer will be resized just before it's being used since recreating
                // GPU buffers is expensive and shouldn't be done too frequently
                m_newMaxVertex = m_vertices.capacity();
            }
        }

        void AddIndex(uint32_t index)
        {
            m_indices.push_back(index);

            if (m_indices.capacity() > m_maxIndex)
            {
                // The index buffer will be resized just before it's being used since recreating
                // GPU buffers is expensive and shouldn't be done too frequently
                m_newMaxIndex = m_indices.capacity();
            }
        }

        size_t NumVertex() const
        {
            return m_vertices.size();
        }

        size_t NumIndex() const
        {
            return m_indices.size();
        }

        Ref<VertexBuffer> GetVertexBuffer() const
        {
            return m_vertexBuffer;
        }

        Ref<IndexBuffer> GetIndexBuffer() const
        {
            return m_indexBuffer;
        }
        
        void DrawIndexed(RenderingInterface& renderInterface)
        {
            if (!m_indices.empty())
            {
                if (m_newMaxVertex > 0 || m_newMaxIndex > 0) {
                    GenerateBuffers();
                }

                m_vertexBuffer->Bind();
                m_vertexBuffer->CopyData(m_vertices.data(), sizeof(Vertex) * m_vertices.size(), 0);

                m_indexBuffer->Bind();
                m_indexBuffer->CopyData(m_indices.data(), sizeof(uint32_t) * m_indices.size(), 0);
                m_indexBuffer->SetNumIndexDraw(m_indices.size());

                renderInterface.DrawIndexed(m_indexBuffer);
            }
        }

        //! @brief Copy the data to GPU buffers.
        void CopyToGpu(RenderingInterface& renderInterface)
        {
            if (m_indices.empty()) return;

            if (m_newMaxVertex > 0 || m_newMaxIndex > 0) {
                GenerateBuffers();
            }

            m_vertexBuffer->Bind();
            m_vertexBuffer->CopyData(m_vertices.data(), sizeof(Vertex) * m_vertices.size(), 0);

            m_indexBuffer->Bind();
            m_indexBuffer->CopyData(m_indices.data(), sizeof(uint32_t) * m_indices.size(), 0);
            m_indexBuffer->SetNumIndexDraw(m_indices.size());
        }

        void Clear()
        {
            m_vertices.clear();
            m_indices.clear();
        }

    private:
        DrawMode m_drawMode;
        const IGpuResourceFactory& m_gpuResourceFactory;
        Array<Vertex> m_vertices;
        Array<uint32_t> m_indices;
        Ref<VertexBuffer>   m_vertexBuffer;
        Ref<IndexBuffer>    m_indexBuffer;
        size_t m_maxVertex = 0;
        size_t m_maxIndex = 0;
        size_t m_newMaxVertex = 0;
        size_t m_newMaxIndex = 0;
    };

    enum class ShapeType : int8_t
    {
        Point,
        Line,
        Box,
        Sphere
    };

    std::mutex s_mutex;
    std::map<ShapeType, Ref<VertexData>> s_vertexDataList;
    Ref<Shader> s_overlayShader;
    Ref<Material> s_overlayMaterial;

    class LineSizeVariable final : public ConsoleVariable
    {
    public:
        explicit LineSizeVariable(float lineSize)
            : ConsoleVariable(
                "gizmo.linesize",
                std::format("{}", lineSize),
                "Configure how thick the gizmos line should be in pixel")
        {
        }

        void SetArgs(const Array<std::string>& args) override
        {
            std::lock_guard lock(s_mutex);
            ConsoleVariable::SetArgs(args);
        }

        void SetArgs(const std::string& args) override
        {
            std::lock_guard lock(s_mutex);
            ConsoleVariable::SetArgs(args);
        }
    };

    Ptr<LineSizeVariable> s_lineSize;

    VertexData& GetShapeVertex(ShapeType type)
    {
        NXS_ASSERT(s_vertexDataList.contains(type));
        return *s_vertexDataList.at(type);
    }

    void AddLineVertex(ShapeType type, const glm::vec3& start, const glm::vec3& end, const Color3F& color)
    {
        NXS_ASSERT(s_lineSize);
        GetShapeVertex(type).AddLine(start, end, color, s_lineSize->GetFloat());
    }
}

// Shader sources
static constexpr auto s_vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 2) in vec3 aColor;
layout (location = 3) in float aSize;
layout (location = 4) in vec3 aOtherPos;
layout (location = 5) in float aSide;
layout (location = 6) in float aEndpoint;

uniform mat4 _Model;
uniform mat4 _View;
uniform mat4 _Projection;
uniform vec2 _ViewportSize;

out vec3 Color;

void main()
{
    vec4 startClip = _Projection * _View * vec4(aPos, 1.0);
    if (aSide == 0.0)
    {
        gl_Position = startClip;
    }
    else
    {
        vec4 endClip = _Projection * _View * vec4(aOtherPos, 1.0);
        vec2 viewportSize = max(_ViewportSize, vec2(1.0));
        vec2 startNdc = startClip.xy / max(abs(startClip.w), 0.000001) * sign(startClip.w);
        vec2 endNdc = endClip.xy / max(abs(endClip.w), 0.000001) * sign(endClip.w);
        vec2 lineDirection = (endNdc - startNdc) * viewportSize;
        float lineLength = length(lineDirection);
        vec2 normal = lineLength > 0.000001
            ? vec2(-lineDirection.y, lineDirection.x) / lineLength
            : vec2(0.0, 1.0);

        gl_Position = aEndpoint < 0.5 ? startClip : endClip;
        gl_Position.xy += normal * aSide * aSize / viewportSize * gl_Position.w;
    }
    gl_PointSize = aSize;
    Color = aColor;
}
)";

static constexpr auto s_fragmentShaderSource = R"(
#version 330 core
out vec4 FragColor;
in vec3 Color;

uniform int _OutputLinearColor;

vec3 LinearToSRGB(vec3 linearColor)
{
    vec3 nonNegativeColor = max(linearColor, vec3(0.0));
    vec3 linearSegment = 12.92 * nonNegativeColor;
    vec3 srgbSegment = 1.055 * pow(nonNegativeColor, vec3(1.0 / 2.4)) - 0.055;
    return mix(srgbSegment, linearSegment, lessThanEqual(nonNegativeColor, vec3(0.0031308)));
}

vec3 OutputColor(vec3 linearColor)
{
    return _OutputLinearColor != 0 ? linearColor : LinearToSRGB(linearColor);
}

void main()
{
    FragColor = vec4(OutputColor(Color), 1.0);
}
)";

void Gizmos::Init(const RenderSystem& renderSystem, float lineSize)
{
    std::lock_guard lock(s_mutex);
    NXS_ASSERT(s_vertexDataList.empty() && !s_lineSize);
    const auto& gpuResourceFactory = renderSystem.GetGpuResourceFactory();

    s_overlayShader = NewRef<Shader>("_OverlayShader", 0);
    const auto succeed = s_overlayShader->CompileFromSource(
        gpuResourceFactory,
        s_vertexShaderSource,
        s_fragmentShaderSource,
        "");
    NXS_ASSERT(succeed);

    s_overlayMaterial = NewRef<Material>("_OverlayMaterial", 0);
    s_overlayMaterial->SetShader(s_overlayShader);
    s_overlayMaterial->blendMode = BlendMode::None;
    s_overlayMaterial->depthFunction = DepthFunction::Always;
    s_overlayMaterial->depthTest = false;
    s_overlayMaterial->depthWrite = false;

    s_vertexDataList.emplace(ShapeType::Point, NewRef<VertexData>(100, gpuResourceFactory, DrawMode::Point));
    s_vertexDataList.emplace(ShapeType::Line, NewRef<VertexData>(100, gpuResourceFactory, DrawMode::TriangleStrip));
    s_vertexDataList.emplace(ShapeType::Box, NewRef<VertexData>(200, gpuResourceFactory, DrawMode::TriangleStrip));
    s_vertexDataList.emplace(ShapeType::Sphere, NewRef<VertexData>(200, gpuResourceFactory, DrawMode::TriangleStrip));

    s_lineSize = NewPtr<LineSizeVariable>(lineSize);
}

void Gizmos::Destroy()
{
    std::lock_guard lock(s_mutex);
    s_lineSize.reset();
    s_overlayShader.reset();
    s_overlayMaterial.reset();
    s_vertexDataList.clear();
}

void Gizmos::Clear()
{
    std::lock_guard lock(s_mutex);
    for (auto [index, vertexData] : s_vertexDataList)
    {
        vertexData->Clear();
    }
}

void Gizmos::CreateRenderCommands(Array<RenderCommand>& outCommands, RenderSystem& renderSystem)
{
    std::lock_guard lock(s_mutex);
    static const Sphere boundingSphere { glm::vec3(0), FLT_MAX };

    auto renderInterface = renderSystem.GetRenderInterface();
    for (auto [index, vertexData] : s_vertexDataList)
    {
        if (vertexData->NumVertex() == 0 || vertexData->NumIndex() == 0) continue;

        vertexData->CopyToGpu(*renderInterface);

        auto vertexBuffer = vertexData->GetVertexBuffer();
        auto indexBuffer = vertexData->GetIndexBuffer();
        NXS_ASSERT(vertexBuffer && indexBuffer);

        RenderCommand command {};
        command.vertexBuffer = vertexBuffer;
        command.indexBuffer = indexBuffer;
        command.indexCount = indexBuffer->GetNumIndexDraw();
        command.material = s_overlayMaterial;
        command.modelMatrix = glm::mat4x3(1.0f);
        // Gizmos always draw last, on top of everything else in the pass.
        command.sortKey.key = UINT64_MAX;

        // Override pipeline states
        command.pipelineOverrides.depthFunction = DepthFunction::Always;
        command.pipelineOverrides.depthWrite = false;
        command.pipelineOverrides.depthTest = false;

        outCommands.push_back(command);
    }
}

void Gizmos::DrawPoint(
    const glm::vec3& position,
    const Color3F& color,
    float size)
{
    std::lock_guard lock(s_mutex);
    auto& pointVertex = GetShapeVertex(ShapeType::Point);
    pointVertex.AddVertex(position, color, size);
    pointVertex.AddIndex(pointVertex.NumIndex());
}

void Gizmos::DrawLine(
    const glm::vec3& start,
    const glm::vec3& end,
    const Color3F& color)
{
    std::lock_guard lock(s_mutex);
    AddLineVertex(ShapeType::Line, start, end, color);
}

void Gizmos::DrawLocalAxes(
    const glm::vec3& position,
    const glm::quat& rotation,
    float axisLength,
    const std::array<Color3F, 3>& axisColors)
{
    std::lock_guard lock(s_mutex);
    std::array<glm::vec3, 3> axes = {
        glm::vec3 {axisLength, 0, 0},
        glm::vec3 {0, axisLength, 0},
        glm::vec3 {0, 0, axisLength},
    };

    for (int i = 0; i < 3; ++i)
    {
        AddLineVertex(ShapeType::Line, position, position + (rotation * axes[i]), axisColors[i]);
    }
}

void Gizmos::DrawOutlineBox(
    const glm::vec3& center,
    const glm::vec3& extent,
    const glm::mat4& transform,
    const Color3F& color)
{
    std::lock_guard lock(s_mutex);
    NXS_ASSERT(s_lineSize);
    const std::array<glm::vec3, 8> boxVertices = {
        glm::vec3 {-1.0f,  1.0f,  1.0f},
        glm::vec3 {-1.0f, -1.0f,  1.0f},
        glm::vec3 { 1.0f, -1.0f,  1.0f},
        glm::vec3 { 1.0f,  1.0f,  1.0f},

        glm::vec3 {-1.0f,  1.0f, -1.0f},
        glm::vec3 {-1.0f, -1.0f, -1.0f},
        glm::vec3 { 1.0f, -1.0f, -1.0f},
        glm::vec3 { 1.0f,  1.0f, -1.0f},
    };
    const std::array<uint32_t, 24> boxIndices = {
        0, 1,
        1, 2,
        2, 3,
        3, 0,

        4, 5,
        5, 6,
        6, 7,
        7, 4,

        0, 4,
        1, 5,
        2, 6,
        3, 7,
    };

    auto& boxVertex = GetShapeVertex(ShapeType::Box);
    std::array<glm::vec3, 8> transformedVertices;
    for (size_t i = 0; i < boxVertices.size(); ++i)
    {
        transformedVertices[i] = transform * glm::vec4(center + (boxVertices[i] * extent), 1);
    }

    for (size_t i = 0; i < boxIndices.size(); i += 2)
    {
        boxVertex.AddLine(
            transformedVertices[boxIndices[i]],
            transformedVertices[boxIndices[i + 1]],
            color,
            s_lineSize->GetFloat());
    }
}

void Gizmos::DrawOutlineSphere(
    const glm::vec3& position,
    const float radius,
    const glm::mat4& transform,
    uint32_t numSegments,
    const Color3F& xyLatColor,
    const Color3F& yzLatColor,
    const Color3F& longColor)
{
    if (numSegments < 3)
    {
        LOG_WARNING(LogGizmos, std::format("Invalid number of segment. The number of segment must be greather or equal 3. numSegments={}", numSegments));
        return;
    }

    std::lock_guard lock(s_mutex);
    NXS_ASSERT(s_lineSize);
    auto& sphereVertex = GetShapeVertex(ShapeType::Sphere);
    const float theta = 2 * Math::PI / FLOAT_CAST(numSegments);
    const auto addCircle = [&](const auto& pointAt, const Color3F& color)
    {
        for (uint32_t i = 0; i < numSegments; ++i)
        {
            const float startAngle = theta * FLOAT_CAST(i);
            const float endAngle = theta * FLOAT_CAST((i + 1) % numSegments);
            const auto start = glm::vec3(transform * glm::vec4(position + pointAt(startAngle), 1));
            const auto end = glm::vec3(transform * glm::vec4(position + pointAt(endAngle), 1));
            sphereVertex.AddLine(start, end, color, s_lineSize->GetFloat());
        }
    };

    addCircle([radius](float angle) { return glm::vec3(radius * cos(angle), 0, radius * sin(angle)); }, longColor);
    addCircle([radius](float angle) { return glm::vec3(radius * cos(angle), radius * sin(angle), 0); }, xyLatColor);
    addCircle([radius](float angle) { return glm::vec3(0, radius * sin(angle), radius * cos(angle)); }, yzLatColor);

}

void Gizmos::DrawTransformGizmo(const glm::mat4x3& globalTransform)
{
    std::lock_guard lock(s_mutex);
    const auto& origin = globalTransform[3];
    const std::array<Color3F, 3> axisColors = {Color3F::Red, Color3F::Green, Color3F::Blue};
    for (int i = 0; i < 3; ++i)
    {
        AddLineVertex(ShapeType::Line, origin, (origin + globalTransform[i]) * 20.f, axisColors[i]);
    }
}
