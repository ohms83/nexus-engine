//
// Created by nutta on 7/4/2025.
//

#include "nexus/GLRenderingInterface.h"

#include <sstream>

#include "nexus/debug/Logger.h"
#include "SDL3/SDL_error.h"

#include "tracy/Tracy.hpp"
#ifdef NXS_TRACY_GPU_PROFILING
#include "tracy/TracyOpenGL.hpp"
#endif
#include "nexus/graphics/GraphicsProfiler.h"

USING_NAMESPACE_NXS;

GLRenderingInterface::GLRenderingInterface(WindowContext window, const GraphicsConfig& config)
    : RenderingInterface()
{
    m_window = window;
    m_config = config;

    // TODO: Make it configurable.
    SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

    SDL_Window* sdlWindow = R_CAST<SDL_Window*>(window);
    const auto renderContext = SDL_GL_CreateContext(sdlWindow);
    if (!renderContext)
    {
        LOG_FATAL(LogOpenGL, std::format("Failed to created OpenGL's context! SDL_Error={}", SDL_GetError()));
        return;
    }

    m_renderContext.nativeContext = renderContext;

    if (!gladLoadGLLoader(R_CAST<GLADloadproc>(SDL_GL_GetProcAddress)))
    {
        LOG_FATAL(LogOpenGL, "Failed to initialize GLAD");
        return;
    }

    SDL_GL_MakeCurrent(sdlWindow, renderContext);

    if (config.vsync) {
        SDL_GL_SetSwapInterval(1);
    }
    else if (!SDL_GL_SetSwapInterval(-1)) {
        // The device doesn't support Adaptive VSYNC.
        SDL_GL_SetSwapInterval(0);
    }

    GLint colorEncoding = GL_LINEAR;
    CALL_GL_FUNC(glGetFramebufferAttachmentParameteriv(
        GL_FRAMEBUFFER, GL_BACK_LEFT, GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING, &colorEncoding));
    m_framebufferSRGBSupported = colorEncoding == GL_SRGB;
    if (!m_framebufferSRGBSupported)
    {
        LOG_WARNING(LogOpenGL, "The default framebuffer is not sRGB-capable; built-in shaders will use shader-based sRGB encoding and alpha blending will not be linear-light.");
    }

    std::stringstream ss;
    ss  << "OpenGL\n"
        << "  Version : " << glGetString(GL_VERSION) << "\n"
        << "  GLSL    : " << glGetString(GL_SHADING_LANGUAGE_VERSION) << "\n"
        << "  Vendor  : " << glGetString(GL_VENDOR) << "\n"
        << "  Renderer: " << glGetString(GL_RENDERER);
    LOG_INFO(LogOpenGL, ss.str());

    // Enable depth test
    SetDepthFunction(DepthFunction::Lesser);

    SetStencilOperation(m_pipelineState.stencilOp);
    SetCullMode(PolygonFacing::Back);
    SetFrontFace(FrontFace::CounterClockWise);

    CALL_GL_FUNC(glEnable(GL_PROGRAM_POINT_SIZE));
    CALL_GL_FUNC(glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS));

#ifdef NXS_TRACY_GPU_PROFILING
    TracyGpuContext;
#endif
}

GLRenderingInterface::~GLRenderingInterface()
{
    SDL_GLContext gl_context = R_CAST<SDL_GLContext>(m_renderContext.nativeContext);
    SDL_GL_DestroyContext(gl_context);
}

void GLRenderingInterface::ClearColor(const Color4F& color)
{
    CALL_GL_FUNC(glClearColor(color.r, color.g, color.b, color.a));
    CALL_GL_FUNC(glClear(GL_COLOR_BUFFER_BIT));
}

void GLRenderingInterface::ClearDepth(float depth)
{
    CALL_GL_FUNC(glClearDepth(depth));
    CALL_GL_FUNC(glClear(GL_DEPTH_BUFFER_BIT));
}

void GLRenderingInterface::ClearBuffer(const Color4F& color, float depth)
{
    {
#ifdef NXS_TRACY_GPU_PROFILING
        TracyGpuZone("glClearColor");
#endif
        CALL_GL_FUNC(glClearColor(color.r, color.g, color.b, color.a));
    }
    {
#ifdef NXS_TRACY_GPU_PROFILING
        TracyGpuZone("glClearDepth");
#endif
        CALL_GL_FUNC(glClearDepth(depth));
    }
    {
#ifdef NXS_TRACY_GPU_PROFILING
        TracyGpuZone("glClearBuffer");
#endif
        CALL_GL_FUNC(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    }
}

void GLRenderingInterface::SwapBuffer()
{
    ZoneScopedN("SDL_GL_SwapWindow");
    SDL_Window* sdlWindow = R_CAST<SDL_Window*>(m_window);
    SDL_GL_SwapWindow(sdlWindow);
#ifdef NXS_TRACY_GPU_PROFILING
    TracyGpuCollect;
#endif
}

void GLRenderingInterface::SetFramebufferSRGB(const bool enabled)
{
    ZoneScopedN("GL_SetFramebufferSRGB");
    if (enabled && m_framebufferSRGBSupported)
    {
        CALL_GL_FUNC(glEnable(GL_FRAMEBUFFER_SRGB));
    }
    else
    {
        CALL_GL_FUNC(glDisable(GL_FRAMEBUFFER_SRGB));
    }
}

void GLRenderingInterface::SetViewport(int32_t x, int32_t y, int32_t w, int32_t h)
{
    Base::SetViewport(x, y, w, h);
    CALL_GL_FUNC(glViewport(x, y, w, h));
}

void GLRenderingInterface::ReadFrameData(FrameBufferType type, Ref<IBuffer> outData) const
{
    ZoneScopedN("GLRendering_ReadFrameData");
    CALL_GL_FUNC(glReadPixels(
        0, 0,
        m_config.screenWidth, m_config.screenHeight,
        GL::GetFrameBufferFormat(type),
        GL::GetFrameBufferInternalFormat(type),
        outData->Data()
    ));
}

void GLRenderingInterface::ReadFrameSubData(FrameBufferType type, const iRect& region, Ref<IBuffer> outData) const
{
    ZoneScopedN("GLRendering_ReadFrameSubData");
    CALL_GL_FUNC(glReadPixels(
        region.pos.x, region.pos.y,
        region.size.x, region.size.y,
        GL::GetFrameBufferFormat(type),
        GL::GetFrameBufferInternalFormat(type),
        outData->Data()
    ));
}

void GLRenderingInterface::DrawIndexed(const Ref<IndexBuffer> indexBuffer)
{
    ZoneScopedN("GLRendering_DrawIndexed");
    NXS_ASSERT(indexBuffer != nullptr);
    indexBuffer->Bind();

    CALL_GL_FUNC(glFrontFace(GL::NxsFrontFaceToGL(indexBuffer->GetFrontFace())));

    // ReSharper disable once CppDFANullDereference
    const GLuint gl_drawMode = GL::NxsDrawModeToGL(indexBuffer->GetDrawMode());
    NXS_ASSERT_MSG(gl_drawMode != GL_QUADS, "GL_QUADS is not a valid primitive type.");
    
    {
#ifdef NXS_TRACY_GPU_PROFILING
        TracyGpuZone("glDrawElements");
#endif
        // CALL_GL_FUNC(glDrawElements(
        //     gl_drawMode,      // mode
        //     CAST<GLsizei>(indexBuffer->GetNumIndexDraw()),    // count
        //     GL_UNSIGNED_INT,   // type
        //     R_CAST<void*>(0)           // element array buffer offset
        // ));
        glDrawElements(
            gl_drawMode,      // mode
            CAST<GLsizei>(indexBuffer->GetNumIndexDraw()),    // count
            GL_UNSIGNED_INT,   // type
            R_CAST<void*>(0)           // element array buffer offset
        );
        GLenum error = glGetError();
        if (error != GL_NO_ERROR) {
            NXS_ASSERT_MSG(false, std::format("GL Error Code={0:X}", error));
        }
    }
    // Record draw call for composition analysis
    GraphicsProfiler::RecordDrawCall(indexBuffer->GetNumIndexDraw(), 1);
}

void GLRenderingInterface::DrawIndexedInstanced(const Ref<IndexBuffer> indexBuffer, const uint32_t instanceCount)
{
    ZoneScopedN("GLRendering_DrawIndexedInstanced");
    NXS_ASSERT(indexBuffer != nullptr);
    indexBuffer->Bind();

    CALL_GL_FUNC(glFrontFace(GL::NxsFrontFaceToGL(indexBuffer->GetFrontFace())));

    const GLuint gl_drawMode = GL::NxsDrawModeToGL(indexBuffer->GetDrawMode());
    NXS_ASSERT_MSG(gl_drawMode != GL_QUADS, "GL_QUADS is not a valid primitive type.");
    {
#ifdef NXS_TRACY_GPU_PROFILING
        TracyGpuZone("glDrawElementsInstanced");
#endif
        CALL_GL_FUNC(glDrawElementsInstanced(
            gl_drawMode,
            CAST<GLsizei>(indexBuffer->GetNumIndexDraw()),
            GL_UNSIGNED_INT,
            R_CAST<void*>(0),
            CAST<GLsizei>(instanceCount)
        ));
    }
    GraphicsProfiler::RecordDrawCall(indexBuffer->GetNumIndexDraw(), instanceCount);
}

void GLRenderingInterface::OnResize(const uint32_t pixel_w, const uint32_t pixel_h)
{
    CALL_GL_FUNC(glViewport(0, 0, INT_CAST(pixel_w), INT_CAST(pixel_h)));
}

void GLRenderingInterface::SetColorMask(const glm::bvec4& mask)
{
    Base::SetColorMask(mask);
    CALL_GL_FUNC(glColorMask((GLboolean)mask.r, (GLboolean)mask.g, (GLboolean)mask.b, (GLboolean)mask.a));
}

void GLRenderingInterface::SetDepthWrite(bool mask)
{
    Base::SetDepthWrite(mask);
    CALL_GL_FUNC(glDepthMask((GLboolean)mask));
}

void GLRenderingInterface::SetStencilTest(bool enabled)
{
    Base::SetStencilTest(enabled);
    if (enabled)
    {
        CALL_GL_FUNC(glEnable(GL_STENCIL_TEST));
    }
    else
    {
        CALL_GL_FUNC(glDisable(GL_STENCIL_TEST));
    }
}

void GLRenderingInterface::SetStencilOperation(const StencilOperation operation)
{
    Base::SetStencilOperation(operation);

    GLenum glOperation = GL_KEEP;
    switch (operation)
    {
    case StencilOperation::Keep: glOperation = GL_KEEP; break;
    case StencilOperation::Zero: glOperation = GL_ZERO; break;
    case StencilOperation::Replace: glOperation = GL_REPLACE; break;
    case StencilOperation::Increment: glOperation = GL_INCR; break;
    case StencilOperation::IncrementWrap: glOperation = GL_INCR_WRAP; break;
    case StencilOperation::Decrement: glOperation = GL_DECR; break;
    case StencilOperation::DecrementWrap: glOperation = GL_DECR_WRAP; break;
    case StencilOperation::Invert: glOperation = GL_INVERT; break;
    default:
        NXS_ASSERT(false);
        return;
    }
    CALL_GL_FUNC(glStencilOp(glOperation, glOperation, glOperation));
}

void GLRenderingInterface::SetDepthFunction(const DepthFunction depthFunction)
{
    Base::SetDepthFunction(depthFunction);

    if (depthFunction == DepthFunction::None)
    {
        CALL_GL_FUNC(glDisable(GL_DEPTH_TEST));
    }
    else
    {
        CALL_GL_FUNC(glEnable(GL_DEPTH_TEST));
    }

    switch (depthFunction)
    {
    case DepthFunction::Lesser:
        CALL_GL_FUNC(glDepthFunc(GL_LESS));
        break;
    case DepthFunction::LesserOrEqual:
        CALL_GL_FUNC(glDepthFunc(GL_LEQUAL));
        break;
    case DepthFunction::Equal:
        CALL_GL_FUNC(glDepthFunc(GL_EQUAL));
        break;
    case DepthFunction::Greater:
        CALL_GL_FUNC(glDepthFunc(GL_GREATER));
        break;
    case DepthFunction::Always:
        CALL_GL_FUNC(glDepthFunc(GL_ALWAYS));
        break;
    case DepthFunction::None:
        // Handled above.
        break;
    default:
        NXS_ASSERT(false);
        break;
    }
}

void GLRenderingInterface::SetBlendMode(BlendMode blendMode)
{
    Base::SetBlendMode(blendMode);

    // Implementation for setting blend mode
    if (blendMode == BlendMode::None)
    {
        CALL_GL_FUNC(glDisable(GL_BLEND));
    }
    else
    {
        CALL_GL_FUNC(glEnable(GL_BLEND));
        switch (blendMode)
        {
        case BlendMode::Alpha:
            CALL_GL_FUNC(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
            break;
        case BlendMode::Additive:
            CALL_GL_FUNC(glBlendFunc(GL_SRC_ALPHA, GL_ONE));
            break;
        default:
            NXS_ASSERT(false);
            break;
        }
    }
}

void GLRenderingInterface::SetLineWidth(float width)
{
    Base::SetLineWidth(width);
    CALL_GL_FUNC(glLineWidth(width));
}

void GLRenderingInterface::SetPolygonMode(PolygonMode mode)
{
    Base::SetPolygonMode(mode);

    const auto gl_mode = GL::NxsPolygonModeToGL(mode);
    CALL_GL_FUNC(glPolygonMode(GL_FRONT_AND_BACK, gl_mode));
}

void GLRenderingInterface::SetCullMode(PolygonFacing mode)
{
    Base::SetCullMode(mode);

    if (mode == PolygonFacing::None)
    {
        CALL_GL_FUNC(glDisable(GL_CULL_FACE));
        return;
    }

    CALL_GL_FUNC(glEnable(GL_CULL_FACE));

    const auto gl_mode = GL::NxsFacingToGL(mode);
    CALL_GL_FUNC(glCullFace(gl_mode));
}

void GLRenderingInterface::SetFrontFace(FrontFace face)
{
    Base::SetFrontFace(face);
    const auto gl_face = GL::NxsFrontFaceToGL(face);
    CALL_GL_FUNC(glFrontFace(gl_face));
}

void GLRenderingInterface::EnableDrawBuffer(DrawBuffer buffer)
{
    switch (buffer)
    {
    case DrawBuffer::None:
        glDrawBuffer(GL_NONE);
        break;
    case DrawBuffer::Front:
        glDrawBuffer(GL_FRONT);
        break;
    case DrawBuffer::Back:
        glDrawBuffer(GL_BACK);
        break;
    default:
        NXS_ASSERT(false);
        break;
    }
}

void GLRenderingInterface::DebugMarker(const std::string& message)
{
    CALL_GL_FUNC(glDebugMessageInsert(
        GL_DEBUG_SOURCE_APPLICATION ,
        GL_DEBUG_TYPE_MARKER ,
        0,
        GL_DEBUG_SEVERITY_NOTIFICATION,
        message.length(),
        message.c_str()
    ));
}
