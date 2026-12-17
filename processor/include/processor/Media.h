#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

/// Stateless operations and per-stream codecs for self-contained QuickTime media.
namespace Engine::Media {

/// Owned binary data, in file order for encoded samples.
using Bytes = std::vector<uint8_t>;
/// Read-only bytes borrowed only for the duration of a call.
using ByteView = std::span<const uint8_t>;
/// Interleaved normalized floating-point PCM in channel order.
using AudioFrame = std::vector<float>;

/// Classifies errors without requiring clients to parse diagnostic text.
enum class ErrorCode {
    InvalidArgument, ///< Caller supplied inconsistent frame or format data.
    InvalidState, ///< Operation requires a different stream history.
    InvalidData, ///< Input is truncated or violates a syntax invariant.
    Unsupported, ///< A feature lies outside the implemented profile.
};

/// All media contract violations throw this type. Allocation errors propagate.
class Error final : public std::runtime_error {
public:
    /// Attach a stable category to a diagnostic identifying the failed contract.
    Error(ErrorCode code, const char* message)
        : std::runtime_error(message)
        , m_code(code)
    {
    }

    /// Return the machine-readable failure category.
    ErrorCode code() const noexcept { return m_code; }

private:
    ErrorCode m_code; ///< Independent of the human-readable exception message.
};

/// Tightly packed progressive I420 with even visible dimensions and no padding.
struct VideoFrame {
    uint16_t width; ///< Visible columns.
    uint16_t height; ///< Visible rows.
    Bytes pixels; ///< Y, then Cb, then Cr in raster order.
};

/// One complete encoded access unit. Decode time starts at zero and advances by duration.
struct Packet {
    Bytes data; ///< Length-prefixed AVC NAL units or one raw AAC block.
    uint32_t duration; ///< Positive ticks in the track time scale.
    int64_t compositionOffset { 0 }; ///< Presentation time minus decode time in ticks.
    bool sync { true }; ///< True for a random access sample.
    /// Compare sample timing and random access status as well as bytes.
    bool operator==(const Packet&) const = default;
};

/// An AVC sample description. The configuration is independent of sample payloads.
struct AvcConfig {
    uint16_t width; ///< Visible width.
    uint16_t height; ///< Visible height.
    Bytes avcC; ///< AVCDecoderConfigurationRecord without the atom header.
    /// Equality includes every byte of the parameter-set record.
    bool operator==(const AvcConfig&) const = default;
};

/// AAC-LC with 1024 samples per channel per access unit.
struct AacConfig {
    uint32_t sampleRate; ///< 44100 or 48000 Hz.
    uint16_t channels; ///< 1 for mono or 2 for left/right stereo.
    /// Equal formats share a sample clock and channel layout.
    bool operator==(const AacConfig&) const = default;
};
}
