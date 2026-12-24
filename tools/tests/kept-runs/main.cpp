// Runs kept between frames (libdol-nx patch 0013, gx_kept.hpp) against reading
// every list again: random display lists and arrays in memory, drawn frame after
// frame, some of it written over between frames or within one. Same triangles
// and lines, same vertices, in the same order, bit for bit.
//
//   kept-runs [scenes] [seed]
//   kept-runs --speed            a battle frame's shape: read, kept, looked at
#define XXH_INLINE_ALL
#include "gx_kept.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

using namespace wiinx::gx;
using dol::gx_native::DeferredDraw;
using dol::gx_native::KeptRuns;

namespace {
std::mt19937 gRandom;
int Pick(int n) { return static_cast<int>(gRandom() % static_cast<unsigned>(n)); }
bool Chance(int percent) { return Pick(100) < percent; }

constexpr std::uint32_t kBase = 0x10000000, kSize = 24 << 20;
std::uint8_t* gMemory;
const std::uint8_t* Memory(std::uint32_t address, std::uint32_t size) {
    if (address < kBase || address - kBase > kSize || size > kSize - (address - kBase)) {
        return nullptr;
    }
    return gMemory + (address - kBase);
}

struct List {
    std::vector<std::uint8_t> bytes;
    void U8(std::uint32_t v) { bytes.push_back(static_cast<std::uint8_t>(v)); }
    void U16(std::uint32_t v) { U8(v >> 8), U8(v); }
    void U32(std::uint32_t v) { U16(v >> 16), U16(v); }
    void CP(std::uint32_t reg, std::uint32_t value) { U8(0x08), U8(reg), U32(value); }
    void Call(std::uint32_t address, std::uint32_t size) { U8(0x40), U32(address), U32(size); }
};

// The renderer's batching, kept runs and all (gx_native_switch.cpp), with what
// each batch draws written out vertex by vertex.
struct Reader {
    struct Part {
        const std::uint8_t* vertices = nullptr;  // (null: the batch's own)
        const std::uint8_t* indices = nullptr;
        std::uint32_t first = 0, count = 0;
    };
    State state;
    CommandProcessor processor{state, Memory, [this](const Draw& d) { Take(d); }};
    std::vector<float> converted;
    std::vector<DeferredDraw> deferred;
    std::vector<ConversionPlan> plans;
    std::vector<std::uint8_t> arena;
    std::vector<std::uint32_t> indices;
    std::vector<Part> parts;
    std::uint32_t epoch = 0, count = 0, segmented = 0;
    std::uint8_t primitive = 0;
    std::vector<std::uint8_t> room;
    KeptRuns kept;
    std::uint32_t invalidations = 0;
    // what was drawn: the kind of each batch, and its vertices as drawn
    std::vector<std::uint32_t> kinds;
    std::vector<float> drawn;

    explicit Reader(bool keep) {
        processor.SetFusedConversion(true);
        processor.SetBeforeChange([this] { Send(); });
        if (keep) {
            room.resize(16 << 20);
            kept.SetMemory(room.data(), static_cast<std::uint32_t>(room.size()));
            processor.SetRunHook([this](const DrawRun& run) { return TakeRun(run); });
        }
    }
    static std::uint8_t ListOf(std::uint8_t p) { return p < 0xA8 ? 0x90 : p < 0xB8 ? 0xA8 : 0xB8; }
    void Close() {
        if (indices.size() != segmented) {
            parts.push_back({nullptr, nullptr, segmented, static_cast<std::uint32_t>(indices.size()) - segmented});
            segmented = static_cast<std::uint32_t>(indices.size());
        }
    }
    std::size_t TakeRun(const DrawRun& run) {
        if (processor.VertexInvalidations() != invalidations) {
            invalidations = processor.VertexInvalidations();
            kept.recheck();
        }
        const KeptRuns::Mesh* m = kept.find(run);
        if (!m) {
            return 0;
        }
        if ((count != 0 || !parts.empty()) && primitive != 0x90) {
            Send();
        }
        primitive = 0x90;
        Close();
        parts.push_back({room.data() + m->vertexOffset, room.data() + m->indexOffset, 0, m->indices});
        return m->bytes;
    }
    void Take(const Draw& d) {
        const std::uint8_t p = ListOf(d.primitive);
        if ((count != 0 || !parts.empty()) && primitive != p) {
            Send();
        }
        primitive = p;
        converted.resize((count + d.count) * kVertexFloats);
        if (d.fused) {
            dol::gx_native::defer_draw(d, count, deferred, plans, arena, epoch);
        } else if (ConvertVertices(*d.plan, d.records, d.bytes, d.count, converted.data() + count * kVertexFloats) != d.count) {
            std::printf("a draw not converted\n");
            std::exit(1);
        }
        dol::gx_native::append_indices(indices, d.primitive, count, d.count);
        count += d.count;
    }
    void Send() {
        if (count == 0 && parts.empty()) {
            return;
        }
        Close();
        std::vector<float> own(static_cast<std::size_t>(count) * kVertexFloats);
        dol::gx_native::fill_vertices(own.data(), converted, count, deferred, plans, arena);
        for (const Part& part : parts) {
            kinds.push_back(primitive), kinds.push_back(part.count);
            for (std::uint32_t i = 0; i < part.count; ++i) {
                std::uint32_t index = part.vertices ? 0 : indices[part.first + i];
                if (part.vertices) {
                    std::memcpy(&index, part.indices + i * 4, 4);
                }
                const auto* from = reinterpret_cast<const std::uint8_t*>(part.vertices ? nullptr : own.data());
                from = (part.vertices ? part.vertices : from) + static_cast<std::size_t>(index) * kVertexFloats * 4;
                const std::size_t at = drawn.size();
                drawn.resize(at + kVertexFloats);
                std::memcpy(drawn.data() + at, from, kVertexFloats * 4);
            }
        }
        deferred.clear(), plans.clear(), arena.clear(), indices.clear(), parts.clear();
        epoch = count = segmented = 0;
    }
    void Frame(const std::vector<std::uint8_t>& fifo) {
        kinds.clear(), drawn.clear();
        processor.Run(fifo.data(), fifo.size());
        Send();
        kept.frame();
    }
};

std::uint32_t At(int bytes) { return static_cast<std::uint32_t>(Pick(bytes)); }

// a scene: a few models (a list of strips each, some with state between them),
// their arrays, and the frames that draw them
int Scenes(int scenes, unsigned seed) {
    gRandom.seed(seed);
    int wrong = 0;
    long vertices = 0;
    KeptRuns::Stats all;
    for (int scene = 0; scene < scenes; ++scene) {
        struct Model {
            std::uint32_t lo, hi, a[8], b, base[6], stride[6], at, size;
        };
        std::vector<Model> models;
        std::uint32_t place = 8 << 20;  // lists after 8 MB, arrays before (and some over the lists)
        for (int m = 3 + Pick(6); m > 0; --m) {
            Model model{};
            model.lo = (Chance(50) ? 1u : 0u) | static_cast<std::uint32_t>(Chance(90) ? 2 + Pick(2) : 1) << 9 |
                       static_cast<std::uint32_t>(Pick(4)) << 11 | static_cast<std::uint32_t>(Pick(4)) << 13;
            model.hi = static_cast<std::uint32_t>(Pick(4)) | static_cast<std::uint32_t>(Pick(4)) << 2;
            for (auto& a : model.a) {
                a = static_cast<std::uint32_t>(Pick(2)) | static_cast<std::uint32_t>(Pick(5)) << 1 |
                    static_cast<std::uint32_t>(Pick(16)) << 4 | static_cast<std::uint32_t>(Pick(2)) << 9 |
                    static_cast<std::uint32_t>(Pick(5)) << 10 | static_cast<std::uint32_t>(Pick(6)) << 14 |
                    static_cast<std::uint32_t>(Pick(2)) << 21 | static_cast<std::uint32_t>(Pick(5)) << 22 |
                    static_cast<std::uint32_t>(Pick(16)) << 25;
            }
            model.b = static_cast<std::uint32_t>(Pick(2)) | static_cast<std::uint32_t>(Pick(5)) << 1 | static_cast<std::uint32_t>(Pick(16)) << 4;
            const std::uint32_t near = At(6 << 20);
            for (int i = 0; i < 6; ++i) {
                model.base[i] = Chance(3) ? kSize - At(4000) : Chance(50) ? near + 12u * i : near + At(1 << 18);
                model.stride[i] = Chance(85) ? 4 + Pick(32) : Pick(256);
            }
            const auto record = [&](int t) {
                const std::uint32_t a = model.a[t], b = model.b;
                std::size_t bytes = model.lo & 1;
                const auto add = [&](std::uint8_t attr, std::uint32_t count, std::uint32_t type, std::uint32_t how) {
                    const AttrFormat f{static_cast<std::uint8_t>(count), static_cast<std::uint8_t>(type), 0};
                    bytes += how == 0 ? 0 : how == 1 ? PackedAttrSize(attr, f) : how == 2 ? 1 : 2;
                };
                add(VaPos, a & 1, a >> 1 & 7, model.lo >> 9 & 3), add(VaNrm, a >> 9 & 1, a >> 10 & 7, model.lo >> 11 & 3);
                add(VaClr0, a >> 13 & 1, a >> 14 & 7, model.lo >> 13 & 3), add(VaTex0, a >> 21 & 1, a >> 22 & 7, model.hi & 3);
                add(VaTex0 + 1, b & 1, b >> 1 & 7, model.hi >> 2 & 3);
                return bytes;
            };
            List list;
            int t = Pick(8);
            const std::uint32_t reach = Chance(80) ? 300 : 65536;
            for (int s = 5 + Pick(60); s > 0; --s) {
                if (Chance(3)) t = Pick(8);
                if (Chance(3)) list.U8(0);
                if (Chance(2)) list.U8(0x48);
                if (Chance(4)) list.U8(0x10), list.U32(0x1018), list.U32(Pick(100));  // (an XF load: another batch)
                static const std::uint8_t kinds[] = {0x98, 0x98, 0x98, 0x98, 0x98, 0x90, 0x80, 0xA0, 0xA8, 0xB8};
                const int count = Chance(3) ? 0 : 3 + Pick(12);
                list.U8(kinds[Chance(90) ? Pick(8) : Pick(10)] | t), list.U16(count);
                const std::size_t bytes = record(t);
                const bool wide = (model.lo >> 9 & 3) == 3;
                for (int v = 0; v < count; ++v) {
                    // (indices within reach, as a model's are: two-byte ones from a small number)
                    for (std::size_t i = 0; i < bytes; ++i) {
                        list.U8(wide && reach == 300 && (i + (model.lo & 1)) % 2 == 0 ? Pick(2) : Pick(256));
                    }
                }
            }
            if (Chance(30)) while (list.bytes.size() % 32) list.U8(0);
            model.at = place, model.size = static_cast<std::uint32_t>(list.bytes.size());
            std::memcpy(gMemory + place, list.bytes.data(), list.bytes.size());
            place += model.size + (Chance(50) ? 0 : At(3000));
            models.push_back(model);
        }
        Reader slow(false), fast(true);
        for (int frame = 0; frame < 40; ++frame) {
            List fifo;
            const auto draw = [&](const Model& m) {
                fifo.CP(0x50, m.lo), fifo.CP(0x60, m.hi);
                for (std::uint32_t t = 0; t < 8; ++t) fifo.CP(0x70 + t, m.a[t]), fifo.CP(0x80 + t, m.b), fifo.CP(0x90 + t, 0);
                for (std::uint32_t i = 0; i < 6; ++i) fifo.CP(0xA0 + i, kBase + m.base[i]), fifo.CP(0xB0 + i, m.stride[i]);
                fifo.Call(kBase + m.at, m.size);
            };
            for (const Model& m : models) {
                if (Chance(85)) draw(m);
                if (Chance(20)) draw(m);
            }
            // memory written between frames: an array's part, a list's index, a whole new list's bytes
            if (Chance(25)) {
                const Model& m = models[Pick(static_cast<int>(models.size()))];
                const std::uint32_t at = m.base[Pick(6)] + At(4000);
                for (std::uint32_t i = 0; i < 40 && at + i < (8 << 20); ++i) gMemory[at + i] = static_cast<std::uint8_t>(gRandom());
            }
            slow.Frame(fifo.bytes), fast.Frame(fifo.bytes);
            // (parts are cut differently: the vertices, in order, are what counts)
            const auto shape = [](const Reader& r) {
                std::vector<std::uint32_t> out;
                for (std::size_t i = 0; i < r.kinds.size(); i += 2) {
                    if (!out.empty() && out[out.size() - 2] == r.kinds[i]) out.back() += r.kinds[i + 1];
                    else out.push_back(r.kinds[i]), out.push_back(r.kinds[i + 1]);
                }
                return out;
            };
            vertices += static_cast<long>(slow.drawn.size() / kVertexFloats);
            if (shape(slow) != shape(fast) || slow.drawn.size() != fast.drawn.size() ||
                (!slow.drawn.empty() && std::memcmp(slow.drawn.data(), fast.drawn.data(), slow.drawn.size() * 4) != 0)) {
                if (++wrong <= 5) std::printf("scene %d frame %d differs\n", scene, frame);
                break;
            }
        }
        const KeptRuns::Stats s = fast.kept.take_stats();
        all.hits += s.hits, all.misses += s.misses, all.built += s.built, all.changed += s.changed, all.refused += s.refused;
    }
    std::printf("seed %u: %d scenes, %ld vertices: %d wrong (runs: %u kept, %u read, %u made, %u changed, %u without room)\n", seed,
                scenes, vertices, wrong, all.hits, all.misses, all.built, all.changed, all.refused);
    return wrong != 0 || all.hits == 0 || all.changed == 0 ? 1 : 0;
}

double Ns(std::chrono::steady_clock::time_point since) {
    return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - since).count();
}

int Speed() {
    // 430 runs of 62 strips of 4-5: 20 models' lists, position + normal + texture coordinates by 16-bit indices
    List fifo;
    fifo.CP(0x50, 1u | 3u << 9 | 3u << 11), fifo.CP(0x60, 3);
    fifo.CP(0x70, 1u | 3u << 1 | 8u << 4 | 1u << 10 | 1u << 21 | 3u << 22 | 10u << 25), fifo.CP(0x80, 0), fifo.CP(0x90, 0);
    std::uint32_t place = 8 << 20;
    for (int g = 0; g < 430; ++g) {
        const std::uint32_t model = static_cast<std::uint32_t>(g % 60);
        for (std::uint32_t i : {0u, 1u, 4u}) {
            fifo.CP(0xA0 + i, kBase + model * 40000 + i * 8000), fifo.CP(0xB0 + i, i == 0 ? 6 : i == 1 ? 3 : 4);
        }
        static std::uint32_t at[60], size[60];
        if (g < 60) {
            List list;
            for (int s = 0; s < 62; ++s) {
                const int n = 4 + (s & 1), first = Pick(700);
                list.U8(0x98), list.U16(n);
                for (int v = 0; v < n; ++v) list.U8(3 * Pick(10)), list.U16(first + v), list.U16(first + v), list.U16(first + v);
            }
            at[g] = place, size[g] = static_cast<std::uint32_t>(list.bytes.size());
            std::memcpy(gMemory + place, list.bytes.data(), list.bytes.size());
            place += size[g];
        }
        fifo.Call(kBase + at[model], size[model]);
    }
    for (const bool keep : {false, true}) {
        State state;
        std::vector<DeferredDraw> deferred;
        std::vector<ConversionPlan> plans;
        std::vector<std::uint8_t> arena, room(32 << 20);
        std::vector<float> none, out(1024 * kVertexFloats);
        std::uint32_t epoch = 0, count = 0;
        double fill = 0;
        KeptRuns kept;
        kept.SetMemory(room.data(), static_cast<std::uint32_t>(room.size()));
        CommandProcessor processor(state, Memory, [&](const Draw& d) {
            dol::gx_native::defer_draw(d, count, deferred, plans, arena, epoch);
            count += d.count;
            if (count >= 270) {
                const auto start = std::chrono::steady_clock::now();
                dol::gx_native::fill_vertices(out.data(), none, count, deferred, plans, arena);
                fill += Ns(start);
                deferred.clear(), plans.clear(), arena.clear();
                epoch = count = 0;
            }
        });
        processor.SetFusedConversion(true);
        if (keep) {
            processor.SetRunHook([&](const DrawRun& run) -> std::size_t {
                const KeptRuns::Mesh* m = kept.find(run);
                return m ? m->bytes : 0;
            });
        }
        double first = 0;
        for (int f = 0; f < 10; ++f) {
            const auto start = std::chrono::steady_clock::now();
            processor.Run(fifo.bytes.data(), fifo.bytes.size());
            first = std::max(first, Ns(start));
            kept.frame();
        }
        fill = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int f = 0; f < 200; ++f) processor.Run(fifo.bytes.data(), fifo.bytes.size()), kept.frame();
        const double whole = Ns(start);
        std::printf("%s: a frame's reading %.2f ms, converting %.2f ms (the slowest of the first ten %.2f ms in all), %u KB kept\n",
                    keep ? "kept" : "read", (whole - fill) / 200e6, fill / 200e6, first / 1e6, kept.used() / 1024);
    }
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    gRandom.seed(7);
    gMemory = static_cast<std::uint8_t*>(std::aligned_alloc(4096, kSize));
    for (std::size_t i = 0; i + 4 <= kSize; i += 4) {
        const std::uint32_t v = gRandom();
        std::memcpy(gMemory + i, &v, 4);
    }
    if (argc > 1 && std::string(argv[1]) == "--speed") {
        return Speed();
    }
    return Scenes(argc > 1 ? std::atoi(argv[1]) : 150, argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 1);
}
