#pragma once
#include <orion/Continuity.h>

namespace orion::Tests {
inline const FieldKey measured { "plot", "position" }; ///< A mapped footprint point.
inline const FieldKey proposed { "pump", "position" }; ///< Proposed feature at the same location.
inline const FieldKey unresolved { "plot", "name" }; ///< No supporting data.
/// @brief Supply local deterministic synthetic inputs.
/// @details No external acquisition is required.
/// @return Component and source bytes.
inline Payloads inputs()
{
    return { { "supply", "water/1" }, { "foul", "sewers/2" }, { "surface", "rain/1" }, { "treatment", "process/1" },
        { "policy", "rules/1" }, { "survey", "point/2" } };
}
/// @brief Pin a restricted survey and two generations of descendants.
/// @details Public instructions are independently cleared.
/// @return Detached provenance.
inline RebuildManifest pins()
{
    RebuildManifest result;
    for (const auto& [key, bytes] : inputs()) {
        result[key] = { generationDigest(bytes), "provider", "offline/" + key, "2026-01-01", "local", "author", "grid",
            "convert/1", "review/1", { }, true, "", false };
    }
    result.at("survey").redistribute        = false;
    result.at("survey").instructions        = "obtain point";
    result.at("survey").instructionsCleared = true;
    result.at("policy").instructions        = "private";
    result.at("supply").parents["survey"]   = result.at("survey").digest;
    result.at("foul").parents["supply"]     = result.at("supply").digest;
    return result;
}
/// @brief Decode a synthetic commissioning fixture.
/// @details One active main delivers into a delayed return and one works intake.
/// @param data Verified inputs.
/// @return Independent model.
inline ContinuousPlan decode(const Payloads& data)
{
    ContinuousPlan p;
    for (const std::string key : { "supply", "foul", "surface", "treatment" })
        p.revisions[key] = generationDigest(data.at(key));
    p.frame             = "grid";
    p.policy.expected   = { 1, "generator/1", 1, generationDigest(data.at("policy")),
        { { "survey", generationDigest(data.at("survey")) } } };
    p.policy.fields     = { { "position", { FieldKind::Geometry, "m" } }, { "name", { FieldKind::Text, "1" } } };
    p.evidence.manifest = p.policy.expected;
    GeometryPath point { { 8, 3, 7 } };
    p.evidence.observations       = { { measured, "survey", "feature/1", point, "m" } };
    p.evidence.fields[proposed]   = { point, "m", EvidenceClass::Inferred, "site/1", { measured } };
    p.evidence.fields[unresolved] = { };
    p.alternatives[proposed]      = { "other" };
    p.readings[proposed]          = 22;

    p.supply.feeds = { { 1, { SupplyKind::Import, "water", 10, 6, true }, 9, EvidenceClass::Assumed, "import/1" } };

    DistributionPlan& d           = p.supply.network;
    d.graph.nodes                 = { { 1, { 0, 0, 0 }, "water", 8, 10 }, { 2, { 1, 0, 0 }, "water", 4, 20 } };
    d.graph.links                 = { { 11, 1, 2, { } } };
    d.heads                       = { { 1, { 30, 0, { }, true } }, { 2, { 10, 0, { }, { }, true } } };
    d.pipes                       = { { 11, { 1, 0.00024 } } };
    d.sites                       = { { 2, { 4, 10, 80 } } };
    p.foul.collection.network     = { { "f", "c", "s" }, { { 12, 10, 20, "f", 1 } }, { { 20, "f" } } };
    p.foul.collection.origins[10] = { { 10, { 0, 0, 0 }, "f", 5, 10 }, { 12 } };
    p.foul.routes[2]              = { 10, "f", 8000 };
    p.surface.grid                = { 0, 0, 1000, true, true };
    p.surface.tiles[7]            = p.surface.grid;
    p.surface.mask[30]            = { 7, 0, 0 };
    p.surface.storm.classes       = { "f", "c", "s" };
    p.surface.storm.patches[30]   = { 30, 1, { 2 } };
    p.treatment.stores            = { { 20, { 0, 0, 0 }, "f", 2, 6 }, { 22, { 1, 0, 0 }, "product", 0, 10 } };

    p.treatment.stages[40] = { { { ProcessKind::Wastewater, "f", "product" }, 1000 }, 20, 22, { }, 3, { true }, true };
    return p;
}
/// @brief Install an isolated project.
/// @details Use independent input pins.
/// @param store Destination.
/// @param plan Decoded opening.
inline void install(ContinuousStore& store, ContinuousPlan plan = decode(inputs()))
{
    store.install(true, pins(), inputs(), rebuildDigest(pins()), [&](const Payloads&) { return plan; });
}
/// @brief Prepare shared controls.
/// @details A dry second tick follows a wet opening.
/// @param tick Absolute tick.
/// @return All required controls.
inline ContinuousInput pulse(uint64_t tick)
{
    ContinuousInput i;
    i.weather              = { tick, "scenario", "1", EvidenceClass::Assumed, { { 7, tick == 1 ? 3 : 0 } } };
    i.collection.links     = { { 12, 5 } };
    i.collection.terminals = { { 20, 5 } };
    i.treatment.tick       = tick;
    return i;
}
}
