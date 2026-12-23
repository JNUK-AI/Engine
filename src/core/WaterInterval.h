#pragma once
#include <condition_variable>
#include <deque>
#include <orion/Continuity.h>
#include <thread>

namespace Orion {
/// @brief Hold the four disposable sessions.
/// @details A copy stages all mutations until the last receipt succeeds.
struct ContinuousState {
    SurfaceSession surface; ///< Weather and surface inventories.
    PotableSession supply; ///< Hydraulic state and source budgets.
    FoulSession foul; ///< Return queues and collection stock.
    TransferSession transfer; ///< Process stocks and outlet allowances.
};
/// @brief Run independent water jobs on a bounded set of session threads.
/// @details One coordinator calls run on a disposable state. Workers never touch the published session.
class WaterWorkers {
public:
    /// @brief Start the session threads.
    /// @details Each thread retires on stop after completing its current work.
    /// @param count Validated number of threads.
    explicit WaterWorkers(unsigned count);
    /// @brief Inspect pool capacity.
    /// @details Immutable for the life of the pool.
    /// @return Number of threads.
    size_t size() const { return m_threads.size(); }
    /// @brief Compute exactly sixty consecutive ticks.
    /// @details Throw on any failure after draining all submitted jobs.
    /// @param state Disposable opening state, discarded on failure.
    /// @param inputs Complete weather and utility controls.
    /// @param frame Receives the closing tick.
    void run(ContinuousState& state, const std::vector<ContinuousInput>& inputs, ContinuousFrame& frame);

private:
    /// @brief Drain a group of independent jobs.
    /// @details The first error in submission order propagates after every worker finishes.
    /// @param jobs Work sharing the caller's live stack.
    void execute(std::vector<std::function<void()>> jobs);
    std::mutex m_mutex; ///< Protects queued jobs.
    std::condition_variable_any m_ready; ///< Signals work or shutdown.
    std::deque<std::packaged_task<void()>> m_queue; ///< FIFO of jobs awaiting a worker.
    std::vector<std::jthread> m_threads; ///< Join before releasing the queue.
};
}
