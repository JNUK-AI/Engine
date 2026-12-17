#pragma once
#include <processor/Media.h>

namespace Engine::Media {
/// Lossless AVC Baseline subset. One reference, I_PCM updates and P_SKIP runs.
/// Each encoder starts a new stream. Its first picture is always an IDR.
class AvcEncoder {
public:
    /// Select an even visible size up to 4096 by 2160.
    AvcEncoder(uint16_t width, uint16_t height);

    /// Stream description for the MOV sample table or an AvcDecoder.
    const AvcConfig& config() const { return m_config; }

    /// Encode one frame with positive track duration. Force an IDR for random access.
    Packet encode(const VideoFrame&, uint32_t duration, bool forceKeyFrame = false);

private:
    AvcConfig m_config; ///< Decoder setup shared by all output samples.
    Bytes m_reference; ///< Last visible I420 picture for skip decisions.
    unsigned m_frameNumber { 0 }; ///< Wraps after 15 and resets at each IDR.
    unsigned m_idrId { 0 }; ///< Alternates so adjacent IDR pictures have distinct IDs.
};

/// Decoder for the AvcEncoder profile. Each call consumes a complete AVC sample.
class AvcDecoder {
public:
    /// Validate parameter sets before accepting any picture data.
    explicit AvcDecoder(const AvcConfig&);

    /// Decode in track order starting at an IDR. Failed calls preserve history.
    /// @throws Error Unsupported for coding tools outside this decoder's subset.
    VideoFrame decode(ByteView);

private:
    uint16_t m_width; ///< Visible luma stride after cropping.
    uint16_t m_height; ///< Visible luma rows after cropping.
    unsigned m_lengthBytes; ///< Per-NAL size field width from avcC.
    unsigned m_numberBits; ///< Frame number width from the active SPS.
    unsigned m_pictureId; ///< Only this PPS may be referenced by a slice.
    Bytes m_reference; ///< Committed after the entire candidate slice validates.
    unsigned m_frameNumber { 0 }; ///< Expected predecessor for the next predicted picture.
};
}
