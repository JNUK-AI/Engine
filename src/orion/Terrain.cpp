#include <algorithm>
#include <bit>
#include <cmath>
#include <fcntl.h>
#include <orion/Terrain.h>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace orion {
Terrain::Terrain(const std::filesystem::path& path, glm::ivec2 origin, glm::ivec2 extent, int step)
    : m_origin(origin)
    , m_step(step)
{
    if (step <= 0 || extent.x <= 0 || extent.y <= 0 || extent.x % step || extent.y % step)
        throw std::invalid_argument("Misaligned terrain extent");
    m_last = extent / step;
    size_t bytes = (size_t(m_last.x) + 1) * (size_t(m_last.y) + 1) * 3;
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        throw std::invalid_argument("Missing terrain grid: " + path.string());
    struct stat info { };
    void* address = MAP_FAILED;
    if (!fstat(fd, &info) && S_ISREG(info.st_mode) && size_t(info.st_size) == bytes)
        address = mmap(nullptr, bytes, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (address == MAP_FAILED)
        throw std::invalid_argument("Invalid terrain grid: " + path.string());
    m_data = std::shared_ptr<unsigned char>(static_cast<unsigned char*>(address), [bytes](unsigned char* data) { munmap(data, bytes); });
}

std::optional<float> Terrain::fanHeight(glm::vec2 point, glm::vec3 apex, glm::vec2 first, glm::vec2 last, std::span<const float> levels)
{
    glm::vec2 centre(apex.x, apex.z);
    glm::mat2 basis(first - centre, last - centre);
    if (levels.size() < 2 || glm::determinant(basis) == 0)
        return { };
    glm::vec2 weights = glm::inverse(basis) * (point - centre);
    float edge = weights.x + weights.y;
    if (!(weights.x >= 0 && weights.y >= 0 && edge <= 1))
        return { };
    if (!edge)
        return apex.y;
    float index = weights.y / edge * float(levels.size() - 1);
    size_t i = std::min(size_t(index), levels.size() - 2);
    return std::lerp(apex.y, std::lerp(levels[i], levels[i + 1], index - float(i)), edge);
}

float Terrain::height(glm::vec2 point) const
{
    glm::vec2 p = glm::clamp((point - m_origin) / float(m_step), glm::vec2(0), glm::vec2(m_last));
    glm::ivec2 cell = glm::min(glm::ivec2(p), m_last - 1);
    glm::vec2 uv = p - glm::vec2(cell);
    size_t stride = size_t(m_last.x) + 1;
    size_t i = size_t(cell.y) * stride + cell.x;
    auto sample = [&](size_t index) {
        const unsigned char* b = m_data.get() + 3 * index;
        return float(std::bit_cast<int16_t>(uint16_t(b[0] | (b[1] << 8)))) * .01f;
    };
    return (1 - std::max(uv.x, uv.y)) * sample(i) + std::min(uv.x, uv.y) * sample(i + stride + 1)
        + std::abs(uv.x - uv.y) * sample(i + (uv.x > uv.y ? 1 : stride));
}

unsigned Terrain::cover(glm::vec2 point) const
{
    glm::ivec2 cell(glm::clamp(glm::floor((point - m_origin) / float(m_step) + .5f), glm::vec2(0), glm::vec2(m_last)));
    return m_data.get()[3 * (size_t(cell.y) * (size_t(m_last.x) + 1) + cell.x) + 2];
}

int Terrain::spacing(glm::vec2 eye, glm::vec2 corner, int side, glm::vec2 radii, int coarse) const
{
    if (side <= 0 || coarse < m_step || side % coarse || coarse % m_step || !(radii.x >= 0 && radii.y >= radii.x))
        throw std::invalid_argument("Invalid terrain bands");
    float distance = glm::distance(eye, glm::clamp(eye, corner, corner + float(side)));
    return distance <= radii.x ? m_step : distance <= radii.y ? coarse
                                                              : 0;
}
}
