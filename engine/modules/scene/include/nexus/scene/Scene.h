#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/core/Color.h"
#include "nexus/debug/LogDispatcher.h"

#include "SceneNode.h"
#include "ScenePartition.h"
#include "renderer/SceneRenderer.h"
#include "component/LightComponent.h"

DECLARE_LOG_EXTERN(Scene);

NXS_NAMESPACE
{
    class RenderSystem;
    class TaskScheduler;
    class TextureProxy;

    class Scene : public SceneNode
    {
    public:
        IMPLEMENT_REFLECTION(Scene, SceneNode);

        explicit Scene(const std::string& name);
        virtual ~Scene() override;

        void AddChild(Ref<SceneNode> child) override;
        void RemoveChild(Ref<SceneNode> child, bool reparentDescendants = true) override;

        virtual void OnEnter() {}
        virtual void OnExit() {}
        virtual void Render(RenderSystem& renderSystem) const;

        void SetRenderer(Ref<SceneRenderer> renderer);
        Ref<const SceneRenderer> GetRenderer() const { return m_renderer; };

        void SetPartition(Ref<IScenePartition> partition);
        void RefreshPartition();
        Ref<IScenePartition> GetPartition() const { return m_partition; }

        /**
         * @brief 
         * 
         * @param ray 
         * @return Ref<SceneNode> 
         */
        HashSet<SceneNode*> Pick(const Ray& ray, HashMap<Identifier, Geom::IntersectResult>* info = nullptr);
        SceneNode* PickCloset(const Ray& ray, Geom::IntersectResult* info = nullptr);

        Color3F& Ambient();
        NODISCARD const Color3F& Ambient() const;

        NODISCARD Ref<TextureProxy> Skybox() const { return m_skybox; }
        void SetSkybox(Ref<TextureProxy> cubemap) { m_skybox = cubemap; }

    protected:
        // --- Rendering ---
        Ref<SceneRenderer> m_renderer;
        Ref<IScenePartition> m_partition;
        Ref<TextureProxy> m_skybox;
    };
}
