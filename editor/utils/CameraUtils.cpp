#include "CameraUtils.h"
#include "../script/CameraController.h"
#include "../script/AdaptiveExposure.h"
#include "../script/PickAndSelect.h"

using namespace nxs;
using namespace nxs::editor;

Ref<Camera> CameraUtils::InitCamera(Scene& scene, const std::string& name)
{
    auto camera = scene.EmplaceChild<nxs::Camera>(name);
    camera->SetPosition({0, 50, 0});
    camera->LookAt({0, 50, -10}, {0, 1, 0});
    camera->Properties().farZ = 10000.f;

    camera->AddScript(NewRef<CameraController>());
    camera->AddScript(NewRef<AdaptiveExposure>());
    camera->AddScript(NewRef<PickAndSelect>());
    return camera;
}