#pragma once
#include "Validate.h"
#include <bit>
#include <utility>

namespace Engine::Media::Detail {
/// Big-endian reader. Slicing gives nested structures a strict local boundary.
class Reader {
public:
    /// Limit all subsequent reads to this borrowed byte range.
    explicit Reader(ByteView view)
        : m_bytes(view)
    {
    }

    /// Bytes left within this reader's local boundary.
    size_t remaining() const { return m_bytes.size(); }

    /// Consume a prefix only after verifying it fits.
    ByteView take(size_t count)
    {
        require(count <= remaining(), ErrorCode::InvalidData, "Truncated binary field");
        auto result = m_bytes.first(count);
        m_bytes = m_bytes.subspan(count);
        return result;
    }

    /// Consume an unsigned octet.
    uint8_t byte() { return take(1)[0]; }
    /// Consume a big-endian 16-bit field.
    uint16_t word() { return number(2); }
    /// Consume a big-endian 32-bit field.
    uint32_t integer() { return number(4); }

    /// Accumulate up to eight bytes without unaligned memory access.
    uint64_t number(unsigned width)
    {
        uint64_t result = 0;
        for (auto byte : take(width))
            result = (result << 8) | byte;
        return result;
    }

private:
    ByteView m_bytes; ///< Unread suffix of the enclosing field.
};

/// Write an unsigned integer in network byte order.
inline void appendNumber(Bytes& output, uint64_t value, unsigned width)
{
    while (width--)
        output.push_back(value >> (8 * width));
}

/// MSB-first syntax reader for raw access units with no sentinel padding.
class BitReader {
public:
    /// Start at bit seven of the first byte in a bounded payload.
    explicit BitReader(ByteView bytes)
        : m_bytes(bytes)
    {
    }

    /// Return up to 32 consecutive bits right-aligned.
    uint32_t read(unsigned count)
    {
        uint32_t value = 0;
        while (count--) {
            require(m_position / 8 < m_bytes.size(), ErrorCode::InvalidData, "Truncated bit field");
            value = (value << 1) | ((m_bytes[m_position / 8] >> (7 - m_position % 8)) & 1);
            ++m_position;
        }
        return value;
    }

    /// Read an unsigned Exp-Golomb code without shifting past the result width.
    uint32_t golomb()
    {
        unsigned zeros = 0;
        while (!read(1))
            require(++zeros < 32, ErrorCode::InvalidData, "Excessive Golomb prefix");
        return (1u << zeros) - 1 + read(zeros);
    }

    /// Check the zero padding required before byte-oriented data.
    void align()
    {
        while (m_position % 8)
            require(!read(1), ErrorCode::InvalidData, "Nonzero padding");
    }

    /// True only after the last byte has been consumed completely.
    bool atEnd() const { return m_position / 8 == m_bytes.size(); }

private:
    ByteView m_bytes; ///< Payload without a start code or length field.
    size_t m_position { 0 }; ///< Index of the next bit to consume.
};

/// Append syntax fields most significant bit first. Unused low bits stay zero.
class BitWriter {
public:
    /// Append the requested low bits in transmission order.
    void write(uint32_t value, unsigned count)
    {
        while (count--) {
            if (!(m_position % 8))
                m_bytes.push_back(0);
            m_bytes.back() |= ((value >> count) & 1) << (7 - m_position % 8);
            ++m_position;
        }
    }

    /// Write an unsigned Exp-Golomb code for a bounded AVC syntax value.
    void golomb(uint32_t value)
    {
        auto width = std::bit_width(value + 1);
        write(0, width - 1);
        write(value + 1, width);
    }

    /// Pad the partial byte with zeros before writing PCM data.
    void align() { m_position = m_bytes.size() * 8; }
    /// Current bit count, including explicit alignment padding.
    size_t size() const { return m_position; }
    /// Transfer the completed payload with zero-filled low bits.
    Bytes finish() { return std::move(m_bytes); }

private:
    Bytes m_bytes; ///< Includes the current partially written byte.
    size_t m_position { 0 }; ///< Next write position counted in bits.
};
}
