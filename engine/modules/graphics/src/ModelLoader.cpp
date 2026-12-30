//
// Created by nutta on 8/18/2025.
//
#include "nexus/graphics/ModelLoader.h"
#include "nexus/graphics/GpuResourceFactory.h"
#include "nexus/task/TaskScheduler.h"

#include "nexus/container/Array.h"
#include "nexus/debug/LogDispatcher.h"
#include "nexus/memory/CopyBuffer.h"

#include "assimp/Importer.hpp"
#include "assimp/scene.h"
#include "assimp/postprocess.h"
#include "assimp/mesh.h"
#include "assimp/config.h"

#include <glm/vec3.hpp>
#include <glm/geometric.hpp>

#include <filesystem>
#include <future>
#include <queue>
#include <ranges>

#include "nexus/task/FutureWaitingTask.h"
#include "nexus/task/RepeatTask.h"
#include "nexus/resource/ResourceManager.h"

namespace nxs::detail
{
    const aiScene* ReadModelScene(Assimp::Importer& importer, const std::string& path)
    {
        // Models store flat meshes; retain the hierarchy to avoid pretransform mesh merging.
        importer.SetPropertyInteger(AI_CONFIG_PP_PTV_KEEP_HIERARCHY, 1);
        return importer.ReadFile(path,
            aiProcess_Triangulate |
            aiProcess_GenSmoothNormals |
            aiProcess_FlipUVs |
            aiProcess_CalcTangentSpace |
            aiProcess_JoinIdenticalVertices |
            aiProcess_RemoveRedundantMaterials |
            aiProcess_OptimizeMeshes |
            aiProcess_PreTransformVertices);
    }
}

USING_NAMESPACE_NXS;

DEFINE_LOG(ModelLoader);

namespace
{
    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec4 tangent;
        // TODO: Multiple texture coordinates
        glm::vec2 texCoords;
    };

    const std::map<aiTextureType, TextureType> s_textureTypeMap = {
        {aiTextureType_DIFFUSE, TextureType::Diffuse},
        {aiTextureType_NORMALS, TextureType::Normal},
        {aiTextureType_SPECULAR, TextureType::Specular},
        {aiTextureType_EMISSIVE, TextureType::Emissive},
        {aiTextureType_HEIGHT, TextureType::Depth},
        {aiTextureType_AMBIENT, TextureType::Ambient},
        {aiTextureType_OPACITY, TextureType::Opacity},
        {aiTextureType_AMBIENT_OCCLUSION, TextureType::Ambient},
        {aiTextureType_METALNESS, TextureType::Metalness},
        {aiTextureType_DIFFUSE_ROUGHNESS, TextureType::Roughness},
        {aiTextureType_LIGHTMAP, TextureType::LightMap},
    };

    uint32_t GetTextureColorSpaceVariant(const TextureType type)
    {
        return UINT_CAST(type == TextureType::Diffuse || type == TextureType::Emissive
            ? TextureColorSpace::SRgb
            : TextureColorSpace::Linear);
    }
}

/**
 * Asynchronously preload all the textures.
 * @param scene
 * @param manager
 * @param taskScheduler
 * @return A list of asynchronous resource loading results.
 */
static Array<Ref<IResourceLoader::LoadResult>> PreloadTextures(const aiScene& scene, const std::filesystem::path directory, ResourceManager* manager, TaskScheduler& taskScheduler)
{
    Array<Ref<IResourceLoader::LoadResult>> result;
    for (int i = 0; i < scene.mNumTextures; i++)
    {
        const aiTexture* texture = scene.mTextures[i];
        auto texturePath = directory / texture->mFilename.C_Str();
        auto loadResult = manager->GetResourceAsync(typeid(Texture), texturePath.string(), taskScheduler);

        if (loadResult) result.push_back(loadResult);
    }

    Array<aiTextureType> aiTextures = {};
    for (const auto aiTexture : s_textureTypeMap | std::views::keys)
    {
        aiTextures.push_back(aiTexture);
    }

    for (unsigned int i = 0; i < scene.mNumMaterials; i++)
    {
        const aiMaterial* material = scene.mMaterials[i];
        LOG_INFO(LogModelLoader, std::format("Loading texture: Material={}", material->GetName().C_Str()));
        for (const auto aiTexture : aiTextures)
        {
            const auto numTexture = material->GetTextureCount(aiTexture);
            for (unsigned int j = 0; j < numTexture; j++)
            {
                aiString path;
                material->GetTexture(aiTexture, j, &path);
                auto texturePath = directory / path.C_Str();
                const auto textureType = s_textureTypeMap.at(aiTexture);
                auto loadResult = manager->GetResourceAsync(
                    typeid(Texture),
                    texturePath.string(),
                    taskScheduler,
                    GetTextureColorSpaceVariant(textureType));

                if (loadResult) result.push_back(loadResult);
            }
        }
    }
    return result;
}

ModelLoader::ModelLoader(const Ref<ResourceManager>& resourceManager)
    : m_resourceManager(resourceManager)
{
    NXS_ASSERT(resourceManager);
}

Ref<Resource> ModelLoader::Load(const std::string &path, uint32_t id)
{
    Assimp::Importer importer;
    const aiScene* scene = detail::ReadModelScene(importer, path);

    // Check for errors
    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        LOG_ERROR(LogModelLoader, std::format("Failed to load model: {} Error: {}", path, importer.GetErrorString()));
        return nullptr;
    }

    LOG_DEBUG(LogModelLoader, std::format("Finished parsing model: {}", path));

    // Store the directory path of the model file for texture loading
    const auto directory = std::filesystem::path(path).parent_path();
    auto model = NewRef<Model>(path, id);

    // Process Assimp's root node recursively
    ProcessNode(model, scene->mRootNode, scene, directory);
    model->ComputeBounds();

    LOG_INFO(LogModelLoader, "Model loaded successfully!!");
    LOG_INFO(LogModelLoader, model->DumpStats());
    return model;
}

Ref<IResourceLoader::LoadResult> ModelLoader::LoadAsync(const std::string& path, uint32_t id, TaskScheduler& scheduler, Callback onFinishCallback)
{
    LOG_DEBUG(LogModelLoader, std::format("Beging loading model: {}", path));
    const auto directory = std::filesystem::path(path).parent_path();

    const auto result = NewRef<LoadResult>();
    result->path = path;
    result->status.store(LoadResult::Status::Loading);

    std::future<Ref<aiScene>> future = std::async(std::launch::async, [path, directory, result, resourceManager = m_resourceManager.get()]
    {
        if (!resourceManager)
        {
            result->error = std::format("Failed to load model from file: {}. Reason: Invalid resource manager", path);
            result->status = LoadResult::Status::Failed;
            throw std::runtime_error(result->error);
        }

        LOG_DEBUG(LogModelLoader, std::format("Parsing resource file: {}...", path));
        Assimp::Importer importer;
        detail::ReadModelScene(importer, path);
        auto scene = NewRef<aiScene>();
        scene.reset(importer.GetOrphanedScene());

        if (!scene)
        {
            result->error = std::format("Failed to load model from file: {}.", path);
            result->status.store(LoadResult::Status::Failed);
            throw std::runtime_error(result->error);
        }

        return scene;
    });
    const auto waitingTask = NewRef<FutureWaitingTask<Ref<aiScene>>>(std::move(future), [this, onFinishCallback, path, directory, id, result, &scheduler](Ref<aiScene> scene)
    {
        if (!scene)
        {
            result->status.store(LoadResult::Status::Failed);
            onFinishCallback(nullptr);
            return;
        }
        // Store the directory path of the model file for texture loading
        const auto model = NewRef<Model>(path, id);

        // Kick off texture preloads on the scheduler thread and wait for them using scheduler tasks
        LOG_DEBUG(LogModelLoader, std::format("Loading textures..."));
        const auto preloaded = PreloadTextures(*scene, directory, m_resourceManager.get(), scheduler);

        if (preloaded.empty())
        {
            // No textures to wait for, proceed immediately
            ProcessNode(model, scene->mRootNode, scene.get(), directory);
            model->ComputeBounds();
            result->status.store(LoadResult::Status::Ready);
            result->resource = model;
            onFinishCallback(model);
            return;
        }

        // Create a shared check task that re-schedules itself until all textures are ready
        std::shared_ptr<RepeatTask> textureCheckingTask;
        textureCheckingTask = NewRef<RepeatTask>(-1, [preloaded, model, scene, directory, result, onFinishCallback, &scheduler, this]() mutable
        {
            bool allReady = true;
            for (const auto& lr : preloaded)
            {
                if (!lr) continue;
                if (lr->status.load() == IResourceLoader::LoadResult::Status::Invalid || lr->status.load() == IResourceLoader::LoadResult::Status::Failed)
                {
                    result->status.store(IResourceLoader::LoadResult::Status::Failed);
                    result->error = std::format("Failed to load model from file: {}. Reason: Texture loading error {}", result->path, lr->path);
                    onFinishCallback(nullptr);
                    return false;
                }
                if (lr->status.load() != IResourceLoader::LoadResult::Status::Ready)
                {
                    allReady = false;
                    break;
                }
            }
            if (!allReady) {
                return true;
            }

            // All textures ready — continue processing
            ProcessNode(model, scene->mRootNode, scene.get(), directory);
            model->ComputeBounds();
            result->status.store(IResourceLoader::LoadResult::Status::Ready);
            result->resource = model;
            onFinishCallback(model);
            return false;
        });

        scheduler.ScheduleTask(textureCheckingTask);
    }, [](const std::string& error)
    {
        LOG_ERROR(LogModelLoader, error);
    });
    scheduler.ScheduleTask(waitingTask);
    return result;
}

void ModelLoader::ProcessNode(const Ref<Model>& model, const aiNode* node, const aiScene* scene, std::filesystem::path directory)
{
    // Process all the node's meshes (if any)
    for (unsigned int i = 0; i < node->mNumMeshes; i++) {
        const aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
        ProcessMesh(model, mesh, scene, directory);
    }
    // Then do the same for its children
    for (unsigned int i = 0; i < node->mNumChildren; i++) {
        ProcessNode(model, node->mChildren[i], scene, directory);
    }
}

void ModelLoader::ProcessMesh(const Ref<Model>& model, const aiMesh* mesh, const aiScene* scene, const std::filesystem::path& directory) const
{
    const auto newMesh = NewRef<Mesh>(mesh->mName.C_Str());
    Array<Vertex> vertices;
    Array<uint32_t> indices;
    Ref<VertexBuffer> vertexBuffer;
    Ref<IndexBuffer> indexBuffer;
    IGpuResourceFactory* gpuFactory = GetGpuResourceFactory();
    vertexBuffer = gpuFactory->CreateVertexBuffer();
    indexBuffer = gpuFactory->CreateIndexBuffer();

    vertices.reserve(mesh->mNumVertices);
    indices.reserve(mesh->mNumFaces * 3);

    glm::vec3 minPoint(FLT_MAX);
    glm::vec3 maxPoint(-FLT_MAX);
    for (unsigned int i = 0; i < mesh->mNumVertices; i++)
    {
        Vertex vertex{};
        vertex.position.x = mesh->mVertices[i].x;
        vertex.position.y = mesh->mVertices[i].y;
        vertex.position.z = mesh->mVertices[i].z;
        minPoint = glm::min(minPoint, vertex.position);
        maxPoint = glm::max(maxPoint, vertex.position);

        if (mesh->HasNormals())
        {
            vertex.normal.x = mesh->mNormals[i].x;
            vertex.normal.y = mesh->mNormals[i].y;
            vertex.normal.z = mesh->mNormals[i].z;
        }

        if (mesh->HasTangentsAndBitangents())
        {
            vertex.tangent.x = mesh->mTangents[i].x;
            vertex.tangent.y = mesh->mTangents[i].y;
            vertex.tangent.z = mesh->mTangents[i].z;
            const glm::vec3 bitangent(
                mesh->mBitangents[i].x,
                mesh->mBitangents[i].y,
                mesh->mBitangents[i].z);
            vertex.tangent.w = glm::dot(
                glm::cross(vertex.normal, glm::vec3(vertex.tangent)),
                bitangent) < 0.0f ? -1.0f : 1.0f;
        }

        // TODO: Multiple texture coordinates
        if (mesh->mTextureCoords[0])
        {
            vertex.texCoords.x = mesh->mTextureCoords[0][i].x;
            vertex.texCoords.y = mesh->mTextureCoords[0][i].y;
        }
        vertices.emplace_back(vertex);
    }

    const glm::vec3 offset = vertices.empty() ? glm::vec3(0.0f) : (minPoint + maxPoint) * 0.5f;
    for (auto& vertex : vertices)
    {
        vertex.position -= offset;
    }

    auto vertexData = NewRef<CopyBuffer>();
    vertexData->Copy<Vertex>(vertices);

    vertexBuffer->Begin()
        .AddAttribute(VertexAttribute::VertexPosition3D)
        .AddAttribute(VertexAttribute::VertexNormal)
        .AddAttribute(VertexAttribute {
            VertexAttribute::Type::Tangent,
            DataType::Float,
            4})
        .AddAttribute(VertexAttribute::VertexTexCoord0)
        .SetUsage(BufferUsage::StaticDraw)
        .SetVertices(vertexData)
    .Build();
    newMesh->SetVertexBuffer(vertexBuffer);

    for (unsigned int i = 0; i < mesh->mNumFaces; i++)
    {
        const aiFace face = mesh->mFaces[i];
        for (unsigned int j = 0; j < face.mNumIndices; j++) {
            indices.emplace_back(face.mIndices[j]);
        }
    }

    auto indexData = NewRef<CopyBuffer>();
    indexData->Copy<uint32_t>(indices);

    indexBuffer->Begin()
        .SetIndices(indexData, FrontFace::CounterClockWise)
        .SetUsage(BufferUsage::StaticDraw)
        .SetDrawMode(DrawMode::Triangle)
    .Build();
    newMesh->SetIndexBuffer(indexBuffer);

    ProcessMaterial(newMesh, mesh, scene, directory, model->GetPath());

    model->AddMesh(newMesh, offset);
    LOG_DEBUG(LogModelLoader, std::format("Finished processing mesh: {}", mesh->mName.C_Str()));
}

// ReSharper disable once CppMemberFunctionMayBeStatic
void ModelLoader::ProcessMaterial(
    const Ref<Mesh>& newMesh,
    const aiMesh* mesh,
    const aiScene* scene,
    const std::filesystem::path& directory,
    const std::string& modelPath) const
{
    // A mesh has only one material. If an imported model uses multiple materials,
    // the importer splits up the mesh.
    const aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
    const std::string importedMaterialName = material->GetName().C_Str();
    const std::string materialName = std::format(
        "{}#material:{}:{}",
        modelPath,
        mesh->mMaterialIndex,
        importedMaterialName.empty() ? "unnamed" : importedMaterialName);

    if (m_resourceManager->IsExist(typeid(Material), materialName))
    {
        newMesh->SetMaterial(m_resourceManager->Get<Material>(materialName));
        return;
    }

    const Ref<Material> newMat = m_resourceManager->Create<Material>(materialName);
#define READ_BOOL_PROPERTY(key, property) \
    if (int32_t value; material->Get(key, value) == AI_SUCCESS) { \
        newMat->property = value; \
    }
#define READ_INT_PROPERTY(key, property) \
    if (int32_t value; material->Get(key, value) == AI_SUCCESS) { \
        newMat->property = value; \
    }
#define READ_FLOAT_PROPERTY(key, property) \
    if (float value; material->Get(key, value) == AI_SUCCESS) { \
        newMat->property = value; \
    }
#define READ_COLOR_PROPERTY(key, property) \
    if (aiColor3D color; material->Get(key, color) == AI_SUCCESS) { \
        newMat->property.r = color.r; newMat->property.g = color.g; newMat->property.b = color.b; \
    }
#define READ_ENUM_PROPERTY(key, property, enumType) \
    if (int32_t value; material->Get(key, value) == AI_SUCCESS) { \
        newMat->property = CAST<enumType>(value); \
    }

    READ_COLOR_PROPERTY(AI_MATKEY_COLOR_AMBIENT, ambient);
    READ_COLOR_PROPERTY(AI_MATKEY_COLOR_DIFFUSE, diffuse);
    READ_COLOR_PROPERTY(AI_MATKEY_COLOR_SPECULAR, specular);
    READ_COLOR_PROPERTY(AI_MATKEY_COLOR_EMISSIVE, emissive);
    READ_FLOAT_PROPERTY(AI_MATKEY_SHININESS, shininess);
    if (float value; material->Get(AI_MATKEY_METALLIC_FACTOR, value) == AI_SUCCESS)
    {
        newMat->metalness = value;
        newMat->shadingModel = MaterialShadingModel::MetallicRoughness;
    }
    if (float value; material->Get(AI_MATKEY_ROUGHNESS_FACTOR, value) == AI_SUCCESS)
    {
        newMat->roughness = value;
        newMat->shadingModel = MaterialShadingModel::MetallicRoughness;
    }
    READ_ENUM_PROPERTY(AI_MATKEY_BLEND_FUNC, blendMode, BlendMode);
    READ_BOOL_PROPERTY(AI_MATKEY_TWOSIDED, cull);
    READ_BOOL_PROPERTY(AI_MATKEY_ENABLE_WIREFRAME, wireframe);

#undef READ_BOOL_PROPERTY
#undef READ_INT_PROPERTY
#undef READ_FLOAT_PROPERTY
#undef READ_COLOR_PROPERTY
#undef READ_ENUM_PROPERTY

    ProcessTextures(newMat, material, directory);

    if (newMat->GetShader() == nullptr) {
        newMat->CreateDefaultShader(*m_resourceManager);
    }
    newMesh->SetMaterial(newMat);
}

// ReSharper disable once CppMemberFunctionMayBeStatic
void ModelLoader::ProcessTextures(const Ref<Material>& newMat, const aiMaterial* material, const std::filesystem::path& directory) const
{
    for (const auto& [aiType, textureType] : s_textureTypeMap)
    {
        const auto numTexture = material->GetTextureCount(aiType);
        for (int32_t i = 0; i < numTexture; ++i)
        {
            aiString path;
            material->GetTexture(aiType, i, &path);

            const std::string texturePath = (directory / path.C_Str()).string();
            if (const auto texture = m_resourceManager->Get<Texture>(texturePath, GetTextureColorSpaceVariant(textureType))) {
                newMat->AddTexture(texture, textureType);
            }
        }
    }
}
