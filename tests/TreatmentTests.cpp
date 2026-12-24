#include <algorithm>
#include <gtest/gtest.h>
#include <orion/Treatment.h>

namespace Orion::Tests {
namespace {
    const ProcessType sewage { ProcessKind::Wastewater, "foul", "effluent" }; ///< Fictional wastewater classes.
    const ProcessType drinking { ProcessKind::Potable, "raw", "water" }; ///< Separate potable process.
    /// @brief Offer two independently attributed footprints.
    /// @details The surveyed site lacks access.
    /// @return Equal-cost alternatives.
    std::vector<FacilitySite> sites()
    {
        return { { "a", EvidenceClass::Surveyed, "survey/7", 12, false, false, 4, { sewage } }, { "b", EvidenceClass::Inferred, "siting/2", 10, true, false, 4, { sewage } } };
    }
    /// @brief Inspect simultaneous site failures.
    /// @details Exact pad equality passes for the inferred site.
    TEST(FacilityScreen, Conditions)
    {
        std::vector<FacilitySite> options = sites();
        FacilityReview review = screenFacilities(sewage, 10, options);
        EXPECT_EQ(review.ranked, (std::vector<std::string> { "b" }));
        EXPECT_TRUE(review.holds.at("a").contains(FacilityHold::Access));
        options.front().excluded = true;
        review = screenFacilities(drinking, 13, options);
        EXPECT_EQ(review.holds.at("a").size(), 4u);
        EXPECT_TRUE(review.ranked.empty());
    }
    /// @brief Preserve identity and evidence under reordering.
    /// @details A repaired site competes by key.
    TEST(FacilityRanking, Restore)
    {
        std::vector<FacilitySite> choices = sites();
        choices.front().access = true;
        std::ranges::reverse(choices);
        FacilityReview r = screenFacilities(sewage, 10, choices);
        EXPECT_EQ(r.ranked, (std::vector<std::string> { "a", "b" }));
        EXPECT_EQ(r.sites.at("a").reference, "survey/7");
        EXPECT_EQ(r.sites.at("b").basis, EvidenceClass::Inferred);
        choices.front().key = "a";
        EXPECT_THROW(screenFacilities(sewage, 10, choices), std::invalid_argument);
        choices = sites();
        choices.back().reference = "unversioned";
        EXPECT_THROW(screenFacilities(sewage, 10, choices), std::invalid_argument);
        EXPECT_EQ(screenFacilities(sewage, 10, sites()).ranked.size(), 1u);
    }
    /// @brief Model a three-slot duty with one outage.
    /// @details Combined load is eleven, plus two reserve microlitres.
    /// @return Typed catalogue and aligned profiles.
    DutyStudy duty()
    {
        return { sewage, { { 1, { 4, 1, 0 } }, { 2, { 2, 0, 4 } } }, { true, true, true }, { false, true, false }, 2, { { "small", sewage, 6 }, { "other", drinking, 7 }, { "fit", sewage, 7 }, { "large", sewage, 8 } } };
    }
    /// @brief Round coincident accepted loads once.
    /// @details Invalid and excessive loads cannot wrap.
    TEST(DutySizing, Coincidence)
    {
        DutyStudy s = duty();
        ProcessRating r = sizeTreatment(s);
        EXPECT_EQ(r.loads, (std::vector<Microlitres> { 6, 1, 4 }));
        EXPECT_EQ(r.required, 7);
        s.outages[1] = false;
        EXPECT_EQ(sizeTreatment(s).required, 5);
        s.branches.back().terminal = 1;
        EXPECT_THROW(sizeTreatment(s), std::invalid_argument);
        s = duty();
        s.branches.front().loads[0] = std::numeric_limits<Microlitres>::max();
        EXPECT_THROW(sizeTreatment(s), std::overflow_error);
        s.branches.front().loads.pop_back();
        EXPECT_THROW(sizeTreatment(s), std::invalid_argument);
    }
    /// @brief Separate capacity exhaustion from no operating window.
    /// @details Wrong-service equipment cannot satisfy a missing rating.
    TEST(ProcessCatalogue, Eligibility)
    {
        DutyStudy s = duty();
        s.duty = { false, false, false };
        EXPECT_EQ(sizeTreatment(s).status, RatingStatus::NoDuty);
        s = duty();
        EXPECT_EQ(sizeTreatment(s).selected, "fit");
        s.catalogue.back().permitted = false;
        s.catalogue[2].rating = 6;
        ProcessRating r = sizeTreatment(s);
        EXPECT_EQ(r.status, RatingStatus::Exhausted);
        EXPECT_FALSE(r.selected);
        EXPECT_EQ(r.catalogue.size(), 4u);
        s.reserve = 0;
        s.branches.clear();
        EXPECT_EQ(sizeTreatment(s).status, RatingStatus::Idle);
    }
    /// @brief Compare shifted maintenance intervals.
    /// @details Product withdrawals and feed conversion use opening stocks.
    TEST(BufferEnvelope, Order)
    {
        TreatmentRecipe recipe { sewage };
        std::vector<BufferSlot> slots { { 5, 0, 0 }, { 0, 5, 0 } };
        BufferStudy r = sizeBuffers(recipe, slots, 1, { 2, 7 }, { 1, 5 });
        EXPECT_EQ(r.feed.peak, 7);
        EXPECT_FALSE(r.feed.firstOverflow);
        EXPECT_EQ(r.product.peak, 6);
        EXPECT_EQ(r.product.firstOverflow, 2u);
        std::swap(slots[0].capacity, slots[1].capacity);
        r = sizeBuffers(recipe, slots, 1, { 2, 6 }, { 1, 6 });
        EXPECT_EQ(r.feed.peak, 5);
        EXPECT_EQ(r.product.peak, 3);
        EXPECT_FALSE(r.product.firstOverflow);
    }
    /// @brief Compare finite storage against repeated imbalance.
    /// @details A closed receiver and insufficient duty create different backlogs.
    TEST(BufferDrift, Cycles)
    {
        TreatmentRecipe recipe { sewage };
        BufferStudy r = sizeBuffers(recipe, { { 4, 4, 0 } }, 2, { 4, 4 }, { 0, 8 });
        EXPECT_EQ(r.product.drift, (std::vector<Microlitres> { 4, 4 }));
        EXPECT_EQ(r.product.closing, 8);
        EXPECT_FALSE(r.product.firstOverflow);
        r = sizeBuffers(recipe, { { 4, 3, 4 } }, 2, { 4, 4 }, { 4, 4 });
        EXPECT_EQ(r.feed.firstOverflow, 1u);
        EXPECT_EQ(r.feed.drift.back(), 1);
        r = sizeBuffers(recipe, { { 4, 4, 4 } }, 2, { 4, 4 }, { 4, 4 });
        EXPECT_EQ(r.feed.drift.back(), 0);
        EXPECT_EQ(r.product.drift.back(), 0);
    }
    /// @brief Prepare a two-product outlet with a shared quota.
    /// @details Two independent tanks start with four microlitres each.
    /// @return Versioned fictional receiver with two non-overlapping windows.
    TreatmentPlan plant()
    {
        TreatmentPlan p;
        p.stores = { { 1, { 0, 0, 0 }, "foul", 8, 10 }, { 2, { 1, 0, 0 }, "effluent", 4, 10 }, { 3, { 2, 0, 0 }, "effluent", 4, 10 }, { 4, { 3, 0, 0 }, "sludge", 0, 2 } };
        p.stages[10] = { { sewage }, 1, 2, { }, 6, { true }, true };
        p.stages[11] = { { sewage }, 1, 3, { }, 6, { true }, true };
        p.receivers[7] = { "effluent", "simulation/1", { { 1, 2, 5 }, { 4, 5, 3 } } };
        p.outlets = { { 2, 7 }, { 3, 7 } };
        return p;
    }
    /// @brief Request releases without new intake.
    /// @details Disable the stages for isolated window tests.
    /// @param tick One-based interval.
    /// @return Both requests exceed opening product.
    TreatmentInput release(uint64_t tick)
    {
        return { tick, { { 1, tick, "foul", 0 } }, { { 3, 10 }, { 2, 10 } }, { 10, 11 } };
    }
    /// @brief Omitted release authority retains all product.
    /// @details Reject incompatible interfaces and overlapping inclusive windows.
    TEST(ReleasePolicy, DefaultDenied)
    {
        TreatmentPlan p = plant();
        p.outlets.clear();
        p.receivers.clear();
        TreatmentFrame denied = TreatmentSession(p).step(release(1));
        EXPECT_EQ(denied.released.at(2), 0);
        EXPECT_EQ(denied.stock.at(3), 4);
        p = plant();
        p.receivers[7].fluid = "raw";
        EXPECT_THROW(TreatmentSession { p }, std::invalid_argument);
        p = plant();
        p.receivers[7].windows.back().first = 2;
        EXPECT_THROW(TreatmentSession { p }, std::invalid_argument);
        p = plant();
        p.receivers[7].revision.clear();
        EXPECT_THROW(TreatmentSession { p }, std::invalid_argument);
        p = plant();
        p.outlets[2] = 8;
        EXPECT_THROW(TreatmentSession { p }, std::invalid_argument);
    }
    /// @brief Spend each window once in stable order.
    /// @details Suspension does not spend a future allowance.
    TEST(ReleaseQuota, Windows)
    {
        TreatmentSession run(plant());
        TreatmentFrame r = run.step(release(1));
        EXPECT_EQ(r.released.at(2), 4);
        EXPECT_EQ(r.released.at(3), 1);
        EXPECT_EQ(r.remaining.at(7), 0);
        EXPECT_EQ(run.step(release(2)).stock.at(3), 3);
        EXPECT_EQ(run.step(release(3)).released.at(3), 0);
        TreatmentInput blocked = release(4);
        blocked.suspended.insert(7);
        EXPECT_EQ(run.step(blocked).remaining.at(7), 3);
        EXPECT_EQ(run.step(release(5)).released.at(3), 3);
        EXPECT_EQ(run.step(release(6)).released.at(3), 0);
    }
    /// @brief Constrain conversion by both output stores.
    /// @details Half the surviving volume is a secondary stream.
    TEST(ProcessSettlement, Streams)
    {
        TreatmentPlan p = plant();
        p.stages.erase(11);
        p.outlets.erase(3);
        p.stages[10].recipe = { sewage, 2500, 5000, "sludge" };
        p.stages[10].secondary = 4;
        p.stores[1].capacity = 6;
        p.stores[3].capacity = 1;
        TreatmentSession run(p);
        TreatmentInput in { 1, { { 1, 1, "foul", 0 } } };
        TreatmentFrame f = run.step(in);
        const ConversionGrant& row = f.stages.at(10);
        EXPECT_EQ(row.processed, 4);
        EXPECT_EQ(row.loss, 1);
        EXPECT_EQ(row.secondary, 1);
        EXPECT_EQ(row.product, 2);
        EXPECT_EQ(row.secondaryCarry, 5000);
        EXPECT_EQ(f.losses.at("foul"), 1);
        EXPECT_EQ(f.produced.at("sludge"), 1);
        EXPECT_EQ(f.stock.at(1), 4);
        in.tick = in.receipts.front().tick = 2;
        in.offline.insert(10);
        EXPECT_EQ(run.step(in).stages.at(10).secondaryCarry, 5000);
        p.stores[3].capacity = 2;
        p.stores[1].capacity = 5;
        EXPECT_EQ(TreatmentSession(p).step({ 1, { { 1, 1, "foul", 0 } } }).stages.at(10).processed, 2);
    }
    /// @brief Roll back the entire treatment tick on an invalid receipt.
    /// @details Shared feed and quota retry from one clean opening.
    TEST(TreatmentReceipts, Atomic)
    {
        TreatmentPlan p = plant();
        TreatmentSession run(p);
        TreatmentInput in { 1, { { 1, 1, "foul", 3 } }, { { 2, 4 } } };
        in.receipts.push_back(in.receipts.front());
        EXPECT_THROW(run.step(in), std::invalid_argument);
        in.receipts.pop_back();
        in.receipts[0].volume = 11;
        EXPECT_THROW(run.step(in), std::invalid_argument);
        in.receipts[0].volume = 3;
        in.receipts[0].tick = 2;
        EXPECT_THROW(run.step(in), std::invalid_argument);
        in.receipts[0].tick = 1;
        TreatmentFrame r = run.step(in);
        EXPECT_EQ(r.stages.at(10).processed, 6);
        EXPECT_EQ(r.stages.at(11).processed, 2);
        EXPECT_EQ(r.stock.at(1), 3);
        EXPECT_EQ(r.remaining.at(7), 1);
        EXPECT_EQ(r.stock, TreatmentSession(p).step(in).stock);
        EXPECT_THROW(run.step(in), std::invalid_argument);
    }
    /// @brief Reconcile two collectors with one constrained intake.
    /// @details Only the accepted amount arrives after the opening feed is processed.
    TEST(TreatmentReceipts, Collection)
    {
        CollectionPlan p;
        p.network = { { "foul", "combined", "rain" }, { { 10, 2, 1, "foul", 1 }, { 11, 3, 1, "foul", 1 } }, { { 1, "foul" } } };
        p.origins[2] = { { 2, { 0, 0, 0 }, "foul", 4, 5 }, { 10 } };
        p.origins[3] = { { 3, { 0, 0, 1 }, "foul", 3, 5 }, { 11 } };
        CollectionInput i;
        i.links = { { 10, 4 }, { 11, 3 } };
        i.terminals = { { 1, 5 } };
        CollectionSlot slot = CollectionSession(p).step(i);
        EXPECT_EQ(TreatmentSession(plant()).step({ 1, terminalReceipts(slot) }).stock.at(1), 5);
        ++slot.received.at(1);
        EXPECT_THROW(terminalReceipts(slot), std::invalid_argument);
    }
    /// @brief Exercise fractional conversion and duty over consecutive ticks.
    /// @details A rejected receipt cannot alter either carry or advance the clock.
    TEST(ProcessSettlement, Retry)
    {
        TreatmentPlan p = plant();
        p.stages.at(11).enabled = false;
        PlantStage& stage = p.stages.at(10);
        stage.duty = { true, false };
        stage.rating = 1;
        stage.recipe = { sewage, 5000, 5000, "sludge" };
        stage.secondary = 4;
        TreatmentSession run(p);
        for (uint64_t tick = 1; tick <= 5; ++tick) {
            TreatmentInput input { tick, { { 1, tick, "raw", 0 } } };
            EXPECT_THROW(run.step(input), std::invalid_argument);
            input.receipts.front().fluid = "foul";
            TreatmentFrame frame = run.step(input);
            EXPECT_EQ(frame.stages.at(10).processed, tick % 2);
        }
        EXPECT_EQ(run.last().stock.at(1), 5);
        EXPECT_EQ(run.last().stock.at(2), 5);
        EXPECT_EQ(run.last().stock.at(4), 1);
        EXPECT_EQ(run.last().stages.at(10).secondaryCarry, 0);
    }
    /// @brief Check a daily throughput with four unavailable hours.
    /// @details The smaller rating leaves a growing feed inventory on both days.
    TEST(BufferDrift, Outage)
    {
        DutyStudy study { sewage, { { 1, std::vector<Microlitres>(24, 186000000) } }, std::vector<bool>(24, true), std::vector<bool>(24, false), 0, { } };
        std::vector<BufferSlot> slots(24, { 186000000, 186192000, 300000000 });
        for (size_t i = 0; i < 4; ++i) {
            study.outages[i] = true;
            slots[i].capacity = 0;
        }
        EXPECT_EQ(sizeTreatment(study).required, 223200000);
        const BufferLimit feed { 186000000, 1000000000 };
        const BufferLimit product { 0, 300000000 };
        EXPECT_EQ(sizeBuffers({ sewage }, slots, 2, feed, product).feed.drift, (std::vector<Microlitres> { 740160000, 740160000 }));
        for (BufferSlot& slot : slots)
            if (slot.capacity)
                slot.capacity = 223344000;
        EXPECT_EQ(sizeBuffers({ sewage }, slots, 2, feed, product).feed.drift, (std::vector<Microlitres> { 0, 0 }));
    }
}

}
