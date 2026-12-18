#include "nexus/Nexus.h"
#include "nexus/graphics/debug/Gizmos.h"
#include "nexus/memory/CopyBuffer.h"
#include "nexus/scene/renderpass/OverlayPass.h"
#include "gtest/gtest.h"
#include "helpers/TestRenderingInterface.h"

#include <SDL3/SDL.h>
#include <cstddef>
#include <cstring>

using namespace nxs;

TEST(RenderCommand, SortKey_DepthOrder)
{
    SortKey k1 = SortKey::From(false, 5, 1u);
    SortKey k2 = SortKey::From(false, 5, 2u);
    EXPECT_TRUE(k1 < k2);
}

TEST(RenderCommand, SortKey_Translucent)
{
    SortKey opaque = SortKey::From(false, 10, 0u);
    SortKey translucent = SortKey::From(true, 10, 0u);
    EXPECT_TRUE(opaque < translucent); // opaque should draw before translucent (lower key)
}

namespace
{
    struct GizmoVertex
    {
        glm::vec3 position;
        glm::vec3 color;
        float size;
        glm::vec3 otherPosition;
        float side;
        float endpoint;
    };

    class CapturingVertexBuffer final : public FakdeVertexBuffer
    {
    public:
        void CopyData(const void* data, size_t bytes, size_t) override
        {
            ASSERT_EQ(bytes % sizeof(GizmoVertex), 0u);
            vertices.resize(bytes / sizeof(GizmoVertex));
            std::memcpy(vertices.data(), data, bytes);
        }

        std::vector<GizmoVertex> vertices;
    };

    class GizmoTestFactory final : public FakeGpuResourceFactory
    {
    public:
        Ref<VertexBuffer> CreateVertexBuffer() const override
        {
            return NewRef<CapturingVertexBuffer>();
        }
    };

    class TransformGizmoTest : public testing::Test
    {
    protected:
        void SetUp() override { Gizmos::Init(renderSystem, 10.0f); }
        void TearDown() override { Gizmos::Destroy(); }

        GizmoTestFactory factory;
        Ref<FakeRendering> rendering = NewRef<FakeRendering>();
        RenderSystem renderSystem {rendering, &factory};
    };
}

TEST_F(TransformGizmoTest, DrawsTransformedColoredAxesAndBatchesWithLines)
{
    const glm::mat4x3 transform(
        glm::vec3(0, 2, 0), glm::vec3(-3, 1, 0),
        glm::vec3(0, 0, -4), glm::vec3(5, 6, 7));
    Gizmos::DrawLine(glm::vec3(0), glm::vec3(1), Color3F::White);
    Gizmos::DrawTransformGizmo(transform);

    Array<RenderCommand> commands;
    Gizmos::CreateRenderCommands(commands, renderSystem);
    ASSERT_EQ(commands.size(), 1u);
    EXPECT_EQ(commands[0].indexCount, 22u);
    EXPECT_EQ(commands[0].indexBuffer->GetDrawMode(), DrawMode::TriangleStrip);
    EXPECT_EQ(commands[0].indexBuffer->NumPolygons(), 8u);
    const auto buffer = std::dynamic_pointer_cast<CapturingVertexBuffer>(commands[0].vertexBuffer);
    ASSERT_NE(buffer, nullptr);
    ASSERT_EQ(buffer->vertices.size(), 16u);
    EXPECT_EQ(buffer->GetStride(), sizeof(GizmoVertex));
    EXPECT_EQ(buffer->GetAttributeOffset(VertexAttribute::Type::Position), offsetof(GizmoVertex, position));
    EXPECT_EQ(buffer->GetAttributeOffset(VertexAttribute::Type::Color0), offsetof(GizmoVertex, color));
    EXPECT_EQ(buffer->GetAttributeOffset(VertexAttribute::Type::Color1), offsetof(GizmoVertex, size));
    EXPECT_EQ(buffer->GetAttributeOffset(VertexAttribute::Type::TexCoord0), offsetof(GizmoVertex, otherPosition));
    EXPECT_EQ(buffer->GetAttributeOffset(VertexAttribute::Type::TexCoord1), offsetof(GizmoVertex, side));
    EXPECT_EQ(buffer->GetAttributeOffset(VertexAttribute::Type::TexCoord2), offsetof(GizmoVertex, endpoint));

    const std::array<glm::vec3, 3> ends = {
        (glm::vec3(5, 6, 7) + glm::vec3(0, 2, 0)) * 20.0f,
        (glm::vec3(5, 6, 7) + glm::vec3(-3, 1, 0)) * 20.0f,
        (glm::vec3(5, 6, 7) + glm::vec3(0, 0, -4)) * 20.0f};
    const std::array<glm::vec3, 3> colors = {
        Color3F::Red, Color3F::Green, Color3F::Blue};
    for (size_t i = 0; i < 3; ++i)
    {
        const auto& firstCorner = buffer->vertices[4 + i * 4];
        EXPECT_EQ(firstCorner.position, glm::vec3(5, 6, 7));
        EXPECT_EQ(firstCorner.otherPosition, ends[i]);
        EXPECT_EQ(firstCorner.color, colors[i]);
        EXPECT_EQ(firstCorner.size, 10.0f);
        EXPECT_EQ(firstCorner.side, 1.0f);
        EXPECT_EQ(firstCorner.endpoint, 0.0f);
    }

    Gizmos::Clear();
    commands.clear();
    Gizmos::CreateRenderCommands(commands, renderSystem);
    EXPECT_TRUE(commands.empty());
}

TEST_F(TransformGizmoTest, DrawsIdentityAndDegenerateAxes)
{
    Gizmos::DrawTransformGizmo(glm::mat4x3(1.0f));
    glm::mat4x3 collapsed(1.0f);
    collapsed[1] = glm::vec3(0);
    collapsed[3] = glm::vec3(-1, 2, 3);
    Gizmos::DrawTransformGizmo(collapsed);

    Array<RenderCommand> commands;
    Gizmos::CreateRenderCommands(commands, renderSystem);
    ASSERT_EQ(commands.size(), 1u);
    EXPECT_EQ(commands[0].indexCount, 34u);
    EXPECT_EQ(commands[0].indexBuffer->NumPolygons(), 12u);
    const auto buffer = std::dynamic_pointer_cast<CapturingVertexBuffer>(commands[0].vertexBuffer);
    ASSERT_NE(buffer, nullptr);
    ASSERT_EQ(buffer->vertices.size(), 24u);
    EXPECT_EQ(buffer->vertices[0].position, glm::vec3(0));
    EXPECT_EQ(buffer->vertices[0].otherPosition, glm::vec3(20, 0, 0));
    EXPECT_EQ(buffer->vertices[4].otherPosition, glm::vec3(0, 20, 0));
    EXPECT_EQ(buffer->vertices[8].otherPosition, glm::vec3(0, 0, 20));
    EXPECT_EQ(buffer->vertices[12].position, glm::vec3(-1, 2, 3));
    EXPECT_EQ(buffer->vertices[12].otherPosition, glm::vec3(0, 40, 60));
    EXPECT_EQ(buffer->vertices[16].otherPosition, glm::vec3(-20, 40, 60));
}

TEST_F(TransformGizmoTest, ExpandsOutlineShapesAndPreservesPointRendering)
{
    Gizmos::DrawOutlineBox(glm::vec3(0), glm::vec3(1));
    Gizmos::DrawOutlineSphere(glm::vec3(0), 1.0f, glm::mat4(1.0f), 3);
    Gizmos::DrawPoint(glm::vec3(1, 2, 3), Color3F::White, 7.0f);

    Array<RenderCommand> commands;
    Gizmos::CreateRenderCommands(commands, renderSystem);
    ASSERT_EQ(commands.size(), 3u);
    EXPECT_EQ(commands[0].indexBuffer->GetDrawMode(), DrawMode::Point);
    EXPECT_EQ(commands[1].indexBuffer->GetDrawMode(), DrawMode::TriangleStrip);
    EXPECT_EQ(commands[1].indexBuffer->NumPolygons(), 24u);
    EXPECT_EQ(commands[2].indexBuffer->GetDrawMode(), DrawMode::TriangleStrip);
    EXPECT_EQ(commands[2].indexBuffer->NumPolygons(), 18u);

    const auto pointBuffer = std::dynamic_pointer_cast<CapturingVertexBuffer>(commands[0].vertexBuffer);
    ASSERT_NE(pointBuffer, nullptr);
    ASSERT_EQ(pointBuffer->vertices.size(), 1u);
    EXPECT_EQ(pointBuffer->vertices[0].position, glm::vec3(1, 2, 3));
    EXPECT_EQ(pointBuffer->vertices[0].size, 7.0f);
    EXPECT_EQ(pointBuffer->vertices[0].side, 0.0f);
}

TEST(GizmoRenderingTest, ThickLinesRenderWithBackFaceCulling)
{
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
    {
        GTEST_SKIP() << "SDL video unavailable: " << SDL_GetError();
    }
    struct VideoGuard
    {
        ~VideoGuard() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    } videoGuard;

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("Gizmo test", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN),
        SDL_DestroyWindow);
    if (!window)
    {
        GTEST_SKIP() << "OpenGL window unavailable: " << SDL_GetError();
    }
    const auto probe = SDL_GL_CreateContext(window.get());
    if (!probe)
    {
        GTEST_SKIP() << "OpenGL 4.6 unavailable: " << SDL_GetError();
    }
    SDL_GL_DestroyContext(probe);

    GraphicsConfig config;
    config.api = GraphicsAPI::OpenGL;
    config.screenWidth = config.screenHeight = 128;
    auto rendering = RenderingInterface::Create(window.get(), config);
    ASSERT_NE(rendering, nullptr);
    RenderSystem renderSystem(rendering, GetGpuResourceFactory());
    struct GizmoGuard
    {
        ~GizmoGuard() { Gizmos::Destroy(); }
    } gizmoGuard;
    Gizmos::Init(renderSystem, 10.0f);
    rendering->SetViewport(0, 0, 128, 128);
    PipelineState state;
    state.depthTest = false;
    state.depthWrite = false;
    state.cullMode = PolygonFacing::Back;
    rendering->ApplyPipelineState(state);
    rendering->ClearColor(Color4F(0, 0, 0, 1));

    Gizmos::DrawLine(glm::vec3(-0.75f, 0, 0), glm::vec3(0.75f, 0, 0), Color3F::Red);
    Gizmos::DrawLine(glm::vec3(-0.5f, 0.65f, 0), glm::vec3(0.5f, 0.65f, 0), Color3F::Green);
    Gizmos::DrawOutlineBox(glm::vec3(0), glm::vec3(0.8f, 0.8f, 0.2f), glm::mat4(1), Color3F::Blue);
    Gizmos::DrawOutlineSphere(
        glm::vec3(0), 0.375f, glm::mat4(1), 32,
        Color3F::Yellow, Color3F::Yellow, Color3F::Yellow);

    Scene scene("gizmo-rendering-test");
    SceneRenderingContext sceneContext;
    sceneContext.scene = &scene;
    ViewContext viewContext{};
    viewContext.viewMatrix = viewContext.projectionMatrix = viewContext.viewProjectionMatrix = glm::mat4(1.0f);
    OverlayPass pass;
    pass.Begin(renderSystem, sceneContext);
    pass.Render(renderSystem, viewContext, sceneContext);
    pass.End(renderSystem, sceneContext);

    auto pixels = NewRef<CopyBuffer>();
    renderSystem.ReadFrameData(FrameBufferType::Color4, pixels);
    const auto channelAt = [&](int x, int y, int channel) { return pixels->Data()[(y * 128 + x) * 4 + channel]; };
    EXPECT_GT(channelAt(32, 64, 0), 200);
    EXPECT_GT(channelAt(96, 64, 0), 200);
    EXPECT_GT(channelAt(32, 67, 0), 200);
    EXPECT_LT(channelAt(32, 72, 0), 10);
    EXPECT_GT(channelAt(64, 105, 1), 200);
    EXPECT_GT(channelAt(13, 64, 2), 200);
    EXPECT_GT(channelAt(64, 88, 0), 200);
    EXPECT_GT(channelAt(64, 88, 1), 200);
}
