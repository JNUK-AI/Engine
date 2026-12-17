# Engine Processor architecture

Processor is a synchronous, in-memory C++23 library. Applications link the
`Engine::Processor` static library target and use the `Engine::Media` namespace.
The caller owns file I/O and scheduling. The [example](examples/ProcessMovie.cpp)
shows that boundary. There is no dependency on the Engine editor, player or
graphics stack.

The [SysML model](model/Processor.sysml) defines the contracts. The
[design authority record](docs/DesignAuthority.md) maps each requirement to a
verification objective. See [AGENTS.md](AGENTS.md) for the change workflow.

## Processing a movie

[processQuickTime](src/Processing.cpp) composes the stages below. Applications
can also call each stage directly. Filter selection applies to every track of
the corresponding media type.

```mermaid
flowchart LR
    Source["Borrowed MOV bytes"] --> Reader["demuxQuickTime"]
    Reader --> Tracks["Owned tracks in decode order"]
    Tracks -->|grayscale| VDec["AVC decode"]
    VDec --> Gray["I420 grayscale"] --> VEnc["AVC encode"]
    Tracks -->|gain supplied| ADec["AAC decode"]
    ADec --> Gain["PCM gain"] --> AEnc["AAC encode and drain"]
    VEnc --> Writer["muxQuickTime"]
    AEnc --> Writer
    Tracks -->|filter omitted| Writer
    Writer --> Output["Owned MOV bytes"]
```

An omitted filter preserves the track's encoded packets. Supplying a gain of
`1.0f` still decodes and re-encodes AAC. Omit `gain` to avoid that lossy step.
The writer rebuilds the container, so even a pass-through operation can change
file layout and omit ancillary metadata and non-media tracks.

## Component boundaries

| Responsibility | Implementation | Model |
| --- | --- | --- |
| Own encoded samples, frame storage, configuration and error categories | [Media.h](include/processor/Media.h) and [QuickTime.h](include/processor/QuickTime.h) | Shared items |
| Resolve atoms, sample tables and media extents into tracks | [QuickTimeReader.cpp](src/QuickTimeReader.cpp), [Binary.h](src/Binary.h) | P02, P03 |
| Maintain a reference picture and parse or write length-prefixed AVC units | [Avc.cpp](src/Avc.cpp) | P04, P06 |
| Maintain audio overlap, quantize spectral lines and reconstruct PCM | [AacEncoder.cpp](src/AacEncoder.cpp), [AacDecoder.cpp](src/AacDecoder.cpp), [transform](src/AacTransform.cpp), [Huffman tables](src/AacHuffman.cpp) | P05, P06 |
| Modify decoded pixels or samples in place | [Filters.cpp](src/Filters.cpp) | P01 |
| Select tracks and reconcile codec delay with presentation edits | [Processing.cpp](src/Processing.cpp) | P09 |
| Serialize one chunk per track, timing tables and movie headers | [QuickTimeWriter.cpp](src/QuickTimeWriter.cpp) | P07 |
| Declare build inputs and check explicit link dependencies | [CMakeLists.txt](CMakeLists.txt), [Independence.cmake](tests/Independence.cmake) | P08 |

## Ownership and failure boundaries

- A `ByteView` borrows input for one call. A returned `Movie` owns its tracks,
  configurations, edits and packet bytes. A caller can release the input after
  demuxing. Whole-file processing can hold the original bytes, copied samples
  and new output in memory simultaneously.
- Each track has one sample description. The reader resolves chunk offsets and
  sample sizes, checks that samples lie within media payloads and rejects
  overlapping chunks. The aggregate limit is one million packets. The writer
  uses 32-bit offsets and durations, so some readable inputs exceed its limits.
- Use separate codec instances per stream and direction. Serialize calls on each
  instance. A failed decode leaves the previous reference or overlap available
  for a retry. Filters validate input before mutation.
- `ErrorCode::InvalidArgument` covers caller data, `InvalidState` covers illegal
  operation order, `InvalidData` covers malformed media and `Unsupported` covers
  features outside the implemented profile. Allocation failures propagate.

## Clocks and codec state

Packets are stored in decode order. In track ticks, a packet's decode time is
the sum of all preceding durations. Its presentation time adds its signed
`compositionOffset`. Each unit-rate edit pairs a duration in **movie ticks**
with a start in **track ticks**. A start of `-1` represents a gap.

### Video

An IDR establishes the reference picture. Predicted pictures reuse unchanged
macroblocks and carry changed blocks as intra PCM. Grayscale leaves the I420
luma plane intact and sets both chroma planes to 128. Re-encoding uses the
source duration and sync flag, preserves the composition offset and replaces
the track's AVC configuration.

The demuxer can extract a valid AVC track whose coding tools the decoder
does not implement. A gain-only operation can pass that video through. A
grayscale operation needs a decodable picture for every packet.

### Audio

AAC-LC uses 1024 samples per channel per block. The decoder saves the overlap
for the next block. The encoder starts empty, becomes active on the first
successful submission and emits its final packet on a single call to `finish()`.
Further submissions or drains fail. Gain processing requires the sample-rate
clock, zero composition offsets and full blocks except for a possible short
final duration.

Encoding introduces one block of delay. When an existing edit list already
hides the first block and another packet follows, processing decodes that
block for overlap and reuses its slot for new priming. Otherwise it adds 1024
track ticks to each real media start, creating an edit if needed. Gaps remain
unchanged. The tail packet keeps the original final duration.

For example, 1536 audible samples at 48 kHz occupy 768 movie ticks at a
24 kHz movie clock. After encoding, an edit starting at track tick 1024
still presents 768 movie ticks. [Processing.cpp in the tests](tests/Processing.cpp)
exercises this case and the existing-edit path.

See the [implemented profile](README.md#implemented-profile) for precise
format limits. The tests use project-generated media, literal bitstreams and
analytic expectations. Playback interoperability remains unverified.
