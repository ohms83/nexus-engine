#include "nexus/scene/script/CameraController.h"
#include "nexus/scene/component/TransformComponent.h"

using namespace nxs::editor;
using namespace nxs;

static const std::string s_MovementAxis = "movement";
static const std::string s_CameraTurnAxis = "camera_turn";

void CameraController::AcceptReflector(IReflector& reflector)
{
    // reflector.SetMarker("Camera Controller");
    Base::AcceptReflector(reflector);

    reflector.VisitFloat("Move Speed", moveSpeed);
    reflector.VisitFloat("Turn Speed", turnSpeed);

    reflector.SetReadOnlyFlag(true);
    reflector.VisitVec3("Move Vec", m_moveVec);
    reflector.VisitVec3("Turn Vec", m_turnVec);
    reflector.VisitFloat("Pitch Angle", m_pitchAngle);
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

void CameraController::OnBegin()
{
    auto camera = PTR_CAST<Camera>(GetOwner());
    NXS_ASSERT(camera);

    auto inputManager = nxs::Engine::Instance().GetInputManager();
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
            {SDLK_RIGHT, nxs::KeyInputMap::AxisMinusX},
            {SDLK_LEFT, nxs::KeyInputMap::AxisPlusX},
            {SDLK_UP, nxs::KeyInputMap::AxisPlusY},
            {SDLK_DOWN, nxs::KeyInputMap::AxisMinusY},
        }
    };
    nxs::MouseAxisMapping cameraTurnMouseInput = {
        true,
        SDL_BUTTON_RIGHT,
        {0.25f, 0.25f}
    };
    inputManager->RegisterAxisInputMap(s_MovementAxis, cameraMovementKeyInput);
    inputManager->RegisterAxisInputMap(s_CameraTurnAxis, cameraTurnKeyInput);
    inputManager->RegisterMouseAxisInputMap(s_CameraTurnAxis, cameraTurnMouseInput);

    m_pitchAngle = glm::degrees(glm::asin(glm::clamp(camera->Forward().y, -1.0f, 1.0f)));
}

void CameraController::OnUpdate(float dt)
{
    auto camera = PTR_CAST<Camera>(GetOwner());
    const auto inputManager = nxs::Engine::Instance().GetInputManager();

    glm::vec3 turnVec = inputManager->GetAxisValue(s_CameraTurnAxis);
    const glm::vec2 mouseTurnVec = inputManager->GetMouseAxisValue(s_CameraTurnAxis);
    m_turnVec = nxs::Vector::SafeNormalize(turnVec);
    
    auto& transform = *camera->GetComponent<nxs::TransformComponent>();
    const float yawDelta = (m_turnVec.x * turnSpeed * dt) + mouseTurnVec.x;

    const float desiredPitch = glm::clamp(
        m_pitchAngle + (m_turnVec.y * turnSpeed * dt) + mouseTurnVec.y,
        -89.0f,
        89.0f);
    const float pitchDelta = desiredPitch - m_pitchAngle;
    m_pitchAngle = desiredPitch;

    if (yawDelta != 0.0f || pitchDelta != 0.0f)
    {
        const glm::quat yaw = glm::angleAxis(glm::radians(yawDelta), glm::vec3 {0.0f, 1.0f, 0.0f});
        const glm::quat pitch = glm::angleAxis(glm::radians(pitchDelta), glm::vec3 {1.0f, 0.0f, 0.0f});
        transform.SetQuaternion(yaw * transform.GetQuaternion() * pitch);
    }

    m_moveVec = nxs::Vector::SafeNormalize(camera->GetOrientation() * inputManager->GetAxisValue(s_MovementAxis));
    transform.Translate(m_moveVec * moveSpeed * dt);
}