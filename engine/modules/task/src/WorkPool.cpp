#include "nexus/task/WorkerPool.h"

#include <algorithm>
#include <utility>

USING_NAMESPACE_NXS;

WorkerPool::Batch::Batch(Thread::JobList works, size_t workerCount)
    : jobs(std::move(works)), remainingWorkers(workerCount)
{
}

WorkerPool::WorkerPool()
{
    const auto hardwareThreads = std::thread::hardware_concurrency();
    const auto count = std::clamp(hardwareThreads, 2u, 8u);
    m_workers.reserve(count);
    for (unsigned int i = 0; i < count; ++i) {
        m_workers.emplace_back([this](std::stop_token stop) { Work(stop); });
    }
}

WorkerPool::BatchHandle WorkerPool::Start(Thread::JobList jobs)
{
    if (jobs.empty()) return nullptr;

    auto batch = NewRef<Batch>(std::move(jobs), m_workers.size());
    {
        std::lock_guard lock(m_mutex);
        m_batch = batch;
        ++m_generation;
    }
    m_ready.notify_all();
    return batch;
}

void WorkerPool::Wait(BatchHandle& batch)
{
    if (!batch) return;

    // Help drain any jobs that haven't been claimed yet
    ProcessJobs(*batch);

    // Waiting for the workers to finish their jobs
    {
        std::unique_lock lock(m_mutex);
        m_finished.wait(lock, [&] { return batch->remainingWorkers == 0; });
        if (m_batch == batch) m_batch.reset();
    }

    if (batch->error)
    {
        auto err = std::exchange(batch->error, nullptr);
        std::rethrow_exception(err);
    }
}

void WorkerPool::Run(Thread::JobList jobs)
{
    auto handle = Start(std::move(jobs));
    Wait(handle);
}

void WorkerPool::ProcessJobs(Batch& batch)
{
    for (size_t index = batch.nextJob.fetch_add(1, std::memory_order_relaxed);
         index < batch.jobs.size();
         index = batch.nextJob.fetch_add(1, std::memory_order_relaxed))
    {
        try
        {
            batch.jobs[index]();
        }
        catch (...)
        {
            std::lock_guard lock(batch.errorMutex);
            if (!batch.error) batch.error = std::current_exception();
        }
    }
}

WorkerPool::ScopedBatch::ScopedBatch(WorkerPool& pool, Thread::JobList jobs)
    : m_pool(&pool)
    , m_handle(pool.Start(std::move(jobs)))
{
}

WorkerPool::ScopedBatch::ScopedBatch(ScopedBatch&& other) noexcept
    : m_pool(std::exchange(other.m_pool, nullptr))
    , m_handle(std::exchange(other.m_handle, nullptr))
{
}

WorkerPool::ScopedBatch& WorkerPool::ScopedBatch::operator=(ScopedBatch&& other) noexcept
{
    if (this != &other)
    {
        WaitNoThrow();
        m_pool = std::exchange(other.m_pool, nullptr);
        m_handle = std::exchange(other.m_handle, nullptr);
    }
    return *this;
}

WorkerPool::ScopedBatch::~ScopedBatch() noexcept
{
    WaitNoThrow();
}

void WorkerPool::ScopedBatch::Wait()
{
    if (!m_pool || !m_handle) return;

    auto pool = m_pool;
    auto handle = std::exchange(m_handle, nullptr);
    pool->Wait(handle);
}

void WorkerPool::ScopedBatch::WaitNoThrow() noexcept
{
    if (!m_pool || !m_handle) return;

    try
    {
        Wait();
    }
    catch (...)
    {
        // Intentionally swallowed during stack unwinding / destruction
        // to prevent std::terminate().
    }
}

Ref<WorkerPool::ScopedBatch> WorkerPool::StartScoped(Thread::JobList jobs)
{
    if (jobs.empty()) return nullptr;
    return NewRef<ScopedBatch>(*this, std::move(jobs));
}

void WorkerPool::Work(std::stop_token stop)
{
    size_t generation = 0;
    while (true)
    {
        BatchHandle batch;
        {
            std::unique_lock lock(m_mutex);
            if (!m_ready.wait(lock, stop, [&] { return m_generation != generation; })) {
                return;
            }
            generation = m_generation;
            batch = m_batch;
        }

        ProcessJobs(*batch);

        {
            std::lock_guard lock(m_mutex);
            if (--batch->remainingWorkers == 0) m_finished.notify_one();
        }
    }
}