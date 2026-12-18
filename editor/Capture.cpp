#include "ModelChannel.h"
#include <SDL_opengl.h>
#include <algorithm>
#include <stdexcept>
#include <zlib.h>

namespace Studio {
namespace {
    /// @brief Hold binary image data.
    /// @details Byte storage is contiguous for OpenGL readback, compression and checksum calculation.
    using Bytes = std::vector<unsigned char>;
    constexpr unsigned width = 640; ///< Capture width in pixels.
    constexpr unsigned height = 360; ///< Capture height in pixels.

    /// @brief Append an unsigned PNG word.
    /// @details Writes the most significant byte first as required by the PNG wire format.
    /// @param data Destination buffer to extend.
    /// @param word 32-bit value to encode.
    void appendWord(Bytes& data, std::uint32_t word)
    {
        for (int shift = 24; shift >= 0; shift -= 8)
            data.push_back(static_cast<unsigned char>(word >> shift));
    }

    /// @brief Append a PNG chunk.
    /// @details Writes the length and a CRC covering the type and payload.
    /// @param png Destination PNG stream.
    /// @param type Four-byte chunk identifier.
    /// @param payload Data bytes following the identifier.
    void chunk(Bytes& png, std::string_view type, const Bytes& payload)
    {
        appendWord(png, payload.size());
        size_t start = png.size();
        png.insert(png.end(), type.begin(), type.end());
        png.insert(png.end(), payload.begin(), payload.end());
        appendWord(png, crc32(0, png.data() + start, png.size() - start));
    }

    /// @brief Encode an image for JSON transport.
    /// @details Pads the final group and emits no line breaks.
    /// @param bytes Binary input to encode.
    /// @return Base64 text suitable for a JSON string.
    std::string base64(const Bytes& bytes)
    {
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string result;
        result.reserve((bytes.size() + 2) / 3 * 4);
        for (size_t i = 0; i < bytes.size(); i += 3) {
            unsigned n = bytes[i] << 16;
            if (i + 1 < bytes.size())
                n |= bytes[i + 1] << 8;
            if (i + 2 < bytes.size())
                n |= bytes[i + 2];
            result += alphabet[n >> 18];
            result += alphabet[(n >> 12) & 63];
            result += i + 1 < bytes.size() ? alphabet[(n >> 6) & 63] : '=';
            result += i + 2 < bytes.size() ? alphabet[n & 63] : '=';
        }
        return result;
    }

    /// @brief Read top-down PNG scanlines.
    /// @details Reverses OpenGL row order and prefixes each row with the unfiltered marker. Read errors throw
    /// std::runtime_error.
    /// @param renderer Renderer containing a capture-sized colour texture.
    /// @return RGBA rows including one filter byte per row.
    Bytes scanlines(Engine::Renderer& renderer)
    {
        constexpr size_t stride = width * 4;
        Bytes pixels(stride * height);
        glBindTexture(GL_TEXTURE_2D, renderer.texture());
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("Could not read the rendered texture");
        Bytes rows((stride + 1) * height, 0);
        for (unsigned y = 0; y < height; ++y)
            std::copy_n(pixels.data() + (height - 1 - y) * stride, stride, rows.data() + y * (stride + 1) + 1);
        return rows;
    }
}

std::string capturePng(Engine::Renderer& renderer, const Engine::Frame& frame)
{
    renderer.render(frame, width, height);
    Bytes rows = scanlines(renderer);
    uLongf length = compressBound(rows.size());
    Bytes compressed(length);
    if (compress2(compressed.data(), &length, rows.data(), rows.size(), Z_BEST_SPEED) != Z_OK)
        throw std::runtime_error("Could not compress frame");
    compressed.resize(length);
    Bytes png { 137, 80, 78, 71, 13, 10, 26, 10 };
    Bytes header;
    appendWord(header, width);
    appendWord(header, height);
    header.insert(header.end(), { 8, 6, 0, 0, 0 });
    chunk(png, "IHDR", header);
    chunk(png, "IDAT", compressed);
    chunk(png, "IEND", { });
    return base64(png);
}
}
