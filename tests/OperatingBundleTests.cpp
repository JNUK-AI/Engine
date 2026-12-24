#include <gtest/gtest.h>
#include <orion/OperatingBundle.h>

namespace Orion::Tests {
namespace {
    /// @brief Assemble measured endpoints and an inferred treatment path.
    /// @details A binary fixture profile is independently pinned for offline replay.
    struct PublicationTrial {
        AssemblySnapshot assembly; ///< Independent canonical inputs.
        OperatingSettings settings; ///< Decoded fixture.
        OperatingStore store; ///< Optional overlay.
        std::string payload { "x\0y", 3 }; ///< Exact adapter bytes.
        std::string bytes; ///< Encoded publication.
        Id feed; ///< Raw storage.
        Id product; ///< Treated storage.
        Id stage; ///< Converter identity.

        /// @brief Build and install a synthetic converter.
        /// @details The feed has ten microlitres available for demand.
        PublicationTrial()
        {
            AssemblyPolicy policy;
            policy.frame = "local";
            policy.units = "m/uL";
            policy.version = "study/1";
            policy.generation.expected = { 1, "test/1", 42, generationDigest("policy"), { { "survey", generationDigest("points") }, { "design", generationDigest("paths") } } };
            policy.generation.fields = { { "position", { FieldKind::Geometry, "m" } }, { "route", { FieldKind::Geometry, "m" } } };
            policy.studies = { { "survey", { "points/1", { }, true } }, { "design", { "pipes/1", { "survey" } } } };
            policy.recipes["clean"] = { "raw", "water" };
            AssemblyStudy a, b;
            a.key = "survey";
            b.key = "design";
            a.bytes = "points";
            b.bytes = "paths";
            a.schema = "points/1";
            b.schema = "pipes/1";
            a.frame = b.frame = policy.frame;
            a.units = b.units = policy.units;
            a.version = b.version = policy.version;
            b.parents["survey"] = generationDigest(a.bytes);
            FieldKey first { "feed", "position" }, second { "product", "position" };
            a.observations = { { first, "survey", "A", GeometryPath { { 0, 0, 0 } }, "m" }, { second, "survey", "B", GeometryPath { { 2, 0, 0 } }, "m" } };
            b.ports["feed"] = { { "raw", 10, 20 }, false, true };
            b.ports["product"] = { { "water", 0, 20 }, true, false };
            b.fields[{ "stage", "route" }] = { GeometryPath { { 0, 0, 0 }, { 2, 0, 0 } }, "m", EvidenceClass::Inferred, "route/1", { first, second } };
            b.joins["stage"] = { "feed", "product", false, "clean" };
            AssemblyStore inputs;
            inputs.publish({ { a, b }, { } }, policy);
            assembly = inputs.current();
            feed = assembly->bindings.at("feed").id;
            product = assembly->bindings.at("product").id;
            stage = assembly->bindings.at("stage").id;
            settings.heads = { { feed, { 1 } }, { product, { 1 } } };
            settings.devices.stages[stage] = { feed, product, "raw", "water", 1 };
            settings.plan.works.emplace();
            settings.plan.works->recipes[stage] = { "raw", "water", true };
            settings.plan.stages[stage] = { true };
            settings.plan.routes[feed] = { product, "water", 10000 };
            bytes = encodeOperatingBundle(assembly, "trial/1", payload);
            install();
        }

        /// @brief Replay the project decoder.
        /// @details Throws on validation failure.
        /// @param base Reserved authored identities.
        void install(const BaseIdentities& base = { })
        {
            store.install(bytes, assembly, { "trial/1", generationDigest(payload), [this](std::string_view data) {
                                                EXPECT_EQ(data, payload);
                                                return settings;
                                            } },
                base);
        }
    };

    /// @brief Exercise independent byte pins.
    /// @details Corrupt one field per attempt.
    TEST(BundleEncoding, Replay)
    {
        PublicationTrial t;
        std::string valid = t.bytes;
        EXPECT_EQ(t.store.current()->bytes, valid);
        for (const std::string& marker : std::vector<std::string> { "ORION-OPERATING 1", generationDigest("points"), "trial/1", t.payload }) {
            t.bytes = valid;
            ASSERT_NE(t.bytes.find(marker), std::string::npos);
            t.bytes[t.bytes.find(marker) + marker.size() - 1] ^= 1;
            EXPECT_THROW(t.install(), std::invalid_argument);
        }
        t.bytes = valid + "x";
        EXPECT_THROW(t.install(), std::invalid_argument);
        t.bytes = valid;
        t.install();
    }
    /// @brief Enforce converter closure.
    /// @details Reject reversed and missing stages before recovery.
    TEST(BundleClosure, References)
    {
        PublicationTrial t;
        OperatingSnapshot prior = t.store.current();
        std::swap(t.settings.devices.stages.at(t.stage).from, t.settings.devices.stages.at(t.stage).to);
        EXPECT_THROW(t.install(), std::invalid_argument);
        t.settings.devices.stages.clear();
        EXPECT_THROW(t.install(), std::invalid_argument);
        EXPECT_EQ(t.store.current(), prior);
        t.settings.devices.stages[t.stage] = { t.feed, t.product, "raw", "water", 1 };
        t.install();
    }
    /// @brief Keep both authored namespaces reserved.
    /// @details No fallback ID allocation is allowed.
    TEST(InstallationConflicts, Reserved)
    {
        PublicationTrial t;
        OperatingSnapshot prior = t.store.current();
        EXPECT_THROW(t.install({ { t.feed }, { } }), std::invalid_argument);
        EXPECT_THROW(t.install({ { }, { t.stage } }), std::invalid_argument);
        EXPECT_EQ(prior, t.store.current());
        t.install();
    }
    /// @brief Retain immutable selection keys.
    /// @details Removal only affects new readers.
    TEST(InstallationReaders, Detach)
    {
        PublicationTrial t;
        OperatingSnapshot prior = t.store.current();
        t.install();
        EXPECT_NE(prior, t.store.current());
        t.store.detach();
        EXPECT_FALSE(t.store.current());
        EXPECT_EQ(prior->assembly->bindings.at("feed").id, t.feed);
        EXPECT_EQ(prior->opening.network().stock(t.feed), 10);
    }
    /// @brief Isolate asynchronous clocks.
    /// @details Paused commands are discarded.
    TEST(PlayCopies, Pause)
    {
        PublicationTrial t;
        OperatingPlay a(t.store.current()), b(t.store.current()), control(t.store.current());
        a.pause(true);
        OperationInput in;
        in.commands.stages[t.stage] = false;
        a.step(in);
        b.step(in);
        EXPECT_EQ(a.operation().last().ticks, 0u);
        a.pause(false);
        a.step();
        control.step();
        EXPECT_EQ(a.operation().network().stock(t.feed), control.operation().network().stock(t.feed));
        EXPECT_NE(a.operation().network().stock(t.feed), b.operation().network().stock(t.feed));
    }
    /// @brief Discard queued water and controls.
    /// @details The accepted publication remains byte identical.
    TEST(PlayRestart, Reset)
    {
        PublicationTrial t;
        OperatingPlay play(t.store.current());
        OperationInput in;
        in.commands.stages[t.stage] = false;
        in.commands.demand[t.feed] = 3;
        play.step(in);
        EXPECT_EQ(play.operation().last().pending.at(t.feed), 3);
        play.stop();
        EXPECT_THROW(play.step(), std::logic_error);
        play.restart();
        EXPECT_TRUE(play.operation().last().pending.at(t.feed) == 0);
        EXPECT_EQ(play.operation().last().ticks, 0u);
        play.step();
        EXPECT_EQ(play.operation().network().stock(t.feed), 0);
        EXPECT_EQ(t.store.current()->bytes, t.bytes);
    }
    /// @brief Distinguish overlapping selections.
    /// @details The inferred route retains both measured parents.
    TEST(PublicationPicks, Origins)
    {
        PublicationTrial t;
        OperatingPlay play(t.store.current());
        play.step();
        EXPECT_EQ(t.store.original({ "feed", "position" }, "survey", "A").feature, "A");
        EXPECT_THROW(t.store.original({ "feed", "position" }, "survey", "B"), std::invalid_argument);
        EXPECT_THROW(t.store.generated({ "feed", "position" }, AssemblyKind::Pipe, play), std::invalid_argument);
        EvidenceTrace trace = t.store.generated({ "stage", "route" }, AssemblyKind::Converter, play);
        EXPECT_EQ(trace.field.basis, EvidenceClass::Inferred);
        EXPECT_EQ(trace.field.method, "route/1");
        EXPECT_EQ(trace.observations.size(), 2u);
    }
    /// @brief Invalidate retained readings.
    /// @details Identical bytes still produce a new installation.
    TEST(PublicationReadings, Freshness)
    {
        PublicationTrial t;
        OperatingPlay play(t.store.current());
        auto pick = [&] { return t.store.generated({ "feed", "position" }, AssemblyKind::Port, play); };
        EXPECT_FALSE(pick().reading);
        play.step();
        EvidenceTrace trace = pick();
        EXPECT_TRUE(t.store.reading(trace, play));
        play.step();
        EXPECT_FALSE(t.store.reading(trace, play));
        trace = pick();
        play.restart();
        play.step();
        EXPECT_FALSE(t.store.reading(trace, play));
        trace = pick();
        t.install();
        EXPECT_FALSE(t.store.reading(trace, play));
        EXPECT_FALSE(pick().reading);
    }
    /// @brief Propagate a denied grandparent.
    /// @details Retrieval permission is independent.
    TEST(ExportAncestry, Branches)
    {
        Payloads data = { { "a", "secret" }, { "b", "derived" }, { "c", "bundle" }, { "d", "open" } };
        SourceManifest pins;
        for (const auto& [key, value] : data)
            pins[key] = { generationDigest(value), { }, key != "a", { } };
        pins["a"].publicInstructions = "request locally";
        pins["b"].parents = { "a" };
        pins["c"].parents = { "b", "d" };
        SharedData shared = shareOperatingData(pins, data);
        EXPECT_EQ(shared.payloads, Payloads({ { "d", "open" } }));
        EXPECT_EQ(shared.instructions.at("a"), "request locally");
        EXPECT_EQ(recoverOperatingData(shared.manifest, shared.payloads), shared.payloads);
        pins["a"].parents = { "c" };
        EXPECT_THROW(shareOperatingData(pins, data), std::invalid_argument);
        pins["a"].parents = { "missing" };
        EXPECT_THROW(shareOperatingData(pins, data), std::invalid_argument);
    }
    /// @brief Verify exact offline contents.
    /// @details Reject extras, omissions and modifications.
    TEST(SourceRecovery, Offline)
    {
        SourceManifest pins = { { "a", { generationDigest("A"), { }, false, { } } } };
        Payloads valid = { { "a", "A" } };
        EXPECT_THROW(recoverOperatingData(pins, { }), std::invalid_argument);
        EXPECT_THROW(recoverOperatingData(pins, { { "a", "B" } }), std::invalid_argument);
        EXPECT_THROW(recoverOperatingData(pins, { { "a", "A" }, { "b", "B" } }), std::invalid_argument);
        EXPECT_EQ(recoverOperatingData(pins, valid), valid);
    }
}

/// @brief Reject auxiliary device collisions and orphan cells.
/// @details These settings come from the profile outside the assembly graph.
TEST(InstallationConflicts, Equipment)
{
    PublicationTrial t;
    t.settings.devices.inlets[900] = { { 1, 2 }, t.feed, "raw", 1 };
    EXPECT_THROW(t.install({ { }, { 900 } }), std::invalid_argument);
    t.settings.devices.inlets.at(900).cell = 41;
    EXPECT_THROW(t.install(), std::invalid_argument);
    t.settings.devices.inlets.clear();
    t.install();
}

}
