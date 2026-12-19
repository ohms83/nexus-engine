#include "nexus/Nexus.h"
#include "nexus/console/ConsoleCommand.h"
#include "nexus/graphics/debug/Gizmos.h"
#include "nexus/memory/CopyBuffer.h"
#include "nexus/scene/renderpass/OverlayPass.h"
#include "nexus/scene/renderpass/ShadowPass.h"
#include "gtest/gtest.h"
#include "helpers/TestRenderingInterface.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <atomic>
#include <barrier>
#include <charconv>
#include <cstddef>
#include <cstring>
#include <thread>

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

TEST_F(TransformGizmoTest, ReinitializationRegistersLineSizeAgain)
{
    Gizmos::Destroy();
    Gizmos::Init(renderSystem, 6.0f);
    EXPECT_EQ(Console::GetCVar("gizmo.linesize").GetFloat(), 6.0f);
    Console::GetCVar("gizmo.linesize").SetArgs("8");

    Gizmos::DrawLine(glm::vec3(0), glm::vec3(1), Color3F::White);
    Array<RenderCommand> commands;
    Gizmos::CreateRenderCommands(commands, renderSystem);
    ASSERT_EQ(commands.size(), 1u);
    const auto buffer = std::dynamic_pointer_cast<CapturingVertexBuffer>(commands[0].vertexBuffer);
    ASSERT_NE(buffer, nullptr);
    ASSERT_EQ(buffer->vertices.size(), 4u);
    EXPECT_EQ(buffer->vertices[0].size, 8.0f);
}

TEST_F(TransformGizmoTest, ConcurrentDrawingAndUploadPreserveCompletePrimitives)
{
    constexpr int workerCount = 6;
    constexpr int iterations = 40;
    std::barrier start(workerCount + 1);
    std::atomic<int> completed = 0;
    auto& lineSize = Console::GetCVar("gizmo.linesize");
    std::vector<std::thread> workers;
    for (int worker = 0; worker < workerCount; ++worker)
    {
        workers.emplace_back([&, worker]
        {
            start.arrive_and_wait();
            for (int i = 0; i < iterations; ++i)
            {
                if (worker == 0 && i % 10 == 0)
                {
                    lineSize.SetArgs(i % 20 == 0 ? "3" : "10");
                }
                Gizmos::DrawPoint(glm::vec3(worker, i, 0), Color3F::White);
                Gizmos::DrawLine(glm::vec3(0), glm::vec3(1), Color3F::White);
                Gizmos::DrawLocalAxes(glm::vec3(0));
                Gizmos::DrawTransformGizmo(glm::mat4x3(1.0f));
                Gizmos::DrawOutlineBox(glm::vec3(0), glm::vec3(1));
                Gizmos::DrawOutlineSphere(glm::vec3(0), 1.0f, glm::mat4(1), 3);
            }
            ++completed;
        });
    }

    start.arrive_and_wait();
    do
    {
        Array<RenderCommand> commands;
        Gizmos::CreateRenderCommands(commands, renderSystem);
    } while (completed.load() != workerCount);
    for (auto& worker : workers) worker.join();

    Array<RenderCommand> commands;
    Gizmos::CreateRenderCommands(commands, renderSystem);
    ASSERT_EQ(commands.size(), 4u);
    constexpr size_t shapes = workerCount * iterations;
    const std::array<size_t, 4> vertices = {shapes, shapes * 7 * 4, shapes * 12 * 4, shapes * 9 * 4};
    const std::array<size_t, 4> indices = {shapes, shapes * 7 * 6 - 2, shapes * 12 * 6 - 2, shapes * 9 * 6 - 2};
    for (size_t i = 0; i < commands.size(); ++i)
    {
        EXPECT_EQ(commands[i].indexCount, indices[i]);
        const auto buffer = std::dynamic_pointer_cast<CapturingVertexBuffer>(commands[i].vertexBuffer);
        ASSERT_NE(buffer, nullptr);
        ASSERT_EQ(buffer->vertices.size(), vertices[i]);
        if (i == 0) continue;
        for (size_t vertex = 0; vertex < buffer->vertices.size(); vertex += 4)
        {
            const auto& first = buffer->vertices[vertex];
            EXPECT_TRUE(first.size == 3.0f || first.size == 10.0f);
            for (size_t corner = 1; corner < 4; ++corner)
            {
                EXPECT_EQ(buffer->vertices[vertex + corner].position, first.position);
                EXPECT_EQ(buffer->vertices[vertex + corner].otherPosition, first.otherPosition);
                EXPECT_EQ(buffer->vertices[vertex + corner].size, first.size);
            }
        }
    }
}

TEST_F(TransformGizmoTest, ConcurrentClearDrawingAndUploadKeepBatchesConsistent)
{
    std::barrier start(3);
    std::atomic<int> completed = 0;
    std::thread drawing([&]
    {
        start.arrive_and_wait();
        for (int i = 0; i < 2000; ++i)
        {
            Gizmos::DrawLine(glm::vec3(0), glm::vec3(1), Color3F::White);
        }
        ++completed;
    });
    std::thread clearing([&]
    {
        start.arrive_and_wait();
        for (int i = 0; i < 2000; ++i) Gizmos::Clear();
        ++completed;
    });

    start.arrive_and_wait();
    do
    {
        Array<RenderCommand> commands;
        Gizmos::CreateRenderCommands(commands, renderSystem);
        EXPECT_LE(commands.size(), 1u);
        if (!commands.empty())
        {
            const auto buffer = std::dynamic_pointer_cast<CapturingVertexBuffer>(commands[0].vertexBuffer);
            EXPECT_NE(buffer, nullptr);
            EXPECT_EQ((commands[0].indexCount + 2) % 6, 0u);
            if (buffer)
            {
                EXPECT_EQ(buffer->vertices.size(), (commands[0].indexCount + 2) / 6 * 4);
            }
        }
    } while (completed.load() != 2);
    drawing.join();
    clearing.join();

    Gizmos::Clear();
    Gizmos::DrawLine(glm::vec3(0), glm::vec3(1), Color3F::White);
    Array<RenderCommand> commands;
    Gizmos::CreateRenderCommands(commands, renderSystem);
    ASSERT_EQ(commands.size(), 1u);
    EXPECT_EQ(commands[0].indexCount, 4u);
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

namespace
{
    bool SupportsGizmoOpenGL(const char* version)
    {
        if (!version) return false;
        const char* end = version + std::strlen(version);
        int major = 0;
        int minor = 0;
        const auto majorResult = std::from_chars(version, end, major);
        if (majorResult.ec != std::errc{} || majorResult.ptr == end || *majorResult.ptr != '.') return false;
        const auto minorResult = std::from_chars(majorResult.ptr + 1, end, minor);
        return minorResult.ec == std::errc{} && (major > 4 || (major == 4 && minor >= 6));
    }
}

TEST(GizmoRenderingTest, RequiresOpenGL46OrNewer)
{
    EXPECT_FALSE(SupportsGizmoOpenGL(nullptr));
    EXPECT_FALSE(SupportsGizmoOpenGL("1.1.0"));
    EXPECT_FALSE(SupportsGizmoOpenGL("4.5 Mesa"));
    EXPECT_FALSE(SupportsGizmoOpenGL("OpenGL ES 4.6"));
    EXPECT_TRUE(SupportsGizmoOpenGL("4.6.0 NVIDIA"));
    EXPECT_TRUE(SupportsGizmoOpenGL("5.0"));
}

TEST(ShadowRenderingTest, ShadowShadersCompileAndLink)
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
        SDL_CreateWindow("Shadow shader test", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN),
        SDL_DestroyWindow);
    if (!window) GTEST_SKIP() << "OpenGL window unavailable: " << SDL_GetError();
    const auto probe = SDL_GL_CreateContext(window.get());
    if (!probe) GTEST_SKIP() << "OpenGL 4.6 unavailable: " << SDL_GetError();

    using GetString = const GLubyte* (APIENTRY*)(GLenum);
    const auto getString = reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
    if (!getString)
    {
        SDL_GL_DestroyContext(probe);
        FAIL() << "Could not load glGetString: " << SDL_GetError();
    }
    const auto* version = reinterpret_cast<const char*>(getString(GL_VERSION));
    const bool supported = SupportsGizmoOpenGL(version);
    SDL_GL_DestroyContext(probe);
    if (!supported) GTEST_SKIP() << "OpenGL 4.6 unavailable";

    GraphicsConfig config;
    config.api = GraphicsAPI::OpenGL;
    config.screenWidth = config.screenHeight = 128;
    auto rendering = RenderingInterface::Create(window.get(), config);
    ASSERT_NE(rendering, nullptr);

    class ShaderFactory final : public FakeGpuResourceFactory
    {
    public:
        Ref<GpuProgram> CreateGpuProgram() const override
        {
            auto program = GetGpuResourceFactory()->CreateGpuProgram();
            programs.push_back(program);
            return program;
        }
        mutable Array<Ref<GpuProgram>> programs;
    } factory;

    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    ASSERT_EQ(factory.programs.size(), 2u);
    EXPECT_NE(factory.programs[0]->FindUniform("_FarPlane"), -1);
    EXPECT_NE(factory.programs[0]->FindUniform("_ShadowMatrices[0]"), -1);
    EXPECT_NE(factory.programs[1]->FindUniform("_LightSpaceMatrix"), -1);
}

static void VerifyThickLinesRenderWithBackFaceCulling()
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
    // SDL can return a legacy context when the requested version is unavailable.
    using GetString = const GLubyte* (APIENTRY*)(GLenum);
    const auto getString = reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
    if (!getString)
    {
        SDL_GL_DestroyContext(probe);
        FAIL() << "Could not load glGetString: " << SDL_GetError();
    }
    const auto* version = reinterpret_cast<const char*>(getString(GL_VERSION));
    if (!version)
    {
        SDL_GL_DestroyContext(probe);
        FAIL() << "Could not query the OpenGL context version";
    }
    const std::string versionString = version;
    SDL_GL_DestroyContext(probe);
    if (!SupportsGizmoOpenGL(versionString.c_str()))
    {
        GTEST_SKIP() << "OpenGL 4.6 unavailable; actual version: " << versionString;
    }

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

TEST(GizmoRenderingTest, ThickLinesRenderWithBackFaceCulling)
{
    VerifyThickLinesRenderWithBackFaceCulling();
    if (!testing::Test::HasFatalFailure() && !testing::Test::IsSkipped())
    {
        VerifyThickLinesRenderWithBackFaceCulling();
    }
}
