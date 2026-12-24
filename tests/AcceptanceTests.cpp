#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Acceptance.h>
#include <unistd.h>

namespace orion::Tests {
namespace {
    /// @brief Construct a two-tick reporting cycle.
    /// @details The initial stock is 100 microlitres beside a dry cell.
    /// @return Independent opening.
    WaterOperation opening()
    {
        UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 100, 200 }, { 2, { 1, 0, 0 }, "water", 0, 200 } }, { { 3, 1, 2, { } } } };
        OperationPlan plan;
        plan.period = 2;
        return WaterOperation(HydraulicNetwork(graph, { { 1, { 2 } }, { 2, { 1 } } }, { { 3, { 1, 0.0003 } } }), plan, FloodField({ { 5, { 0 } } }, { }, "rain"));
    }

    /// @brief Assemble independent demand, closure, weather and recovery writes.
    /// @details The valve reopens at the start of the second period.
    /// @return Four tick scenario.
    ReplayPlan incident()
    {
        ReplayPlan plan { "incident/1", 42, 4 };
        OperationInput close, open, rain, draw;
        close.commands.openings[3] = 0;
        open.commands.openings[3] = 1;
        draw.commands.demand[1] = 2;
        rain.depths[5] = 1;
        plan.events = { { 1, close }, { 1, rain }, { 1, draw }, { 3, open } };
        return plan;
    }

    /// @brief Compare permutations and reject conflicting controls.
    /// @details Invalid targets cannot yield completed results.
    TEST(ReplayEvents, Merge)
    {
        ReplayPlan plan = incident();
        WaterOperation start = opening();
        ReplayResult first = replayScenario(start, plan);
        std::ranges::reverse(plan.events);
        ReplayResult second = replayScenario(start, plan);
        EXPECT_EQ(first.final.network().stock(1), second.final.network().stock(1));
        EXPECT_GT(first.final.last().total.rainfall, 0);
        EXPECT_EQ(first.final.last().total.consumed, 2);
        plan.events.push_back(plan.events.back());
        EXPECT_THROW(replayScenario(start, plan), std::invalid_argument);
        plan.events.pop_back();
        plan.events.front().tick = 5;
        EXPECT_THROW(replayScenario(start, plan), std::invalid_argument);
        plan.events.front().tick = 3;
        plan.events.front().input.commands.demand[98] = 1;
        EXPECT_THROW(replayScenario(start, plan), std::invalid_argument);
        plan.events.front().input.commands.demand.clear();
        plan.events.front().input.commands.power[98] = true;
        EXPECT_THROW(replayScenario(start, plan), std::invalid_argument);
    }
    /// @brief Ensure isolated complete runs.
    /// @details Observe only committed states and abort without publication.
    TEST(ReplayCompletion, Restart)
    {
        WaterOperation start = opening();
        ReplayPlan plan = incident();
        auto interrupt = [](const WaterOperation& run) {
            if (run.last().ticks == 2)
                throw std::runtime_error("stop");
        };
        EXPECT_THROW(replayScenario(start, plan, interrupt), std::runtime_error);
        std::vector<Microlitres> delivery;
        ReplayResult result = replayScenario(start, plan, [&](const WaterOperation& run) { delivery.push_back(run.network().stock(2)); });
        ASSERT_EQ(delivery.size(), 4u);
        EXPECT_EQ(delivery[1], 0);
        EXPECT_GT(delivery[2], 0);
        EXPECT_EQ(start.last().ticks, 0u);
        EXPECT_EQ(result.seed, 42u);
        plan.forcing = [](uint64_t seed, uint64_t tick) {
            OperationInput input;
            input.commands.demand[2] = (seed + tick) % 3;
            return input;
        };
        ReplayResult forced = replayScenario(start, plan);
        EXPECT_EQ(forced.final.last().total.consumed, replayScenario(start, plan).final.last().total.consumed);
        EXPECT_GT(forced.final.last().total.consumed, result.final.last().total.consumed);
        EXPECT_THROW(replayScenario(result.final, plan), std::invalid_argument);
        plan.ticks = 0;
        EXPECT_THROW(replayScenario(start, plan), std::invalid_argument);
    }

    const ScenarioLimits thresholds { 1, 0, 0, 0, 10, 20, 0 }; ///< Inclusive district limits.
    const SiteSample measured { true, true, 4, 4, 0, 10, 0 }; ///< Complete point on the lower bound.
    const DistrictRegister districts { { 1, "north" }, { 2, "north" }, { 3, "south" } }; ///< Independent service identities.

    /// @brief Preserve unknowns beside violations.
    /// @details The omitted service stays in the denominator.
    TEST(DistrictRegister, Missing)
    {
        IntervalSamples data { { 1, { { 1, measured }, { 3, measured } } } };
        data[1][1].excess = 1;
        DistrictAudit audit = auditDistricts(districts, 1, data, thresholds);
        EXPECT_EQ(audit.status, Verdict::Fail);
        const ScenarioReport& north = audit.intervals.at(1).at("north");
        EXPECT_FALSE(north.coverage);
        EXPECT_TRUE(north.failed.at(1).contains("capacity"));
        EXPECT_TRUE(north.missing.at(2).contains("coverage"));
        data[1][4] = measured;
        EXPECT_THROW(auditDistricts(districts, 1, data, thresholds), std::invalid_argument);
    }
    /// @brief Evaluate all expected districts and intervals.
    /// @details An isolated service dominates absent later measurements.
    TEST(DistrictVerdicts, Precedence)
    {
        IntervalSamples data { { 1, { { 1, measured }, { 2, measured }, { 3, measured } } } };
        data[1][3].pressure = 20;
        EXPECT_EQ(auditDistricts(districts, 2, data, thresholds).status, Verdict::Unevaluated);
        data[1][1].reachable = false;
        EXPECT_EQ(auditDistricts(districts, 2, data, thresholds).status, Verdict::Fail);
        data[1][1] = measured;
        data[2] = data[1];
        EXPECT_EQ(auditDistricts(districts, 2, data, thresholds).status, Verdict::Pass);
        data[2][3].served = 3;
        EXPECT_EQ(auditDistricts(districts, 2, data, thresholds).status, Verdict::Fail);
    }

    /// @brief Convert one unit each tick.
    /// @details Total inventory remains ten.
    /// @param tick One-based tick up to ten.
    /// @return Independent total and class accounts.
    BalanceTick exchange(Microlitres tick)
    {
        return { { { "raw", { 11 - tick, 0, 0, 10 - tick } }, { "clean", { tick - 1, 0, 0, tick } } }, { { 1, "raw", "clean", 1 } }, { 10, 0, 0, 10 } };
    }
    /// @brief Detect hidden losses and double credit.
    /// @details Include a combined stock exceeding the signed range.
    TEST(ClassConservation, Reconcile)
    {
        BalanceTick tick = exchange(1);
        EXPECT_TRUE(balancedTick(tick));
        ++tick.classes.at("raw").closing;
        --tick.classes.at("clean").closing;
        EXPECT_FALSE(balancedTick(tick));
        tick = exchange(1);
        tick.transfers.push_back(tick.transfers.front());
        EXPECT_FALSE(balancedTick(tick));
        tick = exchange(1);
        tick.total.debits = 1;
        EXPECT_FALSE(balancedTick(tick));
        tick = exchange(2);
        tick.classes.at("raw").opening = std::numeric_limits<Microlitres>::max();
        EXPECT_FALSE(balancedTick(tick));
    }
    /// @brief Compare independent streams across reporting boundaries.
    /// @details The first incorrect tick is one based.
    TEST(EnduranceContinuity, Compare)
    {
        auto read = [](uint64_t tick, bool) { return exchange(tick); };
        EXPECT_EQ(auditEndurance(2, 2, read).status, Verdict::Pass);
        EXPECT_THROW(auditEndurance(2, 1, read), std::invalid_argument);
        EXPECT_EQ(auditEndurance(2, 2, [](uint64_t tick, bool) { return exchange(tick == 3 ? 1 : tick); }).firstIssue, 3u);
        EXPECT_EQ(auditEndurance(2, 2, [](uint64_t tick, bool restart) { return exchange(restart && tick == 4 ? 2 : tick); }).firstIssue, 4u);
        auto truncated = [](uint64_t tick, bool restart) -> std::optional<BalanceTick> {
            if (restart && tick == 4)
                return { };
            return exchange(tick);
        };
        EXPECT_EQ(auditEndurance(2, 2, truncated).status, Verdict::Unevaluated);
    }

    const TrialSpec spec { "dense/1", "build", "machine", "software", 2, 1, 5, 40 }; ///< Frozen benchmark context.
    const PerformanceLimits budget { 100, 1000, 10 }; ///< Synthetic limits.

    /// @brief Execute isolated callbacks.
    /// @details The child checks generation and loading order and executes a coupled tick.
    TEST(WorkloadProcesses, Isolated)
    {
        int state = 0;
        WaterOperation run = opening();
        auto sample = [&] {
            auto load = [&] {
                if (state != 1)
                    throw std::runtime_error("order");
                state = 2;
            };
            auto step = [&] {
                if (state < 2)
                    throw std::runtime_error("load");
                ++state;
                run.step();
            };
            return measureTrial(spec, [&] { state = 1; }, load, step);
        };
        RegionalTrial first = sample(), second = sample();
        EXPECT_NE(first.process, getpid());
        EXPECT_NE(first.process, second.process);
        EXPECT_EQ(state, 0);
        EXPECT_EQ(run.last().ticks, 0u);
        EXPECT_EQ(first.steps.size(), 40u);
        EXPECT_GT(first.peakBytes, 0u);
        EXPECT_THROW(measureTrial(spec, [] { }, [] { throw std::runtime_error("load"); }, [] { }), std::runtime_error);
    }
    /// @brief Check exact percentile rank and metadata.
    /// @details Two slowest of forty samples lie beyond p95.
    TEST(WorkloadSeries, Comparability)
    {
        RegionalTrial a { spec, 11, 100, 17, 1000, std::vector<uint64_t>(40, 10) };
        a.steps[0] = a.steps[1] = 20;
        RegionalTrial b = a;
        b.process = 12;
        EXPECT_EQ(assessTrials(spec, 2, { a, b }, budget).status, Verdict::Pass);
        b.loadingNs = { };
        EXPECT_EQ(assessTrials(spec, 2, { a, b }, budget).status, Verdict::Unevaluated);
        b.loadingNs = 17;
        b.generationNs = { };
        EXPECT_EQ(assessTrials(spec, 2, { a, b }, budget).status, Verdict::Unevaluated);
        b.generationNs = 100;
        b.steps[2] = 11;
        EXPECT_EQ(assessTrials(spec, 2, { a, b }, budget).status, Verdict::Fail);
        b.spec.renderer = "hardware";
        EXPECT_EQ(assessTrials(spec, 2, { a, b }, budget).status, Verdict::Unevaluated);
        b.spec = spec;
        b.steps.pop_back();
        EXPECT_EQ(assessTrials(spec, 2, { a, b }, budget).status, Verdict::Unevaluated);
        EXPECT_EQ(assessTrials(spec, 2, { a, a }, budget).status, Verdict::Unevaluated);
    }

    /// @brief Assemble independently pinned evidence.
    /// @details Only the named commissioned workload qualifies.
    struct ReleaseTrial {
        AcceptanceIdentity identity { "rules/1", generationDigest("candidate"), generationDigest("sources") }; ///< Immutable context.
        ReportKey run { ReportKind::Scenario, "storm" }; ///< Mandatory scenario.
        ReportKey work { ReportKind::Benchmark, "commissioned" }; ///< Mandatory workload.
        EvidenceSet evidence { { run, { identity, Verdict::Pass, "scenario bytes" } }, { work, { identity, Verdict::Pass, "benchmark bytes" } } }; ///< Reports.
        ReportPins pins { { run, reportDigest(run, evidence.at(run)) }, { work, reportDigest(work, evidence.at(work)) } }; ///< Independent expectations.
    };

    /// @brief Reject stale and substituted results.
    /// @details Retain raw evidence for comparison.
    TEST(AcceptanceIdentity, Substitute)
    {
        ReleaseTrial t;
        AcceptanceEvidence original = t.evidence.at(t.work);
        for (int altered : { 0, 1, 2, 3, 4 }) {
            AcceptanceEvidence& row = t.evidence.at(t.work);
            row = original;
            if (altered == 0)
                row.identity.candidate = generationDigest("old");
            if (altered == 1)
                row.identity.policy = "rules/0";
            if (altered == 2)
                row.bytes += "!";
            if (altered == 3)
                row.status = Verdict::Fail;
            if (altered == 4)
                row.identity.sources = generationDigest("different");
            EXPECT_EQ(decideAcceptance(t.identity, t.pins, t.evidence).status, Verdict::Unevaluated);
        }
        t.evidence.erase(t.work);
        t.evidence[{ ReportKind::Benchmark, "proxy" }] = original;
        EXPECT_EQ(decideAcceptance(t.identity, t.pins, t.evidence).status, Verdict::Unevaluated);
        t.evidence[t.work] = original;
        EXPECT_EQ(decideAcceptance(t.identity, t.pins, t.evidence).status, Verdict::Pass);
    }
    /// @brief Keep missing checks separate from known failures.
    /// @details A complete valid pair can recover.
    TEST(AcceptanceDecision, Mandatory)
    {
        ReleaseTrial t;
        EXPECT_THROW(decideAcceptance(t.identity, { }, t.evidence), std::invalid_argument);
        t.evidence.erase(t.work);
        t.evidence.at(t.run).status = Verdict::Fail;
        t.pins[t.run] = reportDigest(t.run, t.evidence.at(t.run));
        AcceptanceRecord record = decideAcceptance(t.identity, t.pins, t.evidence);
        EXPECT_EQ(record.status, Verdict::Fail);
        EXPECT_TRUE(record.failed.contains(t.run));
        EXPECT_TRUE(record.unevaluated.contains(t.work));
        EXPECT_EQ(record.evidence.size(), 1u);
        ReleaseTrial fresh;
        EXPECT_EQ(decideAcceptance(fresh.identity, fresh.pins, fresh.evidence).status, Verdict::Pass);
    }
}

/// @brief Reconcile a real operation across two reporting periods.
/// @details Rain remains in a separate class from delivered drinking water.
TEST(EnduranceContinuity, CoupledReplay)
{
    auto collect = []() {
        std::vector<BalanceTick> series;
        Microlitres priorWater = 100, priorRain = 0;
        replayScenario(opening(), incident(), [&](const WaterOperation& run) {
            const OperationLedger& tick = run.last().tick;
            Microlitres water = run.network().stock(1) + run.network().stock(2);
            Microlitres rain = run.field().stock(5, "rain");
            series.push_back({ { { "water", { priorWater, 0, tick.consumed, water } }, { "rain", { priorRain, tick.rainfall, 0, rain } } }, { }, { tick.opening, tick.rainfall, tick.consumed, tick.closing } });
            priorWater = water;
            priorRain = rain;
        });
        return series;
    };
    std::vector<BalanceTick> first = collect(), restart = collect();
    auto read = [&](uint64_t tick, bool restarted) { return (restarted ? restart : first).at(tick - 1); };
    EXPECT_EQ(auditEndurance(2, 2, read).status, Verdict::Pass);
    ++restart.at(2).classes.at("rain").closing;
    EXPECT_EQ(auditEndurance(2, 2, read).firstIssue, 3u);
}

}
