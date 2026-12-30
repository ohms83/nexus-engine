#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/core/Color.h"
#include "nexus/debug/LogDispatcher.h"

#include "SceneNode.h"
#include "ScenePartition.h"
#include "component/LightComponent.h"

DECLARE_LOG_EXTERN(Scene);

NXS_NAMESPACE
{
    class TaskScheduler;
    class TextureProxy;

    struct Cubemap
    {
        bool panorma = false;
        Ref<TextureProxy> texture;
    };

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

        NODISCARD const Cubemap& Skybox() const { return m_skybox; }
        void SetSkybox(Ref<TextureProxy> cubemap, bool panorama = false)
        {
            m_skybox.texture = cubemap;
            m_skybox.panorma = panorama;
        }

    protected:
        // --- Rendering ---
        Ref<IScenePartition> m_partition;
        Cubemap m_skybox;
    };
}
