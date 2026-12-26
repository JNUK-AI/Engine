#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <orion/Underpass.h>
#include <stdexcept>
#include <string>
#include <unistd.h>

/// @brief Helpers for the underpass libFuzzer harness.
/// @details Provides a process-local file path and byte-by-byte payload writer.
namespace fuzz {
/// @brief Build a process-local temporary file path for fuzzed underpass input.
/// @details Uses the current process ID so concurrent workers never collide on one path.
/// @return Temporary file path under /tmp.
std::filesystem::path fuzzPath()
{
    return std::filesystem::path("/tmp")
        / ("orion_fuzz_underpass_" + std::to_string(static_cast<long>(getpid())) + ".txt");
}

/// @brief Write raw fuzzer bytes to the temporary input path.
/// @details Truncates any previous payload before writing each byte individually.
/// @param path Destination temporary file path.
/// @param data Pointer to the raw input buffer.
/// @param size Byte count in the input buffer.
void writePayload(const std::filesystem::path& path, const std::uint8_t* const data, const std::size_t size)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    for (std::size_t i = 0U; i < size; ++i)
        out.put(static_cast<char>(data[i]));
}
}

/// @brief Exercise Underpass parsing and spatial queries with libFuzzer bytes.
/// @details Writes each buffer to a process-local file, constructs an Underpass and queries cut and support methods.
/// @param data Pointer to the fuzzer input buffer.
/// @param size Number of bytes in the input buffer.
/// @return Zero as required by the libFuzzer entry contract.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* const data, const std::size_t size)
{
    if ((data == nullptr) || (size > 65536U))
        return 0;
    const std::filesystem::path path = fuzz::fuzzPath();
    fuzz::writePayload(path, data, size);
    try {
        const orion::Underpass layer(path);
        const bool isCut                  = layer.cut(0, 0);
        const std::optional<float> height = layer.support(glm::vec2(0.5f, 0.5f), 0.0f);
        if (height.has_value() && !std::isfinite(*height))
            std::abort();
        if (isCut != layer.cut(0, 0))
            std::abort();
    } catch (const std::runtime_error& error) {
        if (error.what()[0] == '\0')
            std::abort();
    }
    return 0;
}
