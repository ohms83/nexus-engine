//
// Created by nutta on 9/5/2025.
//
#include "nexus/task/TaskScheduler.h"

#include <algorithm>

#include "nexus/time/TimerManager.h"
#include "nexus/container/Set.h"
#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

// A global task queue where all the tasks will run. This removes the burden from each
// scheduler from manually managing their own schedules
static Dict<TaskScheduler::UpdatePhase, Ref<TaskGroup>> s_globalTaskQueues;
// A list of task schedulers that have pending tasks to be transferred to the global
// task queue.
static Set<TaskScheduler*> s_havePendingTasks;

static std::mutex s_mutex, s_pendingMutex;

TaskScheduler::TaskScheduler() noexcept
{
    std::lock_guard<std::mutex> lock(s_mutex);
    for (int i = 0; i < INT_CAST(UpdatePhase::Num); ++i)
    {
        const auto phase = CAST<UpdatePhase>(i);
        auto taskGroup = NewRef<TaskGroup>();
        taskGroup->taskFinishedCallback.connect([this](Ref<IRunnable> task) {
            OnTaskTerminated(task);
        });
        m_taskGroups.emplace(phase, taskGroup);

        auto& globalQueue = s_globalTaskQueues[phase];
        globalQueue->Add(taskGroup);
    }
}

TaskScheduler::~TaskScheduler()
{
    std::scoped_lock lock(s_mutex, s_pendingMutex);
    s_havePendingTasks.erase(this);
    for (int i = 0; i < INT_CAST(UpdatePhase::Num); ++i)
    {
        const auto phase = CAST<UpdatePhase>(i);
        s_globalTaskQueues[phase]->Remove(m_taskGroups[phase]);
    }
}

uint64_t TaskScheduler::ScheduleTask(Ref<IRunnable> task, UpdatePhase phase, TaskQueue queue)
{
    if (IsShuttingDown()) return 0;

    std::lock_guard<std::mutex> lock(m_pendingMutex);
    const uint64_t id = R_CAST<uint64_t>(task.get());
    m_pendingTasks[phase]->Add(task);
    return id;
}


void TaskScheduler::StopTaskInGroup(uint64_t id, Dict<UpdatePhase, Ref<TaskGroup>> group)
{
    for (auto& keyValue : group)
    {
        keyValue.second->RemoveIf([id](Ref<IRunnable> task) {
            return R_CAST<uint64_t>(task.get()) == id;
        });
    }
}

void TaskScheduler::StopTask(uint64_t id)
{
    std::lock_guard<std::mutex> lock(s_mutex);

    StopTaskInGroup(id, m_taskGroups);
    StopTaskInGroup(id, s_globalTaskQueues);

    RemovePendingTask(id);
}

void TaskScheduler::RemovePendingTask(uint64_t id)
{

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
    // Lock both mutexes simultaneously without deadlock risk
    std::scoped_lock lock(s_pendingMutex, s_mutex);
    // Safely transfer from m_pendingTasks to m_taskGroups
    for (auto scheduler : s_havePendingTasks)
    {
        auto& taskGroups = scheduler->m_taskGroups;
        auto& pendingTasks = scheduler->m_pendingTasks;
        for (auto& [phase, tasks] : scheduler->m_pendingTasks)
        {
            taskGroups[phase]->Merge(*tasks);
            pendingTasks[phase]->Clear();
        }
    }
    s_havePendingTasks.clear();
}

void TaskScheduler::UpdateTaskGroup(UpdatePhase phase)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_globalTaskQueues[phase]->Update();
}

void TaskScheduler::OnTaskTerminated(Ref<IRunnable> task)
{
}

TaskList TaskScheduler::GetAllTasks(bool includePending) const
{
    TaskList tasks;
    for (auto& keyValue : m_taskGroups)
    {
        auto tasksInGroup = keyValue.second->GetTasks();
        tasks.insert(tasks.end(), tasksInGroup.begin(), tasksInGroup.end());
    }
    if (includePending)
    {
        for (auto& keyValue : m_pendingTasks)
        {
            auto tasksInGroup = keyValue.second->GetTasks();
            tasks.insert(tasks.end(), tasksInGroup.begin(), tasksInGroup.end());
        }
    }
    return tasks;
}

TaskList TaskScheduler::GetAllTasksFromGroup(UpdatePhase phase, bool includePending) const
{
    TaskList tasks;

    const auto& itr = m_taskGroups.find(phase);
    auto tasksInGroup = itr->second->GetTasks();
    tasks.insert(tasks.end(), tasksInGroup.begin(), tasksInGroup.end());

    if (includePending)
    {
        const auto& pendingItr = m_pendingTasks.find(phase);
        tasksInGroup = pendingItr->second->GetTasks();
        tasks.insert(tasks.end(), tasksInGroup.begin(), tasksInGroup.end());
    }
    return tasks;
}