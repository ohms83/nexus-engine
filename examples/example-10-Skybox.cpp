#include "nexus/Nexus.h"
#include "nexus/graphics/CubeTexture.h"
#include "nexus/memory/CopyBuffer.h"

#include <imgui.h>
#include <stb_image.h>

#include <limits>

namespace
{
    static nxs::Array<const char*> s_cubeTextures =
    {
        "sky_13",
        "sky_23",
        "sky_93",
    };
    static nxs::Array<const char*> s_panoramaTextures =
    {
        "Sky_01",
        "Sky_02",
        "Sky_03",
        "Sky_04",
        "Sky_05",
        "Sky_06",
        "Sky_07",
        "Sky_08",
        "Sky_09",
        "Sky_10",
        "Sky_11",
        "Sky_12",
        "Sky_13",
        "Sky_14",
        "Sky_15",
        "Sky_16",
        "Sky_17",
        "Sky_18",
        "Sky_19",
        "Sky_20",
        "Sky_21",
        "Sky_22",
        "Sky_23",
        "Sky_24",
        "Sky_25",
    };
}

class Example_10 final : public nxs::Application
{
public:
    using TextureHandler = nxs::Ref<nxs::TextureProxy>;

    ~Example_10() override = default;

    void OnUpdate() override
    {
        if (!m_scene) return;
        auto camera = PTR_CAST<nxs::Camera>(m_scene->FindNodeWithName("Camera"));
        if (!camera) return;

        const float dt = GetDeltaTime();
        auto inputManager = nxs::Engine::Instance().GetInputManager();

        const glm::vec3 moveAxis = inputManager->GetAxisValue("skybox_camera_move");
        const glm::vec3 keyTurnAxis = inputManager->GetAxisValue("skybox_camera_turn");
        const glm::vec2 mouseTurnAxis = inputManager->GetMouseAxisValue("skybox_camera_mouse");

        m_yaw += keyTurnAxis.x * 60.0f * dt;
        m_pitch += keyTurnAxis.y * 60.0f * dt;
        m_yaw -= mouseTurnAxis.x * 0.25f;
        m_pitch += mouseTurnAxis.y * 0.25f;
        m_pitch = glm::clamp(m_pitch, -89.0f, 89.0f);

        const glm::quat yaw = glm::angleAxis(glm::radians(m_yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::quat pitch = glm::angleAxis(glm::radians(m_pitch), glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::quat orientation = yaw * pitch;
        camera->SetOrientation(orientation);

        glm::vec3 movement = orientation * moveAxis;
        if (glm::length(movement) > 0.0f)
        {
            movement = glm::normalize(movement);
            camera->SetPosition(camera->GetPosition() + movement * 5.0f * dt);
        }
    }

    void DrawUI() override
    {
        ImGui::Begin("Skybox");
        const auto textureList = m_showPanorama ? s_panoramaTextures : s_cubeTextures;
        int& index = m_showPanorama ? m_selectedPanorama : m_selectedCube;
        bool changeTexture = false;

        if (ImGui::RadioButton("Cubemap", !m_showPanorama))
        {
            m_showPanorama = false;
            changeTexture = true;
        }
        if (ImGui::RadioButton("Equirectangular", m_showPanorama))
        {
            m_showPanorama = true;
            changeTexture = true;
        }
        changeTexture |= ImGui::Combo("Textures:", &index, textureList.data(), CAST<int>(textureList.size()));

        if (changeTexture)
        {
            SelectSkybox(m_showPanorama);
        }
        ImGui::TextUnformatted("Move: WASD/QE | Look: arrows or right mouse");
        ImGui::End();
    }

protected:
    bool Init_Internal() override
    {
        auto sceneManager = nxs::Engine::Instance().GetSceneManager();
        m_scene = sceneManager->EmplaceAndChange<nxs::Scene>("Skybox Scene");

        auto camera = m_scene->EmplaceChild<nxs::Camera>("Camera");
        camera->SetPosition(glm::vec3(0.0f));
        camera->LookAt(glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        camera->SetProjection(
            m_camera.fov,
            1960.0f,
            1080.0f,
            m_camera.nearZ,
            m_camera.farZ);

        const nxs::KeyInputMap movementInput = {
            {
                {SDLK_W, nxs::KeyInputMap::AxisMinusZ},
                {SDLK_S, nxs::KeyInputMap::AxisPlusZ},
                {SDLK_A, nxs::KeyInputMap::AxisMinusX},
                {SDLK_D, nxs::KeyInputMap::AxisPlusX},
                {SDLK_Q, nxs::KeyInputMap::AxisMinusY},
                {SDLK_E, nxs::KeyInputMap::AxisPlusY},
            }
        };
        const nxs::KeyInputMap turnInput = {
            {
                {SDLK_LEFT, nxs::KeyInputMap::AxisPlusX},
                {SDLK_RIGHT, nxs::KeyInputMap::AxisMinusX},
                {SDLK_UP, nxs::KeyInputMap::AxisPlusY},
                {SDLK_DOWN, nxs::KeyInputMap::AxisMinusY},
            }
        };
        const nxs::MouseAxisMapping mouseInput = {
            nxs::MouseRecordState::Down,
            SDL_BUTTON_RIGHT,
            {1.0f, 1.0f},
        };

        auto inputManager = nxs::Engine::Instance().GetInputManager();
        inputManager->RegisterAxisInputMap("skybox_camera_move", movementInput);
        inputManager->RegisterAxisInputMap("skybox_camera_turn", turnInput);
        inputManager->RegisterMouseAxisInputMap("skybox_camera_mouse", mouseInput);

        m_cubeTextures = nxs::Array<TextureHandler>(s_cubeTextures.size(), nullptr);
        m_panoramaTextures = nxs::Array<TextureHandler>(s_panoramaTextures.size(), nullptr);
        SelectSkybox(false);
        return true;
    }

    void OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize) override
    {
        Application::OnResize(screenSize, actualSize);
        m_camera.width = FLOAT_CAST(screenSize.x);
        m_camera.height = FLOAT_CAST(screenSize.y);

        auto camera = PTR_CAST<nxs::Camera>(m_scene->FindNodeWithName("Camera"));
        if (camera)
        {
            camera->SetProjection(m_camera.fov, m_camera.width, m_camera.height, m_camera.nearZ, m_camera.farZ);
        }
    }

private:
    TextureHandler GetSkyboxTexture(const bool panorama)
    {
        auto& textureList = panorama ? m_panoramaTextures : m_cubeTextures;
        const auto index = panorama ? m_selectedPanorama : m_selectedCube;
        const auto loadFunc = panorama ? &Example_10::LoadPanorama : &Example_10::LoadCubemap;
        if (!textureList[index]) {
            textureList[index] = (this->*loadFunc)(index);
        }
        return textureList[index];
    }
    void SelectSkybox(const bool panorama)
    {
        m_showPanorama = panorama;
        const auto texture = GetSkyboxTexture(panorama);
        m_scene->SetSkybox(texture, panorama);
    }

    nxs::Ref<nxs::TextureProxy> LoadPanorama(int index)
    {
        const auto path = GetAssetPath(std::format("textures/skybox/Panorama/Panorama_{}-512x512.png", s_panoramaTextures[index]));
        nxs::TextureDescription desc;
        int channels = 0;
        stbi_set_flip_vertically_on_load_thread(1);
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load(path.c_str(), &desc.width, &desc.height, &channels, 4), &stbi_image_free);
        stbi_set_flip_vertically_on_load_thread(0);
        if (!pixels)
        {
            LOG_ERROR(LogTemp, std::format("Failed to load panorama: {}", path));
            return nullptr;
        }

        desc.colorSpace = nxs::TextureColorSpace::SRgb;
        desc.wrapModeS = nxs::TextureWrapMode::Repeat;
        desc.wrapModeT = nxs::TextureWrapMode::ClampToEdge;
        desc.numMips = 1;
        const auto size = desc.GetBufferSize();
        if (size > std::numeric_limits<uint32_t>::max())
        {
            LOG_ERROR(LogTemp, std::format("Panorama is too large to upload: {}", path));
            return nullptr;
        }

        auto texture = nxs::GetGpuResourceFactory()->CreateTextureProxy(desc);
        if (!texture)
        {
            LOG_ERROR(LogTemp, std::format("Failed to create panorama texture: {}", path));
            return nullptr;
        }
        texture->Bind();
        texture->LoadData(pixels.get(), static_cast<uint32_t>(size));
        texture->Unbind();
        return texture;
    }

    nxs::Ref<nxs::TextureProxy> LoadCubemap(int index)
    {
        static const nxs::Array<std::string> faceNames = {
            "px.png",
            "nx.png",
            "py.png",
            "ny.png",
            "pz.png",
            "nz.png",
        };
        const std::string basePath = std::format("textures/skybox/{0}_2k/{0}_cubemap_2k/", s_cubeTextures[index]);

        int width = 0;
        int height = 0;
        stbi_set_flip_vertically_on_load(0);

        const std::string firstPath = GetAssetPath(basePath + faceNames.front());
        int channels = 0;
        uint8_t* firstPixels = stbi_load(firstPath.c_str(), &width, &height, &channels, 3);
        if (!firstPixels)
        {
            LOG_ERROR(LogTemp, std::format("Failed to load skybox face: {}", firstPath));
            return nullptr;
        }
        stbi_image_free(firstPixels);

        auto cubemap = nxs::GetGpuResourceFactory()->CreateCubeTexture(width, height);
        if (!cubemap)
        {
            LOG_ERROR(LogTemp, "Failed to create skybox cubemap.");
            return nullptr;
        }

        cubemap->Bind();
        for (uint32_t i = 0; i < faceNames.size(); ++i)
        {
            const std::string path = GetAssetPath(basePath + faceNames[i]);
            uint8_t* pixels = stbi_load(path.c_str(), &width, &height, &channels, 3);
            if (!pixels)
            {
                LOG_ERROR(LogTemp, std::format("Failed to load skybox face: {}", path));
                cubemap->Unbind();
                return nullptr;
            }

            const uint32_t size = UINT_CAST(width) * UINT_CAST(height) * 3;
            cubemap->LoadData(CAST<nxs::TextureTarget>(i + 1), pixels, size);
            stbi_image_free(pixels);
        }

        cubemap->Unbind();
        return cubemap;
    }

    nxs::Ref<nxs::Scene> m_scene;
    nxs::Array<TextureHandler> m_cubeTextures;
    nxs::Array<TextureHandler> m_panoramaTextures;
    nxs::CameraComponent m_camera;
    bool m_showPanorama = false;
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    int m_selectedCube = 0;
    int m_selectedPanorama = 0;
};

int main()
{
    nxs::GraphicsConfig graphicsConfig {
        nxs::GraphicsAPI::OpenGL,
        1960,
        1080,
        true,
    };
    return nxs::RunApplication<Example_10>({
        "Example 10 - Skybox",
        graphicsConfig,
        false,
    });
}
