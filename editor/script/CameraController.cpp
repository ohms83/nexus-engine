#include "CameraController.h"
#include "nexus/scene/component/TransformComponent.h"

using namespace nxs::editor;
using namespace nxs;

static const std::string s_MovementAxis = "movement";
static const std::string s_CameraTurnAxis = "camera_turn";

void CameraController::AcceptReflector(IReflector& reflector)
{
    reflector.SetMarker("Camera Controller");
    reflector.VisitFloat("Move Speed", moveSpeed);
    reflector.VisitFloat("Turn Speed", turnSpeed);

    reflector.SetReadOnlyFlag(true);
    reflector.VisitVec3("Move Vec", m_moveVec);
    reflector.VisitVec3("Turn Vec", m_turnVec);
    reflector.SetReadOnlyFlag(false);
}


MAYBE_UNUSED VariantData CameraController::Serialize() const
{
    VariantData data;
    data["move_speed"] = moveSpeed;
    data["turn_speed"] = turnSpeed;
    return data;
}
MAYBE_UNUSED bool CameraController::Deserialize(const VariantData& data)
{
    moveSpeed = data["move_speed"].GetFloat();
    turnSpeed = data["turn_speed"].GetFloat();
    return true;
}

void CameraController::Begin()
{
    auto camera = PTR_CAST<Camera>(GetOwner());
    NXS_ASSERT(camera);

    auto& inputManager = nxs::InputManager::Instance();
    nxs::KeyInputMap cameraMovementKeyInput = {
        {
            {SDLK_W, nxs::KeyInputMap::AxisMinusZ},
            {SDLK_S, nxs::KeyInputMap::AxisPlusZ},
            {SDLK_A, nxs::KeyInputMap::AxisMinusX},
            {SDLK_D, nxs::KeyInputMap::AxisPlusX},
            {SDLK_Q, nxs::KeyInputMap::AxisMinusY},
            {SDLK_E, nxs::KeyInputMap::AxisPlusY},
        }
    };
    nxs::KeyInputMap cameraTurnKeyInput = {
        {
            {SDLK_LEFT, nxs::KeyInputMap::AxisPlusX},
            {SDLK_RIGHT, nxs::KeyInputMap::AxisMinusX},
            {SDLK_UP, nxs::KeyInputMap::AxisPlusY},
            {SDLK_DOWN, nxs::KeyInputMap::AxisMinusY},
        }
    };
    nxs::MouseAxisMapping cameraTurnMouseInput = {
        true,
        SDL_BUTTON_RIGHT,
        {5, 5}
    };
    inputManager.RegisterAxisInputMap(s_MovementAxis, cameraMovementKeyInput);
    inputManager.RegisterAxisInputMap(s_CameraTurnAxis, cameraTurnKeyInput);
    inputManager.RegisterMouseAxisInputMap(s_CameraTurnAxis, cameraTurnMouseInput);
}

void CameraController::OnUpdate(float dt)
{
    auto camera = PTR_CAST<Camera>(GetOwner());
    const auto& inputManager = nxs::InputManager::Instance();

    m_turnVec = nxs::Vector::SafeNormalize(inputManager.GetAxisValue(s_CameraTurnAxis));
    
    auto& transform = *camera->GetComponent<nxs::TransformComponent>();
    transform.Rotate(m_turnVec.x * turnSpeed * dt, glm::vec3 {0, 1, 0});
    transform.Rotate(m_turnVec.y * turnSpeed * dt, camera->Right());

    m_moveVec = nxs::Vector::SafeNormalize(camera->GetOrientation() * inputManager.GetAxisValue(s_MovementAxis));
    transform.Translate(m_moveVec * moveSpeed * dt);
}