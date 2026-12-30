#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"

#include <atomic>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

NXS_NAMESPACE
{
    namespace Thread
    {
        using Job = std::function<void()>;
        using JobList = Array<Thread::Job>;
    }

    class WorkerPool
    {
    public:
        struct Batch
        {
            explicit Batch(Thread::JobList works, size_t workerCount);

            Thread::JobList jobs;
            std::atomic<size_t> nextJob{0};
            size_t remainingWorkers;
            std::exception_ptr error;
            std::mutex errorMutex;
        };

        using BatchHandle = Ref<Batch>;

        WorkerPool();
        BatchHandle Start(Thread::JobList jobs);
        void Wait(BatchHandle& batch);
        void Run(Thread::JobList jobs);
        void ProcessJobs(Batch& batch);

        class NODISCARD ScopedBatch
        {
        public:
            ScopedBatch(WorkerPool& pool, Thread::JobList jobs);

            // Non-copyable
            ScopedBatch(const ScopedBatch&) = delete;
            ScopedBatch& operator=(const ScopedBatch&) = delete;

            // Movable (optional, useful if returning from a factory helper)
            ScopedBatch(ScopedBatch&& other) noexcept;
            ScopedBatch& operator=(ScopedBatch&& other) noexcept;
            ~ScopedBatch() noexcept;

            // Normal path: waits for completion and rethrows the first worker exception.
            void Wait();

        private:
            void WaitNoThrow() noexcept;

            WorkerPool* m_pool = nullptr;
            BatchHandle m_handle = nullptr;
        };

        Ref<ScopedBatch> StartScoped(Thread::JobList jobs);

    private:
        void Work(std::stop_token stop);

        std::mutex m_mutex;
        std::condition_variable_any m_ready;
        std::condition_variable m_finished;
        BatchHandle m_batch;
        size_t m_generation = 0;
        Array<std::jthread> m_workers;
    };
}