#include "ContinuityFixture.h"
#include <gtest/gtest.h>
#include <orion/Commissioning.h>

namespace Orion::Tests {
namespace {
    /// @brief Define a second isolated district and a real booster.
    /// @details The control service has an independent reservoir.
    /// @param powered Whether to connect a power signal.
    /// @param data Pinned fixture payloads.
    /// @return Decoded districts.
    ContinuousPlan districts(const Payloads& data, bool powered)
    {
        ContinuousPlan p = decode(data);
        DistributionPlan& d = p.supply.network;
        d.pipes.at(11).gain = 1;
        if (powered) {
            d.pipes.at(11).power = 9;
            d.power[9] = true;
        }
        d.graph.nodes.push_back({ 3, { 3, 0, 0 }, "water", 10, 20 });
        d.graph.nodes.push_back({ 4, { 4, 0, 0 }, "water", 8, 20 });
        d.graph.links.push_back({ 14, 3, 4, { } });
        d.heads[3] = { 20 };
        d.heads[4] = { 10, 0, { }, { }, true };
        d.pipes[14] = { 1, .00024 };
        d.sites[4] = { 1, 0, 80 };
        p.supply.reserves[3] = 0;
        p.foul.routes[4] = { 0, "f", 8000 };
        return p;
    }
    /// @brief Install the districts.
    /// @details Use the original fixture pins.
    /// @param powered Whether the booster has a power signal.
    /// @return Verified opening.
    ContinuousStore town(bool powered = true)
    {
        ContinuousStore s;
        install(s, districts(inputs(), powered));
        return s;
    }
    /// @brief Build a one-tick disruption with two recovery ticks.
    /// @details Independent supply and sewer controls remain at baseline.
    /// @return Bounded challenge.
    IncidentStudy challenge()
    {
        return { rebuildDigest(pins()), IncidentKind::Pump, 11, 1, 1, 3, { 2 }, { 4 }, { pulse(1), pulse(2), pulse(3) }, 1 };
    }
    /// @brief Require a direct commissioned target.
    /// @details Replacing a booster with a valve cannot qualify the pump case.
    TEST(DirectIncident, Installed)
    {
        IncidentStudy i = challenge();
        ContinuousStore store = town();
        EXPECT_EQ(replayIncident(town(false), i).status, Verdict::Unevaluated);
        i.target = 14;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Unevaluated);
        i.target = 11;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Pass);
        i.kind = IncidentKind::Storm;
        i.target = 7;
        i.magnitude = 100;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Pass);
        i.target = 77;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Unevaluated);
        i.kind = IncidentKind::Peak;
        i.target = 2;
        i.magnitude = 5;
        EXPECT_EQ(replayIncident(store, i).samples.at(1).at(2).requested, 5);
        i.kind = IncidentKind::Drought;
        i.target = 1;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Pass);
        i.kind = IncidentKind::Leak;
        i.target = 11;
        i.magnitude = .00006;
        i.inputs.front().supply.outage.valves.insert(11);
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Unevaluated);
        i.inputs.front().supply.outage.valves.clear();
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Pass);
        ContinuousPlay play = store.start();
        ContinuousInput input = pulse(1);
        input.supply.leaks[11] = .00006;
        EXPECT_EQ(play.step(input)->supply.hydraulics.loss.at(11).accepted, 1);
        EXPECT_EQ(play.step(pulse(2))->supply.hydraulics.loss.at(11).accepted, 0);
    }
    /// @brief Exercise a powered collector lift and its independent control.
    /// @details An absent command signal cannot provide a direct outage.
    TEST(DirectIncident, LiftPower)
    {
        ContinuousStore store;
        ContinuousPlan plan = town().start().plan();
        PipeProfile pipe { 1, 3, 1, 5 };
        pipe.power = 8;
        pipe.rising = RisingMain { { "f", "c", "s" }, 1, 5, 3, 6 };
        plan.foul.authorisedLifts.insert(10);
        plan.foul.collection.origins.at(10).lift = TransferStation { { 10, 2, 0 }, pipe, true, true };
        install(store, plan);
        IncidentStudy i = challenge();
        i.kind = IncidentKind::Lift;
        i.target = 10;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Unevaluated);
        for (ContinuousInput& input : i.inputs)
            input.collection.power[8] = true;
        IncidentTrace report = replayIncident(store, i);
        EXPECT_EQ(report.status, Verdict::Pass);
        EXPECT_EQ(report.intake.at(1).at(20), 0);
        EXPECT_EQ(report.intake.at(2).at(20), 5);
    }
    /// @brief Measure loss of connectivity and recovery.
    /// @details Missing observations must not become successful controls.
    TEST(RecoveryTrace, Controls)
    {
        ContinuousStore store = town();
        IncidentStudy i = challenge();
        i.kind = IncidentKind::Valve;
        IncidentTrace trace = replayIncident(store, i);
        EXPECT_EQ(trace.status, Verdict::Pass);
        EXPECT_FALSE(trace.samples.at(1).at(2).reachable);
        EXPECT_TRUE(trace.reference.at(1).at(2).reachable);
        EXPECT_EQ(trace.recoveredAt, 2u);
        i.inputs[1].supply.outage.valves.insert(11);
        i.recoverBy = 2;
        EXPECT_NE(replayIncident(store, i).status, Verdict::Pass);
        i = challenge();
        i.affected = { 4 };
        i.controls = { 2 };
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Fail);
        i = challenge();
        i.inputs.back().supply.requests[4] = std::nullopt;
        EXPECT_EQ(replayIncident(store, i).status, Verdict::Unevaluated);
    }
    /// @brief Prepare adjacent readings in metres.
    /// @details The best fit has worse validation to expose leakage.
    /// @return Two parameter settings and one independent holdout.
    CalibrationStudy study()
    {
        return { "rules/1", "roughness", "mm", "head", "m", 0, 2, "base", 2,
            { { "a", "source", "station", 0, 10, 5, false }, { "b", "source", "station", 10, 20, 7, true } },
            { { "base", { 0, { { "a", 4 }, { "b", 7 } } } }, { "fit", { 2, { { "a", 5 }, { "b", 6 } } } } } };
    }
    /// @brief Reject aliased observations across interval partitions.
    /// @details Preserve sensitivity when no validation observation exists.
    TEST(ObservationSplit, Independence)
    {
        CalibrationStudy s = study();
        s.samples.back().first = 9;
        EXPECT_THROW(calibrate(s), std::invalid_argument);
        s = study();
        s.samples.back().measured.reset();
        CalibrationReport r = calibrate(s);
        EXPECT_EQ(r.status, Verdict::Unevaluated);
        EXPECT_EQ(r.selected, "fit");
        EXPECT_EQ(r.missing.count("b"), 1u);
        s = study();
        s.variable = "geometry";
        EXPECT_THROW(calibrate(s), std::invalid_argument);
    }
    /// @brief Choose by fitting residuals before inspecting validation.
    /// @details Hold the original observations and bounds fixed.
    TEST(BoundedCalibration, Residuals)
    {
        CalibrationStudy s = study();
        CalibrationReport r = calibrate(s);
        EXPECT_EQ(r.selected, "fit");
        EXPECT_EQ(r.scores.at("fit").validation, 1);
        EXPECT_EQ(r.scores.at("base").fitting, 1);
        EXPECT_EQ(r.status, Verdict::Pass);
        s.tolerance = .5;
        EXPECT_EQ(calibrate(s).status, Verdict::Fail);
        s.candidates.at("fit").setting = 3;
        EXPECT_THROW(calibrate(s), std::invalid_argument);
        EXPECT_EQ(r.study.samples.back().measured, 7);
    }
    /// @brief Exercise real dispatch on a deliberately reduced horizon.
    /// @details A full qualification cannot be obtained from this small fixture.
    TEST(DispatchHorizon, Truncated)
    {
        ContinuousStore s = town();
        auto forcing = [](uint64_t tick, bool) { return std::optional<ContinuousInput>(pulse(tick)); };
        DispatchAudit r = auditContinuous(s, 3, forcing);
        EXPECT_EQ(r.status, Verdict::Unevaluated);
        EXPECT_EQ(r.ticks, 3u);
        EXPECT_EQ(r.firstIssue, 4u);
        EXPECT_FALSE(fullHorizon(10367999));
        EXPECT_TRUE(fullHorizon(10368000));
        r = auditContinuous(s, 10368000, [](uint64_t tick, bool second) -> std::optional<ContinuousInput> {
            if (second && tick == 2)
                return std::nullopt;
            return pulse(tick);
        });
        EXPECT_EQ(r.firstIssue, 2u);
        EXPECT_EQ(r.status, Verdict::Unevaluated);
    }
    /// @brief Retain class discrepancies and carry divergence.
    /// @details Label an injected comparison at the first midnight boundary.
    TEST(DispatchBalance, Midnight)
    {
        ContinuousStore s = town();
        ContinuousPlay run = s.start();
        run.step(pulse(1));
        DispatchPoint a = dispatchPoint(run, { });
        EXPECT_TRUE(balancedTick(a.ledger));
        a.tick = 5184000;
        DispatchPoint b = a;
        ++b.ledger.classes.at("f").closing;
        --b.ledger.classes.at("water").closing;
        EXPECT_FALSE(balancedTick(b.ledger));
        EXPECT_FALSE(matchesDispatch(a, b));
        b = a;
        ++b.fractions.front();
        EXPECT_FALSE(matchesDispatch(a, b));
        b = a;
        ++b.queued.at(2);
        EXPECT_FALSE(matchesDispatch(a, b));
        EXPECT_TRUE(matchesDispatch(a, a));
        DispatchAudit r = auditContinuous(s, 3, [](uint64_t tick, bool second) {
            ContinuousInput i = pulse(tick);
            if (tick == 2 && second)
                i.treatment.offline.insert(40);
            return std::optional<ContinuousInput>(i);
        });
        EXPECT_EQ(r.status, Verdict::Fail);
        EXPECT_EQ(r.firstIssue, 2u);
    }
    /// @brief Check surface conversion and a planned treatment stop.
    /// @details Typed combined capture cannot exceed total intake.
    TEST(DispatchBalance, Combined)
    {
        ContinuousPlan plan = decode(inputs());
        plan.surface.storm.patches.at(30).terrain.target = DrainTarget::Inlet;
        plan.surface.storm.ports = { { 90, { 0, 0, 0 }, "c", 0, 8 } };
        plan.surface.combined.insert(90);
        plan.surface.storm.inlets[5] = { 30, 90, EvidenceClass::Inferred, true, 6 };
        ContinuousStore store;
        install(store, plan);
        ContinuousPlay run = store.start();
        run.step(pulse(1));
        DispatchPoint first = dispatchPoint(run, nullptr);
        EXPECT_EQ(first.storm.combinedCapture, 3);
        EXPECT_TRUE(balancedTick(first.ledger));
        ContinuousInput next = pulse(2);
        next.treatment.offline.insert(40);
        run.step(next);
        DispatchPoint second = dispatchPoint(run, &first);
        EXPECT_TRUE(balancedTick(second.ledger));
        ++second.storm.combinedCapture;
        EXPECT_FALSE(second.storm.balanced());
    }
    /// @brief Declare comparable fresh-process workloads.
    /// @details Four supply and two treatment nodes plus one origin and one storm patch.
    /// @return Candidate and stress controls with inclusive ceilings.
    WorkloadPolicy workloads()
    {
        TrialSpec spec { rebuildDigest(pins()), "build", "cpu", "headless", 8, 4, 1, 2 };
        TrialSpec stress = spec;
        stress.version = generationDigest("dense");
        stress.nodes = 9;
        return { spec, stress, 2, { 20, 30, 40 }, 50 };
    }
    /// @brief Load an independent stress fixture.
    /// @details A second sampled patch changes the installed workload and its source digest.
    /// @return A verified installation.
    ContinuousStore dense()
    {
        RebuildManifest manifest = pins();
        Payloads data = inputs();
        data.at("surface") = "rain/2";
        manifest.at("surface").digest = generationDigest(data.at("surface"));
        ContinuousStore store;
        store.install(true, manifest, data, rebuildDigest(manifest), [](const Payloads& bytes) {
            ContinuousPlan plan = districts(bytes, true);
            plan.surface.mask[31] = { 7, 1, 0 };
            plan.surface.storm.patches[31] = { 31, 1, { 2 } };
            return plan;
        });
        return store;
    }
    /// @brief Exercise actual generation, installation and full stepping in a child.
    /// @details Mismatched graph identity invalidates measurement.
    TEST(WorkloadIdentity, Processes)
    {
        WorkloadPolicy policy = workloads();
        policy.stress.version = dense().digest();
        EXPECT_THROW(measureContinuous(policy.stress, [] { }, [] { return town(); }, pulse), std::runtime_error);
        policy.limits = { UINT64_MAX, UINT64_MAX, UINT64_MAX };
        policy.loadingNs = UINT64_MAX;
        std::vector<RegionalTrial> candidate;
        std::vector<RegionalTrial> stress;
        for (size_t i = 0; i < policy.processes; ++i) {
            candidate.push_back(measureContinuous(policy.candidate, [] { }, [] { return town(); }, pulse));
            stress.push_back(measureContinuous(policy.stress, [] { }, dense, pulse));
        }
        EXPECT_EQ(qualifyWorkloads(policy, candidate, stress).status, Verdict::Pass);
    }
    /// @brief Check all four limits and incomplete series.
    /// @details Process reuse across workloads cannot qualify independent trials.
    TEST(WorkloadLimits, Series)
    {
        WorkloadPolicy p = workloads();
        std::vector<RegionalTrial> a { { p.candidate, 1, 20, 50, 30, { 40, 40 } }, { p.candidate, 2, 20, 50, 30, { 40, 40 } } };
        std::vector<RegionalTrial> b { { p.stress, 3, 20, 50, 30, { 40, 40 } }, { p.stress, 4, 20, 50, 30, { 40, 40 } } };
        EXPECT_EQ(qualifyWorkloads(p, a, b).status, Verdict::Pass);
        for (int k = 0; k < 4; ++k) {
            std::vector<RegionalTrial> copy = a;
            if (k == 0)
                copy.front().generationNs = 21;
            if (k == 1)
                copy.front().peakBytes = 31;
            if (k == 2)
                copy.front().steps[0] = 41;
            if (k == 3)
                copy.front().loadingNs = 51;
            EXPECT_EQ(qualifyWorkloads(p, copy, b).status, Verdict::Fail);
        }
        b.back().process = 1;
        EXPECT_EQ(qualifyWorkloads(p, a, b).status, Verdict::Unevaluated);
        b.back().process = 4;
        b.back().spec.renderer = "hardware";
        EXPECT_EQ(qualifyWorkloads(p, a, b).status, Verdict::Unevaluated);
        b.back().spec = p.stress;
        b.back().steps.pop_back();
        EXPECT_EQ(qualifyWorkloads(p, a, b).status, Verdict::Unevaluated);
    }
    /// @brief Pin one pass for each mandatory commissioning category.
    /// @details Use exact report contents independently of their status.
    /// @param records Destination for a complete submission.
    /// @return Trust inputs for the installed fixture.
    CommissionPolicy policyFor(EvidenceSet& records)
    {
        CommissionPolicy p { { generationDigest("policy"), rebuildDigest(pins()), generationDigest("sources") }, { { 2, "west" }, { 4, "east" } }, { } };
        for (const std::string name : { "incidents", "districts", "endurance", "workload" }) {
            ReportKey key { name == "workload" ? ReportKind::Benchmark : ReportKind::Scenario, name };
            records[key] = { p.identity, Verdict::Pass, name };
            p.mandatory[key] = reportDigest(key, records[key]);
        }
        return p;
    }
    /// @brief Reject stale and missing inventory evidence.
    /// @details Replacing a pass without reapproval invalidates the pin.
    TEST(CommissionPins, Integrity)
    {
        ContinuousStore store = town();
        EvidenceSet e;
        CommissionPolicy p = policyFor(e);
        EXPECT_EQ(commission(store, p, p.services, e, { }).status, Verdict::Pass);
        DistrictRegister partial = p.services;
        partial.erase(4);
        EXPECT_EQ(commission(store, p, partial, e, { }).status, Verdict::Unevaluated);
        e.begin()->second.bytes += "!";
        EXPECT_EQ(commission(store, p, p.services, e, { }).status, Verdict::Unevaluated);
    }
    /// @brief Preserve known failures with incomplete and optional evidence.
    /// @details The decision never installs a replacement.
    TEST(CommissionOutcome, Precedence)
    {
        ContinuousStore store = town();
        EvidenceSet e;
        CommissionPolicy p = policyFor(e);
        ReportKey key = e.begin()->first;
        e.at(key).status = Verdict::Fail;
        p.mandatory[key] = reportDigest(key, e.at(key));
        e.erase({ ReportKind::Benchmark, "workload" });
        e[{ ReportKind::Scenario, "sensitivity" }] = { p.identity, Verdict::Fail, "optional" };
        CommissionReview r = commission(store, p, p.services, e, { "unverified capacity" });
        EXPECT_EQ(r.status, Verdict::Fail);
        EXPECT_EQ(r.record.failed.size(), 1u);
        EXPECT_EQ(r.record.unevaluated.size(), 1u);
        EXPECT_EQ(r.optional.size(), 1u);
        EXPECT_EQ(r.risks.size(), 1u);
        EXPECT_EQ(store.digest(), p.identity.candidate);
    }
}

}
