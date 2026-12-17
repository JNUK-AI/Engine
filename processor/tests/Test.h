#pragma once

#include <processor/Media.h>
#include <source_location>
#include <string>
#include <string_view>

namespace Test {
using namespace Engine::Media;

/// Fail in release builds too, preserving the call site in diagnostics.
inline void check(bool condition, std::source_location site = std::source_location::current())
{
    if (!condition)
        throw std::runtime_error(std::string(site.file_name()) + ":" + std::to_string(site.line()) + " check failed");
}

/// Accept only the requested public error category.
inline void rejects(ErrorCode code, auto operation, std::source_location site = std::source_location::current())
{
    try {
        operation();
    } catch (const Error& error) {
        if (error.code() == code)
            return;
        throw;
    }
    check(false, site);
}

/// P01. Verify pixel and sample operations independently of codecs.
void filtering();
/// P04. Verify AVC syntax and reconstructed pictures.
void pictures();
/// P06. Check reference picture state.
void videoLifecycle();
/// P05. Verify spectral samples and measure reconstructed audio.
void sound();
/// P06. Check priming and drain semantics.
void audioLifecycle();
/// P02. Resolve sample metadata from a literal MOV fixture.
void input();
/// P03. Exercise local atom and media-data boundaries.
void bounds();
/// P07. Verify the muxed tracks and optionally save a sample.
void outputMovie(const char* path);
/// P09. Check selective filtering and AAC presentation compensation.
void processing();
}
