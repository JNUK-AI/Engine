#include "Binary.h"
#include <algorithm>
#include <array>
#include <processor/Avc.h>

namespace Engine::Media {
namespace {
    using namespace Detail;

    /// One frame is a raster of 16x16 luma blocks with two matching 8x8 planes.
    using Block = std::array<uint8_t, 384>;

    /// Round the visible dimension up to the coded macroblock grid.
    unsigned blocks(unsigned length)
    {
        return (length + 15) / 16;
    }

    /// Visit visible samples only. Padding at right and bottom has no output address.
    void visitBlock(unsigned width, unsigned height, unsigned index, auto visit)
    {
        unsigned column = index % blocks(width);
        unsigned row = index / blocks(width);
        unsigned start = 0;
        unsigned offset = 0;
        for (unsigned plane = 0; plane < 3; ++plane) {
            unsigned side = plane ? 8 : 16;
            unsigned stride = plane ? width / 2 : width;
            unsigned rows = plane ? height / 2 : height;
            for (unsigned y = 0; y < side && row * side + y < rows; ++y) {
                for (unsigned x = 0; x < side && column * side + x < stride; ++x)
                    visit(start + (row * side + y) * stride + column * side + x, offset + y * side + x);
            }
            start += rows * stride;
            offset += side * side;
        }
    }

    /// Convert raw syntax to a NAL unit without accidental start-code prefixes.
    Bytes nalUnit(uint8_t header, BitWriter& bits)
    {
        bits.write(1, 1);
        Bytes output { header };
        unsigned zeros = 0;
        for (auto byte : bits.finish()) {
            if (zeros == 2 && byte <= 3) {
                output.push_back(3);
                zeros = 0;
            }
            output.push_back(byte);
            zeros = byte ? 0 : zeros + 1;
        }
        return output;
    }

    /// Reverse emulation prevention and reject forbidden three-byte sequences.
    Bytes unescape(ByteView bytes)
    {
        Bytes output;
        unsigned zeros = 0;
        for (size_t i = 0; i < bytes.size(); ++i) {
            auto byte = bytes[i];
            if (zeros == 2 && byte <= 3) {
                require(byte == 3 && i + 1 < bytes.size() && bytes[i + 1] <= 3, ErrorCode::InvalidData, "Bad AVC escape");
                zeros = 0;
                continue;
            }
            output.push_back(byte);
            zeros = byte ? 0 : zeros + 1;
        }
        return output;
    }

    /// Single SPS, POC type 2, four frame number bits and one short-term reference.
    Bytes sequence(unsigned width, unsigned height)
    {
        BitWriter bits;
        bits.write(66, 8);
        bits.write(0xc0, 8);
        bits.write(52, 8);
        bits.golomb(0);
        bits.golomb(0);
        bits.golomb(2);
        bits.golomb(1);
        bits.write(0, 1);
        bits.golomb(blocks(width) - 1);
        bits.golomb(blocks(height) - 1);
        bits.write(3, 2); // Frame-only coding and direct 8x8 inference.
        bool crop = width % 16 || height % 16;
        bits.write(crop, 1);
        if (crop) {
            bits.golomb(0);
            bits.golomb((16 * blocks(width) - width) / 2);
            bits.golomb(0);
            bits.golomb((16 * blocks(height) - height) / 2);
        }
        bits.write(0, 1); // No VUI timing overrides the container.
        return nalUnit(0x67, bits);
    }

    /// Canonical avcC with four-byte lengths and PPS 0 (CAVLC, no weighting,
    /// default quantizers and explicit deblocking control per slice).
    Bytes configuration(unsigned width, unsigned height)
    {
        auto sps = sequence(width, height);
        Bytes bytes { 1, 66, 0xc0, 52, 0xff, 0xe1 };
        appendNumber(bytes, sps.size(), 2);
        bytes.insert(bytes.end(), sps.begin(), sps.end());
        bytes.insert(bytes.end(), { 1, 0, 4, 0x68, 0xce, 0x3c, 0x80 });
        return bytes;
    }

    /// Parameter sets and slices end with a stop bit followed by zero padding.
    void finishRBSP(BitReader& bits)
    {
        require(bits.read(1), ErrorCode::InvalidData, "Missing AVC stop bit");
        bits.align();
        require(bits.atEnd(), ErrorCode::InvalidData, "Trailing AVC syntax data");
    }

    /// Extract one complete SPS or PPS from its 16-bit avcC length field.
    Bytes parameterSet(Reader& record, unsigned type)
    {
        auto size = record.word();
        require(size > 1, ErrorCode::InvalidData, "Empty parameter set");
        Reader nal(record.take(size));
        unsigned header = nal.byte();
        require(!(header & 128) && (header & 96) && (header & 31) == type, ErrorCode::InvalidData, "Unexpected parameter set type");
        return unescape(nal.take(nal.remaining()));
    }

    /// Derive the visible size from the macroblock grid and 4:2:0 crop units.
    void pictureGeometry(BitReader& bits, const AvcConfig& config)
    {
        unsigned columns = bits.golomb() + 1;
        unsigned rows = bits.golomb() + 1;
        require(columns == blocks(config.width) && rows == blocks(config.height), ErrorCode::InvalidData, "AVC coded size mismatch");
        require(bits.read(1), ErrorCode::Unsupported, "Interlaced AVC");
        bits.read(1); // direct_8x8_inference_flag has no effect on I_PCM or P_SKIP.
        unsigned right = 0;
        unsigned bottom = 0;
        if (bits.read(1)) {
            require(!bits.golomb(), ErrorCode::Unsupported, "Left crop is unsupported");
            right = bits.golomb();
            require(!bits.golomb(), ErrorCode::Unsupported, "Top crop is unsupported");
            bottom = bits.golomb();
        }
        require(right == (16 * columns - config.width) / 2 && bottom == (16 * rows - config.height) / 2, ErrorCode::InvalidData, "AVC visible size mismatch");
    }

    /// Check only features used by this progressive single-reference decoder.
    unsigned readSequence(Reader& record, const AvcConfig& config, unsigned& numberBits)
    {
        auto data = parameterSet(record, 7);
        BitReader bits(data);
        require(bits.read(8) == 66, ErrorCode::Unsupported, "Expected AVC Baseline");
        require(bits.read(8) == config.avcC[2] && bits.read(8) == config.avcC[3], ErrorCode::InvalidData, "Inconsistent AVC profile or level");
        unsigned sequenceId = bits.golomb();
        auto extraBits = bits.golomb();
        require(sequenceId < 32 && extraBits <= 12, ErrorCode::InvalidData, "Invalid AVC sequence fields");
        numberBits = 4 + extraBits;
        require(bits.golomb() == 2 && bits.golomb() == 1 && !bits.read(1), ErrorCode::Unsupported, "Expected continuous single-reference POC type 2");
        pictureGeometry(bits, config);
        require(!bits.read(1), ErrorCode::Unsupported, "AVC VUI parameters");
        finishRBSP(bits);
        return sequenceId;
    }

    /// Bind the picture ID to the selected sequence and default list settings.
    unsigned readPictureParameters(Reader& record, unsigned sequenceId)
    {
        auto data = parameterSet(record, 8);
        BitReader bits(data);
        unsigned pictureId = bits.golomb();
        require(pictureId < 256 && bits.golomb() == sequenceId, ErrorCode::InvalidData, "Invalid AVC picture parameter IDs");
        require(!bits.read(2) && !bits.golomb(), ErrorCode::Unsupported, "Unsupported entropy coding, field order or slice groups");
        require(!bits.golomb() && !bits.golomb() && !bits.read(3), ErrorCode::Unsupported, "Unsupported reference lists or weighting");
        require(!bits.golomb() && !bits.golomb() && !bits.golomb(), ErrorCode::Unsupported, "Unsupported AVC quantizer offsets");
        require(bits.read(3) == 4, ErrorCode::Unsupported, "Unsupported deblocking, prediction or redundant slices");
        finishRBSP(bits);
        return pictureId;
    }

    /// NAL lengths are local to the sample. Only auxiliary data may accompany
    /// the coded picture, since this profile has one slice per access unit.
    ByteView pictureNAL(ByteView bytes, unsigned lengthBytes)
    {
        Reader sample(bytes);
        ByteView picture;
        while (sample.remaining()) {
            auto size = sample.number(lengthBytes);
            require(size, ErrorCode::InvalidData, "Empty AVC unit");
            auto nal = sample.take(size);
            require(!(nal.front() & 128), ErrorCode::InvalidData, "Forbidden AVC header bit");
            auto type = nal.front() & 31;
            if (type == 6 || type == 9 || type == 12)
                continue;
            require(picture.empty() && (type == 1 || type == 5) && (nal.front() & 96), ErrorCode::Unsupported, "Expected one reference slice");
            picture = nal;
        }
        require(!picture.empty(), ErrorCode::InvalidData, "Missing AVC picture");
        return picture;
    }

    /// Only zero-motion prediction from the preceding frame is permitted.
    void writeHeader(BitWriter& bits, bool intra, unsigned number, unsigned id)
    {
        bits.golomb(0);
        bits.golomb(intra ? 2 : 0);
        bits.golomb(0);
        bits.write(number, 4);
        if (intra) {
            bits.golomb(id);
            bits.write(0, 2); // Clear prior references, no long-term storage.
        } else
            bits.write(0, 3); // Default reference list and sliding window marking.
        bits.golomb(0);
        bits.golomb(1); // Disable deblocking to preserve PCM values.
    }

    /// Check the one-reference slice syntax and return its frame number.
    unsigned readHeader(BitReader& bits, bool intra, unsigned pictureId, unsigned numberBits)
    {
        require(!bits.golomb(), ErrorCode::Unsupported, "Expected first macroblock at zero");
        unsigned type = bits.golomb();
        require(type < 10 && type % 5 == (intra ? 2u : 0u) && bits.golomb() == pictureId, ErrorCode::Unsupported, "Unsupported slice or parameter set");
        unsigned number = bits.read(numberBits);
        if (intra) {
            require(!number && bits.golomb() <= 65535, ErrorCode::InvalidData, "Invalid IDR identifier");
            require(!bits.read(2), ErrorCode::Unsupported, "Unsupported IDR reference marking");
        } else
            require(!bits.read(3), ErrorCode::Unsupported, "Custom reference list or marking");
        require(!bits.golomb() && bits.golomb() == 1, ErrorCode::Unsupported, "Unsupported quantizer or deblocking");
        return number;
    }

    /// Merge adjacent unchanged macroblocks into one prediction run.
    void writeBlocks(BitWriter& bits, const VideoFrame& frame, const Bytes& previous, bool intra)
    {
        unsigned skipped = 0;
        for (unsigned i = 0; i < blocks(frame.width) * blocks(frame.height); ++i) {
            Block block { };
            bool changed = intra;
            visitBlock(frame.width, frame.height, i, [&](unsigned source, unsigned destination) {
                block[destination] = frame.pixels[source];
                changed = changed || previous[source] != frame.pixels[source];
            });
            if (!changed) {
                ++skipped;
                continue;
            }
            if (!intra)
                bits.golomb(std::exchange(skipped, 0));
            bits.golomb(intra ? 25 : 30);
            bits.align();
            for (auto byte : block)
                bits.write(byte, 8);
        }
        if (skipped)
            bits.golomb(skipped);
    }

    /// Update a candidate reference, leaving all skipped regions untouched.
    void readBlocks(BitReader& bits, VideoFrame& frame, bool intra)
    {
        unsigned count = blocks(frame.width) * blocks(frame.height);
        for (unsigned i = 0; i < count; ++i) {
            if (!intra) {
                unsigned skipped = bits.golomb();
                require(skipped <= count - i, ErrorCode::InvalidData, "Skip run exceeds frame");
                i += skipped;
                if (i == count)
                    break;
            }
            require(bits.golomb() == (intra ? 25u : 30u), ErrorCode::Unsupported, "Expected an AVC I_PCM macroblock");
            bits.align();
            Block block;
            for (auto& byte : block)
                byte = bits.read(8);
            visitBlock(frame.width, frame.height, i, [&](unsigned destination, unsigned source) {
                frame.pixels[destination] = block[source];
            });
        }
        finishRBSP(bits);
    }

    /// Cap frame storage before deriving any padded macroblock dimensions.
    bool validSize(uint16_t width, uint16_t height)
    {
        return width && height && width <= 4096 && height <= 2160 && !(width % 2) && !(height % 2);
    }
}

AvcEncoder::AvcEncoder(uint16_t width, uint16_t height)
    : m_config { width, height, { } }
{
    require(validSize(width, height), ErrorCode::InvalidArgument, "Invalid AVC dimensions");
    m_config.avcC = configuration(width, height);
}

Packet AvcEncoder::encode(const VideoFrame& frame, uint32_t duration, bool forceKeyFrame)
{
    lumaSize(frame);
    require(duration && frame.width == m_config.width && frame.height == m_config.height, ErrorCode::InvalidArgument, "AVC frame format or duration mismatch");
    bool intra = forceKeyFrame || m_reference.empty();
    unsigned number = intra ? 0 : (m_frameNumber + 1) % 16;
    BitWriter bits;
    writeHeader(bits, intra, number, m_idrId);
    writeBlocks(bits, frame, m_reference, intra);
    auto nal = nalUnit(intra ? 0x65 : 0x41, bits);
    Packet result { { }, duration, 0, intra };
    appendNumber(result.data, nal.size(), 4);
    result.data.insert(result.data.end(), nal.begin(), nal.end());
    m_reference = frame.pixels;
    m_frameNumber = number;
    if (intra)
        m_idrId ^= 1;
    return result;
}

AvcDecoder::AvcDecoder(const AvcConfig& config)
    : m_width(config.width)
    , m_height(config.height)
{
    require(validSize(m_width, m_height), ErrorCode::Unsupported, "Unsupported AVC dimensions");
    Reader record(config.avcC);
    require(record.byte() == 1 && record.byte() == 66, ErrorCode::Unsupported, "Expected AVC Baseline record");
    record.take(2);
    m_lengthBytes = (record.byte() & 3) + 1;
    require(m_lengthBytes != 3, ErrorCode::InvalidData, "Reserved AVC length width");
    require((record.byte() & 31) == 1, ErrorCode::Unsupported, "Expected one AVC sequence");
    auto sequenceId = readSequence(record, config, m_numberBits);
    require(record.byte() == 1, ErrorCode::Unsupported, "Expected one AVC parameter set");
    m_pictureId = readPictureParameters(record, sequenceId);
    require(!record.remaining(), ErrorCode::Unsupported, "Additional AVC configuration data");
}

VideoFrame AvcDecoder::decode(ByteView bytes)
{
    auto nal = pictureNAL(bytes, m_lengthBytes);
    bool intra = (nal.front() & 31) == 5;
    auto payload = unescape(nal.subspan(1));
    BitReader bits(payload);
    unsigned number = readHeader(bits, intra, m_pictureId, m_numberBits);
    require(intra || (!m_reference.empty() && number == (m_frameNumber + 1) % (1u << m_numberBits)), ErrorCode::InvalidState, "Missing AVC reference picture");
    VideoFrame result { m_width, m_height, intra ? Bytes(m_width * m_height * 3 / 2) : m_reference };
    readBlocks(bits, result, intra);
    m_reference = result.pixels;
    m_frameNumber = number;
    return result;
}
}
