#include "gtest/gtest.h"
#include "nexus/geom/Intersect.h"
#include "nexus/geom/Frustum.h"
#include "nexus/geom/Plane.h"
#include "nexus/geom/Box.h"
#include "nexus/geom/Sphere.h"
#include "nexus/geom/Ray.h"

USING_NAMESPACE_NXS;

static Frustum MakeColliderTestFrustum()
{
    Frustum frustum;
    frustum.planes[0] = Plane(glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0));
    frustum.planes[1] = Plane(glm::vec3(-1, 0, 0), glm::vec3(1, 0, 0));
    frustum.planes[2] = Plane(glm::vec3(0, 1, 0), glm::vec3(0, -1, 0));
    frustum.planes[3] = Plane(glm::vec3(0, -1, 0), glm::vec3(0, 1, 0));
    frustum.planes[4] = Plane(glm::vec3(0, 0, 1), glm::vec3(0, 0, -1));
    frustum.planes[5] = Plane(glm::vec3(0, 0, -1), glm::vec3(0, 0, 1));
    return frustum;
}

TEST(ColliderTest, PointInsideBoxIncludesBoundary)
{
    const Box box(glm::vec3(0.0f), glm::vec3(1.0f));

    EXPECT_TRUE(Geom::IsInside(glm::vec3(0.0f), box));
    EXPECT_TRUE(Geom::IsInside(glm::vec3(1.0f, -1.0f, 0.5f), box));
    EXPECT_FALSE(Geom::IsInside(glm::vec3(1.01f, 0.0f, 0.0f), box));
}

TEST(ColliderTest, PointInsideSphereIncludesBoundary)
{
    const Sphere sphere(glm::vec3(0.0f), 2.0f);

    EXPECT_TRUE(Geom::IsInside(glm::vec3(0.0f), sphere));
    EXPECT_TRUE(Geom::IsInside(glm::vec3(2.0f, 0.0f, 0.0f), sphere));
    EXPECT_FALSE(Geom::IsInside(glm::vec3(2.01f, 0.0f, 0.0f), sphere));
    EXPECT_FALSE(Geom::IsInside(glm::vec3(0.0f), Sphere(glm::vec3(0.0f), -1.0f)));
}

TEST(ColliderTest, SphereClosestPointHandlesInteriorExteriorAndCenterPoints)
{
    const Sphere sphere(glm::vec3(1.0f, 2.0f, 3.0f), 2.0f);

    EXPECT_EQ(sphere.GetClosetPoint(glm::vec3(7.0f, 2.0f, 3.0f)), glm::vec3(3.0f, 2.0f, 3.0f));
    EXPECT_EQ(sphere.GetClosetPoint(glm::vec3(1.0f, 3.0f, 3.0f)), glm::vec3(1.0f, 4.0f, 3.0f));
    EXPECT_EQ(sphere.GetClosetPoint(glm::vec3(3.0f, 2.0f, 3.0f)), glm::vec3(3.0f, 2.0f, 3.0f));
    EXPECT_EQ(sphere.GetClosetPoint(sphere.center), glm::vec3(3.0f, 2.0f, 3.0f));

    const glm::vec3 offAxis = sphere.GetClosetPoint(glm::vec3(4.0f, 6.0f, 3.0f));
    EXPECT_NEAR(offAxis.x, 2.2f, 1e-6f);
    EXPECT_NEAR(offAxis.y, 3.6f, 1e-6f);
    EXPECT_NEAR(offAxis.z, 3.0f, 1e-6f);
}

TEST(ColliderTest, PointInsideFrustumIncludesBoundary)
{
    const auto frustum = MakeColliderTestFrustum();

    EXPECT_TRUE(Geom::IsInside(glm::vec3(0.0f), frustum));
    EXPECT_TRUE(Geom::IsInside(glm::vec3(1.0f, 0.0f, 0.0f), frustum));
    EXPECT_FALSE(Geom::IsInside(glm::vec3(1.01f, 0.0f, 0.0f), frustum));
}

TEST(ColliderTest, BoxBoxIntersectionIncludesTouchingFaces)
{
    const Box boxA(glm::vec3(0.0f), glm::vec3(1.0f));

    EXPECT_TRUE(Geom::IsIntersect(boxA, Box(glm::vec3(2.0f, 0.0f, 0.0f), glm::vec3(1.0f))));
    EXPECT_TRUE(Geom::IsIntersect(boxA, Box(glm::vec3(1.5f, 0.0f, 0.0f), glm::vec3(1.0f))));
    EXPECT_FALSE(Geom::IsIntersect(boxA, Box(glm::vec3(2.01f, 0.0f, 0.0f), glm::vec3(1.0f))));
}

TEST(ColliderTest, BoxSphereIntersectionUsesClosestPoint)
{
    const Box box(glm::vec3(0.0f), glm::vec3(1.0f));

    EXPECT_TRUE(Geom::IsIntersect(box, Sphere(glm::vec3(1.5f, 0.0f, 0.0f), 0.5f)));
    EXPECT_TRUE(Geom::IsIntersect(box, Sphere(glm::vec3(1.3f, 1.3f, 0.0f), 0.5f)));
    EXPECT_FALSE(Geom::IsIntersect(box, Sphere(glm::vec3(1.4f, 1.4f, 0.0f), 0.5f)));
}

TEST(ColliderTest, BoxFrustumIntersectionHandlesInsideOutsideAndPartialOverlap)
{
    const auto frustum = MakeColliderTestFrustum();

    EXPECT_TRUE(Geom::IsIntersect(Box(glm::vec3(0.0f), glm::vec3(0.5f)), frustum));
    EXPECT_TRUE(Geom::IsIntersect(Box(glm::vec3(1.25f, 0.0f, 0.0f), glm::vec3(0.5f)), frustum));
    EXPECT_FALSE(Geom::IsIntersect(Box(glm::vec3(2.0f, 0.0f, 0.0f), glm::vec3(0.5f)), frustum));
    EXPECT_FALSE(Geom::IsIntersect(Box(glm::vec3(0.0f), glm::vec3(-0.5f)), frustum));
}

TEST(ColliderTest, SphereSphereIntersectionIncludesTangency)
{
    const Sphere sphereA(glm::vec3(0.0f), 1.0f);

    EXPECT_TRUE(Geom::IsIntersect(sphereA, Sphere(glm::vec3(2.0f, 0.0f, 0.0f), 1.0f)));
    EXPECT_TRUE(Geom::IsIntersect(sphereA, Sphere(glm::vec3(1.5f, 0.0f, 0.0f), 1.0f)));
    EXPECT_FALSE(Geom::IsIntersect(sphereA, Sphere(glm::vec3(2.01f, 0.0f, 0.0f), 1.0f)));
    EXPECT_FALSE(Geom::IsIntersect(sphereA, Sphere(glm::vec3(0.0f), -1.0f)));
}

TEST(ColliderTest, SphereFrustumIntersectionHandlesInsideOutsideAndTangency)
{
    const auto frustum = MakeColliderTestFrustum();

    EXPECT_TRUE(Geom::IsIntersect(Sphere(glm::vec3(0.0f), 0.5f), frustum));
    EXPECT_TRUE(Geom::IsIntersect(Sphere(glm::vec3(1.5f, 0.0f, 0.0f), 0.5f), frustum));
    EXPECT_FALSE(Geom::IsIntersect(Sphere(glm::vec3(1.51f, 0.0f, 0.0f), 0.5f), frustum));
    EXPECT_FALSE(Geom::IsIntersect(Sphere(glm::vec3(0.0f), 0.0f), frustum));
}

TEST(ColliderTest, RaySphereIntersectionReturnsNearestForwardHit)
{
    const Sphere sphere(glm::vec3(0.0f), 1.0f);
    Geom::IntersectResult result;

    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(-3.0f, 0.0f, 0.0f), glm::vec3(2.0f, 0.0f, 0.0f)),
        sphere,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 2.0f);
    EXPECT_EQ(result.points.size(), 1);
    EXPECT_EQ(result.points[0].point, glm::vec3(-1.0f, 0.0f, 0.0f));

    result = {};
    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
        sphere,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 1.0f);
}

TEST(ColliderTest, RayPlaneIntersectionReturnsNearestForwardHit)
{
    const Plane plane(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 2.0f, 0.0f));
    Geom::IntersectResult result;

    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(0.0f, 5.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        plane,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 3.0f);
    EXPECT_EQ(result.points[0].point, glm::vec3(0.0f, 2.0f, 0.0f));

    result = {};
    EXPECT_FALSE(Geom::IsIntersect(
        Ray(glm::vec3(0.0f, 5.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)),
        plane,
        &result));
}

TEST(ColliderTest, RayBoxIntersectionReturnsNearestForwardHit)
{
    const Box box(glm::vec3(0.0f), glm::vec3(1.0f));
    Geom::IntersectResult result;

    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(-3.0f, 0.0f, 0.0f), glm::vec3(2.0f, 0.0f, 0.0f)),
        box,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 2.0f);
    EXPECT_EQ(result.points.size(), 1);
    EXPECT_EQ(result.points[0].point, glm::vec3(-1.0f, 0.0f, 0.0f));
    EXPECT_EQ(result.points[0].normal, glm::vec3(-1.0f, 0.0f, 0.0f));

    result = {};
    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
        box,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 1.0f);

    EXPECT_FALSE(Geom::IsIntersect(
        Ray(glm::vec3(-3.0f, 2.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
        box));
}

TEST(ColliderTest, RayFrustumIntersectionReturnsNearestForwardHit)
{
    const auto frustum = MakeColliderTestFrustum();
    Geom::IntersectResult result;

    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(-3.0f, 0.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
        frustum,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 2.0f);
    EXPECT_EQ(result.points.size(), 1);
    EXPECT_EQ(result.points[0].point, glm::vec3(-1.0f, 0.0f, 0.0f));

    result = {};
    EXPECT_TRUE(Geom::IsIntersect(
        Ray(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
        frustum,
        &result));
    EXPECT_FLOAT_EQ(result.distance, 1.0f);

    EXPECT_FALSE(Geom::IsIntersect(
        Ray(glm::vec3(-3.0f, 2.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
        frustum));
}
