#include "nexus/GLEquirectangularConversion.h"
#include "nexus/GLTexture.h"

#include <array>
#include <format>

USING_NAMESPACE_NXS;

namespace
{
    constexpr const char* conversionShader = R"(
        #version 430 core
        layout(local_size_x = 8, local_size_y = 8) in;
        layout(binding = 0) uniform sampler2D panorama;
        layout(rgba16f, binding = 0) writeonly uniform imageCube result;
        uniform int faceSize;

        void main()
        {
            ivec3 p = ivec3(gl_GlobalInvocationID);
            if (p.x >= faceSize || p.y >= faceSize || p.z >= 6) return;
            vec2 q = 2.0 * (vec2(p.xy) + 0.5) / float(faceSize) - 1.0;
            vec3 direction;
            switch (p.z) {
                case 0: direction = vec3( 1.0, -q.y, -q.x); break;
                case 1: direction = vec3(-1.0, -q.y,  q.x); break;
                case 2: direction = vec3( q.x,  1.0,  q.y); break;
                case 3: direction = vec3( q.x, -1.0, -q.y); break;
                case 4: direction = vec3( q.x, -q.y,  1.0); break;
                default: direction = vec3(-q.x, -q.y, -1.0); break;
            }
            direction = normalize(direction);
            vec2 uv = vec2(atan(direction.z, direction.x) / 6.28318530718 + 0.5,
                           asin(clamp(direction.y, -1.0, 1.0)) / 3.14159265359 + 0.5);
            imageStore(result, p, textureLod(panorama, uv, 0.0));
        }
    )";

    GLuint CreateConversionProgram()
    {
        const GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
        if (!shader)
        {
            LOG_ERROR(LogOpenGL, "Failed to create equirectangular conversion shader.");
            return 0;
        }
        glShaderSource(shader, 1, &conversionShader, nullptr);
        glCompileShader(shader);
        GLint success = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            std::array<char, 2048> log{};
            glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
            LOG_ERROR(LogOpenGL, std::format("Equirectangular conversion shader compilation failed: {}", log.data()));
            glDeleteShader(shader);
            return 0;
        }

        const GLuint program = glCreateProgram();
        if (!program)
        {
            LOG_ERROR(LogOpenGL, "Failed to create equirectangular conversion program.");
            glDeleteShader(shader);
            return 0;
        }
        glAttachShader(program, shader);
        glLinkProgram(program);
        glDeleteShader(shader);
        glGetProgramiv(program, GL_LINK_STATUS, &success);
        if (!success)
        {
            std::array<char, 2048> log{};
            glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
            LOG_ERROR(LogOpenGL, std::format("Equirectangular conversion program linking failed: {}", log.data()));
            glDeleteProgram(program);
            return 0;
        }
        return program;
    }

    struct ConversionState
    {
        GLint activeTexture = 0;
        GLint texture2D = 0;
        GLint textureCube = 0;
        GLint sampler = 0;
        GLint program = 0;
        GLint image = 0;
        GLint imageLevel = 0;
        GLint imageLayered = 0;
        GLint imageLayer = 0;
        GLint imageAccess = 0;
        GLint imageFormat = 0;

        ConversionState()
        {
            glGetIntegerv(GL_CURRENT_PROGRAM, &program);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
            glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture2D);
            glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &textureCube);
            glGetIntegeri_v(GL_SAMPLER_BINDING, 0, &sampler);
            glGetIntegeri_v(GL_IMAGE_BINDING_NAME, 0, &image);
            glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL, 0, &imageLevel);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYERED, 0, &imageLayered);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYER, 0, &imageLayer);
            glGetIntegeri_v(GL_IMAGE_BINDING_ACCESS, 0, &imageAccess);
            glGetIntegeri_v(GL_IMAGE_BINDING_FORMAT, 0, &imageFormat);
        }

        ~ConversionState()
        {
            glUseProgram(program);
            glBindImageTexture(0, image, imageLevel, imageLayered, imageLayer, imageAccess, imageFormat);
            glBindSampler(0, sampler);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, texture2D);
            glBindTexture(GL_TEXTURE_CUBE_MAP, textureCube);
            glActiveTexture(activeTexture);
        }
    };
}

Ref<TextureProxy> GL::ConvertEquirectangularToCube(Ref<const TextureProxy> panorama, int32_t faceSize)
{
    if (!panorama || panorama->GetHandle() == 0 ||
        panorama->GetDescription().kind != TextureKind::Texture2D ||
        !IsColorPixel(panorama->GetDescription().format) || faceSize <= 0)
    {
        LOG_ERROR(LogOpenGL, "Cubemap conversion requires an allocated 2D color texture and a positive face size.");
        return nullptr;
    }
    GLint major = 0;
    GLint minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    if ((major < 4 || (major == 4 && minor < 3)) ||
        !glDispatchCompute || !glBindImageTexture || !glMemoryBarrier)
    {
        LOG_ERROR(LogOpenGL, "Cubemap conversion requires OpenGL 4.3 or newer.");
        return nullptr;
    }

    GLint maxSize = 0;
    GLint maxGroupsX = 0;
    GLint maxGroupsY = 0;
    glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE, &maxSize);
    glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, 0, &maxGroupsX);
    glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, 1, &maxGroupsY);
    const auto groups = (static_cast<uint32_t>(faceSize) + 7u) / 8u;
    if (faceSize > maxSize || groups > static_cast<uint32_t>(maxGroupsX) ||
        groups > static_cast<uint32_t>(maxGroupsY))
    {
        LOG_ERROR(LogOpenGL, std::format("Cubemap face size {} exceeds OpenGL limits.", faceSize));
        return nullptr;
    }

    const GLuint program = CreateConversionProgram();
    if (!program) return nullptr;

    Ref<TextureProxy> result;
    {
        ConversionState state;
        glBindTexture(GL_TEXTURE_2D, panorama->GetHandle());
        GLint sourceWidth = 0;
        GLint sourceHeight = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &sourceWidth);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &sourceHeight);
        if (sourceWidth <= 0 || sourceHeight <= 0)
        {
            LOG_ERROR(LogOpenGL, "Equirectangular texture has no level-zero image.");
        }
        else
        {
            TextureDescription desc {
                .width = faceSize,
                .height = faceSize,
                .kind = TextureKind::TextureCube,
                .channels = 4,
                .format = PixelFormat::RGBA_16F,
                .componentType = DataType::Float,
                .colorSpace = TextureColorSpace::Linear,
                .wrapModeS = TextureWrapMode::ClampToEdge,
                .wrapModeT = TextureWrapMode::ClampToEdge,
                .wrapModeR = TextureWrapMode::ClampToEdge,
                .filterMin = TextureFilterMode::Linear,
                .filterMag = TextureFilterMode::Linear,
                .numMips = 1,
            };
            auto cube = NewRef<GLTexture>(desc);
            cube->Alloc();
            glBindTexture(GL_TEXTURE_CUBE_MAP, cube->GetHandle());
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            for (int face = 0; face < 6; ++face)
            {
                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA16F,
                    faceSize, faceSize, 0, GL_RGBA, GL_FLOAT, nullptr);
            }

            GLuint sampler = 0;
            glGenSamplers(1, &sampler);
            glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindSampler(0, sampler);
            glUseProgram(program);
            glUniform1i(glGetUniformLocation(program, "faceSize"), faceSize);
            glBindImageTexture(0, cube->GetHandle(), 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
            glDispatchCompute(groups, groups, 6);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT);
            const GLenum error = glGetError();
            glDeleteSamplers(1, &sampler);
            if (error != GL_NO_ERROR)
            {
                LOG_ERROR(LogOpenGL, std::format("Equirectangular conversion failed (OpenGL error 0x{:X}).", error));
            }
            else
            {
                result = cube;
            }
        }
    }
    glDeleteProgram(program);
    return result;
}
