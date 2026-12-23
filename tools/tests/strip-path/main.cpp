// The strips' short way (libdol-nx patch 0010) against the long one: random GX
// command streams - descriptors, tables, arrays, some of them running past the
// end of memory, runs of strips - run through the command processor as the
// renderer runs it (draws deferred and joined: gx_deferred.hpp) and as it never
// takes a short cut (every record expanded). Same draws, same vertices, bit for bit.
//
//   strip-path [streams] [seed]
//   strip-path --speed            time per strip, a battle frame's shape
#include "gx_deferred.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

using namespace wiinx::gx;
using dol::gx_native::DeferredDraw;

namespace {
std::mt19937 gRandom;
int Pick(int n) { return static_cast<int>(gRandom() % static_cast<unsigned>(n)); }
bool Chance(int percent) { return Pick(100) < percent; }

constexpr std::uint32_t kBase = 0x10000000, kSize = 24 << 20;  // (more than 65535 * 255: some windows fit whole)
std::vector<std::uint8_t> gMemory;
const std::uint8_t* Memory(std::uint32_t address, std::uint32_t size) {
    if (address < kBase || address - kBase > kSize || size > kSize - (address - kBase)) {
        return nullptr;
    }
    return gMemory.data() + (address - kBase);
}

struct List {
    std::vector<std::uint8_t> bytes;
    void U8(std::uint32_t v) { bytes.push_back(static_cast<std::uint8_t>(v)); }
    void U16(std::uint32_t v) { U8(v >> 8), U8(v); }
    void U32(std::uint32_t v) { U16(v >> 16), U16(v); }
    void CP(std::uint32_t reg, std::uint32_t value) { U8(0x08), U8(reg), U32(value); }
};

// what a list of draws came to: each draw's shape, and every vertex
struct Result {
    std::vector<std::uint32_t> draws;
    std::vector<float> vertices;
    std::size_t entries = 0;
};

// `split`: batches sent at these draw numbers (a state change)
Result Run(const std::vector<std::uint8_t>& stream, bool fused, const std::vector<bool>& split) {
    Result result;
    State state;
    std::vector<DeferredDraw> deferred;
    std::vector<ConversionPlan> plans;
    std::vector<std::uint8_t> arena;
    std::vector<float> converted;
    std::uint32_t epoch = 0, count = 0;
    const auto send = [&] {
        const std::size_t at = result.vertices.size();
        result.vertices.resize(at + count * kVertexFloats);
        dol::gx_native::fill_vertices(result.vertices.data() + at, converted, count, deferred, plans, arena);
        result.entries += deferred.size();
        deferred.clear(), plans.clear(), arena.clear();
        epoch = count = 0;
    };
    CommandProcessor processor(state, Memory, [&](const Draw& d) {
        const std::size_t n = result.draws.size() / 2;
        if (n < split.size() && split[n]) {
            send();
        }
        result.draws.push_back(d.primitive), result.draws.push_back(d.count);
        converted.resize((count + d.count) * kVertexFloats);
        if (d.fused) {
            dol::gx_native::defer_draw(d, count, deferred, plans, arena, epoch);
        } else if (ConvertVertices(*d.plan, d.records, d.bytes, d.count, converted.data() + count * kVertexFloats) != d.count) {
            std::printf("a draw not converted\n");
            std::exit(1);
        }
        count += d.count;
    });
    processor.SetFusedConversion(fused);
    // (in pieces, as the FIFO hands them over: a command may arrive in halves)
    std::size_t at = 0;
    while (at < stream.size()) {
        const std::size_t ran = processor.Run(stream.data() + at, stream.size() - at);
        if (ran == 0) {
            break;
        }
        at += ran;
    }
    send();
    result.draws.push_back(static_cast<std::uint32_t>(at));
    return result;
}

struct Shape {
    std::uint32_t lo = 0, hi = 0;
    std::size_t record = 0;               // bytes a stream record takes
    std::vector<int> fields;              // its fields: bytes of each, negative for an index
};

std::vector<std::uint8_t> RandomStream() {
    List list;
    std::uint32_t lo = 0, hi = 0, a[8], b[8], c[8];
    const auto descriptor = [&] {
        lo = (Chance(30) ? 1u : 0u) | static_cast<std::uint32_t>(1 + Pick(3)) << 9 |
             static_cast<std::uint32_t>(Pick(4)) << 11 | static_cast<std::uint32_t>(Pick(4)) << 13;
        hi = static_cast<std::uint32_t>(Pick(4)) | static_cast<std::uint32_t>(Pick(4)) << 2;
        list.CP(0x50, lo), list.CP(0x60, hi);
    };
    const auto table = [&](int t) {
        a[t] = static_cast<std::uint32_t>(Pick(2)) | static_cast<std::uint32_t>(Pick(5)) << 1 | static_cast<std::uint32_t>(Pick(16)) << 4 |
               static_cast<std::uint32_t>(Pick(2)) << 9 | static_cast<std::uint32_t>(Pick(5)) << 10 |
               static_cast<std::uint32_t>(Pick(6)) << 14 | static_cast<std::uint32_t>(Pick(2)) << 21 |
               static_cast<std::uint32_t>(Pick(5)) << 22 | static_cast<std::uint32_t>(Pick(16)) << 25;
        b[t] = static_cast<std::uint32_t>(Pick(2)) | static_cast<std::uint32_t>(Pick(5)) << 1 | static_cast<std::uint32_t>(Pick(16)) << 4;
        c[t] = 0;
        list.CP(0x70u + t, a[t]), list.CP(0x80u + t, b[t]), list.CP(0x90u + t, c[t]);
    };
    const auto array = [&](int i) {
        const std::uint32_t at = Chance(75) ? static_cast<std::uint32_t>(Pick(kSize / 4)) : kSize - static_cast<std::uint32_t>(Pick(4000));
        list.CP(0xA0u + i, kBase + at);
        list.CP(0xB0u + i, static_cast<std::uint32_t>(Chance(80) ? 4 + Pick(32) : Pick(256)));
    };
    descriptor();
    for (int t = 0; t < 8; ++t) table(t);
    for (int i = 0; i < 6; ++i) array(i);
    // the record of a table's draws, asked of the processor's own arithmetic
    const auto record = [&](int t) {
        std::size_t bytes = (lo & 1) ? 1 : 0;
        VertexFormat f;
        f.format[VaPos] = {static_cast<std::uint8_t>(a[t] & 1), static_cast<std::uint8_t>(a[t] >> 1 & 7), 0};
        f.format[VaNrm] = {static_cast<std::uint8_t>(a[t] >> 9 & 1), static_cast<std::uint8_t>(a[t] >> 10 & 7), 0};
        f.format[VaClr0] = {static_cast<std::uint8_t>(a[t] >> 13 & 1), static_cast<std::uint8_t>(a[t] >> 14 & 7), 0};
        f.format[VaTex0] = {static_cast<std::uint8_t>(a[t] >> 21 & 1), static_cast<std::uint8_t>(a[t] >> 22 & 7), 0};
        f.format[VaTex0 + 1] = {static_cast<std::uint8_t>(b[t] & 1), static_cast<std::uint8_t>(b[t] >> 1 & 7), 0};
        const auto add = [&](std::uint8_t attr, std::uint32_t type) {
            bytes += type == 0 ? 0 : type == 1 ? PackedAttrSize(attr, f.format[attr]) : type == 2 ? 1 : 2;
        };
        add(VaPos, lo >> 9 & 3), add(VaNrm, lo >> 11 & 3), add(VaClr0, lo >> 13 & 3), add(VaTex0, hi & 3), add(VaTex0 + 1, hi >> 2 & 3);
        return bytes;
    };
    const int groups = 6 + Pick(10);
    for (int g = 0; g < groups; ++g) {
        switch (Pick(6)) {
        case 0: descriptor(); break;
        case 1: table(Pick(8)); break;
        case 2: case 3: array(Pick(6)); break;
        case 4: list.CP(0x50, lo); break;  // (the same again)
        default: break;
        }
        int t = Pick(8);
        for (int s = 1 + Pick(12); s > 0; --s) {
            if (Chance(5)) t = Pick(8);
            if (Chance(5)) list.U8(0);
            const int count = Chance(3) ? 0 : Chance(4) ? 200 + Pick(200) : 3 + Pick(12);
            static const std::uint8_t kinds[] = {0x98, 0x98, 0x98, 0x90, 0x80, 0xA0, 0xA8, 0xB8};
            list.U8(kinds[Pick(8)] | t), list.U16(count);
            const bool small = Chance(60);  // (low indices: near arrays' ends some are in memory, some not)
            const std::size_t bytes = record(t) * count;
            for (std::size_t i = 0; i < bytes; ++i) list.U8(small && Chance(60) ? 0 : Pick(256));
        }
    }
    if (Chance(20)) list.bytes.resize(list.bytes.size() - Pick(static_cast<int>(std::min<std::size_t>(40, list.bytes.size()))));
    return list.bytes;
}

int CompareStreams(int streams, unsigned seed) {
    gRandom.seed(seed);
    long draws = 0, vertices = 0, entries = 0;
    int wrong = 0;
    for (int n = 0; n < streams; ++n) {
        const std::vector<std::uint8_t> stream = RandomStream();
        std::vector<bool> split(300);
        for (auto&& s : split) s = Chance(8);
        const Result slow = Run(stream, false, split), fast = Run(stream, true, split);
        draws += static_cast<long>(slow.draws.size() / 2);
        vertices += static_cast<long>(slow.vertices.size() / kVertexFloats);
        entries += static_cast<long>(fast.entries);
        if (slow.draws != fast.draws || slow.vertices.size() != fast.vertices.size() ||
            (!slow.vertices.empty() && std::memcmp(slow.vertices.data(), fast.vertices.data(), slow.vertices.size() * 4) != 0)) {
            if (++wrong <= 5) std::printf("stream %d differs\n", n);
        }
    }
    std::printf("seed %u: %d streams, %ld draws, %ld vertices: %d streams wrong (%ld deferred entries)\n", seed, streams, draws,
                vertices, wrong, entries);
    return wrong != 0 || vertices == 0 ? 1 : 0;
}

int Speed() {
    // 300 groups of 57 strips of 8, position + normal + texture coordinates by 16-bit indices
    List list;
    list.CP(0x50, 3u << 9 | 3u << 11), list.CP(0x60, 3);
    list.CP(0x70, 1u | 3u << 1 | 8u << 4 | 1u << 10 | 1u << 21 | 3u << 22 | 10u << 25), list.CP(0x80, 0), list.CP(0x90, 0);
    for (int g = 0; g < 300; ++g) {
        for (std::uint32_t i : {0u, 1u, 4u}) {
            list.CP(0xA0 + i, kBase + static_cast<std::uint32_t>(Pick(1 << 20))), list.CP(0xB0 + i, i == 0 ? 6 : i == 1 ? 3 : 4);
        }
        for (int s = 0; s < 57; ++s) {
            list.U8(0x98), list.U16(8);
            for (int v = 0; v < 8 * 3; ++v) list.U16(Pick(2000));
        }
    }
    State state;
    std::vector<DeferredDraw> deferred;
    std::vector<ConversionPlan> plans;
    std::vector<std::uint8_t> arena;
    std::vector<float> none, out(8 * 57 * kVertexFloats);
    std::uint32_t epoch = 0, count = 0;
    double parse = 0, fill = 0;
    CommandProcessor processor(state, Memory, [&](const Draw& d) {
        dol::gx_native::defer_draw(d, count, deferred, plans, arena, epoch);
        count += d.count;
        if (count == 8 * 57) {
            const auto start = std::chrono::steady_clock::now();
            dol::gx_native::fill_vertices(out.data(), none, count, deferred, plans, arena);
            fill += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
            deferred.clear(), plans.clear(), arena.clear();
            epoch = count = 0;
        }
    });
    processor.SetFusedConversion(true);
    constexpr int kFrames = 200;
    const auto start = std::chrono::steady_clock::now();
    for (int f = 0; f < kFrames; ++f) processor.Run(list.bytes.data(), list.bytes.size());
    parse = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() - fill;
    const double strips = kFrames * 300.0 * 57.0;
    std::printf("per strip of 8: read %.0f ns, converted %.0f ns\n", parse / strips, fill / strips);
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    gRandom.seed(7);
    gMemory.resize(kSize);
    for (std::size_t i = 0; i + 4 <= gMemory.size(); i += 4) {
        const std::uint32_t v = gRandom();
        std::memcpy(&gMemory[i], &v, 4);
    }
    if (argc > 1 && std::string(argv[1]) == "--speed") {
        return Speed();
    }
    return CompareStreams(argc > 1 ? std::atoi(argv[1]) : 1500, argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 1);
}
