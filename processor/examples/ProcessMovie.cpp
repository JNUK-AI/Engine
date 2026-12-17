#include <fstream>
#include <iostream>
#include <processor/Processing.h>

namespace {
/// File ownership stays in the application. Report short reads before demuxing.
Engine::Media::Bytes readMovie(const char* path)
{
    std::ifstream input;
    input.exceptions(std::ios::failbit | std::ios::badbit);
    input.open(path, std::ios::binary | std::ios::ate);
    auto size = input.tellg();
    if (size < 0 || static_cast<uint64_t>(size) > UINT32_MAX)
        throw std::runtime_error("Expected a movie within the 32-bit output size limit");
    Engine::Media::Bytes bytes(static_cast<size_t>(size));
    input.seekg(0);
    input.read(reinterpret_cast<char*>(bytes.data()), size);
    return bytes;
}
}

/// Convert the video to grayscale and halve audio amplitude. The input and
/// output must differ. Exclusive creation also protects existing destinations.
int main(int argc, char** argv)
{
    if (argc != 3) {
        std::cerr << "Usage: process_movie input.mov new-output.mov\n";
        return 2;
    }
    try {
        auto bytes = Engine::Media::processQuickTime(readMovie(argv[1]), { .grayscale = true, .gain = 0.5f });
        std::ofstream output;
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.open(argv[2], std::ios::binary | std::ios::noreplace);
        output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        output.close();
    } catch (const std::ios_base::failure&) {
        std::cerr << "Could not read the input or create a new output file. Check paths and whether the destination exists.\n";
        return 1;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
