//
// Created by nutta on 7/8/2025.
//

#include "nexus/scene/Camera.h"
#include "nexus/math/Matrix.h"
#include "nexus/geom/Sphere.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/SceneProfiler.h"
#include "nexus/scene/component/MeshComponent.h"

#include "tracy/Tracy.hpp"

DEFINE_LOG(Camera);

USING_NAMESPACE_NXS;

Camera::Camera(Ref<entt::registry>  registry, const std::string& name)
    : SceneNode(registry, name)
{
    AddComponent<CameraComponent>();
}

void Camera::SetProjection(const float fov, const float width, const float height, const float nearZ, const float farZ)
{
    auto& properties = Properties();
    properties.fov = fov;
    properties.width = width;
    properties.height = height;
    properties.nearZ = nearZ,
    properties.farZ = farZ;
    properties.projectionType = ProjectionType::Perspective;
    m_projMtx = glm::perspective(glm::radians(fov), float(width) / float(height), nearZ, farZ);
}

void Camera::SetOrthographic(const float width, const float height, const float nearZ, const float farZ)
{
    auto& properties = Properties();
    properties.width = width;
    properties.height = height;
    properties.nearZ = nearZ,
    properties.farZ = farZ;
    properties.projectionType = ProjectionType::Orthographic;
    m_projMtx = glm::ortho(-width/2, width/2, -height/2, height/2, nearZ, farZ);
}

glm::mat4 Camera::GetViewMatrix() const
{
    const auto viewOrientation = glm::inverse(GetGlobalOrientation());
    const auto viewPosition = viewOrientation * -GetGlobalPosition();
    auto viewMatrix = glm::mat4(viewOrientation);
    viewMatrix[3] = glm::vec4(viewPosition, 1.0f);
    return viewMatrix;
}

glm::mat4 Camera::GetViewProjectionMatrix() const
{
    return GetProjectionMatrix() * GetViewMatrix();
}

Ref<RenderTarget> Camera::GetRenderTarget() const
{
    return GetComponent<CameraComponent>()->target;
}

void Camera::SetRenderTarget(Ref<RenderTarget> renderTarget)
{
    GetComponent<CameraComponent>()->target = renderTarget;
}

ViewContext Camera::CreateViewContext(const Scene& scene) const
{
    ZoneScopedN("Camera_CreateViewContext");
    auto cameraComp = GetComponent<CameraComponent>();
    NXS_ASSERT(cameraComp);
    const auto& renderProfile = cameraComp->profile;
    ViewContext context {
        this,
        cameraComp->target.get(),
        renderProfile,
        GetGlobalPosition(),
        GetViewMatrix(),
        GetProjectionMatrix(),
        GetViewProjectionMatrix(),
        GetExposure()
    };
    Array<SceneNode*>& visibleNodes = context.visibleNodes;
    visibleNodes.clear();

    Frustum viewFrustum = GetViewFrustum(); // Ensure the view frustum is up to date

    auto partition = scene.GetPartition();
    if (partition)
    {
        ZoneNamedN(camera_query_partition_zone, "Camera_CullWithScenePartition", true);
        SceneProfiler::BeginQuery("Frustum Culling");

        HashSet<SceneNode*> queryResults;
        partition->Query(viewFrustum, queryResults);
        visibleNodes.reserve(queryResults.size());
        for (const auto& node : queryResults)
        {
            visibleNodes.push_back(node);
        }
        SceneProfiler::EndQuery();
        return context;
    }

    ZoneNamedN(camera_cull_scene_nodes_zone, "Camera_BruteForceCulling", true);
    SceneProfiler::BeginQuery("Frustum Culling (Brute)");

    const auto& registry = scene.GetRegistry();
    for (const auto view = registry->view<SceneNodeComponent, MeshComponent>(); const auto& [entity, node, meshComp] : view.each())
    {
        SceneNode* sceneNode = SceneNode::FindNode(node.id);
        if (!sceneNode) {
            LOG_ERROR(LogCamera, std::format("Camera::GetVisibleNodes: SceneNode with ID {} not found.", node.id.Value()));
            continue;
        }
        if (!sceneNode->IsActive()) continue;

        const auto& modelMtx = sceneNode->GetGlobalAffineTransform();
        if (auto mesh = meshComp.GetMesh(); mesh != nullptr)
        {
            const auto boundingSphere = mesh->GetSphere();
            const glm::vec3 pos = modelMtx * glm::vec4(boundingSphere.center, 1);
            const float maxScale = std::max({
                glm::length(modelMtx[0]), glm::length(modelMtx[1]), glm::length(modelMtx[2]) });
            const float scaledRadius = boundingSphere.radius * maxScale;
            const bool isVisible = viewFrustum.IsSphereInside(pos, scaledRadius);

            if (isVisible)
            {
                visibleNodes.push_back(sceneNode);
                continue;
            }
            SceneProfiler::RecordNodeCulled(*sceneNode);
        }
    }
    SceneProfiler::EndQuery();
    return context;
}

Frustum Camera::GetViewFrustum() const
{
    ZoneScopedN("Camera_GetViewFrustum");
    return Properties().GetViewFrustum(GetGlobalPosition(), GetGlobalOrientation());
}

void Camera::AcceptReflector(IReflector& reflector)
{
    bool valueChanged = false;
    auto connection = reflector.onValueChangedEvent.connect([&valueChanged](const std::string& name) {
        valueChanged = true;
    });

    SceneNode::AcceptReflector(reflector);

    auto& properties = Properties();
    if (valueChanged)
    {
        if (properties.projectionType == ProjectionType::Perspective)
        {
            SetProjection(properties.fov, properties.width, properties.height, properties.nearZ, properties.farZ);
        }
        else if (properties.projectionType == ProjectionType::Orthographic)
        {
            SetOrthographic(properties.width, properties.height, properties.nearZ, properties.farZ);
        }
    }
    reflector.onValueChangedEvent.disconnect(connection);
}

Ray Camera::ScreenPointToRay(float x, float y) const
{
    const auto& cameraProps = Properties();

    // Normalize screen coordinates to NDC space [-1, 1]
    float ndcX = (2.0f * x) / cameraProps.width - 1.0f;
    float ndcY = 1.0f - (2.0f * y) / cameraProps.height;

    // Create ray in clip space (near and far points on the ray)
    glm::vec4 rayNear = glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 rayFar = glm::vec4(ndcX, ndcY, 1.0f, 1.0f);

    // Transform from clip space to view space
    glm::mat4 invProj = glm::inverse(GetProjectionMatrix());
    glm::vec4 viewNear = invProj * rayNear;
    glm::vec4 viewFar = invProj * rayFar;

    // Normalize by w component
    viewNear /= viewNear.w;
    viewFar /= viewFar.w;

    // Transform from view space to world space
    glm::mat4 invView = glm::inverse(GetViewMatrix());
    glm::vec4 worldNear = invView * viewNear;
    glm::vec4 worldFar = invView * viewFar;
    
    // Create ray starting from camera position with direction toward far point
    // The ray origin should always be the camera's world position
    glm::vec3 rayOrigin = GetGlobalPosition();
    glm::vec3 rayDirection = glm::normalize(glm::vec3(worldFar - worldNear));

    return Ray(rayOrigin, rayDirection);
}
