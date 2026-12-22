#include <switch.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x400000;

void __appInit(void) {}
void __appExit(void) {}

#define MAX_HANDLES     64
#define MAX_DOMAINS     32
#define MAX_DOM_OBJS    64
#define MAX_PROCS       64
#define MAX_REDIRS      32
#define RECV_STATIC_SZ  0x8000

typedef enum {
    PORT_PM_BM     = 0,
    PORT_PM_INFO   = 1,
    PORT_PM_SHELL  = 2,
    PORT_PM_DMNT   = 3,
    PORT_LDR_SHEL  = 4,
    PORT_LDR_PM    = 5,
    PORT_NCM       = 6,
    PORT_LR        = 7,
    PORT_GPIO      = 8,
    PORT_ETH_ND    = 9,
    PORT_WLAN_ND   = 10,
    PORT_WLAN      = 11,
    PORT_BT_SYS    = 12,
    PORT_HID_SYS   = 13,
    PORT_GSV_S4    = 14,
    PORT_HID       = 15,
    PORT_GSV_S3    = 16,
    PORT_VI2_M2    = 17,
    PORT_VI2_M1    = 18,
    PORT_DISP_OMM  = 19,
    PORT_APM_SYS   = 20,
    PORT_BPC       = 21,
    PORT_LBL       = 22,
    PORT_TC        = 23,
    PORT_AUDCTL    = 24,
    PORT_CEC_MGR   = 25,
    PORT_DP2HDMI   = 26,
    PORT_HDCP      = 27,
    PORT_USB_DOCK  = 28,
    PORT_USB_HS    = 29,
    PORT_USB_OBSV  = 30,
    PORT_APM_AM    = 31,
    PORT_AUD_A     = 32,
    PORT_AUD_D     = 33,
    PORT_CAM_M     = 34,
    PORT_HIDC_S    = 35,
    PORT_IRS_SYS   = 36,
    PORT_NVDRV_S   = 37,
    PORT_NVGEM_C   = 38,
    PORT_NVGEM_CD  = 39,
    PORT_CLKRST    = 40,
    PORT_PCIE_LOG  = 41,
    PORT_PSM       = 42,
    PORT_AUDDMG_U  = 43,
    PORT_AUDSMX_U  = 44,
    PORT_LDR_CMPT  = 45,
    PORT_DISP_S    = 46,
    PORT_AUD_U     = 47,
    PORT_CAM_S     = 48,
    PORT_CHAT_A    = 49,
    PORT_CHAT_SA   = 50,
    PORT_CHAT_SP   = 51,
    PORT_STPL_SYS  = 52,
    PORT_NVDRV_A   = 53,
    PORT_GSV_GPU   = 54,
    PORT_FATAL_SPY = 55,
    PORT_APPLET_AE = 58, 
    PORT_APPLET_OE = 59,
    PORT_FATAL_U   = 60,
    KIND_SESSION   = 56,
} SessKind;

typedef enum {
    OBJ_NONE     = 0,
    OBJ_PM_BM    = 1,
    OBJ_PM_INFO  = 2,
    OBJ_PM_SHELL = 3,
    OBJ_PM_DMNT  = 4,
    OBJ_LDR_SHEL = 5,
    OBJ_LDR_PM   = 6,
    OBJ_NCM      = 7,
    OBJ_NCM_CS   = 8,
    OBJ_NCM_DB   = 9,
    OBJ_LR       = 10,
    OBJ_LR_LOC   = 11,
    OBJ_LR_REG   = 12,
    OBJ_LR_AOC   = 13,
    OBJ_GPIO     = 14,
    OBJ_GPIO_PAD = 15,
    OBJ_ANIF_CREATOR = 16,
    OBJ_ANIF_DRV     = 17,
    OBJ_WLAN_ROOT    = 18,
    OBJ_WLAN_GEN     = 19,
    OBJ_BTSYS_ACC    = 20,
    OBJ_BTSYS_SRV    = 21,
    OBJ_ANIF_IF      = 22,
    OBJ_HID_SYS      = 23,
    OBJ_GSV_S4       = 24,
    OBJ_GSV_S4_SESS  = 25,
    OBJ_GSV_S4_SUB   = 26,
    OBJ_GSV_S4_CHAN  = 27,
    OBJ_HID          = 28,
    OBJ_HID_APPLET_RES = 29,
    OBJ_VI2_M2       = 30,
    OBJ_VI2_M1       = 31,
    OBJ_VI2_DISP     = 32,
    OBJ_DISP_OMM     = 33,
    OBJ_APM_SYS      = 34,
    OBJ_BPC          = 35,
    OBJ_LBL          = 36,
    OBJ_TC           = 37,
    OBJ_AUDCTL       = 38,
    OBJ_CEC_MGR      = 39,
    OBJ_DP2HDMI      = 40,
    OBJ_HDCP         = 41,
    OBJ_USB_DOCK     = 42,
    OBJ_USB_HS       = 43,
    OBJ_USB_OBSV     = 44,
    OBJ_USB_DOCK_SESS = 45,
    OBJ_DISP_OMM_SESS = 46,
    OBJ_CEC_SESS      = 47,
    OBJ_USB_OBSV_SESS = 48,
    OBJ_USB_HS_SESS   = 49,
    OBJ_APM_AM        = 50,
    OBJ_AUD_A         = 51,
    OBJ_AUD_D         = 52,
    OBJ_CAM_M         = 53,
    OBJ_HIDC_S        = 54,
    OBJ_IRS_SYS       = 55,
    OBJ_NVDRV_S       = 56,
    OBJ_NVGEM_C       = 57,
    OBJ_NVGEM_CD      = 58,
    OBJ_CLKRST        = 59,
    OBJ_PCIE_LOG      = 60,
    OBJ_PSM           = 61,
    OBJ_AUDDMG_U      = 62,
    OBJ_AUDSMX_U      = 63,
    OBJ_LDR_CMPT      = 64,
    OBJ_DISP_S        = 65,
    OBJ_AUD_U         = 66,
    OBJ_CAM_S         = 67,
    OBJ_CHAT_A        = 68,
    OBJ_CHAT_SA       = 69,
    OBJ_CHAT_SP       = 70,
    OBJ_STPL_SYS      = 71,
    OBJ_NVDRV_A       = 72,
    OBJ_HID_SYS_1100  = 73,
    OBJ_GSV_GPU       = 74,
    OBJ_GSV_200       = 75,
    OBJ_GSV_141       = 76,
    OBJ_GSV_SYNC      = 77,
    OBJ_HID_VIB_LIST  = 78,
    OBJ_AUDDMG_SESS   = 79,
    OBJ_AUDSMX_SESS   = 80,
    OBJ_AUDSMX_STREAM = 81,
    OBJ_AUDREN_MGR    = 82,
    OBJ_AUDREN_SESS   = 83,
    OBJ_AUDDEV        = 84,
    OBJ_AUDOUT_MGR    = 85,
    OBJ_AUDOUT_SESS   = 86,
    OBJ_CHAT_SA_C1    = 87,
    OBJ_CHAT_SA_GC1   = 88,
    OBJ_CHAT_SA_C2    = 89,
    OBJ_CHAT_SA_GC2   = 90,
    OBJ_GSV_CAMERA    = 91,
    OBJ_CAM_S_SESS    = 92,
    OBJ_GSV_CHAT      = 93,
    OBJ_DISP_S_SESS   = 94,
    OBJ_FATAL_SPY     = 95,
    OBJ_FATAL_U       = 119,
    OBJ_CHAT_A_CHILD  = 96,
    OBJ_CHAT_A_GC     = 97,
    OBJ_CHAT_SP_C3    = 98,
    OBJ_CHAT_SP_C4    = 99,
    OBJ_APPLET_AE     = 100,
    OBJ_APPLET_OE     = 101,
    OBJ_APPLET_PROXY  = 102,
    OBJ_APPLET_ACC    = 103,
    OBJ_CS_GETTER     = 104,
    OBJ_SELF_CTRL     = 105,
    OBJ_WIN_CTRL      = 106,
    OBJ_AUDIO_CTRL    = 107,
    OBJ_DISP_CTRL     = 108,
    OBJ_PROC_WIND     = 109,
    OBJ_LIB_CREATOR   = 110,
    OBJ_SELF_ACC      = 111,
    OBJ_APPLET_CFUNC  = 112,
    OBJ_HOME_MENU_FN  = 113,
    OBJ_GLOBAL_STATE  = 114,
    OBJ_SPC_FUNC      = 115,
    OBJ_ALT_FUNC      = 116,
    OBJ_GENERIC       = 117,
    OBJ_STORAGE       = 118,
} ObjType;

typedef struct {
    ObjType type;
    u8      storage_id;
    u64     client_pid;
    u16     istore; /* IStore index + 1 (OBJ_STORAGE instances) */
} PmObj;

typedef struct {
    bool  used;
    u32   refcnt;
    PmObj objs[MAX_DOM_OBJS];
} DomainTable;

typedef struct {
    Handle       handle;
    int          kind;
    PmObj        root_obj;
    DomainTable *dom;
    Handle       evt_w;   /* write end of the csg message event (NX2 910) */
    u32          csg_seq; /* ReceiveMessage pump state */
} SessionSlot;

typedef struct {
    SessionSlot slots[MAX_HANDLES];
    s32         slot_count;
    s32         peak_handles;
    DomainTable domains[MAX_DOMAINS];
    u8          recv_static0[RECV_STATIC_SZ] __attribute__((aligned(0x10)));
    u8          recv_static1[RECV_STATIC_SZ] __attribute__((aligned(0x10)));
    u8          send_static0[RECV_STATIC_SZ] __attribute__((aligned(0x10)));
    const char *label;
} ServerCtx;

typedef struct {
    bool used;
    u64  pid;
    u64  program_id;
    u8   storage_id;
} TrackedProc;

typedef struct {
    bool used;
    u8   storage_id;
    u64  tid;
    char path[FS_MAX_PATH];
} PathRedir;

static ServerCtx   g_pm_ctx  = { .label = "pm_nx2" };
static ServerCtx   g_ncm_ctx = { .label = "ncm_nx2" };
static ServerCtx   g_vi_ctx  = { .label = "vi_nx2" };
static ServerCtx   g_am_ctx  = { .label = "am_nx2" };
static ServerCtx   g_app_ctx = { .label = "app_nx2" };
static ServerCtx   g_gpu_ctx = { .label = "gpu_nx2" };
static Mutex       g_state_mtx;
static TrackedProc g_procs[MAX_PROCS];
static PathRedir   g_redirs[MAX_REDIRS];
static u32         g_boot_mode = 0; /* PmBootMode_Normal */
static u64         g_app_pid = 0;
static Handle      g_proc_wev = INVALID_HANDLE, g_proc_rev = INVALID_HANDLE;
static Handle      g_boot_fin_wev = INVALID_HANDLE, g_boot_fin_rev = INVALID_HANDLE;
static Handle      g_anif_wev = INVALID_HANDLE, g_anif_rev = INVALID_HANDLE;
static u64         g_gpu_bridge_va = 0ULL;
static Handle      g_hid_shmem = INVALID_HANDLE;
static HidSharedMemory *g_hid_shm = NULL;
static u32         g_hid_last_seq = 0U;
static u64         g_hid_sample = 1ULL;
static u64         g_touch_sample = 1ULL;
static u64         g_gesture_sample = 1ULL;
static u64         g_gesture_ctx = 1ULL;
static u32         g_touch_res_w = 1280U;
static u32         g_touch_res_h = 720U;
static bool        g_touch_init_done = false;
static bool        g_touch_hw_down = false;
static bool        g_touch_active = false;
static bool        g_touch_ending = false;
static u32         g_touch_hw_x = 0U;
static u32         g_touch_hw_y = 0U;
static u32         g_touch_finger_id = 0U;
static u32         g_touch_start_x = 0U;
static u32         g_touch_start_y = 0U;
static u32         g_touch_last_x = 0U;
static u32         g_touch_last_y = 0U;
static u64         g_touch_press_tick = 0ULL;
static u64         g_npad_hw_btns = 0ULL;
static u64         g_npad_latched_btns = 0ULL;
static u64         g_npad_sent_btns = 0ULL;
static u64         g_npad_press_tick = 0ULL;
static s32         g_npad_lx = 0;
static s32         g_npad_ly = 0;
static s32         g_npad_sent_lx = 0;
static s32         g_npad_sent_ly = 0;
static u32         g_hid_in_logs = 0U;
static Mutex       g_hid_mtx;

/* HLE log level.
 *
 * HLE_LOG_LEVEL=1 (the default, and the behaviour every previous boot used):
 * every dbg() call reaches svcOutputDebugString.
 * HLE_LOG_LEVEL=0 keeps the milestones (process launches, faults, ERPT dumps)
 * but drops the per-IPC chatter, which is what dominates the serial volume.
 * The level is baked into the KIP at build time so the two variants can be
 * booted back to back and compared on the bench; nothing else changes. */
#ifndef HLE_LOG_LEVEL
#define HLE_LOG_LEVEL 1
#endif

#if HLE_LOG_LEVEL == 0
/* Prefixes dropped when HLE_LOG_LEVEL == 0. Chosen from the measured log
 * volume of a boot (fs_nx2/sm_nx2/gsv:* dominate, see bench REPORT.md). */
static const char *const kQuietDroppedTags[] = {
    "[gsv:sync]", "[gsv:200]", "[gsv:gpu]", "[gpu:sem]", "[gpu:pb]",
    "[nvdrv:s]", "[rtc]", "[hid:in]", "[hid:npad]", "[hid:touch]",
    "[hid:sys]", "[sm_nx2] Register", "[sm_nx2] Unregister",
    "[fs_nx2] FS::", "[fs_nx2] File",
};

static int dbg_tag_dropped(const char *buf) {
    for (size_t i = 0U; i < sizeof(kQuietDroppedTags) / sizeof(kQuietDroppedTags[0]); i++) {
        const size_t l = strlen(kQuietDroppedTags[i]);
        if (strncmp(buf, kQuietDroppedTags[i], l) == 0) {
            return 1;
        }
    }
    return 0;
}
#endif

static void dbg(const char *fmt, ...) {
    char buf[512];
    va_list va;
    va_start(va, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);
    if (n > 0) {
#if HLE_LOG_LEVEL == 0
        if (dbg_tag_dropped(buf)) {
            return;
        }
#endif
        size_t len = (size_t)n;
        if (len >= sizeof(buf)) len = sizeof(buf) - 1;
        svcOutputDebugString(buf, len);
    }
}

/* -------------------------------------------------------------------------- */
/* Tracked process registry                                                   */
/* -------------------------------------------------------------------------- */
static void track_proc(u64 pid, u64 tid, u8 storage_id) {
    if (pid == 0ULL) return;
    mutexLock(&g_state_mtx);
    int free_idx = -1;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].used && g_procs[i].pid == pid) {
            g_procs[i].program_id = tid;
            g_procs[i].storage_id = storage_id;
            if ((tid & 0xFFFFFFFFFFFF0000ULL) == 0x0100000000010000ULL) {
                g_app_pid = pid;
            }
            mutexUnlock(&g_state_mtx);
            return;
        }
        if (!g_procs[i].used && free_idx < 0) free_idx = i;
    }
    if (free_idx >= 0) {
        g_procs[free_idx] = (TrackedProc){
            .used = true,
            .pid = pid,
            .program_id = tid,
            .storage_id = storage_id,
        };
        if ((tid & 0xFFFFFFFFFFFF0000ULL) == 0x0100000000010000ULL) {
            g_app_pid = pid;
        }
    }
    mutexUnlock(&g_state_mtx);
}

static bool lookup_tid_by_pid(u64 pid, u64 *out_tid) {
    mutexLock(&g_state_mtx);
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].used && g_procs[i].pid == pid) {
            *out_tid = g_procs[i].program_id;
            mutexUnlock(&g_state_mtx);
            return true;
        }
    }
    mutexUnlock(&g_state_mtx);
    return false;
}

static bool lookup_pid_by_tid(u64 tid, u64 *out_pid) {
    mutexLock(&g_state_mtx);
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].used && g_procs[i].program_id == tid) {
            *out_pid = g_procs[i].pid;
            mutexUnlock(&g_state_mtx);
            return true;
        }
    }
    mutexUnlock(&g_state_mtx);
    return false;
}

static void set_redir(u8 storage_id, u64 tid, const char *path) {
    if (!path) return;
    mutexLock(&g_state_mtx);
    int free_idx = -1;
    for (int i = 0; i < MAX_REDIRS; i++) {
        if (g_redirs[i].used && g_redirs[i].storage_id == storage_id && g_redirs[i].tid == tid) {
            snprintf(g_redirs[i].path, sizeof(g_redirs[i].path), "%s", path);
            mutexUnlock(&g_state_mtx);
            return;
        }
        if (!g_redirs[i].used && free_idx < 0) free_idx = i;
    }
    if (free_idx >= 0) {
        g_redirs[free_idx].used = true;
        g_redirs[free_idx].storage_id = storage_id;
        g_redirs[free_idx].tid = tid;
        snprintf(g_redirs[free_idx].path, sizeof(g_redirs[free_idx].path), "%s", path);
    }
    mutexUnlock(&g_state_mtx);
}

static void erase_redir(u8 storage_id, u64 tid) {
    mutexLock(&g_state_mtx);
    for (int i = 0; i < MAX_REDIRS; i++) {
        if (g_redirs[i].used && g_redirs[i].storage_id == storage_id && g_redirs[i].tid == tid) {
            memset(&g_redirs[i], 0, sizeof(g_redirs[i]));
        }
    }
    mutexUnlock(&g_state_mtx);
}

static void resolve_program_path(u8 storage_id, u64 tid, char out[FS_MAX_PATH]) {
    mutexLock(&g_state_mtx);
    for (int i = 0; i < MAX_REDIRS; i++) {
        if (g_redirs[i].used && (storage_id == 0 || g_redirs[i].storage_id == storage_id) &&
            g_redirs[i].tid == tid) {
            snprintf(out, FS_MAX_PATH, "%s", g_redirs[i].path);
            mutexUnlock(&g_state_mtx);
            return;
        }
    }
    mutexUnlock(&g_state_mtx);
    const char *pfx = (storage_id == 4) ? "@SdCardContent" :
                      (storage_id == 5) ? "@UserContent" : "@SystemContent";
    snprintf(out, FS_MAX_PATH, "%s://registered/%016llx.nca", pfx, (unsigned long long)tid);
}

/* -------------------------------------------------------------------------- */
/* Session & Domain table helpers                                             */
/* -------------------------------------------------------------------------- */
static DomainTable *alloc_domain(ServerCtx *ctx, const PmObj *root_obj) {
    for (int i = 0; i < MAX_DOMAINS; i++) {
        if (!ctx->domains[i].used) {
            memset(&ctx->domains[i], 0, sizeof(ctx->domains[i]));
            ctx->domains[i].used = true;
            ctx->domains[i].refcnt = 1U;
            if (root_obj) ctx->domains[i].objs[1] = *root_obj;
            return &ctx->domains[i];
        }
    }
    return NULL;
}

static s32 add_slot(ServerCtx *ctx, Handle h, int kind, const PmObj *root_obj, DomainTable *dom) {
    if (ctx->slot_count >= MAX_HANDLES) {
        dbg("[%s] ERROR: MAX_HANDLES reached!\n", ctx->label);
        svcCloseHandle(h);
        return -1;
    }
    s32 idx = ctx->slot_count++;
    if (ctx->slot_count > ctx->peak_handles) {
        ctx->peak_handles = ctx->slot_count;
        if (ctx->peak_handles >= 40 && (ctx->peak_handles % 8 == 0 || ctx->peak_handles >= 56)) {
            dbg("[%s] active handles peak=%d/%d\n", ctx->label, ctx->peak_handles, MAX_HANDLES);
        }
    }
    memset(&ctx->slots[idx], 0, sizeof(ctx->slots[idx]));
    ctx->slots[idx].handle = h;
    ctx->slots[idx].kind = kind;
    if (root_obj) ctx->slots[idx].root_obj = *root_obj;
    ctx->slots[idx].dom = dom;
    if (dom) dom->refcnt++;
    return idx;
}

static void remove_slot(ServerCtx *ctx, s32 idx) {
    if (idx < 0 || idx >= ctx->slot_count) return;
    if (ctx->slots[idx].dom) {
        if (ctx->slots[idx].dom->refcnt > 0U) ctx->slots[idx].dom->refcnt--;
        if (ctx->slots[idx].dom->refcnt == 0U) {
            memset(ctx->slots[idx].dom, 0, sizeof(*ctx->slots[idx].dom));
        }
    }
    svcCloseHandle(ctx->slots[idx].handle);
    for (s32 i = idx; i + 1 < ctx->slot_count; i++) {
        ctx->slots[i] = ctx->slots[i + 1];
    }
    ctx->slot_count--;
}

static u32 alloc_dom_obj(DomainTable *dom, const PmObj *obj) {
    if (!dom) return 0;
    for (u32 id = 2; id < MAX_DOM_OBJS; id++) {
        if (dom->objs[id].type == OBJ_NONE) {
            dom->objs[id] = *obj;
            return id;
        }
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* HIPC / CMIF framing helpers                                                */
/* -------------------------------------------------------------------------- */
static void install_recv_list_only(ServerCtx *ctx, void *tls) {
    memset(tls, 0, 0x40);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = 0,
        .num_data_words = 0,
        .num_recv_statics = 2);
    r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
    r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
}

static void build_cmif_reply_ex(ServerCtx *ctx, void *tls, bool is_domain, Result res,
                                u32 ncopy, const Handle *copy_hs, Handle move_h, u32 out_obj_id,
                                const void *send_ptr, size_t send_ptr_sz,
                                u32 extra_words, const u32 *extra) {
    u32 nstat = (send_ptr && send_ptr_sz > 0) ? 1U : 0U;
    /* NX1 CMIF: domain replies forbid MOVE handles (kernel drops them, the
     * client reads 0). Serve move requests as COPY handles inside a domain:
     * the server keeps its end (leaked deliberately), the client gets a real
     * published handle. */
    int move_via_copy = (is_domain && move_h != INVALID_HANDLE);
    if (move_via_copy && ncopy < 2U) {
        Handle cs = move_h;
        move_h = INVALID_HANDLE;
        /* prepend our handle to the (usually empty) copy list */
        if (ncopy == 0U) { copy_hs = NULL; }
        static Handle dom_copy[2];
        dom_copy[0] = cs;
        if (ncopy == 1U && copy_hs) dom_copy[1] = *copy_hs;
        if (!copy_hs) ncopy = 1U;
        else ncopy = 2U;
        copy_hs = dom_copy;
    }
    u32 nmove = (!is_domain && move_h != INVALID_HANDLE) ? 1U : 0U;
    u32 nobj  = (is_domain && out_obj_id != 0U) ? 1U : 0U;
    u32 dom_words = is_domain ? 4U : 0U;

    if (nstat) {
        if (send_ptr_sz > sizeof(ctx->send_static0)) send_ptr_sz = sizeof(ctx->send_static0);
        memcpy(ctx->send_static0, send_ptr, send_ptr_sz);
    }

    HipcRequest pre = hipcMakeRequestInline(tls,
        .type = 0,
        .num_send_statics = nstat,
        .num_copy_handles = ncopy,
        .num_move_handles = nmove,
        .num_data_words = 1);
    uintptr_t data_off = (uintptr_t)pre.data_words - (uintptr_t)tls;
    uintptr_t aligned_off = (data_off + 15ULL) & ~15ULL;
    u32 pad_u32 = (u32)((aligned_off - data_off) / 4ULL);

    memset(tls, 0, 0x100);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = 0,
        .num_send_statics = nstat,
        .num_copy_handles = ncopy,
        .num_move_handles = nmove,
        .num_data_words = pad_u32 + dom_words + 4U + extra_words + nobj + 4U,
        .num_recv_statics = 2);
    for (u32 i = 0; i < ncopy; i++) {
        r.copy_handles[i] = copy_hs[i];
    }
    if (nmove) r.move_handles[0] = move_h;
    if (nstat) r.send_statics[0] = hipcMakeSendStatic(ctx->send_static0, send_ptr_sz, 0U);

    u32 *base = r.data_words + pad_u32;
    if (is_domain) {
        base[0] = nobj;
        base[1] = 0U;
        base[2] = 0U;
        base[3] = 0U;
        base += 4;
    }
    base[0] = CMIF_OUT_HEADER_MAGIC;
    base[1] = 0U;
    base[2] = (u32)res;
    base[3] = 0U;
    for (u32 i = 0; i < extra_words; i++) {
        base[4U + i] = extra[i];
    }
    if (nobj) {
        base[4U + extra_words] = out_obj_id;
    }

    r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
    r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
}

static void build_cmif_reply_full(ServerCtx *ctx, void *tls, bool is_domain, Result res,
                                  Handle copy_h, Handle move_h, u32 out_obj_id,
                                  const void *send_ptr, size_t send_ptr_sz,
                                  u32 extra_words, const u32 *extra) {
    u32 ncopy = (copy_h != INVALID_HANDLE) ? 1U : 0U;
    build_cmif_reply_ex(ctx, tls, is_domain, res, ncopy, &copy_h, move_h, out_obj_id,
                        send_ptr, send_ptr_sz, extra_words, extra);
}

static void reply_simple(ServerCtx *ctx, void *tls, SessionSlot *slot, Result rc,
                         u32 extra_words, const u32 *extra) {
    build_cmif_reply_full(ctx, tls, slot->dom != NULL, rc,
                          INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, extra_words, extra);
}

static void build_tipc_reply_moves(ServerCtx *ctx, void *tls, u32 type, Result rc,
                                   u32 nmove, const Handle *moves,
                                   u32 extra_words, const u32 *extra) {
    memset(tls, 0, 0x100);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = type,
        .num_move_handles = nmove,
        .num_data_words = 1U + extra_words,
        .num_recv_statics = 2);
    for (u32 i = 0; i < nmove; i++) r.move_handles[i] = moves[i];
    r.data_words[0] = (u32)rc;
    for (u32 i = 0; i < extra_words; i++) {
        r.data_words[1U + i] = extra ? extra[i] : 0U;
    }
    r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
    r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
}

static void build_tipc_reply(ServerCtx *ctx, void *tls, u32 type, Result rc,
                             Handle move_h, u32 extra_words, const u32 *extra) {
    if (move_h != INVALID_HANDLE) {
        build_tipc_reply_moves(ctx, tls, type, rc, 1U, &move_h, extra_words, extra);
    } else {
        build_tipc_reply_moves(ctx, tls, type, rc, 0U, NULL, extra_words, extra);
    }
}

static void close_req_handles(const HipcParsedRequest *req) {
    if (req->data.copy_handles) {
        for (u32 i = 0; i < req->meta.num_copy_handles; i++) {
            if (req->data.copy_handles[i] != INVALID_HANDLE) {
                svcCloseHandle(req->data.copy_handles[i]);
            }
        }
    }
    if (req->data.move_handles) {
        for (u32 i = 0; i < req->meta.num_move_handles; i++) {
            if (req->data.move_handles[i] != INVALID_HANDLE) {
                svcCloseHandle(req->data.move_handles[i]);
            }
        }
    }
}

static void reply_copy_handle(ServerCtx *ctx, void *tls, SessionSlot *slot, Result rc, Handle copy_h) {
    build_cmif_reply_full(ctx, tls, slot->dom != NULL, rc,
                          copy_h, INVALID_HANDLE, 0U, NULL, 0U, 0U, NULL);
}

static void reply_move_handle(ServerCtx *ctx, void *tls, SessionSlot *slot, Result rc, Handle move_h) {
    build_cmif_reply_full(ctx, tls, slot->dom != NULL, rc,
                          INVALID_HANDLE, move_h, 0U, NULL, 0U, 0U, NULL);
}

static void reply_child_obj(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *child) {
    if (slot->dom != NULL) {
        u32 oid = alloc_dom_obj(slot->dom, child);
        if (oid == 0U) {
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        }
        build_cmif_reply_full(ctx, tls, true, 0U, INVALID_HANDLE, INVALID_HANDLE, oid, NULL, 0U, 0U, NULL);
    } else {
        Handle srv = INVALID_HANDLE, cli = INVALID_HANDLE;
        Result rc = svcCreateSession(&srv, &cli, 0U, 0ULL);
        if (R_FAILED(rc)) {
            reply_simple(ctx, tls, slot, rc, 0U, NULL);
            return;
        }
        if (add_slot(ctx, srv, KIND_SESSION, child, NULL) < 0) {
            svcCloseHandle(cli);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        }
        reply_move_handle(ctx, tls, slot, 0U, cli);
    }
}

static void reply_child_obj_extra(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *child,
                                  u32 extra_words, const u32 *extra) {
    if (slot->dom != NULL) {
        u32 oid = alloc_dom_obj(slot->dom, child);
        if (oid == 0U) {
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        }
        build_cmif_reply_full(ctx, tls, true, 0U, INVALID_HANDLE, INVALID_HANDLE, oid, NULL, 0U,
                              extra_words, extra);
    } else {
        Handle srv = INVALID_HANDLE, cli = INVALID_HANDLE;
        Result rc = svcCreateSession(&srv, &cli, 0U, 0ULL);
        if (R_FAILED(rc)) {
            reply_simple(ctx, tls, slot, rc, 0U, NULL);
            return;
        }
        if (add_slot(ctx, srv, KIND_SESSION, child, NULL) < 0) {
            svcCloseHandle(cli);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        }
        build_cmif_reply_full(ctx, tls, false, 0U, INVALID_HANDLE, cli, 0U, NULL, 0U,
                              extra_words, extra);
    }
}

static const void *get_in_buf_at(const HipcParsedRequest *req, u32 idx, size_t *out_sz) {
    if (idx < req->meta.num_send_buffers) {
        size_t sz = hipcGetBufferSize(&req->data.send_buffers[idx]);
        if (sz > 0) {
            *out_sz = sz;
            return hipcGetBufferAddress(&req->data.send_buffers[idx]);
        }
    }
    if (idx < req->meta.num_send_statics) {
        size_t sz = hipcGetStaticSize(&req->data.send_statics[idx]);
        if (sz > 0) {
            *out_sz = sz;
            return hipcGetStaticAddress(&req->data.send_statics[idx]);
        }
    }
    *out_sz = 0;
    return NULL;
}

static const void *get_in_buf(const HipcParsedRequest *req, size_t *out_sz) {
    return get_in_buf_at(req, 0U, out_sz);
}

static void *get_out_buf(const HipcParsedRequest *req, size_t *out_sz) {
    if (req->meta.num_recv_buffers > 0) {
        *out_sz = hipcGetBufferSize(&req->data.recv_buffers[0]);
        return hipcGetBufferAddress(&req->data.recv_buffers[0]);
    }
    if (req->meta.num_exch_buffers > 0) {
        *out_sz = hipcGetBufferSize(&req->data.exch_buffers[0]);
        return hipcGetBufferAddress(&req->data.exch_buffers[0]);
    }
    *out_sz = 0;
    return NULL;
}

/* Write to client B/W buffer if present, else reply with C/X send_static. */
static void reply_out_buf_or_static(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                    const HipcParsedRequest *req, Result rc,
                                    const void *data, size_t size,
                                    u32 extra_words, const u32 *extra) {
    size_t bsz = 0;
    void *ob = get_out_buf(req, &bsz);
    if (ob && bsz > 0) {
        if (R_SUCCEEDED(rc) && data && size > 0) {
            size_t n = (size < bsz) ? size : bsz;
            memcpy(ob, data, n);
            if (bsz > n) memset((u8 *)ob + n, 0, bsz - n);
        }
        reply_simple(ctx, tls, slot, rc, extra_words, extra);
        return;
    }
    if (R_SUCCEEDED(rc) && data && size > 0) {
        build_cmif_reply_full(ctx, tls, slot->dom != NULL, rc,
                              INVALID_HANDLE, INVALID_HANDLE, 0U,
                              data, size, extra_words, extra);
    } else {
        reply_simple(ctx, tls, slot, rc, extra_words, extra);
    }
}

/* -------------------------------------------------------------------------- */
/* Applet IStorage instances (PopInData CommonArguments, window storage)      */
/* -------------------------------------------------------------------------- */
#define ISTORE_MAX 24
typedef struct {
    int used;
    u32 size;
    u8  data[0x200];
} IStore;
static IStore g_istore[ISTORE_MAX];

static int istore_alloc(const void *buf, u32 sz) {
    for (int i = 0; i < ISTORE_MAX; i++) {
        if (!g_istore[i].used) {
            g_istore[i].used = 1;
            g_istore[i].size = (sz < sizeof(g_istore[i].data)) ? sz : sizeof(g_istore[i].data);
            memcpy(g_istore[i].data, buf, g_istore[i].size);
            return i;
        }
    }
    return -1;
}

/* nn::applet::AppletId from program id (low 24 bits on Switch 2). */
static u32 applet_id_for_tid(u64 tid) {
    switch (tid & 0xFFFFFFULL) {
        case 0x0100CULL: return 2U;   /* OverlayApplet   */
        case 0x01000ULL: return 3U;   /* SystemAppletMenu */
        case 0x01012ULL: return 4U;   /* SystemApplication */
        default: break;
    }
    return 0x20U; /* generic library-applet id */
}

/* Applet events that must stay signaled (sleep-lock, wakeup) are re-armed on
 * every pm IPC: one-shot KEvent + multi-thread waiters otherwise deadlock
 * (pin app 1000 blocks on the second waiter of the cmd13 event). */
static Handle g_hb_wev[96];
static u32 g_hb_count;
static void heartbeat_signal(void) {
    for (u32 i = 0; i < g_hb_count; i++) {
        if (g_hb_wev[i] != INVALID_HANDLE) svcSignalEvent(g_hb_wev[i]);
    }
}

static Handle event_new(bool presignaled) {
    Handle w = INVALID_HANDLE, r = INVALID_HANDLE;
    if (R_FAILED(svcCreateEvent(&w, &r))) return 0;
    if (presignaled) {
        svcSignalEvent(w); /* write end leaked on purpose */
        svcSignalEvent(w); /* 2-deep: multiple waiter threads */
        if (g_hb_count < 96U) g_hb_wev[g_hb_count++] = w;
    } else {
        /* keep write end leaked so the event never fires */
    }
    return r;
}

/* PopInData served once per process. */
static u64 g_acc_served[12];
static bool acc_is_served(u64 pid) {
    for (unsigned i = 0; i < 12; i++) if (g_acc_served[i] == pid && pid != 0) return true;
    return false;
}
static void acc_mark_served(u64 pid) {
    for (unsigned i = 0; i < 12; i++) if (g_acc_served[i] == 0) { g_acc_served[i] = pid; return; }
}

/* ILibraryAppletSelfAccessor (switchbrew Applet_Manager services). */
static void handle_self_acc(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *obj,
                            const HipcParsedRequest *req, u32 cmd_id,
                            const u8 *raw, u32 raw_bytes) {
    (void)req; (void)raw; (void)raw_bytes;
    u64 tid = 0;
    lookup_tid_by_pid(obj->client_pid, &tid);
    const u32 aid = applet_id_for_tid(tid);
    dbg("[self_acc] cmd=%u aid=%u\n", cmd_id, aid);
    switch (cmd_id) {
        case 0: { /* PopInData -> IStorage(CommonArguments v1, 0x20) */
            if (acc_is_served(obj->client_pid)) {
                reply_simple(ctx, tls, slot, 0x680U, 0U, NULL);
                return;
            }
            acc_mark_served(obj->client_pid);
            u8 cargs[0x20];
            memset(cargs, 0, sizeof(cargs));
            u32 *w32 = (u32 *)cargs;
            w32[0] = 1U;       /* CommonArguments version */
            w32[1] = 0x20U;    /* CommonArguments size */
            w32[2] = 0x10000U; /* library applet (API) version */
            w32[3] = 0U;       /* theme color */
            cargs[0x10] = 1U;  /* play startup sound */
            u64 *w64 = (u64 *)cargs;
            w64[3] = 1ULL;     /* system tick */
            int idx = istore_alloc(cargs, 0x20U);
            if (idx < 0) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
                return;
            }
            PmObj child = { .type = OBJ_STORAGE, .client_pid = obj->client_pid,
                            .istore = (u16)(idx + 1) };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 1: /* PushOutData: accept + drop */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 5: { /* GetPopInDataEvent: pre-signaled (data queued) */
            Handle r = event_new(true);
            if (r == 0) { reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL); return; }
            reply_move_handle(ctx, tls, slot, 0U, r);
            return;
        }
        case 11: { /* GetLibraryAppletInfo -> {AppletId, LibraryAppletMode} */
            u32 v[2] = { aid, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 12: case 14: case 18: { /* AppletIdentityInfo {id, pad, pid} */
            u32 v[4] = { aid, 0U, 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 4U, v);
            return;
        }
        case 13: { /* CanUseApplicationCore -> bool false */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 19: { /* GetDesirableKeyboardLayout -> ANSI */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 20: /* PopExtraStorage -> none available */
            reply_simple(ctx, tls, slot, 0x680U, 0U, NULL);
            return;
        case 160: { /* GetLibraryAppletInfoEx [17.0.0+] -> u64 (always 0 on official fw) */
            u32 v[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 30: /* UnpopInData */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
    }
}

/* ISelfController (switchbrew Applet_Manager services). */
static void handle_self_ctrl(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *obj,
                             const HipcParsedRequest *req, u32 cmd_id,
                             const u8 *raw, u32 raw_bytes) {
    (void)obj; (void)req; (void)raw; (void)raw_bytes;
    dbg("[self_ctrl] cmd=%u rb=%u ndw=%u ns=%u nc=%u nm=%u w0=0x%x\n", cmd_id,
        raw_bytes, req->meta.num_data_words,
        req->meta.num_send_statics, req->meta.num_copy_handles,
        req->meta.num_move_handles,
        req->meta.num_data_words && req->data.data_words ? req->data.data_words[0] : 0U);
    switch (cmd_id) {
        case 0: /* Exit -> applet terminates itself */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 9: { /* GetLibraryAppletLaunchableEvent */
            Handle r = event_new(false);
            if (r == 0) { reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL); return; }
            reply_move_handle(ctx, tls, slot, 0U, r);
            return;
        }
        case 40: { /* CreateManagedDisplayLayer -> u64 LayerId */
            u32 v[2] = { 0x10001U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 44: { /* CreateManagedDisplaySeparableLayer -> two u64 LayerIds */
            u32 v[4] = { 0x10002U, 0U, 0x10003U, 0U };
            reply_simple(ctx, tls, slot, 0, 4U, v);
            return;
        }
        case 21: case 22: case 23: { /* screenshot ids -> u64 0 */
            u32 v[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 2000: /* [S2] GetGraphicsSupervisor: no GSV HLE yet. Reply rc=0 with a
                    * garbage handle kills the caller (qlaunch fatalThrow right after).
                    * Report unsupported so callers fall back to the legacy display path. */
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        case 2010: /* [S2] (CSG-nearby) GetCurrentDisplayLayoutRatio-ish: no GSV -> unsupported */
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        default: /* 1 LockExit, 2 UnlockExit, 3/4 FatalSection, 10-20 notifications */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
    }
}

/* IWindowController: mostly no-output setters; cmd 0 GetStorage -> IStorage(0x18 zeros). */
static void handle_win_ctrl(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *obj,
                            const HipcParsedRequest *req, u32 cmd_id,
                            const u8 *raw, u32 raw_bytes) {
    (void)req; (void)raw; (void)raw_bytes;
    dbg("[win_ctrl] cmd=%u\n", cmd_id);
    if (cmd_id == 0U) {
        u8 store[0x18];
        memset(store, 0, sizeof(store));
        int idx = istore_alloc(store, sizeof(store));
        if (idx < 0) {
            reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
            return;
        }
        PmObj child = { .type = OBJ_STORAGE, .client_pid = obj->client_pid,
                        .istore = (u16)(idx + 1) };
        reply_child_obj(ctx, tls, slot, &child);
        return;
    }
    reply_simple(ctx, tls, slot, 0, 0U, NULL);
}

/* IStorage over a g_istore entry. */
static void handle_storage(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *obj,
                           const HipcParsedRequest *req, u32 cmd_id,
                           const u8 *raw, u32 raw_bytes) {
    const int idx = obj->istore ? obj->istore - 1 : -1;
    const u32 size = (idx >= 0 && g_istore[idx].used) ? g_istore[idx].size : 0U;
    dbg("[istore] cmd=%u idx=%d size=%u\n", cmd_id, idx, size);
    switch (cmd_id) {
        case 1: { /* GetSize -> u64 */
            u32 v[2] = { size, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 2: { /* Read(s64 offset, s64 size) -> type-0x16 out buffer */
            u64 off = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            u64 want = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            if (idx < 0 || !g_istore[idx].used || off >= size) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 7), 0U, NULL);
                return;
            }
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            u64 n = size - off;
            if (want && want < n) n = want;
            if (bsz && n > bsz) n = bsz;
            if (ob && bsz > 0) {
                memcpy(ob, g_istore[idx].data + off, (size_t)n);
                if (bsz > n) memset((u8 *)ob + n, 0, bsz - n);
                u32 cnt = (u32)n;
                reply_simple(ctx, tls, slot, 0, 1U, &cnt);
            } else {
                u32 v[2] = { (u32)n, 0U };
                reply_simple(ctx, tls, slot, 0, 2U, v);
            }
            return;
        }
        case 3: /* Write -> accept */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
    }
}

/* -------------------------------------------------------------------------- */
/* Service handlers                                                           */
/* -------------------------------------------------------------------------- */
static void handle_pm_bm(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id) {
    if (cmd_id == 0U) { /* GetBootMode */
        reply_simple(ctx, tls, slot, 0, 1U, &g_boot_mode);
    } else if (cmd_id == 1U) { /* SetMaintenanceBoot */
        g_boot_mode = 1U;
        reply_simple(ctx, tls, slot, 0, 0U, NULL);
    } else if (cmd_id == 2U) { /* Switch 2 pm:bm boot status/reason -> u32 */
        u32 v = 0U;
        reply_simple(ctx, tls, slot, 0, 1U, &v);
    } else {
        dbg("[pm:bm] UNHANDLED cmd=%u\n", cmd_id);
        reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
    }
}

static void handle_pm_info(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id,
                           const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetProgramId(u64 pid) -> u64 program_id */
            u64 pid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            u64 tid = 0ULL;
            if (!lookup_tid_by_pid(pid, &tid)) {
                dbg("[pm:info] GetProgramId(pid=%llu) -> ProcessNotFound\n", (unsigned long long)pid);
                reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
                return;
            }
            u32 words[2];
            memcpy(words, &tid, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }

        case 1:   /* GetAppletCurrentResourceLimitValues */
        case 2: { /* GetAppletPeakResourceLimitValues */
            PmResourceLimitValues lim = {
                .physical_memory = 0x20000000ULL,
                .thread_count = 96,
                .event_count = 96,
                .transfer_memory_count = 32,
                .session_count = 64,
            };
            u32 words[sizeof(lim) / 4];
            memcpy(words, &lim, sizeof(lim));
            reply_simple(ctx, tls, slot, 0, (u32)(sizeof(lim) / 4), words);
            return;
        }

        case 999: { /* Internal nx2_loader helper: RegisterSpawnedProcess(u64 pid, u64 program_id) */
            u64 pid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            u64 tid = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            track_proc(pid, tid, (u8)NcmStorageId_BuiltInSystem);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }

        default:
            dbg("[pm:info] UNHANDLED cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
            return;
    }
}

static bool try_dynamic_launch(u64 tid, u8 storage_id, u64 *out_pid) {
    *out_pid = 0ULL;
    dbg("[pm:shell] try_dyn pre-sm tid=0x%016llx\n", (unsigned long long)tid);
    Service ldr_srv = {0};
    Result rc = smGetService(&ldr_srv, "nx2:ldr");
    dbg("[pm:shell] try_dyn post-sm rc=0x%x tid=0x%016llx\n",
        rc, (unsigned long long)tid);
    if (R_FAILED(rc)) {
        dbg("[pm:shell] smGetService(nx2:ldr) rc=0x%x tid=0x%016llx\n",
            rc, (unsigned long long)tid);
        return false;
    }
    u64 pid = 0ULL;
    rc = serviceDispatchInOut(&ldr_srv, 0, tid, pid);
    dbg("[pm:shell] try_dyn post-dispatch rc=0x%x tid=0x%016llx\n",
        rc, (unsigned long long)tid);
    serviceClose(&ldr_srv);
    serviceClose(&ldr_srv);
    if (R_FAILED(rc) || pid == 0ULL) {
        dbg("[pm:shell] nx2:ldr cmd=0 tid=0x%016llx -> rc=0x%x pid=%llu\n",
            (unsigned long long)tid, rc, (unsigned long long)pid);
        return false;
    }
    track_proc(pid, tid, storage_id);
    *out_pid = pid;
    return true;
}

static void handle_pm_shell(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id,
                            const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:  /* LaunchProgram(u32 launch_flags @0, NcmProgramLocation @8) -> u64 pid */
        case 11: /* LaunchProgramEx(u32 launch_flags @0, NcmProgramLocation @8, u8 extra[64] @24) -> u64 pid */ {
            u32 flags = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            NcmProgramLocation loc;
            memset(&loc, 0, sizeof(loc));
            if (raw_bytes >= 8 + sizeof(loc)) {
                memcpy(&loc, raw + 8, sizeof(loc));
            }
            u64 pid = 0ULL;
            dbg("[pm:shell] LPX entry cmd=%u tid=0x%016llx storage=%u\n",
                cmd_id, (unsigned long long)loc.program_id, loc.storageID);
            bool found = lookup_pid_by_tid(loc.program_id, &pid);
            if (!found && loc.program_id != 0ULL) {
                found = try_dynamic_launch(loc.program_id, loc.storageID, &pid);
            }
            dbg("[pm:shell] LaunchProgram(cmd=%u flags=0x%x tid=0x%016llx storage=%u) -> found=%d pid=%llu\n",
                cmd_id, flags, (unsigned long long)loc.program_id, loc.storageID,
                found ? 1 : 0, (unsigned long long)pid);
            if (!found) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
                return;
            }
            u32 words[2];
            memcpy(words, &pid, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }

        case 1: /* TerminateProcess */
        case 2: /* TerminateProgram */
        case 7: /* BoostSystemMemoryResourceLimit */
        case 8: /* BoostApplicationThreadResourceLimit */
        case 10: /* BoostSystemThreadResourceLimit */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;

        case 3: /* GetProcessEventHandle */
            reply_copy_handle(ctx, tls, slot, 0, g_proc_rev);
            return;

        case 4: { /* GetProcessEventInfo */
            u32 words[4] = {0};
            reply_simple(ctx, tls, slot, 0, 4U, words);
            return;
        }

        case 5: /* NotifyBootFinished */
            dbg("[pm:shell] NotifyBootFinished!\n");
            svcSignalEvent(g_boot_fin_wev);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;

        case 6: { /* GetApplicationProcessIdForShell */
            if (g_app_pid == 0ULL) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
                return;
            }
            u32 words[2];
            memcpy(words, &g_app_pid, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }

        case 9: /* GetBootFinishedEventHandle */
            reply_copy_handle(ctx, tls, slot, 0, g_boot_fin_rev);
            return;

        default:
            dbg("[pm:shell] UNHANDLED cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
            return;
    }
}

static void handle_pm_dmnt(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetJitDebugProcessIdList -> u32 count */
            size_t bsz = 0;
            void *out = get_out_buf(req, &bsz);
            if (out && bsz > 0) memset(out, 0, bsz);
            u32 cnt = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &cnt);
            return;
        }
        case 1: /* StartProcess */
        case 6: /* ClearHook */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 2: { /* GetProcessId(u64 tid) */
            u64 tid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            u64 pid = 0ULL;
            if (!lookup_pid_by_tid(tid, &pid)) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
                return;
            }
            u32 words[2];
            memcpy(words, &pid, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        case 3: /* HookToCreateProcess */
        case 5: /* HookToCreateApplicationProcess */
            reply_copy_handle(ctx, tls, slot, 0, g_proc_rev);
            return;
        case 4: { /* GetApplicationProcessId */
            if (g_app_pid == 0ULL) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
                return;
            }
            u32 words[2];
            memcpy(words, &g_app_pid, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        case 7: { /* GetProgramId(u64 pid) */
            u64 pid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            u64 tid = 0ULL;
            if (!lookup_tid_by_pid(pid, &tid)) {
                reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
                return;
            }
            u32 words[2];
            memcpy(words, &tid, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        default:
            dbg("[pm:dmnt] UNHANDLED cmd=%u\n", cmd_id);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
            return;
    }
}

static void handle_ldr_shel(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id) {
    if (cmd_id == 0U || cmd_id == 1U || cmd_id == 65000U) {
        reply_simple(ctx, tls, slot, 0, 0U, NULL);
    } else {
        dbg("[ldr:shel] UNHANDLED cmd=%u\n", cmd_id);
        reply_simple(ctx, tls, slot, MAKERESULT(9, 1), 0U, NULL);
    }
}

static void handle_ldr_pm(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 1: { /* GetProgramInfo */
            static LoaderProgramInfo info;
            memset(&info, 0, sizeof(info));
            u64 tid = 0ULL;
            if (raw_bytes >= 16) tid = *(const u64 *)(raw + 8);
            if (tid == 0ULL && raw_bytes >= 8) tid = *(const u64 *)raw;
            info.main_thread_priority = 49;
            info.default_cpu_id = 0;
            info.main_thread_stack_size = 0x4000;
            info.program_id = tid;
            reply_out_buf_or_static(ctx, tls, slot, req, 0, &info, sizeof(info), 0U, NULL);
            return;
        }
        case 2: { /* PinProgram -> u64 pin_id */
            u64 pin_id = (raw_bytes >= 8) ? *(const u64 *)raw : 1ULL;
            u32 words[2];
            memcpy(words, &pin_id, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        case 3: /* UnpinProgram */
        case 4: /* SetEnabledProgramVerification */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            dbg("[ldr:pm] UNHANDLED cmd=%u\n", cmd_id);
            reply_simple(ctx, tls, slot, MAKERESULT(9, 1), 0U, NULL);
            return;
    }
}

static void handle_ncm(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                       u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:  /* CreateContentStorage */
        case 1:  /* CreateContentMetaDatabase */
        case 2:  /* VerifyContentStorage */
        case 3:  /* VerifyContentMetaDatabase */
        case 8:  /* CleanupContentMetaDatabase */
        case 9:  /* ActivateContentStorage */
        case 10: /* InactivateContentStorage */
        case 11: /* ActivateContentMetaDatabase */
        case 12: /* InactivateContentMetaDatabase */
        case 13: /* InvalidateRightsIdCache */
        case 15: /* ActivateFsContentStorage */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;

        case 4: { /* OpenContentStorage(u8 storage_id) */
            u8 sid = (raw_bytes >= 1) ? raw[0] : 0U;
            PmObj child = { .type = OBJ_NCM_CS, .storage_id = sid };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 5: { /* OpenContentMetaDatabase(u8 storage_id) */
            u8 sid = (raw_bytes >= 1) ? raw[0] : 0U;
            PmObj child = { .type = OBJ_NCM_DB, .storage_id = sid };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 14: { /* GetMemoryReport */
            size_t bsz = 0;
            void *out = get_out_buf(req, &bsz);
            if (out && bsz > 0) memset(out, 0, bsz);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }

        default:
            dbg("[ncm] UNHANDLED IContentManager cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(5, 1), 0U, NULL);
            return;
    }
}

static void handle_ncm_cs(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          PmObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    (void)obj;
    switch (cmd_id) {
        case 0: { /* GeneratePlaceHolderId -> NcmPlaceHolderId (16B) */
            static u32 s_ph = 1U;
            u32 words[4] = { s_ph++, 0x4E434D32U, 0, 0 };
            reply_simple(ctx, tls, slot, 0, 4U, words);
            return;
        }
        case 5: { /* Has -> u8 */
            u32 has = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &has);
            return;
        }
        case 6:   /* GetPath */
        case 7: { /* GetPlaceHolderPath */
            char path[FS_MAX_PATH];
            memset(path, 0, sizeof(path));
            snprintf(path, sizeof(path), "@SystemContent://registered/0000000000000000.nca");
            reply_out_buf_or_static(ctx, tls, slot, req, 0, path, sizeof(path), 0U, NULL);
            return;
        }
        case 8:   /* CleanupAllPlaceHolder */
        case 13:  /* DisableForcibly */
        case 21:  /* WriteContentForDebug */
        case 24:  /* FlushPlaceHolder */
        case 26:  /* RepairInvalidFileAttribute */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 9:   /* ListPlaceHolder -> s32 out_count */
        case 10: { /* GetContentCount -> s32 */
            u32 cnt = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &cnt);
            return;
        }
        case 11: { /* ListContentId -> s32 out_count */
            u32 cnt = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &cnt);
            return;
        }
        case 12:  /* GetSizeFromContentId -> s64 */
        case 25: { /* GetSizeFromPlaceHolderId -> s64 */
            u32 words[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        case 19:
        case 22: { /* GetFreeSpaceSize -> s64 (1 GiB) */
            u64 sz = 1024ULL * 1024ULL * 1024ULL;
            u32 words[2];
            memcpy(words, &sz, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        case 20:
        case 23: { /* GetTotalSpaceSize -> s64 (2 GiB) */
            u64 sz = 2048ULL * 1024ULL * 1024ULL;
            u32 words[2];
            memcpy(words, &sz, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        default:
            dbg("[ncm] UNHANDLED IContentStorage cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            (void)raw;
            reply_simple(ctx, tls, slot, MAKERESULT(5, 1), 0U, NULL);
            return;
    }
}

static void handle_ncm_db(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          PmObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:  /* Set */
        case 2:  /* Remove */
        case 15: /* Commit */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;

        case 5: { /* List(u8 meta_type@0, u64 id@8, u64 id_min@16, u64 id_max@24, u8 install_type@32) */
            u8 meta_type = (raw_bytes >= 1) ? raw[0] : 0U;
            u64 filter_id = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            u64 id_min = (raw_bytes >= 24) ? *(const u64 *)(raw + 16) : 0ULL;
            u64 id_max = (raw_bytes >= 32) ? *(const u64 *)(raw + 24) : 0ULL;

            size_t bsz = 0;
            NcmContentMetaKey *out = (NcmContentMetaKey *)get_out_buf(req, &bsz);
            u32 max_keys = out ? (u32)(bsz / sizeof(NcmContentMetaKey)) : 0U;
            u32 total = 0U, written = 0U;

            if (obj->storage_id == (u8)NcmStorageId_BuiltInSystem &&
                (meta_type == 0U || meta_type == (u8)NcmContentMetaType_SystemProgram)) {
                mutexLock(&g_state_mtx);
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (!g_procs[i].used) continue;
                    u64 tid = g_procs[i].program_id;
                    if (filter_id != 0ULL && tid != filter_id) continue;
                    if (id_min != 0ULL && tid < id_min) continue;
                    if (id_max != 0ULL && tid > id_max) continue;
                    if (written < max_keys) {
                        memset(&out[written], 0, sizeof(NcmContentMetaKey));
                        out[written].id = tid;
                        out[written].version = (23U << 26);
                        out[written].type = NcmContentMetaType_SystemProgram;
                        out[written].install_type = NcmContentInstallType_Full;
                        written++;
                    }
                    total++;
                }
                mutexUnlock(&g_state_mtx);
            }
            u32 words[2] = { total, written };
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }

        case 7: { /* ListApplication -> (s32 total, s32 written) */
            u32 words[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }

        case 8:   /* Has */
        case 9: { /* HasAll */
            u32 has = 0U;
            if (raw_bytes >= sizeof(NcmContentMetaKey)) {
                const NcmContentMetaKey *k = (const NcmContentMetaKey *)raw;
                u64 dummy = 0ULL;
                if (lookup_pid_by_tid(k->id, &dummy)) has = 1U;
            }
            reply_simple(ctx, tls, slot, 0, 1U, &has);
            return;
        }

        case 18: { /* GetAttributes -> u8 */
            u32 attr = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &attr);
            return;
        }

        case 21: { /* GetPlatform -> u8 (1 = Ounce / Switch 2) */
            u32 plat = 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &plat);
            return;
        }

        case 27: { /* Query u8 flag/check -> u8 false (0) */
            u32 val = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &val);
            return;
        }

        case 6: { /* GetLatestContentMetaKey(u64 id) -> NcmContentMetaKey (16B = 4 words) */
            u64 id = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            u64 dummy = 0ULL;
            if (obj->storage_id == (u8)NcmStorageId_BuiltInSystem && id != 0ULL &&
                lookup_pid_by_tid(id, &dummy)) {
                NcmContentMetaKey k;
                memset(&k, 0, sizeof(k));
                k.id = id;
                k.version = (23U << 26);
                k.type = NcmContentMetaType_SystemProgram;
                k.install_type = NcmContentInstallType_Full;
                u32 words[4];
                memcpy(words, &k, sizeof(words));
                reply_simple(ctx, tls, slot, 0, 4U, words);
                return;
            }
            reply_simple(ctx, tls, slot, MAKERESULT(5, 7), 0U, NULL); /* ResultContentMetaNotFound = 0xE05 */
            return;
        }

        case 1:  /* Get */
        case 3:  /* GetContentIdByType */
        case 19: /* GetRequiredApplicationVersion */
        case 20: /* GetContentIdByTypeAndIdOffset */
            reply_simple(ctx, tls, slot, MAKERESULT(5, 7), 0U, NULL); /* ResultContentMetaNotFound = 0xE05 */
            return;

        case 4:  /* ListContentInfo */
        case 16: /* ListContentMetaInfo */ {
            u32 cnt = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &cnt);
            return;
        }

        default:
            dbg("[ncm] UNHANDLED IContentMetaDatabase cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(5, 1), 0U, NULL);
            return;
    }
}

static void handle_lr(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id,
                      const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* OpenLocationResolver(u8 storage_id) */
            u8 sid = (raw_bytes >= 1) ? raw[0] : 0U;
            PmObj child = { .type = OBJ_LR_LOC, .storage_id = sid };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 1: { /* OpenRegisteredLocationResolver */
            PmObj child = { .type = OBJ_LR_REG, .storage_id = 3U };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 2: /* RefreshLocationResolver */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 3: { /* OpenAddOnContentLocationResolver */
            PmObj child = { .type = OBJ_LR_AOC, .storage_id = 0U };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            dbg("[lr] UNHANDLED ILocationResolverManager cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(8, 1), 0U, NULL);
            return;
    }
}

static void handle_lr_loc(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          PmObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: /* ResolveProgramPath */
        case 2: /* ResolveApplicationControlPath */
        case 3: /* ResolveApplicationHtmlDocumentPath */
        case 4: /* ResolveDataPath */
        case 7: { /* ResolveApplicationLegalInformationPath */
            u64 tid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            char path[FS_MAX_PATH];
            memset(path, 0, sizeof(path));
            resolve_program_path(obj->storage_id, tid, path);
            reply_out_buf_or_static(ctx, tls, slot, req, 0, path, sizeof(path), 0U, NULL);
            return;
        }
        case 1:   /* RedirectProgramPath */
        case 5:   /* RedirectApplicationControlPath */
        case 6:   /* RedirectApplicationHtmlDocumentPath */
        case 8: { /* RedirectApplicationLegalInformationPath */
            u64 tid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            size_t isz = 0;
            const char *in = (const char *)get_in_buf(req, &isz);
            if (in) set_redir(obj->storage_id, tid, in);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 9: /* Refresh */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 12: { /* EraseProgramRedirection */
            u64 tid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            erase_redir(obj->storage_id, tid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            dbg("[lr] UNHANDLED ILocationResolver cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(8, 1), 0U, NULL);
            return;
    }
}

static void handle_lr_reg(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    if (cmd_id == 0U || cmd_id == 1U) {
        u64 tid = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
        char path[FS_MAX_PATH];
        memset(path, 0, sizeof(path));
        resolve_program_path(3U, tid, path);
        reply_out_buf_or_static(ctx, tls, slot, req, 0, path, sizeof(path), 0U, NULL);
    } else if (cmd_id <= 10U) {
        reply_simple(ctx, tls, slot, 0, 0U, NULL);
    } else {
        dbg("[lr] UNHANDLED IRegisteredLocationResolver cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
        reply_simple(ctx, tls, slot, MAKERESULT(8, 1), 0U, NULL);
    }
}

static void handle_gpio(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id,
                        const u8 *raw, u32 raw_bytes) {
    u32 pad_id = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
    switch (cmd_id) {
        case 0: /* OpenSessionForDev / OpenSession */
        case 1: /* OpenSession */
        case 7: /* OpenSession2 */ {
            dbg("[gpio] OpenSession(cmd=%u pad=%u)\n", cmd_id, pad_id);
            PmObj child = { .type = OBJ_GPIO_PAD, .storage_id = (u8)(pad_id & 0xFFU) };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 4: /* IsWakeEventActive */
        case 8: /* IsWakeEventActive2 */
        case 5: /* IsWakePinSupported */ {
            u32 val = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &val);
            return;
        }
        default:
            dbg("[gpio] UNHANDLED IManager cmd=%u raw_bytes=%u\n", cmd_id, raw_bytes);
            reply_simple(ctx, tls, slot, MAKERESULT(106, 1), 0U, NULL);
            return;
    }
}

static void handle_gpio_pad(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id) {
    switch (cmd_id) {
        case 0: /* SetDirection */
        case 2: /* SetInterruptMode */
        case 4: /* SetInterruptEnable */
        case 7: /* ClearInterruptStatus */
        case 8: /* SetValue */
        case 11: /* UnbindInterrupt */
        case 12: /* SetDebounceEnabled */
        case 14: /* SetDebounceTime */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;

        case 1: /* GetDirection -> Input (0) */
        case 3: /* GetInterruptMode */
        case 5: /* GetInterruptEnable */
        case 6: /* GetInterruptStatus */
        case 13: /* GetDebounceEnabled */
        case 15: /* GetDebounceTime */ {
            u32 val = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &val);
            return;
        }

        case 9: { /* GetValue -> High (1 = button released) */
            u32 val = 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &val);
            return;
        }

        default:
            dbg("[gpio] UNHANDLED IPadSession cmd=%u\n", cmd_id);
            reply_simple(ctx, tls, slot, MAKERESULT(106, 1), 0U, NULL);
            return;
    }
}

static void handle_anif_creator(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                const PmObj *obj, u32 cmd_id, u32 raw_bytes) {
    const char *kind = (obj->storage_id != 0U) ? "wlan" : "eth";
    switch (cmd_id) {
        case 0: { /* CreateDriverService */
            PmObj child = { .type = OBJ_ANIF_DRV, .storage_id = obj->storage_id };
            dbg("[anif:creator:%s] CreateDriverService pid=%llu\n", kind, (unsigned long long)req->pid);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            dbg("[anif:creator:%s] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                kind, cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

static void handle_anif_drv(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            const PmObj *obj, u32 cmd_id, u32 raw_bytes) {
    const char *kind = (obj->storage_id != 0U) ? "wlan" : "eth";
    size_t out_sz = 0;
    (void)get_out_buf(req, &out_sz);
    switch (cmd_id) {
        case 0: { /* OpenNetworkInterface */
            PmObj child = { .type = OBJ_ANIF_IF, .storage_id = obj->storage_id };
            dbg("[anif:drv:%s] OpenNetworkInterface pid=%llu\n", kind, (unsigned long long)req->pid);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 128: { /* Query attached count/handle -> u64 0 */
            dbg("[anif:drv:%s] cmd=128 raw_bytes=%u rbuf=%u rstat=%u out_sz=%zu pid=%llu\n",
                kind, raw_bytes, req->meta.num_recv_buffers, req->meta.num_recv_statics, out_sz,
                (unsigned long long)req->pid);
            u32 words[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, words);
            return;
        }
        case 129: { /* ListNetworkInterfaces -> eth=0, wlan=1 ('wlan0', 0xb0-byte desc) */
            dbg("[anif:drv:%s] cmd=129 raw_bytes=%u rbuf=%u rstat=%u out_sz=%zu pid=%llu\n",
                kind, raw_bytes, req->meta.num_recv_buffers, req->meta.num_recv_statics, out_sz,
                (unsigned long long)req->pid);
            if (obj->storage_id != 0U) {
                u8 desc[0xb0];
                memset(desc, 0, sizeof(desc));
                memcpy(desc, "wlan0", 5);
                u32 cnt = 1U;
                reply_out_buf_or_static(ctx, tls, slot, req, 0, desc, sizeof(desc), 1U, &cnt);
            } else {
                u32 cnt = 0U;
                reply_simple(ctx, tls, slot, 0, 1U, &cnt);
            }
            return;
        }
        case 130:
        case 131: { /* Get state-change event -> copy handle */
            dbg("[anif:drv:%s] cmd=%u raw_bytes=%u rbuf=%u rstat=%u out_sz=%zu pid=%llu\n",
                kind, cmd_id, raw_bytes, req->meta.num_recv_buffers, req->meta.num_recv_statics, out_sz,
                (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 384: { /* Driver initialization / state ack -> rc = 0 */
            dbg("[anif:drv:%s] cmd=384 raw_bytes=%u rbuf=%u rstat=%u out_sz=%zu pid=%llu\n",
                kind, raw_bytes, req->meta.num_recv_buffers, req->meta.num_recv_statics, out_sz,
                (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            dbg("[anif:drv:%s] UNHANDLED cmd=%u raw_bytes=%u rbuf=%u rstat=%u out_sz=%zu pid=%llu\n",
                kind, cmd_id, raw_bytes, req->meta.num_recv_buffers, req->meta.num_recv_statics, out_sz,
                (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

static void handle_anif_if(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           const PmObj *obj, u32 cmd_id, u32 raw_bytes) {
    const char *kind = (obj->storage_id != 0U) ? "wlan" : "eth";
    switch (cmd_id) {
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6: {
            dbg("[anif:if:%s] cmd=%u raw_bytes=%u pid=%llu\n",
                kind, cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 128: { /* GetInterfaceDescriptor -> 0xb0 bytes (44 u32 words) */
            dbg("[anif:if:%s] cmd=128 raw_bytes=%u pid=%llu\n",
                kind, raw_bytes, (unsigned long long)req->pid);
            u32 words[44];
            memset(words, 0, sizeof(words));
            if (obj->storage_id != 0U) {
                memcpy(words, "wlan0", 5);
            } else {
                memcpy(words, "eth0", 4);
            }
            reply_simple(ctx, tls, slot, 0, 44U, words);
            return;
        }
        case 129: { /* GetEvent -> 1 copy handle */
            dbg("[anif:if:%s] cmd=129 raw_bytes=%u pid=%llu\n",
                kind, raw_bytes, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 130:
        case 131: { /* Get events -> u32 + 3 copy handles */
            dbg("[anif:if:%s] cmd=%u raw_bytes=%u pid=%llu\n",
                kind, cmd_id, raw_bytes, (unsigned long long)req->pid);
            Handle hs[3] = { g_anif_rev, g_anif_rev, g_anif_rev };
            u32 val = 0U;
            build_cmif_reply_ex(ctx, tls, slot->dom != NULL, 0, 3U, hs, INVALID_HANDLE,
                                0U, NULL, 0U, 1U, &val);
            return;
        }
        case 256:
        case 257:
        case 258:
        case 259:
        case 260:
        case 261:
        case 262: {
            dbg("[anif:if:%s] cmd=%u raw_bytes=%u pid=%llu\n",
                kind, cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            dbg("[anif:if:%s] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                kind, cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

static void handle_wlan_root(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* CreateGeneralService */
            PmObj child = { .type = OBJ_WLAN_GEN, .storage_id = 0U };
            dbg("[wlan:root] CreateGeneralService pid=%llu\n", (unsigned long long)req->pid);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            dbg("[wlan:root] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

static void handle_wlan_gen(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
        case 60:
        case 61:
        case 63:
        case 80:
        case 81:
        case 91:
        case 258:
        case 900: {
            dbg("[wlan:gen] cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 62:
        case 93:
        case 101:
        case 104: { /* GetScanEvent / event query -> 1 copy handle */
            dbg("[wlan:gen] cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        default:
            dbg("[wlan:gen] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

static void handle_btsys_acc(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* OpenBluetoothSystemServer */
            PmObj child = { .type = OBJ_BTSYS_SRV, .storage_id = 0U };
            dbg("[bt:sys:acc] OpenBluetoothSystemServer pid=%llu\n", (unsigned long long)req->pid);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            dbg("[bt:sys:acc] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

static void handle_btsys_srv(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1:   /* Power/state nop -> rc=0 */
        case 21:  /* Switch 2 bt:sys:srv (u8) -> rc=0 (nx2_maintenance 0x16f10) */
        case 23:  /* Switch 2 bt:sys:srv -> rc=0 */
        case 67:  /* Switch 2 bt:sys:srv (u8) -> rc=0 (nx2_am 0xa910a080) */
        case 600:
        case 601:
        case 602:
        case 703:
        case 801:
        case 10100: {
            dbg("[bt:sys:srv] cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 0:
        case 3:
        case 6:
        case 22:
        case 43:
        case 534:
        case 535:
        case 536: { /* Boolean queries -> u8 false */
            static u32 s_bt22_logs = 0U;
            if (cmd_id != 22U || s_bt22_logs++ < 16U) {
                dbg("[bt:sys:srv] cmd=%u raw_bytes=%u pid=%llu\n",
                    cmd_id, raw_bytes, (unsigned long long)req->pid);
            }
            u32 val = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &val);
            return;
        }
        case 2:
        case 24:
        case 40:
        case 60:
        case 198:
        case 537:
        case 700: { /* Event registration -> u32 + KReadableEvent copy handle */
            dbg("[bt:sys:srv] cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            u32 val = 0U;
            build_cmif_reply_full(ctx, tls, slot->dom != NULL, 0,
                                  g_anif_rev, INVALID_HANDLE, 0U, NULL, 0U, 1U, &val);
            return;
        }
        case 20: { /* Get event -> copy handle */
            dbg("[bt:sys:srv] cmd=20 raw_bytes=%u pid=%llu\n",
                raw_bytes, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 514: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0U) memset(ob, 0, bsz);
            u32 count = 0U;
            dbg("[bt:sys:srv] cmd=514 -> count=0 bsz=%zu pid=%llu\n",
                bsz, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 1U, &count);
            return;
        }
        default:
            dbg("[bt:sys:srv] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
            return;
    }
}

typedef struct {
    bool   used;
    u64    pid;
    u64    aruid;
    Handle tmem;
    void  *va;
    u64    size;
} HidSysTmemSlot;

static HidSysTmemSlot g_hidsys_tmems[16];
static u32            s_hidsys_1455_val = 0x3f800000U; /* 1.0f */

static HidSysTmemSlot *find_hidsys_tmem(u64 pid, u64 aruid, bool alloc_new) {
    HidSysTmemSlot *free_slot = NULL;
    for (u32 i = 0U; i < 16U; i++) {
        HidSysTmemSlot *s = &g_hidsys_tmems[i];
        if (s->used) {
            if ((pid != 0ULL && s->pid == pid) || (aruid != 0ULL && s->aruid == aruid)) {
                return s;
            }
        } else if (!free_slot) {
            free_slot = s;
        }
    }
    if (alloc_new && free_slot) {
        memset(free_slot, 0, sizeof(*free_slot));
        free_slot->tmem = INVALID_HANDLE;
    }
    return alloc_new ? free_slot : NULL;
}

static void release_hidsys_tmem(HidSysTmemSlot *s) {
    if (!s || !s->used) return;
    if (s->tmem != INVALID_HANDLE) {
        if (s->va != NULL && s->size != 0ULL) {
            svcUnmapTransferMemory(s->tmem, s->va, s->size);
        }
        svcCloseHandle(s->tmem);
    }
    memset(s, 0, sizeof(*s));
    s->tmem = INVALID_HANDLE;
}

static void handle_hid_sys(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    static bool s_handheld_hids_enabled = true;
    switch (cmd_id) {
        case 101: /* AcquireHomeButtonEventHandle */
        case 121: /* AcquireSleepButtonEventHandle */
        case 141: /* AcquireCaptureButtonEventHandle */
        case 171:
        case 210: /* AcquireNfcActivateEventHandle */
        case 212: /* AcquireNfcDeviceActivateEventHandle */
        case 334:
        case 540:
        case 542:
        case 544:
        case 546:
        case 702: /* AcquireUniquePadConnectionEventHandle */
        case 713: /* Switch 2 hid:sys event handle (ns) */
        case 751: /* AcquireJoyDetachOnBluetoothOffEventHandle */
        case 1009:
        case 1322: /* Switch 2 omm hid:sys event handle */
        case 1324:
        case 1350:
        case 1360:
        case 1385:
        case 1476: /* Switch 2 event handle (nx2_am 0xa906b580) */
        case 1480:
        case 1491: {
            dbg("[hid:sys] cmd=%u -> event handle pid=%llu\n", cmd_id, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 217: { /* AcquireNfcXferEventHandle -> 2 copy event handles */
            dbg("[hid:sys] cmd=217 -> 2 event handles pid=%llu\n", (unsigned long long)req->pid);
            Handle hs[2] = { g_anif_rev, g_anif_rev };
            build_cmif_reply_ex(ctx, tls, slot->dom != NULL, 0, 2U, hs, INVALID_HANDLE,
                                0U, NULL, 0U, 0U, NULL);
            return;
        }
        case 111: /* ActivateHomeButton */
        case 131: /* ActivateSleepButton */
        case 151: /* ActivateCaptureButton */
        case 181:
        case 213: /* SetNfcEnabled */
        case 220: /* nfc hid:sys setup */
        case 303: /* ApplyNpadSystemCommonPolicy */
        case 304: /* ClearNpadSystemCommonPolicy */
        case 305:
        case 307:
        case 308:
        case 311:
        case 312:
        case 329:
        case 330:
        case 333:
        case 500: /* SetAppletResourceUserId */
        case 501:
        case 503:
        case 504:
        case 505:
        case 506:
        case 507:
        case 508:
        case 1120:
        case 1470:
        case 1472:
        case 1473: { /* Switch 2 -> rc=0 (nx2_am 0xa9187d80) */
            u64 w[4] = {0ULL, 0ULL, 0ULL, 0ULL};
            size_t copy = raw_bytes < 32U ? raw_bytes : 32U;
            if (raw && copy > 0U) memcpy(w, raw, copy);
            dbg("[hid:sys] cmd=%u raw=%u pid=%llu w0=0x%llx w1=0x%llx w2=0x%llx w3=0x%llx\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid,
                (unsigned long long)w[0], (unsigned long long)w[1],
                (unsigned long long)w[2], (unsigned long long)w[3]);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 510:
        case 512:
        case 513:
        case 514:
        case 522: /* SetJoyConRailEnabled */
        case 545:
        case 700:
        case 806:
        case 851: /* EnableUsbFullKeyController */
        case 1000:
        case 1001:
        case 1006:
        case 1008:
        case 1011:
        case 1131:
        case 1133:
        case 1135:
        case 1150: /* Switch 2 4xu32/f32 -> rc=0 (nx2_am 0xa91874b8) */
        case 1155:
        case 1156:
        case 1157:
        case 1158:
        case 1159:
        case 1273:
        case 1274:
        case 1275:
        case 1310:
        case 1320:
        case 1321:
        case 1323:
        case 1326:
        case 1327:
        case 1329:
        case 1351:
        case 1361:
        case 1380:
        case 1381:
        case 1384:
        case 1386:
        case 1401:
        case 1447:
        case 1448: /* Switch 2 4xu32/f32 -> rc=0 (nx2_am 0xa9187c60) */
        case 1457:
        case 1459:
        case 1461:
        case 1462:
        case 1474: /* Switch 2 -> rc=0 (nx2_am 0xa9187d90) */
        case 1475: { /* Switch 2 -> rc=0 (nx2_am 0xa9187da0) */
            dbg("[hid:sys] cmd=%u raw_bytes=%u pid=%llu\n", cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 520: /* EnableHandheldHids */
        case 521: { /* DisableHandheldHids */
            s_handheld_hids_enabled = (cmd_id == 520U);
            dbg("[hid:sys] cmd=%u raw_bytes=%u pid=%llu\n", cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1004:
        case 1132: { /* Switch 2 hid:sys query: returning rc=0,0 suppresses Overlay menu activation */
            static u32 s_log_1004 = 0U, s_log_1132 = 0U;
            u64 in_u64 = 0ULL;
            if (raw && raw_bytes >= 8U) memcpy(&in_u64, raw, 8);
            if (cmd_id == 1004U && s_log_1004 < 4U) {
                s_log_1004++;
                dbg("[hid:sys] cmd=1004 in=0x%llx raw=%u pid=%llu -> 0x2ca\n",
                    (unsigned long long)in_u64, raw_bytes, (unsigned long long)req->pid);
            } else if (cmd_id == 1132U && s_log_1132 < 4U) {
                s_log_1132++;
                dbg("[hid:sys] cmd=1132 in=0x%llx raw=%u pid=%llu -> 0x2ca\n",
                    (unsigned long long)in_u64, raw_bytes, (unsigned long long)req->pid);
            }
            reply_simple(ctx, tls, slot, MAKERESULT(202, 1), 0U, NULL);
            return;
        }
        case 1445:
        case 1449: { /* Switch 2 hid:sys RegisterTransferMemory */
            u64 aruid = 0ULL;
            u64 sz = 0xC000ULL;
            u32 a_off = (cmd_id == 1445U) ? 0x08U : 0x10U;
            u32 s_off = (cmd_id == 1445U) ? 0x10U : 0x18U;
            if (raw && raw_bytes >= s_off + 8U) {
                u64 a_in = 0ULL, s_in = 0ULL;
                memcpy(&a_in, raw + a_off, 8);
                memcpy(&s_in, raw + s_off, 8);
                aruid = a_in;
                if (s_in >= 0x1000ULL && (s_in & 0xFFFULL) == 0ULL && s_in <= 0x400000ULL) {
                    sz = s_in;
                }
            }
            Handle tmem = (req->data.copy_handles && req->meta.num_copy_handles >= 1U)
                ? req->data.copy_handles[0] : INVALID_HANDLE;
            HidSysTmemSlot *ts = find_hidsys_tmem(req->pid, aruid, true);
            if (ts && ts->used) {
                release_hidsys_tmem(ts);
            }
            Result mrc = MAKERESULT(202, 2);
            void *va = NULL;
            if (tmem != INVALID_HANDLE) {
                virtmemLock();
                va = virtmemFindAslr(sz, 0x1000);
                mrc = svcMapTransferMemory(tmem, va, sz, Perm_R);
                if (R_FAILED(mrc)) mrc = svcMapTransferMemory(tmem, va, sz, Perm_Rw);
                if (R_FAILED(mrc)) mrc = svcMapTransferMemory(tmem, va, sz, Perm_None);
                virtmemUnlock();
                if (R_SUCCEEDED(mrc)) {
                    memset(va, 0, (size_t)sz);
                } else {
                    va = NULL;
                }
            }
            if (ts) {
                ts->used = true;
                ts->pid = req->pid;
                ts->aruid = aruid;
                ts->tmem = tmem;
                ts->va = va;
                ts->size = sz;
            } else if (tmem != INVALID_HANDLE) {
                if (va != NULL) svcUnmapTransferMemory(tmem, va, sz);
                svcCloseHandle(tmem);
            }
            dbg("[hid:sys] RegisterTmem(%u) pid=%llu sz=0x%llx tmem=0x%x map=0x%x\n",
                cmd_id, (unsigned long long)req->pid, (unsigned long long)sz, tmem, mrc);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1446: { /* ReleaseTransferMemory */
            u64 aruid = 0ULL;
            if (raw && raw_bytes >= 8U) memcpy(&aruid, raw, 8);
            HidSysTmemSlot *ts = find_hidsys_tmem(req->pid, aruid, false);
            if (ts) release_hidsys_tmem(ts);
            dbg("[hid:sys] cmd=1446 pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1455: { /* Set f32 parameter */
            if (raw && raw_bytes >= 4U) memcpy(&s_hidsys_1455_val, raw, 4);
            dbg("[hid:sys] cmd=1455 val=0x%08x pid=%llu\n",
                s_hidsys_1455_val, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1456: { /* Get f32 parameter */
            dbg("[hid:sys] cmd=1456 -> 0x%08x pid=%llu\n",
                s_hidsys_1455_val, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 1U, &s_hidsys_1455_val);
            return;
        }
        case 1460: { /* Get u64 -> 0 */
            dbg("[hid:sys] cmd=1460 -> 0 pid=%llu\n", (unsigned long long)req->pid);
            u32 z[2] = {0U, 0U};
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 511: { /* GetVibrationMasterVolume -> f32 1.0f */
            u32 v = 0x3f800000U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 310: { /* GetMaskedSupportedNpadStyleSet(aruid) -> u32 NpadStyleSet */
            u32 v = 0x1fU; /* FullKey | Handheld | JoyDual | JoyLeft | JoyRight */
            dbg("[hid:sys] cmd=310 raw_bytes=%u -> 0x%x pid=%llu\n",
                raw_bytes, v, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 215: /* IsNfcEnabled */
        case 314:
        case 315:
        case 316:
        case 317:
        case 318:
        case 319:
        case 523: /* IsJoyConRailEnabled */
        case 525: /* IsJoyConAttachedOnAllRail */
        case 526: /* IsInvertedControllerConnectedOnRail */
        case 801:
        case 850: /* IsUsbFullKeyControllerEnabled */
        case 852: /* IsUsbConnected */
        case 1255:
        case 1256:
        case 1257:
        case 1258:
        case 1272:
        case 1298:
        case 1307:
        case 1325:
        case 1352:
        case 1382:
        case 1383:
        case 1387:
        case 1388:
        case 1458:
        case 1471:
        case 1477:
        case 1478: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 524: { /* IsHandheldHidsEnabled */
            u32 v = s_handheld_hids_enabled ? 1U : 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 1400: {
            static u32 s_hidsys_1400_logs = 0U;
            if (s_hidsys_1400_logs < 2U) {
                s_hidsys_1400_logs++;
                dbg("[hid:sys] cmd=1400 raw_bytes=%u -> 0 pid=%llu\n",
                    raw_bytes, (unsigned long long)req->pid);
            }
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 1420: {
            u32 z[3] = { 0U, 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 3U, z);
            return;
        }
        case 1490: {
            u32 z[4] = {0};
            reply_simple(ctx, tls, slot, 0, 4U, z);
            return;
        }
        case 309: /* 2x u32 -> {0, 0} */
        case 211: /* GetNfcDeviceHandleList -> s64 count = 0 */
        case 216: /* GetNfc u64 -> 0 */
        case 541:
        case 547:
        case 548:
        case 549:
        case 551:
        case 313: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0) memset(ob, 0, bsz);
            u32 z[2] = {0U, 0U};
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 321: /* GetUniquePadsFromNpad -> s64 count = 0 */
        case 327: /* GetUniquePadsFromNpad2 -> s64 count = 0 */
        case 703: /* GetUniquePadIds -> s64 count = 0 */
        case 704:
        case 1010: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0) memset(ob, 0, bsz);
            u32 z[2] = {0U, 0U};
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 550: {
            u32 z[3] = {0U, 0U, 0U};
            reply_simple(ctx, tls, slot, 0, 3U, z);
            return;
        }
        case 714: { /* Switch 2 rail Joy-Con state (ns: 48B = 12 u32 words, 2x24B entries) */
            u32 z[12] = {0};
            reply_simple(ctx, tls, slot, 0, 12U, z);
            return;
        }
        case 1100: { /* Switch 2 hid:sys sub-object (nx2_am 0x1873b0 -> vtable 0x22b330) */
            dbg("[hid:sys] cmd=1100 -> child obj pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_HID_SYS_1100 };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            dbg("[hid:sys] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(202, 1), 0U, NULL);
            return;
    }
}

static void handle_hid_applet_res(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                  u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetSharedMemoryHandle */
            dbg("[hid:ar] GetSharedMemoryHandle pid=%llu\n", (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_hid_shmem);
            return;
        }
        default:
            dbg("[hid:ar] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(202, 1), 0U, NULL);
            return;
    }
}

static void handle_hid_vib_list(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* ActivateVibrationDevice */
            dbg("[hid:vib] ActivateVibrationDevice pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            dbg("[hid:vib] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(202, 1), 0U, NULL);
            return;
    }
}

static void hid_write_npad_state_locked(u64 buttons, s32 lx, s32 ly) {
    if (!g_hid_shm) return;
    u64 sample = g_hid_sample++;
    u64 idx = sample % 17ULL;
    u64 cnt = (sample < 16ULL) ? sample : 16ULL;
    u64 ts = (u64)armGetSystemTick();
    const size_t targets[2] = { 8U, 0U }; /* HidNpadIdType_Handheld=8, No1=0 */
    for (size_t t = 0; t < 2U; t++) {
        HidNpadInternalState *st = &g_hid_shm->npad.entries[targets[t]].internal_state;
        const bool is_handheld = (targets[t] == 8U);
        st->style_set = is_handheld ? HidNpadStyleTag_NpadHandheld : HidNpadStyleTag_NpadFullKey;
        st->joy_assignment_mode = 0U; /* Dual */
        st->device_type = is_handheld
            ? (HidDeviceTypeBits_HandheldLeft | HidDeviceTypeBits_HandheldRight)
            : HidDeviceTypeBits_FullKey;
        st->system_properties.is_powered = 1;
        st->system_properties.is_abxy_button_oriented = 1;
        st->system_properties.is_plus_available = 1;
        st->system_properties.is_minus_available = 1;
        st->system_properties.is_directional_buttons_available = 1;
        st->battery_level[0] = 4U;
        st->battery_level[1] = 4U;
        st->battery_level[2] = 4U;
        if (is_handheld) {
            st->applet_footer_ui_type = 1U;
        }

        HidNpadCommonLifo *lifos[2] = {
            is_handheld ? &st->handheld_lifo : &st->full_key_lifo,
            &st->system_ext_lifo,
        };
        for (size_t l = 0; l < 2U; l++) {
            HidNpadCommonLifo *lifo = lifos[l];
            lifo->header.unused = ts;
            lifo->header.buffer_count = 17ULL;
            /* Odd seqlock marker signals in-progress atomic state update to readers */
            lifo->storage[idx].sampling_number = (sample << 1) - 1ULL;
            __asm__ volatile("dmb ishst" ::: "memory");
            lifo->storage[idx].state.sampling_number = sample;
            lifo->storage[idx].state.buttons = buttons;
            lifo->storage[idx].state.analog_stick_l.x = lx;
            lifo->storage[idx].state.analog_stick_l.y = ly;
            lifo->storage[idx].state.analog_stick_r.x = 0;
            lifo->storage[idx].state.analog_stick_r.y = 0;
            lifo->storage[idx].state.attributes = HidNpadAttribute_IsConnected;
            lifo->storage[idx].state.reserved = 0U;
            __asm__ volatile("dmb ishst" ::: "memory");
            lifo->storage[idx].sampling_number = sample << 1;
            __asm__ volatile("dmb ishst" ::: "memory");
            lifo->header.tail = idx;
            lifo->header.count = cnt;
        }
    }
}

static void hid_write_npad_state(u64 buttons, s32 lx, s32 ly) {
    if (!g_hid_shm) return;
    mutexLock(&g_hid_mtx);
    hid_write_npad_state_locked(buttons, lx, ly);
    mutexUnlock(&g_hid_mtx);
}

static void hid_push_touch_sample_locked(s32 count, u32 attr, u32 x, u32 y) {
    u64 sample = g_touch_sample++;
    u64 idx = sample % 17ULL;
    u64 cnt = (sample < 16ULL) ? sample : 16ULL;
    HidTouchScreenLifo *lifo = &g_hid_shm->touchscreen.lifo;
    lifo->header.unused = (u64)armGetSystemTick();
    lifo->header.buffer_count = 17ULL;
    HidTouchScreenStateAtomicStorage *slot = &lifo->storage[idx];
    /* Odd seqlock marker signals in-progress atomic state update to readers */
    slot->sampling_number = (sample << 1) - 1ULL;
    __asm__ volatile("dmb ishst" ::: "memory");
    memset(&slot->state, 0, sizeof(slot->state));
    slot->state.sampling_number = sample;
    slot->state.count = count;
    if (count > 0) {
        slot->state.touches[0].delta_time = 0ULL;
        slot->state.touches[0].attributes = attr;
        slot->state.touches[0].finger_id = g_touch_finger_id;
        slot->state.touches[0].x = x;
        slot->state.touches[0].y = y;
        slot->state.touches[0].diameter_x = 20U;
        slot->state.touches[0].diameter_y = 20U;
        slot->state.touches[0].rotation_angle = 0U;
        slot->state.touches[0].reserved = 0U;
    }
    __asm__ volatile("dmb ishst" ::: "memory");
    slot->sampling_number = sample << 1;
    __asm__ volatile("dmb ishst" ::: "memory");
    lifo->header.tail = idx;
    lifo->header.count = cnt;
}

static void hid_push_gesture_sample_locked(u32 type, u32 attr, s32 pt_cnt,
                                           u32 x, u32 y, s32 dx, s32 dy) {
    u64 sample = g_gesture_sample++;
    u64 idx = sample % 17ULL;
    u64 cnt = (sample < 16ULL) ? sample : 16ULL;
    HidGestureLifo *lifo = &g_hid_shm->gesture.lifo;
    lifo->header.unused = (u64)armGetSystemTick();
    lifo->header.buffer_count = 17ULL;
    HidGestureDummyStateAtomicStorage *slot = &lifo->storage[idx];
    /* Odd seqlock marker signals in-progress atomic state update to readers */
    slot->sampling_number = (sample << 1) - 1ULL;
    __asm__ volatile("dmb ishst" ::: "memory");
    memset(&slot->state, 0, sizeof(slot->state));
    slot->state.sampling_number = sample;
    slot->state.context_number = g_gesture_ctx;
    slot->state.type = type;
    slot->state.direction = HidGestureDirection_None;
    slot->state.x = x;
    slot->state.y = y;
    slot->state.delta_x = dx;
    slot->state.delta_y = dy;
    slot->state.attributes = attr;
    slot->state.scale = 1.0f;
    slot->state.point_count = pt_cnt;
    if (pt_cnt > 0) {
        slot->state.points[0].x = x;
        slot->state.points[0].y = y;
    }
    __asm__ volatile("dmb ishst" ::: "memory");
    slot->sampling_number = sample << 1;
    __asm__ volatile("dmb ishst" ::: "memory");
    lifo->header.tail = idx;
    lifo->header.count = cnt;
}

static void hid_tick_input_state(void) {
    if (!g_hid_shm) return;
    mutexLock(&g_hid_mtx);
    u64 now = (u64)armGetSystemTick();
    u64 freq = (u64)armGetSystemTickFreq();
    u64 touch_dwell = (freq * 8ULL) / 100ULL;
    u64 npad_dwell = (freq * 8ULL) / 100ULL;

    u32 rw = (g_touch_res_w > 0U) ? g_touch_res_w : 1280U;
    u32 rh = (g_touch_res_h > 0U) ? g_touch_res_h : 720U;
    u32 sx = (g_touch_hw_x * rw) / 1280U;
    u32 sy = (g_touch_hw_y * rh) / 720U;
    if (sx >= rw) sx = rw - 1U;
    if (sy >= rh) sy = rh - 1U;

    bool log_touch = false;
    u64 log_sample = 0ULL;
    const char *log_phase = NULL;
    u32 log_attr = 0U;
    u32 log_x = 0U, log_y = 0U;
    if (!g_touch_active && !g_touch_ending && g_touch_hw_down) {
        g_touch_active = true;
        g_touch_press_tick = now;
        g_touch_finger_id++;
        g_touch_start_x = sx;
        g_touch_start_y = sy;
        g_touch_last_x = sx;
        g_touch_last_y = sy;
        g_gesture_ctx++;
        hid_push_touch_sample_locked(1, HidTouchAttribute_Start, sx, sy);
        hid_push_gesture_sample_locked(HidGestureType_Touch, HidGestureAttribute_IsNewTouch, 1, sx, sy, 0, 0);
        g_touch_init_done = true;
        log_touch = true; log_sample = g_touch_sample - 1ULL; log_phase = "start";
        log_attr = HidTouchAttribute_Start; log_x = sx; log_y = sy;
    } else if (g_touch_active) {
        bool keep_held = g_touch_hw_down || ((now - g_touch_press_tick) < touch_dwell);
        s32 dx = (s32)sx - (s32)g_touch_last_x;
        s32 dy = (s32)sy - (s32)g_touch_last_y;
        if (keep_held) {
            /* Push every 60 Hz tick so sead::Controller sees sampling_number delta >= 1 */
            hid_push_touch_sample_locked(1, 0U, sx, sy);
            hid_push_gesture_sample_locked(
                (dx != 0 || dy != 0) ? HidGestureType_Pan : HidGestureType_Press,
                0U, 1, sx, sy, dx, dy);
            g_touch_last_x = sx;
            g_touch_last_y = sy;
        } else {
            g_touch_active = false;
            g_touch_ending = true;
            s32 total_dx = (s32)sx - (s32)g_touch_start_x;
            s32 total_dy = (s32)sy - (s32)g_touch_start_y;
            bool is_tap = (total_dx >= -32 && total_dx <= 32 && total_dy >= -32 && total_dy <= 32);
            hid_push_touch_sample_locked(1, HidTouchAttribute_End, sx, sy);
            hid_push_gesture_sample_locked(
                is_tap ? HidGestureType_Tap : HidGestureType_Complete,
                0U, 1, sx, sy, dx, dy);
            log_touch = true; log_sample = g_touch_sample - 1ULL; log_phase = "end";
            log_attr = HidTouchAttribute_End; log_x = sx; log_y = sy;
        }
        g_touch_init_done = true;
    } else if (g_touch_ending) {
        g_touch_ending = false;
        hid_push_touch_sample_locked(0, 0U, 0U, 0U);
        hid_push_gesture_sample_locked(HidGestureType_Idle, 0U, 0, 0U, 0U, 0, 0);
        g_touch_init_done = true;
        log_touch = true; log_sample = g_touch_sample - 1ULL; log_phase = "clear";
        log_attr = 0U; log_x = 0U; log_y = 0U;
    } else if (!g_touch_init_done) {
        hid_push_touch_sample_locked(0, 0U, 0U, 0U);
        g_touch_init_done = true;
        log_touch = true; log_sample = g_touch_sample - 1ULL; log_phase = "init";
        log_attr = 0U; log_x = 0U; log_y = 0U;
    }

    if (g_npad_hw_btns != 0ULL) {
        g_npad_latched_btns = g_npad_hw_btns;
        g_npad_press_tick = now;
    } else if (g_npad_latched_btns != 0ULL && (now - g_npad_press_tick) >= npad_dwell) {
        g_npad_latched_btns = 0ULL;
    }
    bool log_npad = false;
    u64 log_npad_sample = 0ULL;
    u64 log_npad_btns = 0ULL;
    /* Idle Npad/TouchScreen state is only rewritten on change or while input is active. */
    if (g_npad_latched_btns != 0ULL || g_npad_hw_btns != 0ULL ||
        g_npad_latched_btns != g_npad_sent_btns ||
        g_npad_lx != g_npad_sent_lx || g_npad_ly != g_npad_sent_ly) {
        hid_write_npad_state_locked(g_npad_latched_btns, g_npad_lx, g_npad_ly);
        log_npad_sample = g_hid_sample - 1ULL;
        log_npad_btns = g_npad_latched_btns;
        if (g_npad_latched_btns != g_npad_sent_btns ||
            g_npad_lx != g_npad_sent_lx || g_npad_ly != g_npad_sent_ly) log_npad = true;
        g_npad_sent_btns = g_npad_latched_btns;
        g_npad_sent_lx = g_npad_lx;
        g_npad_sent_ly = g_npad_ly;
    }
    mutexUnlock(&g_hid_mtx);
    static u32 s_touch_push_logs = 0U;
    if (log_touch && s_touch_push_logs < 64U) {
        s_touch_push_logs++;
        dbg("[hid:touch] %s sample=%llu pos=(%u,%u) attr=0x%x\n",
            log_phase, (unsigned long long)log_sample, log_x, log_y, log_attr);
    }
    static u32 s_npad_push_logs = 0U;
    if (log_npad && s_npad_push_logs < 32U) {
        s_npad_push_logs++;
        dbg("[hid:npad] sample=%llu btns=0x%llx\n",
            (unsigned long long)log_npad_sample, (unsigned long long)log_npad_btns);
    }
}

static void hid_poll_bridge_input(void) {
    if (!g_hid_shm || g_gpu_bridge_va == 0ULL) return;
    mutexLock(&g_hid_mtx);
    u32 seq = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0020ULL);
    bool changed = (seq != g_hid_last_seq);
    u32 rw = g_touch_res_w, rh = g_touch_res_h;
    u64 new_btns = 0ULL;
    bool new_down = false;
    u32 new_x = 0U, new_y = 0U;
    if (changed) {
        u32 blo = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0024ULL);
        u32 bhi = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0028ULL);
        u32 stk = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x002CULL);
        u32 tch = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0030ULL);
        g_hid_last_seq = seq;
        new_btns = ((u64)bhi << 32) | (u64)blo;
        new_down = (tch & 0x80000000U) != 0U;
        new_x = tch & 0xFFFFU;
        new_y = (tch >> 16) & 0x7FFFU;
        if (new_btns != 0ULL) {
            g_npad_latched_btns |= new_btns;
            g_npad_press_tick = (u64)armGetSystemTick();
        }
        g_npad_hw_btns = new_btns;
        g_npad_lx = (s32)(s16)(stk & 0xFFFFU);
        g_npad_ly = (s32)(s16)(stk >> 16);
        g_touch_hw_down = new_down;
        g_touch_hw_x = new_x;
        g_touch_hw_y = new_y;
    }
    mutexUnlock(&g_hid_mtx);
    if (changed && g_hid_in_logs < 128U) {
        g_hid_in_logs++;
        dbg("[hid:in] seq=%u btns=0x%llx touch=(down=%u x=%u y=%u res=%ux%u)\n",
            seq, (unsigned long long)new_btns, new_down ? 1U : 0U, new_x, new_y, rw, rh);
    }
    hid_tick_input_state();
}

static void hid_poll_thread(void *arg) {
    (void)arg;
    for (;;) {
        hid_poll_bridge_input();
        svcSleepThread(16000000ULL);
    }
}

typedef struct {
    bool   used;
    u64    pid;
    u64    aruid;
    Handle tmem;
    void  *va;
    u64    size;
    s32    width;
    s32    height;
} HidNmouseSlot;

static HidNmouseSlot g_nmouse_slots[16];

static HidNmouseSlot *find_nmouse_slot(u64 pid, u64 aruid, bool alloc_new) {
    HidNmouseSlot *free_slot = NULL;
    for (u32 i = 0U; i < 16U; i++) {
        HidNmouseSlot *s = &g_nmouse_slots[i];
        if (s->used) {
            if ((pid != 0ULL && s->pid == pid) || (aruid != 0ULL && s->aruid == aruid)) {
                return s;
            }
        } else if (!free_slot) {
            free_slot = s;
        }
    }
    if (alloc_new && free_slot) {
        memset(free_slot, 0, sizeof(*free_slot));
        free_slot->tmem = INVALID_HANDLE;
        free_slot->width = 1920;
        free_slot->height = 1080;
    }
    return alloc_new ? free_slot : NULL;
}

static void release_nmouse_slot(HidNmouseSlot *s) {
    if (!s || !s->used) return;
    if (s->tmem != INVALID_HANDLE) {
        if (s->va != NULL && s->size != 0ULL) {
            svcUnmapTransferMemory(s->tmem, s->va, s->size);
        }
        svcCloseHandle(s->tmem);
    }
    memset(s, 0, sizeof(*s));
    s->tmem = INVALID_HANDLE;
}

static void handle_hid(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                       u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    static u32 s_supported_npad_style = 0x3FU;
    static u32 s_hid_act_logs = 0U;
    hid_poll_bridge_input();
    switch (cmd_id) {
        case 0: { /* CreateAppletResource */
            dbg("[hid] CreateAppletResource pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_HID_APPLET_RES };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 11:  /* ActivateTouchScreen */
        case 91:  /* ActivateGesture */
        case 100: /* SetSupportedNpadStyleSet */
        case 102: /* SetSupportedNpadIdType */
        case 103: /* ActivateNpad */
        case 104: /* DeactivateNpad */
        case 109: /* ActivateNpadWithRevision */
        case 128: { /* SetNpadHandheldActivationMode */
            if (cmd_id == 100U && raw && raw_bytes >= 4U) {
                u32 style = 0U;
                memcpy(&style, raw, 4U);
                if (style != 0U) {
                    s_supported_npad_style = style;
                }
            }
            u64 w[3] = {0ULL, 0ULL, 0ULL};
            size_t copy = raw_bytes < 24U ? raw_bytes : 24U;
            if (raw && copy > 0U) memcpy(w, raw, copy);
            if (s_hid_act_logs < 96U) {
                s_hid_act_logs++;
                if (cmd_id == 102U) {
                    size_t bsz = 0;
                    const u32 *ids = (const u32 *)get_in_buf(req, &bsz);
                    size_t cnt = (ids && bsz >= 4U) ? (bsz / 4U) : 0U;
                    if (cnt > 10U) cnt = 10U;
                    u32 id_vals[10] = {0};
                    for (size_t i = 0U; i < cnt; i++) {
                        id_vals[i] = ids[i];
                    }
                    dbg("[hid:act] cmd=102 raw=%u pid=%llu w0=0x%llx w1=0x%llx w2=0x%llx bsz=%zu n=%zu ids=[0x%x,0x%x,0x%x,0x%x,0x%x,0x%x,0x%x,0x%x,0x%x,0x%x]\n",
                        raw_bytes, (unsigned long long)req->pid,
                        (unsigned long long)w[0], (unsigned long long)w[1],
                        (unsigned long long)w[2], bsz, cnt,
                        id_vals[0], id_vals[1], id_vals[2], id_vals[3], id_vals[4],
                        id_vals[5], id_vals[6], id_vals[7], id_vals[8], id_vals[9]);
                } else {
                    dbg("[hid:act] cmd=%u raw=%u pid=%llu w0=0x%llx w1=0x%llx w2=0x%llx\n",
                        cmd_id, raw_bytes, (unsigned long long)req->pid,
                        (unsigned long long)w[0], (unsigned long long)w[1],
                        (unsigned long long)w[2]);
                }
            }
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1:   /* ActivateDebugPad */
        case 21:  /* ActivateMouse */
        case 31:  /* ActivateKeyboard */
        case 60:  /* ActivateSixAxisSensor */
        case 61:  /* DeactivateSixAxisSensor */
        case 63:  /* ActivateJoySixAxisSensor */
        case 64:  /* DeactivateJoySixAxisSensor */
        case 66:  /* StartSixAxisSensor */
        case 67:  /* StopSixAxisSensor */
        case 69:  /* EnableSixAxisSensorFusion */
        case 70:  /* SetSixAxisSensorFusionParameters */
        case 72:  /* ResetSixAxisSensorFusionParameters */
        case 79:  /* SetGyroscopeZeroDriftMode */
        case 81:  /* ResetGyroscopeZeroDriftMode */
        case 84:  /* EnableSixAxisSensorUnalteredPassthrough */
        case 89:  /* ResetIsSixAxisSensorDeviceNewlyAssigned */
        case 92:  /* SetGestureOutputRanges */
        case 107: /* DisconnectNpad */
        case 122: /* SetNpadJoyAssignmentModeSingleByDefault */
        case 123: /* SetNpadJoyAssignmentModeSingle */
        case 124: /* SetNpadJoyAssignmentModeDual */
        case 125: /* MergeSingleJoyAsDualJoy */
        case 126: /* StartLrAssignmentMode */
        case 127: /* StopLrAssignmentMode */
        case 130: /* SwapNpadAssignment */
        case 132: /* EnableUnintendedHomeButtonInputProtection */
        case 133: /* SetNpadJoyAssignmentModeSingleWithDestination */
        case 134: /* SetNpadAnalogStickUseCenterClamp */
        case 135: /* SetNpadCaptureButtonAssignment */
        case 136: /* ClearNpadCaptureButtonAssignment */
        case 138: /* SetSceneIdForPrivateApp */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 120: { /* SetNpadJoyHoldType(u64 hold_type, u64 aruid) */
            u64 w0 = 0ULL, w1 = 0ULL;
            if (raw && raw_bytes >= 8U) memcpy(&w0, raw, 8);
            if (raw && raw_bytes >= 16U) memcpy(&w1, raw + 8, 8);
            if (s_hid_act_logs < 96U) {
                s_hid_act_logs++;
                dbg("[hid:act] cmd=120 raw=%u pid=%llu w0=0x%llx w1=0x%llx\n",
                    raw_bytes, (unsigned long long)req->pid,
                    (unsigned long long)w0, (unsigned long long)w1);
            }
            if (g_hid_shm && raw && raw_bytes >= 16U) {
                s64 hold_type = (s64)w1;
                if (hold_type == 0 || hold_type == 1) {
                    volatile u32 *npad_cond = (volatile u32 *)((u8 *)g_hid_shm + 0x3E200U);
                    npad_cond[2] = (u32)hold_type;
                    npad_cond[3] = 1U;
                    __asm__ volatile("dmb ishst" ::: "memory");
                }
            }
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 201: /* SendVibrationValue */
        case 204: /* PermitVibration */
        case 206: /* SendVibrationValues */
        case 209: /* BeginPermitVibrationSession */
        case 210: /* EndPermitVibrationSession */
        case 300: /* ActivateConsoleSixAxisSensor */
        case 301: /* StartConsoleSixAxisSensor */
        case 302: /* StopConsoleSixAxisSensor */
        case 320: /* EnableNpadImu */
        case 321: /* DisableNpadImu */
        case 322: /* SetNpadImuSupportedFeatures */
        case 323: /* EnableNpadImuHandle */
        case 324: /* DisableNpadImuHandle */
        case 401: /* EnableUsbFullKeyController */
        case 1000: /* SetNpadCommunicationMode */
        case 1002: /* SetTouchScreenConfiguration */
        case 1005: { /* EnableNxTouchScreenEmulationForTouchEnter */
            dbg("[hid] cmd=%u raw_bytes=%u pid=%llu\n", cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1004: { /* SetTouchScreenResolution */
            u32 tw = 0U, th = 0U;
            if (raw && raw_bytes >= 8U) {
                memcpy(&tw, raw, 4U);
                memcpy(&th, raw + 4U, 4U);
                if (tw >= 640U && tw <= 3840U && th >= 360U && th <= 2160U) {
                    mutexLock(&g_hid_mtx);
                    g_touch_res_w = tw;
                    g_touch_res_h = th;
                    mutexUnlock(&g_hid_mtx);
                }
            }
            dbg("[hid] SetTouchScreenResolution %ux%u pid=%llu\n",
                tw, th, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 101: { /* GetSupportedNpadStyleSet */
            u32 style = s_supported_npad_style;
            reply_simple(ctx, tls, slot, 0, 1U, &style);
            return;
        }
        case 106: { /* AcquireNpadStyleSetUpdateEventHandle */
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 108: /* GetPlayerLedPattern */
        case 121: /* GetNpadJoyHoldType */
        case 129: { /* GetNpadHandheldActivationMode */
            dbg("[hid] cmd=%u raw_bytes=%u pid=%llu -> 0\n", cmd_id, raw_bytes, (unsigned long long)req->pid);
            u32 z[2] = {0U, 0U};
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 200: { /* GetVibrationDeviceInfo -> LinearResonantActuator (1), pos 0 */
            dbg("[hid] cmd=200 raw_bytes=%u pid=%llu -> type=1 pos=0\n", raw_bytes, (unsigned long long)req->pid);
            u32 out[2] = {1U, 0U};
            reply_simple(ctx, tls, slot, 0, 2U, out);
            return;
        }
        case 203: { /* CreateActiveVibrationDeviceList */
            dbg("[hid] CreateActiveVibrationDeviceList pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_HID_VIB_LIST };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 1001: { /* GetNpadCommunicationMode -> Default (3) */
            dbg("[hid] cmd=1001 raw_bytes=%u pid=%llu -> 3\n", raw_bytes, (unsigned long long)req->pid);
            u32 v[2] = {3U, 0U};
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 68:  /* IsSixAxisSensorFusionEnabled */
        case 82:  /* IsSixAxisSensorAtRest */
        case 83:  /* IsFirmwareUpdateAvailableForSixAxisSensor */
        case 85:  /* IsSixAxisSensorUnalteredPassthroughEnabled */
        case 131: /* IsUnintendedHomeButtonInputProtectionEnabled */
        case 139: /* GetSceneIdForPrivateApp */
        case 211: /* IsVibrationDeviceMounted */
        case 220: /* IsOunceVibrationDeviceMounted */
        case 400: /* IsUsbFullKeyControllerEnabled */
        case 402: /* IsUsbFullKeyControllerConnected */
        case 403: /* HasBattery */
        case 404: /* HasLeftRightBattery */
        case 405: /* GetNpadInterfaceType */
        case 406: /* GetNpadLeftRightInterfaceType */
        case 407: /* GetNpadOfHighestBatteryLevel */
        case 1003: { /* IsFirmwareUpdateNeededForNotification */
            dbg("[hid] cmd=%u raw_bytes=%u pid=%llu -> 0\n", cmd_id, raw_bytes, (unsigned long long)req->pid);
            u32 z = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &z);
            return;
        }
        case 205: { /* IsVibrationPermitted -> true */
            dbg("[hid] cmd=205 raw_bytes=%u pid=%llu -> 1\n", raw_bytes, (unsigned long long)req->pid);
            u32 v = 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 3139: { /* RegisterNmouseMemory (Switch 2) */
            s32 width = 1920;
            s32 height = 1080;
            u64 aruid = 0ULL;
            u64 sz = 0xC000ULL;
            if (raw && raw_bytes >= 32U) {
                s32 w_in = 0, h_in = 0;
                u64 a_in = 0ULL, s_in = 0ULL;
                memcpy(&w_in, raw + 0x04, 4);
                memcpy(&h_in, raw + 0x08, 4);
                memcpy(&a_in, raw + 0x10, 8);
                memcpy(&s_in, raw + 0x18, 8);
                if (w_in > 0 && h_in > 0) {
                    width = w_in;
                    height = h_in;
                }
                aruid = a_in;
                if (s_in >= 0x1000ULL && (s_in & 0xFFFULL) == 0ULL && s_in <= 0x100000ULL) {
                    sz = s_in;
                }
            }
            Handle tmem = (req->data.copy_handles && req->meta.num_copy_handles >= 1U)
                ? req->data.copy_handles[0] : INVALID_HANDLE;
            HidNmouseSlot *nm = find_nmouse_slot(req->pid, aruid, true);
            if (nm && nm->used) {
                release_nmouse_slot(nm);
            }
            Result mrc = MAKERESULT(202, 2);
            void *va = NULL;
            if (tmem != INVALID_HANDLE) {
                virtmemLock();
                va = virtmemFindAslr(sz, 0x1000);
                mrc = svcMapTransferMemory(tmem, va, sz, Perm_R);
                if (R_FAILED(mrc)) mrc = svcMapTransferMemory(tmem, va, sz, Perm_Rw);
                if (R_FAILED(mrc)) mrc = svcMapTransferMemory(tmem, va, sz, Perm_None);
                virtmemUnlock();
                if (R_SUCCEEDED(mrc)) {
                    memset(va, 0, (size_t)sz);
                } else {
                    va = NULL;
                }
            }
            if (nm) {
                nm->used = true;
                nm->pid = req->pid;
                nm->aruid = aruid;
                nm->tmem = tmem;
                nm->va = va;
                nm->size = sz;
                nm->width = width;
                nm->height = height;
            } else if (tmem != INVALID_HANDLE) {
                if (va != NULL) svcUnmapTransferMemory(tmem, va, sz);
                svcCloseHandle(tmem);
            }
            dbg("[hid] RegisterNmouseMemory(3139) pid=%llu w=%d h=%d sz=0x%llx tmem=0x%x map=0x%x\n",
                (unsigned long long)req->pid, width, height, (unsigned long long)sz, tmem, mrc);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 3131: { /* FinalizeNmouse (Switch 2) */
            u64 aruid = 0ULL;
            if (raw && raw_bytes >= 8U) memcpy(&aruid, raw, 8);
            HidNmouseSlot *nm = find_nmouse_slot(req->pid, aruid, false);
            if (nm) release_nmouse_slot(nm);
            dbg("[hid] FinalizeNmouse(3131) pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 3132: { /* SetNmousePointerRanges */
            s32 w_in = 0, h_in = 0;
            u64 aruid = 0ULL;
            if (raw && raw_bytes >= 16U) {
                memcpy(&w_in, raw + 0, 4);
                memcpy(&h_in, raw + 4, 4);
                memcpy(&aruid, raw + 8, 8);
            }
            HidNmouseSlot *nm = find_nmouse_slot(req->pid, aruid, false);
            if (nm && w_in > 0 && h_in > 0) {
                nm->width = w_in;
                nm->height = h_in;
            }
            dbg("[hid] SetNmousePointerRanges(3132) pid=%llu w=%d h=%d\n",
                (unsigned long long)req->pid, w_in, h_in);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 3133: { /* GetNmousePointerRanges */
            u64 aruid = 0ULL;
            if (raw && raw_bytes >= 8U) memcpy(&aruid, raw, 8);
            HidNmouseSlot *nm = find_nmouse_slot(req->pid, aruid, false);
            s32 w = (nm && nm->width > 0) ? nm->width : 1920;
            s32 h = (nm && nm->height > 0) ? nm->height : 1080;
            u32 out[2] = { (u32)w, (u32)h };
            dbg("[hid] GetNmousePointerRanges(3133) pid=%llu -> %dx%d\n",
                (unsigned long long)req->pid, w, h);
            reply_simple(ctx, tls, slot, 0, 2U, out);
            return;
        }
        case 3110: /* InitializeJcms */
        case 3111: /* FinalizeJcms */
        case 3112: /* StartJcms */
        case 3113: /* StopJcms */
        case 3114: /* Unknown3114 */
        case 3130: /* InitializeNmouse */
        case 3134: /* SetNmousePointerMovementArea */
        case 3136: /* SetNmouseButtonConfigJoyLeftJcms */
        case 3137: /* SetNmouseButtonConfigJoyRightJcms */
        case 3138: /* SetMergedNmouseSourceTypes */
        case 3140: /* SetNmousePointerPosition */
        case 3141: /* EnableNmousePointer */
        case 3142: /* RestrictNmousePointer */
        case 3143: /* SetNmouseButtonConfigStandardMouse */
        case 3144: /* Unknown3144 */
        case 3145: /* Unknown3145 */
        case 3146: /* Unknown3146 */
        case 3147: /* Unknown3147 */
        case 3148: /* Unknown3148 */
        case 3149: /* Unknown3149 */
        case 3150: /* SetMouseLibraryVersion */
        case 3153: { /* Switch 2 hid 3153 */
            dbg("[hid] nmouse cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 3135: { /* EnableShowingCursor */
            u64 w[3] = {0ULL, 0ULL, 0ULL};
            size_t copy = raw_bytes < 24U ? raw_bytes : 24U;
            if (raw && copy > 0U) memcpy(w, raw, copy);
            dbg("[hid] nmouse cmd=3135 raw_bytes=%u pid=%llu w0=0x%llx w1=0x%llx w2=0x%llx\n",
                raw_bytes, (unsigned long long)req->pid,
                (unsigned long long)w[0], (unsigned long long)w[1],
                (unsigned long long)w[2]);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            dbg("[hid] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(202, 1), 0U, NULL);
            return;
    }
}

static void handle_gsv_s4_tipc(ServerCtx *ctx, void *tls, const HipcParsedRequest *req, u32 type) {
    switch (type) {
        case 0x11U: { /* OpenSession(u32 gsv_id) -> move handle + Result + u64 non-zero */
            u32 gsv_id = (req->data.data_words && req->meta.num_data_words >= 1U)
                ? req->data.data_words[0] : 0x83U;
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_S4_SESS, .storage_id = (u8)(gsv_id & 0xFFU) };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                u32 extra[2] = { gsv_id ? gsv_id : 1U, 0U };
                dbg("[gsv:s4] OpenSession(id=0x%x) -> ok\n", gsv_id);
                build_tipc_reply(ctx, tls, type, 0, ncli, 2U, extra);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                u32 z[2] = { 0U, 0U };
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 2U, z);
            }
            return;
        }
        default: {
            dbg("[gsv:s4] UNHANDLED root TIPC type=0x%x words=%u pid=%llu\n",
                type, req->meta.num_data_words, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
        }
    }
}

static void reply_tipc_move_obj_inst(ServerCtx *ctx, void *tls, u32 type, ObjType child_type, u8 inst) {
    Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
    Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
    PmObj child = { .type = child_type, .storage_id = inst };
    if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
        build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
    } else {
        if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
        memset(tls, 0, 0x100);
        HipcRequest r = hipcMakeRequestInline(tls,
            .type = type,
            .num_move_handles = 1,
            .num_data_words = 1,
            .num_recv_statics = 2);
        r.move_handles[0] = 0U;
        r.data_words[0] = (u32)(R_FAILED(rcc) ? rcc : MAKERESULT(243, 1));
        r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
        r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
    }
}

static void reply_tipc_move_obj(ServerCtx *ctx, void *tls, u32 type, ObjType child_type) {
    reply_tipc_move_obj_inst(ctx, tls, type, child_type, 0U);
}

static void reply_tipc_move_event(ServerCtx *ctx, void *tls, u32 type) {
    static Handle s_gsv_wevs[32] __attribute__((unused));
    static u32 s_gsv_wev_cnt = 0U;
    Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
    Result rcc = svcCreateEvent(&wev, &rev);
    if (R_SUCCEEDED(rcc)) {
        if (s_gsv_wev_cnt < 32U) {
            s_gsv_wevs[s_gsv_wev_cnt++] = wev;
        } else {
            svcCloseHandle(wev);
        }
        build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
    } else {
        memset(tls, 0, 0x100);
        HipcRequest r = hipcMakeRequestInline(tls,
            .type = type,
            .num_move_handles = 1,
            .num_data_words = 1,
            .num_recv_statics = 2);
        r.move_handles[0] = 0U;
        r.data_words[0] = (u32)rcc;
        r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
        r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
    }
}

#define MAX_GSV_SYNC_INST 16U
static Mutex g_gsvsync_mtx;
static u8 g_gsvsync_next = 0U;
static Handle g_gsvsync_wev[MAX_GSV_SYNC_INST][64];
static u32 g_gsvsync_d9_logs[MAX_GSV_SYNC_INST];
static bool g_gsvsync_init = false;

static void gsv_sync_ensure_init_locked(void) {
    if (g_gsvsync_init) return;
    for (u32 i = 0U; i < MAX_GSV_SYNC_INST; i++) {
        for (u32 j = 0U; j < 64U; j++) {
            g_gsvsync_wev[i][j] = INVALID_HANDLE;
        }
        g_gsvsync_d9_logs[i] = 0U;
    }
    g_gsvsync_init = true;
}

static u8 gsv_sync_alloc_inst(void) {
    mutexLock(&g_gsvsync_mtx);
    gsv_sync_ensure_init_locked();
    u8 inst = (g_gsvsync_next < MAX_GSV_SYNC_INST) ? g_gsvsync_next++ : (u8)(MAX_GSV_SYNC_INST - 1U);
    mutexUnlock(&g_gsvsync_mtx);
    return inst;
}

static void handle_gsv_s4_sess_tipc(ServerCtx *ctx, void *tls, const HipcParsedRequest *req, u32 type) {
    switch (type) {
        case 0x12U: /* Initialize (TransferMemory + params) -> Result */
        case 0x1bU: /* Register/Attach (1 copy handle) -> Result */
        case 0x75U: /* Release/Sync (0 args) -> Result */
        case 0x117U:
        case 0x118U:
        case 0x119U:
        case 0x11aU:
        case 0x11bU:
        case 0x11cU:
        case 0x11dU:
        case 0x11eU:
        case 0x11fU:
        case 0x120U:
        case 0x13eU:
        case 0x16fU:
        case 0x170U:
        case 0x171U:
        case 0x173U:
        case 0x174U:
        case 0x176U:
        case 0x177U:
        case 0x525U:
        case 0x526U:
        case 0x539U:
        case 0x53cU:
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x53bU: {
            static u32 s_s4_sess_53b_log = 0U;
            if (s_s4_sess_53b_log < 8U) {
                s_s4_sess_53b_log++;
                dbg("[gsv:s4:sess] TIPC 0x53b words=%u\n", req->meta.num_data_words);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x1cU: /* GetStats/Info -> Result + 3x u64 */
        case 0x7bU: {
            u32 z[6] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, z);
            return;
        }
        case 0xf4U:
        case 0xf5U:
        case 0xf6U:
        case 0xf7U:
        case 0xf8U: {
            static u32 s_s4_sess_pres_log = 0U;
            if (s_s4_sess_pres_log < 16U) {
                s_s4_sess_pres_log++;
                dbg("[gsv:s4:sess] TIPC 0x%x -> avail=0xffff\n", type);
            }
            u32 z[6] = { 0xFFFFU, 0U, 0U, 0U, 0U, 0U };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, z);
            return;
        }
        case 0x14U: { /* GetEvent -> Result + 1 copy handle */
            memset(tls, 0, 0x80);
            HipcRequest r = hipcMakeRequestInline(tls,
                .type = type,
                .num_copy_handles = 1,
                .num_data_words = 1,
                .num_recv_statics = 2);
            r.copy_handles[0] = g_anif_rev;
            r.data_words[0] = 0U;
            r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
            r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
            return;
        }
        case 0x74U:
        case 0x80U:
        case 0x81U:
        case 0x82U:
        case 0x8cU:
        case 0x2fU:
        case 0x10bU:
        case 0x10cU:
        case 0x115U:
        case 0x116U:
        case 0x13dU:
        case 0x13fU:
        case 0x14bU:
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x15U:
        case 0x147U:
        case 0x175U: {
            u32 z = 0U;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &z);
            return;
        }
        case 0x151U: {
            static u32 s_gsv_s4_surf_id = 1U;
            static u32 s_s4_sess_151_log = 0U;
            u32 id = s_gsv_s4_surf_id++;
            if (s_s4_sess_151_log < 8U) {
                s_s4_sess_151_log++;
                dbg("[gsv:s4:sess] TIPC 0x151 -> id=%u\n", id);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x7aU:
        case 0x172U: {
            u32 z[2] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, z);
            return;
        }
        case 0xe4U: {
            static u32 s_s4_sess_e4_log = 0U;
            if (s_s4_sess_e4_log < 16U) {
                s_s4_sess_e4_log++;
                dbg("[gsv:s4:sess] TIPC 0xe4 -> avail=0xffff\n");
            }
            u32 z[2] = { 0xFFFFU, 0U };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, z);
            return;
        }
        case 0x45U:
        case 0x78U: {
            u32 z[3] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 3U, z);
            return;
        }
        case 0x76U: {
            u32 z[4] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, z);
            return;
        }
        case 0x7cU: {
            u32 z[8] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 8U, z);
            return;
        }
        case 0x7eU: {
            u32 z[8] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 8U, z);
            return;
        }
        case 0x7fU: {
            static u32 s_gsv_pool_id = 1U;
            u32 pid = s_gsv_pool_id++;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &pid);
            return;
        }
        case 0x83U: {
            static u64 s_gsv_gpu_va = 0x10000000ULL;
            u64 va = s_gsv_gpu_va;
            s_gsv_gpu_va += 0x100000ULL;
            u32 w[2] = { (u32)(va & 0xFFFFFFFFULL), (u32)(va >> 32) };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, w);
            return;
        }
        case 0xd9U: /* Query/Check -> Result */
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0xdaU: { /* OpenSyncpointWaiter -> OBJ_GSV_SYNC (same interface as gsv:gpu 0xda) */
            u8 inst = gsv_sync_alloc_inst();
            dbg("[gsv:s4:sess] TIPC 0xda -> new OBJ_GSV_SYNC inst=%u\n", inst);
            reply_tipc_move_obj_inst(ctx, tls, type, OBJ_GSV_SYNC, inst);
            return;
        }
        case 0x141U: { /* OpenSubSession -> OBJ_GSV_S4_SUB */
            static u8 s_s4_sub_inst = 0U;
            u8 inst = s_s4_sub_inst++;
            reply_tipc_move_obj_inst(ctx, tls, type, OBJ_GSV_S4_SUB, inst & 15U);
            return;
        }
        case 0xdcU: { /* Optional ring-buffer fastpath -> Result error triggers clean fallback */
            memset(tls, 0, 0x80);
            HipcRequest r = hipcMakeRequestInline(tls,
                .type = type,
                .num_move_handles = 2,
                .num_data_words = 1,
                .num_recv_statics = 2);
            r.move_handles[0] = 0U;
            r.move_handles[1] = 0U;
            r.data_words[0] = (u32)MAKERESULT(243, 1);
            r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
            r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
            return;
        }
        case 0x331U:
        case 0x333U:
        case 0x33cU:
        case 0x33eU:
        case 0x395U:
        case 0x397U:
        case 0x3f9U:
        case 0x3fbU:
        case 0x404U:
        case 0x40eU:
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x33dU: {
            static u32 s_s4_sess_33d_log = 0U;
            if (s_s4_sess_33d_log < 8U) {
                s_s4_sess_33d_log++;
                dbg("[gsv:s4:sess] TIPC 0x33d words=%u\n", req->meta.num_data_words);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x332U: {
            static u8 s_s4_chan_inst = 0U;
            u8 inst = s_s4_chan_inst++;
            reply_tipc_move_obj_inst(ctx, tls, type, OBJ_GSV_S4_CHAN, inst & 7U);
            return;
        }
        case 0x398U:
        case 0x3fcU:
            reply_tipc_move_obj(ctx, tls, type, OBJ_GSV_S4_SESS);
            return;
        case 0x33bU:
        case 0x403U: {
            static u32 s_gsv_obj_id = 1U;
            u32 id = s_gsv_obj_id++;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x197U:
        case 0x38bU:
        case 0x453U: {
            u32 z[4] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, z);
            return;
        }
        case 0x179U:
        case 0x36dU:
        case 0x435U: {
            u32 z[32] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 32U, z);
            return;
        }
        default:
            dbg("[gsv:s4] UNHANDLED sess TIPC type=0x%x words=%u copy=%u move=%u pid=%llu\n",
                type, req->meta.num_data_words, req->meta.num_copy_handles,
                req->meta.num_move_handles, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_gsv_s4_sub_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                   const HipcParsedRequest *req, u32 type) {
    typedef struct {
        Handle wev_1b;
        u32 bitmap[32];
        struct {
            u64 key;
            u32 bit;
            bool used;
        } reg[32];
    } GsvS4SubState;
    static GsvS4SubState s_gsv_s4_sub[16];
    static bool s_gsv_s4_sub_init = false;
    static u32 s_s4_sub_log = 0U;
    if (!s_gsv_s4_sub_init) {
        s_gsv_s4_sub_init = true;
        for (u32 i = 0U; i < 16U; i++) {
            s_gsv_s4_sub[i].wev_1b = INVALID_HANDLE;
            memset(s_gsv_s4_sub[i].bitmap, 0, sizeof(s_gsv_s4_sub[i].bitmap));
            memset(s_gsv_s4_sub[i].reg, 0, sizeof(s_gsv_s4_sub[i].reg));
        }
    }
    u8 inst = (slot && slot->root_obj.storage_id < 16U) ? slot->root_obj.storage_id : 15U;
    GsvS4SubState *st = &s_gsv_s4_sub[inst];

    switch (type) {
        case 0x11U: /* GetId (< 0x400) -> Result + u32 id */
        case 0x13U: {
            u32 id = 1U;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x25U: { /* Read bitmap[32] -> Type-B recv buffer */
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            u32 w0 = st->bitmap[0];
            if (ob && bsz > 0U) {
                size_t n = (bsz < sizeof(st->bitmap)) ? bsz : sizeof(st->bitmap);
                memcpy(ob, st->bitmap, n);
                if (bsz > n) memset((u8 *)ob + n, 0, bsz - n);
            }
            memset(st->bitmap, 0, sizeof(st->bitmap));
            if (s_s4_sub_log < 16U) {
                s_s4_sub_log++;
                dbg("[gsv:s4:sub] TIPC 0x25 inst=%u bsz=%zu w0=0x%x\n", inst, bsz, w0);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x75U: { /* Register callback (u64 key, u32 bit) */
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u64 key = (nw >= 2U) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            u32 bit = (nw >= 3U) ? dw[2] : 0U;
            bool stored = false;
            for (u32 i = 0U; i < 32U; i++) {
                if (st->reg[i].used && st->reg[i].key == key) {
                    st->reg[i].bit = bit;
                    stored = true;
                    break;
                }
            }
            if (!stored) {
                for (u32 i = 0U; i < 32U; i++) {
                    if (!st->reg[i].used) {
                        st->reg[i].used = true;
                        st->reg[i].key = key;
                        st->reg[i].bit = bit;
                        break;
                    }
                }
            }
            if (s_s4_sub_log < 16U) {
                s_s4_sub_log++;
                dbg("[gsv:s4:sub] TIPC 0x75 inst=%u key=0x%llx bit=%u\n",
                    inst, (unsigned long long)key, bit);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x76U: { /* Trigger callback by key */
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u64 key = (nw >= 2U) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            bool found = false;
            u32 bit = 0U;
            Result rcs = 0;
            for (u32 i = 0U; i < 32U; i++) {
                if (st->reg[i].used && st->reg[i].key == key) {
                    found = true;
                    bit = st->reg[i].bit;
                    st->reg[i].used = false;
                    if (bit < 1024U) {
                        st->bitmap[bit >> 5] |= (1U << (bit & 31U));
                    }
                    rcs = (st->wev_1b != INVALID_HANDLE) ? svcSignalEvent(st->wev_1b) : MAKERESULT(243, 2);
                    break;
                }
            }
            if (s_s4_sub_log < 16U) {
                s_s4_sub_log++;
                dbg("[gsv:s4:sub] TIPC 0x76 inst=%u key=0x%llx found=%d bit=%u sig=0x%x\n",
                    inst, (unsigned long long)key, found ? 1 : 0, bit, rcs);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x7fU:
        case 0x80U:
        case 0x81U:
        case 0xd9U: /* Control/Config (5 words) -> Result */
        case 0xdaU:
        case 0x10bU:
        case 0x10cU:
        case 0x115U:
        case 0x116U:
        case 0x117U:
        case 0x118U:
        case 0x119U:
        case 0x11aU:
        case 0x11bU:
        case 0x11cU:
        case 0x11dU:
        case 0x11eU:
        case 0x11fU:
        case 0x120U:
        case 0x13eU:
        case 0x14bU:
        case 0x16fU:
        case 0x170U:
        case 0x171U:
        case 0x173U:
        case 0x174U:
        case 0x176U:
        case 0x177U:
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x1bU: {
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result rcc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(rcc)) {
                build_tipc_reply(ctx, tls, type, rcc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            if (st->wev_1b != INVALID_HANDLE) {
                svcCloseHandle(st->wev_1b);
            }
            st->wev_1b = wev;
            memset(st->bitmap, 0, sizeof(st->bitmap));
            memset(st->reg, 0, sizeof(st->reg));
            dbg("[gsv:s4:sub] TIPC 0x1b inst=%u -> move rev=0x%x\n", inst, rev);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        case 0x26U:
        case 0x2fU:
            reply_tipc_move_event(ctx, tls, type);
            return;
        case 0x15U:
        case 0x147U:
        case 0x175U: {
            u32 z = 0U;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &z);
            return;
        }
        case 0x151U: {
            static u32 s_gsv_s4_sub_surf_id = 1U;
            static u32 s_s4_sub_151_log = 0U;
            u32 id = s_gsv_s4_sub_surf_id++;
            if (s_s4_sub_151_log < 8U) {
                s_s4_sub_151_log++;
                dbg("[gsv:s4:sub] TIPC 0x151 inst=%u -> id=%u\n", inst, id);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x7aU:
        case 0x172U: {
            u32 z[2] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, z);
            return;
        }
        case 0xe4U: {
            if (s_s4_sub_log < 16U) {
                s_s4_sub_log++;
                dbg("[gsv:s4:sub] TIPC 0xe4 inst=%u -> avail=0xffff\n", inst);
            }
            u32 z[2] = { 0xFFFFU, 0U };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, z);
            return;
        }
        case 0x45U:
        case 0x77U:
        case 0x78U: {
            u32 z[3] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 3U, z);
            return;
        }
        case 0x197U: {
            u32 z[4] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, z);
            return;
        }
        case 0x7bU:
        case 0x7cU: {
            u32 z[6] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, z);
            return;
        }
        case 0xf4U:
        case 0xf5U:
        case 0xf6U:
        case 0xf7U:
        case 0xf8U: {
            if (s_s4_sub_log < 16U) {
                s_s4_sub_log++;
                dbg("[gsv:s4:sub] TIPC 0x%x inst=%u -> avail=0xffff\n", type, inst);
            }
            u32 z[6] = { 0xFFFFU, 0U, 0U, 0U, 0U, 0U };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, z);
            return;
        }
        case 0x179U: {
            u32 z[32] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 32U, z);
            return;
        }
        default:
            dbg("[gsv:s4] UNHANDLED sub TIPC type=0x%x words=%u copy=%u move=%u pid=%llu\n",
                type, req->meta.num_data_words, req->meta.num_copy_handles,
                req->meta.num_move_handles, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

typedef struct {
    Handle wev_1b;
    u32 bitmap[32];
    struct {
        u64 key;
        u32 bit;
        bool used;
    } reg[32];
} GsvS4ChanState;

static Mutex g_s4_chan_mtx;
static GsvS4ChanState g_gsv_s4_chan[8];
static bool g_gsv_s4_chan_init = false;

static void gsv_s4_chan_ensure_init(void) {
    if (g_gsv_s4_chan_init) return;
    for (u32 i = 0U; i < 8U; i++) {
        g_gsv_s4_chan[i].wev_1b = INVALID_HANDLE;
        memset(g_gsv_s4_chan[i].bitmap, 0, sizeof(g_gsv_s4_chan[i].bitmap));
        memset(g_gsv_s4_chan[i].reg, 0, sizeof(g_gsv_s4_chan[i].reg));
    }
    g_gsv_s4_chan_init = true;
}

static void handle_gsv_s4_chan_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                    const HipcParsedRequest *req, u32 type) {
    gsv_s4_chan_ensure_init();
    static u32 s_s4_chan_log = 0U;
    u8 inst = (slot && slot->root_obj.storage_id < 8U) ? slot->root_obj.storage_id : 7U;
    GsvS4ChanState *st = &g_gsv_s4_chan[inst];

    switch (type) {
        case 0x11U: {
            u32 id = 1U;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x1bU: {
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result rcc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(rcc)) {
                build_tipc_reply(ctx, tls, type, rcc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            mutexLock(&g_s4_chan_mtx);
            if (st->wev_1b != INVALID_HANDLE) {
                svcCloseHandle(st->wev_1b);
            }
            st->wev_1b = wev;
            memset(st->bitmap, 0, sizeof(st->bitmap));
            memset(st->reg, 0, sizeof(st->reg));
            mutexUnlock(&g_s4_chan_mtx);
            dbg("[gsv:s4:chan] TIPC 0x1b inst=%u -> move rev=0x%x\n", inst, rev);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        case 0x89U: {
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u32 bit = (nw >= 5U) ? dw[4] : 0U;
            dbg("[gsv:s4:chan] TIPC 0x89 inst=%u nw=%u bit=%u\n", inst, nw, bit);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x77U: { /* Register callback (u64 key, u32 bit) */
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u64 key = (nw >= 2U) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            u32 bit = (nw >= 3U) ? dw[2] : 0U;
            mutexLock(&g_s4_chan_mtx);
            bool stored = false;
            for (u32 i = 0U; i < 32U; i++) {
                if (st->reg[i].used && st->reg[i].key == key) {
                    st->reg[i].bit = bit;
                    stored = true;
                    break;
                }
            }
            if (!stored) {
                for (u32 i = 0U; i < 32U; i++) {
                    if (!st->reg[i].used) {
                        st->reg[i].used = true;
                        st->reg[i].key = key;
                        st->reg[i].bit = bit;
                        break;
                    }
                }
            }
            mutexUnlock(&g_s4_chan_mtx);
            if (s_s4_chan_log < 16U) {
                s_s4_chan_log++;
                dbg("[gsv:s4:chan] TIPC 0x77 inst=%u key=0x%llx bit=%u\n",
                    inst, (unsigned long long)key, bit);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x76U: { /* Trigger callback by key */
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u64 key = (nw >= 2U) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            bool found = false;
            u32 bit = 0U;
            Result rcs = 0;
            mutexLock(&g_s4_chan_mtx);
            for (u32 i = 0U; i < 32U; i++) {
                if (st->reg[i].used && st->reg[i].key == key) {
                    found = true;
                    bit = st->reg[i].bit;
                    st->reg[i].used = false;
                    if (bit < 1024U) {
                        st->bitmap[bit >> 5] |= (1U << (bit & 31U));
                    }
                    rcs = (st->wev_1b != INVALID_HANDLE) ? svcSignalEvent(st->wev_1b) : MAKERESULT(243, 2);
                    break;
                }
            }
            mutexUnlock(&g_s4_chan_mtx);
            if (s_s4_chan_log < 16U) {
                s_s4_chan_log++;
                dbg("[gsv:s4:chan] TIPC 0x76 inst=%u key=0x%llx found=%d bit=%u sig=0x%x\n",
                    inst, (unsigned long long)key, found ? 1 : 0, bit, rcs);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x25U: { /* Read bitmap[32] -> Type-B recv buffer */
            u32 tmp[32];
            mutexLock(&g_s4_chan_mtx);
            memcpy(tmp, st->bitmap, sizeof(tmp));
            memset(st->bitmap, 0, sizeof(st->bitmap));
            mutexUnlock(&g_s4_chan_mtx);
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0U) {
                size_t n = (bsz < sizeof(tmp)) ? bsz : sizeof(tmp);
                memcpy(ob, tmp, n);
                if (bsz > n) memset((u8 *)ob + n, 0, bsz - n);
            }
            if (s_s4_chan_log < 16U) {
                s_s4_chan_log++;
                dbg("[gsv:s4:chan] TIPC 0x25 inst=%u bsz=%zu w0=0x%x\n", inst, bsz, tmp[0]);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x8aU:
            if (s_s4_chan_log < 16U) {
                s_s4_chan_log++;
                dbg("[gsv:s4:chan] TIPC 0x8a inst=%u words=%u\n", inst, req->meta.num_data_words);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x33cU:
        case 0x33dU:
        case 0x33eU:
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x84U: {
            if (s_s4_chan_log < 16U) {
                s_s4_chan_log++;
                dbg("[gsv:s4:chan] TIPC 0x84 inst=%u words=%u\n", inst, req->meta.num_data_words);
            }
            u32 z[4] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, z);
            return;
        }
        case 0x38bU: {
            u32 z[4] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, z);
            return;
        }
        case 0x93U: {
            static u32 s_s4_chan_93_log = 0U;
            if (s_s4_chan_93_log < 8U) {
                s_s4_chan_93_log++;
                dbg("[gsv:s4:chan] TIPC 0x93 inst=%u words=%u\n", inst, req->meta.num_data_words);
            }
            u32 z[40] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 40U, z);
            return;
        }
        case 0x33bU: {
            static u32 s_chan_id = 1U;
            u32 id = s_chan_id++;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x36dU: {
            u32 z[32] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 32U, z);
            return;
        }
        default:
            dbg("[gsv:s4] UNHANDLED chan TIPC type=0x%x words=%u copy=%u move=%u pid=%llu\n",
                type, req->meta.num_data_words, req->meta.num_copy_handles,
                req->meta.num_move_handles, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_vi2_root_tipc(ServerCtx *ctx, void *tls, const HipcParsedRequest *req,
                                 u32 type, const char *name) {
    switch (type) {
        case 0x11U: { /* GetDisplayService */
            dbg("[%s] TIPC 0x11 OpenDisplayService words=%u pid=%llu\n",
                name, req->meta.num_data_words, (unsigned long long)req->pid);
            reply_tipc_move_obj(ctx, tls, type, OBJ_VI2_DISP);
            return;
        }
        default: {
            dbg("[%s] UNHANDLED TIPC type=0x%x words=%u pid=%llu\n",
                name, type, req->meta.num_data_words, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, MAKERESULT(114, 1), INVALID_HANDLE, 0U, NULL);
            return;
        }
    }
}

static void handle_vi2_disp_tipc(ServerCtx *ctx, void *tls, const HipcParsedRequest *req, u32 type) {
    static u64 s_vi2_prop_seq = 1ULL;
    switch (type) {
        case 0x1a1U: /* omm display event -> move event */
        case 0x3ffU: { /* am display event (nx2_am 0xa916d570) -> move event */
            dbg("[vi2:disp] TIPC 0x%x -> move event pid=%llu\n", type, (unsigned long long)req->pid);
            reply_tipc_move_event(ctx, tls, type);
            return;
        }
        case 0x241U: /* adraw/am layer/display object create -> unique incrementing id */
        case 0x255U: {
            static u32 s_vi2_obj_id = 1U;
            u32 out_id = s_vi2_obj_id++;
            dbg("[vi2:disp] TIPC 0x%x -> id=%u pid=%llu\n", type, out_id, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &out_id);
            return;
        }
        case 0x400U: { /* am display bool query (nx2_am 0xa916d620) -> rc=0, u8=0 */
            u32 val = 0U;
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &val);
            return;
        }
        case 0x331U: /* omm vi2:disp copy event handle */
        case 0x395U:
        case 0x398U: {
            memset(tls, 0, 0x80);
            HipcRequest r = hipcMakeRequestInline(tls,
                .type = type,
                .num_copy_handles = 1,
                .num_data_words = 1,
                .num_recv_statics = 2);
            r.copy_handles[0] = g_anif_rev;
            r.data_words[0] = 0U;
            r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
            r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
            return;
        }
        case 0x20fU:
        case 0x210U:
        case 0x211U:
        case 0x212U:
        case 0x214U:
        case 0x215U:
        case 0x218U:
        case 0x219U:
        case 0x21cU:
        case 0x21dU:
        case 0x21eU:
        case 0x257U:
        case 0x332U:
        case 0x39aU:
        case 0x3fcU:
        case 0x3fdU:
        case 0x3feU:
        case 0x4c1U:
        case 0x4c5U:
        case 0x4c6U:
        case 0x4c7U:
        case 0x4c8U:
        case 0x4caU:
        case 0x4cbU:
        case 0x4ccU:
        case 0x4cdU:
        case 0x4d1U:
        case 0x525U:
        case 0x4d2U:
        case 0x589U:
        case 0x58aU:
        case 0x59eU:
        case 0x5a0U:
        case 0x5a7U:
        case 0x5a8U: {
            static u32 s_vi2_misc_log = 0U;
            if (s_vi2_misc_log < 24U) {
                s_vi2_misc_log++;
                dbg("[vi2:disp] TIPC 0x%x words=%u\n", type, req->meta.num_data_words);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x334U: {
            static u32 s_vi2_334_log = 0U;
            if (s_vi2_334_log < 24U) {
                s_vi2_334_log++;
                dbg("[vi2:disp] TIPC 0x334 words=%u\n", req->meta.num_data_words);
            }
            if (req->data.data_words && req->meta.num_data_words >= 4U) {
                u64 seq = 0ULL;
                memcpy(&seq, &req->data.data_words[2], sizeof(seq));
                if (seq > s_vi2_prop_seq) s_vi2_prop_seq = seq;
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x335U:
        case 0x396U: {
            static u32 s_vi2_335_log = 0U;
            if (s_vi2_335_log < 24U) {
                s_vi2_335_log++;
                dbg("[vi2:disp] TIPC 0x%x words=%u\n", type, req->meta.num_data_words);
            }
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0) memset(ob, 0, bsz);
            u64 out_seq = s_vi2_prop_seq;
            u64 out_sz  = (u64)bsz;
            u32 z[4];
            memcpy(&z[0], &out_seq, sizeof(out_seq));
            memcpy(&z[2], &out_sz, sizeof(out_sz));
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, z);
            return;
        }
        case 0x5aaU: {
            static u32 s_vi2_5aa_log = 0U;
            if (s_vi2_5aa_log < 24U) {
                s_vi2_5aa_log++;
                dbg("[vi2:disp] TIPC 0x5aa words=%u\n", req->meta.num_data_words);
            }
            u32 z[6] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, z);
            return;
        }
        case 0x39bU: {
            static u32 s_vi2_39b_log = 0U;
            if (s_vi2_39b_log < 24U) {
                s_vi2_39b_log++;
                dbg("[vi2:disp] TIPC 0x39b words=%u\n", req->meta.num_data_words);
            }
            u32 z[7] = { 1U, 0x00000101U, 1U, 0U, 0U, 0U, 0U };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 7U, z);
            return;
        }
        case 0x397U: {
            u32 z[2] = {0};
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, z);
            return;
        }
        default: {
            dbg("[vi2:disp] UNHANDLED TIPC type=0x%x words=%u pid=%llu\n",
                type, req->meta.num_data_words, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, MAKERESULT(114, 1), INVALID_HANDLE, 0U, NULL);
            return;
        }
    }
}

typedef struct {
    u32 id;
    u32 wh_packed;
    u32 color_fmt;
    u32 size;
} GsvImgMeta;

static void gsv_fill_img_desc(const GsvImgMeta *imgs, u32 img_id, u32 *out, u32 *out_sz, u32 *out_wh, u32 *out_fmt) {
    u32 wh  = 1279U | (719U << 16);
    u32 fmt = 1U;
    u32 sz  = 0x01000000U;
    if (img_id != 0U) {
        for (u32 k = 0U; k < 64U; k++) {
            if (imgs[k].id == img_id) {
                wh  = imgs[k].wh_packed;
                fmt = imgs[k].color_fmt;
                sz  = imgs[k].size;
                break;
            }
        }
    }
    out[4]  = 1U;  /* desc[0] checked by 0x23c0d0 */
    out[6]  = wh;  /* desc[8] = (width - 1) | ((height - 1) << 16) */
    out[12] = 1U;  /* desc[32] checked by 0x23c0e0 */
    out[13] = fmt; /* desc[36] color format checked at 0x67c060..0x67c0dc */
    out[14] = 0U;  /* desc[40] offset */
    out[15] = sz;  /* desc[44] size (!= 0 at 0x239d74) */
    if (out_sz)  *out_sz  = sz;
    if (out_wh)  *out_wh  = wh;
    if (out_fmt) *out_fmt = fmt;
}

static void handle_gsv_tipc_0xdc(ServerCtx *ctx, void *tls, const HipcParsedRequest *req,
                                 u32 type, const char *tag) {
    static Handle s_gsv_dc_keepalive[32];
    static u32 s_gsv_dc_keep_n = 0;
    const u32 *dw = req->data.data_words;
    u32 nw = req->meta.num_data_words;
    Handle tmem1 = (req->data.copy_handles && req->meta.num_copy_handles >= 2U)
        ? req->data.copy_handles[1] : INVALID_HANDLE;
    u64 tmem1_sz = 0x2000ULL;
    if (dw && nw >= 6U) {
        u64 sz = (u64)dw[4] | ((u64)dw[5] << 32);
        if (sz >= 0x1000ULL && (sz & 0xFFFULL) == 0ULL) tmem1_sz = sz;
    }
    Result mrc = MAKERESULT(243, 2);
    if (tmem1 != INVALID_HANDLE) {
        virtmemLock();
        void *va = virtmemFindAslr(tmem1_sz, 0x1000);
        mrc = svcMapTransferMemory(tmem1, va, tmem1_sz, Perm_R);
        if (R_FAILED(mrc)) mrc = svcMapTransferMemory(tmem1, va, tmem1_sz, Perm_Rw);
        if (R_FAILED(mrc)) mrc = svcMapTransferMemory(tmem1, va, tmem1_sz, Perm_None);
        virtmemUnlock();
        if (R_SUCCEEDED(mrc)) {
            memset(va, 0, tmem1_sz);
            u32 *hdr = (u32 *)va;
            hdr[0] = 1U;
            hdr[1] = 0U;
            hdr[2] = 64U;
            hdr[3] = 0x40U;
            hdr[4] = 0x0U;
            hdr[5] = 0x400U;
            hdr[6] = 0x400U;
            hdr[7] = 0x800U;
            if (tmem1_sz >= 0x400ULL) {
                u64 *counters = (u64 *)((u8 *)va + 0x40U);
                for (u32 i = 0U; i <= 64U; i++) {
                    counters[i] = 0xFFFFFFFFFFFFFFFFULL;
                }
            }
            svcUnmapTransferMemory(tmem1, va, tmem1_sz);
        }
    }
    Handle wev0 = INVALID_HANDLE, rev0 = INVALID_HANDLE;
    Handle wev1 = INVALID_HANDLE, rev1 = INVALID_HANDLE;
    Result e0 = svcCreateEvent(&wev0, &rev0);
    Result e1 = svcCreateEvent(&wev1, &rev1);
    if (R_FAILED(e0) || R_FAILED(e1)) {
        if (wev0 != INVALID_HANDLE) svcCloseHandle(wev0);
        if (rev0 != INVALID_HANDLE) svcCloseHandle(rev0);
        if (wev1 != INVALID_HANDLE) svcCloseHandle(wev1);
        if (rev1 != INVALID_HANDLE) svcCloseHandle(rev1);
        dbg("[%s] TIPC 0xdc event fail e0=0x%x e1=0x%x\n", tag, e0, e1);
        build_tipc_reply(ctx, tls, type, R_FAILED(e0) ? e0 : e1, INVALID_HANDLE, 0U, NULL);
        return;
    }
    u32 keep_cnt = 0U;
    bool keep_has0 = false;
    mutexLock(&g_gsvsync_mtx);
    if (s_gsv_dc_keep_n + 2U <= 32U) {
        s_gsv_dc_keepalive[s_gsv_dc_keep_n++] = rev0;
        s_gsv_dc_keepalive[s_gsv_dc_keep_n++] = wev1;
        keep_cnt = s_gsv_dc_keep_n;
        keep_has0 = (s_gsv_dc_keepalive[0] != INVALID_HANDLE);
    } else {
        svcCloseHandle(rev0);
        svcCloseHandle(wev1);
    }
    mutexUnlock(&g_gsvsync_mtx);
    Handle moves[2] = { wev0, rev1 };
    dbg("[%s] TIPC 0xdc map=0x%x sz=0x%llx ev0=0x%x ev1=0x%x keep=%u\n",
        tag, mrc, (unsigned long long)tmem1_sz, wev0, rev1,
        (keep_cnt && keep_has0) ? keep_cnt : 0U);
    build_tipc_reply_moves(ctx, tls, type, 0, 2U, moves, 0U, NULL);
}

static u64 extract_req_pid(const HipcParsedRequest *req) {
    if (req->pid != 0ULL) return req->pid;
    if (req->data.copy_handles) {
        for (u32 i = 0; i < req->meta.num_copy_handles; i++) {
            Handle h = req->data.copy_handles[i];
            if (h != INVALID_HANDLE) {
                u64 pid = 0ULL;
                if (R_SUCCEEDED(svcGetProcessId(&pid, h)) && pid != 0ULL) {
                    return pid;
                }
            }
        }
    }
    return 0ULL;
}

typedef struct {
    bool used;
    u64  pid;
    u32  handle;
    u64  cpu_start;
    u64  size;
} GsvMemReg;

typedef struct {
    bool used;
    u8   synced;
    u8   hot;
    u16  unchanged_streak;
    u16  skip_left;
    u64  pid;
    u64  gpu_start;
    u64  cpu_start;
    u64  size;
    u64  last_hash;
    u64 *chunk_hashes;
    u32  num_chunks;
} GsvVaMap;

typedef struct {
    bool used;
    u64  pid;
    u64  start;
} GsvSemRegion;

#define MAX_GSV_MEM_REGS   256U
#define MAX_GSV_VA_MAPS    512U
#define MAX_GSV_SEM_REGS    64U
#define MAX_GPU_CHANS       32U
#define MAX_GPU_CHUNKS_PER_MAP 600U

static Mutex        g_gpu_va_mtx;
static GsvMemReg    g_gsv_mem_regs[MAX_GSV_MEM_REGS];
static GsvVaMap     g_gsv_va_maps[MAX_GSV_VA_MAPS];
static GsvSemRegion g_gsv_sem_regs[MAX_GSV_SEM_REGS];
static u32          g_gpu_va_map_cursor = 0U;

#define NX2_GPU_BRIDGE_PHYS  0x090C0000ULL
#define NX2_GPU_BRIDGE_SIZE  0x10000ULL
#define NX2_GPU_BRIDGE_MAGIC 0x4732584EU
#define NX2_GPU_PKT_REG_MEM  1U
#define NX2_GPU_PKT_MAP_VA   2U
#define NX2_GPU_PKT_UNMAP_VA 3U
#define NX2_GPU_PKT_SWAP     4U
#define NX2_GPU_PKT_GPFIFO   5U
#define NX2_GPU_PKT_PRESENT   6U
#define NX2_GPU_PKT_SEM       7U
#define NX2_GPU_PKT_ALLOC_OBJ 8U
#define NX2_GPU_PKT_MEM_DATA  9U
#define NX2_GPU_MEM_CHUNK_SZ  0xE000U

static Mutex g_gpu_bridge_mtx;

typedef struct {
    u64 pid;
    u64 cpu_start;
    u64 size;
    u32 handle;
    u32 pad;
} GpuBridgeRegMemPkt;

typedef struct {
    u64 pid;
    u64 gpu_start;
    u64 cpu_start;
    u64 size;
} GpuBridgeMapVaPkt;

typedef struct {
    u64 pid;
    u64 gpu_start;
    u64 size;
} GpuBridgeUnmapVaPkt;

typedef struct {
    u64 pid;
    u64 gpu_va;
    u64 size;
    u32 img_id;
    u32 width;
    u32 height;
    u32 fmt;
} GpuBridgeSwapPkt;

typedef struct {
    u64 pid;
    u64 gpu_addr;
    u32 fd;
    u32 dwords;
    u32 words[256];
} GpuBridgeGpfifoPkt;

typedef struct {
    u64 pid;
    u64 gpu_va;
    u64 cpu_va;
    u32 payload;
    u32 size;
} GpuBridgeSemPkt;

typedef struct {
    u64 pid;
    u32 fd;
    u32 class_num;
    u32 flags;
    u32 pad;
} GpuBridgeAllocObjPkt;

typedef struct {
    u64 pid;
    u64 gpu_va;
    u32 size;
    u32 pad;
    u8  data[NX2_GPU_MEM_CHUNK_SZ];
} GpuBridgeMemPkt;

typedef struct {
    u64 pid;
    u64 gpu_va;
    u32 img_id;
    u32 frame_idx;
} GpuBridgePresentPkt;

static void gpu_bridge_init(void) {
    u64 va = 0ULL, out_sz = 0ULL;
    Result rc = svcQueryMemoryMapping(&va, &out_sz, NX2_GPU_BRIDGE_PHYS, NX2_GPU_BRIDGE_SIZE);
    if (R_FAILED(rc) || va == 0ULL) {
        dbg("[pm_nx2] gpu_bridge svcQueryMemoryMapping rc=0x%x\n", rc);
        return;
    }
    u32 magic = *(const volatile u32 *)(uintptr_t)(va + 0x0000ULL);
    if (magic != NX2_GPU_BRIDGE_MAGIC) {
        dbg("[pm_nx2] gpu_bridge unexpected magic=0x%x at va=0x%llx\n",
            magic, (unsigned long long)va);
        return;
    }
    u32 status = *(const volatile u32 *)(uintptr_t)(va + 0x0008ULL);
    g_gpu_bridge_va = va;
    dbg("[pm_nx2] gpu_bridge mapped va=0x%llx magic=0x%x status=0x%x\n",
        (unsigned long long)va, magic, status);
}

static void gpu_bridge_send(u32 pkt_type, const void *payload, u32 len) {
    if (g_gpu_bridge_va == 0ULL || len > 0xF000U) return;
    u32 status = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0008ULL);
    if ((status & 1U) == 0U) return;

    mutexLock(&g_gpu_bridge_mtx);
    status = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0008ULL);
    if ((status & 1U) != 0U) {
        const u8 *src = (const u8 *)payload;
        volatile u64 *dst64 = (volatile u64 *)(uintptr_t)(g_gpu_bridge_va + 0x1000ULL);
        u32 n64 = len / 8U;
        u32 wi = 0U;
        for (; wi + 4U <= n64; wi += 4U) {
            u64 w0 = 0ULL, w1 = 0ULL, w2 = 0ULL, w3 = 0ULL;
            const u8 *p = src + ((size_t)wi * 8U);
            memcpy(&w0, p, 8U);
            memcpy(&w1, p + 8U, 8U);
            memcpy(&w2, p + 16U, 8U);
            memcpy(&w3, p + 24U, 8U);
            dst64[wi]      = w0;
            dst64[wi + 1U] = w1;
            dst64[wi + 2U] = w2;
            dst64[wi + 3U] = w3;
        }
        for (; wi < n64; wi++) {
            u64 w = 0ULL;
            memcpy(&w, src + ((size_t)wi * 8U), 8U);
            dst64[wi] = w;
        }
        u32 done = n64 * 8U;
        if (done + 4U <= len) {
            u32 w = 0U;
            memcpy(&w, src + done, 4U);
            *(volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x1000ULL + done) = w;
            done += 4U;
        }
        volatile u8 *dst8 = (volatile u8 *)(uintptr_t)(g_gpu_bridge_va + 0x1000ULL);
        for (u32 j = done; j < len; j++) {
            dst8[j] = src[j];
        }
        __asm__ volatile("dmb ishst" ::: "memory");
        *(volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x000CULL) = pkt_type;
        *(volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0010ULL) = len;
        __asm__ volatile("dsb sy" ::: "memory");
        *(volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0014ULL) = 1U;
    }
    mutexUnlock(&g_gpu_bridge_mtx);
}

static void gsv_va_reset_slot_locked(GsvVaMap *m) {
    if (!m) return;
    free(m->chunk_hashes);
    m->chunk_hashes = NULL;
    m->num_chunks = 0U;
    m->synced = 0U;
    m->hot = 0U;
    m->unchanged_streak = 0U;
    m->skip_left = 0U;
    m->last_hash = 0ULL;
}

static void gsv_va_add_map_locked(u64 pid, u64 gpu_start, u64 cpu_start, u64 size) {
    if (size == 0ULL) return;
    for (u32 i = 0; i < MAX_GSV_VA_MAPS; i++) {
        if (g_gsv_va_maps[i].used && g_gsv_va_maps[i].pid == pid &&
            g_gsv_va_maps[i].gpu_start == gpu_start && g_gsv_va_maps[i].size == size) {
            g_gsv_va_maps[i].cpu_start = cpu_start;
            gsv_va_reset_slot_locked(&g_gsv_va_maps[i]);
            return;
        }
    }
    for (u32 k = 0; k < MAX_GSV_VA_MAPS; k++) {
        u32 idx = (g_gpu_va_map_cursor + k) % MAX_GSV_VA_MAPS;
        if (!g_gsv_va_maps[idx].used) {
            gsv_va_reset_slot_locked(&g_gsv_va_maps[idx]);
            g_gsv_va_maps[idx].used = true;
            g_gsv_va_maps[idx].pid = pid;
            g_gsv_va_maps[idx].gpu_start = gpu_start;
            g_gsv_va_maps[idx].cpu_start = cpu_start;
            g_gsv_va_maps[idx].size = size;
            g_gpu_va_map_cursor = (idx + 1U) % MAX_GSV_VA_MAPS;
            return;
        }
    }
    u32 idx = g_gpu_va_map_cursor;
    gsv_va_reset_slot_locked(&g_gsv_va_maps[idx]);
    g_gsv_va_maps[idx].used = true;
    g_gsv_va_maps[idx].pid = pid;
    g_gsv_va_maps[idx].gpu_start = gpu_start;
    g_gsv_va_maps[idx].cpu_start = cpu_start;
    g_gsv_va_maps[idx].size = size;
    g_gpu_va_map_cursor = (idx + 1U) % MAX_GSV_VA_MAPS;
}

static void gsv_va_register_mem(u64 pid, u32 handle, u64 cpu_start, u64 size) {
    if (size == 0ULL) return;
    mutexLock(&g_gpu_va_mtx);
    for (u32 i = 0; i < MAX_GSV_MEM_REGS; i++) {
        if (!g_gsv_mem_regs[i].used) {
            g_gsv_mem_regs[i].used = true;
            g_gsv_mem_regs[i].pid = pid;
            g_gsv_mem_regs[i].handle = handle;
            g_gsv_mem_regs[i].cpu_start = cpu_start;
            g_gsv_mem_regs[i].size = size;
            break;
        }
    }
    gsv_va_add_map_locked(pid, cpu_start, cpu_start, size);
    if (size == 0x2000ULL) {
        bool already = false;
        for (u32 i = 0; i < MAX_GSV_SEM_REGS; i++) {
            if (g_gsv_sem_regs[i].used && g_gsv_sem_regs[i].pid == pid &&
                g_gsv_sem_regs[i].start == cpu_start) {
                already = true;
                break;
            }
        }
        if (!already) {
            for (u32 i = 0; i < MAX_GSV_SEM_REGS; i++) {
                if (!g_gsv_sem_regs[i].used) {
                    g_gsv_sem_regs[i].used = true;
                    g_gsv_sem_regs[i].pid = pid;
                    g_gsv_sem_regs[i].start = cpu_start;
                    break;
                }
            }
        }
    }
    mutexUnlock(&g_gpu_va_mtx);
    {
        GpuBridgeRegMemPkt pkt = {
            .pid = pid,
            .cpu_start = cpu_start,
            .size = size,
            .handle = handle,
            .pad = 0U,
        };
        gpu_bridge_send(NX2_GPU_PKT_REG_MEM, &pkt, (u32)sizeof(pkt));
    }
}

static void gsv_va_unmap_locked(u64 pid, u64 gpu_first, u64 size) {
    u64 gpu_end = gpu_first + size;
    for (u32 i = 0; i < MAX_GSV_VA_MAPS; i++) {
        if (!g_gsv_va_maps[i].used || g_gsv_va_maps[i].pid != pid) continue;
        u64 ms = g_gsv_va_maps[i].gpu_start;
        u64 me = ms + g_gsv_va_maps[i].size;
        if (ms == gpu_first && g_gsv_va_maps[i].size == size) {
            gsv_va_reset_slot_locked(&g_gsv_va_maps[i]);
            g_gsv_va_maps[i].used = false;
        } else if (ms >= gpu_first && me <= gpu_end) {
            gsv_va_reset_slot_locked(&g_gsv_va_maps[i]);
            g_gsv_va_maps[i].used = false;
        }
    }
}

static void gsv_va_destroy_mem(u64 pid, u32 handle) {
    mutexLock(&g_gpu_va_mtx);
    for (u32 i = 0; i < MAX_GSV_MEM_REGS; i++) {
        if (g_gsv_mem_regs[i].used && g_gsv_mem_regs[i].pid == pid && g_gsv_mem_regs[i].handle == handle) {
            u64 start = g_gsv_mem_regs[i].cpu_start;
            u64 sz = g_gsv_mem_regs[i].size;
            g_gsv_mem_regs[i].used = false;
            gsv_va_unmap_locked(pid, start, sz);
            if (sz == 0x2000ULL) {
                for (u32 s = 0; s < MAX_GSV_SEM_REGS; s++) {
                    if (g_gsv_sem_regs[s].used && g_gsv_sem_regs[s].pid == pid && g_gsv_sem_regs[s].start == start) {
                        g_gsv_sem_regs[s].used = false;
                    }
                }
            }
            break;
        }
    }
    mutexUnlock(&g_gpu_va_mtx);
}

static void gsv_va_map(u64 pid, u32 handle, u64 gpu_first, u64 size, u64 mem_offset) {
    u64 cpu_start = 0ULL;
    bool mapped = false;
    mutexLock(&g_gpu_va_mtx);
    for (u32 i = 0; i < MAX_GSV_MEM_REGS; i++) {
        if (g_gsv_mem_regs[i].used && g_gsv_mem_regs[i].pid == pid && g_gsv_mem_regs[i].handle == handle) {
            cpu_start = g_gsv_mem_regs[i].cpu_start + mem_offset;
            gsv_va_add_map_locked(pid, gpu_first, cpu_start, size);
            mapped = true;
            break;
        }
    }
    mutexUnlock(&g_gpu_va_mtx);
    if (mapped) {
        GpuBridgeMapVaPkt pkt = {
            .pid = pid,
            .gpu_start = gpu_first,
            .cpu_start = cpu_start,
            .size = size,
        };
        gpu_bridge_send(NX2_GPU_PKT_MAP_VA, &pkt, (u32)sizeof(pkt));
    }
}

static void gsv_va_unmap(u64 pid, u64 gpu_first, u64 size) {
    mutexLock(&g_gpu_va_mtx);
    gsv_va_unmap_locked(pid, gpu_first, size);
    mutexUnlock(&g_gpu_va_mtx);
    GpuBridgeUnmapVaPkt pkt = {
        .pid = pid,
        .gpu_start = gpu_first,
        .size = size,
    };
    gpu_bridge_send(NX2_GPU_PKT_UNMAP_VA, &pkt, (u32)sizeof(pkt));
}

static bool gsv_va_gpu_to_cpu(u64 pid, u64 gpu_va, u64 *out_cpu_va) {
    mutexLock(&g_gpu_va_mtx);
    /* Search backwards from most recently inserted slot so dynamic maps override identity. */
    for (u32 k = 1; k <= MAX_GSV_VA_MAPS; k++) {
        u32 idx = (g_gpu_va_map_cursor + MAX_GSV_VA_MAPS - k) % MAX_GSV_VA_MAPS;
        const GsvVaMap *m = &g_gsv_va_maps[idx];
        if (!m->used || m->pid != pid) continue;
        if (gpu_va >= m->gpu_start && gpu_va < m->gpu_start + m->size) {
            *out_cpu_va = m->cpu_start + (gpu_va - m->gpu_start);
            mutexUnlock(&g_gpu_va_mtx);
            return true;
        }
    }
    mutexUnlock(&g_gpu_va_mtx);
    *out_cpu_va = gpu_va;
    return false;
}

static u64 gsv_sem_mirror_cpu(u64 pid, u64 cpu_va) {
    mutexLock(&g_gpu_va_mtx);
    for (u32 i = 0; i < MAX_GSV_SEM_REGS; i++) {
        const GsvSemRegion *r = &g_gsv_sem_regs[i];
        if (!r->used || r->pid != pid) continue;
        if (cpu_va >= r->start + 0x1000ULL && cpu_va < r->start + 0x2000ULL) {
            mutexUnlock(&g_gpu_va_mtx);
            return cpu_va - 0x1000ULL;
        }
    }
    mutexUnlock(&g_gpu_va_mtx);
    return 0ULL;
}

typedef struct {
    u32  fd;
    u64  pid;
    u32  method;
    u32  subchannel;
    u32  method_count;
    u32  mode;
    u32  bound_class[8];
    u32  puller_regs[0x40];
    u32  rep_hi[8];
    u32  rep_lo[8];
    u32  rep_payload[8];
    u32  dma_hi[8];
    u32  dma_lo[8];
    u32  dma_payload[8];
} NvGpuChanState;

static NvGpuChanState g_gpu_chans[MAX_GPU_CHANS];

static NvGpuChanState *find_or_init_gpu_chan(u32 fd, u64 pid) {
    NvGpuChanState *empty = NULL;
    for (u32 i = 0; i < MAX_GPU_CHANS; i++) {
        if (g_gpu_chans[i].fd == fd && fd != 0U) {
            if (pid != 0ULL && g_gpu_chans[i].pid == 0ULL) g_gpu_chans[i].pid = pid;
            return &g_gpu_chans[i];
        }
        if (g_gpu_chans[i].fd == 0U && !empty) empty = &g_gpu_chans[i];
    }
    NvGpuChanState *dst = empty ? empty : &g_gpu_chans[0];
    memset(dst, 0, sizeof(*dst));
    dst->fd = fd ? fd : 1U;
    dst->pid = pid;
    return dst;
}

static void gpu_write_semaphore(Handle dbg_h, u64 pid, u64 gpu_va, u32 payload,
                                bool write_16b, u32 *out_releases) {
    static u32 s_sem_log_n = 0U;
    if (gpu_va < 0x10000ULL) return;
    u64 cpu_va = 0ULL;
    gsv_va_gpu_to_cpu(pid, gpu_va, &cpu_va);
    u64 ts = svcGetSystemTick() * 52ULL;
    u32 data[4] = { payload, 0U, (u32)ts, (u32)(ts >> 32) };
    size_t wsz = write_16b ? 16U : 4U;
    Result wrc = svcWriteDebugProcessMemory(dbg_h, data, cpu_va, wsz);
    u64 mirror_cpu = gsv_sem_mirror_cpu(pid, cpu_va);
    if (mirror_cpu != 0ULL) {
        svcWriteDebugProcessMemory(dbg_h, data, mirror_cpu, wsz);
    }
    if (out_releases) (*out_releases)++;
    {
        GpuBridgeSemPkt pkt = {
            .pid = pid,
            .gpu_va = gpu_va,
            .cpu_va = cpu_va,
            .payload = payload,
            .size = (u32)wsz,
        };
        gpu_bridge_send(NX2_GPU_PKT_SEM, &pkt, (u32)sizeof(pkt));
    }
    if (s_sem_log_n < 64U || R_FAILED(wrc)) {
        s_sem_log_n++;
        dbg("[gpu:sem] pid=%llu gpu=0x%llx cpu=0x%llx mirror=0x%llx val=0x%x sz=%zu rc=0x%x\n",
            (unsigned long long)pid, (unsigned long long)gpu_va, (unsigned long long)cpu_va,
            (unsigned long long)mirror_cpu, payload, wsz, wrc);
    }
}

static void gpu_exec_method(NvGpuChanState *ch, Handle dbg_h, u64 pid, u32 subch,
                            u32 method, u32 val, u32 *out_releases) {
    subch &= 7U;
    if (method < 0x40U) {
        ch->puller_regs[method] = val;
        if (method == 0x00U) {
            ch->bound_class[subch] = val & 0xFFFFU;
        } else if (method == 0x07U) { /* Host SemaphoreOperation */
            if ((val & 0xFU) == 2U) { /* WriteLong */
                u64 addr = ((u64)(ch->puller_regs[0x04] & 0xFFFFU) << 32) | ch->puller_regs[0x05];
                bool short4 = ((val & (1U << 24)) != 0U);
                gpu_write_semaphore(dbg_h, pid, addr, ch->puller_regs[0x06], !short4, out_releases);
            }
        } else if (method == 0x1BU) { /* Ampere SEM_EXECUTE */
            if ((val & 7U) == 1U) { /* RELEASE */
                u64 addr = ((u64)(ch->puller_regs[0x18] & 0x1FFFFFFU) << 32) |
                           (ch->puller_regs[0x17] & ~3U);
                gpu_write_semaphore(dbg_h, pid, addr, ch->puller_regs[0x19], false, out_releases);
            }
        }
        return;
    }

    if (method == 0x06C0U) {
        ch->rep_hi[subch] = val;
    } else if (method == 0x06C1U) {
        ch->rep_lo[subch] = val;
    } else if (method == 0x06C2U) {
        ch->rep_payload[subch] = val;
    } else if (method == 0x06C3U) {
        u32 op = val & 3U;
        if (op == 0U || op == 2U) { /* Release or ReportOnly */
            u64 addr = ((u64)(ch->rep_hi[subch] & 0xFFFFU) << 32) | ch->rep_lo[subch];
            bool is_short = (((val >> 28) & 1U) != 0U);
            gpu_write_semaphore(dbg_h, pid, addr, ch->rep_payload[subch], !is_short, out_releases);
        }
    } else if (ch->bound_class[subch] == 0xC7B5U || ch->bound_class[subch] == 0xB0B5U ||
               (ch->bound_class[subch] == 0U && subch == 4U)) {
        if (method == 0x0090U) {
            ch->dma_hi[subch] = val;
        } else if (method == 0x0091U) {
            ch->dma_lo[subch] = val;
        } else if (method == 0x0092U) {
            ch->dma_payload[subch] = val;
        } else if (method == 0x00C0U) {
            u32 sem_type = (val >> 3) & 3U;
            if (sem_type == 1U || sem_type == 2U) {
                u64 addr = ((u64)(ch->dma_hi[subch] & 0xFFFFU) << 32) | ch->dma_lo[subch];
                gpu_write_semaphore(dbg_h, pid, addr, ch->dma_payload[subch],
                                    sem_type == 2U, out_releases);
            }
        }
    }
}

static u64 gpu_hash_chunk(const u8 *data, u32 len) {
    u64 h = 14695981039346656037ULL;
    u32 nw = len >> 3;
    u32 wi = 0U;
    for (; wi + 4U <= nw; wi += 4U) {
        u64 w0 = 0ULL, w1 = 0ULL, w2 = 0ULL, w3 = 0ULL;
        const u8 *p = data + ((size_t)wi << 3);
        memcpy(&w0, p, sizeof(w0));
        memcpy(&w1, p + 8U, sizeof(w1));
        memcpy(&w2, p + 16U, sizeof(w2));
        memcpy(&w3, p + 24U, sizeof(w3));
        h = (h ^ w0) * 1099511628211ULL;
        h = (h ^ w1) * 1099511628211ULL;
        h = (h ^ w2) * 1099511628211ULL;
        h = (h ^ w3) * 1099511628211ULL;
    }
    for (; wi < nw; wi++) {
        u64 w = 0ULL;
        memcpy(&w, data + ((size_t)wi << 3), sizeof(w));
        h = (h ^ w) * 1099511628211ULL;
    }
    for (u32 b = nw << 3; b < len; b++) {
        h = (h ^ data[b]) * 1099511628211ULL;
    }
    return (h == 0ULL) ? 1ULL : h;
}

static void gpu_bridge_sync_pid_memory(Handle dbg_h, u64 pid) {
    if (g_gpu_bridge_va == 0ULL || dbg_h == INVALID_HANDLE || pid == 0ULL) return;
    u32 status = *(const volatile u32 *)(uintptr_t)(g_gpu_bridge_va + 0x0008ULL);
    if (status == 0U) return;

    struct PendingRegion {
        u64  gpu_start;
        u64  cpu_start;
        u64  size;
        u32  map_idx;
        bool is_dyn;
    };
    static GpuBridgeMemPkt s_mem_pkt;
    static u64 s_cur_hashes[MAX_GPU_CHUNKS_PER_MAP];
    static u32 s_sync_log_n = 0U;
    static u32 s_small_rr = 0U;
    static u32 s_big_rr = 0U;
    static u32 s_big_tick = 0U;
    struct PendingRegion list[24];
    u32 count = 0U;
    u64 batch_bytes = 0ULL;

    mutexLock(&g_gpu_va_mtx);
    /* Pass 1: newly mapped regions must be uploaded unconditionally once. */
    for (u32 k = 1U; k <= MAX_GSV_VA_MAPS && count < 24U; k++) {
        u32 idx = (g_gpu_va_map_cursor + MAX_GSV_VA_MAPS - k) % MAX_GSV_VA_MAPS;
        GsvVaMap *m = &g_gsv_va_maps[idx];
        if (!m->used || m->synced != 0U || m->pid != pid) continue;
        if (m->size == 0ULL || m->size > 0x2000000ULL || m->cpu_start == 0ULL) {
            m->synced = 1U;
            continue;
        }
        if (batch_bytes + m->size > 0x2000000ULL && count > 0U) break;
        list[count].gpu_start = m->gpu_start;
        list[count].cpu_start = m->cpu_start;
        list[count].size = m->size;
        list[count].map_idx = idx;
        list[count].is_dyn = false;
        m->synced = 1U;
        batch_bytes += m->size;
        count++;
    }
    /* Pass 2: Tier Hot (small/medium pools that mutated recently, gated by cooldown). */
    u32 hot_cnt = 0U;
    for (u32 k = 1U; k <= MAX_GSV_VA_MAPS && count < 22U && hot_cnt < 8U; k++) {
        u32 idx = (g_gpu_va_map_cursor + MAX_GSV_VA_MAPS - k) % MAX_GSV_VA_MAPS;
        GsvVaMap *m = &g_gsv_va_maps[idx];
        if (!m->used || m->pid != pid || m->hot == 0U || m->size == 0ULL || m->size > 0x200000ULL || m->cpu_start == 0ULL) continue;
        bool already = false;
        for (u32 j = 0; j < count; j++) {
            if (list[j].gpu_start == m->gpu_start) { already = true; break; }
        }
        if (already || batch_bytes + m->size > 0x400000ULL) continue;
        if (m->skip_left > 0U) {
            m->skip_left--;
            continue;
        }
        list[count].gpu_start = m->gpu_start;
        list[count].cpu_start = m->cpu_start;
        list[count].size = m->size;
        list[count].map_idx = idx;
        list[count].is_dyn = true;
        batch_bytes += m->size;
        count++;
        hot_cnt++;
    }
    /* Pass 3: Tier A (small/medium round-robin <= 2 MiB, capped at 4 per submit). */
    u32 small_cnt = 0U;
    for (u32 step = 0U; step < MAX_GSV_VA_MAPS && count < 22U && small_cnt < 8U; step++) {
        u32 idx = s_small_rr;
        s_small_rr = (s_small_rr + 1U) % MAX_GSV_VA_MAPS;
        GsvVaMap *m = &g_gsv_va_maps[idx];
        if (!m->used || m->pid != pid || m->size == 0ULL || m->size > 0x200000ULL || m->cpu_start == 0ULL) continue;
        bool already = false;
        for (u32 j = 0; j < count; j++) {
            if (list[j].gpu_start == m->gpu_start) { already = true; break; }
        }
        if (already || batch_bytes + m->size > 0x400000ULL) continue;
        if (m->skip_left > 0U) {
            m->skip_left--;
            continue;
        }
        list[count].gpu_start = m->gpu_start;
        list[count].cpu_start = m->cpu_start;
        list[count].size = m->size;
        list[count].map_idx = idx;
        list[count].is_dyn = true;
        batch_bytes += m->size;
        count++;
        small_cnt++;
    }
    /* Pass 4: Tier B (> 2 MiB .. 32 MiB), at most 1 region every 4th submit with cooldown. */
    if ((++s_big_tick & 3U) == 0U) {
        for (u32 step = 0U; step < MAX_GSV_VA_MAPS && count < 24U; step++) {
            u32 idx = s_big_rr;
            s_big_rr = (s_big_rr + 1U) % MAX_GSV_VA_MAPS;
            GsvVaMap *m = &g_gsv_va_maps[idx];
            if (!m->used || m->pid != pid || m->size <= 0x200000ULL || m->size > 0x2000000ULL || m->cpu_start == 0ULL) continue;
            bool already = false;
            for (u32 j = 0; j < count; j++) {
                if (list[j].gpu_start == m->gpu_start) { already = true; break; }
            }
            if (already || batch_bytes + m->size > 0x2400000ULL) continue;
            if (m->skip_left > 0U) {
                m->skip_left--;
                continue;
            }
            list[count].gpu_start = m->gpu_start;
            list[count].cpu_start = m->cpu_start;
            list[count].size = m->size;
            list[count].map_idx = idx;
            list[count].is_dyn = true;
            batch_bytes += m->size;
            count++;
            break;
        }
    }
    mutexUnlock(&g_gpu_va_mtx);

    u32 synced_bytes = 0U;
    u32 synced_regions = 0U;
    for (u32 i = 0U; i < count; i++) {
        u32 nc = (u32)((list[i].size + (u64)NX2_GPU_MEM_CHUNK_SZ - 1ULL) / (u64)NX2_GPU_MEM_CHUNK_SZ);
        if (nc == 0U || nc > MAX_GPU_CHUNKS_PER_MAP) continue;

        bool slot_valid = false;
        mutexLock(&g_gpu_va_mtx);
        GsvVaMap *m = &g_gsv_va_maps[list[i].map_idx];
        if (m->used && m->pid == pid && m->gpu_start == list[i].gpu_start && m->size == list[i].size) {
            slot_valid = true;
            if (!m->chunk_hashes || m->num_chunks != nc) {
                free(m->chunk_hashes);
                m->chunk_hashes = (u64 *)calloc(nc, sizeof(u64));
                m->num_chunks = m->chunk_hashes ? nc : 0U;
            }
            if (list[i].is_dyn && m->chunk_hashes && m->num_chunks == nc) {
                memcpy(s_cur_hashes, m->chunk_hashes, (size_t)nc * sizeof(u64));
            } else {
                memset(s_cur_hashes, 0, (size_t)nc * sizeof(u64));
            }
        }
        mutexUnlock(&g_gpu_va_mtx);
        if (!slot_valid) continue;

        /* Single-pass chunk hash + immediate dirty-chunk upload (no double-read). */
        bool read_ok = true;
        bool any_changed = false;
        for (u32 ci = 0U; ci < nc; ci++) {
            u64 off = (u64)ci * (u64)NX2_GPU_MEM_CHUNK_SZ;
            u64 rem = list[i].size - off;
            u32 chunk = (rem > (u64)NX2_GPU_MEM_CHUNK_SZ) ? NX2_GPU_MEM_CHUNK_SZ : (u32)rem;
            Result rc = svcReadDebugProcessMemory(s_mem_pkt.data, dbg_h, list[i].cpu_start + off, chunk);
            if (R_FAILED(rc)) {
                read_ok = false;
                break;
            }
            u64 ch = gpu_hash_chunk(s_mem_pkt.data, chunk);
            if (!list[i].is_dyn || s_cur_hashes[ci] == 0ULL || ch != s_cur_hashes[ci]) {
                s_cur_hashes[ci] = ch;
                s_mem_pkt.pid = pid;
                s_mem_pkt.gpu_va = list[i].gpu_start + off;
                s_mem_pkt.size = chunk;
                s_mem_pkt.pad = 0U;
                gpu_bridge_send(NX2_GPU_PKT_MEM_DATA, &s_mem_pkt,
                                (u32)(offsetof(GpuBridgeMemPkt, data) + chunk));
                any_changed = true;
                synced_bytes += chunk;
            }
        }

        if (!read_ok) continue;
        if (any_changed) synced_regions++;

        mutexLock(&g_gpu_va_mtx);
        m = &g_gsv_va_maps[list[i].map_idx];
        if (m->used && m->pid == pid && m->gpu_start == list[i].gpu_start && m->size == list[i].size) {
            if (m->chunk_hashes && m->num_chunks == nc) {
                memcpy(m->chunk_hashes, s_cur_hashes, (size_t)nc * sizeof(u64));
            }
            if (any_changed) {
                m->unchanged_streak = 0U;
                m->skip_left = 0U;
                if (m->size <= 0x200000ULL) m->hot = 1U;
            } else {
                if (m->unchanged_streak < 64U) m->unchanged_streak++;
                if (m->size <= 0x100000ULL) {
                    if (m->unchanged_streak >= 4U) m->hot = 0U;
                    /* Keep staleness bounded: descriptor pools (TIC/TSC) must never lag more than 1 submit. */
                    m->skip_left = (m->unchanged_streak < 8U) ? 0U : 1U;
                } else {
                    m->hot = 0U;
                    m->skip_left = (m->unchanged_streak < 3U)
                                       ? 1U
                                       : (u16)((m->unchanged_streak < 8U) ? 4U : 12U);
                }
            }
        }
        mutexUnlock(&g_gpu_va_mtx);
    }
    if (synced_regions > 0U && s_sync_log_n < 16U) {
        s_sync_log_n++;
        dbg("[gpu:mem] pid=%llu synced %u regions (%u bytes)\n",
            (unsigned long long)pid, synced_regions, synced_bytes);
    }
}

static void gpu_process_submit_gpfifo(u64 pid, u32 fd, const u64 *entries, u32 num_entries) {
    static u32 s_pb_log_n = 0U;
    static u32 s_pb_chunk[256];
    if (pid == 0ULL || !entries || num_entries == 0U) {
        if (s_pb_log_n < 16U) {
            s_pb_log_n++;
            dbg("[gpu:pb] SKIP pid=%llu fd=%u entries=%p num=%u\n",
                (unsigned long long)pid, fd, (const void *)entries, num_entries);
        }
        return;
    }

    Handle dbg_h = INVALID_HANDLE;
    Result drc = 0;
    for (int attempt = 0; attempt < 20; attempt++) {
        drc = svcDebugActiveProcess(&dbg_h, pid);
        if (R_SUCCEEDED(drc)) break;
        if (R_DESCRIPTION(drc) != 122U) break; /* retry only on svc::ResultBusy (122) */
        svcSleepThread(2000000ULL);
    }
    if (R_FAILED(drc)) {
        if (s_pb_log_n < 32U) {
            s_pb_log_n++;
            dbg("[gpu:pb] svcDebugActiveProcess(pid=%llu) failed rc=0x%x\n",
                (unsigned long long)pid, drc);
        }
        return;
    }

    gpu_bridge_sync_pid_memory(dbg_h, pid);
    hid_poll_bridge_input();

    NvGpuChanState *ch = find_or_init_gpu_chan(fd, pid);
    u32 n_ent = (num_entries <= 512U) ? num_entries : 512U;
    u32 total_dwords = 0U;
    u32 releases = 0U;
    Result last_read_rc = 0;

    for (u32 i = 0; i < n_ent; i++) {
        u64 ent = entries[i];
        u64 gpu_addr = ent & 0xFFFFFFFFFFULL;
        u32 dwords = (u32)((ent >> 42) & 0x1FFFFFULL);
        if (gpu_addr < 0x10000ULL || dwords == 0U || dwords > 0x100000U) continue;

        u32 done = 0U;
        while (done < dwords) {
            u32 chunk = dwords - done;
            if (chunk > 256U) chunk = 256U;
            u64 cur_gpu = gpu_addr + ((u64)done * 4ULL);
            u64 cur_cpu = 0ULL;
            gsv_va_gpu_to_cpu(pid, cur_gpu, &cur_cpu);
            Result rrc = svcReadDebugProcessMemory(s_pb_chunk, dbg_h, cur_cpu, (size_t)chunk * 4U);
            if (R_FAILED(rrc)) {
                last_read_rc = rrc;
                break;
            }
            {
                static GpuBridgeGpfifoPkt s_pb_pkt;
                s_pb_pkt.pid = pid;
                s_pb_pkt.gpu_addr = cur_gpu;
                s_pb_pkt.fd = fd;
                s_pb_pkt.dwords = chunk;
                memcpy(s_pb_pkt.words, s_pb_chunk, (size_t)chunk * 4U);
                gpu_bridge_send(NX2_GPU_PKT_GPFIFO, &s_pb_pkt,
                                (u32)(offsetof(GpuBridgeGpfifoPkt, words) + (size_t)chunk * 4U));
            }
            total_dwords += chunk;
            for (u32 j = 0; j < chunk; j++) {
                u32 w = s_pb_chunk[j];
                if (ch->method_count > 0U) {
                    gpu_exec_method(ch, dbg_h, pid, ch->subchannel, ch->method, w, &releases);
                    if (ch->mode == 0U || ch->mode == 1U) {
                        ch->method++;
                    } else if (ch->mode == 5U) {
                        ch->method++;
                        ch->mode = 3U;
                    }
                    ch->method_count--;
                } else {
                    if (w == 0U) continue;
                    u32 mode = (w >> 29) & 7U;
                    u32 subch = (w >> 13) & 7U;
                    u32 method = w & 0x1FFFU;
                    u32 count = (w >> 16) & 0x1FFFU;
                    if (mode == 4U) { /* Inline */
                        gpu_exec_method(ch, dbg_h, pid, subch, method, count, &releases);
                    } else if (mode <= 5U) {
                        ch->mode = mode;
                        ch->subchannel = subch;
                        ch->method = method;
                        ch->method_count = count;
                    }
                }
            }
            done += chunk;
        }
    }

    svcCloseHandle(dbg_h);

    if (s_pb_log_n < 48U || R_FAILED(last_read_rc)) {
        s_pb_log_n++;
        dbg("[gpu:pb] pid=%llu fd=%u entries=%u dwords=%u releases=%u rrc=0x%x cls=[%x,%x,%x,%x,%x]\n",
            (unsigned long long)pid, fd, num_entries, total_dwords, releases, last_read_rc,
            ch->bound_class[0], ch->bound_class[1], ch->bound_class[2],
            ch->bound_class[3], ch->bound_class[4]);
    }
}

static void handle_gsv_gpu_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                const HipcParsedRequest *req, u32 type) {
    static u32 s_gsv_gpu_id = 1U;
    static GsvImgMeta s_gsv_imgs[64];
    static u32 s_gsv_img_wr = 0U;

    switch (type) {
        case 0x12U: { /* Initialize(TransferMemory, ProcessHandle, ...) -> rc */
            u64 pid = extract_req_pid(req);
            if (pid != 0ULL) slot->root_obj.client_pid = pid;
            dbg("[gsv:gpu] TIPC 0x12 Initialize words=%u pid=%llu\n",
                req->meta.num_data_words, (unsigned long long)slot->root_obj.client_pid);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x1bU: { /* RegisterProcessHandle(copy_handle=proc) -> rc */
            u64 pid = extract_req_pid(req);
            if (pid != 0ULL) slot->root_obj.client_pid = pid;
            dbg("[gsv:gpu] TIPC 0x1b RegisterProcessHandle pid=%llu\n",
                (unsigned long long)slot->root_obj.client_pid);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x75U: /* Activate -> rc */
            dbg("[gsv:gpu] TIPC 0x75 Activate\n");
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x1cU: { /* Query -> rc + 3x u64 */
            dbg("[gsv:gpu] TIPC 0x1c Query\n");
            u32 zeros[6] = { 0U, 0U, 0U, 0U, 0U, 0U };
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, zeros);
            return;
        }
        case 0x5edU:
        case 0x5eeU:
        case 0x81U:
        case 0xd9U:
        case 0x25U:
        case 0x1a1U:
        case 0x1a2U:
        case 0x13dU:
        case 0x13fU:
        case 0x148U:
        case 0x14aU:
        case 0x14bU:
        case 0x1c2U:
        case 0x1c4U:
        case 0x269U:
        case 0x26bU:
        case 0x4c1U:
        case 0x4c3U:
        case 0x525U:
        case 0x526U:
            dbg("[gsv:gpu] TIPC 0x%x\n", type);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x11U: {
            u32 v = 16U;
            dbg("[gsv:gpu] TIPC 0x11 -> %u\n", v);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &v);
            return;
        }
        case 0x147U:
        case 0x151U:
        case 0x53dU: {
            u32 id = s_gsv_gpu_id++;
            dbg("[gsv:gpu] TIPC 0x%x words=%u -> id=%u\n", type, req->meta.num_data_words, id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x53eU: {
            const u32 *dw = req->data.data_words;
            u32 nw    = req->meta.num_data_words;
            u32 fmt   = (nw >= 2U && dw && dw[1] != 0U) ? dw[1] : 1U;
            u32 wh    = (nw >= 3U && dw && dw[2] != 0U) ? dw[2] : (1279U | (719U << 16));
            u32 count = (nw >= 17U && dw && dw[16] >= 1U && dw[16] <= 16U) ? dw[16] : 1U;
            u32 qid   = (nw >= 18U && dw) ? dw[17] : 0U;
            u32 w = (wh & 0xFFFFU) + 1U;
            u32 h = (wh >> 16) + 1U;
            u32 row_bytes = (w * 4U + 511U) & ~511U;
            u32 h_aligned = (h + 127U) & ~127U;
            u32 sz = (row_bytes * h_aligned + 0xFFFFFU) & ~0xFFFFFU;
            if (sz < 0x01000000U) sz = 0x01000000U;
            u32 base_id = s_gsv_gpu_id;
            s_gsv_gpu_id += count;
            for (u32 i = 0U; i < count; i++) {
                u32 slot = (s_gsv_img_wr++) & 63U;
                s_gsv_imgs[slot].id        = base_id + i;
                s_gsv_imgs[slot].wh_packed = wh;
                s_gsv_imgs[slot].color_fmt = fmt;
                s_gsv_imgs[slot].size      = sz;
            }
            dbg("[gsv:gpu] TIPC 0x53e q=%u cnt=%u %ux%u fmt=%u sz=0x%x -> base_id=%u\n",
                qid, count, w, h, fmt, sz, base_id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &base_id);
            return;
        }
        case 0xcbU:
            dbg("[gsv:gpu] TIPC 0xcb words=%u -> 3 zeros\n", req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 3U, NULL);
            return;
        case 0x202U:
            dbg("[gsv:gpu] TIPC 0x202 words=%u -> 6 zeros\n", req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, NULL);
            return;
        case 0x179U:
            dbg("[gsv:gpu] TIPC 0x179 words=%u -> 32 zeros\n", req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 32U, NULL);
            return;
        case 0x1bcU: {
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u32 img_id = (nw >= 1U && dw) ? dw[0] : 0U;
            u32 out[37];
            u32 sz = 0U, wh = 0U, fmt = 0U;
            memset(out, 0, sizeof(out));
            gsv_fill_img_desc(s_gsv_imgs, img_id, out, &sz, &wh, &fmt);
            dbg("[gsv:gpu] TIPC 0x1bc img_id=%u -> sz=0x%x wh=0x%x fmt=%u\n",
                img_id, sz, wh, fmt);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 37U, out);
            return;
        }
        case 0x1baU: {
            static u64 s_gsv_img_next_va = 0xc000000000ULL;
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u32 img_id = (nw >= 1U && dw) ? dw[0] : 0U;
            u32 vm_id  = (nw >= 2U && dw) ? dw[1] : 0U;
            u32 out[37];
            u32 sz = 0U, wh = 0U, fmt = 0U;
            memset(out, 0, sizeof(out));
            gsv_fill_img_desc(s_gsv_imgs, img_id, out, &sz, &wh, &fmt);
            u64 stride = ((u64)sz + 0x00FFFFFFULL) & ~0x00FFFFFFULL;
            u64 va = s_gsv_img_next_va;
            s_gsv_img_next_va += stride;
            u64 va_end = va + (u64)sz - 1ULL;
            out[0]  = (u32)va;
            out[1]  = (u32)(va >> 32);
            out[2]  = (u32)va_end;
            out[3]  = (u32)(va_end >> 32);
            dbg("[gsv:gpu] TIPC 0x1ba img_id=%u vm=%u -> va=0x%llx..0x%llx sz=0x%x wh=0x%x fmt=%u\n",
                img_id, vm_id, (unsigned long long)va, (unsigned long long)va_end, sz, wh, fmt);
            {
                GpuBridgeSwapPkt pkt = {
                    .pid = slot->root_obj.client_pid,
                    .gpu_va = va,
                    .size = (u64)sz,
                    .img_id = img_id,
                    .width = (wh & 0xFFFFU) + 1U,
                    .height = (wh >> 16) + 1U,
                    .fmt = fmt,
                };
                gpu_bridge_send(NX2_GPU_PKT_SWAP, &pkt, (u32)sizeof(pkt));
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 37U, out);
            return;
        }
        case 0x1bbU:
        case 0x1beU: {
            static u32 s_present_frame = 0U;
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            hid_poll_bridge_input();
            if (type == 0x1beU) {
                GpuBridgePresentPkt pkt = {
                    .pid = slot->root_obj.client_pid,
                    .gpu_va = 0ULL,
                    .img_id = (nw >= 1U && dw) ? dw[0] : 0U,
                    .frame_idx = ++s_present_frame,
                };
                gpu_bridge_send(NX2_GPU_PKT_PRESENT, &pkt, (u32)sizeof(pkt));
            }
            dbg("[gsv:gpu] TIPC 0x%x words=%u -> rc=0\n", type, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x589U: {
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_NVDRV_A, .client_pid = slot->root_obj.client_pid };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:gpu] TIPC 0x589 -> new OBJ_NVDRV_A pid=%llu (slots=%d)\n",
                    (unsigned long long)child.client_pid, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0x200U: {
            static u8 s_gsv200_next = 0;
            u8 inst = (s_gsv200_next < 8U) ? s_gsv200_next++ : 7U;
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_200, .storage_id = inst, .client_pid = slot->root_obj.client_pid };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:gpu] TIPC 0x200 -> new OBJ_GSV_200 inst=%u pid=%llu (slots=%d)\n",
                    inst, (unsigned long long)child.client_pid, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0x141U: {
            static u8 s_gsv141_next_inst = 0U;
            u8 inst = (u8)(s_gsv141_next_inst++ & 15U);
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_141, .storage_id = inst };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:gpu] TIPC 0x141 -> new OBJ_GSV_141 inst=%u (slots=%d)\n", inst, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0x26aU: {
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_CAMERA, .client_pid = slot->root_obj.client_pid };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:gpu] TIPC 0x26a -> new OBJ_GSV_CAMERA pid=%llu (slots=%d)\n",
                    (unsigned long long)child.client_pid, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0x4c2U: {
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_CHAT, .client_pid = slot->root_obj.client_pid };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:gpu] TIPC 0x4c2 -> new OBJ_GSV_CHAT pid=%llu (slots=%d)\n",
                    (unsigned long long)child.client_pid, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0xdaU: {
            u8 inst = gsv_sync_alloc_inst();
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_SYNC, .storage_id = inst };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:gpu] TIPC 0xda -> new OBJ_GSV_SYNC inst=%u (slots=%d)\n", inst, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0x593U: {
            u32 zeros[6] = { 0U, 0U, 0U, 0U, 0U, 0U };
            dbg("[gsv:gpu] TIPC 0x593\n");
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, zeros);
            return;
        }
        case 0x83U: {
            u32 out[2] = { 0U, 0U };
            dbg("[gsv:gpu] TIPC 0x83\n");
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, out);
            return;
        }
        case 0x5f6U: {
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u32 wh = (nw >= 3U && dw && dw[2] != 0U) ? dw[2] : (1279U | (719U << 16));
            u32 w = (wh & 0xFFFFU) + 1U;
            u32 h = (wh >> 16) + 1U;
            u64 row = ((u64)w * 8ULL + 511ULL) & ~511ULL;
            u64 h_al = ((u64)h + 127ULL) & ~127ULL;
            u64 sz = (row * h_al + 0xFFFFULL) & ~0xFFFFULL;
            if (sz < 0x00100000ULL) sz = 0x00100000ULL;
            u64 align = 0x10000ULL;
            u32 out[4] = { (u32)sz, (u32)(sz >> 32), (u32)align, (u32)(align >> 32) };
            dbg("[gsv:gpu] TIPC 0x5f6 %ux%u -> sz=0x%llx align=0x%llx\n",
                w, h, (unsigned long long)sz, (unsigned long long)align);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, out);
            return;
        }
        case 0x1c3U: {
            static u64 s_gsv_1c3_id = 1ULL;
            u64 id = s_gsv_1c3_id++;
            u32 out[2] = { (u32)id, (u32)(id >> 32) };
            dbg("[gsv:gpu] TIPC 0x1c3 -> id=%llu\n", (unsigned long long)id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, out);
            return;
        }
        case 0x1bdU: {
            static u32 s_gsv_1bd_id = 1U;
            u32 id = s_gsv_1bd_id++;
            dbg("[gsv:gpu] TIPC 0x1bd -> id=%u\n", id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x1e3U: {
            static u32 s_gsv_1e3_id = 1U;
            u32 id = s_gsv_1e3_id++;
            dbg("[gsv:gpu] TIPC 0x1e3 -> id=%u\n", id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x1e0U: {
            u32 out = 1U;
            dbg("[gsv:gpu] TIPC 0x1e0 -> 1\n");
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &out);
            return;
        }
        case 0x7fU: {
            static u32 s_gsv_7f_id = 1U;
            u32 id = s_gsv_7f_id++;
            dbg("[gsv:gpu] TIPC 0x7f -> id=%u\n", id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x82U:
        case 0x80U:
        case 0x1b7U:
            dbg("[gsv:gpu] TIPC 0x%x -> 0\n", type);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0xdcU:
            handle_gsv_tipc_0xdc(ctx, tls, req, type, "gsv:gpu");
            return;
        default:
            dbg("[gsv:gpu] UNHANDLED TIPC type=0x%x words=%u copy=%u move=%u\n",
                type, req->meta.num_data_words, req->meta.num_copy_handles, req->meta.num_move_handles);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_gsv_200_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                const HipcParsedRequest *req, u32 type) {
    static Handle g_gsv_200_wev[8][64];
    static u32 s_gsv_200_id = 1U;
    const u32 *dw = req->data.data_words;
    u32 nw = req->meta.num_data_words;
    u8 inst = (slot->root_obj.storage_id < 8U) ? slot->root_obj.storage_id : 0U;
    u32 w0 = (dw && nw >= 1U) ? dw[0] : 0U;
    u32 w1 = (dw && nw >= 2U) ? dw[1] : 0U;

    switch (type) {
        case 0x1bU: {
            u32 out[2] = { 0U, 15U };
            dbg("[gsv:200] TIPC 0x1b inst=%u -> [0, 15]\n", inst);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, out);
            return;
        }
        case 0x1cU: {
            u32 id = w0;
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result rcc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(rcc)) {
                dbg("[gsv:200] TIPC 0x1c inst=%u id=%u svcCreateEvent rc=0x%x\n", inst, id, rcc);
                build_tipc_reply(ctx, tls, type, rcc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            if (id < 64U) {
                if (g_gsv_200_wev[inst][id] != INVALID_HANDLE) {
                    svcCloseHandle(g_gsv_200_wev[inst][id]);
                }
                g_gsv_200_wev[inst][id] = wev;
            } else {
                svcCloseHandle(wev);
            }
            dbg("[gsv:200] TIPC 0x1c inst=%u id=%u -> move rev=0x%x\n", inst, id, rev);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        case 0x25U: {
            u32 id = w0;
            int sig = 0;
            if (id < 64U && g_gsv_200_wev[inst][id] != INVALID_HANDLE) {
                svcSignalEvent(g_gsv_200_wev[inst][id]);
                sig = 1;
            }
            dbg("[gsv:200] TIPC 0x25 inst=%u id=%u signaled=%d\n", inst, id, sig);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x26U:
        case 0x1fdU: {
            Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
            Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
            PmObj child = { .type = OBJ_GSV_200, .storage_id = inst, .client_pid = slot->root_obj.client_pid };
            if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &child, NULL) >= 0) {
                dbg("[gsv:200] TIPC 0x%x inst=%u pid=%llu -> new OBJ_GSV_200 child (slots=%d)\n",
                    type, inst, (unsigned long long)child.client_pid, ctx->slot_count);
                build_tipc_reply(ctx, tls, type, 0, ncli, 0U, NULL);
            } else {
                if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                if (nsrv != INVALID_HANDLE) svcCloseHandle(nsrv);
                build_tipc_reply(ctx, tls, type, R_FAILED(rcc) ? rcc : MAKERESULT(243, 1),
                                 INVALID_HANDLE, 0U, NULL);
            }
            return;
        }
        case 0x43U:
            dbg("[gsv:200] TIPC 0x43 inst=%u\n", inst);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x76U: {
            u32 handle = w0;
            u32 id = w1;
            gsv_va_destroy_mem(slot->root_obj.client_pid, handle);
            if (id < 64U && g_gsv_200_wev[inst][id] != INVALID_HANDLE) {
                svcSignalEvent(g_gsv_200_wev[inst][id]);
            }
            dbg("[gsv:200] TIPC 0x76 inst=%u pid=%llu handle=0x%x id=%u\n",
                inst, (unsigned long long)slot->root_obj.client_pid, handle, id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0xe3U: {
            u32 vm = (nw >= 1U && dw) ? dw[0] : 0U;
            u64 gpu_first = (nw >= 3U && dw) ? ((u64)dw[1] | ((u64)dw[2] << 32)) : 0ULL;
            u64 gpu_last  = (nw >= 5U && dw) ? ((u64)dw[3] | ((u64)dw[4] << 32)) : 0ULL;
            u32 mem_h     = (nw >= 6U && dw) ? dw[5] : 0U;
            u64 mem_off   = (nw >= 8U && dw) ? ((u64)dw[6] | ((u64)dw[7] << 32)) : 0ULL;
            u32 ev_slot = (nw >= 16U && dw) ? dw[15] : 64U;
            u32 d10 = (nw >= 11U && dw) ? (dw[10] & 0xFFU) : 0U;
            u32 d11 = (nw >= 12U && dw) ? (dw[11] & 0xFFU) : 0U;
            u32 kind = (d10 == 0xFFU && d11 != 0xFFU) ? d11 : d10;
            if (gpu_last > gpu_first && mem_h != 0U) {
                gsv_va_map(slot->root_obj.client_pid, mem_h, gpu_first, gpu_last - gpu_first + 1ULL, mem_off);
            }
            if (ev_slot < 64U && g_gsv_200_wev[inst][ev_slot] != INVALID_HANDLE) {
                svcSignalEvent(g_gsv_200_wev[inst][ev_slot]);
            }
            dbg("[gsv:200] TIPC 0xe3 inst=%u pid=%llu vm=%u gpu=[0x%llx..0x%llx] h=%u off=0x%llx slot=%u kind=0x%x\n",
                inst, (unsigned long long)slot->root_obj.client_pid, vm,
                (unsigned long long)gpu_first, (unsigned long long)gpu_last, mem_h,
                (unsigned long long)mem_off, ev_slot, kind);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &kind);
            return;
        }
        case 0xe4U: {
            u32 vm = (nw >= 1U && dw) ? dw[0] : 0U;
            u32 ev_slot = (nw >= 9U && dw) ? dw[8] : 64U;
            u32 kind = (nw >= 6U && dw) ? (dw[5] & 0xFFU) : 0U;
            if (ev_slot < 64U && g_gsv_200_wev[inst][ev_slot] != INVALID_HANDLE) {
                svcSignalEvent(g_gsv_200_wev[inst][ev_slot]);
            }
            dbg("[gsv:200] TIPC 0xe4 inst=%u vm=%u slot=%u kind=0x%x\n", inst, vm, ev_slot, kind);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &kind);
            return;
        }
        case 0xe6U:
        case 0xe7U: {
            u32 ev_slot = (type == 0xe6U) ? ((nw >= 10U && dw) ? dw[9] : 64U)
                                          : ((nw >= 7U && dw) ? dw[6] : 64U);
            if (ev_slot < 64U && g_gsv_200_wev[inst][ev_slot] != INVALID_HANDLE) {
                svcSignalEvent(g_gsv_200_wev[inst][ev_slot]);
            }
            dbg("[gsv:200] TIPC 0x%x inst=%u slot=%u -> rc=0\n", type, inst, ev_slot);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x1bbU:
        case 0x1beU:
        case 0x1c2U:
        case 0x1c4U:
        case 0x1dfU:
        case 0x1e4U:
        case 0x227eU:
        case 0x227fU:
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> rc=0\n",
                type, inst, nw);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x39U:
        case 0x1e0U: {
            u32 out = 0U;
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u w0=0x%x w1=0x%x -> u8=0\n",
                type, inst, nw, w0, w1);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &out);
            return;
        }
        case 0x75U: {
            u64 start = (nw >= 2U && dw) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            u64 last  = (nw >= 4U && dw) ? ((u64)dw[2] | ((u64)dw[3] << 32)) : 0ULL;
            u32 id = s_gsv_200_id++;
            u64 sz = (last > start) ? (last - start + 1ULL) : 0ULL;
            if (sz > 0ULL) {
                gsv_va_register_mem(slot->root_obj.client_pid, id, start, sz);
            }
            dbg("[gsv:200] TIPC 0x75 inst=%u pid=%llu [0x%llx..0x%llx] sz=0x%llx -> id=%u\n",
                inst, (unsigned long long)slot->root_obj.client_pid,
                (unsigned long long)start, (unsigned long long)last, (unsigned long long)sz, id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x31U:
        case 0x1bdU:
        case 0x1e3U: {
            u32 id = s_gsv_200_id++;
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> id=%u\n",
                type, inst, nw, id);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0xe5U: {
            u64 first = (nw >= 3U && dw) ? ((u64)dw[1] | ((u64)dw[2] << 32)) : 0ULL;
            u64 last  = (nw >= 5U && dw) ? ((u64)dw[3] | ((u64)dw[4] << 32)) : 0ULL;
            if (last > first) {
                gsv_va_unmap(slot->root_obj.client_pid, first, last - first + 1ULL);
            }
            u32 ev_slot = (nw >= 7U && dw) ? dw[6] : 64U;
            if (ev_slot < 64U && g_gsv_200_wev[inst][ev_slot] != INVALID_HANDLE) {
                svcSignalEvent(g_gsv_200_wev[inst][ev_slot]);
            }
            u32 out[2] = { s_gsv_200_id++, 0U };
            dbg("[gsv:200] TIPC 0xe5 inst=%u pid=%llu unmap=[0x%llx..0x%llx] slot=%u -> u64=%u\n",
                inst, (unsigned long long)slot->root_obj.client_pid,
                (unsigned long long)first, (unsigned long long)last, ev_slot, out[0]);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, out);
            return;
        }
        case 0xe8U:
        case 0x1c3U: {
            u32 out[2] = { s_gsv_200_id++, 0U };
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> u64=%u\n",
                type, inst, nw, out[0]);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, out);
            return;
        }
        case 0x2279U:
        case 0x227dU:
        case 0x2280U:
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> 2 zeros\n",
                type, inst, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, NULL);
            return;
        case 0xdaU: {
            u32 out[4] = {0};
            u64 lo = 0xc000000000ULL;
            u64 hi = 0xdfffffffffULL;
            memcpy(&out[0], &lo, sizeof(lo));
            memcpy(&out[2], &hi, sizeof(hi));
            dbg("[gsv:200] TIPC 0xda inst=%u words=%u -> [0xc000000000, 0xdfffffffff]\n",
                inst, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 4U, out);
            return;
        }
        case 0x1deU:
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> 5 zeros\n",
                type, inst, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 5U, NULL);
            return;
        case 0x202U:
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> 6 zeros\n",
                type, inst, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, NULL);
            return;
        case 0xdbU: {
            u32 out[18] = {0};
            u64 count = 1ULL;
            u64 r0_start = 0x08000000ULL;
            u64 r0_end = 0xbfffffffffULL;
            memcpy(&out[0], &count, sizeof(count));
            memcpy(&out[2], &r0_start, sizeof(r0_start));
            memcpy(&out[4], &r0_end, sizeof(r0_end));
            dbg("[gsv:200] TIPC 0xdb inst=%u words=%u -> count=1 [0x8000000, 0xbfffffffff]\n",
                inst, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 18U, out);
            return;
        }
        case 0x1baU:
        case 0x1bcU:
            dbg("[gsv:200] TIPC 0x%x inst=%u words=%u -> 37 zeros\n",
                type, inst, req->meta.num_data_words);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 37U, NULL);
            return;
        default:
            dbg("[gsv:200] UNHANDLED TIPC type=0x%x words=%u copy=%u move=%u\n",
                type, req->meta.num_data_words, req->meta.num_copy_handles, req->meta.num_move_handles);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_gsv_141_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                 const HipcParsedRequest *req, u32 type) {
    static Handle g_gsv_141_wev[64];
    static u32 g_gsv_141_wev_n = 0;

    typedef struct {
        Handle wev_1b;
        u32 bitmap[32];
        struct {
            u64 key;
            u32 bit;
            bool used;
        } reg[32];
    } Gsv141State;
    static Gsv141State s_gsv141[16];
    static bool s_gsv141_init = false;
    if (!s_gsv141_init) {
        s_gsv141_init = true;
        for (u32 i = 0; i < 16U; i++) {
            s_gsv141[i].wev_1b = INVALID_HANDLE;
            memset(s_gsv141[i].bitmap, 0, sizeof(s_gsv141[i].bitmap));
            memset(s_gsv141[i].reg, 0, sizeof(s_gsv141[i].reg));
        }
    }
    u8 inst = (slot->root_obj.storage_id < 16U) ? slot->root_obj.storage_id : 15U;
    Gsv141State *st = &s_gsv141[inst];

    switch (type) {
        case 0x1dU:
        case 0x20U:
        case 0x30U:
        case 0x43U:
        case 0x79U:
        case 0x7fU:
        case 0x80U:
        case 0x81U:
        case 0xd9U:
        case 0xdaU:
        case 0x10bU:
        case 0x10cU:
        case 0x115U:
        case 0x116U:
        case 0x117U:
        case 0x118U:
        case 0x119U:
        case 0x11aU:
        case 0x11bU:
        case 0x11cU:
        case 0x11dU:
        case 0x11eU:
        case 0x11fU:
        case 0x120U:
        case 0x13dU:
        case 0x13eU:
        case 0x148U:
        case 0x14aU:
        case 0x14bU:
        case 0x16fU:
        case 0x170U:
        case 0x171U:
        case 0x173U:
        case 0x174U:
        case 0x176U:
        case 0x177U:
            dbg("[gsv:141] TIPC 0x%x\n", type);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        case 0x25U: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            u32 w0 = st->bitmap[0], w1 = st->bitmap[1];
            if (ob && bsz > 0U) {
                size_t n = (bsz < sizeof(st->bitmap)) ? bsz : sizeof(st->bitmap);
                memcpy(ob, st->bitmap, n);
                if (bsz > n) memset((u8 *)ob + n, 0, bsz - n);
            }
            memset(st->bitmap, 0, sizeof(st->bitmap));
            dbg("[gsv:141] TIPC 0x25 inst=%u bsz=%zu w0=0x%x w1=0x%x\n", inst, bsz, w0, w1);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x75U: {
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u64 key = (nw >= 2U) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            u32 bit = (nw >= 3U) ? dw[2] : 0U;
            bool stored = false;
            for (u32 i = 0; i < 32U; i++) {
                if (st->reg[i].used && st->reg[i].key == key) {
                    st->reg[i].bit = bit;
                    stored = true;
                    break;
                }
            }
            if (!stored) {
                for (u32 i = 0; i < 32U; i++) {
                    if (!st->reg[i].used) {
                        st->reg[i].used = true;
                        st->reg[i].key = key;
                        st->reg[i].bit = bit;
                        stored = true;
                        break;
                    }
                }
            }
            dbg("[gsv:141] TIPC 0x75 inst=%u key=0x%llx bit=%u\n", inst, (unsigned long long)key, bit);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x76U: {
            const u32 *dw = req->data.data_words;
            u32 nw = req->meta.num_data_words;
            u64 key = (nw >= 2U) ? ((u64)dw[0] | ((u64)dw[1] << 32)) : 0ULL;
            bool found = false;
            u32 bit = 0U;
            Result rcs = 0;
            for (u32 i = 0; i < 32U; i++) {
                if (st->reg[i].used && st->reg[i].key == key) {
                    found = true;
                    bit = st->reg[i].bit;
                    st->reg[i].used = false;
                    if (bit < 1024U) {
                        st->bitmap[bit >> 5] |= (1U << (bit & 31U));
                    }
                    rcs = (st->wev_1b != INVALID_HANDLE) ? svcSignalEvent(st->wev_1b) : MAKERESULT(243, 2);
                    break;
                }
            }
            dbg("[gsv:141] TIPC 0x76 inst=%u key=0x%llx found=%d bit=%u sig=0x%x\n",
                inst, (unsigned long long)key, found ? 1 : 0, bit, rcs);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x13U: {
            u32 v = 0U;
            dbg("[gsv:141] TIPC 0x13 -> %u\n", v);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &v);
            return;
        }
        case 0x11U:
        case 0x15U:
        case 0x147U:
        case 0x151U:
        case 0x175U: {
            u32 v = 1U;
            dbg("[gsv:141] TIPC 0x%x -> %u\n", type, v);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &v);
            return;
        }
        case 0x1bU: {
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result rcc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(rcc)) {
                dbg("[gsv:141] TIPC 0x1b svcCreateEvent rc=0x%x\n", rcc);
                build_tipc_reply(ctx, tls, type, rcc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            if (st->wev_1b != INVALID_HANDLE) {
                svcCloseHandle(st->wev_1b);
            }
            st->wev_1b = wev;
            memset(st->bitmap, 0, sizeof(st->bitmap));
            memset(st->reg, 0, sizeof(st->reg));
            dbg("[gsv:141] TIPC 0x1b inst=%u -> move rev=0x%x\n", inst, rev);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        case 0x2fU: {
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result rcc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(rcc)) {
                dbg("[gsv:141] TIPC 0x%x svcCreateEvent rc=0x%x\n", type, rcc);
                build_tipc_reply(ctx, tls, type, rcc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            if (g_gsv_141_wev_n < 64U) {
                g_gsv_141_wev[g_gsv_141_wev_n++] = wev;
            } else {
                svcCloseHandle(wev);
            }
            dbg("[gsv:141] TIPC 0x%x -> move rev=0x%x keep=%u\n",
                type, rev,
                (g_gsv_141_wev_n && g_gsv_141_wev[0] != INVALID_HANDLE) ? g_gsv_141_wev_n : 0U);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        case 0x7aU:
        case 0xe4U:
        case 0x172U: {
            u32 out[2] = { 0U, 0U };
            dbg("[gsv:141] TIPC 0x%x\n", type);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 2U, out);
            return;
        }
        case 0x45U:
        case 0x78U: {
            u32 z[3] = { 0U, 0U, 0U };
            dbg("[gsv:141] TIPC 0x%x\n", type);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 3U, z);
            return;
        }
        case 0x7bU:
        case 0x7cU:
        case 0xf4U:
        case 0xf5U:
        case 0xf6U:
        case 0xf7U:
        case 0xf8U: {
            u32 z[6] = { 0U, 0U, 0U, 0U, 0U, 0U };
            dbg("[gsv:141] TIPC 0x%x\n", type);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 6U, z);
            return;
        }
        case 0x179U: {
            u32 z[32];
            memset(z, 0, sizeof(z));
            dbg("[gsv:141] TIPC 0x179\n");
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 32U, z);
            return;
        }
        default:
            dbg("[gsv:141] UNHANDLED TIPC type=0x%x words=%u copy=%u move=%u\n",
                type, req->meta.num_data_words, req->meta.num_copy_handles, req->meta.num_move_handles);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_gsv_sync_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                 const HipcParsedRequest *req, u32 type) {
    const u32 *dw = req->data.data_words;
    u32 nw = req->meta.num_data_words;
    u8 inst = (slot->root_obj.storage_id < MAX_GSV_SYNC_INST)
        ? slot->root_obj.storage_id : (u8)(MAX_GSV_SYNC_INST - 1U);

    mutexLock(&g_gsvsync_mtx);
    gsv_sync_ensure_init_locked();
    mutexUnlock(&g_gsvsync_mtx);

    switch (type) {
        case 0xdcU:
            handle_gsv_tipc_0xdc(ctx, tls, req, type, "gsv:sync");
            return;
        case 0x11U: {
            u32 v = 16U;
            dbg("[gsv:sync] TIPC 0x11 inst=%u -> %u\n", inst, v);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &v);
            return;
        }
        case 0x25U: {
            u32 sc = (nw >= 1U && dw) ? dw[0] : 0U;
            dbg("[gsv:sync] TIPC 0x25 inst=%u count=%u\n", inst, sc);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0x26U: {
            u32 ev_slot = (nw >= 1U && dw) ? dw[0] : 0U;
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result erc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(erc)) {
                dbg("[gsv:sync] TIPC 0x26 inst=%u slot=%u svcCreateEvent rc=0x%x\n", inst, ev_slot, erc);
                build_tipc_reply(ctx, tls, type, erc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            mutexLock(&g_gsvsync_mtx);
            if (ev_slot < 64U) {
                if (g_gsvsync_wev[inst][ev_slot] != INVALID_HANDLE) {
                    svcCloseHandle(g_gsvsync_wev[inst][ev_slot]);
                }
                g_gsvsync_wev[inst][ev_slot] = wev;
            } else {
                svcCloseHandle(wev);
            }
            mutexUnlock(&g_gsvsync_mtx);
            dbg("[gsv:sync] TIPC 0x26 inst=%u slot=%u -> move rev=0x%x\n", inst, ev_slot, rev);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        case 0x77U: {
            u32 inv_prod = (nw >= 1U && dw) ? dw[0] : 0U;
            u32 out[3] = { 0xFFFFFFFFU, 0xFFFFFFFFU, 1U };
            dbg("[gsv:sync] TIPC 0x77 inst=%u inv=0x%x -> UINT64_MAX\n", inst, inv_prod);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 3U, out);
            return;
        }
        case 0xd9U: {
            u32 ev_slot = (nw >= 1U && dw) ? dw[0] : 0U;
            u64 target = (nw >= 4U && dw) ? ((u64)dw[2] | ((u64)dw[3] << 32)) : 0ULL;
            mutexLock(&g_gsvsync_mtx);
            if (ev_slot < 64U && g_gsvsync_wev[inst][ev_slot] != INVALID_HANDLE) {
                svcSignalEvent(g_gsvsync_wev[inst][ev_slot]);
            }
            u32 n = ++g_gsvsync_d9_logs[inst];
            mutexUnlock(&g_gsvsync_mtx);
            if (n <= 24U || (n & 63U) == 0U) {
                dbg("[gsv:sync] TIPC 0xd9 inst=%u slot=%u target=0x%llx -> signaled (#%u)\n",
                    inst, ev_slot, (unsigned long long)target, n);
            }
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        case 0xdaU: {
            u32 ev_slot = (nw >= 1U && dw) ? dw[0] : 0U;
            mutexLock(&g_gsvsync_mtx);
            if (ev_slot < 64U && g_gsvsync_wev[inst][ev_slot] != INVALID_HANDLE) {
                svcClearEvent(g_gsvsync_wev[inst][ev_slot]);
            }
            mutexUnlock(&g_gsvsync_mtx);
            dbg("[gsv:sync] TIPC 0xda inst=%u slot=%u\n", inst, ev_slot);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
        }
        default:
            dbg("[gsv:sync] UNHANDLED TIPC type=0x%x inst=%u words=%u copy=%u move=%u\n",
                type, inst, nw, req->meta.num_copy_handles, req->meta.num_move_handles);
            build_tipc_reply(ctx, tls, type, MAKERESULT(243, 1), INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_gsv_camera(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, u32 raw_bytes) {
    static u32 s_cam_poll_logs = 0U;
    switch (cmd_id) {
        case 3: { /* OpenCamera -> u64 cam_handle (disasm 0xb9ec0) */
            u32 out[2] = { 1U, 0U };
            dbg("[gsv:cam] cmd=3 OpenCamera -> h=1 pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 2U, out);
            return;
        }
        case 12:
        case 18:
        case 19:
        case 21: { /* AcquireEvent -> copy handle (disasm 0xba840) */
            dbg("[gsv:cam] cmd=%u -> event pid=%llu\n", cmd_id, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        default:
            if (cmd_id != 29U || s_cam_poll_logs < 3U) {
                if (cmd_id == 29U) s_cam_poll_logs++;
                dbg("[gsv:cam] cmd=%u raw=%u -> rc=0 pid=%llu\n",
                    cmd_id, raw_bytes, (unsigned long long)req->pid);
            }
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
    }
}

static void handle_gsv_camera_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                   const HipcParsedRequest *req, u32 type) {
    (void)slot;
    static u32 s_cam_tipc_logs = 0U;
    if (s_cam_tipc_logs < 16U) {
        s_cam_tipc_logs++;
        dbg("[gsv:cam] TIPC type=0x%x words=%u -> rc=0 pid=%llu\n",
            type, req->meta.num_data_words, (unsigned long long)req->pid);
    }
    build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
}

static void handle_gsv_chat_tipc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                 const HipcParsedRequest *req, u32 type) {
    (void)slot;
    static Handle s_chat_wev[16];
    const u32 *dw = req->data.data_words;
    u32 nw = req->meta.num_data_words;
    switch (type) {
        case 0x11U: { /* GetEventId -> u32 id = 0 */
            u32 id = 0U;
            dbg("[gsv:chat] TIPC 0x11 -> id=0 pid=%llu\n", (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 1U, &id);
            return;
        }
        case 0x1bU: { /* GetEvent(u32 id) -> event handle */
            u32 id = (dw && nw >= 1U) ? dw[0] : 0U;
            Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
            Result rcc = svcCreateEvent(&wev, &rev);
            if (R_FAILED(rcc)) {
                build_tipc_reply(ctx, tls, type, rcc, INVALID_HANDLE, 0U, NULL);
                return;
            }
            u32 idx = id & 15U;
            if (s_chat_wev[idx] != INVALID_HANDLE) svcCloseHandle(s_chat_wev[idx]);
            s_chat_wev[idx] = wev;
            dbg("[gsv:chat] TIPC 0x1b id=%u -> move rev=0x%x pid=%llu\n",
                id, rev, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, 0, rev, 0U, NULL);
            return;
        }
        default:
            dbg("[gsv:chat] TIPC type=0x%x words=%u -> rc=0 pid=%llu\n",
                type, nw, (unsigned long long)req->pid);
            build_tipc_reply(ctx, tls, type, 0, INVALID_HANDLE, 0U, NULL);
            return;
    }
}

static void handle_omm_dep_cmif(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                const char *name, u32 cmd_id, u32 raw_bytes) {
    dbg("[%s] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
        name, cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
}

static void handle_usb_dock_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                 u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 5: { /* AcquireEvent -> 1 copy handle */
            dbg("[usb:dock:sess] cmd=5 -> event handle pid=%llu\n", (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 6: {
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 7:
        case 9:
        case 10:
        case 11: {
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 8: { /* SendRequest(u32 subcmd, u8 in[32]) -> u8 out[32] */
            u32 subcmd = 0U;
            if (raw && raw_bytes >= 4U) memcpy(&subcmd, raw, 4U);
            u32 z[8] = {0};
            if (subcmd == 0x20U) {
                /* GetDockConnectionStatus: bit 1 (0x2) = undocked -> omm enters Handheld mode (EnableHandheldHids=520) */
                static u32 s_dock_log = 0U;
                if (s_dock_log < 4U) {
                    s_dock_log++;
                    dbg("[usb:dock:sess] cmd=8 subcmd=0x20 -> undocked (Handheld) pid=%llu\n",
                        (unsigned long long)req->pid);
                }
                z[0] = 2U;
            }
            reply_simple(ctx, tls, slot, 0, 8U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "usb:dock:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_usb_dock(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* OpenSession */
            dbg("[usb:dock] cmd=0 OpenSession pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_USB_DOCK_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "usb:dock", cmd_id, raw_bytes);
            return;
    }
}

static void handle_dp2hdmi(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
        case 5:
        case 9:
        case 10: { /* GetFirmwareVersion / Info -> 16B */
            u32 z[4] = {0};
            reply_simple(ctx, tls, slot, 0, 4U, z);
            return;
        }
        case 3:
        case 6:
        case 100:
        case 101:
        case 102:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "dp2hdmi", cmd_id, raw_bytes);
            return;
    }
}

static void handle_disp_omm_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                 u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
        case 3:
        case 4:
        case 5:
        case 100:
        case 101: {
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 2: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "disp:omm:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_disp_omm(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* OpenSession */
            dbg("[disp:omm] cmd=0 OpenSession pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_DISP_OMM_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "disp:omm", cmd_id, raw_bytes);
            return;
    }
}

static void handle_disp_s(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1000: {
            PmObj child = { .type = OBJ_DISP_S_SESS, .client_pid = slot->root_obj.client_pid };
            dbg("[disp:s] cmd=1000 -> new OBJ_DISP_S_SESS pid=%llu\n",
                (unsigned long long)req->pid);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "disp:s", cmd_id, raw_bytes);
            return;
    }
}

static void handle_disp_s_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, u32 raw_bytes) {
    static u32 s_disp_s_log = 0U;
    if (s_disp_s_log < 32U) {
        s_disp_s_log++;
        dbg("[disp:s:sess] cmd=%u raw=%u pid=%llu\n",
            cmd_id, raw_bytes, (unsigned long long)req->pid);
    }
    switch (cmd_id) {
        case 0:
        case 1:
        case 7:
        case 9:
        case 12:
        case 150:
        case 151:
        case 153:
        case 200:
        case 204:
        case 250:
        case 251:
        case 254:
        case 255:
        case 258:
        case 260:
        case 552:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 3:
        case 5:
        case 6:
        case 11:
        case 154:
        case 155:
        case 205:
        case 206:
        case 256:
        case 259:
        case 261:
        case 262:
        case 550:
        case 551: {
            u32 z = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &z);
            return;
        }
        case 8:
            dbg("[disp:s:sess] cmd=8 -> event pid=%llu\n", (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 201:
        case 202: {
            u32 z[3] = { 0U, 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 3U, z);
            return;
        }
        case 253: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0U) memset(ob, 0, bsz);
            u32 z[2] = { 0U, 0U };
            dbg("[disp:s:sess] cmd=253 -> count=0 bsz=%zu\n", bsz);
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 257: {
            u32 z[10];
            memset(z, 0, sizeof(z));
            dbg("[disp:s:sess] cmd=257 -> 40B zero\n");
            reply_simple(ctx, tls, slot, 0, 10U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "disp:s:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_lbl(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                       u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
        case 2:
        case 4:
        case 6:
        case 7:
        case 9:
        case 10:
        case 12:
        case 13:
        case 15:
        case 17:
        case 19:
        case 20:
        case 21:
        case 22:
        case 24:
        case 26:
        case 27:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 3:
        case 5:
        case 25: {
            u32 v = 0x3f800000U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 8:
        case 23:
        case 29: {
            u32 v = 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 11:
        case 14:
        case 16:
        case 18:
        case 28: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "lbl", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audctl(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 5000: {
            dbg("[audctl] cmd=5000 OpenChild pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDCTL };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 6:
        case 19:
        case 20:
        case 29:
        case 34:
        case 10101:
        case 10105:
        case 20014:
        case 20062:
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 0:
        case 3: {
            u32 v = 15U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 9: {
            u32 v = 1U;
            dbg("[audctl] cmd=9 GetAudioOutputMode -> 1 pid=%llu\n",
                (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 28:
        case 10104: {
            u32 v = 2U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 1:
        case 5:
        case 7:
        case 10:
        case 11:
        case 14:
        case 15:
        case 16:
        case 17:
        case 22:
        case 23:
        case 25:
        case 26:
        case 27:
        case 30:
        case 35:
        case 37:
        case 41:
        case 42:
        case 10000:
        case 10001:
        case 10002:
        case 10100:
        case 10200:
        case 20000:
        case 20005:
        case 20006:
        case 20007:
        case 20008:
        case 20010:
        case 20011:
        case 20012:
        case 20013:
        case 20018:
        case 20022:
        case 20024:
        case 20026:
        case 20030:
        case 20033:
        case 20037:
        case 20039:
        case 20042:
        case 20046:
        case 20049:
        case 20050:
        case 20055:
        case 20058:
        case 20060:
        case 20063:
        case 20065:
            dbg("[audctl] cmd=%u -> 0 pid=%llu\n", cmd_id, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 2:
        case 4:
        case 8:
        case 12:
        case 13:
        case 18:
        case 21:
        case 24:
        case 31:
        case 32:
        case 33:
        case 36:
        case 38:
        case 39:
        case 40:
        case 43:
        case 10102:
        case 10103:
        case 10106:
        case 20001:
        case 20002:
        case 20004:
        case 20009:
        case 20015:
        case 20019:
        case 20020:
        case 20021:
        case 20023:
        case 20025:
        case 20027:
        case 20028:
        case 20029:
        case 20031:
        case 20034:
        case 20036:
        case 20038:
        case 20040:
        case 20041:
        case 20043:
        case 20044:
        case 20045:
        case 20051:
        case 20056:
        case 20057:
        case 20059:
        case 20061:
        case 20064:
        case 20066: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0) memset(ob, 0, bsz);
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audctl", cmd_id, raw_bytes);
            return;
    }
}

static void handle_apm_sys(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 5:
        case 6:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 1: /* GetPerformanceEvent(u32 type) -> copy event handle (nx2_am 0xa90fe6f0) */
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 7:
        case 8: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "apm:sys", cmd_id, raw_bytes);
            return;
    }
}

static void handle_bpc(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                       u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 4:
        case 5:
        case 7: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "bpc", cmd_id, raw_bytes);
            return;
    }
}

static void handle_tc(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                      u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 8: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 11:
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "tc", cmd_id, raw_bytes);
            return;
    }
}

static void handle_hdcp(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                        u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 1:
        case 3: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 2:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "hdcp", cmd_id, raw_bytes);
            return;
    }
}

/* ---- applet hosting: appletAE / appletOE / IAppletProxy (HLE) ----
 * The Nintendo applets (System/Applet NSOs) call appletAE::OpenSystemAppletProxy
 * and then drive IAppletProxy lifecycle messages (Startup, FocusState...).
 * The real am never "starts" applets we spawn directly via pm, so pm_nx2
 * claims appletAE/appletOE early and hosts the proxy lifecycle itself. */

/* ICommonStateGetter (switchbrew Applet_Manager services). */
static void handle_cs_getter(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *obj,
                             const HipcParsedRequest *req, u32 cmd_id,
                             const u8 *raw, u32 raw_bytes) {
    (void)obj; (void)raw; (void)raw_bytes;
    const u32 *dw = req->data.data_words;
    dbg("[csg] cmd=%u ndw=%u w0=0x%x\n", cmd_id, req->meta.num_data_words, dw ? dw[0] : 0U);
    if (req->meta.num_data_words > 1 && req->meta.num_data_words <= 16) {
        static const char hx[] = "0123456789abcdef";
        char hex[16 * 9 + 1];
        u32 p = 0;
        for (u32 i = 0; i < req->meta.num_data_words; i++) {
            for (u32 j = 0; j < 8; j++) hex[p++] = hx[(dw[i] >> (28 - 4 * j)) & 0xF];
            hex[p++] = ' ';
        }
        hex[p] = 0;
        dbg("[csg]   words: %s\n", hex);
    }
    switch (cmd_id) {
        case 0: { /* GetEventHandle -> event (applet message wake) */
            Handle r = event_new(false);
            if (r == 0) { reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL); return; }
            reply_move_handle(ctx, tls, slot, 0U, r);
            return;
        }
        case 1: { /* ReceiveMessage: pump Startup once, then RunStd repeats
             * (drives library-applet draw loops); each delivery re-arms the
             * 910 message event so the client wait returns. */
            u32 m = (slot->csg_seq == 0U) ? 1U /*Startup*/ : 3U /*RunStd*/;
            if (slot->csg_seq == 0U) slot->csg_seq = 1U;
            if (slot->evt_w != 0 && slot->evt_w != INVALID_HANDLE) svcSignalEvent(slot->evt_w);
            reply_simple(ctx, tls, slot, 0, 1U, &m);
            return;
        }
        case 2: { /* GetThisAppletKind */
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
        case 5: case 6: case 8: { /* Operation/Performance/BootMode */
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
        case 9: { /* GetCurrentFocusState -> InFocus */
            u32 v = 2U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 10: case 11: case 12: /* SleepLock acquire/release: no output */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 13: { /* GetAcquiredSleepLockEvent: pre-signaled. Pin apps (1000)
         * block forever on it if unsignaled (observed h=501f6 to=-1). */
            Handle w = INVALID_HANDLE, r = INVALID_HANDLE;
            Result src = svcCreateEvent(&w, &r); /* out0=write, out1=read */
            Result sg = 0;
            if (!R_FAILED(src)) {
                sg = svcSignalEvent(w);
                svcSignalEvent(w); /* double count: 2 waiter threads (pin) */
                if (g_hb_count < 96U) g_hb_wev[g_hb_count++] = w;
            }
            dbg("[csg] 13 create rc=%08x sig rc=%08x h=%08x\n", (unsigned)src, (unsigned)sg, (unsigned)r);
            if (R_FAILED(src)) { reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL); return; }
            reply_move_handle(ctx, tls, slot, 0U, r);
            return;
        }
        case 14: { /* GetWakeupCount -> u64 */
            u32 v[2] = { 1U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 30: { /* GetHomeButtonReaderLockAccessor -> object */
            PmObj g = { .type = OBJ_GENERIC };
            reply_child_obj(ctx, tls, slot, &g);
            return;
        }
        case 200: case 201: { /* GetDefaultDisplayResolution(Ex) -> 1280x720 */
            u32 v[2] = { 1280U, 720U };
            reply_simple(ctx, tls, slot, 0, 2U, v);
            return;
        }
        case 271: { /* NX2 [S2] GetNotificationReceiverService -> object */
            PmObj g = { .type = OBJ_GENERIC };
            reply_child_obj(ctx, tls, slot, &g);
            return;
        }
        case 66: { /* NX2 [S2] csg message-wake event (pin apps call 66 early;
             * they block forever unless it is a real re-armed event). */
            Handle r = event_new(true);
            if (r == 0) { reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL); return; }
            reply_move_handle(ctx, tls, slot, 0U, r);
            return;
        }
        case 910: { /* NX2 [S2] message-event getter: the library applet calls
             * this right after opening the csg and then WaitSynchronizes on
             * the returned handle forever (observed: wait h=0 -> livelock). */
            Handle w = 0, r = 0;
            Result rc_e = svcCreateEvent(&w, &r);
            if (R_FAILED(rc_e)) {
                dbg("[csg] 910 svcCreateEvent rc=0x%x\n", rc_e);
                reply_simple(ctx, tls, slot, MAKERESULT(15, 300), 0U, NULL);
                return;
            }
            slot->evt_w = w;         /* keep write end: pump signals it */
            Result rc_s = svcSignalEvent(w);       /* a Startup message is pending */
            if (g_hb_count < 96U) g_hb_wev[g_hb_count++] = w; /* re-arm heartbeat */
            dbg("[csg] 910 evt w=0x%x r=0x%x signal rc=0x%x\n",
                (unsigned)w, (unsigned)r, rc_s);
            reply_move_handle(ctx, tls, slot, 0U, r);
            return;
        }
        default: {
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
    }
}

static void handle_stub_obj(ServerCtx *ctx, void *tls, SessionSlot *slot, const PmObj *obj,
                            const HipcParsedRequest *req, u32 cmd_id,
                            const u8 *raw, u32 raw_bytes) {
    (void)raw;
    const u32 *dw = req->data.data_words;
    dbg("[stub:%d] cmd=%u rb=%u ndw=%u ns=%u nc=%u nm=%u w0=0x%x\n",
        obj ? obj->type : slot->root_obj.type, cmd_id, raw_bytes, req->meta.num_data_words,
        req->meta.num_send_statics, req->meta.num_copy_handles, req->meta.num_move_handles,
        dw ? dw[0] : 0U);
    /* ICommonStateGetter specifics (switchbrew Applet_Manager table):
     * 0 GetEventHandle (event!), 1 ReceiveMessage (rc 0x680 = none),
     * 2 GetThisAppletKind, 5/6 Operation/PerformanceMode, 8 BootMode,
     * 9 CurrentFocusState, 100 DisplayResolution... */
    if (obj && obj->type == OBJ_CS_GETTER) {
        switch (cmd_id) {
            case 0: { /* GetEventHandle -> real event (move handle) */
                Handle wev = INVALID_HANDLE, rev = INVALID_HANDLE;
                if (R_FAILED(svcCreateEvent(&wev, &rev))) {
                    u32 zero = 0U;
                    reply_simple(ctx, tls, slot, 0, 1U, &zero);
                    return;
                }
                reply_move_handle(ctx, tls, slot, 0U, rev);
                /* write end leaked on purpose: never signalled for now */
                return;
            }
            case 1: /* ReceiveMessage -> 0x680 "no message available" */
                reply_simple(ctx, tls, slot, 0x680U, 0U, NULL);
                return;
            case 2: { /* GetThisAppletKind -> 0 (Application default) */
                u32 zero = 0U;
                reply_simple(ctx, tls, slot, 0, 1U, &zero);
                return;
            }
            case 5: case 6: case 8: { /* OperationMode/PerformanceMode/BootMode -> 0 */
                u32 zero = 0U;
                reply_simple(ctx, tls, slot, 0, 1U, &zero);
                return;
            }
            case 9: { /* GetCurrentFocusState -> InFocus(2)? return 2 */
                u32 v = 2U;
                reply_simple(ctx, tls, slot, 0, 1U, &v);
                return;
            }
            case 200: case 201: { /* GetDefaultDisplayResolution(Ex) -> 1280x720 */
                u32 v[2] = { 1280U, 720U };
                reply_simple(ctx, tls, slot, 0, 2U, v);
                return;
            }
            case 271: { /* NX2 [S2] GetNotificationReceiverService -> plain object (mirrors NX1 160) */
                PmObj g = { .type = OBJ_GENERIC };
                reply_child_obj(ctx, tls, slot, &g);
                return;
            }
            default: break;
        }
    }
    if (obj && obj->type == OBJ_APPLET_CFUNC) {
        if (cmd_id == 271U) { /* NX2 [S2 20.0.0+] chat/info getter -> object */
            PmObj g = { .type = OBJ_GENERIC };
            reply_child_obj(ctx, tls, slot, &g);
            return;
        }
    }
    /* NX2 [S2] getters beyond this point expect real notification services
     * (CSG 271 etc.). Returning a bare generic object makes Overlay crash
     * (null this after bad wrapper); u32 zero keeps it idle-degraded.
     * Root-caused FAIL, see README. */
    u32 zero = 0U;
    reply_simple(ctx, tls, slot, 0, 1U, &zero);
}

static void handle_applet_proxy(ServerCtx *ctx, void *tls, SessionSlot *slot,
                                const HipcParsedRequest *req, u32 cmd_id,
                                const u8 *raw, u32 raw_bytes) {
    (void)raw;
    const u32 *dw = req->data.data_words;
    dbg("[applet_proxy] cmd=%u rb=%u ndw=%u w0=0x%x\n",
        cmd_id, raw_bytes, req->meta.num_data_words, dw ? dw[0] : 0U);
    /* ILibraryAppletProxy / ISystemAppletProxy child getters (switchbrew AM wiki). */
    switch (cmd_id) {
        case 0:  { PmObj c = { .type = OBJ_CS_GETTER };    reply_child_obj(ctx, tls, slot, &c); return; }
        case 1:  { PmObj c = { .type = OBJ_SELF_CTRL };    reply_child_obj(ctx, tls, slot, &c); return; }
        case 2:  { PmObj c = { .type = OBJ_WIN_CTRL };     reply_child_obj(ctx, tls, slot, &c); return; }
        case 3:  { PmObj c = { .type = OBJ_AUDIO_CTRL };   reply_child_obj(ctx, tls, slot, &c); return; }
        case 4:  { PmObj c = { .type = OBJ_DISP_CTRL };    reply_child_obj(ctx, tls, slot, &c); return; }
        case 10: { PmObj c = { .type = OBJ_PROC_WIND };    reply_child_obj(ctx, tls, slot, &c); return; }
        case 11: { PmObj c = { .type = OBJ_LIB_CREATOR };  reply_child_obj(ctx, tls, slot, &c); return; }
        case 20: { PmObj c = { .type = OBJ_SELF_ACC };     reply_child_obj(ctx, tls, slot, &c); return; }
        case 21: { PmObj c = { .type = OBJ_APPLET_CFUNC }; reply_child_obj(ctx, tls, slot, &c); return; }
        case 22: { PmObj c = { .type = OBJ_HOME_MENU_FN }; reply_child_obj(ctx, tls, slot, &c); return; }
        case 23: { PmObj c = { .type = OBJ_GLOBAL_STATE }; reply_child_obj(ctx, tls, slot, &c); return; }
        case 1000: { /* GetDebugFunctions -> object */
            PmObj c = { .type = OBJ_GENERIC };
            reply_child_obj(ctx, tls, slot, &c);
            return;
        }
        default: {
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
    }
}

static void handle_applet_ae(ServerCtx *ctx, void *tls, SessionSlot *slot,
                             const HipcParsedRequest *req, u32 cmd_id,
                             const u8 *raw, u32 raw_bytes) {
    (void)raw; (void)req;
    {
        const u32 *dw = req->data.data_words;
        dbg("[appletAE] cmd=%u rb=%u ndw=%u ns=%u nc=%u nm=%u w0=0x%x w1=0x%x w2=0x%x w3=0x%x\n",
            cmd_id, raw_bytes, req->meta.num_data_words, req->meta.num_send_statics,
            req->meta.num_copy_handles, req->meta.num_move_handles,
            dw ? dw[0] : 0U, dw && req->meta.num_data_words > 1 ? dw[1] : 0U,
            dw && req->meta.num_data_words > 2 ? dw[2] : 0U,
            dw && req->meta.num_data_words > 3 ? dw[3] : 0U);
    }
    switch (cmd_id) {
        case 100: /* OpenSystemAppletProxy */
        case 110: /* OpenSystemAppletProxy [20.0.0+, Attr buffer] */
        case 200: /* OpenLibraryAppletProxy */
        case 210: /* OpenLibraryAppletProxy [20.0.0+] */
        case 300: /* OpenOverlayAppletProxy */
        case 310: /* OpenOverlayAppletProxy [20.0.0+] */
        case 400: /* OpenSystemApplicationProxy */
        case 410: /* OpenSystemApplicationProxy [20.0.0+] */
        {
            PmObj child = { .type = OBJ_APPLET_PROXY };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 201: /* NX1 3.0.0+: OpenLibraryAppletProxy (pid + copy-handle + AppletAttribute buf) */
        {
            PmObj child = { .type = OBJ_APPLET_PROXY };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 450: /* NX1 19.0.0+: GetSystemProcessCommonFunctions -> object */
        {
            PmObj child = { .type = OBJ_SPC_FUNC };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 460: /* NX1 20.0.0+: IAppletAlternativeFunctions -> object */
        {
            PmObj child = { .type = OBJ_ALT_FUNC };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default: {
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
    }
}

static void handle_applet_acc(ServerCtx *ctx, void *tls, SessionSlot *slot,
                              const HipcParsedRequest *req, u32 cmd_id,
                              const u8 *raw, u32 raw_bytes) {
    (void)raw; (void)req;
    const u32 *dw = req->data.data_words;
    dbg("[appletACC] cmd=%u rb=%u ndw=%u ns=%u nc=%u nm=%u w0=0x%x w1=0x%x\n",
        cmd_id, raw_bytes, req->meta.num_data_words, req->meta.num_send_statics,
        req->meta.num_copy_handles, req->meta.num_move_handles,
        dw ? dw[0] : 0U, dw && req->meta.num_data_words > 1 ? dw[1] : 0U);
    switch (cmd_id) {
        case 0: /* GetAppletStatus -> READY(0) */
        default: {
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
    }
}

static void handle_applet_oe(ServerCtx *ctx, void *tls, SessionSlot *slot,
                             const HipcParsedRequest *req, u32 cmd_id,
                             const u8 *raw, u32 raw_bytes) {
    (void)raw; (void)req;
    dbg("[appletOE] cmd=%u rb=%u\n", cmd_id, raw_bytes);
    switch (cmd_id) {
        case 100: /* OpenApplicationProxy */
        case 110: /* OpenApplicationProxy2 [20.0.0+] */
        {
            PmObj child = { .type = OBJ_APPLET_PROXY };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default: {
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
    }
}

static void handle_cec_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: {
            u32 z[2] = {0};
            build_cmif_reply_full(ctx, tls, slot->dom != NULL, 0, g_anif_rev, INVALID_HANDLE, 0U, NULL, 0U, 2U, z);
            return;
        }
        case 1:
        case 3: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 2:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 4: {
            u32 z[6] = {0};
            reply_simple(ctx, tls, slot, 0, 6U, z);
            return;
        }
        case 5: {
            u32 z[8] = {0};
            reply_simple(ctx, tls, slot, 0, 8U, z);
            return;
        }
        case 6: {
            u32 z[2] = {0};
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "cec-mgr:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_cec_mgr(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: {
            dbg("[cec-mgr] cmd=0 OpenSession pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_CEC_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "cec-mgr", cmd_id, raw_bytes);
            return;
    }
}

static void handle_usb_obsv_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                 u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 1:
        case 2:
        case 3: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "usb:obsv:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_usb_obsv(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: {
            PmObj child = { .type = OBJ_USB_OBSV_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "usb:obsv", cmd_id, raw_bytes);
            return;
    }
}

static void handle_usb_hs_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 1:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 2: {
            PmObj child = { .type = OBJ_USB_HS_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "usb:hs:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_usb_hs(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: {
            PmObj child = { .type = OBJ_USB_HS_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "usb:hs", cmd_id, raw_bytes);
            return;
    }
}

typedef struct {
    u32 fd;
    u32 big_page_size;
    u64 va_start;
    u64 va_split;
    u64 va_end;
    u64 next_va;
} NvAsState;

static NvAsState *find_or_init_nv_as(NvAsState *tbl, size_t cap, u32 fd) {
    NvAsState *empty = NULL;
    for (size_t i = 0; i < cap; i++) {
        if (tbl[i].fd == fd && fd != 0U) return &tbl[i];
        if (tbl[i].fd == 0U && !empty) empty = &tbl[i];
    }
    NvAsState *dst = empty ? empty : &tbl[0];
    dst->fd = fd ? fd : 1U;
    dst->big_page_size = 0x10000U;
    dst->va_start = 0x08000000ULL;
    dst->va_split = 0ULL;
    dst->va_end = 0xc000000000ULL;
    dst->next_va = 0x8008000000ULL;
    return dst;
}

static void nv_copy_in(void *ob0, size_t sz0, const u8 *in_copy, size_t in_copy_sz) {
    if (ob0 && in_copy_sz > 0 && sz0 > 0) {
        memcpy(ob0, in_copy, (in_copy_sz < sz0) ? in_copy_sz : sz0);
    }
}

static void handle_nvdrv_s(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    static s32 s_nvdrv_next_fd = 1;
    static NvAsState s_nv_as[32];
    if (slot->root_obj.client_pid == 0ULL) {
        u64 pid = extract_req_pid(req);
        if (pid != 0ULL) slot->root_obj.client_pid = pid;
    }
    close_req_handles(req);
    switch (cmd_id) {
        case 0: { /* Open(path) -> s32 fd, u32 nv_err */
            s32 fd = s_nvdrv_next_fd++;
            u32 out[2] = { (u32)fd, 0U };
            size_t psz = 0;
            const char *p = (const char *)get_in_buf(req, &psz);
            dbg("[nvdrv:s] cmd=0 Open('%.*s') -> fd=%d pid=%llu\n",
                (int)(psz < 64 ? psz : 64), p ? p : "", fd, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 2U, out);
            return;
        }
        case 1:
        case 11:
        case 12: { /* Ioctl / Ioctl2 / Ioctl3(fd, ioctl_code, ...) -> out_buf, u32 nv_err */
            u32 fd = (raw && raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            u32 code = (raw && raw_bytes >= 8) ? *(const u32 *)(raw + 4) : 0U;
            size_t in_sz0 = 0;
            const void *in0 = get_in_buf(req, &in_sz0);
            u8 in_copy[256];
            size_t in_copy_sz = 0;
            if (in0 && in_sz0 > 0) {
                in_copy_sz = (in_sz0 < sizeof(in_copy)) ? in_sz0 : sizeof(in_copy);
                memcpy(in_copy, in0, in_copy_sz);
            }
            void *ob0 = NULL, *ob1 = NULL;
            size_t sz0 = 0, sz1 = 0;
            for (u32 i = 0; i < req->meta.num_recv_buffers; i++) {
                size_t sz = hipcGetBufferSize(&req->data.recv_buffers[i]);
                void *ob = hipcGetBufferAddress(&req->data.recv_buffers[i]);
                if (ob && sz > 0) memset(ob, 0, sz);
                if (i == 0U) { ob0 = ob; sz0 = sz; }
                else if (i == 1U) { ob1 = ob; sz1 = sz; }
            }
            if (req->meta.num_recv_buffers == 0U) {
                ob0 = get_out_buf(req, &sz0);
                if (ob0 && sz0 > 0) memset(ob0, 0, sz0);
            }
            if ((code & 0xC0000000U) == 0xC0000000U && in_copy_sz > 0) {
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
            }
            if (code == 0xc0e84705U) { /* NVGPU_GPU_IOCTL_GET_CHARACTERISTICS (Switch 2 T239 0x17e) */
                u8 chars[0xd8];
                memset(chars, 0, sizeof(chars));
                *(u32 *)(chars + 0x00) = 0x170U;          /* arch */
                *(u32 *)(chars + 0x04) = 0x0eU;           /* impl -> arch|impl = 0x17e */
                *(u32 *)(chars + 0x08) = 0xa1U;           /* rev */
                *(u32 *)(chars + 0x0c) = 1U;              /* num_gpc */
                *(u64 *)(chars + 0x10) = 0x400000ULL;     /* L2_cache_size */
                *(u32 *)(chars + 0x20) = 6U;              /* num_tpc_per_gpc */
                *(u32 *)(chars + 0x24) = 0x20U;           /* bus_type = AXI */
                *(u32 *)(chars + 0x28) = 0x1000U;         /* big_page_size (Switch 2 GA10F 0x17e unified 4 KiB) */
                *(u32 *)(chars + 0x2c) = 0x1000U;         /* compression_page_size */
                *(u32 *)(chars + 0x30) = 0x1bU;           /* pde_coverage_bit_count */
                *(u32 *)(chars + 0x34) = 0x1000U;         /* available_big_page_sizes */
                *(u32 *)(chars + 0x38) = 1U;              /* gpc_mask */
                *(u32 *)(chars + 0x3c) = 0x808U;          /* sm_arch_sm_version (Switch 2 T239 SM 8.8) */
                *(u32 *)(chars + 0x40) = 0x808U;          /* sm_arch_spa_version (Switch 2 T239 SM 8.8) */
                *(u32 *)(chars + 0x44) = 48U;             /* sm_arch_warp_count */
                *(u32 *)(chars + 0x48) = 0x28U;           /* gpu_va_bit_count */
                *(u64 *)(chars + 0x50) = 0x800155ULL | (1ULL << 22) | (1ULL << 26) |
                                         (1ULL << 34) | (1ULL << 35) | (0x1FULL << 40);
                *(u32 *)(chars + 0x58) = 0x902dU;         /* twod_class */
                *(u32 *)(chars + 0x5c) = 0xc797U;         /* threed_class */
                *(u32 *)(chars + 0x60) = 0xc7c0U;         /* compute_class */
                *(u32 *)(chars + 0x64) = 0xc56fU;         /* gpfifo_class (AMPERE_CHANNEL_GPFIFO_A) */
                *(u32 *)(chars + 0x68) = 0xa140U;         /* inline_to_memory_class */
                *(u32 *)(chars + 0x6c) = 0xc7b5U;         /* dma_copy_class */
                for (u32 off = 0x70U; off <= 0x80U; off += 2U) {
                    *(u16 *)(chars + off) = 0x40U; /* Switch 2 nvgpu ioctl_nr_last table */
                }
                *(u32 *)(chars + 0x84) = 1U;              /* max_gpc_count */
                *(u64 *)(chars + 0x90) = 0x6631306167ULL; /* chipname "ga10f" */
                *(u32 *)(chars + 0xb4) = 64U;             /* Ampere MaxSubcontexts */
                if (ob0 && sz0 >= 8) {
                    *(u64 *)ob0 = (sz1 > 0 && sz1 <= sizeof(chars)) ? (u64)sz1 : (u64)sizeof(chars);
                    if (!ob1 && sz0 >= 0x10 + sizeof(chars)) {
                        memcpy((u8 *)ob0 + 0x10, chars, sizeof(chars));
                    }
                }
                if (ob1 && sz1 > 0) {
                    size_t n = (sz1 < sizeof(chars)) ? sz1 : sizeof(chars);
                    memcpy(ob1, chars, n);
                }
            } else if (code == 0xc0184706U) { /* NVGPU_GPU_IOCTL_GET_ACTIVE_TPC_MASKS */
                if (ob0 && sz0 >= 4) *(u32 *)ob0 = (sz1 >= 4) ? 4U : (u32)sz1;
                if (ob1 && sz1 >= 4) *(u32 *)ob1 = 0x3fU; /* 6 active TPCs on GPC 0 */
            } else if (code == 0xc010471fU) { /* NVGPU_GPU_IOCTL_GET_ENGINE_INFO (Switch 2 GA10F) */
                static const u32 engs[4][4] = {
                    { 0U, 0U, 0U, 0U }, /* GR0 -> runlist 0 */
                    { 1U, 0U, 0U, 0U }, /* GR_COPY0 -> runlist 0 */
                    { 2U, 1U, 1U, 0U }, /* ASYNC_COPY1 -> runlist 1 */
                    { 2U, 2U, 2U, 0U }, /* ASYNC_COPY2 -> runlist 2 */
                };
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
                if (ob0 && sz0 >= 4) *(u32 *)ob0 = (u32)sizeof(engs);
                if (ob1 && sz1 >= sizeof(engs)) {
                    memcpy(ob1, engs, sizeof(engs));
                }
            } else if (code == 0x40284109U) { /* NVGPU_AS_IOCTL_INITIALIZE_EX */
                NvAsState *as = find_or_init_nv_as(s_nv_as, 32, fd);
                if (in_copy_sz >= 40) {
                    u32 bps = *(const u32 *)(in_copy + 0x08);
                    u64 vs = *(const u64 *)(in_copy + 0x10);
                    u64 ve = *(const u64 *)(in_copy + 0x18);
                    u64 vsp = *(const u64 *)(in_copy + 0x20);
                    as->big_page_size = bps ? bps : 0x10000U;
                    as->va_start = vs ? vs : 0x08000000ULL;
                    as->va_end = (ve > as->va_start) ? ve : 0xc000000000ULL;
                    as->va_split = (vsp > as->va_start && vsp < as->va_end) ? vsp : 0ULL;
                    as->next_va = (as->va_split > as->va_start) ? (as->va_split + 0x01000000ULL) : 0x8008000000ULL;
                }
                dbg("[nvdrv:s] AS_INIT_EX(fd=%u start=0x%llx split=0x%llx end=0x%llx bps=0x%x)\n",
                    fd, (unsigned long long)as->va_start, (unsigned long long)as->va_split,
                    (unsigned long long)as->va_end, as->big_page_size);
            } else if (code == 0xc0404108U) { /* NVGPU_AS_IOCTL_GET_VA_REGIONS */
                NvAsState *as = find_or_init_nv_as(s_nv_as, 32, fd);
                u32 in_bsz = (in_copy_sz >= 12) ? *(const u32 *)(in_copy + 0x08) : 0U;
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
                if (ob0 && sz0 >= 12) *(u32 *)((u8 *)ob0 + 0x08) = 48U;
                if (ob1 && sz1 >= 48) {
                    u8 *r0 = (u8 *)ob1;
                    u8 *r1 = (u8 *)ob1 + 24;
                    u64 r1_start = (as->va_split != 0ULL) ? as->va_split : as->va_start;
                    u64 r0_end = (as->va_split != 0ULL) ? as->va_split : as->va_end;
                    *(u64 *)(r0 + 0x00) = as->va_start;
                    *(u32 *)(r0 + 0x08) = 0x1000U;
                    *(u32 *)(r0 + 0x0c) = 0U;
                    *(u64 *)(r0 + 0x10) = (r0_end - as->va_start) / 0x1000ULL;
                    *(u64 *)(r1 + 0x00) = r1_start;
                    *(u32 *)(r1 + 0x08) = as->big_page_size;
                    *(u32 *)(r1 + 0x0c) = 0U;
                    *(u64 *)(r1 + 0x10) = (as->va_end - r1_start) / (u64)as->big_page_size;
                }
                dbg("[nvdrv:s] AS_GET_VA_REGIONS(fd=%u cmd=%u in_bsz=%u -> 48 out1=%zu)\n",
                    fd, cmd_id, in_bsz, sz1);
            } else if (code == 0xc0184102U) { /* NVGPU_AS_IOCTL_ALLOC_SPACE */
                NvAsState *as = find_or_init_nv_as(s_nv_as, 32, fd);
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
                if (ob0 && sz0 >= 24) {
                    u32 pages = *(u32 *)((u8 *)ob0 + 0x00);
                    u32 pgsz = *(u32 *)((u8 *)ob0 + 0x04);
                    u32 flags = *(u32 *)((u8 *)ob0 + 0x08);
                    u64 align = *(u64 *)((u8 *)ob0 + 0x10);
                    u64 va = align;
                    if ((flags & 1U) == 0U) {
                        u64 ps = pgsz ? (u64)pgsz : 0x1000ULL;
                        u64 al = (align >= ps && (align & (align - 1ULL)) == 0ULL) ? align : ps;
                        u64 sz = (pages ? (u64)pages : 1ULL) * ps;
                        va = (as->next_va + al - 1ULL) & ~(al - 1ULL);
                        as->next_va = va + sz;
                        *(u64 *)((u8 *)ob0 + 0x10) = va;
                    }
                    dbg("[nvdrv:s] AS_ALLOC_SPACE(fd=%u flags=0x%x pages=0x%x pgsz=0x%x -> va=0x%llx)\n",
                        fd, flags, pages, pgsz, (unsigned long long)va);
                }
            } else if (code == 0xc030410eU) { /* Switch 2 48B ALLOC_SPACE variant */
                NvAsState *as = find_or_init_nv_as(s_nv_as, 32, fd);
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
                if (ob0 && sz0 >= 48) {
                    u32 flags = *(u32 *)((u8 *)ob0 + 0x08);
                    u64 cur = *(u64 *)((u8 *)ob0 + 0x28);
                    u64 va = cur;
                    if ((flags & 1U) == 0U || cur == 0ULL) {
                        va = (as->next_va + 0xFFFFULL) & ~0xFFFFULL;
                        as->next_va = va + 0x01000000ULL;
                        *(u64 *)((u8 *)ob0 + 0x28) = va;
                    }
                    dbg("[nvdrv:s] AS_ALLOC_SPACE_EX(fd=%u flags=0x%x cur=0x%llx -> va=0x%llx)\n",
                        fd, flags, (unsigned long long)cur, (unsigned long long)va);
                }
            } else if (code == 0xc0284106U) { /* NVGPU_AS_IOCTL_MAP_BUFFER_EX */
                NvAsState *as = find_or_init_nv_as(s_nv_as, 32, fd);
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
                if (ob0 && sz0 >= 40) {
                    u32 flags = *(u32 *)((u8 *)ob0 + 0x00);
                    u64 msz = *(u64 *)((u8 *)ob0 + 0x18);
                    u64 va = *(u64 *)((u8 *)ob0 + 0x20);
                    if ((flags & 1U) == 0U) {
                        u64 sz = msz ? ((msz + 0xFFFFULL) & ~0xFFFFULL) : 0x100000ULL;
                        va = (as->next_va + 0xFFFFULL) & ~0xFFFFULL;
                        as->next_va = va + sz;
                        *(u64 *)((u8 *)ob0 + 0x20) = va;
                    }
                    dbg("[nvdrv:s] AS_MAP_BUFFER_EX(fd=%u flags=0x%x sz=0x%llx -> va=0x%llx)\n",
                        fd, flags, (unsigned long long)msz, (unsigned long long)va);
                }
            } else if (code == 0xc0104809U) { /* NVGPU_IOCTL_CHANNEL_ALLOC_OBJ_CTX */
                static u64 s_nv_obj_id = 1ULL;
                nv_copy_in(ob0, sz0, in_copy, in_copy_sz);
                u32 class_num = (in_copy_sz >= 4U) ? *(const u32 *)(in_copy + 0) : 0U;
                u32 flags = (in_copy_sz >= 8U) ? *(const u32 *)(in_copy + 4) : 0U;
                u64 obj_id = s_nv_obj_id++;
                if (ob0 && sz0 >= 16U) {
                    *(u64 *)((u8 *)ob0 + 8) = obj_id;
                }
                dbg("[nvdrv:s] ALLOC_OBJ_CTX(fd=%u class=0x%x flags=0x%x -> id=0x%llx) pid=%llu\n",
                    fd, class_num, flags, (unsigned long long)obj_id,
                    (unsigned long long)slot->root_obj.client_pid);
                GpuBridgeAllocObjPkt pkt = {
                    .pid = slot->root_obj.client_pid,
                    .fd = fd,
                    .class_num = class_num,
                    .flags = flags,
                    .pad = 0U,
                };
                gpu_bridge_send(NX2_GPU_PKT_ALLOC_OBJ, &pkt, (u32)sizeof(pkt));
            } else if (code == 0xc018481bU || code == 0xc018481cU) { /* NVGPU_IOCTL_CHANNEL_SUBMIT_GPFIFO_EX */
                static u32 s_gpfifo_fence_val = 1U;
                u32 num_entries = (in_copy_sz >= 12U) ? *(const u32 *)(in_copy + 8) : 0U;
                size_t in_sz1 = 0U;
                const void *in1 = get_in_buf_at(req, 1U, &in_sz1);
                u32 avail = (u32)(in_sz1 / sizeof(u64));
                u32 n_ent = (num_entries < avail) ? num_entries : avail;
                if (num_entries > 0U && in_sz1 == 0U) {
                    dbg("[nvdrv:s] SUBMIT_GPFIFO empty in1! num_entries=%u sbuf=%u sstat=%u\n",
                        num_entries, req->meta.num_send_buffers, req->meta.num_send_statics);
                }
                gpu_process_submit_gpfifo(slot->root_obj.client_pid, fd, (const u64 *)in1, n_ent);
                if (ob0 && sz0 >= 24) {
                    *(u32 *)((u8 *)ob0 + 12) = 0U; /* status_out = 0 (1..3 triggers retry/err @ System+0x3403f0) */
                    *(u32 *)((u8 *)ob0 + 16) = 1U; /* fence.id */
                    *(u32 *)((u8 *)ob0 + 20) = s_gpfifo_fence_val++; /* fence.value */
                }
            }
            size_t rstat_sz = (req->meta.num_recv_buffers == 0U && req->meta.num_recv_statics > 0)
                ? ((code >> 16) & 0x3FFFU)
                : 0U;
            static u8 s_nv_zero[0x1000];
            if (rstat_sz > sizeof(s_nv_zero)) rstat_sz = sizeof(s_nv_zero);
            static u32 s_nvdrv_ioctl_logs = 0U;
            if (s_nvdrv_ioctl_logs < 32U) {
                s_nvdrv_ioctl_logs++;
                dbg("[nvdrv:s] cmd=%u Ioctl(fd=%u code=0x%x out0=%zu out1=%zu rstat=%u:%zu) pid=%llu\n",
                    cmd_id, fd, code, sz0, sz1, req->meta.num_recv_statics, rstat_sz, (unsigned long long)req->pid);
            }
            u32 nv_err = 0U;
            build_cmif_reply_full(ctx, tls, slot->dom != NULL, 0,
                                  INVALID_HANDLE, INVALID_HANDLE, 0U,
                                  rstat_sz ? s_nv_zero : NULL, rstat_sz,
                                  1U, &nv_err);
            return;
        }
        case 2: { /* Close(fd) -> u32 nv_err */
            u32 fd = (raw && raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            dbg("[nvdrv:s] cmd=2 Close(fd=%u) pid=%llu\n", fd, (unsigned long long)req->pid);
            u32 nv_err = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &nv_err);
            return;
        }
        case 3: { /* Initialize(tmem_sz, tmem_h, proc_h) -> u32 nv_err */
            dbg("[nvdrv:s] cmd=3 Initialize pid=%llu\n", (unsigned long long)req->pid);
            u32 nv_err = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &nv_err);
            return;
        }
        case 4: { /* QueryEvent(fd, event_id) -> copy_h, u32 nv_err */
            u32 fd = (raw && raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            u32 ev_id = (raw && raw_bytes >= 8) ? *(const u32 *)(raw + 4) : 0U;
            dbg("[nvdrv:s] cmd=4 QueryEvent(fd=%u ev=0x%x) pid=%llu\n",
                fd, ev_id, (unsigned long long)req->pid);
            u32 nv_err = 0U;
            build_cmif_reply_full(ctx, tls, slot->dom != NULL, 0,
                                  g_anif_rev, INVALID_HANDLE, 0U, NULL, 0U, 1U, &nv_err);
            return;
        }
        case 8: { /* SetClientPID -> u32 nv_err */
            u32 nv_err = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &nv_err);
            return;
        }
        case 13: { /* FinishInitialize */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "nvdrv:s", cmd_id, raw_bytes);
            return;
    }
}

static void handle_nvgem_c(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 2:
        case 3:
        case 4:
        case 6:
        case 8: {
            u32 err = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &err);
            return;
        }
        case 1: {
            u32 err = 0U;
            build_cmif_reply_full(ctx, tls, slot->dom != NULL, 0,
                                  g_anif_rev, INVALID_HANDLE, 0U, NULL, 0U, 1U, &err);
            return;
        }
        case 7: {
            u32 z[4] = {0};
            reply_simple(ctx, tls, slot, 0, 4U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "nvgem:c", cmd_id, raw_bytes);
            return;
    }
}

static void handle_nvgem_cd(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: {
            u32 err = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &err);
            return;
        }
        case 1:
        case 3: {
            u32 z[4] = {0};
            reply_simple(ctx, tls, slot, 0, 4U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "nvgem:cd", cmd_id, raw_bytes);
            return;
    }
}

static void handle_aud_a(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                         u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: /* RegisterAppletResourceUserId(u64 aruid, u64 pid) */
            dbg("[aud:a] RegisterAppletResourceUserId(raw=%u pid=%llu)\n",
                raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 1:
        case 2:
        case 3:
        case 5:
        case 7:
        case 9:
        case 1000:
        case 1001:
        case 1004:
        case 1006:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 4:
        case 6:
        case 8:
        case 1002:
        case 1003:
        case 1005: {
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "aud:a", cmd_id, raw_bytes);
            return;
    }
}

static void handle_cam_m(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                         u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1:
        case 2:
        case 3:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "cam:m", cmd_id, raw_bytes);
            return;
    }
}

static void handle_cam_s(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                         u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1:
        case 2: {
            PmObj child = { .type = OBJ_CAM_S_SESS, .client_pid = slot->root_obj.client_pid };
            dbg("[cam:s] cmd=%u -> new OBJ_CAM_S_SESS pid=%llu\n",
                cmd_id, (unsigned long long)req->pid);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "cam:s", cmd_id, raw_bytes);
            return;
    }
}

static void handle_cam_s_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, u32 raw_bytes) {
    dbg("[cam:s:sess] cmd=%u raw=%u -> rc=0 pid=%llu\n",
        cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, 0, 0U, NULL);
}

static void handle_hidc_s(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 20:
        case 21:
        case 22:
        case 204:
        case 210:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 209:
        case 252:
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "hidc:s", cmd_id, raw_bytes);
            return;
    }
}

static void handle_irs_sys(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 500:
        case 501:
        case 502:
            dbg("[irs:sys] cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "irs:sys", cmd_id, raw_bytes);
            return;
    }
}

static void handle_hid_sys_1100(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 500:
        case 501:
        case 502:
            dbg("[hid:sys:1100] cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "hid:sys:1100", cmd_id, raw_bytes);
            return;
    }
}

static void handle_aud_d(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                         u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "aud:d", cmd_id, raw_bytes);
            return;
    }
}

static void handle_pcie_log(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* QueryLog(out buf, u8) -> u8 has_more = 0 (nx2_eclct 0x43400) */
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0) memset(ob, 0, bsz);
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 1: /* AcquireLogEvent(u8) -> copy event handle (nx2_eclct 0x43590) */
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "pcie:log", cmd_id, raw_bytes);
            return;
    }
}

static void handle_clkrst(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1:
        case 3: { /* Query(out buf, u32) -> u32 count = 0 (nx2_eclct 0x2e860) */
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0) memset(ob, 0, bsz);
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 2:
        case 6: /* void (nx2_eclct 0x2dda0/0x2de00) */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 4: /* event copy handle (nx2_eclct 0x2dde0 -> 0x171d0) */
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 5:
        case 7: { /* u32 out = 0 (nx2_eclct 0x2ddf0/0x2de10) */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "clkrst", cmd_id, raw_bytes);
            return;
    }
}

static void handle_psm(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                       u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetBatteryChargePercentage -> u32 (nx2_eclct 0x8c60) */
            u32 pct = 100U;
            reply_simple(ctx, tls, slot, 0, 1U, &pct);
            return;
        }
        case 1: { /* GetChargerType -> u32 (0 = None/Battery, Handheld mode) */
            u32 ct = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &ct);
            return;
        }
        case 2:
        case 12:
        case 25:
        case 27: { /* u32 out = 0 (nx2_eclct 0x8cc0) */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 14: { /* IsEnoughPowerSupplied -> u8 = 1 (nx2_eclct 0x49b40) */
            u32 v = 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 4:
        case 22:
        case 26: { /* u8 out = 0 (nx2_eclct 0x49c00) */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 9:
        case 10:
        case 11:
        case 19:
        case 20: /* void (nx2_eclct 0x8fc0) */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 13:
        case 15: { /* u64 out = 0 (nx2_eclct 0x174f0) */
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 16:
        case 18: /* event copy handle (nx2_eclct 0x171d0) */
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 17: { /* GetBatteryInfo -> 84B (21 u32 words, nx2_eclct 0x49e10) */
            u32 z[21];
            memset(z, 0, sizeof(z));
            reply_simple(ctx, tls, slot, 0, 21U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "psm", cmd_id, raw_bytes);
            return;
    }
}

typedef struct {
    bool   used;
    u32    id;
    bool   open;
    bool   engaged;
    u32    gain_bits;
    Handle state_wev;
    Handle state_rev;
    Handle data_wev;
    Handle data_rev;
} SysmixStreamSlot;

static SysmixStreamSlot g_sysmix_streams[16];
static u32              g_next_sysmix_id = 1U;

static SysmixStreamSlot *find_sysmix_by_id(u32 id) {
    for (u32 i = 0U; i < 16U; i++) {
        if (g_sysmix_streams[i].used && g_sysmix_streams[i].id == id) {
            return &g_sysmix_streams[i];
        }
    }
    return NULL;
}

static void handle_auddmg_u(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* OpenUserSession -> nn::audio::devmgr::IUserSession */
            dbg("[auddmg:u] OpenUserSession raw=%u pid=%llu\n",
                raw_bytes, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDDMG_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "auddmg:u", cmd_id, raw_bytes);
            return;
    }
}

static void handle_auddmg_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* ListVirtualOutputDevices -> count + 0x100B device name(s) */
            u8 names[0x100];
            memset(names, 0, sizeof(names));
            memcpy(names, "AudioVirtualOutput0", 19);
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            u32 count = (!ob || bsz >= sizeof(names)) ? 1U : 0U;
            dbg("[auddmg:sess] ListVirtualOutputDevices count=%u bsz=%zu pid=%llu\n",
                count, bsz, (unsigned long long)req->pid);
            reply_out_buf_or_static(ctx, tls, slot, req, 0, names, count ? sizeof(names) : 0U, 1U, &count);
            return;
        }
        case 100: { /* GetDefaultVirtualOutputDevice -> 0x100B name */
            u8 name[0x100];
            memset(name, 0, sizeof(name));
            memcpy(name, "AudioVirtualOutput0", 19);
            dbg("[auddmg:sess] GetDefaultVirtualOutputDevice pid=%llu\n",
                (unsigned long long)req->pid);
            reply_out_buf_or_static(ctx, tls, slot, req, 0, name, sizeof(name), 0U, NULL);
            return;
        }
        case 300: { /* IsVirtualOutputDeviceStreamFormatSupported -> rc=0 */
            dbg("[auddmg:sess] IsStreamFormatSupported pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 401: { /* GetVirtualOutputDeviceProperties -> 0x228B property block */
            u8 blk[0x228];
            memset(blk, 0, sizeof(blk));
            size_t nsz = 0;
            const void *nm = get_in_buf(req, &nsz);
            if (nm && nsz > 0) {
                size_t c = (nsz < 0xFFU) ? nsz : 0xFFU;
                memcpy(blk, nm, c);
            } else {
                memcpy(blk, "AudioVirtualOutput0", 19);
            }
            u32 v3 = 3U, v2 = 2U, ch = 2U, sr = 48000U, dev_id = 1U;
            u64 lat = 10000000ULL;
            memcpy(blk + 0x100, &v3, 4);
            memcpy(blk + 0x104, &v2, 4);
            memcpy(blk + 0x108, &ch, 4);
            memcpy(blk + 0x10c, &sr, 4);
            memcpy(blk + 0x110, "AudioTvOutput", 13);
            memcpy(blk + 0x218, &lat, 8);
            memcpy(blk + 0x220, &dev_id, 4);
            dbg("[auddmg:sess] GetVirtualOutputDeviceProperties pid=%llu\n",
                (unsigned long long)req->pid);
            reply_out_buf_or_static(ctx, tls, slot, req, 0, blk, sizeof(blk), 0U, NULL);
            return;
        }
        case 500: { /* AcquireStateChangeEvent -> copy event handle */
            dbg("[auddmg:sess] AcquireStateChangeEvent pid=%llu\n", (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 700:   /* AttachStream(u32 stream_id, u32 func) */
        case 800: { /* DetachStream(u32 stream_id) */
            u32 stream_id = 0U;
            if (raw && raw_bytes >= 4U) memcpy(&stream_id, raw, 4);
            SysmixStreamSlot *st = find_sysmix_by_id(stream_id);
            if (st) {
                st->engaged = (cmd_id == 700U);
                if (st->state_wev != INVALID_HANDLE) svcSignalEvent(st->state_wev);
            }
            dbg("[auddmg:sess] %s(id=%u) found=%d pid=%llu\n",
                (cmd_id == 700U) ? "AttachStream" : "DetachStream",
                stream_id, st != NULL, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "auddmg:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audsmx_u(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* OpenUserSession -> nn::audio::sysmix::IUserSession */
            dbg("[audsmx:u] OpenUserSession raw=%u pid=%llu\n",
                raw_bytes, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDSMX_SESS };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audsmx:u", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audsmx_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1: { /* CreateStream -> u32 stream_id + IExternalStreamSession */
            int idx = -1;
            for (int i = 0; i < 16; i++) {
                if (!g_sysmix_streams[i].used) { idx = i; break; }
            }
            if (idx < 0) {
                reply_simple(ctx, tls, slot, MAKERESULT(153, 1), 0U, NULL);
                return;
            }
            SysmixStreamSlot *st = &g_sysmix_streams[idx];
            memset(st, 0, sizeof(*st));
            st->used = true;
            st->id = g_next_sysmix_id++;
            st->gain_bits = 0x3f800000U; /* 1.0f */
            st->state_wev = INVALID_HANDLE;
            st->state_rev = INVALID_HANDLE;
            st->data_wev = INVALID_HANDLE;
            st->data_rev = INVALID_HANDLE;
            svcCreateEvent(&st->state_wev, &st->state_rev);
            svcCreateEvent(&st->data_wev, &st->data_rev);
            dbg("[audsmx:sess] CreateStream -> id=%u slot=%d pid=%llu\n",
                st->id, idx, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDSMX_STREAM, .storage_id = (u8)idx };
            reply_child_obj_extra(ctx, tls, slot, &child, 1U, &st->id);
            return;
        }
        case 2:   /* EngageStreams */
        case 3: { /* DisengageStreams */
            size_t bsz = 0;
            const u32 *ids = (const u32 *)get_in_buf(req, &bsz);
            u32 cnt = (u32)(bsz / 4U);
            bool eng = (cmd_id == 2U);
            for (u32 i = 0U; i < cnt; i++) {
                SysmixStreamSlot *st = find_sysmix_by_id(ids[i]);
                if (st) {
                    st->engaged = eng;
                    if (st->state_wev != INVALID_HANDLE) svcSignalEvent(st->state_wev);
                }
            }
            dbg("[audsmx:sess] %s count=%u pid=%llu\n",
                eng ? "EngageStreams" : "DisengageStreams", cnt, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audsmx:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audsmx_stream(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                 const PmObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    u32 idx = obj->storage_id;
    SysmixStreamSlot *st = (idx < 16U && g_sysmix_streams[idx].used) ? &g_sysmix_streams[idx] : NULL;
    switch (cmd_id) {
        case 0: { /* OpenStream */
            if (st) {
                st->open = true;
                if (st->state_wev != INVALID_HANDLE) svcSignalEvent(st->state_wev);
            }
            dbg("[audsmx:stream] OpenStream(idx=%u) pid=%llu\n", idx, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1: { /* CloseStream */
            if (st) {
                st->open = false;
                if (st->state_wev != INVALID_HANDLE) svcSignalEvent(st->state_wev);
            }
            dbg("[audsmx:stream] CloseStream(idx=%u) pid=%llu\n", idx, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 2: { /* GetStreamState -> 0/1/2 */
            u32 state = (st && st->open) ? (st->engaged ? 2U : 1U) : 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &state);
            return;
        }
        case 3: { /* GetStreamGain -> f32 */
            u32 g = st ? st->gain_bits : 0x3f800000U;
            reply_simple(ctx, tls, slot, 0, 1U, &g);
            return;
        }
        case 4: { /* SetStreamGain(f32 gain, s64 ramp_ns) */
            if (st && raw && raw_bytes >= 4U) memcpy(&st->gain_bits, raw, 4);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 5: { /* AcquireStateChangeEvent */
            Handle h = (st && st->state_rev != INVALID_HANDLE) ? st->state_rev : g_anif_rev;
            reply_copy_handle(ctx, tls, slot, 0, h);
            return;
        }
        case 6:  /* ReleaseStateChangeEvent */
        case 8:  /* ReleaseDataEvent */
        case 9:  /* ClockStream */
        case 12: /* RenameStream */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 7: { /* AcquireDataEvent(u32 mode, s32 threshold) */
            Handle h = g_anif_rev;
            if (st && st->data_rev != INVALID_HANDLE) {
                if (st->data_wev != INVALID_HANDLE) svcSignalEvent(st->data_wev);
                h = st->data_rev;
            }
            dbg("[audsmx:stream] AcquireDataEvent(idx=%u) pid=%llu\n", idx, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, h);
            return;
        }
        case 10:   /* PrimeStream(s32 frames) -> u32 */
        case 11: { /* PurgeStream(s32 frames) -> u32 */
            s32 frames = 0;
            if (raw && raw_bytes >= 4U) memcpy(&frames, raw, 4);
            u32 out = (frames > 0) ? (u32)frames : 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &out);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audsmx:stream", cmd_id, raw_bytes);
            return;
    }
}

typedef struct {
    bool   used;
    u32    sample_rate;
    u32    sample_count;
    u32    mix_buffer_count;
    u32    voices;
    u32    sinks;
    u32    effects;
    u32    revision;
    u32    time_limit;
    u32    voice_drop_bits;
    bool   active;
    u64    frames_elapsed;
    Handle rendered_wev;
    Handle rendered_rev;
    Handle tmem_h;
    u8     mp_state[64];
} AudioRendererSlot;

static AudioRendererSlot g_audren_slots[8];
static u32               g_auddev_vol_bits = 0x3f800000U;
static u32               g_audout_vol_bits = 0x3f800000U;
static bool              g_audout_started  = false;

static void handle_aud_u(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                         u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1: { /* GetAudioOutManager */
            dbg("[aud:u] GetAudioOutManager pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDOUT_MGR };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 2: { /* GetAudioRendererManager */
            dbg("[aud:u] GetAudioRendererManager pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDREN_MGR };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "aud:u", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audren_mgr(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:   /* OpenAudioRenderer */
        case 3: { /* OpenAudioRendererForManualExecution */
            int idx = -1;
            for (int i = 0; i < 8; i++) {
                if (!g_audren_slots[i].used) { idx = i; break; }
            }
            if (idx < 0) {
                reply_simple(ctx, tls, slot, MAKERESULT(153, 1), 0U, NULL);
                return;
            }
            AudioRendererSlot *st = &g_audren_slots[idx];
            memset(st, 0, sizeof(*st));
            st->used = true;
            st->sample_rate = 48000U;
            st->sample_count = 240U;
            st->mix_buffer_count = 24U;
            st->time_limit = 100U;
            st->voice_drop_bits = 0x3f800000U;
            st->rendered_wev = INVALID_HANDLE;
            st->rendered_rev = INVALID_HANDLE;
            st->tmem_h = INVALID_HANDLE;
            for (u32 i = 0U; i < 64U; i++) st->mp_state[i] = 3U; /* Detached */
            if (raw && raw_bytes >= 0x34U) {
                u32 sr = 0U, sc = 0U, mixes = 0U, sub_mixes = 0U, voices = 0U, sinks = 0U, effects = 0U, rev = 0U;
                memcpy(&sr, raw + 0x00, 4);
                memcpy(&sc, raw + 0x04, 4);
                memcpy(&mixes, raw + 0x08, 4);
                memcpy(&sub_mixes, raw + 0x0c, 4);
                memcpy(&voices, raw + 0x10, 4);
                memcpy(&sinks, raw + 0x14, 4);
                memcpy(&effects, raw + 0x18, 4);
                memcpy(&rev, raw + 0x30, 4);
                if (sr) st->sample_rate = sr;
                if (sc) st->sample_count = sc;
                if (mixes + sub_mixes) st->mix_buffer_count = mixes + sub_mixes;
                st->voices = voices;
                st->sinks = sinks;
                st->effects = effects;
                st->revision = rev;
            }
            if (req->data.copy_handles && req->meta.num_copy_handles >= 1U) {
                st->tmem_h = req->data.copy_handles[0];
                if (req->meta.num_copy_handles >= 2U && req->data.copy_handles[1] != INVALID_HANDLE) {
                    svcCloseHandle(req->data.copy_handles[1]);
                }
            }
            svcCreateEvent(&st->rendered_wev, &st->rendered_rev);
            if (st->rendered_wev != INVALID_HANDLE) svcSignalEvent(st->rendered_wev);
            dbg("[audren:mgr] OpenAudioRenderer(cmd=%u) slot=%d sr=%u sc=%u voices=%u sinks=%u eff=%u rev=0x%x pid=%llu\n",
                cmd_id, idx, st->sample_rate, st->sample_count, st->voices, st->sinks, st->effects,
                st->revision, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDREN_SESS, .storage_id = (u8)idx };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 1: { /* GetWorkBufferSize -> u64 aligned 0x1000 */
            u32 out[2] = { 0x40000U, 0U };
            dbg("[audren:mgr] GetWorkBufferSize -> 0x40000 pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 2U, out);
            return;
        }
        case 2:   /* GetAudioDeviceService */
        case 4: { /* GetAudioDeviceServiceWithRevisionInfo */
            dbg("[audren:mgr] GetAudioDeviceService(cmd=%u) pid=%llu\n",
                cmd_id, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_AUDDEV };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audren:mgr", cmd_id, raw_bytes);
            return;
    }
}

static u32 audren_rev_num(u32 rev_tag) {
    /* Nintendo REV tags look like 'REV1' .. 'REV?' or 0x31564552 etc. Treat REV9+ as 0x90 effect status. */
    if ((rev_tag & 0x00FFFFFFU) == 0x00564552U) { /* 'REVx' LE */
        u32 ch = (rev_tag >> 24) & 0xFFU;
        if (ch >= '1' && ch <= '9') return ch - '0';
        if (ch >= 'A' && ch <= 'Z') return 10U + (ch - 'A');
    }
    return 12U; /* Modern Switch 2 default */
}

static void handle_audren_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               const PmObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    u32 idx = obj->storage_id;
    AudioRendererSlot *st = (idx < 8U && g_audren_slots[idx].used) ? &g_audren_slots[idx] : NULL;
    switch (cmd_id) {
        case 0: { /* GetSampleRate */
            u32 v = st ? st->sample_rate : 48000U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 1: { /* GetSampleCount */
            u32 v = st ? st->sample_count : 240U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 2: { /* GetMixBufferCount */
            u32 v = st ? st->mix_buffer_count : 24U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 3: { /* GetState -> !active */
            u32 v = (st && st->active) ? 0U : 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 4:   /* RequestUpdate */
        case 10: { /* RequestUpdateAuto */
            size_t in_sz = 0, out_sz = 0;
            const u8 *in_buf = (const u8 *)get_in_buf(req, &in_sz);
            u8 *out_buf = (u8 *)get_out_buf(req, &out_sz);
            if (req->meta.num_recv_buffers > 1U) {
                size_t p_sz = hipcGetBufferSize(&req->data.recv_buffers[1]);
                void *p_buf = hipcGetBufferAddress(&req->data.recv_buffers[1]);
                if (p_buf && p_sz > 0U) memset(p_buf, 0, p_sz);
            }
            if (out_buf && out_sz >= 0x40U) {
                memset(out_buf, 0, out_sz);
                u32 rev = st ? st->revision : 0U;
                u32 in_beh_sz = 0U, in_mp_sz = 0U;
                if (in_buf && in_sz >= 0x40U) {
                    memcpy(&rev, in_buf + 0x00, 4);
                    memcpy(&in_beh_sz, in_buf + 0x04, 4);
                    memcpy(&in_mp_sz, in_buf + 0x08, 4);
                }
                u32 pos = 0x40U;
                u32 mp_cnt = in_mp_sz / 0x20U;
                u32 mp_out_sz = 0U;
                const u8 *mp_in_ptr = (in_buf && in_sz >= 0x40U + in_beh_sz + in_mp_sz)
                    ? (in_buf + 0x40U + in_beh_sz) : NULL;
                for (u32 i = 0U; i < mp_cnt && pos + 0x10U <= out_sz; i++) {
                    u32 cur = (st && i < 64U) ? (u32)st->mp_state[i] : 3U;
                    if (mp_in_ptr) {
                        u32 req_state = 0U;
                        memcpy(&req_state, mp_in_ptr + i * 0x20U + 0x10U, 4);
                        if (req_state == 4U) cur = 5U;      /* RequestAttach -> Attached */
                        else if (req_state == 2U) cur = 3U; /* RequestDetach -> Detached */
                    }
                    if (st && i < 64U) st->mp_state[i] = (u8)cur;
                    memcpy(out_buf + pos, &cur, 4);
                    pos += 0x10U;
                    mp_out_sz += 0x10U;
                }
                u32 voices_out_sz = st ? (st->voices * 0x10U) : 0U;
                if (pos + voices_out_sz > out_sz) voices_out_sz = 0U;
                pos += voices_out_sz;

                u32 eff_stride = (audren_rev_num(rev) >= 9U) ? 0x90U : 0x10U;
                u32 eff_out_sz = st ? (st->effects * eff_stride) : 0U;
                if (pos + eff_out_sz > out_sz) eff_out_sz = 0U;
                pos += eff_out_sz;

                u32 sinks_out_sz = st ? (st->sinks * 0x20U) : 0U;
                if (pos + sinks_out_sz > out_sz) sinks_out_sz = 0U;
                pos += sinks_out_sz;

                u32 perf_out_sz = (pos + 0x10U <= out_sz) ? 0x10U : 0U;
                pos += perf_out_sz;

                u32 beh_out_sz = (pos + 0xB0U <= out_sz) ? 0xB0U : 0U;
                pos += beh_out_sz;

                u32 ren_out_sz = (pos + 0x10U <= out_sz) ? 0x10U : 0U;
                if (ren_out_sz >= 0x10U) {
                    u64 f = st ? (++st->frames_elapsed) : 1ULL;
                    memcpy(out_buf + pos, &f, 8);
                    pos += ren_out_sz;
                }

                memcpy(out_buf + 0x00, &rev, 4);
                memcpy(out_buf + 0x04, &beh_out_sz, 4);
                memcpy(out_buf + 0x08, &mp_out_sz, 4);
                memcpy(out_buf + 0x0c, &voices_out_sz, 4);
                memcpy(out_buf + 0x14, &eff_out_sz, 4);
                memcpy(out_buf + 0x1c, &sinks_out_sz, 4);
                memcpy(out_buf + 0x20, &perf_out_sz, 4);
                memcpy(out_buf + 0x28, &ren_out_sz, 4);
                memcpy(out_buf + 0x3c, &pos, 4);
                if (st && st->frames_elapsed <= 2ULL) {
                    dbg("[audren:sess] RequestUpdate(%u) slot=%u mp=%u in=%zu out=%zu hdr_sz=0x%x\n",
                        cmd_id, idx, mp_cnt, in_sz, out_sz, pos);
                }
            }
            if (st && st->rendered_wev != INVALID_HANDLE) svcSignalEvent(st->rendered_wev);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 5: { /* Start */
            if (st) {
                st->active = true;
                if (st->rendered_wev != INVALID_HANDLE) svcSignalEvent(st->rendered_wev);
            }
            dbg("[audren:sess] Start(slot=%u) pid=%llu\n", idx, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 6: { /* Stop */
            if (st) st->active = false;
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 7: { /* QuerySystemEvent */
            Handle h = (st && st->rendered_rev != INVALID_HANDLE) ? st->rendered_rev : g_anif_rev;
            dbg("[audren:sess] QuerySystemEvent(slot=%u) -> 0x%x pid=%llu\n",
                idx, h, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, h);
            return;
        }
        case 8: { /* SetRenderingTimeLimit */
            if (st && raw && raw_bytes >= 4U) memcpy(&st->time_limit, raw, 4);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 9: { /* GetRenderingTimeLimit */
            u32 v = st ? st->time_limit : 100U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 11: { /* ExecuteAudioRendererRendering */
            if (st && st->rendered_wev != INVALID_HANDLE) svcSignalEvent(st->rendered_wev);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 12: { /* SetVoiceDropParameter */
            if (st && raw && raw_bytes >= 4U) memcpy(&st->voice_drop_bits, raw, 4);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 13: { /* GetVoiceDropParameter */
            u32 v = st ? st->voice_drop_bits : 0x3f800000U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audren:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_auddev(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:   /* ListAudioDeviceName */
        case 6:   /* ListAudioDeviceNameAuto */
        case 14: { /* ListAudioOutputDeviceName */
            u8 name[0x100];
            memset(name, 0, sizeof(name));
            memcpy(name, "AudioTvOutput", 13);
            u32 count = 1U;
            dbg("[auddev] ListAudioDeviceName(cmd=%u) pid=%llu\n",
                cmd_id, (unsigned long long)req->pid);
            reply_out_buf_or_static(ctx, tls, slot, req, 0, name, sizeof(name), 1U, &count);
            return;
        }
        case 1:   /* SetAudioDeviceOutputVolume */
        case 7: { /* SetAudioDeviceOutputVolumeAuto */
            if (raw && raw_bytes >= 4U) memcpy(&g_auddev_vol_bits, raw, 4);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 2:   /* GetAudioDeviceOutputVolume */
        case 8: { /* GetAudioDeviceOutputVolumeAuto */
            reply_simple(ctx, tls, slot, 0, 1U, &g_auddev_vol_bits);
            return;
        }
        case 3:   /* GetActiveAudioDeviceName */
        case 10:  /* GetActiveAudioDeviceNameAuto */
        case 13: { /* GetActiveAudioOutputDeviceName */
            u8 name[0x100];
            memset(name, 0, sizeof(name));
            memcpy(name, "AudioTvOutput", 13);
            reply_out_buf_or_static(ctx, tls, slot, req, 0, name, sizeof(name), 0U, NULL);
            return;
        }
        case 4:   /* QueryAudioDeviceSystemEvent */
        case 11:  /* QueryAudioDeviceInputEvent */
        case 12:  /* QueryAudioDeviceOutputEvent */
        case 15:  /* AcquireAudioInputDeviceNotification */
        case 17: { /* AcquireAudioOutputDeviceNotification */
            dbg("[auddev] Event/Notification(cmd=%u) pid=%llu\n",
                cmd_id, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        case 5: { /* GetActiveChannelCount */
            u32 ch = 2U;
            reply_simple(ctx, tls, slot, 0, 1U, &ch);
            return;
        }
        case 16:  /* ReleaseAudioInputDeviceNotification */
        case 18:  /* ReleaseAudioOutputDeviceNotification */
        case 19: { /* SetAudioDeviceOutputVolumeAutoTuneEnabled */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 9:   /* Unknown9 */
        case 20:  /* IsAudioDeviceOutputVolumeAutoTuneEnabled */
        case 21: { /* IsActiveOutputDeviceEstimatedLowLatency */
            u32 z = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "auddev", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audout_mgr(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:   /* ListAudioOuts */
        case 2: { /* ListAudioOutsAuto */
            u8 name[0x100];
            memset(name, 0, sizeof(name));
            memcpy(name, "DeviceOut", 9);
            u32 count = 1U;
            reply_out_buf_or_static(ctx, tls, slot, req, 0, name, sizeof(name), 1U, &count);
            return;
        }
        case 1:   /* OpenAudioOut */
        case 3: { /* OpenAudioOutAuto */
            size_t osz = 0;
            void *ob = get_out_buf(req, &osz);
            if (ob && osz > 0U) {
                memset(ob, 0, osz);
                size_t n = (osz > 9U) ? 9U : osz;
                memcpy(ob, "DeviceOut", n);
            }
            if (req->data.copy_handles && req->meta.num_copy_handles >= 1U &&
                req->data.copy_handles[0] != INVALID_HANDLE) {
                svcCloseHandle(req->data.copy_handles[0]);
            }
            u32 out_param[4] = { 48000U, 2U, 2U, 1U };
            PmObj child = { .type = OBJ_AUDOUT_SESS };
            reply_child_obj_extra(ctx, tls, slot, &child, 4U, out_param);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audout:mgr", cmd_id, raw_bytes);
            return;
    }
}

static void handle_audout_sess(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetAudioOutState -> 0=Started, 1=Stopped */
            u32 v = g_audout_started ? 0U : 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 1: g_audout_started = true;  reply_simple(ctx, tls, slot, 0, 0U, NULL); return;
        case 2: g_audout_started = false; reply_simple(ctx, tls, slot, 0, 0U, NULL); return;
        case 3: /* AppendAudioOutBuffer */
        case 7: /* AppendAudioOutBufferAuto */
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        case 4: /* RegisterBufferEvent */
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 5:   /* GetReleasedAudioOutBuffers */
        case 6:   /* ContainsAudioOutBuffer */
        case 8:   /* GetReleasedAudioOutBuffersAuto */
        case 9: { /* GetAudioOutBufferCount */
            u32 z = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &z);
            return;
        }
        case 10: { /* GetAudioOutPlayedSampleCount */
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 11: { /* FlushAudioOutBuffers */
            u32 v = 1U;
            reply_simple(ctx, tls, slot, 0, 1U, &v);
            return;
        }
        case 12: { /* SetAudioOutVolume */
            if (raw && raw_bytes >= 4U) memcpy(&g_audout_vol_bits, raw, 4);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 13: { /* GetAudioOutVolume */
            reply_simple(ctx, tls, slot, 0, 1U, &g_audout_vol_bits);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "audout:sess", cmd_id, raw_bytes);
            return;
    }
}

static void handle_chat_sa(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* INxSwkbdAppletService::cmd=0(u64 aruid) -> void Result (nxswkbd 0x15da44) */
            dbg("[chat:sa] cmd=0 raw=%u pid=%llu\n", raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        }
        case 1:
        case 3:
        case 4:
        case 5:
        case 10: {
            dbg("[chat:sa] OpenC1(cmd=%u) pid=%llu\n", cmd_id, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_CHAT_SA_C1 };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 2: {
            dbg("[chat:sa] OpenC2(cmd=2) pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_CHAT_SA_C2 };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 20: {
            u32 z = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "chat:sa", cmd_id, raw_bytes);
            return;
    }
}

static void handle_chat_sa_c1(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: {
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 4:
        case 10: {
            dbg("[chat:sa:c1] OpenGC1(cmd=%u) pid=%llu\n", cmd_id, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_CHAT_SA_GC1 };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "chat:sa:c1", cmd_id, raw_bytes);
            return;
    }
}

static void handle_chat_sa_gc1(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1:
            dbg("[chat:sa:gc1] AcquireEvent(cmd=1) pid=%llu\n", (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "chat:sa:gc1", cmd_id, raw_bytes);
            return;
    }
}

static void handle_chat_sa_c2(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 1: {
            dbg("[chat:sa:c2] OpenGC2(cmd=1) pid=%llu\n", (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_CHAT_SA_GC2 };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 17:
        case 18:
        case 19:
        case 20:
        case 22: {
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        case 21: {
            u8 buf[0x110];
            memset(buf, 0, sizeof(buf));
            reply_out_buf_or_static(ctx, tls, slot, req, 0, buf, sizeof(buf), 0U, NULL);
            return;
        }
        case 23: {
            u32 z[4] = { 0U, 0U, 0U, 0U };
            dbg("[chat:sa:c2] cmd=23 -> 4 zeros pid=%llu\n", (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 4U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "chat:sa:c2", cmd_id, raw_bytes);
            return;
    }
}

static void handle_chat_sa_gc2(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 2:
        case 4:
        case 6:
            dbg("[chat:sa:gc2] AcquireEvent(cmd=%u) pid=%llu\n", cmd_id, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        case 1:
        case 3:
        case 5: {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0U) memset(ob, 0, bsz);
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "chat:sa:gc2", cmd_id, raw_bytes);
            return;
    }
}

static void handle_chat_a(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, u32 raw_bytes) {
    switch (cmd_id) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6: {
            dbg("[chat:a] OpenChild(cmd=%u raw=%u) pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            PmObj child = { .type = OBJ_CHAT_A_CHILD, .storage_id = (u8)cmd_id };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        case 1462:
        case 1463:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            dbg("[chat:a] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
            return;
    }
}

static void handle_chat_a_child(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                const PmObj *obj, u32 cmd_id, u32 raw_bytes) {
    u32 sid = (u32)obj->storage_id;
    bool open_gc = (sid == 2U && cmd_id == 0U) ||
                   (sid == 3U && cmd_id == 1U) ||
                   (sid == 6U && cmd_id == 10U) ||
                   (sid == 1U && (cmd_id == 61U || cmd_id == 63U || cmd_id == 301U ||
                                  cmd_id == 302U || cmd_id == 305U || cmd_id == 306U));
    if (open_gc) {
        dbg("[chat:a:child(%u)] OpenGC(cmd=%u raw=%u) pid=%llu\n",
            sid, cmd_id, raw_bytes, (unsigned long long)req->pid);
        PmObj gc = { .type = OBJ_CHAT_A_GC, .storage_id = (u8)sid };
        reply_child_obj(ctx, tls, slot, &gc);
        return;
    }
    if (sid == 0U) {
        if (cmd_id == 30U || cmd_id == 100U || cmd_id == 130U) {
            dbg("[chat:a:child(0)] AcquireEvent(cmd=%u) pid=%llu\n",
                cmd_id, (unsigned long long)req->pid);
            reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
            return;
        }
        if (cmd_id == 21U || cmd_id == 101U) {
            size_t bsz = 0;
            void *ob = get_out_buf(req, &bsz);
            if (ob && bsz > 0U) memset(ob, 0, bsz);
            u32 z[2] = { 0U, 0U };
            reply_simple(ctx, tls, slot, 0, 2U, z);
            return;
        }
    }
    dbg("[chat:a:child(%u)] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
        sid, cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
}

static void handle_chat_a_gc(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             const PmObj *obj, u32 cmd_id, u32 raw_bytes) {
    u32 sid = (u32)obj->storage_id;
    if (sid == 1U || sid == 3U) {
        switch (cmd_id) {
            case 2:
            case 4:
            case 6:
                dbg("[chat:a:gc(%u)] AcquireEvent(cmd=%u) pid=%llu\n",
                    sid, cmd_id, (unsigned long long)req->pid);
                reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
                return;
            case 1:
            case 3:
            case 5: {
                size_t bsz = 0;
                void *ob = get_out_buf(req, &bsz);
                if (ob && bsz > 0U) memset(ob, 0, bsz);
                u32 z[2] = { 0U, 0U };
                reply_simple(ctx, tls, slot, 0, 2U, z);
                return;
            }
            default:
                break;
        }
    } else if ((sid == 2U || sid == 6U) && cmd_id == 1U) {
        dbg("[chat:a:gc(%u)] AcquireEvent(cmd=1) pid=%llu\n",
            sid, (unsigned long long)req->pid);
        reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
        return;
    }
    dbg("[chat:a:gc(%u)] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
        sid, cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
}

static void handle_chat_sp(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, u32 raw_bytes) {
    PmObj child = { .type = OBJ_CHAT_A_CHILD, .storage_id = 0U };
    switch (cmd_id) {
        case 1: child.type = OBJ_CHAT_A_CHILD; child.storage_id = 3U; break;
        case 2: child.type = OBJ_CHAT_A_CHILD; child.storage_id = 1U; break;
        case 3: child.type = OBJ_CHAT_SP_C3;   child.storage_id = 3U; break;
        case 4: child.type = OBJ_CHAT_SP_C4;   child.storage_id = 4U; break;
        case 5: child.type = OBJ_CHAT_A_GC;    child.storage_id = 1U; break;
        default:
            dbg("[chat:sp] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
            return;
    }
    dbg("[chat:sp] OpenChild(cmd=%u -> type=%d sid=%u) pid=%llu\n",
        cmd_id, (int)child.type, (u32)child.storage_id, (unsigned long long)req->pid);
    reply_child_obj(ctx, tls, slot, &child);
}

static void handle_chat_sp_child(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                 const PmObj *obj, u32 cmd_id, u32 raw_bytes) {
    if (obj->storage_id == 3U && cmd_id >= 1U && cmd_id <= 6U) {
        dbg("[chat:sp:c3] AcquireEvent(cmd=%u) pid=%llu\n",
            cmd_id, (unsigned long long)req->pid);
        reply_copy_handle(ctx, tls, slot, 0, g_anif_rev);
        return;
    }
    dbg("[chat:sp:c%u] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
        (u32)obj->storage_id, cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
}

static void handle_ldr_cmpt(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            u32 cmd_id, u32 raw_bytes) {
    static Handle s_cmptldr_h = INVALID_HANDLE;
    switch (cmd_id) {
        case 0: /* RegisterCompatibilityLoader(copy_handle) -> void (nx2_cmptldr 0x6fb0) */
            if (req->data.copy_handles && req->meta.num_copy_handles >= 1U) {
                if (s_cmptldr_h != INVALID_HANDLE) svcCloseHandle(s_cmptldr_h);
                s_cmptldr_h = req->data.copy_handles[0];
            }
            dbg("[ldr:cmpt] Register(h=0x%x) pid=%llu\n", s_cmptldr_h, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
        default:
            handle_omm_dep_cmif(ctx, tls, slot, req, "ldr:cmpt", cmd_id, raw_bytes);
            return;
    }
}

/* HLE fatal:u (registered by pm before the real fatal sysmodule boots).
 * Applets (qlaunch/pin) open fatal:u during init and block on GetReport
 * (NX2 TIPC cmd 12, 0x250 static out). The real fatal never answers that
 * request under our HLE backends; applets only need "no pending report". */
static void handle_fatal_u(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id) {
    static u32 s_fatalu_log = 0U;
    if (s_fatalu_log < 16U) {
        s_fatalu_log++;
        dbg("[fatal:u] cmd=%u pid=%llu\n", cmd_id,
            (unsigned long long)slot->root_obj.client_pid);
    }
    switch (cmd_id) {
        case 0: /* RegisterClient */
        case 1: /* GetInfo -> generation u32 */
        case 3: { /* ClearReport */
            u32 zero = 0U;
            reply_simple(ctx, tls, slot, 0, 1U, &zero);
            return;
        }
        case 2:  /* NX1 cmd 2 / NX2 TIPC raw=a: GetReport. TIPC header low
                  * nibble pair: raw>>2 = cmd (c->2, a->2 async). No pending
                  * crash report: real fatal answers NotFound; the REVER
                  * applet library asserts if it gets success instead. */
        case 12:
            reply_simple(ctx, tls, slot, 0xF601U, 0U, NULL);
            return;
        default:
            reply_simple(ctx, tls, slot, 0, 0U, NULL);
            return;
    }
}

static void handle_fatal_spy(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    u32 err = (raw && raw_bytes >= 4U) ? *(const u32 *)(raw + 0) : 0U;
    u32 policy = (raw && raw_bytes >= 8U) ? *(const u32 *)(raw + 4) : 0U;
    u32 mod = err & 0x1FFU;
    u32 desc = (err >> 9) & 0x1FFFU;
    dbg("[fatal:spy] THROW pid=%llu cmd=%u rc=0x%08x (%04u-%04u) policy=%u raw=%u\n",
        (unsigned long long)req->pid, cmd_id, err, 2000U + mod, desc, policy, raw_bytes);
    if (cmd_id == 2U) {
        size_t bsz = 0U;
        const u8 *ib = (const u8 *)get_in_buf(req, &bsz);
        dbg("[fatal:spy] cpu_info bsz=%zu ptr=%p\n", bsz, (const void *)ib);
        if (ib && bsz >= 0x248U) {
            u64 x0 = 0, x1 = 0, lr = 0, sp_v = 0, pc = 0, entry = 0;
            u32 bt_sz = 0;
            memcpy(&x0,    ib + 0x000, 8);
            memcpy(&x1,    ib + 0x008, 8);
            memcpy(&lr,    ib + 0x0F0, 8);
            memcpy(&sp_v,  ib + 0x0F8, 8);
            memcpy(&pc,    ib + 0x100, 8);
            memcpy(&entry, ib + 0x230, 8);
            memcpy(&bt_sz, ib + 0x240, 4);
            dbg("[fatal:spy] pc=0x%llx (+0x%llx) lr=0x%llx (+0x%llx) sp=0x%llx entry=0x%llx x0=0x%llx x1=0x%llx bt_sz=%u\n",
                (unsigned long long)pc, (unsigned long long)(pc - entry),
                (unsigned long long)lr, (unsigned long long)(lr - entry),
                (unsigned long long)sp_v, (unsigned long long)entry,
                (unsigned long long)x0, (unsigned long long)x1, bt_sz);
            if (bt_sz > 8U) bt_sz = 8U;
            for (u32 i = 0U; i < bt_sz; i++) {
                u64 addr = 0;
                memcpy(&addr, ib + 0x130 + i * 8U, 8);
                dbg("[fatal:spy]   bt[%u]=0x%llx (+0x%llx)\n",
                    i, (unsigned long long)addr, (unsigned long long)(addr - entry));
            }
        }
    }
    reply_simple(ctx, tls, slot, 0, 0U, NULL);
}

static void dispatch_object(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            PmObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    heartbeat_signal();
    switch (obj->type) {
        case OBJ_PM_BM:    handle_pm_bm(ctx, tls, slot, cmd_id); break;
        case OBJ_PM_INFO:  handle_pm_info(ctx, tls, slot, cmd_id, raw, raw_bytes); break;
        case OBJ_PM_SHELL: handle_pm_shell(ctx, tls, slot, cmd_id, raw, raw_bytes); break;
        case OBJ_PM_DMNT:  handle_pm_dmnt(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_LDR_SHEL: handle_ldr_shel(ctx, tls, slot, cmd_id); break;
        case OBJ_LDR_PM:   handle_ldr_pm(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_NCM:      handle_ncm(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_NCM_CS:   handle_ncm_cs(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_NCM_DB:   handle_ncm_db(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_LR:       handle_lr(ctx, tls, slot, cmd_id, raw, raw_bytes); break;
        case OBJ_LR_LOC:   handle_lr_loc(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_LR_REG:   handle_lr_reg(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_LR_AOC:   reply_simple(ctx, tls, slot, 0, 0U, NULL); break;
        case OBJ_GPIO:     handle_gpio(ctx, tls, slot, cmd_id, raw, raw_bytes); break;
        case OBJ_GPIO_PAD: handle_gpio_pad(ctx, tls, slot, cmd_id); break;
        case OBJ_ANIF_CREATOR: handle_anif_creator(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_ANIF_DRV:     handle_anif_drv(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_ANIF_IF:      handle_anif_if(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_WLAN_ROOT:    handle_wlan_root(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_WLAN_GEN:     handle_wlan_gen(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_BTSYS_ACC:    handle_btsys_acc(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_BTSYS_SRV:    handle_btsys_srv(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_HID_SYS:        handle_hid_sys(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_HID:            handle_hid(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_HID_APPLET_RES: handle_hid_applet_res(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_HID_VIB_LIST:   handle_hid_vib_list(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_VI2_M2:         handle_omm_dep_cmif(ctx, tls, slot, req, "vi2:m2", cmd_id, raw_bytes); break;
        case OBJ_VI2_M1:         handle_omm_dep_cmif(ctx, tls, slot, req, "vi2:m1", cmd_id, raw_bytes); break;
        case OBJ_VI2_DISP:       handle_omm_dep_cmif(ctx, tls, slot, req, "vi2:disp", cmd_id, raw_bytes); break;
        case OBJ_DISP_OMM:       handle_disp_omm(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_DISP_OMM_SESS:  handle_disp_omm_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_APM_SYS:        handle_apm_sys(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_BPC:            handle_bpc(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_LBL:            handle_lbl(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_TC:             handle_tc(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDCTL:         handle_audctl(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_APPLET_AE:        handle_applet_ae(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_APPLET_OE:        handle_applet_oe(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_APPLET_PROXY:     handle_applet_proxy(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_APPLET_ACC:       handle_applet_acc(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_CS_GETTER:    handle_cs_getter(ctx, tls, slot, obj, req, cmd_id, raw, raw_bytes); break;
        case OBJ_SELF_CTRL:    handle_self_ctrl(ctx, tls, slot, obj, req, cmd_id, raw, raw_bytes); break;
        case OBJ_WIN_CTRL:     handle_win_ctrl(ctx, tls, slot, obj, req, cmd_id, raw, raw_bytes); break;
        case OBJ_SELF_ACC:     handle_self_acc(ctx, tls, slot, obj, req, cmd_id, raw, raw_bytes); break;
        case OBJ_STORAGE:      handle_storage(ctx, tls, slot, obj, req, cmd_id, raw, raw_bytes); break;
        case OBJ_AUDIO_CTRL: case OBJ_DISP_CTRL: case OBJ_PROC_WIND: case OBJ_LIB_CREATOR:
        case OBJ_APPLET_CFUNC: case OBJ_HOME_MENU_FN: case OBJ_GLOBAL_STATE:
        case OBJ_SPC_FUNC: case OBJ_ALT_FUNC: case OBJ_GENERIC:
            handle_stub_obj(ctx, tls, slot, obj, req, cmd_id, raw, raw_bytes); break;
        case OBJ_CEC_MGR:        handle_cec_mgr(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CEC_SESS:       handle_cec_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_DP2HDMI:        handle_dp2hdmi(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_HDCP:           handle_hdcp(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_USB_DOCK:       handle_usb_dock(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_USB_DOCK_SESS:  handle_usb_dock_sess(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_USB_HS:         handle_usb_hs(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_USB_HS_SESS:    handle_usb_hs_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_USB_OBSV:       handle_usb_obsv(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_USB_OBSV_SESS:  handle_usb_obsv_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_APM_AM:         handle_omm_dep_cmif(ctx, tls, slot, req, "apm:am", cmd_id, raw_bytes); break;
        case OBJ_AUD_A:          handle_aud_a(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUD_D:          handle_aud_d(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CAM_M:          handle_cam_m(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_HIDC_S:         handle_hidc_s(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_IRS_SYS:        handle_irs_sys(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_NVDRV_S:        handle_nvdrv_s(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_NVGEM_C:        handle_nvgem_c(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_NVGEM_CD:       handle_nvgem_cd(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CLKRST:         handle_clkrst(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_PCIE_LOG:       handle_pcie_log(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_PSM:            handle_psm(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDDMG_U:       handle_auddmg_u(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDDMG_SESS:    handle_auddmg_sess(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_AUDSMX_U:       handle_audsmx_u(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDSMX_SESS:    handle_audsmx_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDSMX_STREAM:  handle_audsmx_stream(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_LDR_CMPT:       handle_ldr_cmpt(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_DISP_S:         handle_disp_s(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_DISP_S_SESS:    handle_disp_s_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUD_U:          handle_aud_u(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDREN_MGR:     handle_audren_mgr(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_AUDREN_SESS:    handle_audren_sess(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_AUDDEV:         handle_auddev(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_AUDOUT_MGR:     handle_audout_mgr(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_AUDOUT_SESS:    handle_audout_sess(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_CAM_S:          handle_cam_s(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CAM_S_SESS:     handle_cam_s_sess(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_GSV_CAMERA:     handle_gsv_camera(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_A:         handle_chat_a(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_A_CHILD:   handle_chat_a_child(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_CHAT_A_GC:      handle_chat_a_gc(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SA:        handle_chat_sa(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SA_C1:     handle_chat_sa_c1(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SA_GC1:    handle_chat_sa_gc1(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SA_C2:     handle_chat_sa_c2(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SA_GC2:    handle_chat_sa_gc2(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SP:        handle_chat_sp(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SP_C3:     handle_chat_sp_child(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_CHAT_SP_C4:     handle_chat_sp_child(ctx, tls, slot, req, obj, cmd_id, raw_bytes); break;
        case OBJ_STPL_SYS:       handle_omm_dep_cmif(ctx, tls, slot, req, "stpl:sys", cmd_id, raw_bytes); break;
        case OBJ_NVDRV_A:        handle_nvdrv_s(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_HID_SYS_1100:   handle_hid_sys_1100(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_FATAL_SPY:      handle_fatal_spy(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_FATAL_U:        handle_fatal_u(ctx, tls, slot, cmd_id); break;
        default:
            dbg("[%s] UNHANDLED CMIF obj=%d cmd=%u raw_bytes=%u pid=%llu\n",
                ctx->label, obj->type, cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0U, NULL);
            break;
    }
}

static ObjType port_kind_to_obj(int kind) {
    switch (kind) {
        case PORT_PM_BM:    return OBJ_PM_BM;
        case PORT_PM_INFO:  return OBJ_PM_INFO;
        case PORT_PM_SHELL: return OBJ_PM_SHELL;
        case PORT_PM_DMNT:  return OBJ_PM_DMNT;
        case PORT_LDR_SHEL: return OBJ_LDR_SHEL;
        case PORT_LDR_PM:   return OBJ_LDR_PM;
        case PORT_NCM:      return OBJ_NCM;
        case PORT_LR:       return OBJ_LR;
        case PORT_GPIO:     return OBJ_GPIO;
        case PORT_ETH_ND:
        case PORT_WLAN_ND:  return OBJ_ANIF_CREATOR;
        case PORT_WLAN:     return OBJ_WLAN_ROOT;
        case PORT_BT_SYS:   return OBJ_BTSYS_ACC;
        case PORT_HID_SYS:  return OBJ_HID_SYS;
        case PORT_GSV_S4:   return OBJ_GSV_S4;
        case PORT_HID:      return OBJ_HID;
        case PORT_GSV_S3:   return OBJ_GSV_S4;
        case PORT_VI2_M2:   return OBJ_VI2_M2;
        case PORT_VI2_M1:   return OBJ_VI2_M1;
        case PORT_DISP_OMM: return OBJ_DISP_OMM;
        case PORT_APM_SYS:  return OBJ_APM_SYS;
        case PORT_BPC:      return OBJ_BPC;
        case PORT_LBL:      return OBJ_LBL;
        case PORT_TC:       return OBJ_TC;
        case PORT_AUDCTL:   return OBJ_AUDCTL;
        case PORT_CEC_MGR:  return OBJ_CEC_MGR;
        case PORT_DP2HDMI:  return OBJ_DP2HDMI;
        case PORT_HDCP:     return OBJ_HDCP;
        case PORT_USB_DOCK: return OBJ_USB_DOCK;
        case PORT_USB_HS:   return OBJ_USB_HS;
        case PORT_USB_OBSV: return OBJ_USB_OBSV;
        case PORT_APM_AM:   return OBJ_APM_AM;
        case PORT_AUD_A:    return OBJ_AUD_A;
        case PORT_AUD_D:    return OBJ_AUD_D;
        case PORT_CAM_M:    return OBJ_CAM_M;
        case PORT_HIDC_S:   return OBJ_HIDC_S;
        case PORT_IRS_SYS:  return OBJ_IRS_SYS;
        case PORT_NVDRV_S:  return OBJ_NVDRV_S;
        case PORT_NVGEM_C:  return OBJ_NVGEM_C;
        case PORT_NVGEM_CD: return OBJ_NVGEM_CD;
        case PORT_CLKRST:   return OBJ_CLKRST;
        case PORT_PCIE_LOG: return OBJ_PCIE_LOG;
        case PORT_PSM:      return OBJ_PSM;
        case PORT_AUDDMG_U: return OBJ_AUDDMG_U;
        case PORT_AUDSMX_U: return OBJ_AUDSMX_U;
        case PORT_LDR_CMPT: return OBJ_LDR_CMPT;
        case PORT_DISP_S:   return OBJ_DISP_S;
        case PORT_AUD_U:    return OBJ_AUD_U;
        case PORT_CAM_S:    return OBJ_CAM_S;
        case PORT_CHAT_A:   return OBJ_CHAT_A;
        case PORT_CHAT_SA:  return OBJ_CHAT_SA;
        case PORT_CHAT_SP:  return OBJ_CHAT_SP;
        case PORT_STPL_SYS: return OBJ_STPL_SYS;
        case PORT_NVDRV_A:  return OBJ_NVDRV_A;
        case PORT_GSV_GPU:  return OBJ_GSV_GPU;
        case PORT_FATAL_SPY: return OBJ_FATAL_SPY;
        case PORT_FATAL_U:   return OBJ_FATAL_U;
        case PORT_APPLET_AE: return OBJ_APPLET_AE;
        case PORT_APPLET_OE: return OBJ_APPLET_OE;
        default:            return OBJ_NONE;
    }
}

static void run_server_loop(ServerCtx *ctx) {
    Handle reply_target = INVALID_HANDLE;
    while (true) {
        void *tls = armGetTls();
        if (reply_target == INVALID_HANDLE) {
            install_recv_list_only(ctx, tls);
        }

        Handle handles[MAX_HANDLES];
        for (s32 i = 0; i < ctx->slot_count; i++) {
            handles[i] = ctx->slots[i].handle;
        }

        s32 idx = -1;
        Result rc = svcReplyAndReceive(&idx, handles, ctx->slot_count, reply_target, 30000000ULL);
        reply_target = INVALID_HANDLE;

        if (rc == MAKERESULT(1, 123)) { /* SessionClosed */
            if (idx >= 0 && idx < ctx->slot_count && ctx->slots[idx].kind == KIND_SESSION) {
                remove_slot(ctx, idx);
            }
            continue;
        }
        if (R_FAILED(rc) || idx < 0 || idx >= ctx->slot_count) {
            /* 30ms poll timeout: re-arm applet events (sleep-lock etc.) so
             * one-shot events never strand a second waiter thread. */
            heartbeat_signal();
            if (rc != 0xEA01U) { /* 0xEA01 = timed wait, expected */
                dbg("[%s] svcReplyAndReceive rc=0x%x slots=%d idx=%d\n",
                    ctx->label, rc, ctx->slot_count, idx);
            }
            reply_target = INVALID_HANDLE; /* stale/closed target must not poison the loop */
            continue;
        }

        SessionSlot *slot = &ctx->slots[idx];
        if (slot->kind != KIND_SESSION) {
            Handle sess = INVALID_HANDLE;
            Result arc = svcAcceptSession(&sess, slot->handle);
            if (R_SUCCEEDED(arc)) {
                dbg("[%s] accept port kind=%d -> sess=0x%x\n", ctx->label, slot->kind, (unsigned)sess);
                PmObj root = {
                    .type = port_kind_to_obj(slot->kind),
                    .storage_id = (slot->kind == PORT_WLAN_ND) ? 1U : 0U,
                };
                add_slot(ctx, sess, KIND_SESSION, &root, NULL);
            } else {
                dbg("[%s] accept kind=%d rc=0x%x\n", ctx->label, slot->kind, arc);
            }
            continue;
        }

        HipcParsedRequest req = hipcParseRequest(tls);
        u32 type = req.meta.type;

        if (type == 2U) { /* Close */
            memset(tls, 0, 0x40);
            HipcRequest r = hipcMakeRequestInline(tls, .type = 0, .num_data_words = 0, .num_recv_statics = 2);
            r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
            r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
            reply_target = slot->handle;
            continue;
        }

        if (type == 15U) { /* TIPC Close -> SessionClosed (0xf601) */
            remove_slot(ctx, idx);
            continue;
        }

        if (type == 5U || type == 7U) { /* Control / ControlWithContext */
            CmifInHeader *sfci = req.data.data_words
                ? (CmifInHeader *)cmifGetAlignedDataStart(req.data.data_words, tls)
                : NULL;
            u32 ctrl_cmd = (sfci && sfci->magic == CMIF_IN_HEADER_MAGIC) ? sfci->command_id : 0xFFFFFFFFU;
            const u8 *cargs = sfci ? (const u8 *)(sfci + 1) : NULL;

            if (ctrl_cmd == 0U) { /* ConvertCurrentObjectToDomain */
                if (!slot->dom) slot->dom = alloc_domain(ctx, &slot->root_obj);
                if (slot->dom) {
                    u32 oid = 1U;
                    build_cmif_reply_full(ctx, tls, false, 0, INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, 1U, &oid);
                } else {
                    build_cmif_reply_full(ctx, tls, false, MAKERESULT(15, 300), INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, 0U, NULL);
                }
            } else if (ctrl_cmd == 1U) { /* CopyFromCurrentDomain */
                u32 oid = cargs ? *(const u32 *)cargs : 0U;
                PmObj target = (slot->dom && oid < MAX_DOM_OBJS)
                    ? slot->dom->objs[oid]
                    : (PmObj){ .type = OBJ_NONE };
                Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
                Result rcc = (target.type != OBJ_NONE) ? svcCreateSession(&nsrv, &ncli, 0U, 0ULL) : MAKERESULT(10, 200);
                if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &target, NULL) >= 0) {
                    build_cmif_reply_full(ctx, tls, false, 0, INVALID_HANDLE, ncli, 0U, NULL, 0U, 0U, NULL);
                } else {
                    if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                    build_cmif_reply_full(ctx, tls, false, R_FAILED(rcc) ? rcc : MAKERESULT(15, 300),
                                          INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, 0U, NULL);
                }
            } else if (ctrl_cmd == 2U || ctrl_cmd == 4U) { /* CloneCurrentObject / Ex */
                Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
                Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
                if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, KIND_SESSION, &slot->root_obj, slot->dom) >= 0) {
                    build_cmif_reply_full(ctx, tls, false, 0, INVALID_HANDLE, ncli, 0U, NULL, 0U, 0U, NULL);
                } else {
                    if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                    build_cmif_reply_full(ctx, tls, false, R_FAILED(rcc) ? rcc : MAKERESULT(15, 300),
                                          INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, 0U, NULL);
                }
            } else if (ctrl_cmd == 3U) { /* QueryPointerBufferSize */
                u32 sz = (slot->root_obj.type == OBJ_NVDRV_A || slot->root_obj.type == OBJ_NVDRV_S)
                    ? 0U : RECV_STATIC_SZ;
                build_cmif_reply_full(ctx, tls, false, 0, INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, 1U, &sz);
            } else {
                build_cmif_reply_full(ctx, tls, false, 0, INVALID_HANDLE, INVALID_HANDLE, 0U, NULL, 0U, 0U, NULL);
            }
            reply_target = slot->handle;
            continue;
        }

        if ((type == 4U || type == 6U) && req.data.data_words) {
            if (slot->dom != NULL) {
                CmifDomainInHeader *dom = (CmifDomainInHeader *)cmifGetAlignedDataStart(req.data.data_words, tls);
                u32 oid = dom->object_id;
                if (dom->type == CmifDomainRequestType_Close) {
                    if (oid >= 2 && oid < MAX_DOM_OBJS) {
                        memset(&slot->dom->objs[oid], 0, sizeof(slot->dom->objs[oid]));
                    }
                    reply_simple(ctx, tls, slot, 0, 0U, NULL);
                } else {
                    CmifInHeader *sfci = (CmifInHeader *)(dom + 1);
                    u32 cmd_id = (sfci->magic == CMIF_IN_HEADER_MAGIC) ? sfci->command_id : 0xFFFFFFFFU;
                    const u8 *raw = (const u8 *)(sfci + 1);
                    uintptr_t end_p = (uintptr_t)(req.data.data_words + req.meta.num_data_words);
                    u32 raw_bytes = ((uintptr_t)raw < end_p) ? (u32)(end_p - (uintptr_t)raw) : 0U;
                    PmObj *obj = (oid < MAX_DOM_OBJS) ? &slot->dom->objs[oid] : NULL;
                    if (!obj || obj->type == OBJ_NONE) {
                        reply_simple(ctx, tls, slot, MAKERESULT(10, 200), 0U, NULL);
                    } else {
                        dispatch_object(ctx, tls, slot, &req, obj, cmd_id, raw, raw_bytes);
                    }
                }
            } else {
                CmifInHeader *sfci = (CmifInHeader *)cmifGetAlignedDataStart(req.data.data_words, tls);
                u32 cmd_id = (sfci->magic == CMIF_IN_HEADER_MAGIC) ? sfci->command_id : 0xFFFFFFFFU;
                const u8 *raw = (const u8 *)(sfci + 1);
                uintptr_t end_p = (uintptr_t)(req.data.data_words + req.meta.num_data_words);
                u32 raw_bytes = ((uintptr_t)raw < end_p) ? (u32)(end_p - (uintptr_t)raw) : 0U;
                dispatch_object(ctx, tls, slot, &req, &slot->root_obj, cmd_id, raw, raw_bytes);
            }
            reply_target = slot->handle;
            continue;
        }

        if (type >= 16U) { /* TIPC request */
            Handle saved_copy[16];
            Handle saved_move[16];
            u32 n_copy = (req.data.copy_handles && req.meta.num_copy_handles <= 16U) ? req.meta.num_copy_handles : 0U;
            u32 n_move = (req.data.move_handles && req.meta.num_move_handles <= 16U) ? req.meta.num_move_handles : 0U;
            for (u32 i = 0; i < n_copy; i++) saved_copy[i] = req.data.copy_handles[i];
            for (u32 i = 0; i < n_move; i++) saved_move[i] = req.data.move_handles[i];

            if (slot->root_obj.type == OBJ_GSV_S4) {
                handle_gsv_s4_tipc(ctx, tls, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_S4_SESS) {
                handle_gsv_s4_sess_tipc(ctx, tls, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_S4_SUB) {
                handle_gsv_s4_sub_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_S4_CHAN) {
                handle_gsv_s4_chan_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_VI2_M2) {
                handle_vi2_root_tipc(ctx, tls, &req, type, "vi2:m2");
            } else if (slot->root_obj.type == OBJ_VI2_M1) {
                handle_vi2_root_tipc(ctx, tls, &req, type, "vi2:m1");
            } else if (slot->root_obj.type == OBJ_VI2_DISP) {
                handle_vi2_disp_tipc(ctx, tls, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_GPU) {
                handle_gsv_gpu_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_200) {
                handle_gsv_200_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_141) {
                handle_gsv_141_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_SYNC) {
                handle_gsv_sync_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_CAMERA) {
                handle_gsv_camera_tipc(ctx, tls, slot, &req, type);
            } else if (slot->root_obj.type == OBJ_GSV_CHAT) {
                handle_gsv_chat_tipc(ctx, tls, slot, &req, type);
            } else {
                dbg("[%s] UNHANDLED TIPC type=0x%x obj=%d words=%u pid=%llu\n",
                    ctx->label, type, slot->root_obj.type,
                    req.meta.num_data_words, (unsigned long long)req.pid);
                build_tipc_reply(ctx, tls, type, MAKERESULT(10, 1), INVALID_HANDLE, 0U, NULL);
            }
            for (u32 i = 0; i < n_copy; i++) {
                if (saved_copy[i] != INVALID_HANDLE) svcCloseHandle(saved_copy[i]);
            }
            for (u32 i = 0; i < n_move; i++) {
                if (saved_move[i] != INVALID_HANDLE) svcCloseHandle(saved_move[i]);
            }
            reply_target = slot->handle;
            continue;
        }

        dbg("[%s] UNHANDLED msg type=%u obj=%d ndw=%u ns=%u nc=%u nm=%u w0=0x%x w1=0x%x w2=0x%x w3=0x%x w4=0x%x w5=0x%x\n",
            ctx->label, type, slot->root_obj.type,
            req.meta.num_data_words, req.meta.num_send_statics, req.meta.num_copy_handles, req.meta.num_move_handles,
            req.data.data_words ? req.data.data_words[0] : 0U,
            req.data.data_words && req.meta.num_data_words > 0 ? req.data.data_words[1] : 0U,
            req.data.data_words && req.meta.num_data_words > 1 ? req.data.data_words[2] : 0U,
            req.data.data_words && req.meta.num_data_words > 2 ? req.data.data_words[3] : 0U,
            req.data.data_words && req.meta.num_data_words > 3 ? req.data.data_words[4] : 0U,
            req.data.data_words && req.meta.num_data_words > 4 ? req.data.data_words[5] : 0U);
        {
            const u64 *w = (const u64 *)((u8 *)tls + 0x40);
            dbg("[%s] UNH idx=%d kind=%d hnd=0x%x tls=%016lx %016lx %016lx %016lx\n",
                ctx->label, idx, slot->kind, (unsigned)slot->handle,
                w[0], w[1], w[2], w[3]);
        }
        if (slot->root_obj.type == OBJ_NONE) {
            /* Degenerate session (no object bound): drop it instead of replying,
             * otherwise a dead client livelocks the loop with stale reply targets. */
            remove_slot(ctx, idx);
            continue;
        }
        reply_simple(ctx, tls, slot, MAKERESULT(10, 1), 0U, NULL);
        reply_target = slot->handle;
    }
}

static void ncm_server_thread(void *arg) {
    (void)arg;
    dbg("[ncm_nx2] server thread ready (ncm + lr + gpio + eth:nd + wlan:nd + wlan + bt:sys + hid:sys + gsv:s4 + hid)\n");
    run_server_loop(&g_ncm_ctx);
}

static void vi_server_thread(void *arg) {
    (void)arg;
    dbg("[vi_nx2] server thread ready (gsv:s3 + vi2:m2/m1 + disp:omm + apm:sys + bpc + lbl + tc + audctl + cec-mgr + dp2hdmi + hdcp + usb:*)\n");
    run_server_loop(&g_vi_ctx);
}

static void am_server_thread(void *arg) {
    (void)arg;
    dbg("[am_nx2] server thread ready (apm:am + aud:a/d + cam:m + hidc:s + irs:sys + nvdrv:s + nvgem:c/cd + wave5c)\n");
    run_server_loop(&g_am_ctx);
}

static void app_server_thread(void *arg) {
    (void)arg;
    dbg("[app_nx2] server thread ready (disp:s + aud:u + cam:s + chat:* + stpl:sys + nvdrv:a)\n");
    run_server_loop(&g_app_ctx);
}

static void gpu_server_thread(void *arg) {
    (void)arg;
    dbg("[gpu_nx2] server thread ready (gsv:gpu + gsv:200 + gsv:141 + nvdrv:a children)\n");
    run_server_loop(&g_gpu_ctx);
}

static Handle g_gsv_gpu_cli[4] = { INVALID_HANDLE, INVALID_HANDLE, INVALID_HANDLE, INVALID_HANDLE };
static Handle g_gsv_keepalive[6] = { INVALID_HANDLE, INVALID_HANDLE, INVALID_HANDLE, INVALID_HANDLE, INVALID_HANDLE, INVALID_HANDLE };

static Result gsv_sv_open_pool(Handle sv_h, u32 pool_id, Handle *out_child, Handle *out_ev) {
    void *tls = armGetTls();
    memset(tls, 0, 0x40);
    HipcRequest r = hipcMakeRequestInline(tls, .type = 0x11, .num_data_words = 1);
    r.data_words[0] = pool_id;
    Result rc = svcSendSyncRequest(sv_h);
    if (R_FAILED(rc)) return rc;
    HipcResponse resp = hipcParseResponse(tls);
    if (resp.num_move_handles < 2U || resp.num_data_words < 1U) {
        return MAKERESULT(243, 2);
    }
    *out_child = resp.move_handles[0];
    *out_ev    = resp.move_handles[1];
    return (Result)resp.data_words[0];
}

static Result gsv_sv_register_session(Handle child_h, Handle gpu_cli_h, u32 client_class, u64 *out_token) {
    void *tls = armGetTls();
    memset(tls, 0, 0x40);
    HipcRequest r = hipcMakeRequestInline(tls, .type = 0x11, .num_data_words = 1, .num_copy_handles = 1);
    r.copy_handles[0] = gpu_cli_h;
    r.data_words[0] = client_class;
    Result rc = svcSendSyncRequest(child_h);
    if (R_FAILED(rc)) return rc;
    HipcResponse resp = hipcParseResponse(tls);
    if (resp.num_data_words < 1U) return MAKERESULT(243, 3);
    if (out_token && resp.num_data_words >= 3U) {
        memcpy(out_token, &resp.data_words[1], sizeof(u64));
    }
    return (Result)resp.data_words[0];
}

static void gsv_reg_thread(void *arg) {
    (void)arg;
    Handle h1 = INVALID_HANDLE, h2 = INVALID_HANDLE;
    /* Poll for gsv:sv on a private sm: session before requesting it.
       Requesting it early makes sm DEFER the reply; this thread then
       blocks holding libnx's process-wide sm mutex, starving every
       other smGetService (pm:shell try_dyn included) while the loader
       waits on pm:shell to boot the module that would register
       gsv:sv = deadlock. A dedicated session avoids the mutex. */
    {
        Handle smh = INVALID_HANDLE;
        if (R_SUCCEEDED(svcConnectToNamedPort(&smh, "sm:"))) {
            Service sms;
            serviceCreate(&sms, smh);
            u64 gsv_name = smServiceNameToU64(smEncodeName("gsv:sv"));
            for (int i = 0; i < 2400; i++) {
                u32 found = 0;
                Result rq = serviceDispatchInOut(&sms, 65000, gsv_name, found);
                if (R_SUCCEEDED(rq) && found) break;
                svcSleepThread(500000000ULL);
            }
            serviceClose(&sms);
        }
    }
    SmServiceName sv_name = smEncodeName("gsv:sv");
    /* smGetServiceOriginal avoids libnx serviceCreate's CMIF QueryPointerBufferSize (which kills TIPC servers) */
    Result rc1 = smGetServiceOriginal(&h1, sv_name);
    Result rc2 = R_SUCCEEDED(rc1) ? smGetServiceOriginal(&h2, sv_name) : rc1;
    if (R_FAILED(rc1) || R_FAILED(rc2)) {
        dbg("[pm_nx2] gsv:sv GetServiceOriginal failed: rc1=0x%x rc2=0x%x\n", rc1, rc2);
        return;
    }
    Handle c1 = INVALID_HANDLE, ev1 = INVALID_HANDLE;
    Handle c2 = INVALID_HANDLE, ev2 = INVALID_HANDLE;
    Result ro1 = gsv_sv_open_pool(h1, 1U, &c1, &ev1); /* pool 1 -> class 1 (SystemApplet) */
    Result ro2 = gsv_sv_open_pool(h2, 3U, &c2, &ev2); /* pool 3 -> class 2 (LibraryApplet/Overlay) */
    u64 tok0 = 0, tok1 = 0, tok2 = 0, tok3 = 0;
    Result rr0 = R_SUCCEEDED(ro1) ? gsv_sv_register_session(c1, g_gsv_gpu_cli[0], 1U, &tok0) : ro1;
    Result rr1 = R_SUCCEEDED(ro2) ? gsv_sv_register_session(c2, g_gsv_gpu_cli[1], 2U, &tok1) : ro2;
    Result rr2 = R_SUCCEEDED(ro2) ? gsv_sv_register_session(c2, g_gsv_gpu_cli[2], 2U, &tok2) : ro2;
    Result rr3 = R_SUCCEEDED(ro2) ? gsv_sv_register_session(c2, g_gsv_gpu_cli[3], 2U, &tok3) : ro2;
    /* Keep gsv:sv sessions + child sessions + events alive so gsvm preserves both pools */
    g_gsv_keepalive[0] = h1;
    g_gsv_keepalive[1] = c1;
    g_gsv_keepalive[2] = ev1;
    g_gsv_keepalive[3] = h2;
    g_gsv_keepalive[4] = c2;
    g_gsv_keepalive[5] = ev2;
    dbg("[pm_nx2] gsv:sv registered pool1(rc=0x%x reg=0x%x tok=%llu) pool3(rc=0x%x reg=0x%x/0x%x/0x%x)\n",
        ro1, rr0, (unsigned long long)tok0, ro2, rr1, rr2, rr3);
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    svcSleepThread(50000000ULL);
    hosversionSet(MAKEHOSVERSION(23, 0, 1));
    mutexInit(&g_state_mtx);
    mutexInit(&g_hid_mtx);
    mutexInit(&g_s4_chan_mtx);
    gsv_s4_chan_ensure_init();

    if (R_FAILED(svcCreateEvent(&g_proc_wev, &g_proc_rev)) ||
        R_FAILED(svcCreateEvent(&g_boot_fin_wev, &g_boot_fin_rev)) ||
        R_FAILED(svcCreateEvent(&g_anif_wev, &g_anif_rev))) {
        dbg("[pm_nx2] svcCreateEvent failed\n");
        return 1;
    }

    Result rc_shm = svcCreateSharedMemory(&g_hid_shmem, 0x40000, Perm_Rw, Perm_R);
    if (R_FAILED(rc_shm)) {
        dbg("[pm_nx2] svcCreateSharedMemory(hid) failed: 0x%x\n", rc_shm);
        return 1;
    }
    virtmemLock();
    void *hid_va = virtmemFindAslr(0x40000, 0x1000);
    virtmemUnlock();
    if (hid_va && R_SUCCEEDED(svcMapSharedMemory(g_hid_shmem, hid_va, 0x40000, Perm_Rw))) {
        g_hid_shm = (HidSharedMemory *)hid_va;
        memset(g_hid_shm, 0, 0x40000);
        volatile u32 *npad_cond = (volatile u32 *)((u8 *)g_hid_shm + 0x3E200U);
        npad_cond[0] = 0U; /* _00 */
        npad_cond[1] = 1U; /* is_initialized */
        npad_cond[2] = 1U; /* hold_type = NpadJoyHoldType::Horizontal */
        npad_cond[3] = 1U; /* is_valid */
        __asm__ volatile("dmb ishst" ::: "memory");
        hid_write_npad_state(0ULL, 0, 0);
        dbg("[pm_nx2] HidSharedMemory mapped va=%p (Handheld+No1+npad_cond ready)\n", hid_va);
    }

    Result rc_sm = smInitialize();
    if (R_FAILED(rc_sm)) {
        dbg("[pm_nx2] smInitialize failed: 0x%x\n", rc_sm);
        return 1;
    }

    Handle p_bm = INVALID_HANDLE, p_info = INVALID_HANDLE, p_shell = INVALID_HANDLE;
    Handle p_dmnt = INVALID_HANDLE, p_ldrs = INVALID_HANDLE, p_ldrp = INVALID_HANDLE;
    Handle p_ncm = INVALID_HANDLE, p_lr = INVALID_HANDLE, p_gpio = INVALID_HANDLE;
    Handle p_eth = INVALID_HANDLE, p_wlan_nd = INVALID_HANDLE, p_wlan = INVALID_HANDLE;
    Handle p_btsys = INVALID_HANDLE, p_hidsys = INVALID_HANDLE, p_gsv4 = INVALID_HANDLE;
    Handle p_hid = INVALID_HANDLE;

    Result r0  = smRegisterService(&p_bm,      smEncodeName("pm:bm"),    false, 8);
    Result r1  = smRegisterService(&p_info,    smEncodeName("pm:info"),  false, 8);
    Result r2  = smRegisterService(&p_shell,   smEncodeName("pm:shell"), false, 16);
    Result r3  = smRegisterService(&p_dmnt,    smEncodeName("pm:dmnt"),  false, 8);
    Result r4  = smRegisterService(&p_ldrs,    smEncodeName("ldr:shel"), false, 8);
    Result r5  = smRegisterService(&p_ldrp,    smEncodeName("ldr:pm"),   false, 8);
    Result r6  = smRegisterService(&p_ncm,     smEncodeName("ncm"),      false, 16);
    Result r7  = smRegisterService(&p_lr,      smEncodeName("lr"),       false, 16);
    Result r8  = smRegisterService(&p_gpio,    smEncodeName("gpio"),     false, 16);
    Result r9  = smRegisterService(&p_eth,     smEncodeName("eth:nd"),   false, 8);
    Result r10 = smRegisterService(&p_wlan_nd, smEncodeName("wlan:nd"),  false, 8);
    Result r11 = smRegisterService(&p_wlan,    smEncodeName("wlan"),     false, 8);
    Result r12 = smRegisterService(&p_btsys,   smEncodeName("bt:sys"),   false, 8);
    Result r13 = smRegisterService(&p_hidsys,  smEncodeName("hid:sys"),  false, 8);
    Result r14 = smRegisterService(&p_gsv4,    smEncodeName("gsv:s4"),   false, 8);
    Result r15 = smRegisterService(&p_hid,     smEncodeName("hid"),      false, 16);
    if (R_FAILED(r0) || R_FAILED(r1) || R_FAILED(r2) || R_FAILED(r3) ||
        R_FAILED(r4) || R_FAILED(r5) || R_FAILED(r6) || R_FAILED(r7) ||
        R_FAILED(r8) || R_FAILED(r9) || R_FAILED(r10) || R_FAILED(r11) || R_FAILED(r12) || R_FAILED(r13) ||
        R_FAILED(r14) || R_FAILED(r15)) {
        dbg("[pm_nx2] smRegisterService failed: %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x\n",
            r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12, r13, r14, r15);
        return 1;
    }

    add_slot(&g_pm_ctx, p_bm,    PORT_PM_BM,    NULL, NULL);
    add_slot(&g_pm_ctx, p_info,  PORT_PM_INFO,  NULL, NULL);
    add_slot(&g_pm_ctx, p_shell, PORT_PM_SHELL, NULL, NULL);
    add_slot(&g_pm_ctx, p_dmnt,  PORT_PM_DMNT,  NULL, NULL);
    add_slot(&g_pm_ctx, p_ldrs,  PORT_LDR_SHEL, NULL, NULL);
    add_slot(&g_pm_ctx, p_ldrp,  PORT_LDR_PM,   NULL, NULL);

    add_slot(&g_ncm_ctx, p_ncm,     PORT_NCM,     NULL, NULL);
    add_slot(&g_ncm_ctx, p_lr,      PORT_LR,      NULL, NULL);
    add_slot(&g_ncm_ctx, p_gpio,    PORT_GPIO,    NULL, NULL);
    add_slot(&g_ncm_ctx, p_eth,     PORT_ETH_ND,  NULL, NULL);
    add_slot(&g_ncm_ctx, p_wlan_nd, PORT_WLAN_ND, NULL, NULL);
    add_slot(&g_ncm_ctx, p_wlan,    PORT_WLAN,    NULL, NULL);
    add_slot(&g_app_ctx, p_btsys,   PORT_BT_SYS,  NULL, NULL);
    add_slot(&g_app_ctx, p_hidsys,  PORT_HID_SYS, NULL, NULL);
    add_slot(&g_ncm_ctx, p_gsv4,    PORT_GSV_S4,  NULL, NULL);
    add_slot(&g_app_ctx, p_hid,     PORT_HID,     NULL, NULL);

    Handle p_gsv3 = INVALID_HANDLE, p_vi2m2 = INVALID_HANDLE, p_vi2m1 = INVALID_HANDLE;
    Handle p_dispomm = INVALID_HANDLE, p_apmsys = INVALID_HANDLE, p_bpc = INVALID_HANDLE;
    Handle p_lbl = INVALID_HANDLE, p_tc = INVALID_HANDLE, p_audctl = INVALID_HANDLE;
    Handle p_cecmgr = INVALID_HANDLE, p_dp2hdmi = INVALID_HANDLE, p_hdcp = INVALID_HANDLE;
    Handle p_usbdock = INVALID_HANDLE, p_usbhs = INVALID_HANDLE, p_usbobsv = INVALID_HANDLE;

    Result v0  = smRegisterService(&p_gsv3,    smEncodeName("gsv:s3"),   false, 8);
    Result v1  = smRegisterService(&p_vi2m2,   smEncodeName("vi2:m2"),   false, 8);
    Result v2  = smRegisterService(&p_vi2m1,   smEncodeName("vi2:m1"),   false, 8);
    Result v3  = smRegisterService(&p_dispomm, smEncodeName("disp:omm"), false, 8);
    Result v4  = smRegisterService(&p_apmsys,  smEncodeName("apm:sys"),  false, 8);
    Result v5  = smRegisterService(&p_bpc,     smEncodeName("bpc"),      false, 8);
    Result v6  = smRegisterService(&p_lbl,     smEncodeName("lbl"),      false, 8);
    Result v7  = smRegisterService(&p_tc,      smEncodeName("tc"),       false, 8);
    Result v8  = smRegisterService(&p_audctl,  smEncodeName("audctl"),   false, 8);
    Result v9  = smRegisterService(&p_cecmgr,  smEncodeName("cec-mgr"),  false, 8);
    Result v10 = smRegisterService(&p_dp2hdmi, smEncodeName("dp2hdmi"),  false, 8);
    Result v11 = smRegisterService(&p_hdcp,    smEncodeName("hdcp"),     false, 8);
    Result v12 = smRegisterService(&p_usbdock, smEncodeName("usb:dock"), false, 8);
    Result v13 = smRegisterService(&p_usbhs,   smEncodeName("usb:hs"),   false, 8);
    Result v14 = smRegisterService(&p_usbobsv, smEncodeName("usb:obsv"), false, 8);
    if (R_FAILED(v0) || R_FAILED(v1) || R_FAILED(v2) || R_FAILED(v3) || R_FAILED(v4) ||
        R_FAILED(v5) || R_FAILED(v6) || R_FAILED(v7) || R_FAILED(v8) || R_FAILED(v9) ||
        R_FAILED(v10) || R_FAILED(v11) || R_FAILED(v12) || R_FAILED(v13) || R_FAILED(v14)) {
        dbg("[pm_nx2] vi_ctx smRegisterService failed: %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x\n",
            v0, v1, v2, v3, v4, v5, v6, v7, v8, v9, v10, v11, v12, v13, v14);
        return 1;
    }

    add_slot(&g_vi_ctx, p_gsv3,    PORT_GSV_S3,   NULL, NULL);
    add_slot(&g_vi_ctx, p_vi2m2,   PORT_VI2_M2,   NULL, NULL);
    add_slot(&g_vi_ctx, p_vi2m1,   PORT_VI2_M1,   NULL, NULL);
    add_slot(&g_vi_ctx, p_dispomm, PORT_DISP_OMM, NULL, NULL);
    add_slot(&g_vi_ctx, p_apmsys,  PORT_APM_SYS,  NULL, NULL);
    add_slot(&g_vi_ctx, p_bpc,     PORT_BPC,      NULL, NULL);
    add_slot(&g_vi_ctx, p_lbl,     PORT_LBL,      NULL, NULL);
    add_slot(&g_vi_ctx, p_tc,      PORT_TC,       NULL, NULL);
    add_slot(&g_vi_ctx, p_audctl,  PORT_AUDCTL,   NULL, NULL);
    add_slot(&g_vi_ctx, p_cecmgr,  PORT_CEC_MGR,  NULL, NULL);
    add_slot(&g_vi_ctx, p_dp2hdmi, PORT_DP2HDMI,  NULL, NULL);
    add_slot(&g_vi_ctx, p_hdcp,    PORT_HDCP,     NULL, NULL);
    add_slot(&g_vi_ctx, p_usbdock, PORT_USB_DOCK, NULL, NULL);
    add_slot(&g_vi_ctx, p_usbhs,   PORT_USB_HS,   NULL, NULL);
    add_slot(&g_vi_ctx, p_usbobsv, PORT_USB_OBSV, NULL, NULL);

    Handle p_apmam = INVALID_HANDLE, p_auda = INVALID_HANDLE, p_audd = INVALID_HANDLE;
    Handle p_camm = INVALID_HANDLE, p_hidcs = INVALID_HANDLE, p_irssys = INVALID_HANDLE;
    Handle p_nvdrvs = INVALID_HANDLE, p_nvgemc = INVALID_HANDLE, p_nvgemcd = INVALID_HANDLE;

    Result a0 = smRegisterService(&p_apmam,   smEncodeName("apm:am"),   false, 8);
    Result a1 = smRegisterService(&p_auda,    smEncodeName("aud:a"),    false, 8);
    Result a2 = smRegisterService(&p_audd,    smEncodeName("aud:d"),    false, 8);
    Result a3 = smRegisterService(&p_camm,    smEncodeName("cam:m"),    false, 8);
    Result a4 = smRegisterService(&p_hidcs,   smEncodeName("hidc:s"),   false, 8);
    Result a5 = smRegisterService(&p_irssys,  smEncodeName("irs:sys"),  false, 8);
    Result a6 = smRegisterService(&p_nvdrvs,  smEncodeName("nvdrv:s"),  false, 8);
    Result a7 = smRegisterService(&p_nvgemc,  smEncodeName("nvgem:c"),  false, 8);
    Result a8 = smRegisterService(&p_nvgemcd, smEncodeName("nvgem:cd"), false, 8);
    if (R_FAILED(a0) || R_FAILED(a1) || R_FAILED(a2) || R_FAILED(a3) || R_FAILED(a4) ||
        R_FAILED(a5) || R_FAILED(a6) || R_FAILED(a7) || R_FAILED(a8)) {
        dbg("[pm_nx2] am_ctx smRegisterService failed: %x %x %x %x %x %x %x %x %x\n",
            a0, a1, a2, a3, a4, a5, a6, a7, a8);
        return 1;
    }

#if 0
    /* Disabled: hijacking appletAE/appletOE blocks real native am (0x0400000000000023)
     * from owning appletAE/OE and breaks default Home Menu & Library Applet launches. */
    Handle p_apa = INVALID_HANDLE, p_ape = INVALID_HANDLE;
    Result e0 = smRegisterService(&p_apa, smEncodeName("appletAE"), false, 16);
    Result e1 = smRegisterService(&p_ape, smEncodeName("appletOE"), false, 4);
    if (R_FAILED(e0) || R_FAILED(e1)) {
        dbg("[pm_nx2] appletAE/OE smRegisterService failed: %x %x\n", e0, e1);
    } else {
        add_slot(&g_am_ctx, p_apa, PORT_APPLET_AE, NULL, NULL);
        add_slot(&g_am_ctx, p_ape, PORT_APPLET_OE, NULL, NULL);
    }
#endif

    add_slot(&g_am_ctx, p_apmam,   PORT_APM_AM,   NULL, NULL);
    add_slot(&g_am_ctx, p_auda,    PORT_AUD_A,    NULL, NULL);
    add_slot(&g_am_ctx, p_audd,    PORT_AUD_D,    NULL, NULL);
    add_slot(&g_am_ctx, p_camm,    PORT_CAM_M,    NULL, NULL);
    add_slot(&g_am_ctx, p_hidcs,   PORT_HIDC_S,   NULL, NULL);
    add_slot(&g_am_ctx, p_irssys,  PORT_IRS_SYS,  NULL, NULL);
    add_slot(&g_am_ctx, p_nvdrvs,  PORT_NVDRV_S,  NULL, NULL);
    add_slot(&g_am_ctx, p_nvgemc,  PORT_NVGEM_C,  NULL, NULL);
    add_slot(&g_am_ctx, p_nvgemcd, PORT_NVGEM_CD, NULL, NULL);

    Handle p_clkrst = INVALID_HANDLE, p_pcielog = INVALID_HANDLE, p_psm = INVALID_HANDLE;
    Handle p_auddmgu = INVALID_HANDLE, p_audsmxu = INVALID_HANDLE, p_ldrcmpt = INVALID_HANDLE;

    Result w0 = smRegisterService(&p_clkrst,  smEncodeName("clkrst"),   false, 8);
    Result w1 = smRegisterService(&p_pcielog, smEncodeName("pcie:log"), false, 8);
    Result w2 = smRegisterService(&p_psm,     smEncodeName("psm"),      false, 8);
    Result w3 = smRegisterService(&p_auddmgu, smEncodeName("auddmg:u"), false, 8);
    Result w4 = smRegisterService(&p_audsmxu, smEncodeName("audsmx:u"), false, 8);
    Result w5 = smRegisterService(&p_ldrcmpt, smEncodeName("ldr:cmpt"), false, 8);
    if (R_FAILED(w0) || R_FAILED(w1) || R_FAILED(w2) ||
        R_FAILED(w3) || R_FAILED(w4) || R_FAILED(w5)) {
        dbg("[pm_nx2] wave5c smRegisterService failed: %x %x %x %x %x %x\n",
            w0, w1, w2, w3, w4, w5);
        return 1;
    }

    add_slot(&g_am_ctx, p_clkrst,  PORT_CLKRST,   NULL, NULL);
    add_slot(&g_am_ctx, p_pcielog, PORT_PCIE_LOG, NULL, NULL);
    add_slot(&g_am_ctx, p_psm,     PORT_PSM,      NULL, NULL);
    add_slot(&g_am_ctx, p_auddmgu, PORT_AUDDMG_U, NULL, NULL);
    add_slot(&g_am_ctx, p_audsmxu, PORT_AUDSMX_U, NULL, NULL);
    add_slot(&g_am_ctx, p_ldrcmpt, PORT_LDR_CMPT, NULL, NULL);

    Handle p_fatalsp = INVALID_HANDLE;
    if (R_SUCCEEDED(smRegisterService(&p_fatalsp, smEncodeName("fatal:sp"), false, 8))) {
        add_slot(&g_am_ctx, p_fatalsp, PORT_FATAL_SPY, NULL, NULL);
    }

    /* Own fatal:u: pm starts before boot2 launches the real fatal sysmodule,
     * so we win the registration. The real fatal's GetReport path livelocks
     * against our HLE backends (observed: applet SendSyncRequest to fatal:u
     * never answered), while applets only need a "no report" answer here. */
    Handle p_fatalu = INVALID_HANDLE; (void)p_fatalu;
    /* Experiment reverted: stealing fatal:u kills the real fatal process
     * (its registration fails -> fatal Breaks at boot) and qlaunch's REVER
     * library then aborts (svcBreak right after fatal init). The applet
     * block on the real fatal's GetReport is pre-existing and tolerated:
     * 100c drew its UI before that block and still PASSed. */

    Handle p_disps = INVALID_HANDLE, p_audu = INVALID_HANDLE, p_cams = INVALID_HANDLE;
    Handle p_chata = INVALID_HANDLE, p_chatsa = INVALID_HANDLE, p_chatsp = INVALID_HANDLE;
    Handle p_stpl = INVALID_HANDLE, p_nvdrva = INVALID_HANDLE;

    Result r46 = smRegisterService(&p_disps,  smEncodeName("disp:s"),   false, 8);
    Result r47 = smRegisterService(&p_audu,   smEncodeName("aud:u"),    false, 8);
    Result r48 = smRegisterService(&p_cams,   smEncodeName("cam:s"),    false, 8);
    Result r49 = smRegisterService(&p_chata,  smEncodeName("chat:a"),   false, 8);
    Result r50 = smRegisterService(&p_chatsa, smEncodeName("chat:sa"),  false, 8);
    Result r51 = smRegisterService(&p_chatsp, smEncodeName("chat:sp"),  false, 8);
    Result r52 = smRegisterService(&p_stpl,   smEncodeName("stpl:sys"), false, 8);
    Result r53 = smRegisterService(&p_nvdrva, smEncodeName("nvdrv:a"),  false, 16);
    if (R_FAILED(r46) || R_FAILED(r47) || R_FAILED(r48) || R_FAILED(r49) ||
        R_FAILED(r50) || R_FAILED(r51) || R_FAILED(r52) || R_FAILED(r53)) {
        dbg("[app_nx2] smRegisterService failed: %x %x %x %x %x %x %x %x\n",
            r46, r47, r48, r49, r50, r51, r52, r53);
        return 1;
    }

    add_slot(&g_app_ctx, p_disps,  PORT_DISP_S,   NULL, NULL);
    add_slot(&g_app_ctx, p_audu,   PORT_AUD_U,    NULL, NULL);
    add_slot(&g_app_ctx, p_cams,   PORT_CAM_S,    NULL, NULL);
    add_slot(&g_app_ctx, p_chata,  PORT_CHAT_A,   NULL, NULL);
    add_slot(&g_app_ctx, p_chatsa, PORT_CHAT_SA,  NULL, NULL);
    add_slot(&g_app_ctx, p_chatsp, PORT_CHAT_SP,  NULL, NULL);
    add_slot(&g_app_ctx, p_stpl,   PORT_STPL_SYS, NULL, NULL);
    add_slot(&g_app_ctx, p_nvdrva, PORT_NVDRV_A,  NULL, NULL);

    /* Per-applet GameChat endpoints used by Library/System applets. */
    static const char *const kChatExtServices[] = {
        "chat:con", "chat:wu", "chat:myp", "chat:nxs", "chat:hdr", "chat:set"
    };
    for (u32 ci = 0; ci < (u32)(sizeof(kChatExtServices) / sizeof(kChatExtServices[0])); ci++) {
        Handle p_ce = INVALID_HANDLE;
        Result rce = smRegisterService(&p_ce, smEncodeName(kChatExtServices[ci]), false, 8);
        if (R_SUCCEEDED(rce) && p_ce != INVALID_HANDLE) {
            add_slot(&g_ncm_ctx, p_ce, PORT_CHAT_SA, NULL, NULL);
        } else {
            dbg("[app_nx2] smRegisterService(%s) failed: 0x%x\n", kChatExtServices[ci], rce);
        }
    }

    gpu_bridge_init();

    Handle p_gsv_gpu = INVALID_HANDLE;
    Result r_gsvgpu = smRegisterService(&p_gsv_gpu, smEncodeName("gsv:gpu"), false, 8);
    if (R_SUCCEEDED(r_gsvgpu)) {
        add_slot(&g_gpu_ctx, p_gsv_gpu, PORT_GSV_GPU, NULL, NULL);
    } else {
        dbg("[gpu_nx2] smRegisterService('gsv:gpu') failed: 0x%x\n", r_gsvgpu);
    }

    PmObj gpu_obj = { .type = OBJ_GSV_GPU };
    for (int i = 0; i < 4; i++) {
        Handle gsrv = INVALID_HANDLE, gcli = INVALID_HANDLE;
        if (R_SUCCEEDED(svcCreateSession(&gsrv, &gcli, 0U, 0ULL))) {
            add_slot(&g_gpu_ctx, gsrv, KIND_SESSION, &gpu_obj, NULL);
            g_gsv_gpu_cli[i] = gcli;
        }
    }

    Thread ncm_th, vi_th, am_th, app_th, gpu_th;
    Result rc_th = threadCreate(&ncm_th, ncm_server_thread, NULL, NULL, 0x8000, 25, 2);
    if (R_SUCCEEDED(rc_th)) rc_th = threadStart(&ncm_th);
    if (R_FAILED(rc_th)) {
        dbg("[pm_nx2] ncm thread launch failed: 0x%x\n", rc_th);
        return 1;
    }
    Result rc_vth = threadCreate(&vi_th, vi_server_thread, NULL, NULL, 0x8000, 25, 2);
    if (R_SUCCEEDED(rc_vth)) rc_vth = threadStart(&vi_th);
    if (R_FAILED(rc_vth)) {
        dbg("[pm_nx2] vi thread launch failed: 0x%x\n", rc_vth);
        return 1;
    }
    Result rc_ath = threadCreate(&am_th, am_server_thread, NULL, NULL, 0x8000, 25, 2);
    if (R_SUCCEEDED(rc_ath)) rc_ath = threadStart(&am_th);
    if (R_FAILED(rc_ath)) {
        dbg("[pm_nx2] am thread launch failed: 0x%x\n", rc_ath);
        return 1;
    }

    Result rc_apth = threadCreate(&app_th, app_server_thread, NULL, NULL, 0x8000, 25, 2);
    if (R_SUCCEEDED(rc_apth)) rc_apth = threadStart(&app_th);
    if (R_FAILED(rc_apth)) {
        dbg("[pm_nx2] app thread launch failed: 0x%x\n", rc_apth);
        return 1;
    }

    Result rc_gpth = threadCreate(&gpu_th, gpu_server_thread, NULL, NULL, 0x8000, 25, 2);
    if (R_SUCCEEDED(rc_gpth)) rc_gpth = threadStart(&gpu_th);
    if (R_FAILED(rc_gpth)) {
        dbg("[pm_nx2] gpu thread launch failed: 0x%x\n", rc_gpth);
        return 1;
    }

    Thread gsv_reg_th, hid_th;
    Result rc_grth = threadCreate(&gsv_reg_th, gsv_reg_thread, NULL, NULL, 0x4000, 26, 2);
    if (R_SUCCEEDED(rc_grth)) rc_grth = threadStart(&gsv_reg_th);
    if (R_FAILED(rc_grth)) {
        dbg("[pm_nx2] gsv_reg thread launch failed: 0x%x\n", rc_grth);
    }
    Result rc_hid = threadCreate(&hid_th, hid_poll_thread, NULL, NULL, 0x4000, 44, 2);
    if (R_SUCCEEDED(rc_hid)) rc_hid = threadStart(&hid_th);
    if (R_FAILED(rc_hid)) {
        dbg("[pm_nx2] hid_poll thread launch failed: 0x%x\n", rc_hid);
    }

    dbg("[pm_nx2] ready (pm:bm/info/shell/dmnt + ldr:shel/pm + ncm + lr)\n");
    run_server_loop(&g_pm_ctx);
    return 0;
}
