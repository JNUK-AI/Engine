package ProcessorDesign {
    doc /* DA-01. A synchronous, in-memory library. Each codec instance belongs to one
           stream. All payloads returned to callers own their storage. */

    item def FileImage { attribute bytes : ScalarValues::Integer[0..*]; }
    item def Packet {
        attribute duration : ScalarValues::Integer;
        attribute compositionOffset : ScalarValues::Integer;
        attribute sync : ScalarValues::Boolean;
        item payload : FileImage;
    }
    item def Edit {
        attribute movieDuration : ScalarValues::Integer;
        attribute mediaStart : ScalarValues::Integer;
    }
    item def AvcConfig {
        attribute width : ScalarValues::Integer;
        attribute height : ScalarValues::Integer;
        item avcC : FileImage;
    }
    item def AacConfig {
        attribute sampleRate : ScalarValues::Integer;
        attribute channels : ScalarValues::Integer;
    }
    item def Track {
        doc /* Exactly one configuration. DTS is the prefix sum of durations,
               PTS is DTS plus compositionOffset. Apply edits in movie order. */
        attribute timeScale : ScalarValues::Integer;
        item video : AvcConfig[0..1];
        item audio : AacConfig[0..1];
        item packets : Packet[1..*] ordered;
        item edits : Edit[0..*] ordered;
    }
    item def Movie {
        attribute timeScale : ScalarValues::Integer;
        item tracks : Track[1..*] ordered;
    }
    item def VideoFrame {
        doc /* 8-bit I420. Full luma followed by quarter-size Cb and Cr planes. */
        attribute width : ScalarValues::Integer;
        attribute height : ScalarValues::Integer;
        item pixels : FileImage;
    }
    item def AudioFrame {
        doc /* 1024 sample frames per channel. Interleaved, normalized PCM. */
        attribute samples : ScalarValues::Real[1024..2048];
    }

    part def QuickTime {
        action demux { in item source : FileImage; out item result : Movie; }
        action mux { in item source : Movie; out item result : FileImage; }
    }
    part def Filters {
        action grayscale { inout item picture : VideoFrame; }
        action applyGain { inout item sound : AudioFrame; in attribute gain : ScalarValues::Real; }
    }
    item def Intra;
    item def Predicted;
    item def Submit;
    item def Finish;
    part def AvcSession {
        item format : AvcConfig;
        item referencePicture : VideoFrame[0..1];
        action encode { in item picture : VideoFrame; out item sample : Packet; }
        action decode { in item sample : Packet; out item picture : VideoFrame; }
        state referenceState {
            entry; then empty;
            state empty;
            transition first empty accept Intra then ready;
            state ready;
            transition first ready accept Predicted then ready;
            transition first ready accept Intra then ready;
        }
    }
    part def AacSession {
        item format : AacConfig;
        item overlap : AudioFrame;
        action encode { in item sound : AudioFrame; out item sample : Packet; }
        action decode { in item sample : Packet; out item sound : AudioFrame; }
        action finish { out item tail : Packet; }
        state encoderState {
            entry; then empty;
            state empty;
            transition first empty accept Submit then active;
            state active;
            transition first active accept Submit then active;
            transition first active accept Finish then drained;
            state drained;
        }
    }
    part def Processor {
        action processQuickTime {
            in item source : FileImage;
            in attribute convertToGray : ScalarValues::Boolean;
            in attribute gain : ScalarValues::Real[0..1];
            out item result : FileImage;
        }
        part container : QuickTime;
        part filters : Filters;
        part video : AvcSession[0..*];
        part audio : AacSession[0..*];
    }
    part library : Processor;

    requirement <P01> filtering {
        subject system : Processor;
        doc /* Grayscale shall set chroma to 128 while preserving luma.
               Finite nonnegative linear gain shall saturate to [-1,1].
               Invalid arguments shall not partially modify a frame. */
    }
    requirement <P02> input {
        subject system : Processor;
        doc /* Demux self-contained, nonfragmented QuickTime avc1 and mp4a.
               Resolve stsc, stsz, stco/co64, stts, ctts, stss and unit-rate edits.
               Preserve sample boundaries, codec setup, timing and sync status. */
    }
    requirement <P03> bounds {
        subject system : Processor;
        doc /* Reject truncated, inconsistent or out-of-mdat samples before use.
               Bound allocation from counts and report unsupported features explicitly.
               Reject external data references and overlapping media intervals. */
    }
    requirement <P04> pictures {
        subject system : Processor;
        doc /* Encode and decode progressive 8-bit 4:2:0 AVC Baseline, one slice,
               IDR I_PCM and P_SKIP with I_PCM updates, one reference, POC type 2,
               disabled deblocking. Preserve even visible dimensions and pixel values.
               Interpret parameter sets and 1, 2 or 4 byte NAL lengths. Permit
               auxiliary AUD, SEI and filler around the single coded slice. */
    }
    requirement <P05> sound {
        subject system : Processor;
        doc /* Encode and decode raw AAC-LC mono or stereo at 44100 or 48000 Hz.
               Support long sine windows and spectral Huffman coding. Preserve silence,
               channel order and a reference tone above 35 dB signal to noise ratio. */
    }
    requirement <P06> lifecycle {
        subject system : Processor;
        doc /* Require a reference before prediction. Commit state only on success.
               AAC encoding adds one priming block and shall emit one final packet
               on finish after input. Reject subsequent calls. */
    }
    requirement <P07> outputMovie {
        subject system : Processor;
        doc /* Mux a self-contained QuickTime movie. Reopen both tracks after
               filtering, retaining payloads, timing, edit lists and sync information. */
    }
    requirement <P08> independence {
        subject system : Processor;
        doc /* Build the library and executable tests with C++23 and its standard
               library only. Do not invoke external media programs. */
    }

    requirement <P09> processing {
        subject system : Processor;
        doc /* Process a movie with optional grayscale and gain. Preserve untouched
               encoded tracks. Retain presentation timing and compensate for AAC
               encoder priming on the sample-rate clock. */
    }

    satisfy processing by library;
    satisfy filtering by library;
    satisfy input by library;
    satisfy bounds by library;
    satisfy pictures by library;
    satisfy sound by library;
    satisfy lifecycle by library;
    satisfy outputMovie by library;
    satisfy independence by library;

    verification def Filtering { subject sut : Processor; objective { verify filtering; } }
    verification def Input { subject sut : Processor; objective { verify input; } }
    verification def Bounds { subject sut : Processor; objective { verify bounds; } }
    verification def Pictures { subject sut : Processor; objective { verify pictures; } }
    verification def Sound { subject sut : Processor; objective { verify sound; } }
    verification def Lifecycle { subject sut : Processor; objective { verify lifecycle; } }
    verification def OutputMovie { subject sut : Processor; objective { verify outputMovie; } }
    verification def Processing { subject sut : Processor; objective { verify processing; } }
    verification def Independence { subject sut : Processor; objective { verify independence; } }
}
