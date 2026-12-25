#include "ModelChannel.h"
#include <SDL_opengl.h>
#include <algorithm>
#include <stdexcept>
#include <zlib.h>

namespace Studio {
namespace {
/// @brief Hold binary image data.
/// @details Byte storage is contiguous for OpenGL readback, compression and checksum calculation.
using Bytes               = std::vector<unsigned char>;
constexpr unsigned width  = 640; ///< Capture width in pixels.
constexpr unsigned height = 360; ///< Capture height in pixels.

/// @brief Append an unsigned PNG word.
/// @details Writes the most significant byte first as required by the PNG wire format.
/// @param data Destination buffer to extend.
/// @param word 32-bit value to encode.
void appendWord(Bytes& data, std::uint32_t word)
{
    for (unsigned shift = 24u; shift <= 24u; shift -= 8u) {
        data.push_back(static_cast<unsigned char>(word >> shift));
        if (shift == 0u) {
            break;
        }
    }
}

/// @brief Append a PNG chunk.
/// @details Writes the length and a cyclic redundancy check (`CRC`) covering the type and payload.
/// @param png Destination PNG stream.
/// @param type Four-byte chunk identifier.
/// @param payload Data bytes following the identifier.
void chunk(Bytes& png, std::string_view type, const Bytes& payload)
{
    appendWord(png, static_cast<unsigned int>(payload.size()));
    size_t start = png.size();
    png.insert(png.end(), type.begin(), type.end());
    png.insert(png.end(), payload.begin(), payload.end());
    appendWord(
        png, static_cast<unsigned int>(crc32(0, png.data() + start, static_cast<unsigned int>(png.size() - start))));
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
        unsigned n = static_cast<unsigned>(bytes[i]) << 16u;
        if (i + 1 < bytes.size()) {
            n |= static_cast<unsigned>(bytes[i + 1]) << 8u;
        }
        if (i + 2 < bytes.size()) {
            n |= static_cast<unsigned>(bytes[i + 2]);
        }
        result += alphabet[n >> 18u];
        result += alphabet[(n >> 12u) & 63u];
        result += i + 1 < bytes.size() ? alphabet[(n >> 6u) & 63u] : '=';
        result += i + 2 < bytes.size() ? alphabet[n & 63u] : '=';
    }
    return result;
}

/// @brief Read top-down PNG scanlines.
/// @details Reverses OpenGL row order and prefixes each row with the unfiltered marker. Read errors throw
/// std::runtime_error.
/// @param renderer Renderer containing a capture-sized colour texture.
/// @return RGBA rows including one filter byte per row.
Bytes scanlines(Orion::Renderer& renderer)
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

std::string capturePng(Orion::Renderer& renderer, const Orion::Frame& frame)
{
    renderer.render(frame, static_cast<int>(width), static_cast<int>(height));
    Bytes rows    = scanlines(renderer);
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
