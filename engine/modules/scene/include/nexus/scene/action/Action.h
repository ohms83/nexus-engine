#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/task/Runnable.h"
#include "nexus/time/Timer.h"
#include "../Scene.h"

NXS_NAMESPACE
{
    class Action : public IRunnable
    {
    public:
        explicit Action(Ref<SceneNode> actor, Ref<ITimeSource> timeSource = nullptr);
        MAYBE_UNUSED bool Update() override;

    protected:
        Ref<SceneNode> GetActor() const { return m_actor.lock(); }
        double GetElapsed() const { return m_elapsed; }

    private:
        virtual bool Update_Implement(Ref<SceneNode> actor, float dt) = 0;

        WeakRef<SceneNode> m_actor;
        /// @brief Time source used to measure interval timing.
        Ref<ITimeSource> m_timeSource;
        /// @brief The last time the task was executed.
        double m_lastTick = 0.0;
        /// @brief Time since the begining of action.
        double m_elapsed = 0.0;
    };
}