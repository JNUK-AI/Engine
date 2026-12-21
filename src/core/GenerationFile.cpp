#include "GenerationInternal.h"
#include "Publication.h"
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

namespace Orion {
namespace {
    /// @brief Write a tagged value without losing numeric precision.
    /// @details The stream uses the classic locale and round-trip precision.
    /// @param out Candidate payload.
    /// @param value Validated attribute or original observation.
    void writeValue(std::ostream& out, const FieldValue& value)
    {
        if (const double* number = std::get_if<double>(&value))
            out << " number " << *number;
        else if (const std::string* text = std::get_if<std::string>(&value))
            out << " text " << std::quoted(*text);
        else if (const GeometryPath* path = std::get_if<GeometryPath>(&value)) {
            out << " geometry " << path->size();
            for (const glm::dvec3& point : *path)
                out << ' ' << point.x << ' ' << point.y << ' ' << point.z;
        } else
            out << " unknown";
        out << '\n';
    }

    /// @brief Encode a complete canonical plan.
    /// @details The payload includes ordered evidence, selected fields and semantic graph keys.
    /// @param run Candidate to receive the digest and file bytes.
    void encode(GenerationRun& run)
    {
        const GenerationPlan& plan = run.plan;
        const GenerationManifest& manifest = plan.manifest;
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << std::setprecision(std::numeric_limits<double>::max_digits10);
        out << manifest.schema << ' ' << std::quoted(manifest.generator) << ' ' << manifest.seed << ' ' << manifest.profileDigest << '\n';
        for (const auto& [name, digest] : manifest.inputDigests)
            out << "input " << std::quoted(name) << ' ' << digest << '\n';
        for (const SourceObservation& observation : plan.observations) {
            out << "source " << std::quoted(observation.key.asset) << ' ' << std::quoted(observation.key.field) << ' ' << std::quoted(observation.dataset) << ' ' << std::quoted(observation.feature) << ' ' << std::quoted(observation.units);
            writeValue(out, observation.value);
        }
        for (const auto& [key, field] : plan.fields) {
            out << "field " << std::quoted(key.asset) << ' ' << std::quoted(key.field) << ' ' << (field.basis ? static_cast<int>(*field.basis) : -1) << ' ' << std::quoted(field.units) << ' ' << std::quoted(field.method) << ' ' << field.parents.size();
            for (const FieldKey& parent : field.parents)
                out << ' ' << std::quoted(parent.asset) << ' ' << std::quoted(parent.field);
            writeValue(out, field.value);
        }
        for (const auto& [name, port] : plan.ports)
            out << "port " << std::quoted(name) << ' ' << std::quoted(port.service) << ' ' << port.initial << ' ' << port.capacity << ' ' << std::quoted(port.fluid) << '\n';
        for (const auto& [name, pipe] : plan.pipes)
            out << "pipe " << std::quoted(name) << ' ' << std::quoted(pipe.from) << ' ' << std::quoted(pipe.to) << ' ' << pipe.reversible << '\n';
        out << "end\n";
        run.outputDigest = generationDigest(out.view());
        run.bytes = "ORION-GENERATION " + run.outputDigest + "\n";
        run.bytes += out.view();
    }

    /// @brief Read a single tagged attribute value.
    /// @details Grow collections only after successful extraction. The caller enables stream exceptions.
    /// @param input Remaining canonical payload.
    /// @return Value or monostate for an unknown field.
    FieldValue readValue(std::istream& input)
    {
        std::string tag;
        input >> tag;
        if (tag == "unknown")
            return { };
        if (tag == "number") {
            double value;
            input >> value;
            return value;
        }
        if (tag == "text") {
            std::string text;
            input >> std::quoted(text);
            return text;
        }
        if (tag != "geometry")
            throw std::invalid_argument("Invalid generation value tag");
        size_t count;
        input >> count;
        GeometryPath path;
        for (size_t i = 0; i < count; ++i) {
            glm::dvec3 p;
            input >> p.x >> p.y >> p.z;
            path.push_back(p);
        }
        return path;
    }

    /// @brief Parse a checked bundle payload into a disposable plan.
    /// @details Reject malformed or incomplete records. Canonical re-encoding detects
    /// duplicate map keys, unexpected ordering and trailing bytes.
    /// @param payload Bytes following the digest header.
    /// @return Decoded plan still requiring validation.
    GenerationPlan decode(std::string payload)
    {
        std::istringstream input(std::move(payload));
        input.imbue(std::locale::classic());
        input.exceptions(std::ios::failbit | std::ios::badbit);
        GenerationPlan plan;
        GenerationManifest& manifest = plan.manifest;
        input >> manifest.schema >> std::quoted(manifest.generator) >> manifest.seed >> manifest.profileDigest;
        for (;;) {
            std::string tag, name;
            input >> tag;
            if (tag == "end")
                return plan;
            input >> std::quoted(name);
            if (tag == "input")
                input >> manifest.inputDigests[name];
            else if (tag == "source") {
                SourceObservation item;
                item.key.asset = name;
                input >> std::quoted(item.key.field) >> std::quoted(item.dataset) >> std::quoted(item.feature) >> std::quoted(item.units);
                item.value = readValue(input);
                plan.observations.push_back(std::move(item));
            } else if (tag == "field") {
                FieldKey key { name, { } };
                int basis;
                size_t count;
                AttributeEvidence field;
                input >> std::quoted(key.field) >> basis >> std::quoted(field.units) >> std::quoted(field.method) >> count;
                if (basis != -1)
                    field.basis = static_cast<EvidenceClass>(basis);
                for (size_t i = 0; i < count; ++i) {
                    FieldKey parent;
                    input >> std::quoted(parent.asset) >> std::quoted(parent.field);
                    field.parents.push_back(std::move(parent));
                }
                field.value = readValue(input);
                plan.fields.emplace(std::move(key), std::move(field));
            } else if (tag == "port") {
                GeneratedPort& port = plan.ports[name];
                input >> std::quoted(port.service) >> port.initial >> port.capacity >> std::quoted(port.fluid);
            } else if (tag == "pipe") {
                GeneratedPipe& pipe = plan.pipes[name];
                input >> std::quoted(pipe.from) >> std::quoted(pipe.to) >> pipe.reversible;
            } else
                throw std::invalid_argument("Unexpected generation record");
        }
    }
}

void GenerationStore::publish(GenerationPlan plan, const GenerationPolicy& policy, const std::filesystem::path& path)
{
    auto run = std::make_shared<GenerationRun>(prepareGeneration(std::move(plan), policy));
    encode(*run);
    if (!path.empty())
        publishFile(path, run->bytes);
    m_current = std::move(run);
}

void GenerationStore::load(const std::filesystem::path& path, const GenerationPolicy& policy)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("Cannot read generation bundle " + path.string());
    std::string bytes { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    size_t newline = bytes.find('\n');
    if (newline == std::string::npos || bytes.substr(0, newline) != "ORION-GENERATION " + generationDigest(std::string_view(bytes).substr(newline + 1)))
        throw std::invalid_argument("Invalid generation digest");
    GenerationPlan plan;
    try {
        plan = decode(bytes.substr(newline + 1));
    } catch (const std::ios_base::failure&) {
        throw std::invalid_argument("Malformed generation payload");
    }
    GenerationStore candidate;
    candidate.publish(std::move(plan), policy);
    if (candidate.current()->bytes != bytes)
        throw std::invalid_argument("Noncanonical generation payload");
    m_current = candidate.current();
}
}
