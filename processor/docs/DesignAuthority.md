# Design authority record DA-01

**Status** — Model checked. Candidate for owner review. No release approval is implied.

The [SysML v2 model](../model/Processor.sysml) owns the requirements, data contracts,
state transitions and verification objectives. The project owner decides changes
in scope or dependencies. The implementer records the design and executable
evidence. The reviewer checks the evidence and records acceptance or exceptions
here before declaring a baseline released.

## Change process

1. Identify the affected requirement IDs and describe the use case, alternatives,
   dependencies, compatibility and failure modes in a numbered decision record.
2. Change the model first. Check syntax and the requirements-structure profile.
   Compare every verification objective with the test map below.
3. Add a failing executable case for each changed behaviour, implement the smallest
   coherent change, then refactor with the tests green. Include malformed input.
4. Re-run the full suite with sanitizers, review the public contracts, check style
   and generate the reference documentation. Record evidence, gaps and disposition.
   A passing model check only covers the selected profile.

## Decisions and consequences

* **DA-01a** — C++23 and standard library only, including tests. OpenCL is permitted
  but unused. CPU code and deterministic synthetic media form a reference for any
  future acceleration. Build, documentation and model tools do not handle media.
* **DA-01b** — Whole-file input with owned per-track packets keeps caller buffers,
  file I/O, rendering and scheduling outside the codec lifecycle. Size limits and
  validation bound the metadata expansion. Long recordings will need a streaming
  interface. An edit list is preserved separately from the media timeline.
* **DA-01c** — A narrow, implementable bitstream profile allows verification of actual
  syntax and sample values. AVC uses intra PCM and unchanged-block prediction to
  avoid transform loss at the expense of bitrate. AAC uses overlapped transform
  blocks and quantization. A 1024-sample edit removes encoder priming. Each
  direction has its own history. The caller serializes use of each instance.
* **DA-01d** — The demuxer may return AVC streams beyond the decoder profile.
  Reject unsupported decoding tools. Distinguish bad arguments, invalid state,
  malformed data and unsupported features. No shell commands or plugin fallback.

## Verification map

| Requirement | Suite | Acceptance evidence |
| --- | --- | --- |
| P01 | Filtering | Exact plane and PCM values, rejected edits leave input intact |
| P02 | Input | Manually assembled atom tables independent of the writer |
| P03 | Bounds | Truncation, offset, size and table consistency failures |
| P04 | Pictures | Known parameter and slice fields, escaped bytes, crop and prediction |
| P05 | Sound | Known raw block, channel isolation, silence and measured tone error |
| P06 | Lifecycle | Missing reference, rejected input, tail and terminal states |
| P07 | OutputMovie | Demux both encoded streams, compare timelines and decode filtered samples |
| P08 | Independence | Review CMake link inputs and build without optional packages |
| P09 | Processing | Selective filtering, untouched packet equality and priming edits |

## Format references

The container design follows Apple's [QuickTime File Format](https://developer.apple.com/documentation/quicktime-file-format),
including [sample descriptions](https://developer.apple.com/documentation/quicktime-file-format/sample_description_atom)
and [timing runs](https://developer.apple.com/documentation/quicktime-file-format/time-to-sample_atom/time-to-sample_table).
For AVC see [ITU-T H.264](https://www.itu.int/rec/T-REC-H.264), clauses 7–9,
particularly the [macroblock syntax](https://www.itu.int/rec/dologin_pub.asp?id=T-REC-H.264-201402-S%21%21PDF-E&lang=e&type=items).
For the AAC core see [ISO/IEC 13818-7](https://www.iso.org/standard/43345.html),
[Tables 45–46, clauses 9–15 and Annex A](https://ossrs.io/lts/zh-cn/assets/files/ISO_IEC_13818-7-AAC-2004-67b015c6ddfc9a4af83665738477124a.pdf).

## DA-02 — Input compatibility and sample ownership

P03 and P04 require local sample bytes and field-based AVC validation. A fixed
byte comparison rejects equivalent streams with a different level, parameter
IDs or length prefix. Parse the admitted syntax, bound each NAL independently
and tolerate auxiliary non-picture units. Require disjoint sample ranges and
check self-containment when a data reference table is present. This excludes
files with intentional references to the same physical bytes. Add independent
configuration and offset mutations before changing the readers.

## DA-03 — Selective processing

P09 composes the existing stages for a complete file. Preserve unselected media
without decoding. For AAC, accept a sample-rate clock and contiguous 1024-sample
blocks with a possibly shorter final duration. Reuse an existing hidden priming
block or compensate for the extra packet with an edit. Fail before returning
any output on a timeline that cannot be represented. Test with both edited and
unedited input. This is a convenience API above the independent codec classes.

## Candidate verification record

The first model passed syntax and bounded requirements-structure validation
before code was added. The same profile passed after the DA-02 and DA-03
changes. Tests preceded each stage. The first builds failed at the missing
interfaces. DA-02 reproduced two behavioural failures on the working library
before the parser changes. The [test sources](../tests) are the executable
evidence for this candidate.

| Check | Observed result |
| --- | --- |
| GCC 16.2, debug and release | All 10 CTest entries passed in both builds |
| Clang 22.1, debug | All 10 entries passed with address and undefined behaviour instrumentation and leak detection |
| P05 reference tone | 997 Hz, five blocks, 61.5 dB SNR at 48 kHz mono and 62.4 dB at 44.1 kHz stereo with a silent right channel |
| P08 dependencies | CMake checks the explicit link inputs. The GCC test executable lists only the standard C++, math, compiler and C runtimes |
| Documentation and format | Doxygen 1.16.1 with private and anonymous members enabled, warnings treated as errors. WebKit clang-format 22.1 check passed |
| File example | Created a two-track fixture, processed it, reopened and processed the result, then verified exclusive creation rejects a reused path |

**Disposition** — Candidate verified against the listed cases. Independent
owner acceptance remains open. No external player, media probe, reference codec
or third-party fixture was used to validate the implementation. The elementary
stream checks use literal byte vectors and analytic expectations. These do not
establish general codec conformance, playback interoperability, real-time
performance or quality on arbitrary recordings. The [profile limits](../README.md#implemented-profile)
are part of this candidate's scope.
