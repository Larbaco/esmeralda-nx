/* Crash report: a CPU exception writes <run dir>/crash.txt with the load
 * base, so `addr2line -e esmeralda-nx-skeleton.elf <base+offset>` names the
 * line (the ELF is linked at 0). hbl loads the NRO at a different address
 * every run, often above 4 GiB, so an absolute pc alone is useless.
 *
 * Handler rules (from dw3-switch nx_crash.c, MIT, same owner): no malloc,
 * no stdio, no locks. The text is built in a static buffer with the
 * formatters below and written with raw libnx fs calls; the process then
 * ends in svcBreak so Atmosphere's creport also records it.
 */
#include "nx_internal.h"
#include "nx_host.h"

#include <stdalign.h>
#include <string.h>

#include <switch.h>

alignas(16) u8 __nx_exception_stack[0x4000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);
/* Run the handler under a debugger / nxlink too, so the report still lands. */
u32 __nx_exception_ignoredebug = 1;

#define MAX_FRAMES 32

static FsFileSystem *s_sdmc;
static char s_report_path[FS_MAX_PATH];
static u64 s_text_base;
static u64 s_text_size;
static volatile int s_in_handler;
static char s_buf[0x2000];
static size_t s_len;

static void put_s(const char *s) {
    while (*s != '\0' && s_len < sizeof(s_buf)) {
        s_buf[s_len++] = *s++;
    }
}

static void put_hex(u64 v) {
    char tmp[19];
    int i = 18;

    tmp[i] = '\0';
    do {
        tmp[--i] = "0123456789abcdef"[v & 15];
        v >>= 4;
    } while (v != 0);
    tmp[--i] = 'x';
    tmp[--i] = '0';
    put_s(tmp + i);
}

/* "0x<abs>" plus " (base+0x<off>)" when it points into our code. */
static void put_addr(const char *key, u64 v) {
    put_s(key);
    put_hex(v);
    if (v >= s_text_base && v < s_text_base + s_text_size) {
        put_s(" (base+");
        put_hex(v - s_text_base);
        put_s(")");
    }
    put_s("\n");
}

static void write_report(void) {
    FsFile f;

    svcOutputDebugString(s_buf, s_len);
    if (s_sdmc == NULL || s_report_path[0] == '\0') {
        return;
    }
    fsFsCreateFile(s_sdmc, s_report_path, 0, 0);
    if (R_SUCCEEDED(fsFsOpenFile(s_sdmc, s_report_path, FsOpenMode_Write | FsOpenMode_Append, &f))) {
        fsFileWrite(&f, 0, s_buf, s_len, FsWriteOption_Flush);
        fsFileClose(&f);
    }
}

static void report(const char *reason, const ThreadExceptionDump *ctx) {
    MemoryInfo mi;
    u32 pi;
    u64 fp = ctx->fp.x;
    u64 stack_end = 0;

    s_len = 0;
    put_s("CRASH: ");
    put_s(reason);
    put_s("\n");
    put_addr("module_base: ", s_text_base);
    put_s("error_desc: ");
    put_hex(ctx->error_desc);
    put_s("\n");
    put_addr("pc:  ", ctx->pc.x);
    put_addr("lr:  ", ctx->lr.x);
    put_addr("sp:  ", ctx->sp.x);
    put_addr("fp:  ", ctx->fp.x);
    put_addr("far: ", ctx->far.x);
    put_s("esr: ");
    put_hex(ctx->esr);
    put_s("\n");
    for (int i = 0; i < 29; i++) {
        char key[6] = {'x', (char)('0' + i / 10), (char)('0' + i % 10), ':', ' ', '\0'};
        put_addr(key, ctx->cpu_gprs[i].x);
    }
    /* Frame records live on the faulting thread's stack, [sp, end of the
     * mapping that holds sp); nothing outside it is read. */
    memset(&mi, 0, sizeof(mi));
    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, ctx->sp.x)) && (mi.perm & Perm_R) != 0) {
        stack_end = mi.addr + mi.size;
    }
    put_s("backtrace:\n");
    for (int n = 0; n < MAX_FRAMES; n++) {
        const u64 *rec;

        if (fp < ctx->sp.x || fp + 16 > stack_end || (fp & 15) != 0) {
            break;
        }
        rec = (const u64 *)(uintptr_t)fp;
        put_addr("  ", rec[1]);
        if (rec[0] <= fp) {
            break;
        }
        fp = rec[0];
    }
    put_s("end\n");
    write_report();
}

static __attribute__((noreturn)) void crash_handle(const char *reason, const ThreadExceptionDump *ctx) {
    if (!s_in_handler) {
        s_in_handler = 1;
        report(reason, ctx);
    }
    svcBreak(BreakReason_Panic, 0, 0);
    for (;;) {
        svcSleepThread(1000000000ull);
    }
}

void __libnx_exception_handler(ThreadExceptionDump *ctx) {
    crash_handle("cpu exception", ctx);
}

__attribute__((noinline)) void nx_crash_simulate(void) {
    static ThreadExceptionDump d;
    u64 fp, sp, pc;

    memset(&d, 0, sizeof(d));
    __asm__ volatile("mov %0, x29" : "=r"(fp));
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    __asm__ volatile("adr %0, ." : "=r"(pc));
    d.error_desc = ThreadExceptionDesc_Other;
    d.fp.x = fp;
    d.sp.x = sp;
    d.pc.x = pc;
    d.lr.x = (u64)(uintptr_t)__builtin_return_address(0);
    nx_host_log("crash: simulated fault requested; writing crash.txt and breaking");
    svcSleepThread(300000000ull); /* let the log writer flush that line */
    crash_handle("simulated fault (crash=sim)", &d);
}

uint64_t nx_crash_module_base(void) {
    return s_text_base;
}

void nx_crash_init(void) {
    MemoryInfo mi;
    u32 pi;

    memset(&mi, 0, sizeof(mi));
    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&nx_crash_init)) &&
        (mi.perm & Perm_X) != 0) {
        s_text_base = mi.addr;
        s_text_size = mi.size;
    }
    s_sdmc = fsdevGetDeviceFileSystem("sdmc");
    if (nx_log_run_dir_fs()[0] != '\0') {
        strncpy(s_report_path, nx_log_run_dir_fs(), sizeof(s_report_path) - 16);
        strcat(s_report_path, "/crash.txt");
    }
    nx_host_log("crash: handler installed, module_base=0x%llx text_size=0x%llx report=%s",
                (unsigned long long)s_text_base, (unsigned long long)s_text_size,
                s_report_path[0] != '\0' ? s_report_path : "(no run dir)");
}

extern char *fake_heap_start;
extern char *fake_heap_end;

int nx_heap_probe(const char *when) {
    u64 addr = (u64)(uintptr_t)fake_heap_start;
    u64 end = (u64)(uintptr_t)fake_heap_end;
    int regions = 0, borrowed = 0;

    while (addr < end && regions < 4096) {
        MemoryInfo mi;
        u32 pi;

        memset(&mi, 0, sizeof(mi));
        if (R_FAILED(svcQueryMemory(&mi, &pi, addr)) || mi.size == 0) {
            break;
        }
        regions++;
        if (mi.perm == Perm_None || (mi.attr & MemAttr_IsBorrowed) != 0) {
            if (++borrowed <= 8) {
                nx_host_log("heap probe (%s): borrowed 0x%llx +0x%llx perm=%u attr=0x%x",
                            when, (unsigned long long)mi.addr, (unsigned long long)mi.size,
                            (unsigned)mi.perm, (unsigned)mi.attr);
            }
        }
        addr = mi.addr + mi.size;
    }
    nx_host_log("heap probe (%s): %d region(s) in 0x%llx +%llu MiB, %d borrowed "
                "(a thread stack not threadClosed; hbl fails 0xD401 on it)",
                when, regions, (unsigned long long)(uintptr_t)fake_heap_start,
                (unsigned long long)((end - (u64)(uintptr_t)fake_heap_start) >> 20), borrowed);
    return borrowed;
}
