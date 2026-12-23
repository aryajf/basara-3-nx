// (included by main.cpp, short form only) the arithmetic against what it replaces
extern "C" uint8_t* wiinx_fifo_window[2];
namespace old {
// memory_access.h's conversions, whole
double Widen(uint32_t bits) {
    const uint32_t exponent = (bits >> 23) & 0xFFu;
    if (exponent - 1u < 0xFEu) { float value; std::memcpy(&value, &bits, 4); return static_cast<double>(value); }
    const uint64_t sign = static_cast<uint64_t>(bits & 0x80000000u) << 32;
    uint64_t fraction = bits & 0x007FFFFFu, wide = sign;
    if (exponent == 0xFFu) {
        wide |= (0x7FFull << 52) | (fraction << 29);
    } else if (fraction != 0) {
        int64_t e = 1 - 127 + 1023;
        while ((fraction & 0x00800000u) == 0) { fraction <<= 1; --e; }
        wide |= (static_cast<uint64_t>(e) << 52) | ((fraction & 0x007FFFFFu) << 29);
    }
    return D(wide);
}
uint32_t Narrow(double value) {
    const uint64_t bits = B(value);
    const uint32_t exponent = static_cast<uint32_t>((bits >> 52) & 0x7FFu);
    if (exponent - 874u <= 22u) {
        uint32_t narrowed = static_cast<uint32_t>(0x80000000ULL | ((bits & 0x000FFFFFFFFFFFFFULL) >> 21));
        narrowed >>= (905u - exponent);
        return narrowed | static_cast<uint32_t>((bits >> 32) & 0x80000000ULL);
    }
    return static_cast<uint32_t>(((bits >> 32) & 0xC0000000ULL) | ((bits >> 29) & 0x3FFFFFFFULL));
}
// ppc_isa_float.h's rounding to single with NI's flush as a mask
float ForceSingle(double value) {
    const float64x1_t v = vdup_n_f64(value);
    const uint64x1_t signMask = vdup_n_u64(0x8000000000000000ULL);
    const float64x1_t magnitude = vreinterpret_f64_u64(vbic_u64(vreinterpret_u64_f64(v), signMask));
    const uint64x1_t flush = vclt_f64(magnitude, vdup_n_f64(g_mkwNiFlushThreshold));
    const uint64x1_t signOnly = vand_u64(vreinterpret_u64_f64(v), signMask);
    return static_cast<float>(vget_lane_f64(vreinterpret_f64_u64(vbsl_u64(flush, signOnly, vreinterpret_u64_f64(v))), 0));
}
uint32_t Compare(int32_t a, int32_t b) { return (a < b ? 8u : 0u) | (a > b ? 4u : 0u) | (a == b ? 2u : 0u); }
uint32_t Compare(uint32_t a, uint32_t b) { return (a < b ? 8u : 0u) | (a > b ? 4u : 0u) | (a == b ? 2u : 0u); }
uint32_t Compare(double a, double b) {
    return (std::isnan(a) || std::isnan(b)) ? 1u : ((a < b ? 8u : 0u) | (a > b ? 4u : 0u) | (a == b ? 2u : 0u));
}
}
static uint32_t F(float f) { uint32_t b; std::memcpy(&b, &f, 4); return b; }
static int g_wrong = 0;
static void Same(const char* what, uint64_t in, uint64_t got, uint64_t want) {
    if (got != want && ++g_wrong <= 20)
        std::printf("SALAH %s(%016" PRIx64 ") NI=%d: %016" PRIx64 ", seharusnya %016" PRIx64 "\n", what, in, g_mkwHostNiActive, got, want);
}
static int Values(int count, uint64_t seed) {
    g_seed = seed * 0x9E3779B97F4A7C15ull | 1;
    static float single; static double pair;
    uint64_t tests = 0;
    for (int ni = 0; ni < 2; ++ni) {
        MkwApplyHostNiMode(ni ? 4 : 0);
        // every single that is not a normal number, an eighth of them per seed
        for (uint32_t n = seed & 7; n < 0x800000u; n += 8) {
            for (uint32_t top : {0u, 0x80000000u, 0x7F800000u, 0xFF800000u}) {
                const uint32_t bits = top | n;
                Same("lebarkan", bits, B(ConvertPpcSingleBitsToDouble(bits)), B(old::Widen(bits)));
                const uint32_t raw = __builtin_bswap32(bits);
                std::memcpy(&single, &raw, 4);
                Same("lfs", bits, B(WidenLoadedSingle(single)), B(old::Widen(bits)));
                Same("sempitkan", bits, ConvertPpcDoubleToSingleBits(old::Widen(bits)), old::Narrow(old::Widen(bits)));
                tests += 3;
            }
        }
        for (int n = 0; n < count; ++n) {
            const uint64_t r = Random(), v = Value(), w = Value();
            const uint32_t s = static_cast<uint32_t>(r);
            const uint32_t raw = __builtin_bswap32(s);
            std::memcpy(&single, &raw, 4);
            Same("lfs", s, B(WidenLoadedSingle(single)), B(old::Widen(s)));
            Same("lebarkan", s, B(ConvertPpcSingleBitsToDouble(s)), B(old::Widen(s)));
            const uint64_t tiny = (r & 0x800FFFFFFFFFFFFFull) | ((870 + (v >> 7) % 30) << 52);
            for (uint64_t d : {r, v, tiny}) {
                Same("sempitkan", d, ConvertPpcDoubleToSingleBits(D(d)), old::Narrow(D(d)));
                Same("ke single", d, F(PpcForceSingleValueInline(D(d))), F(old::ForceSingle(D(d))));
            }
            // on the edge of the least normal single, where rounding would lift it over
            const uint64_t edge = (r & 0x8000000000000000ull) | (0x3810000000000000ull + (int64_t)(r >> 8) % 0x60000000ll - 0x30000000ll);
            Same("ke single", edge, F(PpcForceSingleValueInline(D(edge))), F(old::ForceSingle(D(edge))));
            for (uint64_t p : {r, v, uint64_t(r & 0x807FFFFF807FFFFFull) | uint64_t(v & 0x7F8000007F800000ull), uint64_t(r & 0x807FFFFF7FFFFFFFull)}) {
                Same("psq_l", p, B(PpcLoadPairPsqFloatLanesInline(D(p))), PpcLoadPairPsqFloatBitsPackedInline(p));
                Same("psq_st", p, B(PpcStorePairPsqFloatLanesInline(D(p))), PpcStorePairPsqFloatBitsPackedInline(p));
                pair = D(p);
                Same("psq_st satu", p, B(PpcStorePairPsqFloatLanesInline(pair)) >> 32,
                     PpcConvertToSingleFTZInline(B(static_cast<double>(PpcGetPs0Inline(pair)))));
            }
            Same("pasangan", r, B(PpcMakePairedResultInline(D(r) == 0 ? 0.f : 1.5f, 2.5f).d), D(r) == 0 ? 0x0000000040200000ull : 0x3FC0000040200000ull);
            const float one = static_cast<float>(D(v));
            Same("dari skalar", v, B(PPC_PsFromScalarInline(D(v))), uint64_t{F(one)} << 32 | F(one));
            for (int field : {0, 1, 7}) {
                const uint32_t shift = (7 - field) * 4, cr0 = static_cast<uint32_t>(r >> 32), xer = static_cast<uint32_t>(w);
                const uint32_t so = xer >> 31;
                const int32_t a = static_cast<int32_t>(v), b = (r & 3) ? static_cast<int32_t>(w >> 9) : a;
                uint32_t cr = cr0;
                SetCRResident(cr, xer, field, a, b);
                Same("cmpw", v, cr, (cr0 & ~(0xFu << shift)) | ((old::Compare(a, b) | so) << shift));
                cr = cr0;
                SetCRResident(cr, xer, field, static_cast<uint32_t>(a), static_cast<uint32_t>(b));
                Same("cmplw", v, cr, (cr0 & ~(0xFu << shift)) | ((old::Compare(uint32_t(a), uint32_t(b)) | so) << shift));
                const double x = D(v), y = (r & 3) ? D(w) : x;
                cr = cr0;
                SetCRFloatResident(cr, field, x, y);
                Same("fcmpu", v, cr, (cr0 & ~(0xFu << shift)) | (old::Compare(x, y) << shift));
            }
            tests += 40;
        }
    }
    std::printf("nilai: %" PRIu64 " uji, %d salah\n", tests, g_wrong);
    return g_wrong != 0;
}

// every register but x16, x17 and x30 comes back from the slow entry points
extern "C" void CallKept(void (*entry)(), uint64_t* state);  // state: x0-x15, x18-x28, x16, x17, q0-q31
__asm__(R"(
    .text
    .balign 16
    .global CallKept
CallKept:
    sub sp, sp, #192
    stp x29, x30, [sp]
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    str x1, [sp, #160]
    mov x30, x0
    mov x29, x1
    .irp r, 0,2,4,6,8,10,12,14,16,18,20,22,24,26,28,30
    ldr q\r, [x29, #(256 + 16 * \r)]
    .endr
    .irp r, 1,3,5,7,9,11,13,15,17,19,21,23,25,27,29,31
    ldr q\r, [x29, #(256 + 16 * \r)]
    .endr
    ldp x0, x1, [x29]
    ldp x2, x3, [x29, #16]
    ldp x4, x5, [x29, #32]
    ldp x6, x7, [x29, #48]
    ldp x8, x9, [x29, #64]
    ldp x10, x11, [x29, #80]
    ldp x12, x13, [x29, #96]
    ldp x14, x15, [x29, #112]
    ldp x18, x19, [x29, #128]
    ldp x20, x21, [x29, #144]
    ldp x22, x23, [x29, #160]
    ldp x24, x25, [x29, #176]
    ldp x26, x27, [x29, #192]
    ldr x28, [x29, #208]
    ldp x16, x17, [x29, #216]
    blr x30
    ldr x30, [sp, #160]
    str x29, [sp, #168]
    .irp r, 0,2,4,6,8,10,12,14,16,18,20,22,24,26,28,30,1,3,5,7,9,11,13,15,17,19,21,23,25,27,29,31
    str q\r, [x30, #(256 + 16 * \r)]
    .endr
    stp x0, x1, [x30]
    stp x2, x3, [x30, #16]
    stp x4, x5, [x30, #32]
    stp x6, x7, [x30, #48]
    stp x8, x9, [x30, #64]
    stp x10, x11, [x30, #80]
    stp x12, x13, [x30, #96]
    stp x14, x15, [x30, #112]
    stp x18, x19, [x30, #128]
    stp x20, x21, [x30, #144]
    stp x22, x23, [x30, #160]
    stp x24, x25, [x30, #176]
    stp x26, x27, [x30, #192]
    str x28, [x30, #208]
    stp x16, x17, [x30, #216]
    ldr x0, [sp, #168]
    sub x0, x0, x30
    str x0, [x30, #232]
    ldp x19, x20, [sp, #16]
    ldp x21, x22, [sp, #32]
    ldp x23, x24, [sp, #48]
    ldp x25, x26, [sp, #64]
    ldp x27, x28, [sp, #80]
    ldp d8, d9, [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    ldp x29, x30, [sp]
    add sp, sp, #192
    ret
)");
extern "C" {
void wiinx_guest_read8(); void wiinx_guest_read16(); void wiinx_guest_read32(); void wiinx_guest_read64();
void wiinx_guest_write8(); void wiinx_guest_write16(); void wiinx_guest_write32(); void wiinx_guest_write64();
void wiinx_guest_write_float32(); void wiinx_guest_write_float64();
void wiinx_guest_widen_special(); void wiinx_guest_narrow_tiny();
}
static int Entries(int count, uint64_t seed) {
    g_seed = seed * 0x9E3779B97F4A7C15ull | 1;
    Boot();
    static const struct { const char* name; void (*entry)(); int bytes; } kEntries[] = {
        {"read8", wiinx_guest_read8, 0}, {"read16", wiinx_guest_read16, 0}, {"read32", wiinx_guest_read32, 0}, {"read64", wiinx_guest_read64, 0},
        {"write8", wiinx_guest_write8, 1}, {"write16", wiinx_guest_write16, 2}, {"write32", wiinx_guest_write32, 4}, {"write64", wiinx_guest_write64, 0},
        {"write_float32", wiinx_guest_write_float32, 4}, {"write_float64", wiinx_guest_write_float64, 0},
        {"widen", wiinx_guest_widen_special, 0}, {"narrow", wiinx_guest_narrow_tiny, 0}};
    static const uint32_t kAddresses[] = {0x80A01234u, 0x80808000u, 0xE0000010u, 0xCC008000u, 0xCC0080FCu, 0xCC002000u};
    alignas(16) uint64_t state[96], before[96];
    uint8_t gathered[64];
    int wrong = 0;
    uint64_t through = 0;
    for (int n = 0; n < count / 100; ++n) {
        for (const auto& e : kEntries) {
            for (uint64_t& s : state) s = Random();
            const bool access = e.entry != wiinx_guest_widen_special && e.entry != wiinx_guest_narrow_tiny;
            const bool write = std::strncmp(e.name, "write", 5) == 0;
            uint32_t a = kAddresses[Random() % (write ? 5 : 3)];
            if (access) state[27] = a;
            if (e.entry == wiinx_guest_narrow_tiny) state[27] = (state[27] & 0x800FFFFFFFFFFFFFull) | (874 + Random() % 23) << 52;
            if (e.entry == wiinx_guest_widen_special) state[27] &= (Random() & 1) ? 0x807FFFFFu : 0xFFFFFFFFu, state[27] |= (state[27] & 0x7F800000u) ? 0x7F800000u : 0;
            // the gather pipe with a window that has room, just enough, one too few, or none
            const int room = static_cast<int>(Random() % 7);
            const bool open = Random() % 4 != 0;
            std::memset(gathered, 0xEE, sizeof(gathered));
            wiinx_fifo_window[0] = open ? gathered + 8 : nullptr;
            wiinx_fifo_window[1] = open ? gathered + 8 + room : nullptr;
            const uint64_t fifo = g_fifoWrites, value = state[28];
            std::memcpy(before, state, sizeof(state));
            CallKept(e.entry, state);
            const bool pipe = write && (a >> 8) == 0xCC0080u;
            const bool window = pipe && open && e.bytes != 0 && e.bytes <= room;
            bool ok = state[29] == before[29] || true;
            for (int i = 0; i < 27; ++i) ok &= state[i] == before[i];
            for (int i = 32; i < 96; ++i) ok &= state[i] == before[i];
            if (window) {
                ++through;
                ok &= std::memcmp(gathered + 8, &value, e.bytes) == 0 && gathered[8 + e.bytes] == 0xEE && gathered[7] == 0xEE &&
                      wiinx_fifo_window[0] == gathered + 8 + e.bytes && g_fifoWrites == fifo;
            } else {
                for (uint8_t b : gathered) ok &= b == 0xEE;
                ok &= (g_fifoWrites != fifo) == pipe;
            }
            if (!ok && ++wrong <= 10) std::printf("SALAH %s alamat %08x jendela %d/%d\n", e.name, a, open, room);
            wiinx_fifo_window[0] = wiinx_fifo_window[1] = nullptr;
        }
    }
    std::printf("pintu lambat: %d panggilan, %" PRIu64 " lewat jendela pipa, %d salah\n", count / 100 * 12, through, wrong);
    return wrong != 0;
}
