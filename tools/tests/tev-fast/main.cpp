// The TEV's fast shaders (libdol-nx patch 0010) against the ones they replace:
// random TEV set-ups drawn with both by Mesa's software GPU, every pixel its own
// random colours, texels and depth, and the pictures compared byte for byte.
//
//   tev-fast [set-ups] [seed]            compare
//   tev-fast --sizes <uam>               GPU code size of typical set-ups
#include "wiinx/format/gx/tev.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <regex>
#include <string>
#include <vector>

using namespace wiinx::gx;

namespace {
#define GL_FUNCTIONS(X) \
    X(PFNGLCREATESHADERPROC, CreateShader) X(PFNGLSHADERSOURCEPROC, ShaderSource) X(PFNGLCOMPILESHADERPROC, CompileShader) \
    X(PFNGLGETSHADERIVPROC, GetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) X(PFNGLDELETESHADERPROC, DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram) X(PFNGLATTACHSHADERPROC, AttachShader) X(PFNGLLINKPROGRAMPROC, LinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) X(PFNGLUSEPROGRAMPROC, UseProgram) \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram) X(PFNGLGENBUFFERSPROC, GenBuffers) X(PFNGLBINDBUFFERPROC, BindBuffer) \
    X(PFNGLBUFFERDATAPROC, BufferData) X(PFNGLBINDBUFFERBASEPROC, BindBufferBase) X(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays) \
    X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer) X(PFNGLGENTEXTURESPROC, GenTextures) X(PFNGLBINDTEXTUREPROC, BindTexture) \
    X(PFNGLTEXIMAGE2DPROC, TexImage2D) X(PFNGLTEXPARAMETERIPROC, TexParameteri) X(PFNGLACTIVETEXTUREPROC, ActiveTexture) \
    X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) X(PFNGLVIEWPORTPROC, Viewport) X(PFNGLCLEARCOLORPROC, ClearColor) \
    X(PFNGLCLEARPROC, Clear) X(PFNGLDRAWARRAYSPROC, DrawArrays) X(PFNGLREADPIXELSPROC, ReadPixels) X(PFNGLGETSTRINGPROC, GetString)
#define DECLARE(type, name) type name;
GL_FUNCTIONS(DECLARE)
#undef DECLARE

constexpr int kSide = 64, kTexture = 32;

// The old shader is off the hardware in a few places, which the fast one is not.
// Its constants are fractions (a half is 127.5 of 255; the hardware's is 128), it
// takes the vertex colours and texels unrounded (the TEV's inputs are 8 bits), and
// it compares 16 and 24 bit values before the noise of its divisions is rounded
// away, so equal ones can come out greater. Put right here, the two must agree.
std::string Exact(std::string glsl) {
    const auto replace = [&](const std::string& from, const std::string& to) {
        for (std::size_t at = 0; (at = glsl.find(from, at)) != std::string::npos; at += to.size()) {
            glsl.replace(at, from.size(), to);
        }
    };
    replace("round(dot(v.rg * 255.0, vec2(1.0, 256.0)))", "dot(round(v.rg * 255.0), vec2(1.0, 256.0))");
    replace("round(dot(v.rgb * 255.0, vec3(1.0, 256.0, 65536.0)))", "dot(round(v.rgb * 255.0), vec3(1.0, 256.0, 65536.0))");
    replace("vec3(0.5)", "vec3(128.0 / 255.0)");
    const char* const eighths[] = {"32.0", "64.0", "96.0", "128.0", "159.0", "191.0", "223.0"};
    for (int i = 1; i < 8; ++i) {
        replace("(" + std::to_string(i) + ".0 / 8.0)", "(" + std::string(eighths[i - 1]) + " / 255.0)");
    }
    replace("vColor0.", "ras0.");
    replace("vColor1.", "ras1.");
    glsl = std::regex_replace(glsl, std::regex("(vec4 sampled[0-9]+ = )(texture\\(.*\\));"), "$1round($2 * 255.0) / 255.0;");
    replace("void main() {\n", "void main() {\n    vec4 ras0 = round(vColor0 * 255.0) / 255.0, ras1 = round(vColor1 * 255.0) / 255.0;\n");
    return glsl;
}

bool OpenGl() {
    const auto getDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay display = getDisplay ? getDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API)) {
        return false;
    }
    const EGLint config[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
    EGLConfig chosen;
    EGLint count = 0;
    if (!eglChooseConfig(display, config, &chosen, 1, &count) || count == 0) {
        return false;
    }
    const EGLint version[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_NONE};
    EGLContext context = eglCreateContext(display, chosen, EGL_NO_CONTEXT, version);
    if (context == EGL_NO_CONTEXT || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) {
        return false;
    }
#define LOAD(type, name) name = reinterpret_cast<type>(eglGetProcAddress("gl" #name));
    GL_FUNCTIONS(LOAD)
#undef LOAD
    return CreateShader != nullptr;
}

GLuint Compile(GLenum stage, std::string source) {
    if (const auto at = source.find("#version 460"); at != std::string::npos) {
        source.replace(at, 12, "#version 450");
    }
    const GLuint shader = CreateShader(stage);
    const char* text = source.c_str();
    ShaderSource(shader, 1, &text, nullptr);
    CompileShader(shader);
    GLint ok = 0;
    GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        GetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::printf("does not compile:\n%s\n%s\n", log, source.c_str());
        std::exit(1);
    }
    return shader;
}

// one point a pixel, each with its own colours, coordinates and depth
std::string VertexGlsl(unsigned coords) {
    std::string s = "#version 450\nlayout (location = 0) in vec4 p;\nlayout (location = 1) in vec4 c0;\n"
                    "layout (location = 2) in vec4 c1;\nlayout (location = 0) out vec4 vColor0;\n"
                    "layout (location = 1) out vec4 vColor1;\n";
    for (unsigned i = 0; i < coords; ++i) {
        s += "layout (location = " + std::to_string(3 + i) + ") in vec3 t" + std::to_string(i) + ";\nlayout (location = " +
             std::to_string(2 + i) + ") out vec3 vTexCoord" + std::to_string(i) + ";\n";
    }
    s += "void main() {\n  gl_Position = p;\n  gl_PointSize = 1.0;\n  vColor0 = c0;\n  vColor1 = c1;\n";
    for (unsigned i = 0; i < coords; ++i) {
        s += "  vTexCoord" + std::to_string(i) + " = t" + std::to_string(i) + ";\n";
    }
    return s + "}\n";
}

std::mt19937 gRandom;
int Pick(int n) { return static_cast<int>(gRandom() % static_cast<unsigned>(n)); }
bool Chance(int percent) { return Pick(100) < percent; }
float Unit() { return static_cast<float>(gRandom() % 1000001) / 1000000.0f; }

TevCombiner RandomCombiner(bool alpha) {
    TevCombiner k{};
    const int args = alpha ? 8 : 16;
    k.a = static_cast<std::uint8_t>(Pick(args)), k.b = static_cast<std::uint8_t>(Pick(args));
    k.c = static_cast<std::uint8_t>(Pick(args)), k.d = static_cast<std::uint8_t>(Pick(args));
    const std::uint8_t zero = static_cast<std::uint8_t>(alpha ? 7 : 15);
    if (Chance(30)) k.a = zero;
    if (Chance(20)) k.b = zero;
    if (Chance(20)) k.c = zero;
    if (Chance(40)) k.d = zero;
    const int kind = Pick(10);
    k.op = kind < 6 ? TevOp::Add : kind < 8 ? TevOp::Sub : static_cast<TevOp>(8 + Pick(8));
    k.bias = static_cast<TevBias>(Chance(60) ? 0 : Pick(3));
    k.scale = static_cast<TevScale>(Chance(50) ? 0 : Pick(4));
    k.clamp = Chance(70);
    k.out = static_cast<TevReg>(Chance(60) ? 0 : Pick(4));
    return k;
}

std::uint8_t RandomKonst(bool alpha) {
    const int kind = Pick(3);
    return static_cast<std::uint8_t>(kind == 0 ? Pick(8) : kind == 1 && !alpha ? 0x0C + Pick(4) : 0x10 + Pick(16));
}

TevConfig RandomConfig() {
    TevConfig c;
    c.stageCount = static_cast<std::uint8_t>(1 + Pick(6));
    c.texCoordCount = static_cast<std::uint8_t>(Pick(5));
    for (TevSwap& s : c.swapTable) {
        if (Chance(40)) {
            s = {static_cast<SwapChannel>(Pick(4)), static_cast<SwapChannel>(Pick(4)), static_cast<SwapChannel>(Pick(4)),
                 static_cast<SwapChannel>(Pick(4))};
        }
    }
    for (int i = 0; i < c.stageCount; ++i) {
        TevStage& s = c.stages[i];
        s.color = RandomCombiner(false);
        s.alpha = RandomCombiner(true);
        s.kcolorSel = RandomKonst(false), s.kalphaSel = RandomKonst(true);
        if (Chance(70)) {
            s.texCoord = static_cast<std::uint8_t>(Pick(4)), s.texMap = static_cast<std::uint8_t>(Pick(4));
        }
        static constexpr TevChannel kChannels[] = {TevChannel::Color0, TevChannel::Color0, TevChannel::Color1, TevChannel::Zero,
                                                   TevChannel::Null};
        s.channel = kChannels[Pick(5)];
        s.rasSwap = static_cast<std::uint8_t>(Pick(4)), s.texSwap = static_cast<std::uint8_t>(Pick(4));
        if (Chance(10)) {
            s.ind = gRandom() & 0x1FFFFF & ~(3u << 7) & ~(1u << 19);
        }
    }
    if (Chance(20)) {
        c.indStageCount = static_cast<std::uint8_t>(1 + Pick(2));
        for (int i = 0; i < c.indStageCount; ++i) {
            c.indStages[i] = {static_cast<std::uint8_t>(Pick(4)), static_cast<std::uint8_t>(Pick(4)),
                              static_cast<std::uint8_t>(Pick(3)), static_cast<std::uint8_t>(Pick(3))};
        }
    }
    if (Chance(50)) {
        c.alphaComp0 = static_cast<Compare>(Pick(8)), c.alphaComp1 = static_cast<Compare>(Pick(8));
        c.alphaRef0 = static_cast<std::uint8_t>(Chance(20) ? (Chance(50) ? 0 : 255) : Pick(256));
        c.alphaRef1 = static_cast<std::uint8_t>(Chance(20) ? (Chance(50) ? 0 : 255) : Pick(256));
        c.alphaOp = static_cast<AlphaOp>(Pick(4));
    }
    if (Chance(30)) {
        static constexpr int kFogs[] = {2, 4, 5, 6, 7};
        c.fogType = static_cast<std::uint8_t>(kFogs[Pick(5)] | (Chance(50) ? 8 : 0));
    }
    c.dstAlpha = Chance(15);
    return c;
}

std::vector<std::uint8_t> RandomUniforms(bool wide) {
    std::vector<std::uint8_t> block(256);
    float f[40];
    std::int32_t m[6][4];
    for (int i = 0; i < 16; ++i) {
        // (registers of eleven bits. Whole multiples of 256 are left out: the
        // old shader's v * 255 can fall a hair under one, and its wrap then
        // gives 256 where the hardware has 0)
        int v = wide && Chance(40) ? Pick(2048) - 1024 : Pick(256);
        if (v != 0 && v % 256 == 0) {
            v += 1;
        }
        f[i] = static_cast<float>(v) / 255.0f;
        f[16 + i] = static_cast<float>(Pick(256)) / 255.0f;
    }
    for (int i = 32; i < 36; ++i) f[i] = static_cast<float>(Pick(256)) / 255.0f;
    f[36] = 0.05f + Unit(), f[37] = Unit() * 0.5f, f[38] = 1.5f * 8388608.0f, f[39] = static_cast<float>(Pick(3));
    for (auto& row : m) {
        for (int k = 0; k < 3; ++k) row[k] = Pick(2048) - 1024;
        row[3] = Pick(20) - 2;
    }
    std::memcpy(block.data(), f, sizeof(f));
    std::memcpy(block.data() + 160, m, sizeof(m));
    return block;
}

int CompareAll(int configs, unsigned seed) {
    if (!OpenGl()) {
        std::printf("no OpenGL here\n");
        return 2;
    }
    std::printf("%s, %d set-ups, seed %u\n", reinterpret_cast<const char*>(GetString(GL_RENDERER)), configs, seed);
    gRandom.seed(seed);
    GLuint target, frame, vao, vbo, ubo, textures[4];
    GenTextures(1, &target);
    BindTexture(GL_TEXTURE_2D, target);
    TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSide, kSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    GenFramebuffers(1, &frame);
    BindFramebuffer(GL_FRAMEBUFFER, frame);
    FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    Viewport(0, 0, kSide, kSide);
    GenVertexArrays(1, &vao);
    BindVertexArray(vao);
    GenBuffers(1, &vbo);
    GenBuffers(1, &ubo);
    GenTextures(4, textures);
    const int only = std::getenv("TEV_ONLY") ? std::atoi(std::getenv("TEV_ONLY")) : -1;
    int different = 0, drawn = 0, worst = 0, bad = 0;
    long pixels = 0, wrong = 0, kept = 0;
    for (int n = 0; n < configs; ++n) {
        const TevConfig config = RandomConfig();
        const std::string old = Exact(TevFragmentGlsl(config)), fast = TevFragmentGlsl(config, true);
        // the references are uniforms: set-ups with one key have one source
        TevConfig moved = config;
        moved.alphaRef0 = static_cast<std::uint8_t>(config.alphaRef0 ^ 0x5A);
        moved.alphaRef1 = static_cast<std::uint8_t>(config.alphaRef1 + 77);
        if (TevConfigKey(moved, true) == TevConfigKey(config, true) && TevFragmentGlsl(moved, true) != fast) {
            std::printf("set-up %d: one key, two fast sources\n", n);
            return 1;
        }
        if (old.empty() != fast.empty()) {
            std::printf("set-up %d: only one of the two was generated\n", n);
            ++different;
            continue;
        }
        if (old.empty()) {
            continue;
        }
        ++drawn;
        // 8-bit colours for half of the set-ups, in-between values (as
        // interpolation makes them) for the rest
        const bool whole = Chance(50);
        constexpr int kFloats = 4 + 4 + 4 + 12;
        std::vector<float> points(static_cast<size_t>(kSide) * kSide * kFloats);
        for (int i = 0; i < kSide * kSide; ++i) {
            float* v = &points[static_cast<size_t>(i) * kFloats];
            v[0] = (static_cast<float>(i % kSide) + 0.5f) / kSide * 2.0f - 1.0f;
            v[1] = (static_cast<float>(i / kSide) + 0.5f) / kSide * 2.0f - 1.0f;
            v[2] = Unit() * 1.9f - 0.95f, v[3] = 1.0f;
            for (int k = 4; k < 12; ++k) v[k] = whole ? static_cast<float>(Pick(256)) / 255.0f : Unit();
            for (int k = 0; k < 4; ++k) {
                const float q = Chance(70) ? 1.0f : 0.5f + Unit();
                v[12 + k * 3] = Unit() * q, v[13 + k * 3] = Unit() * q, v[14 + k * 3] = q;
            }
        }
        BindBuffer(GL_ARRAY_BUFFER, vbo);
        BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(points.size() * 4), points.data(), GL_STREAM_DRAW);
        const auto attribute = [&](GLuint at, int size, size_t offset) {
            EnableVertexAttribArray(at);
            VertexAttribPointer(at, size, GL_FLOAT, GL_FALSE, kFloats * 4, reinterpret_cast<const void*>(offset * 4));
        };
        attribute(0, 4, 0), attribute(1, 4, 4), attribute(2, 4, 8);
        for (int k = 0; k < 4; ++k) attribute(static_cast<GLuint>(3 + k), 3, static_cast<size_t>(12 + k * 3));
        for (int t = 0; t < 4; ++t) {
            std::vector<std::uint8_t> texels(kTexture * kTexture * 4);
            for (auto& b : texels) b = static_cast<std::uint8_t>(Chance(10) ? (Chance(50) ? 0 : 255) : Pick(256));
            ActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + t));
            BindTexture(GL_TEXTURE_2D, textures[t]);
            TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kTexture, kTexture, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
            const GLint filter = whole ? GL_NEAREST : GL_LINEAR;
            TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
            TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        }
        std::vector<std::uint8_t> block = RandomUniforms(true);
        AppendFastTevUniforms(block, config.alphaRef0, config.alphaRef1);
        BindBuffer(GL_UNIFORM_BUFFER, ubo);
        BufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(block.size()), block.data(), GL_STREAM_DRAW);
        BindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
        if (only >= 0 && n != only) {
            continue;  // (TEV_ONLY: one set-up of a run again, the same random numbers)
        }
        std::vector<std::uint8_t> picture[2];
        const GLuint vertex = Compile(GL_VERTEX_SHADER, VertexGlsl(config.texCoordCount));
        for (int which = 0; which < 2; ++which) {
            const GLuint program = CreateProgram(), fragment = Compile(GL_FRAGMENT_SHADER, which ? fast : old);
            AttachShader(program, vertex), AttachShader(program, fragment);
            LinkProgram(program);
            GLint ok = 0;
            GetProgramiv(program, GL_LINK_STATUS, &ok);
            if (!ok) {
                char log[2048];
                GetProgramInfoLog(program, sizeof(log), nullptr, log);
                std::printf("does not link: %s\n", log);
                return 1;
            }
            UseProgram(program);
            ClearColor(0.2f, 0.4f, 0.6f, 0.8f);
            Clear(GL_COLOR_BUFFER_BIT);
            DrawArrays(GL_POINTS, 0, kSide * kSide);
            picture[which].resize(kSide * kSide * 4);
            ReadPixels(0, 0, kSide, kSide, GL_RGBA, GL_UNSIGNED_BYTE, picture[which].data());
            DeleteShader(fragment);
            DeleteProgram(program);
        }
        DeleteShader(vertex);
        long here = 0;
        int far = 0;
        for (int i = 0; i < kSide * kSide; ++i) {
            const std::uint8_t *a = &picture[0][static_cast<size_t>(i) * 4], *b = &picture[1][static_cast<size_t>(i) * 4];
            ++pixels;
            kept += std::memcmp(a, "\x33\x66\x99\xCC", 4) != 0;
            if (std::memcmp(a, b, 4) != 0) {
                ++here;
                for (int k = 0; k < 4; ++k) far = std::max(far, std::abs(a[k] - b[k]));
                if (only >= 0 && here <= 6) {
                    std::printf("  pixel %d: old %d %d %d %d, fast %d %d %d %d\n", i, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3]);
                }
            }
        }
        wrong += here;
        worst = std::max(worst, far);
        // Fog blends the finished colour in fractions: a result on the line between
        // two whole numbers may round either way. Anything else must be equal.
        const bool failed = far > (config.fogType != 0 ? 1 : 0);
        bad += failed;
        different += here != 0;
        if (failed && bad <= 5) {
            std::printf("set-up %d: %ld pixels differ, by up to %d (fog %d)\n", n, here, far, config.fogType);
            if (std::getenv("TEV_SHOW")) {
                std::printf("---- old\n%s\n---- fast\n%s\n", old.substr(old.find("void main")).c_str(),
                            fast.substr(fast.find("void main")).c_str());
            }
        }
    }
    std::printf("seed %u: %d drawn, %ld pixels (%ld not discarded): %d set-ups wrong; %ld pixels in %d set-ups with fog rounded the other way\n",
                seed, drawn, pixels, kept, bad, wrong, different - bad);
    return bad != 0 || drawn < configs / 2 ? 1 : 0;
}

TevCombiner C(TevColorArg a, TevColorArg b, TevColorArg c, TevColorArg d) {
    return {static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b), static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(d)};
}
TevCombiner A(TevAlphaArg a, TevAlphaArg b, TevAlphaArg c, TevAlphaArg d) {
    return {static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b), static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(d)};
}

int Sizes(const std::string& uam) {
    using K = TevColorArg;
    using L = TevAlphaArg;
    TevConfig one;  // a texture times the vertex colour
    one.texCoordCount = 1;
    one.stages[0].color = C(K::Zero, K::TexC, K::RasC, K::Zero);
    one.stages[0].alpha = A(L::Zero, L::TexA, L::RasA, L::Zero);
    one.stages[0].texCoord = one.stages[0].texMap = 0;
    one.stages[0].channel = TevChannel::Color0;
    TevConfig two = one;  // then tinted between two constants (a layout's window)
    two.stageCount = 2;
    two.stages[1].color = C(K::C0, K::C1, K::CPrev, K::Zero);
    two.stages[1].alpha = A(L::A0, L::A1, L::APrev, L::Zero);
    TevConfig three = one;  // a map: texture times light, a light map, fog, alpha test
    three.stageCount = 3;
    three.texCoordCount = 2;
    three.stages[1].color = C(K::Zero, K::CPrev, K::TexC, K::Zero);
    three.stages[1].color.scale = TevScale::Two;
    three.stages[1].alpha = A(L::Zero, L::Zero, L::Zero, L::APrev);
    three.stages[1].texCoord = three.stages[1].texMap = 1;
    three.stages[2].color = C(K::CPrev, K::Konst, K::A0, K::Zero);
    three.stages[2].kcolorSel = 0x0C;
    three.stages[2].alpha = A(L::Zero, L::Zero, L::Zero, L::APrev);
    three.fogType = 2;
    three.alphaComp0 = Compare::GEqual, three.alphaRef0 = 128;
    const struct { const char* name; const TevConfig& config; } kSetUps[] = {
        {"one stage (texture x colour)", one}, {"two stages (layout window)", two}, {"three stages, fog, alpha test", three}};
    for (const auto& s : kSetUps) {
        long size[2] = {};
        for (int fast = 0; fast < 2; ++fast) {
            std::FILE* f = std::fopen("tev.frag", "wb");
            const std::string glsl = TevFragmentGlsl(s.config, fast != 0);
            std::fwrite(glsl.data(), 1, glsl.size(), f);
            std::fclose(f);
            if (std::system((uam + " -s frag tev.frag -o tev.dksh").c_str()) != 0) {
                std::printf("%s: UAM refused it\n%s\n", s.name, glsl.c_str());
                return 1;
            }
            f = std::fopen("tev.dksh", "rb");
            std::uint32_t header[6] = {};
            if (std::fread(header, 4, 6, f) != 6) return 1;
            std::fclose(f);
            size[fast] = header[3];  // (the code's bytes, padding included)
        }
        std::printf("%-32s %5ld -> %5ld bytes of GPU code\n", s.name, size[0], size[1]);
    }
    return 0;
}

// The console compiles with UAM, not Mesa: every random set-up the old shader
// compiles for, the fast one must (a few come out a little larger: told, not failed).
int AllCompile(const std::string& uam, int configs, unsigned seed) {
    gRandom.seed(seed);
    const std::string name = "uam" + std::to_string(seed);
    long total[2] = {};
    int refused = 0, larger = 0, compiled = 0;
    for (int n = 0; n < configs; ++n) {
        const TevConfig config = RandomConfig();
        long size[2] = {};
        for (int fast = 0; fast < 2; ++fast) {
            const std::string glsl = TevFragmentGlsl(config, fast != 0);
            std::FILE* f = std::fopen((name + ".frag").c_str(), "wb");
            std::fwrite(glsl.data(), 1, glsl.size(), f);
            std::fclose(f);
            if (glsl.empty() || std::system((uam + " -s frag " + name + ".frag -o " + name + ".dksh > /dev/null 2>&1").c_str()) != 0) {
                continue;
            }
            std::uint32_t header[6] = {};
            f = std::fopen((name + ".dksh").c_str(), "rb");
            if (std::fread(header, 4, 6, f) == 6) size[fast] = header[3];
            std::fclose(f);
        }
        if (size[0] != 0) {
            ++compiled;
            refused += size[1] == 0;
            larger += size[1] > size[0];
            total[0] += size[0], total[1] += size[1];
        }
    }
    std::printf("seed %u: UAM compiled %d set-ups, refused %d fast ones, %d fast ones larger; %ld -> %ld bytes in all\n", seed, compiled,
                refused, larger, total[0], total[1]);
    return refused != 0 || total[1] > total[0] || compiled == 0 ? 1 : 0;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc > 2 && std::strcmp(argv[1], "--sizes") == 0) {
        return Sizes(argv[2]);
    }
    if (argc > 4 && std::strcmp(argv[1], "--uam") == 0) {
        return AllCompile(argv[2], std::atoi(argv[3]), static_cast<unsigned>(std::atoi(argv[4])));
    }
    return CompareAll(argc > 1 ? std::atoi(argv[1]) : 1500, argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 1u);
}
