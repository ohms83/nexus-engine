#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"

#include <atomic>
#include <algorithm>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

NXS_NAMESPACE
{
    class WorkerPool
    {
        struct Batch
        {
            explicit Batch(Array<std::function<void()>> work, size_t workerCount)
                : jobs(std::move(work)), remainingWorkers(workerCount) {}

            Array<std::function<void()>> jobs;
            std::atomic<size_t> nextJob{0};
            size_t remainingWorkers;
            std::exception_ptr error;
            std::mutex errorMutex;
        };

    public:
        WorkerPool()
        {
            const auto hardwareThreads = std::thread::hardware_concurrency();
            const auto count = std::clamp(hardwareThreads, 2u, 8u);
            m_workers.reserve(count);
            for (unsigned int i = 0; i < count; ++i) {
                m_workers.emplace_back([this](std::stop_token stop) { Work(stop); });
            }
        }

        void Run(Array<std::function<void()>> jobs)
        {
            auto batch = NewRef<Batch>(std::move(jobs), m_workers.size());
            {
                std::lock_guard lock(m_mutex);
                m_batch = batch;
                ++m_generation;
            }
            m_ready.notify_all();
            {
                std::unique_lock lock(m_mutex);
                m_finished.wait(lock, [&] { return batch->remainingWorkers == 0; });
                m_batch.reset();
            }
            if (batch->error) std::rethrow_exception(batch->error);
        }

    private:
        void Work(std::stop_token stop)
        {
            size_t generation = 0;
            while (true)
            {
                Ref<Batch> batch;
                {
                    std::unique_lock lock(m_mutex);
                    if (!m_ready.wait(lock, stop, [&] { return m_generation != generation; })) {
                        return;
                    }
                    generation = m_generation;
                    batch = m_batch;
                }

                for (size_t index = batch->nextJob.fetch_add(1); index < batch->jobs.size();
                     index = batch->nextJob.fetch_add(1))
                {
                    try
                    {
                        batch->jobs[index]();
                    }
                    catch (...)
                    {
                        std::lock_guard lock(batch->errorMutex);
                        if (!batch->error) batch->error = std::current_exception();
                    }
                }
                {
                    std::lock_guard lock(m_mutex);
                    if (--batch->remainingWorkers == 0) m_finished.notify_one();
                }
            }
        }

        std::mutex m_mutex;
        std::condition_variable_any m_ready;
        std::condition_variable m_finished;
        Ref<Batch> m_batch;
        size_t m_generation = 0;
        Array<std::jthread> m_workers;
    };
}