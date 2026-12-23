#include "WaterInterval.h"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace Orion {
WaterWorkers::WaterWorkers(unsigned count)
{
    for (unsigned i = 0; i < count; ++i)
        m_threads.emplace_back([this](std::stop_token stop) {
            for (;;) {
                std::unique_lock lock(m_mutex);
                if (!m_ready.wait(lock, stop, [this] { return !m_queue.empty(); }))
                    return;
                std::packaged_task<void()> task = std::move(m_queue.front());
                m_queue.pop_front();
                lock.unlock();
                task();
            }
        });
}

void WaterWorkers::execute(std::vector<std::function<void()>> jobs)
{
    std::vector<std::future<void>> results;
    results.reserve(jobs.size());
    std::exception_ptr failure;
    try {
        for (std::function<void()>& job : jobs) {
            std::packaged_task<void()> task(std::move(job));
            std::future<void> result = task.get_future();
            {
                std::lock_guard lock(m_mutex);
                m_queue.push_back(std::move(task));
            }
            results.push_back(std::move(result));
            m_ready.notify_one();
        }
    } catch (...) {
        failure = std::current_exception();
    }
    for (std::future<void>& result : results) {
        try {
            result.get();
        } catch (...) {
            if (!failure)
                failure = std::current_exception();
        }
    }
    if (failure)
        std::rethrow_exception(failure);
}

namespace {
    /// @brief Index a prescribed head and its finite buffer.
    /// @details Pointers remain valid because the complete index is built before partitioning.
    struct Buffer {
        Microlitres capacity; ///< Maximum stored µL.
        Microlitres stock; ///< Opening µL carried between ticks.
        Microlitres available = 0; ///< Unallocated opening µL.
        Microlitres space = 0; ///< Unallocated opening room in µL.
        Microlitres allowance = 0; ///< Remaining import budget in µL.
        Microlitres rate = 0; ///< Maximum import per tick in µL.
        bool source = false; ///< Authorised feed.
        bool reserve = false; ///< Internal storage source.
        bool reached = false; ///< Connected to live supply this tick.
        size_t district = SIZE_MAX; ///< Connected component index.
        std::vector<Buffer*> successors = { }; ///< Reachable downstream ports.
        std::vector<Buffer*> neighbours = { }; ///< Adjacent ports in either direction.
    };
    /// @brief Store one directed, signed-flow-normalised pipe request.
    /// @details Both ends belong to the same job. Requests use the scalar solver's quantisation.
    struct Request {
        Buffer* from; ///< Upstream buffer.
        Buffer* to; ///< Receiving buffer.
        Microlitres amount; ///< Requested µL per tick.
    };
    /// @brief Bind a sorted service row to a buffer.
    /// @details Pressure eligibility is constant for the duration of this job.
    struct Consumer {
        Buffer* port; ///< Demand buffer.
        size_t index; ///< Delivery column.
        bool pressure; ///< Meets minimum pressure.
    };
    /// @brief Keep delivery columns stable across all service transactions.
    /// @details Entries begin as requested volumes and are overwritten by grants.
    using Deliveries = std::array<std::vector<Microlitres>, 60>;

    /// @brief Group connected ports into one sequential allocation domain.
    /// @details No transfers cross domains. Stable pipe priority is preserved inside each.
    struct District {
        std::vector<Buffer*> ports; ///< Exclusive buffers.
        std::vector<Request> pipes; ///< Requests in link order.
        std::vector<Consumer> sites; ///< Consumers in site order.

        /// @brief Compute the interior ticks between two full scalar boundary solves.
        /// @details Recompute source reachability as tanks and import allowances change.
        /// @param deliveries Disjoint service columns in microlitres.
        void advance(Deliveries& deliveries) const
        {
            std::vector<Buffer*> pending;
            pending.reserve(ports.size());
            for (size_t i = 1; i < 59; ++i) {
                pending.clear();
                for (Buffer* p : ports) {
                    p->available = p->stock;
                    p->space = p->capacity - p->stock;
                    p->reached = (p->source && ((p->rate && p->allowance) || p->stock)) || (p->reserve && p->stock);
                    if (p->reached)
                        pending.push_back(p);
                }
                for (size_t j = 0; j < pending.size(); ++j) {
                    for (Buffer* next : pending[j]->successors) {
                        if (!next->reached) {
                            next->reached = true;
                            pending.push_back(next);
                        }
                    }
                }
                for (const Consumer& site : sites) {
                    Microlitres& grant = deliveries[i][site.index];
                    grant = site.pressure && site.port->reached ? std::min(grant, site.port->available) : 0;
                    site.port->available -= grant;
                }
                for (Buffer* p : ports) {
                    if (p->source) {
                        Microlitres amount = std::min({ p->rate, p->allowance, p->space });
                        p->allowance -= amount;
                        p->space -= amount;
                    }
                }
                for (const Request& pipe : pipes) {
                    Microlitres amount = std::min({ pipe.amount, pipe.from->available, pipe.to->space });
                    pipe.from->available -= amount;
                    pipe.to->space -= amount;
                }
                for (Buffer* p : ports)
                    p->stock = p->available + (p->capacity - p->space - p->stock);
            }
        }
    };

    /// @brief Restrict acceleration to unchanged linear requests and explicit consumers.
    /// @details Dynamic equipment, balance targets and overrides retain scalar dispatch.
    /// @param plan Validated supply plan including registered offers.
    /// @param inputs Complete batch.
    /// @return True if rate and permission are independent of changing stocks.
    bool fixed(const PotablePlan& plan, const std::vector<ContinuousInput>& inputs)
    {
        const DistributionPlan& d = plan.network;
        if (!d.balance.changes.empty() || !d.stages.empty())
            return false;
        for (const auto& [id, head] : d.heads)
            if (head.area || (head.source.value_or(false) && !d.offers.contains(id) && !plan.reserves.contains(id)) || (d.sites.contains(id) && !head.consumer))
                return false;
        for (const auto& [id, offer] : d.offers)
            if (!offer.authorised || !offer.available || !d.heads.at(id).source.value_or(false))
                return false;
        for (const auto& [id, pipe] : d.pipes)
            if (pipe.rising || pipe.power || pipe.condition.failed || pipe.condition.leakRate || (pipe.gain && (!pipe.pump.enabled || !pipe.pump.available)))
                return false;
        for (const ContinuousInput& input : inputs) {
            const SupplyInterval& s = input.supply;
            if (!s.offers.empty() || !s.leaks.empty() || !s.outage.valves.empty() || !s.outage.pumps.empty() || !s.outage.sources.empty())
                return false;
        }
        return true;
    }

    /// @brief Collect actual scalar service grants.
    /// @details A failed hydraulic solve aborts the whole second.
    /// @param water Latest scalar frame.
    /// @param tick Expected tick.
    /// @param row Output in ascending service order.
    void collect(const PotableFrame& water, uint64_t tick, std::vector<Microlitres>& row)
    {
        if (water.tick != tick || !tick)
            throw std::invalid_argument("Uncommitted potable step");
        for (const auto& [id, reading] : water.readings)
            row.push_back(reading.delivered.value_or(0));
    }
}
void WaterWorkers::run(ContinuousState& state, const std::vector<ContinuousInput>& inputs, ContinuousFrame& frame)
{
    Deliveries deliveries;
    PotableSession& water = state.supply;
    const DistributionPlan& d = water.m_plan.network;
    std::vector<std::function<void()>> jobs;
    jobs.emplace_back([&] {
        for (const ContinuousInput& input : inputs) {
            if (input.weather.tick != input.treatment.tick || !input.treatment.receipts.empty())
                throw std::invalid_argument("Conflicting treatment clock or receipt writers");
            state.surface.step(input.weather);
        }
        frame.weather = state.surface.last();
    });
    if (fixed(water.m_plan, inputs)) {
        // The two boundary solves provide ordinary diagnostics and allow seamless single stepping.
        PotableFrame first = water.step(inputs.front().supply);
        collect(first, inputs.front().weather.tick, deliveries.front());
        std::map<Id, Buffer> buffers;
        for (const UtilityNode& node : d.graph.nodes) {
            Buffer& port = buffers[node.id] = { node.capacity, first.stock.at(node.id) };
            port.reserve = water.m_plan.reserves.contains(node.id);
            if (d.offers.contains(node.id)) {
                const SupplyOffer& offer = d.offers.at(node.id);
                port.source = true;
                port.rate = std::min(offer.offered, offer.limit);
                port.allowance = first.remaining.at(node.id);
            }
        }
        std::map<Id, const UtilityLink*> links;
        for (const UtilityLink& link : d.graph.links) {
            links.emplace(link.id, &link);
            Buffer& a = buffers.at(link.from);
            Buffer& b = buffers.at(link.to);
            a.neighbours.push_back(&b);
            b.neighbours.push_back(&a);
            const PipeProfile& pipe = d.pipes.at(link.id);
            if (pipe.opening * pipe.rated > 0) {
                a.successors.push_back(&b);
                if (link.reversible)
                    b.successors.push_back(&a);
            }
        }
        std::vector<District> districts;
        for (auto& [id, port] : buffers) {
            if (port.district != SIZE_MAX)
                continue;
            port.district = districts.size();
            District& district = districts.emplace_back();
            district.ports.push_back(&port);
            for (size_t i = 0; i < district.ports.size(); ++i)
                for (Buffer* neighbour : district.ports[i]->neighbours)
                    if (neighbour->district == SIZE_MAX) {
                        neighbour->district = port.district;
                        district.ports.push_back(neighbour);
                    }
        }
        for (const auto& [id, grant] : first.hydraulics.flow) {
            const UtilityLink& link = *links.at(id);
            Buffer* from = &buffers.at(link.from);
            Buffer* to = &buffers.at(link.to);
            if (grant.requested < 0)
                std::swap(from, to);
            districts[from->district].pipes.push_back({ from, to, std::abs(grant.requested) });
        }
        size_t index = 0;
        for (const auto& [id, site] : d.sites) {
            Buffer& port = buffers.at(id);
            districts[port.district].sites.push_back({ &port, index++, water.m_network.pressure(id) >= d.heads.at(id).minimum });
        }
        for (size_t i = 1; i < 59; ++i) {
            const std::map<Id, std::optional<Microlitres>>& requests = inputs[i].supply.requests;
            auto it = requests.begin();
            deliveries[i].reserve(d.sites.size());
            for (const auto& [id, site] : d.sites) {
                Microlitres value = it != requests.end() && it->first == id ? (it++)->second.value_or(0) : site.request.value_or(0);
                if (value < 0)
                    throw std::invalid_argument("Invalid demand");
                deliveries[i].push_back(value);
            }
            if (it != requests.end())
                throw std::invalid_argument("Unregistered demand");
        }
        for (const District& district : districts)
            jobs.emplace_back([&district, &deliveries] { district.advance(deliveries); });
        execute(std::move(jobs));
        for (const auto& [id, port] : buffers) {
            if (port.stock < 0 || port.stock > port.capacity)
                throw std::logic_error("Invalid closing supply stock");
            water.m_network.m_network.m_nodes.at(id).available = port.stock;
            if (port.source)
                water.m_remaining.at(id) = port.allowance;
        }
        if (first.tick > UINT64_MAX - 59)
            throw std::overflow_error("Water clock exhausted");
        water.m_network.m_completed += 58;
        frame.supply = water.step(inputs.back().supply);
        collect(frame.supply, inputs.back().weather.tick, deliveries.back());
    } else {
        jobs.emplace_back([&] {
            for (size_t i = 0; i < inputs.size(); ++i) {
                frame.supply = water.step(inputs[i].supply);
                collect(frame.supply, inputs[i].weather.tick, deliveries[i]);
            }
        });
        execute(std::move(jobs));
    }
    for (size_t i = 0; i < inputs.size(); ++i) {
        const ContinuousInput& input = inputs[i];
        const CollectionSlot& slot = state.foul.integrate(deliveries[i], state.transfer.bound(input.collection));
        static_cast<TransferFrame&>(frame) = state.transfer.step(slot, input.transfer, input.treatment);
        if (input.confirmations && *input.confirmations != slot.received)
            throw std::invalid_argument("Conflicting terminal confirmations");
    }
    frame.foul = state.foul.m_last;
    frame.tick = frame.supply.tick;
    frame.span = 60;
}
}
