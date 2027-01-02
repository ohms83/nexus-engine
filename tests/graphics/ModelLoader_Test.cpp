#include "gtest/gtest.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <SDL3/SDL.h>

#include "nexus/graphics/ModelLoader.h"
#include "nexus/resource/ResourceManager.h"
#include "nexus/scene/ModelNode.h"
#include "nexus/scene/component/MeshComponent.h"
#include "nexus/task/TaskScheduler.h"

#include <chrono>
#include <functional>
#include <thread>

TEST(ModelLoaderTest, BakesNestedTransformsAndPreservesMeshInstances)
{
    Assimp::Importer importer;
    const auto* scene = nxs::detail::ReadModelScene(importer, TEST_DATA_FOLDER "/transformed-instances.gltf");
    ASSERT_NE(scene, nullptr) << importer.GetErrorString();

    const auto* first = scene->mRootNode->FindNode("first");
    const auto* mirrored = scene->mRootNode->FindNode("mirrored");
    ASSERT_NE(first, nullptr);
    ASSERT_NE(mirrored, nullptr);
    ASSERT_EQ(first->mNumMeshes, 1u);
    ASSERT_EQ(mirrored->mNumMeshes, 1u);
    ASSERT_NE(first->mMeshes[0], mirrored->mMeshes[0]);

    const auto* mesh = scene->mMeshes[first->mMeshes[0]];
    ASSERT_EQ(mesh->mNumVertices, 3u);
    EXPECT_NEAR(mesh->mVertices[0].x, 3.0f, 1e-5f);
    EXPECT_NEAR(mesh->mVertices[0].y, 4.0f, 1e-5f);
    EXPECT_NEAR(mesh->mVertices[0].z, 7.0f, 1e-5f);
    EXPECT_NEAR(mesh->mVertices[1].x, 5.0f, 1e-5f);
    EXPECT_NEAR(mesh->mVertices[2].z, 8.0f, 1e-5f);
    EXPECT_NEAR(mesh->mNormals[0].x, 0.0f, 1e-5f);
    EXPECT_NEAR(mesh->mNormals[0].y, -1.0f, 1e-5f);
    EXPECT_NEAR(mesh->mNormals[0].z, 0.0f, 1e-5f);

    const auto* reflected = scene->mMeshes[mirrored->mMeshes[0]];
    EXPECT_NEAR(reflected->mVertices[0].x, -2.0f, 1e-5f);
    EXPECT_NEAR(reflected->mVertices[1].x, -3.0f, 1e-5f);
    ASSERT_EQ(reflected->mNumFaces, 1u);
    ASSERT_EQ(reflected->mFaces[0].mNumIndices, 3u);
    EXPECT_EQ(reflected->mFaces[0].mIndices[0], mesh->mFaces[0].mIndices[2]);
    EXPECT_EQ(reflected->mFaces[0].mIndices[2], mesh->mFaces[0].mIndices[0]);
}

TEST(ModelLoaderTest, CentersMeshesWithoutMovingTheirGeometry)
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
        SDL_CreateWindow("Model loader test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN),
        SDL_DestroyWindow);
    if (!window) GTEST_SKIP() << "OpenGL window unavailable: " << SDL_GetError();
    const auto probe = SDL_GL_CreateContext(window.get());
    if (!probe) GTEST_SKIP() << "OpenGL 4.6 unavailable: " << SDL_GetError();
    int majorVersion = 0;
    int minorVersion = 0;
    if (!SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &majorVersion) ||
        !SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &minorVersion))
    {
        SDL_GL_DestroyContext(probe);
        GTEST_SKIP() << "Could not query the OpenGL context version: " << SDL_GetError();
    }
    SDL_GL_DestroyContext(probe);
    if (majorVersion < 4 || (majorVersion == 4 && minorVersion < 6))
        GTEST_SKIP() << "OpenGL 4.6 unavailable; actual version: " << majorVersion << "." << minorVersion;

    nxs::GraphicsConfig config;
    config.api = nxs::GraphicsAPI::OpenGL;
    config.screenWidth = config.screenHeight = 64;
    const auto rendering = nxs::RenderingInterface::Create(window.get(), config);
    ASSERT_NE(rendering, nullptr);

    const std::string path = TEST_DATA_FOLDER "/transformed-instances.gltf";
    Assimp::Importer importer;
    const auto* imported = nxs::detail::ReadModelScene(importer, path);
    ASSERT_NE(imported, nullptr) << importer.GetErrorString();

    std::vector<const aiMesh*> sourceMeshes;
    std::function<void(const aiNode*)> collect = [&](const aiNode* node)
    {
        for (unsigned int i = 0; i < node->mNumMeshes; ++i)
            sourceMeshes.push_back(imported->mMeshes[node->mMeshes[i]]);
        for (unsigned int i = 0; i < node->mNumChildren; ++i)
            collect(node->mChildren[i]);
    };
    collect(imported->mRootNode);
    ASSERT_EQ(sourceMeshes.size(), 2u);

    auto resources = nxs::NewRef<nxs::ResourceManager>();
    for (const auto* mesh : sourceMeshes)
    {
        const auto* material = imported->mMaterials[mesh->mMaterialIndex];
        const std::string name = material->GetName().C_Str();
        const auto materialPath = std::format("{}#material:{}:{}",
            path, mesh->mMaterialIndex, name.empty() ? "unnamed" : name);
        if (!resources->IsExist(typeid(nxs::Material), materialPath))
            ASSERT_NE(resources->Create<nxs::Material>(materialPath), nullptr);
    }

    nxs::ModelLoader loader(resources);
    const auto model = PTR_CAST<nxs::Model>(loader.Load(path, 1));
    ASSERT_NE(model, nullptr);
    ASSERT_EQ(model->GetMeshes().size(), sourceMeshes.size());

    auto registry = nxs::NewRef<entt::registry>();
    auto parent = nxs::NewRef<nxs::SceneNode>(registry, "parent");
    parent->SetPosition({10.0f, -3.0f, 2.0f});
    parent->SetOrientation(glm::quat(glm::radians(glm::vec3(15.0f, 35.0f, -10.0f))));
    parent->SetScale({2.0f, 3.0f, 4.0f});
    const auto modelNode = parent->EmplaceChild<nxs::ModelNode>("model");
    modelNode->SetModel(model);
    nxs::SceneNode::ChildList children;
    modelNode->GetAllChildren(children);
    ASSERT_EQ(children.size(), sourceMeshes.size());

    nxs::Box expectedBounds;
    for (size_t i = 0; i < sourceMeshes.size(); ++i)
    {
        const auto* source = sourceMeshes[i];
        const auto& mesh = model->GetMeshes()[i];
        const auto& offset = model->GetMeshOffset(i);
        const auto buffer = mesh->GetVertexBuffer();
        ASSERT_EQ(buffer->VertexCount(), source->mNumVertices);
        EXPECT_EQ(children[i]->GetPosition(), offset);
        EXPECT_EQ(children[i]->GetComponent<nxs::MeshComponent>()->GetMesh(), mesh);
        EXPECT_NEAR(glm::length(mesh->GetBox().center), 0.0f, 1e-5f);
        EXPECT_NEAR(glm::length(mesh->GetSphere().center), 0.0f, 1e-5f);
        EXPECT_NEAR(glm::length(children[i]->GetBoundingSphere().center -
            glm::vec3(parent->GetGlobalTransform() * glm::vec4(offset, 1.0f))), 0.0f, 1e-5f);

        for (size_t v = 0; v < source->mNumVertices; ++v)
        {
            const auto* data = buffer->GetData() + v * buffer->GetStride();
            const auto* position = R_CAST<const float*>(
                data + buffer->GetAttributeOffset(nxs::VertexAttribute::Type::Position));
            const auto* normal = R_CAST<const float*>(
                data + buffer->GetAttributeOffset(nxs::VertexAttribute::Type::Normal));
            const glm::vec3 local(position[0], position[1], position[2]);
            const glm::vec3 original(source->mVertices[v].x, source->mVertices[v].y, source->mVertices[v].z);
            EXPECT_NEAR(glm::length(local + offset - original), 0.0f, 1e-5f);
            EXPECT_NEAR(glm::length(glm::vec3(children[i]->GetGlobalTransform() * glm::vec4(local, 1.0f)) -
                glm::vec3(parent->GetGlobalTransform() * glm::vec4(original, 1.0f))), 0.0f, 1e-5f);
            EXPECT_NEAR(normal[0], source->mNormals[v].x, 1e-5f);
            EXPECT_NEAR(normal[1], source->mNormals[v].y, 1e-5f);
            EXPECT_NEAR(normal[2], source->mNormals[v].z, 1e-5f);
            expectedBounds.Expand(original);
        }
    }
    EXPECT_NEAR(glm::length(model->GetBoundingBox().center - expectedBounds.center), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::length(model->GetBoundingBox().extent - expectedBounds.extent), 0.0f, 1e-5f);
    model->ComputeBounds();
    EXPECT_NEAR(glm::length(model->GetBoundingBox().center - expectedBounds.center), 0.0f, 1e-5f);

    nxs::TaskScheduler scheduler;
    nxs::Ref<nxs::Resource> asyncResource;
    const auto result = loader.LoadAsync(path, 2, scheduler,
        [&](nxs::Ref<nxs::Resource> resource) { asyncResource = resource; });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (result->status.load() == nxs::IResourceLoader::LoadResult::Status::Loading &&
        std::chrono::steady_clock::now() < deadline)
    {
        nxs::TaskScheduler::TransferPendingTasks();
        nxs::TaskScheduler::Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(result->status.load(), nxs::IResourceLoader::LoadResult::Status::Ready) << result->error;
    const auto asyncModel = PTR_CAST<nxs::Model>(asyncResource);
    ASSERT_NE(asyncModel, nullptr);
    ASSERT_EQ(asyncModel->GetMeshes().size(), model->GetMeshes().size());
    EXPECT_NEAR(glm::length(asyncModel->GetBoundingBox().center - expectedBounds.center), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::length(asyncModel->GetBoundingBox().extent - expectedBounds.extent), 0.0f, 1e-5f);
    for (size_t i = 0; i < sourceMeshes.size(); ++i)
    {
        EXPECT_EQ(asyncModel->GetMeshOffset(i), model->GetMeshOffset(i));
        EXPECT_NEAR(glm::length(asyncModel->GetMeshes()[i]->GetBox().center), 0.0f, 1e-5f);
    }
}
