//
// Created by nutta on 9/5/2025.
//

#pragma once

#include "nexus/NxsDefine.h"

#include "nexus/container/Dict.h"
#include "nexus/time/Timer.h"

#include "Runnable.h"
#include "TaskGroup.h"

#include <vector>
#include <map>

NXS_NAMESPACE
{
    /**
     * @class TaskScheduler
     * @brief A central manager for scheduling and executing tasks.
     *
     * The TaskScheduler provides a flexible system for managing and running tasks
     * within a main game loop. Tasks can be organized into different update phases
     * to ensure they run in the correct order. WorkerThread tasks run on a shared
     * pool, concurrently with other tasks in the phase.
     *
     * Each instance owns its tasks. The static phase methods run tasks from all
     * live schedulers and must be called serially by the main loop, not recursively.
     * Pending tasks become runnable after TransferPendingTasks(). Each phase waits
     * for its dispatched worker tasks before returning. Tasks that share data,
     * including multiple registrations of the same task, must synchronize access.
     * Worker tasks must not wait for work that starts after the phase returns.
     */
    class TaskScheduler
    {
    public:
        /**
         * @enum TaskQueue
         * @brief Specifies the execution context for a task.
         */
        enum class TaskQueue
        {
            MainThread,   ///< The task is scheduled to run on the main thread.
            WorkerThread, ///< The task runs on the shared worker pool.
            Num
        };

        /**
         * @enum UpdatePhase
         * @brief Defines the update phase in which a task will be executed.
         */
        enum class UpdatePhase
        {
            PreUpdate,  ///< The task is executed at the beginning of the update loop.
            Update,     ///< The task is executed during the main update phase.
            PostUpdate, ///< The task is executed at the end of the update loop.
            PostRender, ///< The task is executed after rendering and before buffers swapping.
            Num
        };

        /**
         * @brief Constructs a new TaskScheduler object.
         * The scheduler registers itself for global phase updates.
         */
        TaskScheduler() noexcept;
        TaskScheduler(const TaskScheduler&) = delete;
        TaskScheduler& operator=(const TaskScheduler&) = delete;

        /**
         * @brief Unregisters the scheduler and discards its tasks.
         * A task already selected for execution may finish after destruction;
         * its captures must remain valid until it finishes.
         */
        ~TaskScheduler();

        /**
         * @brief Schedules a new task to be managed by the scheduler.
         *
         * @param task The task to be scheduled.
         * @param phase The update phase in which the task should run.
         * @param queue Whether the task runs on the calling thread or a worker.
         * @return The task's ID, shared by registrations of the same task object.
         * @note This function is thread-safe. Registrations of the same task object
         * are executed serially, even across schedulers.
         */
        MAYBE_UNUSED uint64_t ScheduleTask(Ref<IRunnable> task, UpdatePhase phase = UpdatePhase::Update, TaskQueue queue = TaskQueue::MainThread);

        /**
         * @brief Stops and removes a task by its ID.
         *
         * This method removes the task from the scheduler, preventing it from being
         * updated in subsequent frames.
         * @param id The ID of the task to stop in this scheduler.
         * @note This function is thread-safe. A task already selected for execution
         * may finish running after this function returns.
         */
        void StopTask(uint64_t id);

         /// Removes all active and pending tasks owned by this scheduler.
         /// Thread-safe; a task already selected for execution may still finish.
        void StopAllTasks();

        /// Removes a pending task without affecting already transferred tasks.
        void RemovePendingTask(uint64_t id);

         /// Removes all pending tasks without affecting already transferred tasks.
         /// Thread-safe.
        void RemoveAllPendingTasks();

        /**
         * Phase methods wait for all dispatched workers, then propagate the first
         * exception observed (a caller-thread exception takes precedence over worker
         * exceptions). A throwing task remains scheduled.
         *
         * @brief Executes all tasks scheduled for the PreUpdate phase.
         */
        static void PreUpdate();

        /**
         * @brief Executes all tasks scheduled for the main Update phase.
         */
        static void Update();

        /**
         * @brief Executes all tasks scheduled for the PostUpdate phase.
         */
        static void PostUpdate();

        /**
         * @brief Executes all tasks scheduled for the PostRender phase.
         */
        static void PostRender();

        /// Transfers pending tasks from all live schedulers to their phase groups.
        static void TransferPendingTasks();

        TaskList GetAllTasks(bool includePending = true) const;
        TaskList GetAllTasksFromGroup(UpdatePhase phase, bool includePending = true) const;

        size_t GetNumTask(bool includePending = true) const;
        size_t GetNumTaskInGroup(UpdatePhase phase, bool includePending = true) const;
        size_t GetNumPendingFromGroup(UpdatePhase phase) const;
        size_t GetNumPending() const;

    private:
        struct State;
        struct Registry;
        Ref<State> m_state;

        static Registry& GetRegistry();
        static Array<Ref<State>> GetSchedulers();

        /**
         * @brief Internal helper to update a specific task group.
         * @param phase The update phase of the group to update.
         */
        static void UpdateTaskGroup(UpdatePhase phase);
        static void UpdateMainThreadTask(UpdatePhase phase);
    };
}