#include <gtest/gtest.h>
#include <orion/Validation.h>

namespace orion::Tests {
namespace {
/// @brief Make a triangle with a prescribed source and sink.
/// @details Six metres of head produce two equal branch flows at junction two.
/// @return Independent opening state.
HydraulicNetwork triangle()
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "water", 500000, 1000000 }, { 2, { 1, 0, 0 }, "water", 500000, 1000000 },
                             { 3, { 2, 0, 0 }, "water", 500000, 1000000 } },
        { { 7, 1, 2, { }, true }, { 8, 3, 2, { }, true }, { 9, 1, 3, { }, true } } };
    return HydraulicNetwork(
        graph, { { 1, { 6 } }, { 2, { 0 } }, { 3, { 0 } } }, { { 7, { 1, 10 } }, { 8, { 1, 10 } }, { 9, { 2, 10 } } });
}
/// @brief Build one mixed feature and an unresolved observation.
/// @details The survey reference is a transitive parent of the inferred route.
/// @return Detached generation evidence.
GenerationSnapshot evidence()
{
    auto run                = std::make_shared<GenerationRun>();
    run->outputDigest       = "example";
    run->ids["pipe"]        = 8;
    run->plan.pipes["pipe"] = { "a", "b", true };
    FieldKey diameter { "pipe", "diameter" }, radius { "pipe", "radius" }, route { "pipe", "route" };
    run->plan.observations.push_back({ diameter, "survey", "survey-1", 2.0, "m" });
    run->plan.fields[diameter] = { 2.0, "m", EvidenceClass::Surveyed };
    run->plan.fields[radius]   = { 1.0, "m", EvidenceClass::Derived, "half", { diameter } };
    run->plan.fields[route]
        = { GeometryPath { { 0, 0, 0 }, { 1, 0, 0 } }, "m", EvidenceClass::Inferred, "rule-v1", { radius } };
    FieldKey disputed { "site", "route" };
    run->plan.fields[disputed] = { };
    run->plan.observations.push_back({ disputed, "atlas", "site-1", std::string("unknown"), "" });
    run->review.insert(disputed);
    return run;
}
}
/// @brief Compare the loop with its analytic solution.
/// @details Two paths carry three litres per second each. Default heads stay prescribed.
TEST(NetworkBalance, Parallel)
{
    HydraulicNetwork run = triangle(), legacy = run;
    BalanceProfile profile { { { 2, 0 } } };
    BalanceReport result = balanceStep(run, profile);
    ASSERT_EQ(result.status, SolveStatus::Converged);
    EXPECT_NEAR(run.pressure(2), 3, 0.0001);
    EXPECT_EQ(run.last().flow.at(7).accepted, 50000);
    EXPECT_EQ(run.last().flow.at(8).accepted, -50000);
    EXPECT_EQ(run.last().flow.at(9).accepted, 50000);
    legacy.step();
    EXPECT_EQ(legacy.pressure(2), 0);
    EXPECT_EQ(legacy.last().flow.at(7).accepted, 100000);
}

/// @brief Resolve adjacent unknowns in a branched network.
/// @details Both leaf demands draw from the common trunk.
TEST(NetworkBalance, Branch)
{
    UtilityGraph graph { { { 1, { 0, 0, 0 }, "w", 500000, 1000000 }, { 2, { 1, 0, 0 }, "w", 500000, 1000000 },
                             { 3, { 2, 0, 0 }, "w", 500000, 1000000 }, { 4, { 1, 0, 1 }, "w", 500000, 1000000 } },
        { { 1, 1, 2, { }, true }, { 2, 2, 3, { }, true }, { 3, 2, 4, { }, true } } };
    HydraulicNetwork run(graph, { { 1, { 9 } }, { 2, { 2 } }, { 3, { 1 } }, { 4, { 0 } } },
        { { 1, { 1, 10 } }, { 2, { 1, 10 } }, { 3, { 1, 10 } } });
    HydraulicCommands in;
    in.demand = { { 3, 50000 }, { 4, 50000 } };
    BalanceProfile profile { { { 2, 0 }, { 3, 0 }, { 4, 0 } }, 2, 0.0001, 200 };
    ASSERT_EQ(balanceStep(run, profile, in).status, SolveStatus::Converged);
    EXPECT_NEAR(run.pressure(2), 3, 0.001);
    EXPECT_NEAR(run.pressure(3), 0, 0.001);
    EXPECT_NEAR(run.pressure(4), 0, 0.001);
}
/// @brief Bound signed storage changes and head mismatch.
/// @details A stock-limited upstream port cannot meet its linear rate.
TEST(BalanceResiduals, Storage)
{
    HydraulicNetwork run = triangle();
    BalanceProfile p { { { 2, 20000 } } };
    BalanceReport solution = balanceStep(run, p);
    ASSERT_EQ(solution.status, SolveStatus::Converged);
    EXPECT_NEAR(run.pressure(2), 2.4, 0.0001);
    EXPECT_NEAR(run.stock(2), 520000, 1);
    EXPECT_EQ(solution.head.size(), 3u);
    HydraulicCommands in;
    in.demand[1]         = run.stock(1);
    p.iterations         = 1;
    p.volumeTolerance    = 1000000;
    BalanceReport failed = balanceStep(run, p, in);
    EXPECT_EQ(failed.status, SolveStatus::Exhausted);
    EXPECT_TRUE(failed.links.contains(7));
    EXPECT_EQ(run.snapshot()->step, 1u);
}
/// @brief Refuse singular or malformed studies.
/// @details Closed links cannot anchor a component.
TEST(SolverLimits, Anchors)
{
    HydraulicNetwork run = triangle();
    BalanceProfile p { { { 1, 0 }, { 2, 0 }, { 3, 0 } } };
    EXPECT_EQ(balanceStep(run, p).nodes.size(), 3u);
    p.changes = { { 2, 0 } };
    HydraulicCommands in;
    in.openings = { { 7, 0 }, { 8, 0 } };
    EXPECT_EQ(balanceStep(run, p, in).status, SolveStatus::Singular);
    p.headTolerance = NAN;
    EXPECT_EQ(balanceStep(run, p).status, SolveStatus::Invalid);
    p.headTolerance = 0.0001;
    p.iterations    = 0;
    EXPECT_EQ(balanceStep(run, p).status, SolveStatus::Invalid);
    p.iterations = 10;
    EXPECT_EQ(balanceStep(run, p).status, SolveStatus::Converged);
}
/// @brief Never publish an exhausted trial.
/// @details Rain and queues are staged again from the opening session on retry.
TEST(SolverRollback, Operation)
{
    OperationPlan plan;
    plan.routes[1] = { 3, "water", 5000 };
    WaterOperation run(triangle(), plan, FloodField({ { 1, { 0 } } }, { }, "rain"));
    OperationInput in;
    in.depths[1]          = 100;
    in.commands.demand[1] = 40;
    BalanceProfile p { { { 2, 0 } }, 1, 0.0001, 1 };
    BalanceReport failure = balanceStep(run, p, in);
    EXPECT_EQ(failure.status, SolveStatus::Exhausted);
    EXPECT_EQ(failure.volume.at(2), 100000);
    EXPECT_EQ(run.last().ticks, 0u);
    EXPECT_EQ(run.field().volume(), 0);
    p.iterations = 10;
    ASSERT_EQ(balanceStep(run, p, in).status, SolveStatus::Converged);
    EXPECT_EQ(run.last().ticks, 1u);
    EXPECT_EQ(run.last().pending.at(1), 20);
    EXPECT_EQ(run.field().volume(), 100);
}
/// @brief Preserve stable identities across independent violations.
/// @details Include coverage and pressure extremes in the report.
TEST(ScenarioValidation, Violations)
{
    ScenarioLimits limits { 1., 0, 0, 0, 5, 20, 0 };
    ScenarioReport report = assessScenario(
        "storm", { { 4, { true, true, 10, 10, 0, 5, 0 } }, { 7, { false, false, 10, 6, 3, 21, -2 } } }, limits);
    EXPECT_EQ(report.status, Verdict::Fail);
    EXPECT_EQ(report.coverage, 0.5);
    EXPECT_EQ(report.unserved, 4);
    EXPECT_EQ(report.low, 5);
    EXPECT_EQ(report.high, 21);
    EXPECT_TRUE(report.unreachable.contains(7));
    EXPECT_TRUE(report.overloaded.contains(7));
    EXPECT_EQ(report.failed.at(7).size(), 6u);
    EXPECT_FALSE(report.failed.contains(4));
    std::map<Id, SiteSample> samples = report.samples;
    samples.at(4).covered.reset();
    ScenarioReport partial = assessScenario("storm", samples, limits);
    EXPECT_FALSE(partial.coverage.has_value());
    EXPECT_TRUE(partial.missing.at(4).contains("coverage"));
    EXPECT_TRUE(partial.failed.at(7).contains("conservation"));
    EXPECT_EQ(partial.status, Verdict::Fail);
}
/// @brief Keep missing evidence distinct from a measured zero.
/// @details Threshold equality passes and hard failures remain visible.
TEST(ScenarioLimits, Equality)
{
    ScenarioLimits limits { 1., 0, 0, 0, 5, 20, 0 };
    std::map<Id, SiteSample> sites { { 1, { true, true, 10, 10, 0, 5, 0 } } };
    EXPECT_EQ(assessScenario("peak", sites, limits).status, Verdict::Pass);
    sites.at(1).pressure.reset();
    EXPECT_EQ(assessScenario("peak", sites, limits).status, Verdict::Unevaluated);
    sites.at(1).served = 0;
    EXPECT_EQ(assessScenario("peak", sites, limits).status, Verdict::Fail);
    EXPECT_EQ(assessScenario("peak", sites, { }).status, Verdict::Unevaluated);
    EXPECT_EQ(assessScenario("peak", { }, limits).status, Verdict::Unevaluated);
    sites.at(1).served   = 10;
    sites.at(1).pressure = 22;
    limits.minimum.reset();
    EXPECT_EQ(assessScenario("peak", sites, limits).status, Verdict::Fail);
    sites.at(1).served = 11;
    EXPECT_THROW(assessScenario("peak", sites, limits), std::invalid_argument);
}
/// @brief Execute identical workloads with and without measurement.
/// @details Warm-up affects state but is absent from recorded samples.
TEST(GenerationBudgets, Workloads)
{
    for (int size : { 1, 1000 }) {
        Workload work { "graph-v1", "test machine", 2, 5 };
        std::vector<int> nodes;
        auto generate = [&] { nodes.assign(static_cast<unsigned long>(size), 0); };
        auto tick     = [&] {
            for (int& value : nodes)
                ++value;
        };
        Measurements data = measureWorkload(work, generate, tick);
        EXPECT_EQ(data.steps.size(), 5u);
        EXPECT_GT(data.peakBytes.value(), 0u);
        EXPECT_TRUE(data.generationNs.has_value());
        std::vector<int> reference = nodes;
        EXPECT_TRUE(measureWorkload(work, generate, tick, false).steps.empty());
        EXPECT_EQ(reference, nodes);
        EXPECT_EQ(nodes.front(), 7);
    }
}
/// @brief Check nearest rank and each limit separately.
/// @details A partial sample cannot establish a pass.
TEST(LatencyDistribution, Rank)
{
    Measurements data { { "v2", "machine", 0, 20 }, 10, 100, { } };
    for (unsigned i = 20; i > 0; --i)
        data.steps.push_back(i);
    PerformanceReport report = assessPerformance(data, { 10, 100, 19 });
    EXPECT_EQ(report.status, Verdict::Pass);
    EXPECT_EQ(report.median, 10u);
    EXPECT_EQ(report.p95, 19u);
    EXPECT_EQ(report.maximum, 20u);
    EXPECT_EQ(assessPerformance(data, { 9, 100, 19 }).status, Verdict::Fail);
    EXPECT_EQ(assessPerformance(data, { 10, 99, 19 }).status, Verdict::Fail);
    EXPECT_EQ(assessPerformance(data, { 10, 100, 18 }).status, Verdict::Fail);
    EXPECT_EQ(assessPerformance(data, { }).status, Verdict::Unevaluated);
    data.steps.pop_back();
    EXPECT_EQ(assessPerformance(data, { 10, 100, 19 }).status, Verdict::Unevaluated);
}
/// @brief Filter individual fields on a mixed feature.
/// @details Unknown fields remain independent of service selection.
TEST(EvidenceSelection, Mixed)
{
    GenerationSnapshot run = evidence();
    std::map<Id, FeaturePick> picks { { 9, { "pipe", "storm" } }, { 10, { "site", "storm" } } };
    EvidenceFilter filter;
    filter.classes = { EvidenceClass::Surveyed };
    EXPECT_TRUE(selectEvidence(run, picks, "route", filter).empty());
    EXPECT_TRUE(selectEvidence(run, picks, "diameter", filter).contains(9));
    filter.classes = { std::nullopt };
    EXPECT_TRUE(selectEvidence(run, picks, "route", filter).contains(10));
    filter.services = { "foul" };
    EXPECT_TRUE(selectEvidence(run, picks, "route", filter).empty());
}
/// @brief Keep overlapping picks and the original run unchanged.
/// @details Inspection has no update or terrain access.
TEST(InspectionIsolation, Restore)
{
    GenerationSnapshot run   = evidence();
    HydraulicNetwork network = triangle();
    network.step();
    std::map<Id, FeaturePick> picks { { 11, { "pipe", "w" } }, { 12, { "site", "w" } } };
    EXPECT_EQ(selectEvidence(run, picks, "route", { }).size(), 2u);
    EXPECT_EQ(picks.size(), 2u);
    EXPECT_EQ(network.snapshot()->step, 1u);
    EXPECT_EQ(run->plan.fields.size(), 4u);
}
/// @brief Follow transitive field parents to source observations.
/// @details An unresolved observation retains review status.
TEST(DiagnosticTrace, Parents)
{
    GenerationSnapshot run = evidence();
    EvidenceTrace trace    = selectEvidence(run, { { 1, { "pipe", "w" } } }, "route", { }).at(1);
    EXPECT_EQ(trace.parents.size(), 2u);
    EXPECT_EQ(trace.observations.at(0).feature, "survey-1");
    EXPECT_EQ(trace.run->outputDigest, "example");
    EXPECT_EQ(trace.field.method, "rule-v1");
    EXPECT_TRUE(selectEvidence(run, { { 2, { "site", "w" } } }, "route", { }).at(2).review);
}
/// @brief Retain signed readings apart from field evidence.
/// @details Session, step and generation changes invalidate liveness.
TEST(ReadingLifetime, Restart)
{
    GenerationSnapshot run = evidence();
    HydraulicNetwork water = triangle();
    water.step();
    InspectionFrame frame { run, "A", water.snapshot() };
    EvidenceTrace trace = selectEvidence(run, { { 1, { "pipe", "w" } } }, "route", { }, frame).at(1);
    ASSERT_TRUE(trace.current(frame));
    EXPECT_EQ(trace.reading->value, 0);
    EXPECT_EQ(trace.reading->units, "L");
    HydraulicCommands in;
    in.heads[2] = 3;
    water.step(in);
    frame.snapshot = water.snapshot();
    EXPECT_FALSE(trace.current(frame));
    trace = selectEvidence(run, { { 1, { "pipe", "w" } } }, "route", { }, frame).at(1);
    EXPECT_LT(trace.reading->value, 0);
    frame.session = "B";
    EXPECT_FALSE(trace.current(frame));
    frame.run = evidence();
    EXPECT_FALSE(selectEvidence(run, { { 1, { "pipe", "w" } } }, "route", { }, frame).at(1).reading);
}

/// @brief Stop when unchanged heads cannot correct a stock-limited pipe.
/// @details A separate free branch remains balanced. Restoring stock access permits retry.
TEST(SolverLimits, FixedPoint)
{
    HydraulicNetwork run = triangle();
    BalanceProfile p { { { 2, 0 } } };
    HydraulicCommands in;
    in.demand[1]         = run.stock(1);
    BalanceReport report = balanceStep(run, p, in);
    EXPECT_EQ(report.status, SolveStatus::Exhausted);
    EXPECT_EQ(report.trials, 1u);
    EXPECT_EQ(run.stock(1), 500000);
    EXPECT_EQ(balanceStep(run, p).status, SolveStatus::Converged);
}

}
