#include "nexus/task/TaskScheduler.h"

#include <algorithm>
#include <mutex>

#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

namespace
{
    class ScheduledTask final : public IRunnable
    {
    public:
        explicit ScheduledTask(Ref<IRunnable> task) : m_task(std::move(task)) {}
        bool Update() override { return m_task->Update(); }
        const Ref<IRunnable>& GetTask() const { return m_task; }
        bool IsRegistered() const { return m_registered; }
        void Unregister() { m_registered = false; }

    private:
        Ref<IRunnable> m_task;
        bool m_registered = true;
    };

    Ref<IRunnable> UnwrapTask(const Ref<IRunnable>& task)
    {
        return PTR_CAST<ScheduledTask>(task)->GetTask();
    }
}

struct TaskScheduler::State
{
    Dict<UpdatePhase, Ref<TaskGroup>> taskGroups;
    Dict<UpdatePhase, Ref<TaskGroup>> pendingTasks;
    std::mutex mutex;
    bool active = true;
};

struct TaskScheduler::Registry
{
    std::mutex mutex;
    std::vector<Ref<State>> schedulers;
};

TaskScheduler::Registry& TaskScheduler::GetRegistry()
{
    static Registry registry;
    return registry;
}

std::vector<Ref<TaskScheduler::State>> TaskScheduler::GetSchedulers()
{
    auto& registry = GetRegistry();
    std::lock_guard lock(registry.mutex);
    return registry.schedulers;
}

TaskScheduler::TaskScheduler() noexcept : m_state(NewRef<State>())
{
    for (int i = 0; i < INT_CAST(UpdatePhase::Num); ++i)
    {
        const auto phase = CAST<UpdatePhase>(i);
        m_state->taskGroups.emplace(phase, NewRef<TaskGroup>());
        m_state->pendingTasks.emplace(phase, NewRef<TaskGroup>());
    }

    auto& registry = GetRegistry();
    std::lock_guard lock(registry.mutex);
    registry.schedulers.push_back(m_state);
}

TaskScheduler::~TaskScheduler()
{
    {
        std::lock_guard lock(m_state->mutex);
        m_state->active = false;
    }
    auto& registry = GetRegistry();
    std::lock_guard lock(registry.mutex);
    std::erase(registry.schedulers, m_state);
}

uint64_t TaskScheduler::ScheduleTask(Ref<IRunnable> task, UpdatePhase phase, TaskQueue queue)
{
    if (IsShuttingDown()) return 0;

    std::lock_guard lock(m_state->mutex);
    const uint64_t id = R_CAST<uint64_t>(task.get());
    m_state->pendingTasks.at(phase)->Add(NewRef<ScheduledTask>(task));
    return id;
}

void TaskScheduler::StopTask(const uint64_t id)
{
    if (id == NXS_INVALID_ID) return;

    // Keep removed tasks alive until after the lock is released.
    TaskList retained;
    {
        std::lock_guard lock(m_state->mutex);
        for (auto* groups : {&m_state->taskGroups, &m_state->pendingTasks})
        {
            for (auto& [phase, group] : *groups)
            {
                auto matches = [id](Ref<IRunnable> task) {
                    return R_CAST<uint64_t>(UnwrapTask(task).get()) == id;
                };
                while (auto task = group->FindIf(matches))
                {
                    retained.push_back(task);
                    PTR_CAST<ScheduledTask>(task)->Unregister();
                    group->Remove(task);
                }
            }
        }
    }
}

void TaskScheduler::RemovePendingTask(uint64_t id)
{
    TaskList retained;
    {
        std::lock_guard lock(m_state->mutex);
        for (auto& [phase, group] : m_state->pendingTasks)
        {
            auto matches = [id](Ref<IRunnable> task) {
                return R_CAST<uint64_t>(UnwrapTask(task).get()) == id;
            };
            while (auto task = group->FindIf(matches))
            {
                retained.push_back(task);
                PTR_CAST<ScheduledTask>(task)->Unregister();
                group->Remove(task);
            }
        }
    }
}

void TaskScheduler::PreUpdate()
{
    ZoneScopedN("TaskScheduler_PreUpdate");
    UpdateTaskGroup(UpdatePhase::PreUpdate);
}

void TaskScheduler::Update()
{
    ZoneScopedN("TaskScheduler_Update");
    UpdateTaskGroup(UpdatePhase::Update);
}

void TaskScheduler::PostUpdate()
{
    ZoneScopedN("TaskScheduler_PostUpdate");
    UpdateTaskGroup(UpdatePhase::PostUpdate);
}

void TaskScheduler::PostRender()
{
    ZoneScopedN("TaskScheduler_PostRender");
    UpdateTaskGroup(UpdatePhase::PostRender);
}

void TaskScheduler::TransferPendingTasks()
{
    for (const auto& state : GetSchedulers())
    {
        std::lock_guard lock(state->mutex);
        if (!state->active) continue;
        for (auto& [phase, tasks] : state->pendingTasks)
            state->taskGroups.at(phase)->Merge(*tasks);
    }
}

void TaskScheduler::UpdateTaskGroup(UpdatePhase phase)
{
    for (const auto& state : GetSchedulers())
    {
        TaskList tasks;
        {
            std::lock_guard lock(state->mutex);
            if (!state->active) continue;
            tasks = state->taskGroups.at(phase)->GetTasks();
        }

        for (const auto& task : tasks)
        {
            const auto scheduled = PTR_CAST<ScheduledTask>(task);
            {
                std::lock_guard lock(state->mutex);
                if (!state->active) break;
                if (!scheduled->IsRegistered()) continue;
            }

            if (!task->Update())
            {
                std::lock_guard lock(state->mutex);
                if (scheduled->IsRegistered())
                {
                    scheduled->Unregister();
                    state->taskGroups.at(phase)->Remove(task);
                }
            }
        }
    }
}

TaskList TaskScheduler::GetAllTasks(bool includePending) const
{
    std::lock_guard lock(m_state->mutex);
    TaskList tasks;
    for (const auto& [phase, group] : m_state->taskGroups)
    {
        for (const auto& task : group->GetTasks()) {
            tasks.push_back(UnwrapTask(task));
        }
    }
    if (includePending)
    {
        for (const auto& [phase, group] : m_state->pendingTasks)
        {
            for (const auto& task : group->GetTasks()) {
                tasks.push_back(UnwrapTask(task));
            }
        }
    }
    return tasks;
}

TaskList TaskScheduler::GetAllTasksFromGroup(UpdatePhase phase, bool includePending) const
{
    std::lock_guard lock(m_state->mutex);
    TaskList tasks;
    for (const auto& task : m_state->taskGroups.at(phase)->GetTasks()) {
        tasks.push_back(UnwrapTask(task));
    }
    if (includePending)
    {
        for (const auto& task : m_state->pendingTasks.at(phase)->GetTasks()) {
            tasks.push_back(UnwrapTask(task));
        }
    }
    return tasks;
}

size_t TaskScheduler::GetNumTask(bool includePending) const
{
    std::lock_guard lock(m_state->mutex);
    size_t count = 0;
    for (const auto& [phase, group] : m_state->taskGroups) {
        count += group->GetNumTask();
    }
    if (includePending)
    {
        for (const auto& [phase, group] : m_state->pendingTasks) {
            count += group->GetNumTask();
        }
    }
    return count;
}

size_t TaskScheduler::GetNumTaskInGroup(UpdatePhase phase, bool includePending) const
{
    std::lock_guard lock(m_state->mutex);
    auto count = m_state->taskGroups.at(phase)->GetNumTask();
    if (includePending)
    {
        count += m_state->pendingTasks.at(phase)->GetNumTask();
    }
    return count;
}

size_t TaskScheduler::GetNumPendingFromGroup(UpdatePhase phase) const
{
    std::lock_guard lock(m_state->mutex);
    const auto it = m_state->pendingTasks.find(phase);
    return it == m_state->pendingTasks.end() ? 0 : it->second->GetNumTask();
}

size_t TaskScheduler::GetNumPending() const
{
    std::lock_guard lock(m_state->mutex);
    size_t count = 0;
    for (const auto& [phase, group] : m_state->pendingTasks) {
        count += group->GetNumTask();
    }
    return count;
}
