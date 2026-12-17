#include "AacInternal.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <processor/Aac.h>

namespace Engine::Media {
namespace {
    using namespace Detail;
    /// One more boundary than there are bands.
    constexpr unsigned bandCount = bands.size() - 1;
    /// Index per scale factor band within a long window.
    using BandMap = std::array<unsigned, bandCount>;

    /// Read an individual channel stream's shared or independent window description.
    unsigned readWindow(BitReader& bits)
    {
        require(!bits.read(1), ErrorCode::InvalidData, "Reserved AAC window bit");
        require(!bits.read(3), ErrorCode::Unsupported, "Expected a long sine window");
        unsigned count = bits.read(6);
        require(count <= bandCount, ErrorCode::InvalidData, "Too many AAC bands");
        require(!bits.read(1), ErrorCode::Unsupported, "AAC prediction is unsupported");
        return count;
    }

    /// Expand variable-length sections without crossing the declared band limit.
    BandMap readSections(BitReader& bits, unsigned count)
    {
        BandMap books { };
        unsigned position = 0;
        while (position < count) {
            unsigned book = bits.read(4);
            require(book <= 11, ErrorCode::Unsupported, "Unsupported spectral tool");
            unsigned length = 0;
            unsigned increment;
            do {
                increment = bits.read(5);
                length += increment;
                require(length <= count - position, ErrorCode::InvalidData, "AAC section exceeds window");
            } while (increment == 31);
            require(length, ErrorCode::InvalidData, "Empty AAC section");
            std::fill_n(books.begin() + position, length, book);
            position += length;
        }
        return books;
    }

    /// Signed values are embedded in books 1, 2, 5 and 6. In unsigned books
    /// all sign bits precede any escape extensions for the tuple.
    void readTuple(BitReader& bits, unsigned book, double gain, double* output)
    {
        constexpr unsigned radix[] { 0, 3, 3, 3, 3, 9, 9, 8, 8, 13, 13, 17 };
        unsigned size = book <= 4 ? 4 : 2;
        bool signedBook = book <= 2 || book == 5 || book == 6;
        auto symbol = huffmanIndex(bits, book);
        int values[4] { };
        for (unsigned i = size; i; --i) {
            values[i - 1] = static_cast<int>(symbol % radix[book]) - static_cast<int>(signedBook ? radix[book] / 2 : 0);
            symbol /= radix[book];
        }
        if (!signedBook) {
            for (unsigned i = 0; i < size; ++i) {
                if (values[i] && bits.read(1))
                    values[i] = -values[i];
            }
        }
        for (unsigned i = 0; i < size; ++i) {
            unsigned magnitude = std::abs(values[i]);
            if (magnitude == 16) {
                unsigned width = 4;
                while (bits.read(1))
                    require(++width <= 12, ErrorCode::InvalidData, "AAC escape exceeds 8191");
                magnitude = (1u << width) | bits.read(width);
            }
            output[i] = std::copysign(gain * std::pow(magnitude, 4.0 / 3), values[i]);
        }
    }

    /// Parse all scale factor deltas before consuming spectral coefficients.
    Spectrum readChannel(BitReader& bits, std::optional<unsigned> sharedBands)
    {
        int scale = bits.read(8);
        unsigned count = sharedBands ? *sharedBands : readWindow(bits);
        auto books = readSections(bits, count);
        std::array<double, bandCount> gains { };
        for (unsigned i = 0; i < count; ++i) {
            if (!books[i])
                continue;
            scale += static_cast<int>(huffmanIndex(bits, 0)) - 60;
            require(scale >= 0 && scale <= 255, ErrorCode::InvalidData, "AAC scale factor out of range");
            gains[i] = std::exp2((scale - 100) / 4.0);
        }
        require(!bits.read(3), ErrorCode::Unsupported, "AAC pulse, TNS or gain control is unsupported");
        Spectrum spectrum { };
        for (unsigned i = 0; i < count; ++i) {
            if (!books[i])
                continue;
            for (unsigned j = bands[i]; j < bands[i + 1]; j += books[i] <= 4 ? 4 : 2)
                readTuple(bits, books[i], gains[i], spectrum.data() + j);
        }
        return spectrum;
    }

    /// Reconstruct left and right spectra only in bands marked for mid/side stereo.
    void readElement(BitReader& bits, unsigned channels, std::array<Spectrum, 2>& spectra)
    {
        bits.read(4); // Element instance tag.
        std::optional<unsigned> shared;
        BandMap midSide { };
        if (channels == 2 && bits.read(1)) {
            shared = readWindow(bits);
            unsigned mask = bits.read(2);
            require(mask != 3, ErrorCode::InvalidData, "Reserved AAC stereo mask");
            for (unsigned i = 0; i < *shared; ++i)
                midSide[i] = mask == 1 ? bits.read(1) : mask == 2;
        }
        for (unsigned i = 0; i < channels; ++i)
            spectra[i] = readChannel(bits, shared);
        for (unsigned i = 0; i < shared.value_or(0); ++i) {
            if (!midSide[i])
                continue;
            for (unsigned j = bands[i]; j < bands[i + 1]; ++j) {
                double mid = spectra[0][j];
                double side = spectra[1][j];
                spectra[0][j] = mid + side;
                spectra[1][j] = mid - side;
            }
        }
    }

    /// Ignore ancillary fill data, but decline explicit SBR extensions.
    unsigned nextElement(BitReader& bits)
    {
        unsigned id = bits.read(3);
        while (id == 6) {
            unsigned count = bits.read(4);
            if (count == 15)
                count = 14 + bits.read(8);
            for (unsigned i = 0; i < count; ++i) {
                auto byte = bits.read(8);
                if (!i)
                    require((byte >> 4) != 13 && (byte >> 4) != 14, ErrorCode::Unsupported, "AAC SBR extension");
            }
            id = bits.read(3);
        }
        return id;
    }
}

AacDecoder::AacDecoder(AacConfig config)
    : m_config(config)
{
    checkAudioFormat(config);
}

AudioFrame AacDecoder::decode(ByteView bytes)
{
    BitReader bits(bytes);
    unsigned channels = m_config.channels;
    require(nextElement(bits) == channels - 1, ErrorCode::Unsupported, "AAC element does not match channel layout");
    std::array<Spectrum, 2> spectra { };
    readElement(bits, channels, spectra);
    require(nextElement(bits) == 7, ErrorCode::Unsupported, "Expected a single AAC element");
    bits.align();
    require(bits.atEnd(), ErrorCode::InvalidData, "Unexpected trailing AAC bytes");
    AudioFrame result(hop * channels);
    m_overlap.resize(result.size());
    for (unsigned i = 0; i < channels; ++i)
        synthesize(spectra[i], m_overlap, result, i, channels);
    return result;
}
}
