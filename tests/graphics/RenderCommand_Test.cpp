#include "nexus/Nexus.h"
#include "nexus/console/ConsoleCommand.h"
#include "nexus/graphics/debug/Gizmos.h"
#include "nexus/memory/CopyBuffer.h"
#include "nexus/scene/renderpass/EnvironmentPass.h"
#include "nexus/scene/renderpass/OverlayPass.h"
#include "nexus/scene/renderpass/ShadowPass.h"
#include "gtest/gtest.h"
#include "helpers/TestRenderingInterface.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <atomic>
#include <barrier>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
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

TEST(EnvironmentRenderingTest, DrawsCubemapAndPanoramaInEitherOrder)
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
        SDL_CreateWindow("Environment shader test", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN),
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
    auto* factory = GetGpuResourceFactory();
    RenderSystem renderSystem(rendering, factory);
    rendering->SetViewport(0, 0, 128, 128);
    PipelineState state;
    state.depthTest = false;
    state.depthWrite = false;
    state.cullMode = PolygonFacing::None;
    rendering->ApplyPipelineState(state);

    TextureDescription desc;
    desc.width = desc.height = 1;
    auto panorama = factory->CreateTextureProxy(desc);
    auto cubemap = factory->CreateCubeTexture(1, 1);
    ASSERT_NE(panorama, nullptr);
    ASSERT_NE(cubemap, nullptr);
    const uint8_t panoramaPixel[] = {0, 255, 0, 255};
    const uint8_t cubemapPixel[] = {255, 0, 0, 255};
    panorama->Bind();
    panorama->LoadData(panoramaPixel, sizeof(panoramaPixel));
    cubemap->Bind();
    for (int face = 1; face < static_cast<int>(TextureTarget::Num); ++face)
    {
        cubemap->LoadData(static_cast<TextureTarget>(face), cubemapPixel, 3);
    }

    auto scene = NewRef<Scene>("environment-rendering-test");
    auto camera = scene->EmplaceChild<Camera>("camera");
    ViewContext viewContext{};
    viewContext.view = camera.get();
    SceneRenderingContext sceneContext;
    sceneContext.scene = scene.get();

    for (const bool firstPanorama : {false, true})
    {
        EnvironmentPass pass;
        ASSERT_TRUE(pass.Init(*factory));
        for (const bool usePanorama : {firstPanorama, !firstPanorama})
        {
            scene->SetSkybox(usePanorama ? panorama : cubemap, usePanorama);
            rendering->ClearColor(Color4F(0, 0, 0, 1));
            pass.Render(renderSystem, viewContext, sceneContext);
            auto pixels = NewRef<CopyBuffer>();
            renderSystem.ReadFrameData(FrameBufferType::Color4, pixels);
            const auto offset = (64 * 128 + 64) * 4;
            EXPECT_GT(pixels->Data()[offset + (usePanorama ? 1 : 0)], 200);
            EXPECT_LT(pixels->Data()[offset + (usePanorama ? 0 : 1)], 10);
        }
    }
}

TEST(EnvironmentRenderingTest, ConvertsEquirectangularTextureToHdrCubemap)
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
        SDL_CreateWindow("Cubemap conversion test", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN),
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
    const bool supported = SupportsGizmoOpenGL(reinterpret_cast<const char*>(getString(GL_VERSION)));
    SDL_GL_DestroyContext(probe);
    if (!supported) GTEST_SKIP() << "OpenGL 4.6 unavailable";

    GraphicsConfig config;
    config.api = GraphicsAPI::OpenGL;
    config.screenWidth = config.screenHeight = 128;
    auto rendering = RenderingInterface::Create(window.get(), config);
    ASSERT_NE(rendering, nullptr);
    auto* factory = GetGpuResourceFactory();

    constexpr int width = 128;
    RenderSystem renderSystem(rendering, factory);
    constexpr int height = 64;
    constexpr int faceSize = 18;
    TextureDescription desc;
    desc.width = width;
    desc.height = height;
    desc.format = PixelFormat::RGBA_16F;
    desc.componentType = DataType::Float;
    desc.numMips = 1;
    auto panorama = factory->CreateTextureProxy(desc);
    ASSERT_NE(panorama, nullptr);
    std::vector<float> source(width * height * 4);
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const auto offset = (y * width + x) * 4;
            source[offset] = 4.0f * (x + 0.5f) / width;
            source[offset + 1] = 3.0f * (y + 0.5f) / height;
            source[offset + 2] = 2.5f;
            source[offset + 3] = 1.0f;
        }
    }
    panorama->Bind();
    panorama->LoadData(reinterpret_cast<const uint8_t*>(source.data()),
        static_cast<uint32_t>(source.size() * sizeof(float)));

    using GetInteger = void (APIENTRY*)(GLenum, GLint*);
    using GetIntegerIndexed = void (APIENTRY*)(GLenum, GLuint, GLint*);
    using GetTexImage = void (APIENTRY*)(GLenum, GLint, GLenum, GLenum, void*);
    using ActiveTexture = void (APIENTRY*)(GLenum);
    using BindImage = void (APIENTRY*)(GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum);
    using BindSampler = void (APIENTRY*)(GLuint, GLuint);
    using GenSamplers = void (APIENTRY*)(GLsizei, GLuint*);
    using DeleteSamplers = void (APIENTRY*)(GLsizei, const GLuint*);
    const auto getInteger = reinterpret_cast<GetInteger>(SDL_GL_GetProcAddress("glGetIntegerv"));
    const auto getIntegerIndexed = reinterpret_cast<GetIntegerIndexed>(SDL_GL_GetProcAddress("glGetIntegeri_v"));
    const auto getTexImage = reinterpret_cast<GetTexImage>(SDL_GL_GetProcAddress("glGetTexImage"));
    const auto activeTexture = reinterpret_cast<ActiveTexture>(SDL_GL_GetProcAddress("glActiveTexture"));
    const auto bindImage = reinterpret_cast<BindImage>(SDL_GL_GetProcAddress("glBindImageTexture"));
    const auto bindSampler = reinterpret_cast<BindSampler>(SDL_GL_GetProcAddress("glBindSampler"));
    const auto genSamplers = reinterpret_cast<GenSamplers>(SDL_GL_GetProcAddress("glGenSamplers"));
    const auto deleteSamplers = reinterpret_cast<DeleteSamplers>(SDL_GL_GetProcAddress("glDeleteSamplers"));
    ASSERT_NE(getInteger, nullptr);
    ASSERT_NE(getIntegerIndexed, nullptr);
    ASSERT_NE(getTexImage, nullptr);
    ASSERT_NE(activeTexture, nullptr);
    ASSERT_NE(bindImage, nullptr);
    ASSERT_NE(bindSampler, nullptr);
    ASSERT_NE(genSamplers, nullptr);
    ASSERT_NE(deleteSamplers, nullptr);
    GLuint sampler = 0;
    genSamplers(1, &sampler);
    bindSampler(0, sampler);
    bindImage(0, panorama->GetHandle(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    activeTexture(GL_TEXTURE3);
    GLint oldActive = 0;
    GLint oldTexture = 0;
    GLint oldProgram = 0;
    getInteger(GL_ACTIVE_TEXTURE, &oldActive);
    getInteger(GL_TEXTURE_BINDING_2D, &oldTexture);
    getInteger(GL_CURRENT_PROGRAM, &oldProgram);

    auto cube = factory->CreateCubeTextureFromEquirectangular(panorama, faceSize);
    ASSERT_NE(cube, nullptr);
    EXPECT_EQ(cube->GetDescription().kind, TextureKind::TextureCube);
    EXPECT_EQ(cube->GetDescription().format, PixelFormat::RGBA_16F);
    EXPECT_EQ(cube->GetDescription().colorSpace, TextureColorSpace::Linear);
    GLint value = 0;
    getInteger(GL_ACTIVE_TEXTURE, &value);
    EXPECT_EQ(value, oldActive);
    getInteger(GL_TEXTURE_BINDING_2D, &value);
    EXPECT_EQ(value, oldTexture);
    getInteger(GL_CURRENT_PROGRAM, &value);
    EXPECT_EQ(value, oldProgram);
    getIntegerIndexed(GL_IMAGE_BINDING_NAME, 0, &value);
    EXPECT_EQ(value, static_cast<GLint>(panorama->GetHandle()));
    getIntegerIndexed(GL_SAMPLER_BINDING, 0, &value);
    EXPECT_EQ(value, static_cast<GLint>(sampler));
    bindImage(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    bindSampler(0, 0);
    deleteSamplers(1, &sampler);

    cube->Bind();
    std::vector<float> pixels(faceSize * faceSize * 4);
    for (int face = 0; face < 6; ++face)
    {
        getTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA, GL_FLOAT, pixels.data());
        for (const int y : {3, 8, 12})
        {
            for (const int x : {3, 8, 12})
            {
                const float s = 2.0f * (x + 0.5f) / faceSize - 1.0f;
                const float t = 2.0f * (y + 0.5f) / faceSize - 1.0f;
                const glm::vec3 directions[] = {
                    {1, -t, -s}, {-1, -t, s}, {s, 1, t},
                    {s, -1, -t}, {s, -t, 1}, {-s, -t, -1}
                };
                const auto direction = glm::normalize(directions[face]);
                const float u = std::atan2(direction.z, direction.x) / (2.0f * glm::pi<float>()) + 0.5f;
                const float v = std::asin(direction.y) / glm::pi<float>() + 0.5f;
                const auto offset = (y * faceSize + x) * 4;
                EXPECT_NEAR(pixels[offset], 4.0f * u, 0.04f) << "face " << face << " x " << x << " y " << y;
                EXPECT_NEAR(pixels[offset + 1], 3.0f * v, 0.04f) << "face " << face << " x " << x << " y " << y;
                EXPECT_NEAR(pixels[offset + 2], 2.5f, 0.01f);
            }
        }
    }

    EXPECT_EQ(factory->CreateCubeTextureFromEquirectangular(nullptr, faceSize), nullptr);
    EXPECT_EQ(factory->CreateCubeTextureFromEquirectangular(panorama, 0), nullptr);
    EXPECT_EQ(factory->CreateCubeTextureFromEquirectangular(cube, faceSize), nullptr);
    EXPECT_EQ(factory->CreateCubeTextureFromEquirectangular(panorama, INT32_MAX), nullptr);
    auto empty = factory->CreateTextureProxy(desc);
    EXPECT_EQ(factory->CreateCubeTextureFromEquirectangular(empty, faceSize), nullptr);

    TextureDescription srgbDesc;
    srgbDesc.width = srgbDesc.height = 1;
    srgbDesc.colorSpace = TextureColorSpace::SRgb;
    auto srgb = factory->CreateTextureProxy(srgbDesc);
    ASSERT_NE(srgb, nullptr);
    const uint8_t gray[] = {128, 128, 128, 255};
    srgb->Bind();
    srgb->LoadData(gray, sizeof(gray));
    auto linearCube = factory->CreateCubeTextureFromEquirectangular(srgb, 1);
    ASSERT_NE(linearCube, nullptr);
    linearCube->Bind();
    std::array<float, 4> linearPixel{};
    getTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, GL_RGBA, GL_FLOAT, linearPixel.data());
    EXPECT_NEAR(linearPixel[0], 0.216f, 0.005f);

    rendering->SetViewport(0, 0, 128, 128);
    rendering->SetFramebufferSRGB(false);
    PipelineState state;
    state.depthTest = false;
    state.depthWrite = false;
    state.cullMode = PolygonFacing::None;
    rendering->ApplyPipelineState(state);
    rendering->ClearColor(Color4F(0, 0, 0, 1));
    auto scene = NewRef<Scene>("converted-environment");
    scene->SetSkybox(linearCube);
    auto camera = scene->EmplaceChild<Camera>("camera");
    ViewContext viewContext{};
    viewContext.view = camera.get();
    SceneRenderingContext sceneContext;
    sceneContext.scene = scene.get();
    EnvironmentPass pass;
    ASSERT_TRUE(pass.Init(*factory));
    pass.Render(renderSystem, viewContext, sceneContext);
    auto frame = NewRef<CopyBuffer>();
    renderSystem.ReadFrameData(FrameBufferType::Color4, frame);
    EXPECT_NEAR(frame->Data()[(64 * 128 + 64) * 4], 55, 3);
}

TEST(EnvironmentRenderingTest, LoadsHdrAndLdrTexturesSynchronouslyAndAsynchronously)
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
        SDL_CreateWindow("HDR texture test", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN),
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
    const bool supported = SupportsGizmoOpenGL(reinterpret_cast<const char*>(getString(GL_VERSION)));
    SDL_GL_DestroyContext(probe);
    if (!supported) GTEST_SKIP() << "OpenGL 4.6 unavailable";

    GraphicsConfig config;
    config.api = GraphicsAPI::OpenGL;
    config.screenWidth = config.screenHeight = 128;
    auto rendering = RenderingInterface::Create(window.get(), config);
    ASSERT_NE(rendering, nullptr);
    using GetTexImage = void (APIENTRY*)(GLenum, GLint, GLenum, GLenum, void*);
    const auto getTexImage = reinterpret_cast<GetTexImage>(SDL_GL_GetProcAddress("glGetTexImage"));
    ASSERT_NE(getTexImage, nullptr);

    const auto directory = std::filesystem::temp_directory_path() /
        std::format("nexus-texture-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    ASSERT_TRUE(std::filesystem::create_directory(directory));
    struct FilesGuard
    {
        std::filesystem::path directory;
        ~FilesGuard()
        {
            std::error_code error;
            std::filesystem::remove(directory / "panorama.hdr", error);
            std::filesystem::remove(directory / "color.ppm", error);
            std::filesystem::remove(directory, error);
        }
    } files{directory};
    const auto hdrPath = directory / "panorama.hdr";
    const auto ldrPath = directory / "color.ppm";
    {
        std::ofstream hdr(hdrPath, std::ios::binary);
        hdr << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 2\n";
        const uint8_t pixels[] = {
            128, 64, 32, 130, 128, 64, 32, 130,
            8, 128, 16, 131, 8, 128, 16, 131
        };
        hdr.write(reinterpret_cast<const char*>(pixels), sizeof(pixels));
        ASSERT_TRUE(hdr.good());
        std::ofstream ldr(ldrPath, std::ios::binary);
        ldr << "P6\n4 2\n255\n";
        const uint8_t colors[] = {
            255, 0, 0, 255, 0, 0, 255, 0, 0, 255, 0, 0,
            0, 0, 255, 0, 0, 255, 0, 0, 255, 0, 0, 255
        };
        ldr.write(reinterpret_cast<const char*>(colors), sizeof(colors));
        ASSERT_TRUE(ldr.good());
    }

    TextureLoader loader;
    auto hdr = PTR_CAST<Texture>(loader.Load(hdrPath.string(), 1));
    ASSERT_NE(hdr, nullptr);
    EXPECT_EQ(hdr->GetDescription().format, PixelFormat::RGB_16F);
    EXPECT_EQ(hdr->GetDescription().componentType, DataType::Float);
    EXPECT_EQ(hdr->GetDescription().colorSpace, TextureColorSpace::Linear);
    EXPECT_EQ(hdr->GetDescription().GetBufferSize(), 2u * 2u * 3u * sizeof(float));
    hdr->GetProxy()->Bind();
    std::array<float, 12> hdrPixels{};
    getTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_FLOAT, hdrPixels.data());
    EXPECT_NEAR(hdrPixels[0], 0.25f, 0.01f);
    EXPECT_NEAR(hdrPixels[1], 4.0f, 0.01f);
    EXPECT_NEAR(hdrPixels[6], 2.0f, 0.01f);
    EXPECT_NEAR(hdrPixels[7], 1.0f, 0.01f);

    auto cube = GetGpuResourceFactory()->CreateCubeTextureFromEquirectangular(hdr->GetProxy(), 1);
    ASSERT_NE(cube, nullptr);
    cube->Bind();
    std::array<float, 4> pole{};
    getTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_Y, 0, GL_RGBA, GL_FLOAT, pole.data());
    EXPECT_NEAR(pole[0], 2.0f, 0.01f);
    EXPECT_NEAR(pole[1], 1.0f, 0.01f);
    getTexImage(GL_TEXTURE_CUBE_MAP_NEGATIVE_Y, 0, GL_RGBA, GL_FLOAT, pole.data());
    EXPECT_NEAR(pole[0], 0.25f, 0.01f);
    EXPECT_NEAR(pole[1], 4.0f, 0.01f);

    auto srgbHdr = PTR_CAST<Texture>(loader.Load(hdrPath.string(), 2, UINT_CAST(TextureColorSpace::SRgb)));
    ASSERT_NE(srgbHdr, nullptr);
    EXPECT_EQ(srgbHdr->GetDescription().colorSpace, TextureColorSpace::Linear);

    TaskScheduler scheduler;
    Ref<Resource> asyncHdr;
    Ref<Resource> asyncLdr;
    bool failureCalled = false;
    auto hdrResult = loader.LoadAsync(hdrPath.string(), 3, scheduler,
        [&](Ref<Resource> resource) { asyncHdr = resource; });
    auto ldrResult = loader.LoadAsync(ldrPath.string(), 4, scheduler,
        [&](Ref<Resource> resource) { asyncLdr = resource; });
    auto missingResult = loader.LoadAsync((directory / "missing.hdr").string(), 5, scheduler,
        [&](Ref<Resource> resource) { failureCalled = !resource; });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while ((hdrResult->status.load() == IResourceLoader::LoadResult::Status::Loading ||
            ldrResult->status.load() == IResourceLoader::LoadResult::Status::Loading ||
            missingResult->status.load() == IResourceLoader::LoadResult::Status::Loading) &&
           std::chrono::steady_clock::now() < deadline)
    {
        TaskScheduler::TransferPendingTasks();
        TaskScheduler::Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(hdrResult->status.load(), IResourceLoader::LoadResult::Status::Ready);
    EXPECT_EQ(ldrResult->status.load(), IResourceLoader::LoadResult::Status::Ready);
    EXPECT_EQ(missingResult->status.load(), IResourceLoader::LoadResult::Status::Failed);
    EXPECT_FALSE(missingResult->error.empty());
    EXPECT_TRUE(failureCalled);
    auto loadedHdr = PTR_CAST<Texture>(asyncHdr);
    auto loadedLdr = PTR_CAST<Texture>(asyncLdr);
    ASSERT_NE(loadedHdr, nullptr);
    ASSERT_NE(loadedLdr, nullptr);
    loadedHdr->GetProxy()->Bind();
    getTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_FLOAT, hdrPixels.data());
    EXPECT_NEAR(hdrPixels[0], 0.25f, 0.01f);
    EXPECT_NEAR(hdrPixels[7], 1.0f, 0.01f);
    EXPECT_EQ(loadedLdr->GetDescription().componentType, DataType::UByte);
    loadedLdr->GetProxy()->Bind();
    std::array<uint8_t, 24> ldrPixels{};
    getTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, ldrPixels.data());
    EXPECT_EQ(ldrPixels[0], 255);
    EXPECT_EQ(ldrPixels[2], 0);
    EXPECT_EQ(ldrPixels[12], 0);
    EXPECT_EQ(ldrPixels[14], 255);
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
