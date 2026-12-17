#pragma once
#include <processor/Media.h>

namespace Engine::Media {
/// AAC-LC analysis with a sine window and one block of delay.
class AacEncoder {
public:
    /// Configure mono or stereo AAC-LC at 44.1 or 48 kHz.
    explicit AacEncoder(AacConfig);

    /// Accept exactly 1024 interleaved sample frames in [-1,1].
    /// Each returned packet lasts 1024 ticks at the configured sample rate.
    Packet encode(std::span<const float> samples);

    /// Emit the last overlap block. Skip the first 1024 decoded samples per channel.
    /// @throws Error InvalidState if called before input or after draining.
    Packet finish();

private:
    AacConfig m_config; ///< Fixed for the entire elementary stream.
    AudioFrame m_previous; ///< Empty until the first successful submission.
    bool m_drained { false }; ///< Set only after the tail has been delivered.
};

/// Raw AAC-LC synthesis, one independent overlap history per decoder.
class AacDecoder {
public:
    /// The sample description supplies the rate and channel layout.
    explicit AacDecoder(AacConfig);

    /// Consume one raw data block in decoding order, without ADTS headers.
    /// Returns 1024 interleaved sample frames, including any priming.
    AudioFrame decode(ByteView);

private:
    AacConfig m_config; ///< Controls element shape and sample interleaving.
    AudioFrame m_overlap; ///< Windowed second half saved for the next block.
};
}
