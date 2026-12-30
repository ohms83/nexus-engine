#include "nexus/Nexus.h"
#include "nexus/graphics/GpuResourceFactory.h"
#include "nexus/scene/script/CameraController.h"

#include <imgui.h>
#include <stb_image.h>

#include <array>
#include <limits>

namespace
{
    constexpr std::array<const char*, 25> panoramaNames = {
        "Sky_01", "Sky_02", "Sky_03", "Sky_04", "Sky_05",
        "Sky_06", "Sky_07", "Sky_08", "Sky_09", "Sky_10",
        "Sky_11", "Sky_12", "Sky_13", "Sky_14", "Sky_15",
        "Sky_16", "Sky_17", "Sky_18", "Sky_19", "Sky_20",
        "Sky_21", "Sky_22", "Sky_23", "Sky_24", "Sky_25",
    };
}

class Example_13 final : public nxs::Application
{
public:
    void OnUpdate() override
    {
        if (m_modelDisplayed || !m_modelLoad ||
            m_modelLoad->status.load() != nxs::IResourceLoader::LoadResult::Status::Ready)
        {
            return;
        }

        const auto model = PTR_CAST<nxs::Model>(m_modelLoad->resource);
        if (!model || model->GetMeshes().empty())
        {
            m_modelError = std::format("Model {} has no meshes.", m_modelLoad->path);
            LOG_ERROR(LogTemp, m_modelError);
            m_modelDisplayed = true;
            return;
        }

        const auto& bounds = model->GetBoundingBox();
        m_modelNode->SetPosition({-bounds.center.x, -bounds.center.y + bounds.extent.y, -bounds.center.z});
        const auto& meshes = model->GetMeshes();
        for (size_t i = 0; i < meshes.size(); ++i)
        {
            const auto& mesh = meshes[i];
            auto child = m_modelNode->EmplaceChild<nxs::SceneNode>(mesh->GetName());
            child->SetPosition(model->GetMeshOffset(i));
            child->AddComponent<nxs::MeshComponent>()->SetMesh(mesh);
        }
        m_scene->RefreshPartition();
        m_modelDisplayed = true;
    }

    void DrawUI() override
    {
        ImGui::Begin("IBL");
        int selected = m_selectedPanorama;
        if (ImGui::Combo("Skybox", &selected, panoramaNames.data(), CAST<int>(panoramaNames.size())))
        {
            SelectSkybox(selected);
        }
        if (!m_skyboxError.empty())
        {
            ImGui::TextWrapped("%s", m_skyboxError.c_str());
        }
        if (m_modelLoad)
        {
            const auto status = m_modelLoad->status.load();
            if (status == nxs::IResourceLoader::LoadResult::Status::Loading)
            {
                ImGui::TextUnformatted("Loading model...");
            }
            else if (status == nxs::IResourceLoader::LoadResult::Status::Failed ||
                     status == nxs::IResourceLoader::LoadResult::Status::Invalid)
            {
                ImGui::TextWrapped("Model load failed: %s", m_modelLoad->error.c_str());
            }
        }
        if (!m_modelError.empty())
        {
            ImGui::TextWrapped("%s", m_modelError.c_str());
        }
        ImGui::End();
    }

protected:
    bool Init_Internal() override
    {
        const auto& engine = nxs::Engine::Instance();
        auto& sceneMgr = *engine.GetSceneManager();
        m_scene = sceneMgr.EmplaceAndChange<nxs::Scene>("IBL Scene");

        auto camera = m_scene->EmplaceChild<nxs::Camera>("Camera");
        camera->SetPosition({4.0f, 3.0f, 5.0f});
        camera->LookAt({0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
        camera->SetProjection(m_camera.fov, m_camera.width, m_camera.height, m_camera.nearZ, m_camera.farZ);

        auto controller = nxs::NewRef<nxs::CameraController>();
        controller->moveSpeed = 10;
        controller->turnSpeed = 50;
        camera->AddScript(controller);

        m_scene->Ambient() = {0.01f, 0.01f, 0.01f};
        auto light = m_scene->EmplaceChild<nxs::DirectionalLight>("Direct Light");
        light->Properties().color = {0.25f, 0.25f, 0.25f};
        light->Direction() = {2.0f, -3.0f, 2.0f};

        auto material = nxs::NewRef<nxs::Material>("Ground Material", 0);
        material->CreateDefaultShader(*engine.GetResourceManager());
        auto ground = m_scene->EmplaceChild<nxs::SceneNode>("Ground");
        ground->AddComponent<nxs::MeshComponent>()->SetMesh(nxs::PrimitiveMesh::CreatePlane(
            "Ground Plane", 10, 10, *nxs::GetGpuResourceFactory(), 1.0f, material));

        if (!SelectSkybox(0)) return false;

        m_modelNode = m_scene->EmplaceChild<nxs::SceneNode>("Damaged Helmet");
        m_modelLoader = nxs::NewPtr<nxs::ModelLoader>(engine.GetResourceManager());
        m_modelLoad = m_modelLoader->LoadAsync(
            GetAssetPath("meshes/DamagedHelmet/glTF/DamagedHelmet.gltf"),
            0, *engine.GetTaskScheduler(), [](nxs::Ref<nxs::Resource>) {});
        if (!m_modelLoad)
        {
            LOG_ERROR(LogTemp, "Failed to start loading the damaged helmet.");
            return false;
        }

        auto& menu = m_editor->GetMenu();
        menu.AddMenuItem("Window",
            nxs::NewRef<nxs::WidgetMenuItem> (
                0,
                "Scene Graph",
                "",
                "",
                nxs::NewRef<nxs::SceneGraphWidget>(sceneMgr),
                CAST<nxs::IWidgetOwner&>(*m_editor.get())
            )
        );

        menu.AddMenuItem("Window",
            nxs::NewRef<nxs::WidgetMenuItem> (
                0,
                "Property Window",
                "",
                "",
                nxs::NewRef<nxs::PropertyWindow>(sceneMgr),
                CAST<nxs::IWidgetOwner&>(*m_editor.get())
            )
        );

        return true;
    }

    void OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize) override
    {
        Application::OnResize(screenSize, actualSize);
        if (!m_scene || screenSize.x <= 0 || screenSize.y <= 0) return;

        m_camera.width = FLOAT_CAST(screenSize.x);
        m_camera.height = FLOAT_CAST(screenSize.y);
        auto camera = PTR_CAST<nxs::Camera>(m_scene->FindNodeWithName("Camera"));
        if (camera)
        {
            camera->SetProjection(m_camera.fov, m_camera.width, m_camera.height, m_camera.nearZ, m_camera.farZ);
        }
    }

private:
    bool SelectSkybox(int index)
    {
        auto& texture = m_panoramaTextures[index];
        if (!texture)
        {
            const auto path = GetAssetPath(std::format(
                "textures/skybox/Panorama/Panorama_{}-512x512.png", panoramaNames[index]));
            nxs::TextureDescription desc;
            int channels = 0;
            stbi_set_flip_vertically_on_load_thread(1);
            std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
                stbi_load(path.c_str(), &desc.width, &desc.height, &channels, 4), &stbi_image_free);
            stbi_set_flip_vertically_on_load_thread(0);
            if (!pixels)
            {
                m_skyboxError = std::format("Failed to load panorama: {}", path);
                LOG_ERROR(LogTemp, m_skyboxError);
                return false;
            }

            desc.colorSpace = nxs::TextureColorSpace::SRgb;
            desc.wrapModeS = nxs::TextureWrapMode::Repeat;
            desc.wrapModeT = nxs::TextureWrapMode::ClampToEdge;
            desc.numMips = 1;
            const auto size = desc.GetBufferSize();
            if (size > std::numeric_limits<uint32_t>::max())
            {
                m_skyboxError = std::format("Panorama is too large to upload: {}", path);
                LOG_ERROR(LogTemp, m_skyboxError);
                return false;
            }

            texture = nxs::GetGpuResourceFactory()->CreateTextureProxy(desc);
            if (!texture)
            {
                m_skyboxError = std::format("Failed to create panorama texture: {}", path);
                LOG_ERROR(LogTemp, m_skyboxError);
                return false;
            }
            texture->Bind();
            texture->LoadData(pixels.get(), static_cast<uint32_t>(size));
            texture->Unbind();
        }

        m_scene->SetSkybox(texture, true);
        m_selectedPanorama = index;
        m_skyboxError.clear();
        return true;
    }

    nxs::Ref<nxs::Scene> m_scene;
    nxs::Ref<nxs::SceneNode> m_modelNode;
    nxs::Ptr<nxs::ModelLoader> m_modelLoader;
    nxs::Ref<nxs::IResourceLoader::LoadResult> m_modelLoad;
    std::array<nxs::Ref<nxs::TextureProxy>, panoramaNames.size()> m_panoramaTextures;
    nxs::CameraComponent m_camera;
    std::string m_modelError;
    std::string m_skyboxError;
    int m_selectedPanorama = 0;
    bool m_modelDisplayed = false;
};

int main()
{
    nxs::GraphicsConfig graphicsConfig {
        nxs::GraphicsAPI::OpenGL,
        1920, 1080,
        false,
    };
    return nxs::RunApplication<Example_13>({
        "Example 13 - IBL",
        graphicsConfig,
        false,
        true,
    });
}
