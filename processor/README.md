# Engine Processor

A C++23 static library for in-memory QuickTime demuxing, filtering, decoding,
encoding and muxing. The library and tests use only the C++ standard library.
All media processing runs on the CPU. OpenCL is optional in the design and
unused in this implementation.

**Compatibility is deliberately narrow.** The demuxer can extract AVC samples
that the decoder cannot play. Most camera and web H.264 streams use prediction
or residual coding outside this first implementation. A successful round trip
with this library does not establish compatibility with other players.

## Build and try it

Use CMake 3.25 or newer and a compiler with a C++23 standard library. No packages
are fetched. The optional example needs C++23 exclusive file creation.

```sh
cmake -S . -B build/demo -DCMAKE_BUILD_TYPE=Release -DPROCESSOR_BUILD_EXAMPLE=ON
cmake --build build/demo --parallel
ctest --test-dir build/demo --output-on-failure
build/demo/processor_tests OutputMovie build/demo/input.mov
build/demo/process_movie build/demo/input.mov build/demo/output.mov
```

The final two commands create new files and refuse to overwrite them. The input
is a short synthetic two-track fixture. The [example](examples/ProcessMovie.cpp)
reads the complete file, converts video to grayscale, halves audio amplitude
and writes a new movie. Use a fresh destination for another run.

## Use the library

From a CMake parent with this directory as a child, use
`add_subdirectory(processor)` and link the consumer with
`target_link_libraries(my_app PRIVATE Engine::Processor)`. The target propagates
its public include directory and C++23 requirement.

```cpp
#include <processor/Processing.h>

Engine::Media::Bytes attenuate(Engine::Media::ByteView movie)
{
    return Engine::Media::processQuickTime(movie, { .gain = 0.5f });
}
```

Omitting a filter preserves that track's encoded packets. The convenience
function rebuilds the movie and drops ancillary metadata and non-media tracks.
For independent stages, start with [QuickTime.h](include/processor/QuickTime.h),
[Avc.h](include/processor/Avc.h), [Aac.h](include/processor/Aac.h) and
[Filters.h](include/processor/Filters.h). [Movie.cpp](tests/Movie.cpp) builds
both streams from raw frames and reopens them.

* Each track has a time scale in ticks per second. Decode time starts at zero.
  Add packet durations to advance it. Add the composition offset to a packet's
  decode time for presentation time. Edits map movie durations to track starts.
* Give each stream its own encoder and decoder. Feed packets in decode order.
  Keep an instance on one thread at a time. Returned vectors own their data.
* Audio input is normalized interleaved float PCM. Encode 1024 samples per
  channel at a time. Pad any partial input block with zeros. Call `finish()`
  once and include its packet. The first decoded block is priming. Set the
  edit's media start to 1024 on the sample-rate clock and use the original
  unpadded playback duration in movie ticks. The processing API manages this
  delay on contiguous AAC tracks, including an existing priming edit.
* Catch [Engine::Media::Error](include/processor/Media.h) and inspect `code()`
  to distinguish invalid caller input, stream state, malformed data and
  unsupported features. Allocation failures propagate separately.

## Implemented profile

| Stage | Accepted or produced | Limits |
| --- | --- | --- |
| QuickTime | Self-contained, unfragmented MOV, optional `ftyp` with `qt  ` major or compatible brand, one `avc1` or `mp4a` description per media track | Whole file and owned packet copies in memory, one million packets total, disjoint chunks. No external data, encryption or fragmented media |
| Timing | `stsc`, `stsz`, `stco` or `co64`, `stts`, `ctts`, `stss` and unit-rate `elst` | Writer uses 32-bit atom sizes, offsets, durations and version-zero edits. One chunk per track |
| AVC | Progressive Baseline 8-bit I420, even sizes through 4096 × 2160. IDR with I_PCM and predicted pictures using P_SKIP or I_PCM updates | One slice, one reference, one SPS/PPS, POC type 2, disabled deblocking, no VUI. No motion vectors, transform residuals, CABAC or B-frames. PCM can produce very large files. No bitrate or level compliance guarantee |
| AAC | Raw AAC-LC blocks at 44.1 or 48 kHz, mono or stereo. Long sine windows. Decoder reads spectral books 1–11, zero bands and mid/side stereo | No short windows, KBD, pulse, TNS, intensity stereo, PNS, SBR or ADTS. Encoder uses uniform quantization per channel and escape book 11. No target bitrate or psychoacoustic tuning |
| Filters | Neutral Cb/Cr with unchanged Y, finite nonnegative gain clipped to [-1, 1] | Gain processing requires a sample-rate clock, zero composition offsets and 1024-tick packets except for a possible shorter last packet |

## Design and verification

The [SysML v2 model](model/Processor.sysml) is the baseline for the
[design authority record and test map](docs/DesignAuthority.md). Consult that
record for the change process, format references, test evidence and open limits.
CTest registers the model check when the `sysml` CLI is available. Pass
`-DPROCESSOR_SYSML=/path/to/sysml` to specify it. The profile checks requirement
structure. It cannot prove the behaviour of the library.

```sh
sysml check model
sysml validate --profile sysml-2.0-requirements-structure-v1 model
clang-format --dry-run --Werror include/processor/*.h src/*.h src/*.cpp tests/*.h tests/*.cpp examples/*.cpp
doxygen Doxyfile
```

Doxygen writes `build/doxygen/html/index.html`. WebKit formatting is selected in
[.clang-format](.clang-format). A separate instrumented build can be run with
Clang on Linux.

```sh
cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"
cmake --build build/check --parallel
ctest --test-dir build/check --output-on-failure
```
