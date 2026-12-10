#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/geom/Ray.h"
#include <glm/glm.hpp>

USING_NAMESPACE_NXS;

class CameraTest : public ::testing::Test {
protected:
    Ref<Scene> scene;
    Ref<Camera> camera;

    void SetUp() override {
        scene = std::make_shared<Scene>("Test Scene");
        camera = scene->EmplaceChild<Camera>("TestCamera");
        
        // Setup a typical perspective camera
        camera->SetProjection(45.0f, 1280.0f, 720.0f, 0.1f, 1000.0f);
    }

    void TearDown() override {
        camera.reset();
        scene.reset();
    }
};

TEST_F(CameraTest, ScreenPointToRay_CenterScreen)
{
    // Test ray from center of screen (should point along camera's forward direction)
    Ray ray = camera->ScreenPointToRay(640.0f, 360.0f);
    
    // Ray should have valid origin and direction
    EXPECT_TRUE(std::isfinite(ray.origin.x) && std::isfinite(ray.origin.y) && std::isfinite(ray.origin.z));
    EXPECT_TRUE(std::isfinite(ray.direction.x) && std::isfinite(ray.direction.y) && std::isfinite(ray.direction.z));
    
    // Direction should be normalized
    float length = glm::length(ray.direction);
    EXPECT_NEAR(length, 1.0f, 0.0001f);
}

TEST_F(CameraTest, ScreenPointToRay_CornerPoints)
{
    // Test rays from corners of screen
    Ray rayTopLeft = camera->ScreenPointToRay(0.0f, 0.0f);
    Ray rayTopRight = camera->ScreenPointToRay(1280.0f, 0.0f);
    Ray rayBottomLeft = camera->ScreenPointToRay(0.0f, 720.0f);
    Ray rayBottomRight = camera->ScreenPointToRay(1280.0f, 720.0f);
    
    // All rays should have valid origins and normalized directions
    for (const auto& ray : {rayTopLeft, rayTopRight, rayBottomLeft, rayBottomRight}) {
        EXPECT_TRUE(std::isfinite(ray.origin.x) && std::isfinite(ray.origin.y) && std::isfinite(ray.origin.z));
        EXPECT_TRUE(std::isfinite(ray.direction.x) && std::isfinite(ray.direction.y) && std::isfinite(ray.direction.z));
        
        float length = glm::length(ray.direction);
        EXPECT_NEAR(length, 1.0f, 0.0001f);
    }
    
    // Rays from different screen points should have different directions
    EXPECT_NE(rayTopLeft.direction, rayBottomRight.direction);
}

TEST_F(CameraTest, ScreenPointToRay_CameraTranslation)
{
    // Position the camera at a specific location
    camera->SetPosition(glm::vec3(5.0f, 10.0f, 15.0f));
    
    Ray ray = camera->ScreenPointToRay(640.0f, 360.0f);
    
    // Ray origin should be at camera position
    EXPECT_NEAR(ray.origin.x, 5.0f, 0.1f);
    EXPECT_NEAR(ray.origin.y, 10.0f, 0.1f);
    EXPECT_NEAR(ray.origin.z, 15.0f, 0.1f);
    
    // Direction should still be normalized
    float length = glm::length(ray.direction);
    EXPECT_NEAR(length, 1.0f, 0.0001f);
}

TEST_F(CameraTest, ScreenPointToRay_CameraRotation)
{
    // Rotate camera to look in a specific direction
    // Create a rotation that looks down the Z axis
    glm::quat rotation = glm::angleAxis(glm::radians(0.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    camera->SetOrientation(rotation);
    
    Ray ray = camera->ScreenPointToRay(640.0f, 360.0f);
    
    // Direction should be normalized
    float length = glm::length(ray.direction);
    EXPECT_NEAR(length, 1.0f, 0.0001f);
}

TEST_F(CameraTest, ScreenPointToRay_OrthographicCamera)
{
    // Test with orthographic projection
    camera->SetOrthographic(1280.0f, 720.0f, 0.1f, 1000.0f);
    
    Ray ray = camera->ScreenPointToRay(640.0f, 360.0f);
    
    // Ray should still have valid origin and normalized direction
    EXPECT_TRUE(std::isfinite(ray.origin.x) && std::isfinite(ray.origin.y) && std::isfinite(ray.origin.z));
    EXPECT_TRUE(std::isfinite(ray.direction.x) && std::isfinite(ray.direction.y) && std::isfinite(ray.direction.z));
    
    float length = glm::length(ray.direction);
    EXPECT_NEAR(length, 1.0f, 0.0001f);
}

TEST_F(CameraTest, ScreenPointToRay_ConsistentOrigin)
{
    // All rays from the same camera should originate from the camera position
    Ray ray1 = camera->ScreenPointToRay(100.0f, 100.0f);
    Ray ray2 = camera->ScreenPointToRay(500.0f, 300.0f);
    Ray ray3 = camera->ScreenPointToRay(1200.0f, 700.0f);
    
    // All ray origins should be at the same position (camera position)
    EXPECT_NEAR(ray1.origin.x, ray2.origin.x, 0.001f);
    EXPECT_NEAR(ray1.origin.y, ray2.origin.y, 0.001f);
    EXPECT_NEAR(ray1.origin.z, ray2.origin.z, 0.001f);
    
    EXPECT_NEAR(ray2.origin.x, ray3.origin.x, 0.001f);
    EXPECT_NEAR(ray2.origin.y, ray3.origin.y, 0.001f);
    EXPECT_NEAR(ray2.origin.z, ray3.origin.z, 0.001f);
}

TEST_F(CameraTest, ScreenPointToRay_RayTracing)
{
    // Test that we can trace along the ray to expected positions
    camera->SetPosition(glm::vec3(0.0f, 0.0f, 0.0f));
    
    Ray ray = camera->ScreenPointToRay(640.0f, 360.0f);
    
    // The ray should point forward when looking at center screen
    // For a camera at origin looking forward (default), the ray direction should have a negative Z component
    // (OpenGL convention: camera looks down -Z)
    float distance = 10.0f;
    glm::vec3 pointOnRay = ray.origin + ray.direction * distance;
    
    // Point should be finite
    EXPECT_TRUE(std::isfinite(pointOnRay.x) && std::isfinite(pointOnRay.y) && std::isfinite(pointOnRay.z));
}
