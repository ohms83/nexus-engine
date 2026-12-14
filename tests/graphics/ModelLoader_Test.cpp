#include "gtest/gtest.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>

#include "nexus/graphics/ModelLoader.h"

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

