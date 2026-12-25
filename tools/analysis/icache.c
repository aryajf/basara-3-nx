// Plugin qemu-user: berapa instruksi yang dijalankan tiap thread, dan berapa kali
// cache instruksi (Cortex-A57: 48 KB, 3 jalur, baris 64 byte) dan ITLB (48 entri
// 4 KB) meleset. Untuk membandingkan dua build di PC; bukan angka fps.
//   gcc -shared -fPIC -O2 -I$QEMU/include/qemu $(pkg-config --cflags glib-2.0) icache.c -o icache.so
//   PCRUN_QEMU="$QEMU/b/qemu-aarch64 -plugin ./icache.so,out=FILE" tools/tests/pc-run/run.sh ...
// Tiap 5 detik satu baris per thread sibuk: detik thread instruksi meleset-L1I meleset-ITLB
#include <qemu-plugin.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
enum { kSets = 256, kWays = 3, kTlb = 48, kThreads = 256 };
typedef struct { uint64_t insns, l1, tlb, line, page, seen[3]; uint64_t tag[kSets][kWays]; uint64_t pages[kTlb]; uint32_t age[kTlb], now; } Core;
static Core* g_core[kThreads];
static FILE* g_out;

static void Run(unsigned cpu, void* u) {
    if (cpu >= kThreads) return;
    Core* c = g_core[cpu];
    if (!c) { c = calloc(1, sizeof(Core)); g_core[cpu] = c; }
    const uint64_t packed = (uint64_t)u, at = packed >> 12, n = packed & 0xFFF;
    c->insns += n;
    for (uint64_t line = at >> 6, last = (at + 4 * n - 1) >> 6; line <= last; ++line) {
        if (line == c->line) continue;
        c->line = line;
        uint64_t* w = c->tag[line % kSets];
        if (w[0] != line) {
            if (w[1] == line) { w[1] = w[0]; }
            else { if (w[2] != line) ++c->l1; w[2] = w[1]; w[1] = w[0]; }
            w[0] = line;
        }
        const uint64_t page = line >> 6;
        if (page == c->page) continue;
        c->page = page;
        int old = 0, hit = -1;
        for (int i = 0; i < kTlb; ++i) { if (c->pages[i] == page) { hit = i; break; } if (c->age[i] < c->age[old]) old = i; }
        if (hit < 0) { ++c->tlb; hit = old; c->pages[hit] = page; }
        c->age[hit] = ++c->now;
    }
}
static void Translate(qemu_plugin_id_t id, struct qemu_plugin_tb* tb) {
    const uint64_t at = qemu_plugin_tb_vaddr(tb), n = qemu_plugin_tb_n_insns(tb);
    qemu_plugin_register_vcpu_tb_exec_cb(tb, Run, QEMU_PLUGIN_CB_NO_REGS, (void*)(uintptr_t)(at << 12 | n));
}
static void* Report(void* u) {
    for (int s = 5;; s += 5) {
        sleep(5);
        for (int i = 0; i < kThreads; ++i) {
            Core* c = g_core[i];
            if (!c) continue;
            const uint64_t v[3] = {c->insns, c->l1, c->tlb};
            if (v[0] - c->seen[0] > 20000000)
                fprintf(g_out, "%d %d %llu %llu %llu\n", s, i, (unsigned long long)(v[0] - c->seen[0]), (unsigned long long)(v[1] - c->seen[1]), (unsigned long long)(v[2] - c->seen[2]));
            memcpy(c->seen, v, sizeof v);
        }
        fflush(g_out);
    }
    return NULL;
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t* info, int argc, char** argv) {
    const char* path = "icache.txt";
    for (int i = 0; i < argc; ++i) if (!strncmp(argv[i], "out=", 4)) path = argv[i] + 4;
    g_out = fopen(path, "w");
    if (!g_out) return -1;
    qemu_plugin_register_vcpu_tb_trans_cb(id, Translate);
    pthread_t t;
    pthread_create(&t, NULL, Report, NULL);
    return 0;
}
