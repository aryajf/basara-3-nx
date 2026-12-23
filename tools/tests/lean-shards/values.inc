// (included by main.cpp) the fused singles of lean/guest_lean.h against the
// toolkit's, on singles of every kind.
#define OP __attribute__((noinline))
OP double Old0(double a, double c, double b) { return PPC_Fmadds(a, c, b); }
OP double Old1(double a, double c, double b) { return PPC_Fmsubs(a, c, b); }
OP double Old2(double a, double c, double b) { return PPC_Fnmadds(a, c, b); }
OP double Old3(double a, double c, double b) { return PPC_Fnmsubs(a, c, b); }
OP double New0(double a, double c, double b) { return Lean::Fmadds(a, c, b); }
OP double New1(double a, double c, double b) { return Lean::Fmsubs(a, c, b); }
OP double New2(double a, double c, double b) { return Lean::Fnmadds(a, c, b); }
OP double New3(double a, double c, double b) { return Lean::Fnmsubs(a, c, b); }

static float Any(bool denormals) {
    const uint64_t r = Random();
    float f;
    uint32_t bits = static_cast<uint32_t>(r >> 32);
    switch (r % 8) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return 1.0f;
    case 3: bits %= 7; break;
    case 4: break;
    default: return Single();
    }
    if (!denormals && (bits & 0x7F800000u) == 0) return 0.0f;
    std::memcpy(&f, &bits, 4);
    return f;
}
static int Values(int count) {
    using Fused = double (*)(double, double, double);
    static const Fused old_[] = {Old0, Old1, Old2, Old3}, new_[] = {New0, New1, New2, New3};
    int bad = 0;
    for (int ni = 0; ni < 2; ++ni) {
        g_seed = 0x9E3779B97F4A7C15ull;
        for (int i = 0; i < count; ++i) {
            const float a = Any(!ni), c = Any(!ni);
            const float b = Random() % 4 == 0 ? a * c : Any(!ni);
            const int k = Random() & 3;
            MkwApplyHostNiMode(ni ? 4 : 0);
            const double x = old_[k](a, c, b), y = new_[k](a, c, b);
            MkwApplyHostNiMode(0);
            if (x != x && y != y) continue;
            uint64_t p, q;
            std::memcpy(&p, &x, 8); std::memcpy(&q, &y, 8);
            if (p != q && bad++ < 8) std::printf("BEDA ni=%d op=%d %a %a %a: %a / %a\n", ni, k, a, c, b, x, y);
        }
    }
    std::printf("nilai: %d operasi gabungan, %d berbeda\n", count * 2, bad);
    return bad != 0;
}
