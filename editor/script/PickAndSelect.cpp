#include "PickAndSelect.h"

#include "nexus/core/Identifier.h"
#include "nexus/pattern/MessageBus.h"
#include "nexus/editor/EditorEvent.h"

USING_NAMESPACE_NXS;

DEFINE_LOG(PickAndSelect);

PickAndSelect::PickAndSelect()
{
    m_sceneManager = Engine::Instance().GetSceneManager();
    m_inputManager = Engine::Instance().GetInputManager();
}

PickAndSelect::PickAndSelect(Ref<SceneManager> sceneManager, Ref<InputManager> inputManager)
    : m_sceneManager(sceneManager)
    , m_inputManager(inputManager)
{
}

void PickAndSelect::OnEnable()
{
    auto inputManager = m_inputManager.lock();
    if (!inputManager) return;

    m_inputEvent = inputManager->mouseDownEventCallback.connect([&](const int32_t key, float x, float y) {
        m_mouseDown = true;
        m_mouseMove = false;
    });

    m_inputEvent = inputManager->mouseMotionEventCallback.connect([&](float x, float y) {
        m_mouseMove = true;
    });

    m_inputEvent = inputManager->mouseUpEventCallback.connect([&](const int32_t key, float x, float y) {
        if (key == 1) {
            OnLeftMouseUp(x, y);
            return;
        }
        if (key == 3) {
            OnRightMouseUp(x, y);
            return;
        }

        m_mouseDown = false;
        m_mouseMove = false;
    });
}

void PickAndSelect::OnDisable()
{
    m_inputEvent.disconnect();
}

void PickAndSelect::OnUpdate(float dt)
{

}

void PickAndSelect::OnLeftMouseUp(float x, float y)
{
    if (m_mouseMove) return;

    auto sceneManager = m_sceneManager.lock();
    if (!sceneManager) return;

    auto scene = sceneManager->GetCurrentScene();
    if (!scene) return;

    auto camera = CAST<Camera*>(ISceneView::GetMainView());
    if (!camera) return;
    
    Ray ray = camera->ScreenPointToRay(x, y);
    auto results = scene->Pick(ray);
    if (!results.empty())
    {
        SceneNode* closetNode = nullptr;
        float closetDist = std::numeric_limits<float>::max();
        for (const auto node : results)
        {
            if (!node) continue;

            if (!closetNode) {
                closetNode = node;
                continue;
            }

            Geom::IntersectResult intersect {};
            (void)Geom::IsIntersect(ray, node->GetBoundingBox(), &intersect);

            for (const auto& intPoint : intersect.points)
            {
                if (auto dist = glm::distance(intPoint.point, ray.origin); dist < closetDist)
                {
                    closetDist = dist;
                    closetNode = node;
                }
            }
        }

        auto& msgBus = MessageBus<std::string_view, nxs::Identifier>::Instance();
        msgBus.Dispatch(editor::PickNodeEvent, closetNode->GetId());
    }
}

void PickAndSelect::OnRightMouseUp(float x, float y)
{
    if (m_mouseMove) return;

    auto& msgBus = MessageBus<std::string_view, nxs::Identifier>::Instance();
    // Release the currently selected node.
    msgBus.Dispatch(editor::PickNodeEvent, Identifier{});
}
