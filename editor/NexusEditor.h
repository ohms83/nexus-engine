//
// Created by nutta on 7/18/2025.
//

#pragma once

#include "nexus/Nexus.h"
#include "nexus/core/Identifier.h"

class NexusEditor final : public nxs::Application
{
    NXS_INHERIT(nxs::Application)
public:
    ~NexusEditor() override;

protected:
    bool Init_Internal() override;
    void InitModel();
    void OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize) override;
    void OnUpdate() override;

private:
    void ReleaseSelectedNode();
    void HighlightSelectedNode(nxs::Identifier id);

    //! Editor camera.
    nxs::Ref<nxs::Camera> m_camera;
    nxs::Ref<nxs::SceneGraphWidget> m_sceneGraphWidget;
    nxs::Ref<nxs::PropertyWindow> m_propertyWindow;
    glm::vec3 m_cameraMoveDir{};

    nxs::Identifier m_selectedNode{};
    sigslot::connection m_nodeSelectEvent;
};