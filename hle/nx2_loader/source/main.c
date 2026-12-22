#include <switch.h>
#include <switch/services/bsd.h>
#include <switch/services/ssl.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nx2_meta.h"

u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x800000;

void __appInit(void) {}
void __appExit(void) {}

typedef struct {
    char   name[12];
    u32    version;
    u64    program_id;
    u64    code_address;
    s32    code_num_pages;
    u32    flags;
    Handle reslimit;
    s32    system_resource_num_pages;
} CreateProcessParameter;

_Static_assert(sizeof(CreateProcessParameter) == 0x30, "CreateProcessParameter size must be 0x30");

typedef struct {
    u64 process_id;
    u64 thread_id;
    u8  flags;
    u8  padding;
    u8  severity;
    u8  verbosity;
    u32 payload_size;
} LmPacketHeader;

_Static_assert(sizeof(LmPacketHeader) == 0x18, "LmPacketHeader size must be 0x18");

#define EXEFS_PACK_MAGIC 0x3258454EU
#define EXEFS_PACK_PHYS  0x160000000ULL
#define EXEFS_PACK_SIZE  0x28000000ULL  /* 640 MiB window @0x160000000 (sysmodule + 22 applet images); mirrors nx2_loader.json map cap */
#define EXEFS_PACK_MAX   128U

typedef struct {
    u64 program_id;
    u64 offset;
    u64 size;
} ExefsPackEntry;

typedef struct {
    u32            magic;
    u32            count;
    ExefsPackEntry entries[EXEFS_PACK_MAX];
} ExefsPackHeader;

_Static_assert(sizeof(ExefsPackHeader) == 8 + EXEFS_PACK_MAX * 24, "ExefsPackHeader layout");

/* --------------------------- NRO (userland app) -------------------------- */
#define NRO_MAGIC          0x304F524EU  /* 'NRO0' */
#define NX2_NRO_PROGRAM_ID 0x0100000000010000ULL
#define NX2_NRO_CODE_ADDR  0x9F000000ULL
#define NX2_NRO_PRIO       53
#define NX2_NRO_CORE       4
#define NX2_NRO_STACK      0x8000U

/* Header layout = libnx NroHeader (switch/nro.h): magic@0x10, size@0x18,
 * segments[3] {off,size} text/ro/data, bss_size@0x38. Entry = code_address + 0
 * (first word of the file is 'b +0x80' over the 0x80-byte NroStart+header). */

/* bsdsocket's kernel access control (most permissive of the dumped set): the
 * NRO is a full userland process running the real libounce SDK. */
#ifdef NX2_LOADER_RUN_SELFTESTS
static const u32 g_nro_kac[] = { 0x070063f7U, 0x1fffffcfU, 0x207fffefU, 0x47e0060fU,
                                 0x7efde00fU, 0x00603fffU, 0x02007fffU };
static const u8 g_nro_sac[] = {
    0x06, 'f', 's', 'p', '-', 's', 'r', 'v',
    0x02, 'h', 'i', 'd',
    0x06, 'n', 'v', 'd', 'r', 'v', ':', 's',
    0x06, 'g', 's', 'v', ':', 'g', 'p', 'u',
};
#endif

static u64 g_exefs_va = 0;
static ExefsPackHeader g_exefs_hdr;

static void copy_from_io(u8 *dst, const volatile u8 *src, size_t n) {
    while (n > 0 && (((uintptr_t)src & 7ULL) != 0ULL)) {
        *dst++ = *src++;
        n--;
    }
    while (n >= 8) {
        u64 v = *(const volatile u64 *)src;
        memcpy(dst, &v, 8);
        dst += 8;
        src += 8;
        n -= 8;
    }
    while (n > 0) {
        *dst++ = *src++;
        n--;
    }
}

static void dbg(const char *fmt, ...) {
    char buf[512];
    va_list va;
    va_start(va, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);
    if (n > 0) {
        size_t len = (size_t)n;
        if (len >= sizeof(buf)) {
            len = sizeof(buf) - 1;
        }
        svcOutputDebugString(buf, len);
    }
}

/* -------------------------------------------------------------------------- */
/* Multi-sysmodule launcher helper                                            */
/* -------------------------------------------------------------------------- */
static Handle g_procs[NX2_SYSMODULE_COUNT];
static u64    g_pids[NX2_SYSMODULE_COUNT];
static Handle g_reslim_h = INVALID_HANDLE;

#ifdef NX2_FS_AUDIT
static u32 g_ldr_seq = 0;
static u64 g_ldr_tick0 = 0;
static u64 ldr_tick(void) { return g_ldr_tick0 ? armGetSystemTick() - g_ldr_tick0 : 0ULL; }
#define LDRSEQ() ((unsigned)++g_ldr_seq)
#else
#define LDRSEQ() 0U
static inline u64 ldr_tick(void) { return 0ULL; }
#endif

static Result create_nx2_sysmodule_suspended(const Nx2SysmoduleDesc *d, Handle reslim_h,
                                             Handle *out_proc, u64 *out_pid) {
    *out_proc = INVALID_HANDLE;
    *out_pid = 0;

    CreateProcessParameter param;
    memset(&param, 0, sizeof(param));
    size_t nlen = strlen(d->name);
    if (nlen > sizeof(param.name)) {
        nlen = sizeof(param.name);
    }
    memcpy(param.name, d->name, nlen);
    param.version = 0;
    param.program_id = d->program_id;
    param.code_address = d->code_address;
    param.code_num_pages = (s32)(d->total_sz / 0x1000ULL);
    /* 64Bit (1) | AddressSpace64Bit39 (6) | EnableDebug (0x10 for !autostart) | EnableAslr (0x20) | PoolPartitionSystem (0x100) */
    param.flags = d->autostart ? 0x127U : 0x137U;
    param.reslimit = reslim_h;
    param.system_resource_num_pages = 0;

    Handle proc_h = INVALID_HANDLE;
    Result rc_cp = svcCreateProcess(&proc_h, &param, d->kac, d->kac_count);
    u64 pid = 0;
    Result rc_pid = R_SUCCEEDED(rc_cp) ? svcGetProcessId(&pid, proc_h) : rc_cp;
    if (R_FAILED(rc_cp) || R_FAILED(rc_pid)) {
        dbg("[nx2_loader] spawn(%s): CreateProcess=0x%x GetPid=0x%x\n", d->name, rc_cp, rc_pid);
        if (proc_h != INVALID_HANDLE) svcCloseHandle(proc_h);
        return R_FAILED(rc_cp) ? rc_cp : rc_pid;
    }

    Result rc_reg = smManagerTipcRegisterProcess(pid, d->sac, d->sac_sz, d->sac, d->sac_sz);
    if (R_FAILED(rc_reg)) {
        dbg("[nx2_loader] spawn(%s): RegisterProcess(pid=%llu) rc=0x%x\n",
            d->name, (unsigned long long)pid, rc_reg);
        svcCloseHandle(proc_h);
        return rc_reg;
    }

    size_t pack_off = (size_t)d->pack_offset;
    bool pack_ok = (g_exefs_va != 0ULL);
    if (pack_ok) {
        const ExefsPackEntry *found = NULL;
        for (u32 i = 0; i < g_exefs_hdr.count; i++) {
            if (g_exefs_hdr.entries[i].program_id == d->program_id) {
                found = &g_exefs_hdr.entries[i];
                break;
            }
        }
        if (!found || found->size != d->init_sz ||
            found->offset > EXEFS_PACK_SIZE ||
            found->size > EXEFS_PACK_SIZE - found->offset) {
            dbg("[nx2_loader] spawn(%s): missing/invalid exefs_pack entry\n", d->name);
#ifdef NX2_FS_AUDIT
            dbg("[ldraudit] #%u t=%llu evt=load_fail name=%s tid=%016llx pid=%llu reason=no_exefs_pack_entry host=nx2_dump_23_0_1/nx2_exefs_dump/%016llx/main\n",
                LDRSEQ(), (unsigned long long)ldr_tick(), d->name,
                (unsigned long long)d->program_id, (unsigned long long)pid,
                (unsigned long long)d->program_id);
#endif
            svcCloseHandle(proc_h);
            return MAKERESULT(1, 2);
        }
        pack_off = (size_t)found->offset;
#ifdef NX2_FS_AUDIT
        dbg("[ldraudit] #%u t=%llu evt=load name=%s tid=%016llx pid=%llu code=0x%llx exefs_off=0x%llx exefs_sz=0x%llx init_sz=0x%llx host=nx2_dump_23_0_1/nx2_exefs_dump/%016llx/main npdm=nx2_dump_23_0_1/nx2_exefs_dump/%016llx/main.npdm\n",
            LDRSEQ(), (unsigned long long)ldr_tick(), d->name,
            (unsigned long long)d->program_id, (unsigned long long)pid,
            (unsigned long long)d->code_address, (unsigned long long)found->offset,
            (unsigned long long)found->size, (unsigned long long)d->init_sz,
            (unsigned long long)d->program_id, (unsigned long long)d->program_id);
#endif
    } else {
        dbg("[nx2_loader] spawn(%s): exefs_pack not mapped!\n", d->name);
        svcCloseHandle(proc_h);
        return MAKERESULT(1, 2);
    }

    virtmemLock();
    void *map_va = virtmemFindAslr(d->total_sz, 0x1000);
    Result rc_map = map_va ? svcMapProcessMemory(map_va, proc_h, d->code_address, d->total_sz) : MAKERESULT(1, 1);
    virtmemUnlock();
    if (R_FAILED(rc_map)) {
        dbg("[nx2_loader] spawn(%s): MapProcessMemory rc=0x%x\n", d->name, rc_map);
        svcCloseHandle(proc_h);
        return rc_map;
    }

    copy_from_io((u8 *)map_va, (const volatile u8 *)(uintptr_t)(g_exefs_va + pack_off), (size_t)d->init_sz);
    if (d->total_sz > d->init_sz && (d->total_sz - d->init_sz) <= 0x1000000ULL) {
        memset((u8 *)map_va + d->init_sz, 0, (size_t)(d->total_sz - d->init_sz));
    }
    armDCacheFlush(map_va, d->init_sz);
    svcUnmapProcessMemory(map_va, proc_h, d->code_address, d->total_sz);

    Result rc_p1 = svcSetProcessMemoryPermission(proc_h, d->code_address + d->text_off, d->text_sz, Perm_Rx);
    Result rc_p2 = svcSetProcessMemoryPermission(proc_h, d->code_address + d->ro_off,   d->ro_sz,   Perm_R);
    Result rc_p3 = svcSetProcessMemoryPermission(proc_h, d->code_address + d->rw_off,   d->rw_sz,   Perm_Rw);
    if (R_FAILED(rc_p1) || R_FAILED(rc_p2) || R_FAILED(rc_p3)) {
        dbg("[nx2_loader] spawn(%s): perms rx=0x%x r=0x%x rw=0x%x\n", d->name, rc_p1, rc_p2, rc_p3);
        svcCloseHandle(proc_h);
        return R_FAILED(rc_p1) ? rc_p1 : (R_FAILED(rc_p2) ? rc_p2 : rc_p3);
    }

    *out_proc = proc_h;
    *out_pid = pid;
    return 0;
}

static Result spawn_nx2_sysmodule(const Nx2SysmoduleDesc *d, Handle reslim_h,
                                  Handle *out_proc, u64 *out_pid) {
    Handle proc_h = INVALID_HANDLE;
    u64 pid = 0;
    Result rc = create_nx2_sysmodule_suspended(d, reslim_h, &proc_h, &pid);
    if (R_FAILED(rc)) {
        *out_proc = INVALID_HANDLE;
        *out_pid = 0;
        return rc;
    }

    Result rc_sp = svcStartProcess(proc_h, d->main_prio, d->core_id, d->stack_size);
    dbg("[nx2_loader] spawn(%s): pid=%llu start(prio=%d core=%d)=0x%x\n",
        d->name, (unsigned long long)pid, d->main_prio, d->core_id, rc_sp);
#ifdef NX2_FS_AUDIT
    dbg("[ldraudit] #%u t=%llu evt=spawn name=%s tid=%016llx pid=%llu prio=%d core=%d stack=0x%x rc=0x%x\n",
        LDRSEQ(), (unsigned long long)ldr_tick(), d->name,
        (unsigned long long)d->program_id, (unsigned long long)pid,
        d->main_prio, d->core_id, d->stack_size, rc_sp);
#endif
    if (R_FAILED(rc_sp)) {
        svcCloseHandle(proc_h);
        *out_proc = INVALID_HANDLE;
        *out_pid = 0;
        return rc_sp;
    }

    *out_proc = proc_h;
    *out_pid = pid;
    return 0;
}

static void ldr_reply_simple(void *tls, Result out_rc, u32 out_words, const u32 *out_buf) {
    HipcRequest pre = hipcMakeRequestInline(tls, .type = 0, .num_data_words = 1);
    uintptr_t data_off = (uintptr_t)pre.data_words - (uintptr_t)tls;
    uintptr_t aligned_off = (data_off + 15ULL) & ~15ULL;
    u32 pad_u32 = (u32)((aligned_off - data_off) / 4ULL);

    memset(tls, 0, 0x80);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = 0,
        .num_data_words = pad_u32 + 4U + out_words + 4U);
    u32 *base = r.data_words + pad_u32;
    base[0] = CMIF_OUT_HEADER_MAGIC;
    base[1] = 0U;
    base[2] = (u32)out_rc;
    base[3] = 0U;
    for (u32 i = 0; i < out_words; i++) {
        base[4U + i] = out_buf[i];
    }
}

typedef struct {
    bool   used;
    bool   is_nro;
    int    sys_idx;
    Handle proc_h;
    u64    ready_tick;
} DynPendingStart;

#define HARNESS_HOST_NRO_ID 0x0400000000001FFFULL
#define HARNESS_LCA1_MAGIC  0x3141434CU
#define HARNESS_LCHM_MAGIC  0x4D48434CU
#define HARNESS_LCSW_MAGIC  0x5753434CU

typedef struct {
    u32 magic;
    u32 applet_id;
    u32 la_version;
    u32 la_mode;
    u32 action;
    u32 arg_size;
    u8  arg_data[0x400];
} HarnessAppletSpec;

static HarnessAppletSpec g_harness_spec;
static bool g_has_lca1 = false;
static bool g_has_maint = false;
static u64  g_sys_swap_tid = 0ULL;
static int  g_last_dyn_applet_idx = -1;

static void dump_process_threads(const char *name, u64 pid, u64 code_base);

static Result create_nx2_host_nro_suspended(const Nx2SysmoduleDesc *sys_d, Handle reslim_h,
                                            Handle *out_proc, u64 *out_pid) {
    *out_proc = INVALID_HANDLE;
    *out_pid = 0ULL;
    const ExefsPackEntry *found = NULL;
    for (u32 i = 0; i < g_exefs_hdr.count; i++) {
        if (g_exefs_hdr.entries[i].program_id == HARNESS_HOST_NRO_ID) {
            found = &g_exefs_hdr.entries[i];
            break;
        }
    }
    if (!found || g_exefs_va == 0ULL) {
        dbg("[nx2_loader] host_nro missing in exefs_pack\n");
        return MAKERESULT(1, 2);
    }
    NroHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    copy_from_io((u8 *)&hdr, (const volatile u8 *)(uintptr_t)(g_exefs_va + found->offset + 0x10), sizeof(hdr));
    if (hdr.magic != NRO_MAGIC || hdr.size == 0 || found->size < hdr.size) {
        dbg("[nx2_loader] host_nro bad header magic=0x%x\n", hdr.magic);
        return MAKERESULT(1, 3);
    }
    const u32 text_off = hdr.segments[0].file_off, text_sz = hdr.segments[0].size;
    const u32 ro_off   = hdr.segments[1].file_off, ro_sz   = hdr.segments[1].size;
    const u32 data_off = hdr.segments[2].file_off;
    u64 total = (u64)hdr.size + (u64)hdr.bss_size;
    u64 code_pages = (total + 0xFFFULL) >> 12;

    CreateProcessParameter param;
    memset(&param, 0, sizeof(param));
    memcpy(param.name, "applet_host", 11);
    param.program_id = sys_d->program_id;
    param.code_address = NX2_NRO_CODE_ADDR;
    param.code_num_pages = (s32)code_pages;
    param.flags = 0x137U;
    param.reslimit = reslim_h;

    Handle proc_h = INVALID_HANDLE;
    Result rc_cp = svcCreateProcess(&proc_h, &param, sys_d->kac, sys_d->kac_count);
    u64 pid = 0ULL;
    Result rc_pid = R_SUCCEEDED(rc_cp) ? svcGetProcessId(&pid, proc_h) : rc_cp;
    if (R_FAILED(rc_cp) || R_FAILED(rc_pid)) {
        dbg("[nx2_loader] host_nro CreateProcess=0x%x GetPid=0x%x\n", rc_cp, rc_pid);
        if (proc_h != INVALID_HANDLE) svcCloseHandle(proc_h);
        return R_FAILED(rc_cp) ? rc_cp : rc_pid;
    }

    u8 sac_buf[1024];
    size_t sac_sz = sys_d->sac_sz;
    if (sac_sz + 8U > sizeof(sac_buf)) {
        svcCloseHandle(proc_h);
        return MAKERESULT(1, 4);
    }
    memcpy(sac_buf, sys_d->sac, sac_sz);
    static const u8 nx2_ldr_sac[8] = { 0x06, 'n', 'x', '2', ':', 'l', 'd', 'r' };
    memcpy(sac_buf + sac_sz, nx2_ldr_sac, sizeof(nx2_ldr_sac));
    sac_sz += sizeof(nx2_ldr_sac);

    Result rc_reg = smManagerTipcRegisterProcess(pid, sac_buf, sac_sz, sac_buf, sac_sz);
    if (R_FAILED(rc_reg)) {
        dbg("[nx2_loader] host_nro RegisterProcess=0x%x\n", rc_reg);
        svcCloseHandle(proc_h);
        return rc_reg;
    }

    virtmemLock();
    void *map_va = virtmemFindAslr(code_pages * 0x1000ULL, 0x1000);
    Result rc_map = map_va ? svcMapProcessMemory(map_va, proc_h, NX2_NRO_CODE_ADDR, code_pages * 0x1000ULL)
                           : MAKERESULT(1, 1);
    virtmemUnlock();
    if (R_FAILED(rc_map)) {
        svcCloseHandle(proc_h);
        return rc_map;
    }
    copy_from_io((u8 *)map_va, (const volatile u8 *)(uintptr_t)(g_exefs_va + found->offset), (size_t)hdr.size);
    if (total > hdr.size) memset((u8 *)map_va + hdr.size, 0, (size_t)(total - hdr.size));
    armDCacheFlush(map_va, code_pages * 0x1000ULL);
    svcUnmapProcessMemory(map_va, proc_h, NX2_NRO_CODE_ADDR, code_pages * 0x1000ULL);

    Result rc_p1 = svcSetProcessMemoryPermission(proc_h, NX2_NRO_CODE_ADDR + text_off, (text_sz + 0xFFFULL) & ~0xFFFULL, Perm_Rx);
    Result rc_p2 = svcSetProcessMemoryPermission(proc_h, NX2_NRO_CODE_ADDR + ro_off, (ro_sz + 0xFFFULL) & ~0xFFFULL, Perm_R);
    Result rc_p3 = svcSetProcessMemoryPermission(proc_h, NX2_NRO_CODE_ADDR + data_off, ((total - data_off) + 0xFFFULL) & ~0xFFFULL, Perm_Rw);
    if (R_FAILED(rc_p1) || R_FAILED(rc_p2) || R_FAILED(rc_p3)) {
        dbg("[nx2_loader] host_nro perms=0x%x/0x%x/0x%x\n", rc_p1, rc_p2, rc_p3);
        svcCloseHandle(proc_h);
        return R_FAILED(rc_p1) ? rc_p1 : (R_FAILED(rc_p2) ? rc_p2 : rc_p3);
    }

    *out_proc = proc_h;
    *out_pid = pid;
    return 0;
}

static Result ldr_harness_launch(u64 tid) {
    /* Launch relay through fs_nx2's "nx2:hlp": calling pm:shell directly from
       this process forms a synchronous wait cycle loader->fs->pm->nx2:ldr
       (loader hosts nx2:ldr). fs queues the pm:shell call on its own thread
       (cmd 0) and reports the result via cmd 1. */
    Service hlp = {0};
    Result rc = smGetService(&hlp, "nx2:hlp");
    if (R_FAILED(rc)) return rc;
    struct __packed { u32 done; u64 pid; } out = {0};
    rc = serviceDispatchIn(&hlp, 0, tid);
    if (R_FAILED(rc)) {
        serviceClose(&hlp);
        return rc;
    }
    Result final_rc = MAKERESULT(1, 1);
    u32 poll_arg = 0U;
    for (u32 poll = 0; poll < 30U; poll++) {
        svcSleepThread(500000000ULL);
        final_rc = serviceDispatchInOut(&hlp, 1, poll_arg, out);
        if (R_SUCCEEDED(final_rc)) break;
    }
    serviceClose(&hlp);
    dbg("[nx2_loader] harness relay tid=0x%016llx -> rc=0x%x pid=%llu\n",
        (unsigned long long)tid, final_rc, (unsigned long long)out.pid);
    return final_rc;
}

static u64 g_harness_tids[32];
static int g_harness_n = 0;
static int g_harness_spawn = 0;      /* "LCS1": spawn from table, no pm LPX */
static volatile bool g_autostart_done = false;

static void register_proc_with_pm(Service *pm_info, u64 pid, u64 program_id);

static void harness_thread(void *arg) {
    /* Issue the pm:shell LaunchProgram requests staged by the test harness as
       an "LCH1" block in the exefs pack header at offset 0x800. Must NOT run
       on dyn_launcher_thread: pm answers LaunchProgram by calling back into
       nx2:ldr hosted by that thread (synchronous cross-thread deadlock). */
    (void)arg;
    dbg("[nx2_loader] harness thread start (mode=%s)\n",
        g_harness_spawn ? "spawn" : "lpx");
    if (g_harness_spawn) {
        /* Direct table spawn = same code path as boot2-launched sysmodules
           (HOME personality). Wait until the autostart roster is up so the
           target sees its providers (am, ns, vi, ...) already registered. */
        for (int w = 0; w < 240 && !g_autostart_done; w++) {
            svcSleepThread(500000000ULL);
        }
        for (int i = 0; i < g_harness_n; i++) {
            u64 tid = g_harness_tids[i];
            int idx = -1;
            for (int s = 0; s < NX2_SYSMODULE_COUNT; s++) {
                if (g_nx2_sysmodules[s].program_id == tid) { idx = s; break; }
            }
            if (idx < 0) {
                dbg("[nx2_loader] harness spawn: tid=0x%016llx not in table\n",
                    (unsigned long long)tid);
                continue;
            }
            Handle ph = INVALID_HANDLE;
            u64 pid = 0;
            Result rc = spawn_nx2_sysmodule(&g_nx2_sysmodules[idx], g_reslim_h,
                                            &ph, &pid);
            dbg("[nx2_loader] harness spawn(%s tid=0x%016llx) rc=0x%x pid=%llu\n",
                g_nx2_sysmodules[idx].name, (unsigned long long)tid, rc,
                (unsigned long long)pid);
            if (R_SUCCEEDED(rc) && ph != INVALID_HANDLE) {
                Service pmi = {0};
                if (R_SUCCEEDED(smGetService(&pmi, "pm:info"))) {
                    register_proc_with_pm(&pmi, pid, tid);
                    serviceClose(&pmi);
                }
                svcCloseHandle(ph);
            }
            svcSleepThread(1000000000ULL);
        }
        dbg("[nx2_loader] harness thread done\n");
        return;
    }
    svcSleepThread(500000000ULL);
    for (int i = 0; i < g_harness_n; i++) {
        u64 tid = g_harness_tids[i];
        Result rcl = MAKERESULT(1, 1);
        for (u32 try_n = 0; try_n < 8U; try_n++) {
            dbg("[nx2_loader] harness calling LPX tid=0x%016llx try=%u\n", (unsigned long long)tid, try_n);
            rcl = ldr_harness_launch(tid);
            dbg("[nx2_loader] harness LaunchProgram(tid=0x%016llx) try=%u rc=0x%x\n",
                (unsigned long long)tid, try_n, rcl);
            if (R_SUCCEEDED(rcl)) break;
            svcSleepThread(2000000000ULL); /* 2 s: wait for pm:shell to come up */
        }
        svcSleepThread(1000000000ULL);
    }
    dbg("[nx2_loader] harness thread done\n");
}

static void dyn_launcher_thread(void *arg) {
    (void)arg;
    Handle port = INVALID_HANDLE;
    Result rcs = smRegisterService(&port, smEncodeName("nx2:ldr"), false, 4);
    dbg("[nx2_loader] nx2:ldr register rc=0x%x port=0x%x\n", rcs, port);
    if (R_FAILED(rcs) || port == INVALID_HANDLE) {
        return;
    }

    Handle handles[16];
    s32 count = 1;
    handles[0] = port;
    Handle reply_target = INVALID_HANDLE;

    DynPendingStart pending[8];
    memset(pending, 0, sizeof(pending));
    const u64 delay_ticks = armGetSystemTickFreq() / 20ULL; /* 50 ms */

    /* Test harness launch list ("LCH1" block in the exefs pack header). */
    if (g_exefs_va != 0ULL) {
        u32 lh[2] = { 0U, 0U };
        copy_from_io((u8 *)lh, (const volatile u8 *)(uintptr_t)(g_exefs_va + 0x800ULL), 8U);
        if (lh[0] == 0x3148434CU || lh[0] == 0x3153434CU) { /* "LCH1" / "LCS1" */
            g_harness_spawn = (lh[0] == 0x3153434CU) ? 1 : 0;
            u32 n = lh[1] > 32U ? 32U : lh[1];
            g_harness_n = (int)n;
            copy_from_io((u8 *)g_harness_tids, (const volatile u8 *)(uintptr_t)(g_exefs_va + 0x808ULL), (int)n * 8);
            dbg("[nx2_loader] harness launch list n=%d\n", g_harness_n);
            Thread h_th;
            Result rcht = threadCreate(&h_th, harness_thread, NULL, NULL, 0x4000, 27, 2);
            dbg("[nx2_loader] harness thread create rc=0x%x\n", rcht);
            if (R_SUCCEEDED(rcht)) threadStart(&h_th);
        }
    }

    while (true) {
        static u64 hb_next = 0;
        u64 now0 = armGetSystemTick();
        if (now0 >= hb_next) {
            dbg("[nx2_loader] dyn hb t=%llu handles=%d pending_any=%d\n",
                (unsigned long long)now0, count, 0);
            hb_next = now0 + 10ULL * armGetSystemTickFreq();
        }
        bool any_pending = false;
        u64 now = armGetSystemTick();
        for (int p = 0; p < 8; p++) {
            if (!pending[p].used) continue;
            if (now >= pending[p].ready_tick) {
                int si = pending[p].sys_idx;
                const Nx2SysmoduleDesc *d = &g_nx2_sysmodules[si];
                Result rc_sp = svcStartProcess(pending[p].proc_h, d->main_prio, d->core_id, d->stack_size);
                dbg("[nx2_loader] dyn_start(%s pid=%llu prio=%d core=%d)=0x%x\n",
                    pending[p].is_nro ? "applet_host" : d->name,
                    (unsigned long long)g_pids[si], d->main_prio, d->core_id, rc_sp);
#ifdef NX2_FS_AUDIT
                dbg("[ldraudit] #%u t=%llu evt=spawn_dyn name=%s tid=%016llx pid=%llu prio=%d core=%d stack=0x%x rc=0x%x\n",
                    LDRSEQ(), (unsigned long long)ldr_tick(), d->name,
                    (unsigned long long)d->program_id, (unsigned long long)g_pids[si],
                    d->main_prio, d->core_id, d->stack_size, rc_sp);
#endif
                pending[p].used = false;
            } else {
                any_pending = true;
            }
        }

        void *tls = armGetTls();
        u64 timeout = any_pending ? 10000000ULL : UINT64_MAX;
        s32 idx = -1;
        Result rc = svcReplyAndReceive(&idx, handles, count, reply_target, timeout);
        reply_target = INVALID_HANDLE;

        if (rc == MAKERESULT(1, 117)) { /* TimedOut */
            continue;
        }
        if (rc == MAKERESULT(1, 123)) { /* SessionClosed */
            if (idx >= 1 && idx < count) {
                svcCloseHandle(handles[idx]);
                handles[idx] = handles[count - 1];
                count--;
            }
            continue;
        }
        if (R_FAILED(rc) || idx < 0 || idx >= count) {
            continue;
        }

        if (idx == 0) {
            Handle sess = INVALID_HANDLE;
            Result rc_acc = svcAcceptSession(&sess, port);
            dbg("[nx2_loader] dyn accept rc=0x%x sess=0x%x count=%d\n", rc_acc, sess, count);
            if (R_SUCCEEDED(rc_acc)) {
                if (count < 16) {
                    handles[count++] = sess;
                } else {
                    svcCloseHandle(sess);
                }
            }
            continue;
        }

        HipcParsedRequest req = hipcParseRequest(tls);
        u32 type = req.meta.type;
        if (type == 4U || type == 6U) {
            dbg("[nx2_loader] dyn dispatch idx=%d type=%u ndw=%u\n", idx, type, req.meta.num_data_words);
        }
        if (type == 2U) { /* Close */
            dbg("[nx2_loader] dyn close idx=%d\n", idx);
            memset(tls, 0, 0x40);
            hipcMakeRequestInline(tls, .type = 0, .num_data_words = 0);
            reply_target = handles[idx];
            continue;
        }
        if ((type == 4U || type == 6U) && req.data.data_words) {
            CmifInHeader *sfci = (CmifInHeader *)cmifGetAlignedDataStart(req.data.data_words, tls);
            u32 cmd_id = (sfci && sfci->magic == CMIF_IN_HEADER_MAGIC) ? sfci->command_id : 0xFFFFFFFFU;
            const u8 *raw = sfci ? (const u8 *)(sfci + 1) : NULL;
            uintptr_t end_p = (uintptr_t)(req.data.data_words + req.meta.num_data_words);
            u32 raw_bytes = (raw && (uintptr_t)raw < end_p) ? (u32)(end_p - (uintptr_t)raw) : 0U;

            if (cmd_id == 0U && raw_bytes >= sizeof(u64)) {
                u64 tid = 0ULL;
                memcpy(&tid, raw, sizeof(tid));
                bool spawn_host = (tid == 0x0400000000001000ULL && g_has_lca1);
                u64 eff_tid = (tid == 0x0400000000001000ULL && g_sys_swap_tid != 0ULL) ? g_sys_swap_tid : tid;
                int found_idx = -1;
                for (int i = 0; i < NX2_SYSMODULE_COUNT; i++) {
                    if (g_nx2_sysmodules[i].program_id == eff_tid) {
                        found_idx = i;
                        break;
                    }
                }
                if (found_idx < 0) {
                    dbg("[nx2_loader] dyn_create(tid=0x%016llx) -> not found\n",
                        (unsigned long long)tid);
#ifdef NX2_FS_AUDIT
                    dbg("[ldraudit] #%u t=%llu evt=dyn_create_miss tid=%016llx\n",
                        LDRSEQ(), (unsigned long long)ldr_tick(), (unsigned long long)tid);
#endif
                    ldr_reply_simple(tls, MAKERESULT(15, 1), 0U, NULL);
                } else if (g_procs[found_idx] != INVALID_HANDLE && g_pids[found_idx] != 0ULL) {
                    u32 words[2];
                    memcpy(words, &g_pids[found_idx], sizeof(words));
                    ldr_reply_simple(tls, 0, 2U, words);
                } else if (g_nx2_sysmodules[found_idx].autostart) {
                    ldr_reply_simple(tls, MAKERESULT(15, 1), 0U, NULL);
                } else {
                    const Nx2SysmoduleDesc *d = &g_nx2_sysmodules[found_idx];
                    Handle proc_h = INVALID_HANDLE;
                    u64 pid = 0ULL;
                    Result rc_cr = spawn_host
                        ? create_nx2_host_nro_suspended(d, g_reslim_h, &proc_h, &pid)
                        : create_nx2_sysmodule_suspended(d, g_reslim_h, &proc_h, &pid);
                    dbg("[nx2_loader] dyn_create(%s tid=0x%016llx) -> rc=0x%x pid=%llu\n",
                        spawn_host ? "applet_host" : d->name,
                        (unsigned long long)eff_tid, rc_cr, (unsigned long long)pid);
                    if (R_SUCCEEDED(rc_cr)) {
                        g_procs[found_idx] = proc_h;
                        g_pids[found_idx] = pid;
                        if (tid != 0x0400000000001000ULL && tid != 0x040000000000100cULL) {
                            g_last_dyn_applet_idx = found_idx;
                        }
                        for (int p = 0; p < 8; p++) {
                            if (!pending[p].used) {
                                pending[p].used = true;
                                pending[p].is_nro = spawn_host;
                                pending[p].sys_idx = found_idx;
                                pending[p].proc_h = proc_h;
                                pending[p].ready_tick = armGetSystemTick() + delay_ticks;
                                break;
                            }
                        }
                        u32 words[2];
                        memcpy(words, &pid, sizeof(words));
                        ldr_reply_simple(tls, 0, 2U, words);
                    } else {
                        ldr_reply_simple(tls, rc_cr, 0U, NULL);
                    }
                }
            } else if (cmd_id == 2U && req.meta.num_recv_buffers >= 1U && req.data.recv_buffers) {
                const HipcBufferDescriptor *bd = &req.data.recv_buffers[0];
                uintptr_t dst_va = ((uintptr_t)bd->address_high << 36)
                                 | ((uintptr_t)bd->address_mid << 32)
                                 | (uintptr_t)bd->address_low;
                size_t dst_sz = ((size_t)bd->size_high << 32) | (size_t)bd->size_low;
                if (dst_va && dst_sz >= sizeof(g_harness_spec) && g_has_lca1) {
                    memcpy((void *)dst_va, &g_harness_spec, sizeof(g_harness_spec));
                    ldr_reply_simple(tls, 0, 0U, NULL);
                } else {
                    ldr_reply_simple(tls, MAKERESULT(15, 2), 0U, NULL);
                }
            } else if (cmd_id == 3U) {
                static u32 s_dump_cnt = 0U;
                s_dump_cnt++;
                if (g_last_dyn_applet_idx >= 0) {
                    const Nx2SysmoduleDesc *d = &g_nx2_sysmodules[g_last_dyn_applet_idx];
                    dump_process_threads(d->name, g_pids[g_last_dyn_applet_idx], d->code_address);
                }
                /* Also capture Overlay, imf, adraw and am backtraces on selected dumps. */
                if (s_dump_cnt == 1U || s_dump_cnt == 2U || s_dump_cnt == 3U ||
                    s_dump_cnt == 4U || s_dump_cnt == 6U || s_dump_cnt == 10U) {
                    for (int i = 0; i < NX2_SYSMODULE_COUNT; i++) {
                        if (g_pids[i] != 0ULL &&
                            (strcmp(g_nx2_sysmodules[i].name, "Overlay") == 0 ||
                             strcmp(g_nx2_sysmodules[i].name, "imf") == 0 ||
                             strcmp(g_nx2_sysmodules[i].name, "adraw") == 0 ||
                             strcmp(g_nx2_sysmodules[i].name, "am") == 0)) {
                            dump_process_threads(g_nx2_sysmodules[i].name, g_pids[i],
                                                 g_nx2_sysmodules[i].code_address);
                        }
                    }
                }
                ldr_reply_simple(tls, 0, 0U, NULL);
            } else {
                ldr_reply_simple(tls, MAKERESULT(10, 1), 0U, NULL);
            }
            reply_target = handles[idx];
            continue;
        }

        ldr_reply_simple(tls, MAKERESULT(10, 1), 0U, NULL);
        reply_target = handles[idx];
    }
}

static Thread g_worker_ths[48];
static int    g_worker_th_idx = 0;

static Result run_worker_timeout(ThreadFunc entry, void *arg, s32 core_id, u64 timeout_ns) {
    if (g_worker_th_idx >= 48) return MAKERESULT(1, 9);
    Thread *th = &g_worker_ths[g_worker_th_idx++];
    memset(th, 0, sizeof(*th));
    Result rc = threadCreate(th, entry, arg, NULL, 0x4000, 0x2C, core_id);
    if (R_FAILED(rc)) return rc;
    rc = threadStart(th);
    if (R_FAILED(rc)) {
        threadClose(th);
        return rc;
    }
    Result rc_wait = svcWaitSynchronizationSingle(th->handle, timeout_ns);
    if (R_SUCCEEDED(rc_wait)) {
        threadWaitForExit(th);
        threadClose(th);
    }
    return rc_wait;
}

static Result run_worker(ThreadFunc entry, void *arg, s32 core_id) {
    return run_worker_timeout(entry, arg, core_id, 20000000000ULL);
}

/* -------------------------------------------------------------------------- */
/* NRO userland process: spawn + cross-process fs verify                       */
/* -------------------------------------------------------------------------- */
#define NX2_PAGE_RUP(x) ((((u64)(x)) + 0xFFFULL) & ~0xFFFULL)

#ifdef NX2_LOADER_RUN_SELFTESTS
static Result spawn_nx2_nro(Handle reslim_h, Handle *out_proc, u64 *out_pid) {
    *out_proc = INVALID_HANDLE;
    *out_pid = 0;

    const ExefsPackEntry *found = NULL;
    if (g_exefs_va == 0ULL) {
        dbg("[nx2_loader] nro spawn: exefs_pack not mapped!\n");
        return MAKERESULT(1, 2);
    }
    for (u32 i = 0; i < g_exefs_hdr.count; i++) {
        if (g_exefs_hdr.entries[i].program_id == NX2_NRO_PROGRAM_ID) {
            found = &g_exefs_hdr.entries[i];
            break;
        }
    }
    if (!found) {
        dbg("[nx2_loader] nro spawn: pack entry 0x%llx missing\n",
            (unsigned long long)NX2_NRO_PROGRAM_ID);
        return MAKERESULT(1, 2);
    }

    NroHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    /* libnx NroHeader starts at file offset 0x10 (after NroStart 'b +0x80'). */
    copy_from_io((u8 *)&hdr, (const volatile u8 *)(uintptr_t)(g_exefs_va + found->offset + 0x10),
                 sizeof(hdr));
    if (hdr.magic != NRO_MAGIC || hdr.size == 0 || found->size < hdr.size) {
        dbg("[nx2_loader] nro spawn: bad NRO header magic=0x%x size=%u pack_size=%llu\n",
            hdr.magic, hdr.size, (unsigned long long)found->size);
        return MAKERESULT(1, 3);
    }
    const u32 text_off = hdr.segments[0].file_off, text_sz = hdr.segments[0].size;
    const u32 ro_off   = hdr.segments[1].file_off, ro_sz   = hdr.segments[1].size;
    const u32 data_off = hdr.segments[2].file_off;
    u64 total = (u64)hdr.size + (u64)hdr.bss_size;
    u64 code_num_pages = NX2_PAGE_RUP(total) / 0x1000ULL;

    CreateProcessParameter param;
    memset(&param, 0, sizeof(param));
    memcpy(param.name, "nro.test", 8);
    param.version = 0;
    param.program_id = NX2_NRO_PROGRAM_ID;
    param.code_address = NX2_NRO_CODE_ADDR;
    param.code_num_pages = (s32)code_num_pages;
    /* 64Bit (1) | AddressSpace64Bit39 (6) | EnableAslr (0x20) | PoolPartitionSystem (0x100) */
    param.flags = 0x127U;
    param.reslimit = reslim_h;
    param.system_resource_num_pages = 0;

    Handle proc_h = INVALID_HANDLE;
    Result rc_cp = svcCreateProcess(&proc_h, &param, g_nro_kac,
                                    (u32)(sizeof(g_nro_kac) / sizeof(g_nro_kac[0])));
    u64 pid = 0;
    Result rc_pid = R_SUCCEEDED(rc_cp) ? svcGetProcessId(&pid, proc_h) : rc_cp;
    if (R_FAILED(rc_cp) || R_FAILED(rc_pid)) {
        dbg("[nx2_loader] nro spawn: CreateProcess=0x%x GetPid=0x%x\n", rc_cp, rc_pid);
        if (proc_h != INVALID_HANDLE) svcCloseHandle(proc_h);
        return R_FAILED(rc_cp) ? rc_cp : rc_pid;
    }

    Result rc_reg = smManagerTipcRegisterProcess(pid, g_nro_sac, sizeof(g_nro_sac),
                                                 g_nro_sac, sizeof(g_nro_sac));
    if (R_FAILED(rc_reg)) {
        dbg("[nx2_loader] nro spawn: RegisterProcess(pid=%llu) rc=0x%x\n",
            (unsigned long long)pid, rc_reg);
        svcCloseHandle(proc_h);
        return rc_reg;
    }

    virtmemLock();
    void *map_va = virtmemFindAslr(code_num_pages * 0x1000ULL, 0x1000);
    Result rc_map = map_va ? svcMapProcessMemory(map_va, proc_h, NX2_NRO_CODE_ADDR,
                                                 code_num_pages * 0x1000ULL)
                           : MAKERESULT(1, 1);
    virtmemUnlock();
    if (R_FAILED(rc_map)) {
        dbg("[nx2_loader] nro spawn: MapProcessMemory rc=0x%x\n", rc_map);
        svcCloseHandle(proc_h);
        return rc_map;
    }

    copy_from_io((u8 *)map_va, (const volatile u8 *)(uintptr_t)(g_exefs_va + found->offset),
                 (size_t)hdr.size);
    if (total > hdr.size) {
        memset((u8 *)map_va + hdr.size, 0, (size_t)(total - hdr.size));
    }
    armDCacheFlush(map_va, code_num_pages * 0x1000ULL);
    svcUnmapProcessMemory(map_va, proc_h, NX2_NRO_CODE_ADDR, code_num_pages * 0x1000ULL);

    /* Switch 2 NRO: entry = code_address + 0 (first word is 'b +0x80' over the
     * 0x80-byte header). text RX / ro R / data+bss RW, page-rounded sizes. */
    Result rc_p1 = svcSetProcessMemoryPermission(proc_h, NX2_NRO_CODE_ADDR + text_off,
                                                 NX2_PAGE_RUP(text_sz), Perm_Rx);
    Result rc_p2 = svcSetProcessMemoryPermission(proc_h, NX2_NRO_CODE_ADDR + ro_off,
                                                 NX2_PAGE_RUP(ro_sz), Perm_R);
    Result rc_p3 = svcSetProcessMemoryPermission(proc_h, NX2_NRO_CODE_ADDR + data_off,
                                                 NX2_PAGE_RUP(total - data_off), Perm_Rw);
    if (R_FAILED(rc_p1) || R_FAILED(rc_p2) || R_FAILED(rc_p3)) {
        dbg("[nx2_loader] nro spawn: perms rx=0x%x r=0x%x rw=0x%x\n", rc_p1, rc_p2, rc_p3);
        svcCloseHandle(proc_h);
        return R_FAILED(rc_p1) ? rc_p1 : (R_FAILED(rc_p2) ? rc_p2 : rc_p3);
    }

    Result rc_sp = svcStartProcess(proc_h, NX2_NRO_PRIO, NX2_NRO_CORE, NX2_NRO_STACK);
    dbg("[nx2_loader] nro spawn: pid=%llu cp=0x%x reg=0x%x start(prio=%d core=%d)=0x%x "
        "(nro size=%u bss=%u pages=%llu entry=0x%llx)\n",
        (unsigned long long)pid, rc_cp, rc_reg, NX2_NRO_PRIO, NX2_NRO_CORE, rc_sp,
        hdr.size, hdr.bss_size, (unsigned long long)code_num_pages,
        (unsigned long long)NX2_NRO_CODE_ADDR);
    if (R_FAILED(rc_sp)) {
        svcCloseHandle(proc_h);
        return rc_sp;
    }

    *out_proc = proc_h;
    *out_pid = pid;
    return 0;
}
#endif

__attribute__((unused)) static u64 strip_pac(u64 addr) {
    return addr & 0x0000FFFFFFFFFFFFULL;
}

__attribute__((unused)) static void dump_process_threads(const char *name, u64 pid, u64 code_base) {
    if (pid == 0ULL) return;
    Handle dbg_h = INVALID_HANDLE;
    Result rc = 0;
    for (int attempt = 0; attempt < 20; attempt++) {
        rc = svcDebugActiveProcess(&dbg_h, pid);
        if (R_SUCCEEDED(rc) || R_DESCRIPTION(rc) != 122U) break;
        svcSleepThread(2000000ULL);
    }
    if (R_FAILED(rc)) {
        dbg("[nx2_loader] dbg(%s pid=%llu): DebugActiveProcess rc=0x%x\n",
            name, (unsigned long long)pid, rc);
        return;
    }
    Result rc_brk = svcBreakDebugProcess(dbg_h);
    s32 dummy_idx = 0;
    svcWaitSynchronization(&dummy_idx, &dbg_h, 1, 100000000ULL);
    DebugEventInfo ev;
    for (int i = 0; i < 64; i++) {
        if (R_FAILED(svcGetDebugEvent(&ev, dbg_h))) break;
        if (ev.type == DebugEventType_Exception && ev.info.exception.type != DebugException_DebuggerBreak) {
            u64 eaddr = (u64)(uintptr_t)ev.info.exception.address;
            bool is_fault = (ev.info.exception.type == DebugException_DataAbort ||
                             ev.info.exception.type == DebugException_AlignmentFault);
            u64 disp = (!is_fault && eaddr >= code_base && eaddr < code_base + 0x2000000ULL)
                ? (eaddr - code_base) : eaddr;
            dbg("[nx2_loader]   EXC(%s) tid=%llu type=%u addr=0x%llx raw=0x%llx\n",
                name, (unsigned long long)ev.thread_id, ev.info.exception.type,
                (unsigned long long)disp, (unsigned long long)ev.info.exception.specific.raw);
        }
    }
    u64 tids[64];
    s32 n_tids = 0;
    Result rc_tl = svcGetThreadList(&n_tids, tids, 64, dbg_h);
    dbg("[nx2_loader] dbg(%s pid=%llu): brk=0x%x threads=%d (rc=0x%x) base=0x%llx\n",
        name, (unsigned long long)pid, rc_brk, n_tids, rc_tl, (unsigned long long)code_base);
    if (strcmp(name, "Overlay") == 0) {
        u32 f58 = 0xDEADBEEFU, f5c = 0xDEADBEEFU;
        u8 dd8 = 0xFFU;
        u64 vis_ptr = 0ULL;
        u32 vis_st = 0xDEADBEEFU;
        u8 vis_40 = 0xFFU, vis_80 = 0xFFU;
        svcReadDebugProcessMemory(&f58, dbg_h, code_base + 0x1180f58ULL, sizeof(f58));
        svcReadDebugProcessMemory(&f5c, dbg_h, code_base + 0x1180f5cULL, sizeof(f5c));
        svcReadDebugProcessMemory(&dd8, dbg_h, code_base + 0x1180dd8ULL, sizeof(dd8));
        svcReadDebugProcessMemory(&vis_ptr, dbg_h, code_base + 0x1186bf8ULL, sizeof(vis_ptr));
        if (vis_ptr >= 0x10000ULL) {
            svcReadDebugProcessMemory(&vis_st, dbg_h, vis_ptr, sizeof(vis_st));
            svcReadDebugProcessMemory(&vis_40, dbg_h, vis_ptr + 40ULL, sizeof(vis_40));
            svcReadDebugProcessMemory(&vis_80, dbg_h, vis_ptr + 80ULL, sizeof(vis_80));
        }
        dbg("[nx2_loader]   OVL_FLAGS f58=0x%x f5c=0x%x dd8=%u vis_ptr=0x%llx st=%u req=%u b80=%u\n",
            f58, f5c, (unsigned)dd8, (unsigned long long)vis_ptr, vis_st, (unsigned)vis_40, (unsigned)vis_80);

        /* Diagnostic readout for Overlay IFocusableLayer and SwkbdModeless state */
        u8 cf0 = 0xFFU;
        u64 layers_ptr = 0ULL;
        u32 slot = 0xDEADBEEFU, slot_prev = 0xDEADBEEFU;
        u8 dirty = 0xFFU;
        u8 vis13[13];
        u8 req19[38];
        memset(vis13, 0, sizeof(vis13));
        memset(req19, 0, sizeof(req19));
        svcReadDebugProcessMemory(&cf0, dbg_h, code_base + 0x1180cf0ULL, sizeof(cf0));
        svcReadDebugProcessMemory(&layers_ptr, dbg_h, code_base + 0x11816a0ULL, sizeof(layers_ptr));
        svcReadDebugProcessMemory(&slot, dbg_h, code_base + 0x1180128ULL, sizeof(slot));
        svcReadDebugProcessMemory(&slot_prev, dbg_h, code_base + 0x118012cULL, sizeof(slot_prev));
        svcReadDebugProcessMemory(&dirty, dbg_h, code_base + 0x1180130ULL, sizeof(dirty));
        svcReadDebugProcessMemory(vis13, dbg_h, code_base + 0x1180f88ULL, sizeof(vis13));
        svcReadDebugProcessMemory(req19, dbg_h, code_base + 0x102fc18ULL, sizeof(req19));
        u32 req_mask = 0U, req_mask_b = 0U;
        for (u32 k = 0U; k < 19U; k++) {
            if (req19[k * 2U] != 0U) req_mask |= (1U << k);
            if (req19[k * 2U + 1U] != 0U) req_mask_b |= (1U << k);
        }
        dbg("[nx2_loader]   OVL_LAYERS cf0=%u layers=0x%llx slot=%u prev=%u dirty=%u vis13=%u%u%u%u%u%u%u%u%u%u%u%u%u req_m=0x%x/0x%x\n",
            (unsigned)cf0, (unsigned long long)layers_ptr, slot, slot_prev, (unsigned)dirty,
            (unsigned)vis13[0], (unsigned)vis13[1], (unsigned)vis13[2], (unsigned)vis13[3],
            (unsigned)vis13[4], (unsigned)vis13[5], (unsigned)vis13[6], (unsigned)vis13[7],
            (unsigned)vis13[8], (unsigned)vis13[9], (unsigned)vis13[10], (unsigned)vis13[11],
            (unsigned)vis13[12], req_mask, req_mask_b);

        u64 p72 = 0ULL;
        u8 b188 = 0xFFU, b50 = 0xFFU;
        u32 w0 = 0xDEADBEEFU;
        svcReadDebugProcessMemory(&p72, dbg_h, code_base + 0x1180048ULL, sizeof(p72));
        if (p72 >= 0x10000ULL) {
            svcReadDebugProcessMemory(&w0, dbg_h, p72, sizeof(w0));
            svcReadDebugProcessMemory(&b50, dbg_h, p72 + 50ULL, sizeof(b50));
            svcReadDebugProcessMemory(&b188, dbg_h, p72 + 188ULL, sizeof(b188));
        }
        u64 pf58 = 0ULL;
        u32 w204 = 0xDEADBEEFU;
        u8 b208 = 0xFFU;
        svcReadDebugProcessMemory(&pf58, dbg_h, code_base + 0x117ff58ULL, sizeof(pf58));
        if (pf58 >= 0x10000ULL) {
            svcReadDebugProcessMemory(&w204, dbg_h, pf58 + 204ULL, sizeof(w204));
            svcReadDebugProcessMemory(&b208, dbg_h, pf58 + 208ULL, sizeof(b208));
        }
        dbg("[nx2_loader]   OVL_SWKBD p72=0x%llx(w0=%u b50=%u b188=%u) pf58=0x%llx(w204=%u b208=%u)\n",
            (unsigned long long)p72, w0, (unsigned)b50, (unsigned)b188,
            (unsigned long long)pf58, w204, (unsigned)b208);

        u64 p_7d0 = 0ULL;
        u32 starter_st = 0xFFFFFFFFU;
        u8 b_fee8 = 0xFFU;
        svcReadDebugProcessMemory(&p_7d0, dbg_h, code_base + 0x11807d0ULL, sizeof(p_7d0));
        if (p_7d0 >= 0x10000ULL) {
            svcReadDebugProcessMemory(&starter_st, dbg_h, p_7d0, sizeof(starter_st));
        }
        svcReadDebugProcessMemory(&b_fee8, dbg_h, code_base + 0x102fee8ULL, sizeof(b_fee8));
        dbg("[nx2_loader]   OVL_STARTER p7d0=0x%llx st=%u fee8=%u\n",
            (unsigned long long)p_7d0, starter_st, (unsigned)b_fee8);
    }
    if (R_SUCCEEDED(rc_tl)) {
        for (s32 i = 0; i < n_tids && i < 64; i++) {
            ThreadContext ctx;
            memset(&ctx, 0, sizeof(ctx));
            Result rc_ctx = svcGetDebugThreadContext(&ctx, dbg_h, tids[i], RegisterGroup_CpuAll);
            if (R_SUCCEEDED(rc_ctx)) {
                u64 pc = strip_pac(ctx.pc.x);
                u64 lr = strip_pac(ctx.lr);
                u64 pc_off = (pc >= code_base && pc < code_base + 0x2000000ULL) ? (pc - code_base) : pc;
                u64 lr_off = (lr >= code_base && lr < code_base + 0x2000000ULL) ? (lr - code_base) : lr;
                u64 bt[8] = {0, 0, 0, 0, 0, 0, 0, 0};
                u64 fp = ctx.fp;
                for (int f = 0; f < 8 && fp >= 0x10000ULL && (fp & 7ULL) == 0ULL; f++) {
                    u64 frame[2] = {0, 0};
                    if (R_FAILED(svcReadDebugProcessMemory(frame, dbg_h, fp, sizeof(frame)))) break;
                    u64 flr = strip_pac(frame[1]);
                    bt[f] = (flr >= code_base && flr < code_base + 0x2000000ULL) ? (flr - code_base) : flr;
                    if (frame[0] <= fp || frame[0] - fp > 0x100000ULL) break;
                    fp = frame[0];
                }
                dbg("[nx2_loader]   tid=%llu pc=+0x%llx lr=+0x%llx bt=[+0x%llx,+0x%llx,+0x%llx,+0x%llx,+0x%llx,+0x%llx,+0x%llx,+0x%llx] x0=0x%llx x1=0x%llx\n",
                    (unsigned long long)tids[i],
                    (unsigned long long)pc_off,
                    (unsigned long long)lr_off,
                    (unsigned long long)bt[0], (unsigned long long)bt[1],
                    (unsigned long long)bt[2], (unsigned long long)bt[3],
                    (unsigned long long)bt[4], (unsigned long long)bt[5],
                    (unsigned long long)bt[6], (unsigned long long)bt[7],
                    (unsigned long long)ctx.cpu_gprs[0].x,
                    (unsigned long long)ctx.cpu_gprs[1].x);
            } else {
                dbg("[nx2_loader]   tid=%llu GetCtx rc=0x%x\n", (unsigned long long)tids[i], rc_ctx);
            }
        }
    }
    /* ContinueFlag_ExceptionHandled (1) | ContinueFlag_ContinueAll (4) = 5 */
    svcContinueDebugEvent(dbg_h, 5U, NULL, 0);
    svcCloseHandle(dbg_h);
}

#ifdef NX2_LOADER_RUN_SELFTESTS
typedef struct {
    Result rc_fs;
    Result rc_open;
    Result rc_read;
    u64    read_n;
    char   content[32];
    int    pass;
} NroTestResult;

/* Verify the file the NRO wrote (SD RamFs is shared fs_nx2 state): open the
 * loader's own fsp-srv session and read /nro-test.txt back. */
static void nro_fs_verify_worker(void *arg) {
    NroTestResult *res = (NroTestResult *)arg;
    res->rc_fs = res->rc_open = res->rc_read = MAKERESULT(0xFE, 1);
    res->read_n = 0;
    res->content[0] = '\0';
    res->pass = 0;
    svcSleepThread(3000000000ULL);

    Service fsp = {0}, sd = {0}, file = {0};
    res->rc_fs = smGetService(&fsp, "fsp-srv");
    if (R_FAILED(res->rc_fs)) return;

    char path[0x300];
    memset(path, 0, sizeof(path));
    strcpy(path, "/nro-test.txt");

    /* fsp-srv 18 = OpenSdCardFileSystem (no in-raw, out object handle). */
    res->rc_open = serviceDispatch(&fsp, 18, .out_num_objects = 1, .out_objects = &sd);
    if (R_FAILED(res->rc_open)) goto out;

    /* IFileSystem 8 = OpenFile(path static buffer idx 0, mode u32 raw).
     * The NRO may still be booting: poll until the file exists (0x202 retry). */
    struct { u32 mode; } open_in = { 1U /* Read */ };
    for (int tries = 0; tries < 60; tries++) {
        res->rc_open = serviceDispatchIn(&sd, 8, open_in,
            .buffer_attrs = { SfBufferAttr_HipcPointer | SfBufferAttr_In },
            .buffers = { { path, sizeof(path) } },
            .out_num_objects = 1,
            .out_objects = &file);
        if (R_SUCCEEDED(res->rc_open) || res->rc_open != MAKERESULT(2, 1)) break;
        svcSleepThread(500000000ULL);
    }
    if (R_FAILED(res->rc_open)) goto out;

    /* IFile 0 = Read(option@0, offset@8, read_size@16, out buffer, out u64 n).
     * Retry briefly until nro.test completes its fsFileWrite after CreateFile. */
    struct { u32 option; u32 pad; s64 offset; s64 read_size; } rin = { 0, 0, 0, 31 };
    for (int tries = 0; tries < 20; tries++) {
        memset(res->content, 0, sizeof(res->content));
        res->read_n = 0;
        res->rc_read = serviceDispatchInOut(&file, 0, rin, res->read_n,
            .buffer_attrs = { SfBufferAttr_HipcMapAlias | SfBufferAttr_Out },
            .buffers = { { res->content, 31 } });
        if (R_SUCCEEDED(res->rc_read) && strncmp(res->content, "hello", 5) == 0) break;
        svcSleepThread(200000000ULL);
    }

out:
    serviceClose(&file);
    serviceClose(&sd);
    serviceClose(&fsp);
}

/* -------------------------------------------------------------------------- */
/* Worker 1: psc:m + time:su live IPC against real Switch 2 psc               */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_pscm;
    Result rc_pmod;
    Result rc_time_get;
    Result rc_steady;
    Result rc_tp;
    s64    time_point;
} PscTimeResult;

static void psc_time_test_worker(void *arg) {
    PscTimeResult *res = (PscTimeResult *)arg;
    res->rc_pscm     = MAKERESULT(0xFE, 1);
    res->rc_pmod     = MAKERESULT(0xFE, 2);
    res->rc_time_get = MAKERESULT(0xFE, 3);
    res->rc_steady   = MAKERESULT(0xFE, 4);
    res->rc_tp       = MAKERESULT(0xFE, 5);
    res->time_point  = 0;

    res->rc_pscm = pscmInitialize();
    if (R_SUCCEEDED(res->rc_pscm)) {
        PscPmModule mod = {0};
        res->rc_pmod = pscmGetPmModule(&mod, PscPmModuleId_Bcat, NULL, 0, false);
        if (R_SUCCEEDED(res->rc_pmod)) {
            eventClose(&mod.event);
            serviceClose(&mod.srv);
        }
        pscmExit();
    }

    Service time_srv = {0}, steady_srv = {0};
    res->rc_time_get = smGetService(&time_srv, "time:su");
    if (R_SUCCEEDED(res->rc_time_get)) {
        res->rc_steady = serviceDispatch(&time_srv, 1,
            .out_num_objects = 1,
            .out_objects = &steady_srv);
        if (R_SUCCEEDED(res->rc_steady)) {
            TimeSteadyClockTimePoint tp = {0};
            res->rc_tp = serviceDispatchOut(&steady_srv, 0, tp);
            res->time_point = tp.time_point;
            serviceClose(&steady_srv);
        }
        serviceClose(&time_srv);
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 2: lm live IPC against real Switch 2 LogManager.Prod                */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_get;
    Result rc_open;
    Result rc_dest;
    Result rc_log;
} LmClientResult;

static void lm_test_worker(void *arg) {
    LmClientResult *res = (LmClientResult *)arg;
    res->rc_get  = MAKERESULT(0xFE, 1);
    res->rc_open = MAKERESULT(0xFE, 2);
    res->rc_dest = MAKERESULT(0xFE, 3);
    res->rc_log  = MAKERESULT(0xFE, 4);

    Service lm_srv = {0};
    res->rc_get = smGetService(&lm_srv, "lm");
    if (R_FAILED(res->rc_get)) {
        return;
    }

    Service logger_srv = {0};
    u64 pid_placeholder = 0;
    res->rc_open = serviceDispatchIn(&lm_srv, 0, pid_placeholder,
        .in_send_pid = true,
        .out_num_objects = 1,
        .out_objects = &logger_srv,
    );

    if (R_SUCCEEDED(res->rc_open)) {
        u32 dest = 1; /* TargetManager */
        res->rc_dest = serviceDispatchIn(&logger_srv, 1, dest);

        struct {
            LmPacketHeader hdr;
            char text[24];
        } __attribute__((aligned(8))) pkt;
        memset(&pkt, 0, sizeof(pkt));
        pkt.hdr.flags = 0x7;
        pkt.hdr.severity = 1;
        pkt.hdr.payload_size = sizeof(pkt.text);
        memcpy(pkt.text, "hello from nx2 trio!", 20);

        res->rc_log = serviceDispatch(&logger_srv, 0,
            .buffer_attrs = { SfBufferAttr_In | SfBufferAttr_HipcAutoSelect },
            .buffers = { { &pkt, sizeof(pkt) } },
        );
        serviceClose(&logger_srv);
    }

    serviceClose(&lm_srv);
}

/* -------------------------------------------------------------------------- */
/* Worker 3: caps:dc live JPEG decode against real Switch 2 jpegdec           */
/* -------------------------------------------------------------------------- */
static u8 g_out_rgba[NX2_TEST_JPEG_W * NX2_TEST_JPEG_H * 4] __attribute__((aligned(0x1000)));

typedef struct {
    Result rc_init;
    Result rc_dec;
    u32    pixels_ok;
    u8     px[4][4];
} JpegDecResult;

static void copy_pixel(u8 dst[4], u32 x, u32 y) {
    const u8 *src = &g_out_rgba[(y * NX2_TEST_JPEG_W + x) * 4U];
    memcpy(dst, src, 4);
}

static void jpegdec_test_worker(void *arg) {
    JpegDecResult *res = (JpegDecResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_init = MAKERESULT(0xFE, 1);
    res->rc_dec  = MAKERESULT(0xFE, 2);

    memset(g_out_rgba, 0xAA, sizeof(g_out_rgba));
    res->rc_init = capsdcInitialize();
    if (R_FAILED(res->rc_init)) {
        return;
    }

    CapsScreenShotDecodeOption opts = {0};
    res->rc_dec = capsdcDecodeJpeg(NX2_TEST_JPEG_W, NX2_TEST_JPEG_H, &opts,
                                   g_test_jpeg, sizeof(g_test_jpeg),
                                   g_out_rgba, sizeof(g_out_rgba));
    capsdcExit();

    copy_pixel(res->px[0], 8, 8);
    copy_pixel(res->px[1], 24, 8);
    copy_pixel(res->px[2], 8, 24);
    copy_pixel(res->px[3], 24, 24);

    if (R_SUCCEEDED(res->rc_dec)) {
        bool p0_red   = res->px[0][0] > 180 && res->px[0][1] < 80  && res->px[0][2] < 60;
        bool p1_green = res->px[1][0] < 80  && res->px[1][1] > 160 && res->px[1][2] < 80;
        bool p2_blue  = res->px[2][0] < 80  && res->px[2][1] < 100 && res->px[2][2] > 180;
        bool p3_white = res->px[3][0] > 200 && res->px[3][1] > 200 && res->px[3][2] > 200;
        res->pixels_ok = (p0_red && p1_green && p2_blue && p3_white) ? 1U : 0U;
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 4: gsv:m / gsv:sv / gsv:t live TIPC against real Switch 2 gsvm      */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_m;
    Result rc_sv;
    Result rc_t;
    Result rc_cmd0;
} GsvmResult;

static void gsvm_test_worker(void *arg) {
    GsvmResult *res = (GsvmResult *)arg;
    res->rc_m    = MAKERESULT(0xFE, 1);
    res->rc_sv   = MAKERESULT(0xFE, 2);
    res->rc_t    = MAKERESULT(0xFE, 3);
    res->rc_cmd0 = MAKERESULT(0xFE, 4);

    Service s_m = {0}, s_sv = {0}, s_t = {0};
    res->rc_m  = smGetService(&s_m, "gsv:m");
    res->rc_sv = smGetService(&s_sv, "gsv:sv");
    res->rc_t  = smGetService(&s_t, "gsv:t");

    if (R_SUCCEEDED(res->rc_m)) {
        TipcService ts;
        tipcCreate(&ts, s_m.session);
        res->rc_cmd0 = tipcDispatch(&ts, 0);
        serviceClose(&s_m);
    }
    if (R_SUCCEEDED(res->rc_sv)) {
        serviceClose(&s_sv);
    }
    if (R_SUCCEEDED(res->rc_t)) {
        serviceClose(&s_t);
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 5: set + set:sys live IPC against real Switch 2 settings            */
/* -------------------------------------------------------------------------- */
#endif
typedef struct {
    Result rc_set;
    Result rc_langs;
    s32    lang_cnt;
    u64    lang_code;
    Result rc_setsys;
    Result rc_fw;
    char   fw_str[0x18];
    Result rc_color;
    u32    color_id;
    Result rc_set_ils;
    Result rc_get_ils;
    u32    ils_flags;
    Result rc_set_lang;
    Result rc_set_reg;
    Result rc_set_nick;
    Result rc_set_lock;
    Result rc_set_eula;
    Result rc_get_eula;
    s32    eula_cnt;
    u32    eula_ver;
} SettingsResult;

static void settings_test_worker(void *arg) {
    SettingsResult *res = (SettingsResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_set    = MAKERESULT(0xFE, 1);
    res->rc_langs  = MAKERESULT(0xFE, 2);
    res->rc_setsys = MAKERESULT(0xFE, 3);
    res->rc_fw     = MAKERESULT(0xFE, 4);
    res->rc_color  = MAKERESULT(0xFE, 5);
    res->rc_set_ils  = MAKERESULT(0xFE, 6);
    res->rc_get_ils  = MAKERESULT(0xFE, 7);
    res->rc_set_lang = MAKERESULT(0xFE, 8);
    res->rc_set_reg  = MAKERESULT(0xFE, 9);
    res->rc_set_nick = MAKERESULT(0xFE, 10);
    res->rc_set_lock = MAKERESULT(0xFE, 11);
    res->rc_set_eula = MAKERESULT(0xFE, 12);
    res->rc_get_eula = MAKERESULT(0xFE, 13);

    u64 fr_lang = 0ULL;
    res->rc_set = setInitialize();
    if (R_SUCCEEDED(res->rc_set)) {
        u64 langs[32] = {0};
        res->rc_langs = setGetAvailableLanguageCodes(&res->lang_cnt, langs, 32);
        setGetLanguageCode(&res->lang_code);
        if (R_FAILED(setMakeLanguageCode(SetLanguage_FR, &fr_lang)) || fr_lang == 0ULL) {
            fr_lang = 0x0000000000007266ULL; /* "fr" */
        }
        setExit();
    }
    if (fr_lang == 0ULL) {
        fr_lang = 0x0000000000007266ULL; /* "fr" */
    }

    res->rc_setsys = setsysInitialize();
    if (R_SUCCEEDED(res->rc_setsys)) {
        SetSysFirmwareVersion fw = {0};
        res->rc_fw = setsysGetFirmwareVersion(&fw);
        memcpy(res->fw_str, fw.display_version, sizeof(res->fw_str));
        res->fw_str[sizeof(res->fw_str) - 1] = '\0';

        ColorSetId cid = ColorSetId_Light;
        res->rc_color = setsysGetColorSetId(&cid);
        res->color_id = (u32)cid;

        res->rc_set_lang = setsysSetLanguageCode(fr_lang);
        res->rc_set_reg = setsysSetRegionCode(SetRegion_EUR);

        SetSysDeviceNickName nick;
        memset(&nick, 0, sizeof(nick));
        memcpy(nick.nickname, "Switch 2", 8);
        res->rc_set_nick = setsysSetDeviceNickname(&nick);
        res->rc_set_lock = setsysSetLockScreenFlag(false);

        SetSysEulaVersion eula;
        memset(&eula, 0, sizeof(eula));
        eula.version = 0x00010000U; /* Major=1, Minor=0 (040000000000080c:/EUfr/Eula.msbt.zs) */
        eula.region_code = SetRegion_EUR;
        eula.clock_type = SetSysEulaVersionClockType_NetworkSystemClock;
        eula.network_clock_time = 1796083200ULL;
        eula.steady_clock_time.time_point = 1;
        res->rc_set_eula = setsysSetEulaVersions(&eula, 1);

        SetSysEulaVersion eula_chk;
        memset(&eula_chk, 0, sizeof(eula_chk));
        res->rc_get_eula = setsysGetEulaVersions(&res->eula_cnt, &eula_chk, 1);
        res->eula_ver = eula_chk.version;

        typedef struct {
            u32 flags;
            u32 pad;
            TimeSteadyClockTimePoint timestamp;
            u8  extra[0x10];
        } Nx2InitialLaunchSettings2;
        _Static_assert(sizeof(Nx2InitialLaunchSettings2) == 0x30, "Nx2InitialLaunchSettings2 must be 0x30");

        Nx2InitialLaunchSettings2 ils;
        memset(&ils, 0, sizeof(ils));
        ils.flags = 0x00010101U; /* InitialLaunchCompletionFlag | UserAdditionFlag | TimestampFlag */
        ils.timestamp.time_point = 1;
        res->rc_set_ils = serviceDispatchIn(setsysGetServiceSession(), 266, ils);

        Nx2InitialLaunchSettings2 ils_chk;
        memset(&ils_chk, 0, sizeof(ils_chk));
        res->rc_get_ils = serviceDispatchOut(setsysGetServiceSession(), 265, ils_chk);
        res->ils_flags = ils_chk.flags;
        setsysExit();
    }
}

typedef struct {
    u32 core;
} SmpProbeResult;

static void smp8_probe_worker(void *arg) {
    SmpProbeResult *res = (SmpProbeResult *)arg;
    res->core = svcGetCurrentProcessorNumber();
}

#ifdef NX2_LOADER_RUN_SELFTESTS
/* -------------------------------------------------------------------------- */
/* Worker 6: nsd:u + bsd:u live UDP loopback IPC against Switch 2 bsdsocket   */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result  rc_nsd;
    Result  rc_env;
    char    env[16];
    Result  rc_bsd_init;
    Result  bsd_res;
    int     bsd_err;
    int     fd;
    int     bind_rc;
    ssize_t send_rc;
    int     poll_rc;
    ssize_t recv_rc;
    u32     loopback_ok;
    char    rx_msg[32];
} BsdTestResult;

static void bsd_test_worker(void *arg) {
    BsdTestResult *res = (BsdTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_nsd      = MAKERESULT(0xFE, 1);
    res->rc_env      = MAKERESULT(0xFE, 2);
    res->rc_bsd_init = MAKERESULT(0xFE, 3);
    res->fd          = -1;
    res->bind_rc     = -1;
    res->send_rc     = -1;
    res->poll_rc     = -1;
    res->recv_rc     = -1;

    Service nsd_srv = {0};
    res->rc_nsd = smGetService(&nsd_srv, "nsd:u");
    if (R_SUCCEEDED(res->rc_nsd)) {
        char env_buf[0x10];
        memset(env_buf, 0, sizeof(env_buf));
        res->rc_env = serviceDispatch(&nsd_srv, 10,
            .buffer_attrs = { SfBufferAttr_Out | SfBufferAttr_HipcAutoSelect },
            .buffers = { { env_buf, sizeof(env_buf) } },
        );
        memcpy(res->env, env_buf, sizeof(res->env) - 1);
        res->env[sizeof(res->env) - 1] = '\0';
        serviceClose(&nsd_srv);
    }

    res->rc_bsd_init = bsdInitialize(bsdGetDefaultInitConfig(), 1, BsdServiceType_User);
    if (R_SUCCEEDED(res->rc_bsd_init)) {
        res->fd = bsdSocket(AF_INET, SOCK_DGRAM, 0);
        if (res->fd >= 0) {
            struct sockaddr_in addr;
            memset(&addr, 0, sizeof(addr));
            addr.sin_family = AF_INET;
            addr.sin_port = htons(12345);
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

            res->bind_rc = bsdBind(res->fd, (struct sockaddr *)&addr, sizeof(addr));
            if (res->bind_rc == 0) {
                static const char kMsg[] = "hello nx2 bsd!";
                res->send_rc = bsdSendTo(res->fd, kMsg, 14, 0,
                                         (struct sockaddr *)&addr, sizeof(addr));
                if (res->send_rc == 14) {
                    struct pollfd pfd = { .fd = res->fd, .events = POLLIN, .revents = 0 };
                    res->poll_rc = bsdPoll(&pfd, 1, 1000);
                    if (res->poll_rc > 0) {
                        struct sockaddr_in src;
                        socklen_t slen = sizeof(src);
                        memset(&src, 0, sizeof(src));
                        res->recv_rc = bsdRecvFrom(res->fd, res->rx_msg, sizeof(res->rx_msg) - 1, 0,
                                                   (struct sockaddr *)&src, &slen);
                        if (res->recv_rc > 0 && (size_t)res->recv_rc < sizeof(res->rx_msg)) {
                            res->rx_msg[res->recv_rc] = '\0';
                        }
                        if (res->recv_rc == 14 && memcmp(res->rx_msg, kMsg, 14) == 0) {
                            res->loopback_ok = 1U;
                        }
                    }
                }
            }
            if (res->loopback_ok == 0U) {
                res->bsd_res = g_bsdResult;
                res->bsd_err = g_bsdErrno;
            }
            bsdClose(res->fd);
        } else {
            res->bsd_res = g_bsdResult;
            res->bsd_err = g_bsdErrno;
        }
        bsdExit();
    } else {
        res->bsd_res = g_bsdResult;
        res->bsd_err = g_bsdErrno;
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 7: ngc:u live IPC against real Switch 2 ngc                         */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_get;
    Result rc_ver;
    u32    ver;
} NgcTestResult;

static void ngc_test_worker(void *arg) {
    NgcTestResult *res = (NgcTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_get = MAKERESULT(0xFE, 1);
    res->rc_ver = MAKERESULT(0xFE, 2);

    Service srv = {0};
    res->rc_get = smGetService(&srv, "ngc:u");
    if (R_SUCCEEDED(res->rc_get)) {
        res->rc_ver = serviceDispatchOut(&srv, 0, res->ver);
        serviceClose(&srv);
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 8: ldr:ro + ro:1 live IPC against real Switch 2 ro                  */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_ldr_ro;
    Result rc_ro1;
    Result rc_init;
} RoTestResult;

static void ro_test_worker(void *arg) {
    RoTestResult *res = (RoTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_ldr_ro = MAKERESULT(0xFE, 1);
    res->rc_ro1    = MAKERESULT(0xFE, 2);
    res->rc_init   = MAKERESULT(0xFE, 3);

    Service s_ro = {0}, s_ro1 = {0};
    res->rc_ldr_ro = smGetService(&s_ro, "ldr:ro");
    res->rc_ro1    = smGetService(&s_ro1, "ro:1");
    if (R_SUCCEEDED(res->rc_ldr_ro)) {
        u64 pid_placeholder = 0;
        res->rc_init = serviceDispatchIn(&s_ro, 4, pid_placeholder,
            .in_send_pid = true,
            .in_num_handles = 1,
            .in_handles = { CUR_PROCESS_HANDLE },
        );
        serviceClose(&s_ro);
    }
    if (R_SUCCEEDED(res->rc_ro1)) {
        serviceClose(&s_ro1);
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 9: time:u + arp:r + pl:u live IPC against real Switch 2 glue        */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result                     rc_time_init;
    Result                     rc_cur;
    u64                        ts;
    Result                     rc_tz_cnt;
    s32                        tz_cnt;
    Result                     rc_loc;
    TimeLocationName           loc;
    Result                     rc_cal;
    TimeCalendarTime           cal;
    TimeCalendarAdditionalInfo cal_info;
    Result                     rc_arp;
    Result                     rc_plu;
} GlueTestResult;

static void glue_test_worker(void *arg) {
    GlueTestResult *res = (GlueTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_time_init = MAKERESULT(0xFE, 1);
    res->rc_cur       = MAKERESULT(0xFE, 2);
    res->rc_tz_cnt    = MAKERESULT(0xFE, 3);
    res->rc_loc       = MAKERESULT(0xFE, 4);
    res->rc_cal       = MAKERESULT(0xFE, 5);
    res->rc_arp       = MAKERESULT(0xFE, 6);
    res->rc_plu       = MAKERESULT(0xFE, 7);

    res->rc_time_init = timeInitialize();
    if (R_SUCCEEDED(res->rc_time_init)) {
        res->rc_cur    = timeGetCurrentTime(TimeType_UserSystemClock, &res->ts);
        res->rc_tz_cnt = timeGetTotalLocationNameCount(&res->tz_cnt);
        res->rc_loc    = timeGetDeviceLocationName(&res->loc);
        res->loc.name[sizeof(res->loc.name) - 1] = '\0';
        res->rc_cal    = timeToCalendarTimeWithMyRule(res->ts, &res->cal, &res->cal_info);
        timeExit();
    }

    Service s_arp = {0}, s_plu = {0};
    res->rc_arp = smGetService(&s_arp, "arp:r");
    if (R_SUCCEEDED(res->rc_arp)) {
        serviceClose(&s_arp);
    }
    res->rc_plu = smGetService(&s_plu, "pl:u");
    if (R_SUCCEEDED(res->rc_plu)) {
        serviceClose(&s_plu);
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 10: erpt:c / erpt:r / sprof:sp live IPC against real Switch 2 erpt  */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_c;
    Result rc_r;
    Result rc_sprof;
} ErptTestResult;

static void erpt_test_worker(void *arg) {
    ErptTestResult *res = (ErptTestResult *)arg;
    res->rc_c     = MAKERESULT(0xFE, 1);
    res->rc_r     = MAKERESULT(0xFE, 2);
    res->rc_sprof = MAKERESULT(0xFE, 3);

    Service sc = {0}, sr = {0}, ss = {0};
    res->rc_c = smGetService(&sc, "erpt:c");
    if (R_SUCCEEDED(res->rc_c)) serviceClose(&sc);
    res->rc_r = smGetService(&sr, "erpt:r");
    if (R_SUCCEEDED(res->rc_r)) serviceClose(&sr);
    res->rc_sprof = smGetService(&ss, "sprof:sp");
    if (R_SUCCEEDED(res->rc_sprof)) serviceClose(&ss);
}

/* -------------------------------------------------------------------------- */
/* Worker 11: ssl live IPC against real Switch 2 ssl                          */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_init;
    Result rc_cert;
    u32    cert_sz;
    Result rc_ctx;
    Result rc_cnt;
    u32    ctx_cnt;
} SslTestResult;

static void ssl_test_worker(void *arg) {
    SslTestResult *res = (SslTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_init = MAKERESULT(0xFE, 1);
    res->rc_cert = MAKERESULT(0xFE, 2);
    res->rc_ctx  = MAKERESULT(0xFE, 3);
    res->rc_cnt  = MAKERESULT(0xFE, 4);

    res->rc_init = sslInitialize(1);
    if (R_SUCCEEDED(res->rc_init)) {
        u32 all_id = (u32)SslCaCertificateId_All;
        res->rc_cert = sslGetCertificateBufSize(&all_id, 1, &res->cert_sz);
        SslContext ctx = {0};
        res->rc_ctx = sslCreateContext(&ctx, SslVersion_Auto);
        if (R_SUCCEEDED(res->rc_ctx)) {
            res->rc_cnt = sslGetContextCount(&res->ctx_cnt);
            sslContextClose(&ctx);
        }
        sslExit();
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 12: es / ndrm:la / ndrm:lu live IPC against real Switch 2 es        */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_es;
    Result rc_ndrm_la;
    Result rc_ndrm_lu;
    Result rc_common;
    u32    common_cnt;
    Result rc_pers;
    u32    pers_cnt;
} EsTestResult;

static void es_test_worker(void *arg) {
    EsTestResult *res = (EsTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_es      = MAKERESULT(0xFE, 1);
    res->rc_ndrm_la = MAKERESULT(0xFE, 2);
    res->rc_ndrm_lu = MAKERESULT(0xFE, 3);
    res->rc_common  = MAKERESULT(0xFE, 4);
    res->rc_pers    = MAKERESULT(0xFE, 5);

    Service ses = {0}, sla = {0}, slu = {0};
    res->rc_es = smGetService(&ses, "es");
    if (R_SUCCEEDED(res->rc_es)) {
        res->rc_common = serviceDispatchOut(&ses, 9, res->common_cnt);
        res->rc_pers   = serviceDispatchOut(&ses, 10, res->pers_cnt);
        serviceClose(&ses);
    }
    res->rc_ndrm_la = smGetService(&sla, "ndrm:la");
    if (R_SUCCEEDED(res->rc_ndrm_la)) serviceClose(&sla);
    res->rc_ndrm_lu = smGetService(&slu, "ndrm:lu");
    if (R_SUCCEEDED(res->rc_ndrm_lu)) serviceClose(&slu);
}

/* -------------------------------------------------------------------------- */
/* Worker 13: pm:bm / pm:info / ncm / lr live IPC against pm_nx2              */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_bm;
    PmBootMode mode;
    Result rc_info;
    u64    es_pid;
    u64    es_tid;
    Result rc_ncm;
    s32    ncm_total;
    s32    ncm_written;
    Result rc_lr;
    char   lr_path[FS_MAX_PATH];
} PmNcmTestResult;

static void pm_ncm_test_worker(void *arg) {
    PmNcmTestResult *res = (PmNcmTestResult *)arg;
    u64 es_pid = res->es_pid;
    memset(res, 0, sizeof(*res));
    res->es_pid  = es_pid;
    res->rc_bm   = MAKERESULT(0xFE, 1);
    res->rc_info = MAKERESULT(0xFE, 2);
    res->rc_ncm  = MAKERESULT(0xFE, 3);
    res->rc_lr   = MAKERESULT(0xFE, 4);

    if (R_SUCCEEDED(pmbmInitialize())) {
        res->rc_bm = pmbmGetBootMode(&res->mode);
        pmbmExit();
    }
    if (R_SUCCEEDED(pminfoInitialize())) {
        res->rc_info = pminfoGetProgramId(&res->es_tid, res->es_pid);
        pminfoExit();
    }
    if (R_SUCCEEDED(ncmInitialize())) {
        NcmContentMetaDatabase db = {0};
        res->rc_ncm = ncmOpenContentMetaDatabase(&db, NcmStorageId_BuiltInSystem);
        if (R_SUCCEEDED(res->rc_ncm)) {
            NcmContentMetaKey keys[16];
            res->rc_ncm = ncmContentMetaDatabaseList(&db, &res->ncm_total, &res->ncm_written,
                                                     keys, 16, NcmContentMetaType_SystemProgram,
                                                     0, 0, UINT64_MAX, NcmContentInstallType_Full);
            ncmContentMetaDatabaseClose(&db);
        }
        ncmExit();
    }
    if (R_SUCCEEDED(lrInitialize())) {
        LrLocationResolver loc = {0};
        res->rc_lr = lrOpenLocationResolver(NcmStorageId_BuiltInSystem, &loc);
        if (R_SUCCEEDED(res->rc_lr)) {
            res->rc_lr = lrLrResolveProgramPath(&loc, 0x0400000000000033ULL, res->lr_path);
            serviceClose(&loc.s);
        }
        lrExit();
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 14: pgl live TIPC IPC against real Switch 2 pgl                     */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_init;
    Result rc_en;
    bool   crash_en;
    Result rc_ev;
    Result rc_get_ev;
} PglTestResult;

static void pgl_test_worker(void *arg) {
    PglTestResult *res = (PglTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_init   = MAKERESULT(0xFE, 1);
    res->rc_en     = MAKERESULT(0xFE, 2);
    res->rc_ev     = MAKERESULT(0xFE, 3);
    res->rc_get_ev = MAKERESULT(0xFE, 4);

    res->rc_init = pglInitialize();
    if (R_SUCCEEDED(res->rc_init)) {
        res->rc_en = pglIsApplicationCrashReportEnabled(&res->crash_en);
        PglEventObserver obs = {0};
        res->rc_ev = pglGetEventObserver(&obs);
        if (R_SUCCEEDED(res->rc_ev)) {
            Event ev = {0};
            res->rc_get_ev = pglEventObserverGetProcessEvent(&obs, &ev);
            if (R_SUCCEEDED(res->rc_get_ev)) eventClose(&ev);
            pglEventObserverClose(&obs);
        }
        pglExit();
    }
}
#endif

static void register_proc_with_pm(Service *pm_info, u64 pid, u64 program_id) {
    if (!pm_info || !serviceIsActive(pm_info) || pid == 0ULL) return;
    struct { u64 pid; u64 program_id; } in = { pid, program_id };
    serviceDispatchIn(pm_info, 999, in);
}

#ifdef NX2_LOADER_RUN_SELFTESTS
/* -------------------------------------------------------------------------- */
/* Worker 15: ns:am2 / ns:su / acc:u0 live IPC against real Switch 2 ns      */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_am2;
    Result rc_su;
    Result rc_accu0;
    Result rc_gc;
    bool   gc_ins;
    Result rc_tot;
    s64    tot_sz;
} NsTestResult;

static void ns_test_worker(void *arg) {
    NsTestResult *res = (NsTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_am2   = MAKERESULT(0xFE, 1);
    res->rc_su    = MAKERESULT(0xFE, 2);
    res->rc_accu0 = MAKERESULT(0xFE, 3);
    res->rc_gc    = MAKERESULT(0xFE, 4);
    res->rc_tot   = MAKERESULT(0xFE, 5);

    res->rc_am2 = nsInitialize();
    if (R_SUCCEEDED(res->rc_am2)) {
        res->rc_gc = nsIsGameCardInserted(&res->gc_ins);
        res->rc_tot = nsGetTotalSpaceSize(NcmStorageId_BuiltInSystem, &res->tot_sz);
        nsExit();
    }
    Service s_su = {0};
    res->rc_su = smGetService(&s_su, "ns:su");
    if (R_SUCCEEDED(res->rc_su)) serviceClose(&s_su);
    Service s_acc = {0};
    res->rc_accu0 = smGetService(&s_acc, "acc:u0");
    if (R_SUCCEEDED(res->rc_accu0)) serviceClose(&s_acc);
}

/* -------------------------------------------------------------------------- */
/* Worker 16: nifm:s live IPC against real Switch 2 nifm                      */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result                      rc_init;
    Result                      rc_status;
    NifmInternetConnectionType  conn_type;
    u32                         wifi_str;
    NifmInternetConnectionStatus conn_status;
    Result                      rc_wlan;
    bool                        wlan_en;
} NifmTestResult;

static void nifm_test_worker(void *arg) {
    NifmTestResult *res = (NifmTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_init   = MAKERESULT(0xFE, 1);
    res->rc_status = MAKERESULT(0xFE, 2);
    res->rc_wlan   = MAKERESULT(0xFE, 3);

    res->rc_init = nifmInitialize(NifmServiceType_System);
    if (R_SUCCEEDED(res->rc_init)) {
        res->rc_status = nifmGetInternetConnectionStatus(&res->conn_type, &res->wifi_str, &res->conn_status);
        res->rc_wlan   = nifmIsWirelessCommunicationEnabled(&res->wlan_en);
        nifmExit();
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 17: pdm:qry / mii:e / avm / pl:s live IPC against real Switch 2 sdb */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_pdm_init;
    Result rc_pdm_rng;
    s32    pdm_tot;
    s32    pdm_start;
    s32    pdm_end;
    Result rc_mii_init;
    Result rc_mii_db;
    Result rc_mii_cnt;
    s32    mii_cnt;
    Result rc_avm;
    Result rc_pls;
} SdbTestResult;

static void sdb_test_worker(void *arg) {
    SdbTestResult *res = (SdbTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_pdm_init = MAKERESULT(0xFE, 1);
    res->rc_pdm_rng  = MAKERESULT(0xFE, 2);
    res->rc_mii_init = MAKERESULT(0xFE, 3);
    res->rc_mii_db   = MAKERESULT(0xFE, 4);
    res->rc_mii_cnt  = MAKERESULT(0xFE, 5);
    res->rc_avm      = MAKERESULT(0xFE, 6);
    res->rc_pls      = MAKERESULT(0xFE, 7);

    res->rc_pdm_init = pdmqryInitialize();
    if (R_SUCCEEDED(res->rc_pdm_init)) {
        res->rc_pdm_rng = pdmqryGetAvailablePlayEventRange(&res->pdm_tot, &res->pdm_start, &res->pdm_end);
        pdmqryExit();
    }

    res->rc_mii_init = miiInitialize(MiiServiceType_System);
    if (R_SUCCEEDED(res->rc_mii_init)) {
        MiiDatabase db = {0};
        res->rc_mii_db = miiOpenDatabase(&db, MiiSpecialKeyCode_Normal);
        if (R_SUCCEEDED(res->rc_mii_db)) {
            res->rc_mii_cnt = miiDatabaseGetCount(&db, &res->mii_cnt, MiiSourceFlag_Database);
            miiDatabaseClose(&db);
        }
        miiExit();
    }

    Service s_avm = {0};
    res->rc_avm = smGetService(&s_avm, "avm");
    if (R_SUCCEEDED(res->rc_avm)) serviceClose(&s_avm);

    Service s_pls = {0};
    res->rc_pls = smGetService(&s_pls, "pl:s");
    if (R_SUCCEEDED(res->rc_pls)) serviceClose(&s_pls);
}

/* -------------------------------------------------------------------------- */
/* Worker 18: account / dauth:0 live IPC against real Switch 2 account/ns     */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_init;
    Result rc_cnt;
    s32    user_cnt;
    Result rc_dauth;
} AccountTestResult;

static void account_test_worker(void *arg) {
    AccountTestResult *res = (AccountTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_init  = MAKERESULT(0xFE, 1);
    res->rc_cnt   = MAKERESULT(0xFE, 2);
    res->rc_dauth = MAKERESULT(0xFE, 3);

    res->rc_init = accountInitialize(AccountServiceType_System);
    if (R_SUCCEEDED(res->rc_init)) {
        res->rc_cnt = accountGetUserCount(&res->user_cnt);
        accountExit();
    }

    Service s_dauth = {0};
    res->rc_dauth = smGetService(&s_dauth, "dauth:0");
    if (R_SUCCEEDED(res->rc_dauth)) serviceClose(&s_dauth);
}

/* -------------------------------------------------------------------------- */
/* Worker 19: npns:s / bcat:s / prepo:s / pctl live IPC (Wave 2 misc)         */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_npns;
    Result rc_bcat;
    Result rc_prepo;
    Result rc_pctl_init;
    Result rc_pctl_rest;
    bool   pctl_en;
    Result rc_pctl_lvl;
    u32    pctl_lvl;
} Wave2MiscResult;

static void npns_bcat_pctl_test_worker(void *arg) {
    Wave2MiscResult *res = (Wave2MiscResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_npns      = MAKERESULT(0xFE, 1);
    res->rc_bcat      = MAKERESULT(0xFE, 2);
    res->rc_prepo     = MAKERESULT(0xFE, 3);
    res->rc_pctl_init = MAKERESULT(0xFE, 4);
    res->rc_pctl_rest = MAKERESULT(0xFE, 5);
    res->rc_pctl_lvl  = MAKERESULT(0xFE, 6);

    Service s_npns = {0};
    res->rc_npns = smGetService(&s_npns, "npns:s");
    if (R_SUCCEEDED(res->rc_npns)) serviceClose(&s_npns);

    Service s_bcat = {0};
    res->rc_bcat = smGetService(&s_bcat, "bcat:s");
    if (R_SUCCEEDED(res->rc_bcat)) serviceClose(&s_bcat);

    Service s_prepo = {0};
    res->rc_prepo = smGetService(&s_prepo, "prepo:s");
    if (R_SUCCEEDED(res->rc_prepo)) serviceClose(&s_prepo);

    res->rc_pctl_init = pctlInitialize();
    if (R_SUCCEEDED(res->rc_pctl_init)) {
        res->rc_pctl_rest = pctlIsRestrictionEnabled(&res->pctl_en);
        res->rc_pctl_lvl  = pctlGetSafetyLevel(&res->pctl_lvl);
        pctlExit();
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 20: nim / ntc / eupld live IPC against real Switch 2 nim & eupld    */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_nim;
    Result rc_eca;
    Result rc_shp;
    Result rc_ntc;
    Result rc_eupld_c;
    Result rc_eupld_r;
} NimEupldResult;

static void nim_eupld_test_worker(void *arg) {
    NimEupldResult *res = (NimEupldResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_nim     = MAKERESULT(0xFE, 1);
    res->rc_eca     = MAKERESULT(0xFE, 2);
    res->rc_shp     = MAKERESULT(0xFE, 3);
    res->rc_ntc     = MAKERESULT(0xFE, 4);
    res->rc_eupld_c = MAKERESULT(0xFE, 5);
    res->rc_eupld_r = MAKERESULT(0xFE, 6);

    const char *names[6] = { "nim", "nim:eca", "nim:shp", "ntc", "eupld:c", "eupld:r" };
    Result *outs[6] = { &res->rc_nim, &res->rc_eca, &res->rc_shp, &res->rc_ntc, &res->rc_eupld_c, &res->rc_eupld_r };
    for (int i = 0; i < 6; i++) {
        Service s = {0};
        *outs[i] = smGetService(&s, names[i]);
        if (R_SUCCEEDED(*outs[i])) serviceClose(&s);
    }
}

/* -------------------------------------------------------------------------- */
/* Worker 21: friends / ldn live IPC against real Switch 2 friends & ldn      */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result   rc_friend_s;
    Result   rc_friend_u;
    Result   rc_ldnm_init;
    Result   rc_ldnm_st;
    LdnState ldn_state;
    Result   rc_ldn_s;
    Result   rc_lp2p;
} FriendsLdnResult;

static void friends_ldn_test_worker(void *arg) {
    FriendsLdnResult *res = (FriendsLdnResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_friend_s  = MAKERESULT(0xFE, 1);
    res->rc_friend_u  = MAKERESULT(0xFE, 2);
    res->rc_ldnm_init = MAKERESULT(0xFE, 3);
    res->rc_ldnm_st   = MAKERESULT(0xFE, 4);
    res->rc_ldn_s     = MAKERESULT(0xFE, 5);
    res->rc_lp2p      = MAKERESULT(0xFE, 6);

    res->rc_friend_s = friendsInitialize(FriendsServiceType_System);
    if (R_SUCCEEDED(res->rc_friend_s)) friendsExit();

    Service s_fu = {0};
    res->rc_friend_u = smGetService(&s_fu, "friend:u");
    if (R_SUCCEEDED(res->rc_friend_u)) serviceClose(&s_fu);

    res->rc_ldnm_init = ldnmInitialize();
    if (R_SUCCEEDED(res->rc_ldnm_init)) {
        res->rc_ldnm_st = ldnmGetState(&res->ldn_state);
        ldnmExit();
    }

    Service s_ldns = {0};
    res->rc_ldn_s = smGetService(&s_ldns, "ldn:s");
    if (R_SUCCEEDED(res->rc_ldn_s)) serviceClose(&s_ldns);

    Service s_lp2p = {0};
    res->rc_lp2p = smGetService(&s_lp2p, "lp2p:sys");
    if (R_SUCCEEDED(res->rc_lp2p)) serviceClose(&s_lp2p);
}

/* -------------------------------------------------------------------------- */
/* Worker 22: Wave 4A live IPC against capsrv2/capsrv/grc/olsc/migration/imf  */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_capsa;
    Result rc_cnt;
    u64    album_cnt;
    Result rc_caps2s;
    Result rc_capsc;
    Result rc_capssc;
    Result rc_grcc;
    Result rc_olscs;
    Result rc_olscu;
    Result rc_mig;
    Result rc_imf;
} Wave4aTestResult;

static void probe_sm_svc(const char *name, Result *out_rc) {
    Service s = {0};
    Result rc = smGetService(&s, name);
    *out_rc = rc;
    if (R_SUCCEEDED(rc)) serviceClose(&s);
}

static void wave4a_test_worker(void *arg) {
    Wave4aTestResult *res = (Wave4aTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_capsa  = MAKERESULT(0xFE, 1);
    res->rc_cnt    = MAKERESULT(0xFE, 2);
    res->rc_caps2s = MAKERESULT(0xFE, 3);
    res->rc_capsc  = MAKERESULT(0xFE, 4);
    res->rc_capssc = MAKERESULT(0xFE, 5);
    res->rc_grcc   = MAKERESULT(0xFE, 6);
    res->rc_olscs  = MAKERESULT(0xFE, 7);
    res->rc_olscu  = MAKERESULT(0xFE, 8);
    res->rc_mig    = MAKERESULT(0xFE, 9);
    res->rc_imf    = MAKERESULT(0xFE, 10);

    res->rc_capsa = capsaInitialize();
    if (R_SUCCEEDED(res->rc_capsa)) {
        res->rc_cnt = capsaGetAlbumFileCount(CapsAlbumStorage_Nand, &res->album_cnt);
        capsaExit();
    }
    probe_sm_svc("caps2:s", &res->rc_caps2s);
    probe_sm_svc("caps:c",  &res->rc_capsc);
    probe_sm_svc("caps:sc", &res->rc_capssc);
    probe_sm_svc("grc:c",   &res->rc_grcc);
    probe_sm_svc("olsc:s",  &res->rc_olscs);
    probe_sm_svc("olsc:u",  &res->rc_olscu);
    probe_sm_svc("mig:usr", &res->rc_mig);
    probe_sm_svc("imf",     &res->rc_imf);
}

/* -------------------------------------------------------------------------- */
/* Worker 23: Wave 4B live IPC against speech / nfc / capmtp / fatal          */
/* -------------------------------------------------------------------------- */
typedef struct {
    Result rc_spcha;
    Result rc_nfcam;
    Result rc_nfcuser;
    Result rc_nfpuser;
    Result rc_capmtp;
    Result rc_fatalu;
    Result rc_fatalp;
} Wave4bTestResult;

static void wave4b_test_worker(void *arg) {
    Wave4bTestResult *res = (Wave4bTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_spcha   = MAKERESULT(0xFE, 1);
    res->rc_nfcam   = MAKERESULT(0xFE, 2);
    res->rc_nfcuser = MAKERESULT(0xFE, 3);
    res->rc_nfpuser = MAKERESULT(0xFE, 4);
    res->rc_capmtp  = MAKERESULT(0xFE, 5);
    res->rc_fatalu  = MAKERESULT(0xFE, 6);
    res->rc_fatalp  = MAKERESULT(0xFE, 7);

    probe_sm_svc("spch:a",   &res->rc_spcha);
    probe_sm_svc("nfc:am",   &res->rc_nfcam);
    probe_sm_svc("nfc:user", &res->rc_nfcuser);
    probe_sm_svc("nfp:user", &res->rc_nfpuser);
    probe_sm_svc("capmtp",   &res->rc_capmtp);
    probe_sm_svc("fatal:u",  &res->rc_fatalu);
    probe_sm_svc("fatal:p",  &res->rc_fatalp);
}

typedef struct {
    Result rc_adrawa;
    Result rc_adrawm;
    Result rc_omm;
    Result rc_omms;
    Result rc_idlesys;
    Result rc_spsm;
} Wave5aTestResult;

static void wave5a_test_worker(void *arg) {
    Wave5aTestResult *res = (Wave5aTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_adrawa  = MAKERESULT(0xFE, 1);
    res->rc_adrawm  = MAKERESULT(0xFE, 2);
    res->rc_omm     = MAKERESULT(0xFE, 3);
    res->rc_omms    = MAKERESULT(0xFE, 4);
    res->rc_idlesys = MAKERESULT(0xFE, 5);
    res->rc_spsm    = MAKERESULT(0xFE, 6);

    probe_sm_svc("adraw:a",  &res->rc_adrawa);
    probe_sm_svc("adraw:m",  &res->rc_adrawm);
    probe_sm_svc("omm",      &res->rc_omm);
    probe_sm_svc("omm:s",    &res->rc_omms);
    probe_sm_svc("idle:sys", &res->rc_idlesys);
    probe_sm_svc("spsm",     &res->rc_spsm);
}

typedef struct {
    Result rc_apm;
    Result rc_apae;
    Result rc_apoe;
    Result rc_capssu;
} Wave5bTestResult;

static void wave5b_test_worker(void *arg) {
    Wave5bTestResult *res = (Wave5bTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_apm    = MAKERESULT(0xFE, 1);
    res->rc_apae   = MAKERESULT(0xFE, 2);
    res->rc_apoe   = MAKERESULT(0xFE, 3);
    res->rc_capssu = MAKERESULT(0xFE, 4);

    probe_sm_svc("apm",      &res->rc_apm);
    probe_sm_svc("appletAE", &res->rc_apae);
    probe_sm_svc("appletOE", &res->rc_apoe);
    probe_sm_svc("caps:su",  &res->rc_capssu);
}

typedef struct {
    Result rc_lcs;
    Result rc_lrpd;
    Result rc_lrpu;
} Wave5cTestResult;

static void wave5c_test_worker(void *arg) {
    Wave5cTestResult *res = (Wave5cTestResult *)arg;
    memset(res, 0, sizeof(*res));
    res->rc_lcs  = MAKERESULT(0xFE, 1);
    res->rc_lrpd = MAKERESULT(0xFE, 2);
    res->rc_lrpu = MAKERESULT(0xFE, 3);

    probe_sm_svc("lcs",   &res->rc_lcs);
    probe_sm_svc("lrp:d", &res->rc_lrpd);
    probe_sm_svc("lrp:u", &res->rc_lrpu);
}
#endif

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    dbg("[nx2_loader] started on core=%u\n", svcGetCurrentProcessorNumber());
    svcSleepThread(50000000ULL);

    hosversionSet(MAKEHOSVERSION(23, 0, 1));
    Result rc_sm = smInitialize();
    Result rc_smm = smManagerTipcInitialize();
    dbg("[nx2_loader] smInitialize=0x%x smManagerTipcInitialize=0x%x\n", rc_sm, rc_smm);
    if (R_FAILED(rc_sm) || R_FAILED(rc_smm)) {
        return 1;
    }

    u64 reslim_val = 0;
    Result rc_rl = svcGetInfo(&reslim_val, InfoType_ResourceLimit, INVALID_HANDLE, 0);
    dbg("[nx2_loader] ResourceLimit=0x%llx (rc=0x%x)\n", (unsigned long long)reslim_val, rc_rl);
    if (R_FAILED(rc_rl)) {
        return 1;
    }

    {
        u64 va = 0, out_sz = 0;
        Result rc_map = svcQueryMemoryMapping(&va, &out_sz, EXEFS_PACK_PHYS, EXEFS_PACK_SIZE);
        if (R_SUCCEEDED(rc_map) && va != 0ULL) {
            copy_from_io((u8 *)&g_exefs_hdr, (const volatile u8 *)(uintptr_t)va, sizeof(g_exefs_hdr));
            if (g_exefs_hdr.magic == EXEFS_PACK_MAGIC && g_exefs_hdr.count <= EXEFS_PACK_MAX) {
                g_exefs_va = va;
                dbg("[nx2_loader] exefs pack mapped va=0x%llx count=%u\n",
                    (unsigned long long)g_exefs_va, g_exefs_hdr.count);
#ifdef NX2_FS_AUDIT
                g_ldr_tick0 = armGetSystemTick();
                dbg("[ldraudit] BEGIN loader exefs_pack_entries=%u\n", g_exefs_hdr.count);
                for (u32 i = 0; i < g_exefs_hdr.count; i++) {
                    dbg("[ldraudit] evt=pack_entry idx=%u tid=%016llx off=0x%llx size=0x%llx host=nx2_dump_23_0_1/nx2_exefs_dump/%016llx/main\n",
                        i, (unsigned long long)g_exefs_hdr.entries[i].program_id,
                        (unsigned long long)g_exefs_hdr.entries[i].offset,
                        (unsigned long long)g_exefs_hdr.entries[i].size,
                        (unsigned long long)g_exefs_hdr.entries[i].program_id);
                }
#endif
            } else {
                dbg("[nx2_loader] exefs pack bad header magic=0x%x count=%u\n",
                    g_exefs_hdr.magic, g_exefs_hdr.count);
                return 1;
            }
        } else {
            dbg("[nx2_loader] svcQueryMemoryMapping exefs rc=0x%x\n", rc_map);
            return 1;
        }
    }

    u32 seen[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    u32 core_mask = 0;
    for (s32 c = 0; c < 8; c++) {
        SmpProbeResult sp = { 0xFFU };
        Result rcs = run_worker(smp8_probe_worker, &sp, c);
        if (R_SUCCEEDED(rcs) && sp.core < 8U) {
            seen[c] = sp.core;
            core_mask |= (1U << sp.core);
        }
    }
    dbg("[nx2_loader] SMP 8-core probe: mask=0x%02x cores=[%u,%u,%u,%u,%u,%u,%u,%u]\n",
        core_mask, seen[0], seen[1], seen[2], seen[3], seen[4], seen[5], seen[6], seen[7]);

    Service pm_info_reg = {0};
    Result rc_pmr = smGetService(&pm_info_reg, "pm:info");
    dbg("[nx2_loader] pm:info attach rc=0x%x\n", rc_pmr);

    for (int i = 0; i < NX2_SYSMODULE_COUNT; i++) {
        g_procs[i] = INVALID_HANDLE;
        g_pids[i] = 0;
    }
    g_reslim_h = (Handle)reslim_val;

    /* Parse optional harness launch metadata ("LCA1" / "LCHM" / "LCSW") @0x800 cleanly before autostart. */
    if (g_exefs_va != 0ULL) {
        u32 magic = 0U;
        copy_from_io((u8 *)&magic, (const volatile u8 *)(uintptr_t)(g_exefs_va + 0x800ULL), sizeof(magic));
        if (magic == HARNESS_LCA1_MAGIC) {
            copy_from_io((u8 *)&g_harness_spec, (const volatile u8 *)(uintptr_t)(g_exefs_va + 0x800ULL), sizeof(g_harness_spec));
            g_has_lca1 = true;
            dbg("[nx2_loader] harness LCA1: applet_id=0x%x ver=0x%x mode=%u action=%u arg_sz=%u\n",
                g_harness_spec.applet_id, g_harness_spec.la_version, g_harness_spec.la_mode,
                g_harness_spec.action, g_harness_spec.arg_size);
        } else if (magic == HARNESS_LCHM_MAGIC) {
            g_has_maint = true;
            u64 sw = 0ULL;
            copy_from_io((u8 *)&sw, (const volatile u8 *)(uintptr_t)(g_exefs_va + 0x808ULL), sizeof(sw));
            g_sys_swap_tid = sw;
            Service pmbm = {0};
            if (R_SUCCEEDED(smGetService(&pmbm, "pm:bm"))) {
                Result rbm = serviceDispatch(&pmbm, 1); /* SetMaintenanceBoot */
                dbg("[nx2_loader] harness LCHM SetMaintenanceBoot=0x%x swap=0x%016llx\n",
                    rbm, (unsigned long long)g_sys_swap_tid);
                serviceClose(&pmbm);
            }
        } else if (magic == HARNESS_LCSW_MAGIC) {
            copy_from_io((u8 *)&g_sys_swap_tid, (const volatile u8 *)(uintptr_t)(g_exefs_va + 0x808ULL), sizeof(g_sys_swap_tid));
            dbg("[nx2_loader] harness LCSW swap=0x%016llx\n", (unsigned long long)g_sys_swap_tid);
        }
    }
    (void)g_has_maint;

    Thread dyn_th;
    Result rc_dth = threadCreate(&dyn_th, dyn_launcher_thread, NULL, NULL, 0x8000, 28, 3);
    if (R_SUCCEEDED(rc_dth)) rc_dth = threadStart(&dyn_th);
    dbg("[nx2_loader] dyn_launcher_thread start=0x%x\n", rc_dth);

    u64 es_pid = 0;
    for (int i = 0; i < NX2_SYSMODULE_COUNT; i++) {
        if (!g_nx2_sysmodules[i].autostart) {
            continue;
        }
        Result rc = spawn_nx2_sysmodule(&g_nx2_sysmodules[i], g_reslim_h, &g_procs[i], &g_pids[i]);
        if (R_FAILED(rc)) {
            dbg("[nx2_loader] failed to spawn %s (0x%x)\n", g_nx2_sysmodules[i].name, rc);
        } else {
            register_proc_with_pm(&pm_info_reg, g_pids[i], g_nx2_sysmodules[i].program_id);
            if (g_nx2_sysmodules[i].program_id == 0x0400000000000033ULL) {
                es_pid = g_pids[i];
            }
        }
    }
    g_autostart_done = true;
    (void)es_pid;

#ifdef NX2_LOADER_RUN_SELFTESTS
    svcSleepThread(5000000000ULL);
    for (int i = 0; i < NX2_SYSMODULE_COUNT; i++) {
        if (!g_nx2_sysmodules[i].autostart && g_procs[i] == INVALID_HANDLE) {
            continue;
        }
        s64 st = 0;
        Result rci = (g_procs[i] != INVALID_HANDLE)
            ? svcGetProcessInfo(&st, g_procs[i], ProcessInfoType_ProcessState)
            : MAKERESULT(1, 1);
        dbg("[nx2_loader] state(5000ms) %-10s state=%lld (rc=0x%x)\n",
            g_nx2_sysmodules[i].name, (long long)st, rci);
    }

    LmClientResult lm_res = {0};
    Result rc_w2 = run_worker(lm_test_worker, &lm_res, 5);
    dbg("[nx2_loader] lm IPC: wait=0x%x get=0x%x open=0x%x dest=0x%x log=0x%x\n",
        rc_w2, lm_res.rc_get, lm_res.rc_open, lm_res.rc_dest, lm_res.rc_log);

    JpegDecResult jd_res = {0};
    Result rc_w3 = run_worker(jpegdec_test_worker, &jd_res, 5);
    dbg("[nx2_loader] caps:dc JPEG decode: wait=0x%x init=0x%x dec=0x%x ok=%u "
        "px=(%u,%u,%u,%u) (%u,%u,%u,%u) (%u,%u,%u,%u) (%u,%u,%u,%u)\n",
        rc_w3, jd_res.rc_init, jd_res.rc_dec, jd_res.pixels_ok,
        jd_res.px[0][0], jd_res.px[0][1], jd_res.px[0][2], jd_res.px[0][3],
        jd_res.px[1][0], jd_res.px[1][1], jd_res.px[1][2], jd_res.px[1][3],
        jd_res.px[2][0], jd_res.px[2][1], jd_res.px[2][2], jd_res.px[2][3],
        jd_res.px[3][0], jd_res.px[3][1], jd_res.px[3][2], jd_res.px[3][3]);

    GsvmResult gv_res = {0};
    Result rc_w4 = run_worker(gsvm_test_worker, &gv_res, 5);
    dbg("[nx2_loader] gsvm IPC: wait=0x%x m=0x%x sv=0x%x t=0x%x cmd0=0x%x\n",
        rc_w4, gv_res.rc_m, gv_res.rc_sv, gv_res.rc_t, gv_res.rc_cmd0);

    SettingsResult st_res = {0};
    Result rc_w5 = run_worker(settings_test_worker, &st_res, 5);
    dbg("[nx2_loader] settings IPC: wait=0x%x set=0x%x langs_rc=0x%x cnt=%d lang=0x%llx "
        "setsys=0x%x fw_rc=0x%x fw='%s' color_rc=0x%x color=%u "
        "ils=0x%x/0x%x(0x%x) lang_s=0x%x reg=0x%x nick=0x%x lock=0x%x eula=0x%x/0x%x(%d,0x%x)\n",
        rc_w5, st_res.rc_set, st_res.rc_langs, st_res.lang_cnt, (unsigned long long)st_res.lang_code,
        st_res.rc_setsys, st_res.rc_fw, st_res.fw_str, st_res.rc_color, st_res.color_id,
        st_res.rc_set_ils, st_res.rc_get_ils, st_res.ils_flags,
        st_res.rc_set_lang, st_res.rc_set_reg, st_res.rc_set_nick, st_res.rc_set_lock,
        st_res.rc_set_eula, st_res.rc_get_eula, st_res.eula_cnt, st_res.eula_ver);

    BsdTestResult bsd_res = {0};
    Result rc_w6 = run_worker(bsd_test_worker, &bsd_res, 5);
    dbg("[nx2_loader] bsdsocket IPC: wait=0x%x nsd=0x%x env_rc=0x%x env='%s' bsd_init=0x%x "
        "fd=%d bind=%d send=%zd poll=%d recv=%zd ok=%u msg='%s' (bsd_res=0x%x errno=%d)\n",
        rc_w6, bsd_res.rc_nsd, bsd_res.rc_env, bsd_res.env, bsd_res.rc_bsd_init,
        bsd_res.fd, bsd_res.bind_rc, bsd_res.send_rc, bsd_res.poll_rc, bsd_res.recv_rc,
        bsd_res.loopback_ok, bsd_res.rx_msg, bsd_res.bsd_res, bsd_res.bsd_err);

    NgcTestResult ngc_res = {0};
    Result rc_w7 = run_worker(ngc_test_worker, &ngc_res, 5);
    dbg("[nx2_loader] ngc IPC: wait=0x%x get=0x%x ver_rc=0x%x ver=%u\n",
        rc_w7, ngc_res.rc_get, ngc_res.rc_ver, ngc_res.ver);

    RoTestResult ro_res = {0};
    Result rc_w8 = run_worker(ro_test_worker, &ro_res, 5);
    dbg("[nx2_loader] ro IPC: wait=0x%x ldr_ro=0x%x ro1=0x%x init_rc=0x%x\n",
        rc_w8, ro_res.rc_ldr_ro, ro_res.rc_ro1, ro_res.rc_init);

    GlueTestResult glue_res = {0};
    Result rc_w9 = run_worker(glue_test_worker, &glue_res, 5);
    dbg("[nx2_loader] glue IPC: wait=0x%x time_init=0x%x cur_rc=0x%x ts=%llu tz_cnt=%d loc='%s' "
        "cal_rc=0x%x %04u-%02u-%02u %02u:%02u:%02u arp=0x%x plu=0x%x\n",
        rc_w9, glue_res.rc_time_init, glue_res.rc_cur, (unsigned long long)glue_res.ts,
        glue_res.tz_cnt, glue_res.loc.name, glue_res.rc_cal,
        glue_res.cal.year, glue_res.cal.month, glue_res.cal.day,
        glue_res.cal.hour, glue_res.cal.minute, glue_res.cal.second,
        glue_res.rc_arp, glue_res.rc_plu);

    PscTimeResult pt_res = {0};
    Result rc_w1 = run_worker(psc_time_test_worker, &pt_res, 5);
    dbg("[nx2_loader] psc+time IPC: wait=0x%x pscm=0x%x pmod=0x%x time_get=0x%x steady=0x%x tp_rc=0x%x tp=%lld\n",
        rc_w1, pt_res.rc_pscm, pt_res.rc_pmod, pt_res.rc_time_get,
        pt_res.rc_steady, pt_res.rc_tp, (long long)pt_res.time_point);

    ErptTestResult erpt_res = {0};
    Result rc_w10 = run_worker(erpt_test_worker, &erpt_res, 5);
    dbg("[nx2_loader] erpt IPC: wait=0x%x c=0x%x r=0x%x sprof=0x%x\n",
        rc_w10, erpt_res.rc_c, erpt_res.rc_r, erpt_res.rc_sprof);

    SslTestResult ssl_res = {0};
    Result rc_w11 = run_worker(ssl_test_worker, &ssl_res, 5);
    dbg("[nx2_loader] ssl IPC: wait=0x%x init=0x%x cert_rc=0x%x cert_sz=%u ctx_rc=0x%x cnt_rc=0x%x cnt=%u\n",
        rc_w11, ssl_res.rc_init, ssl_res.rc_cert, ssl_res.cert_sz,
        ssl_res.rc_ctx, ssl_res.rc_cnt, ssl_res.ctx_cnt);

    EsTestResult es_res = {0};
    Result rc_w12 = run_worker(es_test_worker, &es_res, 5);
    dbg("[nx2_loader] es IPC: wait=0x%x es=0x%x ndrm_la=0x%x ndrm_lu=0x%x common_rc=0x%x common=%u pers_rc=0x%x pers=%u\n",
        rc_w12, es_res.rc_es, es_res.rc_ndrm_la, es_res.rc_ndrm_lu,
        es_res.rc_common, es_res.common_cnt, es_res.rc_pers, es_res.pers_cnt);

    PmNcmTestResult pm_res = { .es_pid = es_pid };
    Result rc_w13 = run_worker(pm_ncm_test_worker, &pm_res, 5);
    dbg("[nx2_loader] pm/ncm/lr IPC: wait=0x%x bm=0x%x(%u) info=0x%x(tid=0x%016llx) "
        "ncm=0x%x(%d/%d) lr=0x%x('%s')\n",
        rc_w13, pm_res.rc_bm, (u32)pm_res.mode, pm_res.rc_info, (unsigned long long)pm_res.es_tid,
        pm_res.rc_ncm, pm_res.ncm_written, pm_res.ncm_total, pm_res.rc_lr, pm_res.lr_path);

    PglTestResult pgl_res = {0};
    Result rc_w14 = run_worker(pgl_test_worker, &pgl_res, 5);
    dbg("[nx2_loader] pgl IPC: wait=0x%x init=0x%x en=0x%x(%d) ev=0x%x get_ev=0x%x\n",
        rc_w14, pgl_res.rc_init, pgl_res.rc_en, pgl_res.crash_en ? 1 : 0,
        pgl_res.rc_ev, pgl_res.rc_get_ev);

    NifmTestResult nifm_res = {0};
    Result rc_w16 = run_worker_timeout(nifm_test_worker, &nifm_res, 5, 10000000000ULL);
    dbg("[nx2_loader] nifm IPC: wait=0x%x init=0x%x status_rc=0x%x(type=%u str=%u st=%u) wlan_rc=0x%x(%d)\n",
        rc_w16, nifm_res.rc_init, nifm_res.rc_status,
        (u32)nifm_res.conn_type, nifm_res.wifi_str, (u32)nifm_res.conn_status,
        nifm_res.rc_wlan, nifm_res.wlan_en ? 1 : 0);

    AccountTestResult acc_res = {0};
    Result rc_w18 = run_worker_timeout(account_test_worker, &acc_res, 5, 10000000000ULL);
    dbg("[nx2_loader] account IPC: wait=0x%x init=0x%x cnt_rc=0x%x(%d) dauth=0x%x\n",
        rc_w18, acc_res.rc_init, acc_res.rc_cnt, acc_res.user_cnt, acc_res.rc_dauth);

    Wave2MiscResult w2_res = {0};
    Result rc_w19 = run_worker_timeout(npns_bcat_pctl_test_worker, &w2_res, 5, 10000000000ULL);
    dbg("[nx2_loader] npns/bcat/pctl IPC: wait=0x%x npns=0x%x bcat=0x%x prepo=0x%x "
        "pctl_init=0x%x rest_rc=0x%x(%d) lvl_rc=0x%x(%u)\n",
        rc_w19, w2_res.rc_npns, w2_res.rc_bcat, w2_res.rc_prepo,
        w2_res.rc_pctl_init, w2_res.rc_pctl_rest, w2_res.pctl_en ? 1 : 0,
        w2_res.rc_pctl_lvl, w2_res.pctl_lvl);

    NimEupldResult ne_res = {0};
    Result rc_w20 = run_worker_timeout(nim_eupld_test_worker, &ne_res, 5, 10000000000ULL);
    dbg("[nx2_loader] nim/eupld IPC: wait=0x%x nim=0x%x eca=0x%x shp=0x%x ntc=0x%x eupld_c=0x%x eupld_r=0x%x\n",
        rc_w20, ne_res.rc_nim, ne_res.rc_eca, ne_res.rc_shp, ne_res.rc_ntc, ne_res.rc_eupld_c, ne_res.rc_eupld_r);

    FriendsLdnResult fl_res = {0};
    Result rc_w21 = run_worker_timeout(friends_ldn_test_worker, &fl_res, 5, 10000000000ULL);
    dbg("[nx2_loader] friends/ldn IPC: wait=0x%x friend_s=0x%x friend_u=0x%x ldnm_init=0x%x ldnm_st=0x%x(%u) ldn_s=0x%x lp2p=0x%x\n",
        rc_w21, fl_res.rc_friend_s, fl_res.rc_friend_u, fl_res.rc_ldnm_init,
        fl_res.rc_ldnm_st, (u32)fl_res.ldn_state, fl_res.rc_ldn_s, fl_res.rc_lp2p);

    SdbTestResult sdb_res = {0};
    Result rc_w17 = run_worker_timeout(sdb_test_worker, &sdb_res, 5, 10000000000ULL);
    dbg("[nx2_loader] sdb IPC: wait=0x%x pdm_init=0x%x pdm_rng=0x%x(tot=%d) "
        "mii_init=0x%x mii_db=0x%x mii_cnt=0x%x(%d) avm=0x%x pls=0x%x\n",
        rc_w17, sdb_res.rc_pdm_init, sdb_res.rc_pdm_rng, sdb_res.pdm_tot,
        sdb_res.rc_mii_init, sdb_res.rc_mii_db, sdb_res.rc_mii_cnt, sdb_res.mii_cnt,
        sdb_res.rc_avm, sdb_res.rc_pls);

    NsTestResult ns_res = {0};
    Result rc_w15 = run_worker_timeout(ns_test_worker, &ns_res, 5, 10000000000ULL);
    dbg("[nx2_loader] ns IPC: wait=0x%x am2=0x%x su=0x%x accu0=0x%x gc_rc=0x%x(%d) tot_rc=0x%x(%lld)\n",
        rc_w15, ns_res.rc_am2, ns_res.rc_su, ns_res.rc_accu0, ns_res.rc_gc,
        ns_res.gc_ins ? 1 : 0, ns_res.rc_tot, (long long)ns_res.tot_sz);

    Wave4aTestResult w4_res = {0};
    Result rc_w22 = run_worker_timeout(wave4a_test_worker, &w4_res, 5, 10000000000ULL);
    dbg("[nx2_loader] wave4a IPC: wait=0x%x capsa=0x%x cnt=0x%x(%llu) caps2s=0x%x capsc=0x%x "
        "capssc=0x%x grcc=0x%x olscs=0x%x olscu=0x%x mig=0x%x imf=0x%x\n",
        rc_w22, w4_res.rc_capsa, w4_res.rc_cnt, (unsigned long long)w4_res.album_cnt,
        w4_res.rc_caps2s, w4_res.rc_capsc, w4_res.rc_capssc, w4_res.rc_grcc,
        w4_res.rc_olscs, w4_res.rc_olscu, w4_res.rc_mig, w4_res.rc_imf);

    Wave4bTestResult w4b_res = {0};
    Result rc_w23 = run_worker_timeout(wave4b_test_worker, &w4b_res, 5, 10000000000ULL);
    dbg("[nx2_loader] wave4b IPC: wait=0x%x spcha=0x%x nfcam=0x%x nfcuser=0x%x nfpuser=0x%x "
        "capmtp=0x%x fatalu=0x%x fatalp=0x%x\n",
        rc_w23, w4b_res.rc_spcha, w4b_res.rc_nfcam, w4b_res.rc_nfcuser, w4b_res.rc_nfpuser,
        w4b_res.rc_capmtp, w4b_res.rc_fatalu, w4b_res.rc_fatalp);

    Wave5aTestResult w5a_res = {0};
    Result rc_w24 = run_worker_timeout(wave5a_test_worker, &w5a_res, 5, 10000000000ULL);
    dbg("[nx2_loader] wave5a IPC: wait=0x%x adrawa=0x%x adrawm=0x%x omm=0x%x omms=0x%x idlesys=0x%x spsm=0x%x\n",
        rc_w24, w5a_res.rc_adrawa, w5a_res.rc_adrawm, w5a_res.rc_omm,
        w5a_res.rc_omms, w5a_res.rc_idlesys, w5a_res.rc_spsm);

    Wave5bTestResult w5b_res = {0};
    Result rc_w25 = run_worker_timeout(wave5b_test_worker, &w5b_res, 5, 10000000000ULL);
    dbg("[nx2_loader] wave5b IPC: wait=0x%x apm=0x%x apae=0x%x apoe=0x%x capssu=0x%x\n",
        rc_w25, w5b_res.rc_apm, w5b_res.rc_apae, w5b_res.rc_apoe, w5b_res.rc_capssu);

    Wave5cTestResult w5c_res = {0};
    Result rc_w26 = run_worker_timeout(wave5c_test_worker, &w5c_res, 5, 10000000000ULL);
    dbg("[nx2_loader] wave5c IPC: wait=0x%x lcs=0x%x lrpd=0x%x lrpu=0x%x\n",
        rc_w26, w5c_res.rc_lcs, w5c_res.rc_lrpd, w5c_res.rc_lrpu);

    /* ---- NRO userland process (real libounce SDK client, spawn + fs IPC) --- */
    Handle nro_proc = INVALID_HANDLE;
    u64 nro_pid = 0;
    Result rc_spn = spawn_nx2_nro((Handle)reslim_val, &nro_proc, &nro_pid);
    if (R_SUCCEEDED(rc_spn)) {
        register_proc_with_pm(&pm_info_reg, nro_pid, NX2_NRO_PROGRAM_ID);
        NroTestResult nro_res = {0};
        Result rc_w12 = run_worker(nro_fs_verify_worker, &nro_res, 5);
        const char *expect = "hello nx2 nro fs!";
        nro_res.pass = (R_SUCCEEDED(nro_res.rc_fs) && R_SUCCEEDED(nro_res.rc_open) &&
                        R_SUCCEEDED(nro_res.rc_read) && nro_res.read_n >= 17 &&
                        strncmp(nro_res.content, expect, 17) == 0);
        dbg("[nx2_loader] nro IPC: spawn=0x%x pid=%llu wait=0x%x fs=0x%x open=0x%x read=0x%x "
            "n=%llu content='%s' cross=%s\n",
            rc_spn, (unsigned long long)nro_pid, rc_w12, nro_res.rc_fs,
            nro_res.rc_open, nro_res.rc_read, (unsigned long long)nro_res.read_n,
            nro_res.content, nro_res.pass ? "PASS" : "FAIL");

        s64 nst = 0;
        Result rci_n = (nro_proc != INVALID_HANDLE)
            ? svcGetProcessInfo(&nst, nro_proc, ProcessInfoType_ProcessState)
            : MAKERESULT(1, 1);
        dbg("[nx2_loader] state(final) %-10s state=%lld (rc=0x%x)\n",
            "nro.test", (long long)nst, rci_n);
        if (nro_proc != INVALID_HANDLE) {
            svcCloseHandle(nro_proc);
        }
    } else {
        dbg("[nx2_loader] nro spawn failed rc=0x%x\n", rc_spn);
    }

    svcSleepThread(5000000000ULL);
    for (int i = 0; i < NX2_SYSMODULE_COUNT; i++) {
        if (!g_nx2_sysmodules[i].autostart && g_procs[i] == INVALID_HANDLE) {
            dbg("[nx2_loader] state(final) %-10s not_launched\n", g_nx2_sysmodules[i].name);
            continue;
        }
        s64 st = 0;
        Result rci = (g_procs[i] != INVALID_HANDLE)
            ? svcGetProcessInfo(&st, g_procs[i], ProcessInfoType_ProcessState)
            : MAKERESULT(1, 1);
        dbg("[nx2_loader] state(final) %-10s state=%lld (rc=0x%x)\n",
            g_nx2_sysmodules[i].name, (long long)st, rci);
        if (g_procs[i] != INVALID_HANDLE) {
            svcCloseHandle(g_procs[i]);
        }
    }

    if (serviceIsActive(&pm_info_reg)) {
        serviceClose(&pm_info_reg);
    }
    svcCloseHandle((Handle)reslim_val);
    smManagerTipcExit();
    smExit();

    dbg("[nx2_loader] === DONE ===\n");
    return 0;
#else
    /* Apply initial Switch 2 settings (language/region/EULA/ILS2) before System reads them;
     * sm_nx2 DEFER synchronizes until settings sysmodule registers set + set:sys. */
    SettingsResult st_res = {0};
    Result rc_w5 = run_worker(settings_test_worker, &st_res, 5);
    dbg("[nx2_loader] settings IPC: wait=0x%x set=0x%x langs_rc=0x%x cnt=%d lang=0x%llx "
        "setsys=0x%x fw_rc=0x%x fw='%s' color_rc=0x%x color=%u "
        "ils=0x%x/0x%x(0x%x) lang_s=0x%x reg=0x%x nick=0x%x lock=0x%x eula=0x%x/0x%x(%d,0x%x)\n",
        rc_w5, st_res.rc_set, st_res.rc_langs, st_res.lang_cnt, (unsigned long long)st_res.lang_code,
        st_res.rc_setsys, st_res.rc_fw, st_res.fw_str, st_res.rc_color, st_res.color_id,
        st_res.rc_set_ils, st_res.rc_get_ils, st_res.ils_flags,
        st_res.rc_set_lang, st_res.rc_set_reg, st_res.rc_set_nick, st_res.rc_set_lock,
        st_res.rc_set_eula, st_res.rc_get_eula, st_res.eula_cnt, st_res.eula_ver);
    dbg("[nx2_loader] === FAST BOOT READY (nx2:ldr stays alive) ===\n");
    for (;;) {
        svcSleepThread(60000000000ULL);
    }
    return 0;
#endif
}
