//
// Created by nutta on 6/23/2025.
//
#include "nexus/Nexus.h"
#include "nexus/container/Array.h"
#include "imgui.h"
#include <glm/gtc/type_ptr.hpp>

static const nxs::Array<std::string> modelPaths = {
    "meshes/apple/3DApple001_SQ-1K-PNG.obj",
    "meshes/armadillo/armadillo.obj",
    "meshes/bunny/stanford-bunny.obj",
    "meshes/cube/cube_textured.obj",
    "meshes/barrel/wine_barrel_01_4k.gltf",
};
static const nxs::Array<std::string> modelLabels = {
    "Apple",
    "Armadillo",
    "Bunny",
    "Crate",
    "Wine Barrel",
};
static const nxs::Array<glm::vec3> modelScales = {
    glm::vec3(3),
    glm::vec3(0.01),
    glm::vec3(3),
    glm::vec3(1),
    glm::vec3(1),
};

static const char* currentLabel = modelLabels[0].c_str();
static int selectedModel = 0;
static float scale = 1.0f;

class Example_05 final : public nxs::Application
{
public:
    ~Example_05() override = default;

    void OnRender(nxs::RenderSystem& rs) override
    {
        const auto inputManager = nxs::Engine::Instance().GetInputManager();
        const glm::vec2 euler = inputManager->GetAxisValue("model_rotate") * 90.f * GetDeltaTime();
        m_euler.x += euler.x;
        m_euler.y += euler.y;

        auto modelNode = PTR_CAST<nxs::SceneNode>(m_scene->FindNodeWithName("Model"));
        modelNode->SetOrientation(glm::quat(glm::radians(m_euler)));
        modelNode->SetScale(modelScales[selectedModel] * scale);
    }

    void DrawUI() override
    {
        ImGui::Begin("Menu");
        {
            ImGui::SeparatorText("Model");
            if (ImGui::BeginCombo("Select Model", currentLabel))
            {
                for (size_t n = 0; n < modelLabels.size(); n++)
                {
                    const bool isSelected = (selectedModel == n);
                    if (ImGui::Selectable(modelLabels[n].c_str(), isSelected) && !isSelected)
                    {
                        currentLabel = modelLabels[n].c_str();
                        selectedModel = n;

                        if (m_loadedModels[n]->status.load() == nxs::IResourceLoader::LoadResult::Status::Ready)
                        {
                            ChangeModel(n);
                        }
                    }

                    // Set the initial focus when the combo box is first opened
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            auto modelNode = m_scene->FindNodeWithName("Model");
            if (ImGui::SliderFloat("Scale", &scale, 1.0f, 5.0f))
            {
                modelNode->SetScale(modelScales[selectedModel] * scale);
            }
            auto meshComp = m_scene->FindNodeWithName("Model Mesh")->GetComponent<nxs::MeshComponent>();
            if (meshComp)
            {
                ImGui::Checkbox("Draw Sphere", &meshComp->showBoundingSphere);
                ImGui::Checkbox("Draw Box", &meshComp->showBoundingBox);
            }

            ImGui::SeparatorText("Lights");
            if (ImGui::TreeNode("Ambient"))
            {
                ImGui::ColorEdit3("Color", R_CAST<float*>(&m_ambient));
                ImGui::SliderFloat("AO Factor", &m_aoFactor, 0.0f, 1.0f);
                ImGui::TreePop();

                m_scene->Ambient() = m_ambient;
            }

            if (ImGui::TreeNode("Directional"))
            {
                auto& properties = m_directionalLight->Properties();
                auto& direction = m_directionalLight->Direction();
                ImGui::ColorEdit3("Color", R_CAST<float*>(&properties.color));
                ImGui::SliderFloat3("Direction", R_CAST<float*>(&direction), -10, 10);
                ImGui::TreePop();
            }

            ImGui::SeparatorText("Point Lights");
            auto drawLight = [&](int index) {
                if (ImGui::TreeNode(std::format("Light {}", index).c_str())) {
                    auto node = m_scene->FindNodeWithName(std::format("Point Light {}", index + 1));
                    NXS_ASSERT(node);

                    bool enable = node->IsActive();
                    if (ImGui::Checkbox("Enable", &enable)) {
                        node->Activate(enable);
                    }
                    
                    auto position = node->GetGlobalPosition();
                    if (ImGui::InputFloat3("Position", R_CAST<float*>(&position))) {
                        node->SetPosition(position);
                    }

                    ImGui::ColorEdit3("Color", R_CAST<float*>(&m_pointLights[index]->Properties().color));
                    ImGui::TreePop();
                }
            };
            drawLight(0);
            drawLight(1);
        }
        ImGui::End();
    }

protected:
    bool Init_Internal() override
    {
        auto& rs = GetRenderSystem();
        rs.GetRenderInterface()->SetClearColor(0x303030ff);

        const auto engine = nxs::Engine::Instance();
        m_modelLoader = nxs::NewPtr<nxs::ModelLoader>(
            engine.GetResourceManager()
        );

        m_scene = nxs::Engine::Instance().GetSceneManager()->EmplaceAndChange<nxs::Scene>("Main Scene");

        InitScene();
        InitLights();

        const nxs::KeyInputMap modelRotationInput = {
            {
                {SDLK_LEFT, nxs::KeyInputMap::AxisPlusY},
                {SDLK_RIGHT, nxs::KeyInputMap::AxisMinusY},
                {SDLK_UP, nxs::KeyInputMap::AxisPlusX},
                {SDLK_DOWN, nxs::KeyInputMap::AxisMinusX},
            }
        };

        auto inputManager = nxs::Engine::Instance().GetInputManager();
        inputManager->RegisterAxisInputMap("model_rotate", modelRotationInput);
        return true;
    }

    void OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize) override
    {
        Application::OnResize(screenSize, actualSize);
        m_camera.width = FLOAT_CAST(screenSize.x);
        m_camera.height = FLOAT_CAST(screenSize.y);

        auto camera = PTR_CAST<nxs::Camera>(m_scene->FindNodeWithName("Camera"));
        camera->SetProjection(m_camera.fov, m_camera.width, m_camera.height, m_camera.nearZ, m_camera.farZ);
    }

    void ChangeModel(const int index)
    {
        auto model = PTR_CAST<nxs::Model>(m_loadedModels[selectedModel]->resource);
        auto node = m_scene->FindNodeWithName("Model");
        auto meshNode = m_scene->FindNodeWithName("Model Mesh");
        auto meshComp = meshNode->GetComponent<nxs::MeshComponent>();
        auto mesh =  model->GetMeshes()[0];
        mesh->ComputeBounds();
        meshComp->SetMesh(mesh);
        meshComp->meshPath = model->GetPath();
        meshNode->SetPosition(model->GetMeshOffset(0));
        node->SetScale(modelScales[selectedModel] * scale);
    }

private:
    void InitScene()
    {
        auto camera = m_scene->EmplaceChild<nxs::Camera>("Camera");
        camera->SetPosition({0, 0, 5});
        camera->LookAt(glm::vec3(0), glm::vec3(0, 0, 0));

        for (int i = 0; i < modelPaths.size(); i++)
        {
            // Preload models
            m_loadedModels.emplace_back(LoadModel(i));
        }

        auto taskScheduler = nxs::Engine::Instance().GetTaskScheduler();
        taskScheduler->ScheduleTask(nxs::NewRef<nxs::RepeatTask>(-1, [this]() -> bool
        {
            for (const auto & loadedModel : m_loadedModels)
            {
                if (loadedModel->status.load() != nxs::IResourceLoader::LoadResult::Status::Ready) return true;
            }

            ChangeModel(0);
            return false;
        }), nxs::TaskScheduler::UpdatePhase::Update);

        auto node = m_scene->EmplaceChild<nxs::SceneNode>("Model");
        node->EmplaceChild<nxs::SceneNode>("Model Mesh")->AddComponent<nxs::MeshComponent>();
        node->SetScale(modelScales[0]);
    }

    MAYBE_UNUSED nxs::Ref<nxs::IResourceLoader::LoadResult> LoadModel(const int index)
    {
        const auto taskScheduler = nxs::Engine::Instance().GetTaskScheduler();
        const auto assetPath = GetAssetPath(modelPaths[index]);
        auto result = m_modelLoader->LoadAsync(assetPath, index, *taskScheduler, [this](nxs::Ref<nxs::Resource> model) {});

        taskScheduler->ScheduleTask(nxs::NewRef<nxs::RepeatTask>(-1, [result]() -> bool
        {
            if (result->status.load() == nxs::IResourceLoader::LoadResult::Status::Ready)
            {
                LOG_INFO(LogTemp, std::format("Finished loading {}", result->path));
                return false;
            }
            return true;
        }));
        return result;
    }

    void InitLights()
    {
        m_scene->Ambient() = {0.5f, 0.5f, 0.5f};

        {
            auto light = m_scene->EmplaceChild<nxs::DirectionalLight>("Direct Light 1");
            light->Properties().color =  {0.5f, 0.5f, 0.5f};
            light->Direction() = {10, -10, 0};
            m_directionalLight = light;
        }
        {
            auto light = m_scene->EmplaceChild<nxs::PointLight>("Point Light 1");
            light->SetPosition({5, 0, 0});
            light->PointLightProperties().constant = 0.01f;
            
            auto& properties = light->Properties();
            properties.color = {1, 0, 0};
            properties.cutoffRange = 100.f;

            m_pointLights[0] = light;
        }
        {
            auto light = m_scene->EmplaceChild<nxs::PointLight>("Point Light 2");
            light->SetPosition({-5, 0, 0});
            light->PointLightProperties().constant = 0.01f;
            
            auto& properties = light->Properties();
            properties.color = {0, 1, 0};
            properties.cutoffRange = 100.f;

            m_pointLights[1] = light;
        }
    }

protected:
    nxs::Ref<nxs::Scene> m_scene;
    nxs::CameraComponent m_camera;
    nxs::Ref<nxs::PointLight> m_pointLights[2] {};
    nxs::Ref<nxs::DirectionalLight> m_directionalLight;
    nxs::Color3F m_ambient {0.1, 0.1, 0.1};
    glm::vec3 m_euler {};
    glm::vec3 m_cameraPos {0, 5, 5};
    nxs::Ptr<nxs::ModelLoader> m_modelLoader;
    nxs::Array<nxs::Ref<nxs::IResourceLoader::LoadResult>> m_loadedModels;
    float m_aoFactor = 1;
};


int main()
{
    constexpr auto vsync = true;
    constexpr auto fullscreen = false;
    nxs::GraphicsConfig graphicsConfig {
        nxs::GraphicsAPI::OpenGL,
        1280, 960,
        vsync,
    };
    return nxs::RunApplication<Example_05>({
        "Example 05 - Model Loading",
        graphicsConfig,
        fullscreen,
        true,
        // editMode
        true,
        // maximize
        true,
    });
}
