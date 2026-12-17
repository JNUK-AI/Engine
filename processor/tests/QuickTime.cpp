#include "Test.h"
#include <algorithm>
#include <processor/QuickTime.h>
#include <string_view>

namespace Test {
namespace {
    /// Fixture builder independent of the production atom writer. Every table
    /// below is literal, including the physical chunk locations and run lengths.
    Bytes atom(std::string_view type, Bytes payload)
    {
        auto size = payload.size() + 8;
        Bytes result { 0, 0, uint8_t(size >> 8), uint8_t(size) };
        result.insert(result.end(), type.begin(), type.end());
        result.insert(result.end(), payload.begin(), payload.end());
        return result;
    }

    /// Concatenate literal fixture fragments without computing any media offsets.
    Bytes join(std::initializer_list<Bytes> parts)
    {
        Bytes result;
        for (auto& part : parts)
            result.insert(result.end(), part.begin(), part.end());
        return result;
    }

    /// The second chunk starts after one byte of unused media data. Its sample
    /// duration, size and decode-to-presentation offset differ from the first run.
    Bytes fixture()
    {
        auto brand = atom("ftyp", { 'q', 't', ' ', ' ', 0, 0, 0, 0, 'q', 't', ' ', ' ' });
        auto media = atom("mdat", { 1, 2, 3, 4, 5, 0xff, 6, 7, 8, 9 });
        Bytes fields(78);
        fields[7] = 1;
        fields[25] = 16;
        fields[27] = 16;
        auto config = atom("avcC", { 1, 66, 192, 52, 255, 225, 0, 6, 0x67, 66, 192, 52, 0xda, 0x79, 1, 0, 4, 0x68, 0xce, 0x3c, 0x80 });
        auto entry = atom("avc1", join({ fields, config }));
        auto table = atom("stbl", join({
                                      atom("stsd", join({ { 0, 0, 0, 0, 0, 0, 0, 1 }, entry })),
                                      atom("stsc", { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1 }),
                                      atom("stsz", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 4 }),
                                      atom("co64", { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 28, 0, 0, 0, 0, 0, 0, 0, 34 }),
                                      atom("stts", { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 40, 0, 0, 0, 1, 0, 0, 0, 20 }),
                                      atom("ctts", { 1, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 10, 0, 0, 0, 1, 255, 255, 255, 246 }),
                                      atom("stss", { 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1 }),
                                  }));
        auto handler = atom("hdlr", join({ { 0, 0, 0, 0, 'm', 'h', 'l', 'r', 'v', 'i', 'd', 'e' }, Bytes(13) }));
        auto trackHeader = atom("mdhd", join({ Bytes(12), { 0, 0, 3, 232, 0, 0, 0, 100 }, Bytes(4) }));
        auto movieHeader = atom("mvhd", join({ Bytes(12), { 0, 0, 2, 88, 0, 0, 0, 60 }, Bytes(80) }));
        auto edits = atom("edts", atom("elst", { 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 54, 0, 0, 0, 10, 0, 1, 0, 0 }));
        auto references = atom("dinf", atom("dref", join({ { 0, 0, 0, 0, 0, 0, 0, 1 }, atom("url ", { 0, 0, 0, 1 }) })));
        auto track = atom("trak", join({ edits, atom("mdia", join({ trackHeader, handler, atom("minf", join({ references, table })) })) }));
        return join({ brand, media, atom("moov", join({ movieHeader, track })) });
    }

    /// Locate a single field in the independent fixture for one-fault mutations.
    void change(Bytes& bytes, std::string_view name, size_t index, uint8_t value)
    {
        auto start = std::ranges::search(bytes, name).begin();
        check(start != bytes.end());
        bytes.at(start - bytes.begin() + 4 + index) = value;
    }
}

void input()
{
    auto movie = demuxQuickTime(fixture());
    check(movie.timeScale == 600 && movie.tracks.size() == 1);
    auto& track = movie.tracks.front();
    check(track.timeScale == 1000 && std::get<AvcConfig>(track.config).width == 16);
    check(track.edits == std::vector<Edit>({ { 54, 10 } }));
    check(track.packets == std::vector<Packet>({ { { 1, 2 }, 40, 10, true }, { { 3, 4, 5 }, 40, 10, false }, { { 6, 7, 8, 9 }, 20, -10, false } }));
}

void bounds()
{
    auto bytes = fixture();
    for (size_t i = 0; i < bytes.size(); ++i)
        rejects(ErrorCode::InvalidData, [&] { demuxQuickTime(ByteView(bytes).first(i)); });
    auto corrupt = [&](std::string_view box, size_t index, uint8_t value) {
        auto copy = bytes;
        change(copy, box, index, value);
        rejects(ErrorCode::InvalidData, [&] { demuxQuickTime(copy); });
    };
    corrupt("co64", 15, 2);
    corrupt("co64", 23, 35);
    corrupt("co64", 23, 31);
    corrupt("co64", 8, 255);
    corrupt("stsz", 8, 255);
    corrupt("stts", 11, 4);
    corrupt("stsc", 23, 1);
    corrupt("stss", 11, 0);
    corrupt("ctts", 11, 0);
    corrupt("stsd", 11, 1);
    auto external = bytes;
    change(external, "url ", 3, 0);
    rejects(ErrorCode::Unsupported, [&] { demuxQuickTime(external); });
    change(bytes, "ftyp", 0, 'i');
    change(bytes, "ftyp", 8, 'i');
    rejects(ErrorCode::Unsupported, [&] { demuxQuickTime(bytes); });
}
}
