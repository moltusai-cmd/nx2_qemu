#include <switch.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x4000000; /* 64 MiB for sysmodule RamFs saves */

void __appInit(void) {}
void __appExit(void) {}

extern const u8 g_romfs_0809[];
extern const u8 g_romfs_0809_end[];
extern const u8 g_romfs_0818[];
extern const u8 g_romfs_0818_end[];
extern const u8 g_romfs_0834[];
extern const u8 g_romfs_0834_end[];
extern const u8 g_romfs_0866[];
extern const u8 g_romfs_0866_end[];
extern const u8 g_romfs_080e[];
extern const u8 g_romfs_080e_end[];
extern const u8 g_romfs_0810[];
extern const u8 g_romfs_0810_end[];
extern const u8 g_romfs_0858[];
extern const u8 g_romfs_0858_end[];

#define MAX_HANDLES     64
#define MAX_DOMAINS     64
#define MAX_DOM_OBJS    128
#define MAX_RAM_FS      128
#define MAX_RAM_FILES   64
#define RECV_STATIC_SZ  0x8000

#define SYSDATA_PACK_MAGIC 0x32584E53U
#define SYSDATA_PACK_PHYS  0x140000000ULL
#define SYSDATA_PACK_SIZE  0x20000000ULL
#define SYSDATA_PACK_MAX   128U

typedef enum {
    SESS_KIND_FSP_PORT    = 0,
    SESS_KIND_SPLMIG_PORT = 2,
    SESS_KIND_SPL_PORT    = 3,
    SESS_KIND_RTC_PORT    = 4,
    SESS_KIND_SPLSSL_PORT = 5,
    SESS_KIND_CSRNG_PORT  = 6,
    SESS_KIND_SPLES_PORT  = 7,
    SESS_KIND_SPLDA_PORT  = 8,
    SESS_KIND_SPLLDN_PORT = 9,
    SESS_KIND_SPLLRP_PORT = 10,
    SESS_KIND_SESSION     = 11,
    SESS_KIND_HLP_PORT    = 12,
} SessKind;

typedef enum {
    OBJ_NONE        = 0,
    OBJ_FSP_SRV     = 1,
    OBJ_STORAGE     = 3,
    OBJ_FILESYSTEM  = 4,
    OBJ_FILE        = 5,
    OBJ_DIRECTORY   = 6,
    OBJ_SPL_MIG     = 7,
    OBJ_RTC         = 8,
    OBJ_EVENT_NOTIFIER = 9,
    OBJ_SPL_ES      = 10,
    OBJ_DEVOP       = 11,
    OBJ_DEVOP_SUB   = 12,
    OBJ_DEVOP_PORT  = 13,
    OBJ_SAVE_READER = 14,
    OBJ_DEVOP_DEV   = 15,
    OBJ_HLP         = 16,
} ObjType;

typedef struct {
    bool   used;
    bool   is_dir;
    char   path[128];
    u8    *data;
    size_t size;
    size_t cap;
} RamFile;

typedef struct {
    bool    used;
    u64     key;
    u8      space_id;
    u8      save_type;
    u8      rank;
    u16     index;
    u64     app_id;
    u64     sys_save_id;
    u64     size;
    u8      uid[16];
    u8      extra_data[0x200];
    char a_kind[16];   /* bis / sdcard / imagedir / savedata (audit) */
    u64  a_owner;      /* bis_id / image_dir_id / app or system save id */
    RamFile files[MAX_RAM_FILES];
} RamFs;

typedef struct {
    ObjType     type;
    const u8   *ro_data;
    u8         *rw_data;
    size_t      size;
    u64         storage_tag;
    RamFs      *fs;
    RamFile    *file;
    u32         dir_cursor;
    u32         dir_mode;
    bool        is_io_ro;
    /* Access-audit bookkeeping: counters are always maintained, but
       [fsaudit] trace lines are emitted only with -DNX2_FS_AUDIT. */
    u64  a_bytes_r;
    u64  a_bytes_w;
    u32  a_ops;
    char a_src[12];    /* storage backing class: pack/embedded/empty/bis */
    char a_path[128];  /* IFile/IDirectory path snapshot at open time */
} FsObj;

typedef struct {
    u64 data_id;
    u64 offset;
    u64 size;
} SysdataPackEntry;

typedef struct {
    u32              magic;
    u32              count;
    SysdataPackEntry entries[SYSDATA_PACK_MAX];
} SysdataPackHeader;

_Static_assert(sizeof(SysdataPackHeader) == 8 + SYSDATA_PACK_MAX * 24, "SysdataPackHeader layout");

typedef struct {
    bool  used;
    u32   refcnt;
    FsObj objs[MAX_DOM_OBJS];
} DomainTable;

typedef struct {
    Handle       handle;
    int          kind;
    FsObj        root_obj;   /* used when dom == NULL (non-domain) */
    DomainTable *dom;        /* non-NULL when session is in CMIF Domain mode */
    u64          client_pid; /* saved from SetCurrentProcess (fsp-srv cmd=1) */
} SessionSlot;

typedef struct {
    SessionSlot slots[MAX_HANDLES];
    s32         slot_count;
    s32         peak_handles;
    DomainTable domains[MAX_DOMAINS];
    u8          recv_static0[RECV_STATIC_SZ] __attribute__((aligned(0x10)));
    u8          recv_static1[RECV_STATIC_SZ] __attribute__((aligned(0x10)));
    const char *label;
} ServerCtx;

static ServerCtx   g_fsp_ctx = { .label = "fs_nx2" };
static ServerCtx   g_aux_ctx = { .label = "aux_nx2" };
static RamFs       g_ram_fs[MAX_RAM_FS];
static u8          g_prodinfo_buf[0x8000];
static Handle      g_sysdata_wev = INVALID_HANDLE;
static Handle      g_sysdata_rev = INVALID_HANDLE;
static u64         g_pack_va = 0;
static SysdataPackHeader g_pack_hdr;
static u8          g_empty_romfs[0x280];
static bool        g_empty_romfs_init = false;

typedef struct {
    u64 pid;
    u64 tid;
} PidTidCacheEntry;

static PidTidCacheEntry g_pid_tid_cache[64];
static u32              g_pid_tid_cache_n = 0U;
static Service          g_pminfo_srv;

static u64 fs_lookup_program_id(u64 pid) {
    if (pid == 0ULL) return 0ULL;
    for (u32 i = 0; i < g_pid_tid_cache_n; i++) {
        if (g_pid_tid_cache[i].pid == pid) return g_pid_tid_cache[i].tid;
    }
    if (!serviceIsActive(&g_pminfo_srv)) {
        Result rcs = smGetService(&g_pminfo_srv, "pm:info");
        if (R_FAILED(rcs)) return 0ULL;
    }
    u64 tid = 0ULL;
    Result rcg = serviceDispatchInOut(&g_pminfo_srv, 0, pid, tid);
    if (R_FAILED(rcg) || tid == 0ULL) return 0ULL;
    if (g_pid_tid_cache_n < 64U) {
        g_pid_tid_cache[g_pid_tid_cache_n].pid = pid;
        g_pid_tid_cache[g_pid_tid_cache_n].tid = tid;
        g_pid_tid_cache_n++;
    }
    return tid;
}

static void init_empty_romfs(void) {
    if (g_empty_romfs_init) return;
    memset(g_empty_romfs, 0, sizeof(g_empty_romfs));
    /* Standard Switch / Switch 2 RomFS header (0x50 bytes, 10x u64), verified against 0400000000000809.romfs */
    static const u64 hdr[10] = {
        0x50ULL,  /* hdr_sz */
        0x240ULL, /* dir_hash_off (3 buckets) */
        0xcULL,   /* dir_hash_sz */
        0x24cULL, /* dir_meta_off (root dir entry, 24B) */
        0x18ULL,  /* dir_meta_sz */
        0x264ULL, /* file_hash_off (3 buckets) */
        0xcULL,   /* file_hash_sz */
        0x270ULL, /* file_meta_off */
        0x0ULL,   /* file_meta_sz */
        0x200ULL, /* data_off */
    };
    memcpy(g_empty_romfs, hdr, sizeof(hdr));
    /* dir_hash: root hash (0 ^ 123456789) % 3 == 0 -> offset 0x0; buckets 1..2 empty */
    static const u32 dir_hash[3] = { 0x00000000U, 0xFFFFFFFFU, 0xFFFFFFFFU };
    memcpy(g_empty_romfs + 0x240, dir_hash, sizeof(dir_hash));
    /* root dir_meta: parent=0, sibling=-1, child=-1, file=-1, hash=-1, name_size=0 */
    static const u32 root_dir[6] = {
        0x00000000U, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0x00000000U
    };
    memcpy(g_empty_romfs + 0x24c, root_dir, sizeof(root_dir));
    /* file_hash: 3 empty buckets */
    static const u32 file_hash[3] = { 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU };
    memcpy(g_empty_romfs + 0x264, file_hash, sizeof(file_hash));
    g_empty_romfs_init = true;
}

static void copy_from_io(u8 *dst, const volatile u8 *src, size_t n) {
    while (n > 0 && (((uintptr_t)src & 7ULL) != 0ULL)) {
        *dst++ = *src++;
        n--;
    }
    while (n >= 64) {
        const volatile u64 *s64 = (const volatile u64 *)src;
        u64 v0 = s64[0], v1 = s64[1], v2 = s64[2], v3 = s64[3];
        u64 v4 = s64[4], v5 = s64[5], v6 = s64[6], v7 = s64[7];
        memcpy(dst,      &v0, 8);
        memcpy(dst + 8,  &v1, 8);
        memcpy(dst + 16, &v2, 8);
        memcpy(dst + 24, &v3, 8);
        memcpy(dst + 32, &v4, 8);
        memcpy(dst + 40, &v5, 8);
        memcpy(dst + 48, &v6, 8);
        memcpy(dst + 56, &v7, 8);
        dst += 64;
        src += 64;
        n -= 64;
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

static void copy_to_io(volatile u8 *dst, const u8 *src, size_t n) {
    while (n > 0 && (((uintptr_t)dst & 7ULL) != 0ULL)) {
        *dst++ = *src++;
        n--;
    }
    while (n >= 8) {
        u64 v = 0;
        memcpy(&v, src, 8);
        *(volatile u64 *)dst = v;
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
/* File access audit trace (compiled in only with -DNX2_FS_AUDIT)             */
/* Emits one [fsaudit] line per logical file access (Open*, mounts, data storage) */
/* and one close summary per storage/file object with byte counters.          */
/* -------------------------------------------------------------------------- */
#ifdef NX2_FS_AUDIT
static u64 g_audit_tick0 = 0;
static u32 g_audit_seq = 0;

typedef struct { u64 tid; const char *nm; } AuditName;
static const AuditName g_audit_names[] = {
    { 0x0400000000000021ULL, "psc" },
    { 0x0400000000000015ULL, "LogManager" },
    { 0x040000000000003cULL, "jpegdec" },
    { 0x0400000000000080ULL, "gsvm" },
    { 0x0400000000000009ULL, "settings" },
    { 0x0400000000000012ULL, "bsdsocket" },
    { 0x0400000000000050ULL, "ngc" },
    { 0x0400000000000037ULL, "ro" },
    { 0x0400000000000031ULL, "glue" },
    { 0x040000000000002bULL, "erpt" },
    { 0x0400000000000024ULL, "ssl" },
    { 0x0400000000000033ULL, "es" },
    { 0x0400000000000042ULL, "pgl" },
    { 0x0400000000000008ULL, "boot2" },
    { 0x040000000000001fULL, "ns" },
    { 0x0400000000000039ULL, "sdb" },
    { 0x040000000000000fULL, "nifm" },
    { 0x040000000000001eULL, "account" },
    { 0x040000000000002fULL, "npns" },
    { 0x040000000000000cULL, "bcat" },
    { 0x040000000000002eULL, "pctl" },
    { 0x0400000000000025ULL, "nim" },
    { 0x040000000000000eULL, "friends" },
    { 0x0400000000000030ULL, "eupld" },
    { 0x0400000000000018ULL, "ldn" },
    { 0x040000000000b240ULL, "htc.stub" },
    { 0x0400000000000071ULL, "capsrv2" },
    { 0x0400000000000022ULL, "capsrv" },
    { 0x0400000000000035ULL, "grc" },
    { 0x040000000000003eULL, "olsc" },
    { 0x040000000000003aULL, "migration" },
    { 0x0400000000000047ULL, "imf" },
    { 0x0400000000000088ULL, "speech" },
    { 0x0400000000000020ULL, "nfc" },
    { 0x040000000000001bULL, "capmtp" },
    { 0x0400000000000034ULL, "fatal" },
    { 0x0400000000000072ULL, "adraw" },
    { 0x0400000000000045ULL, "omm" },
    { 0x0400000000000023ULL, "am" },
    { 0x0400000000000032ULL, "eclct" },
    { 0x040000000000004dULL, "lrp" },
    { 0x0400000000000052ULL, "cmptldr" },
    { 0x0400000000001000ULL, "System" },      /* qlaunch */
    { 0x040000000000100cULL, "Overlay" },
    { 0x040000000000100eULL, "Setting" },
    { 0x0400000000001001ULL, "Pin" },
    { 0x0400000000001003ULL, "Controller" },
    { 0x0400000000001005ULL, "Viewer" },
    { 0x0400000000001007ULL, "Account" },
    { 0x0400000000001008ULL, "TextEditor" },
    { 0x0400000000001009ULL, "MiiEdit" },
    { 0x040000000000100dULL, "Album" },
    { 0x040000000000100fULL, "LibAppletOff" },
    { 0x0400000000001013ULL, "MyPage" },
    { 0x0400000000001015ULL, "Maintenance" },
    { 0x0400000000001041ULL, "NxSwkbd" },
    { 0x0400000000001042ULL, "SystemWeb" },
    { 0x0400000000001043ULL, "LibAppletWeb" },
    { 0x0400000000001045ULL, "News" },
    { 0x0400000000001048ULL, "Splay" },
    { 0x040000000000104bULL, "LibAppletOff2" },
    { 0x040000000000104cULL, "QuestSA" },
    { 0x040000000000104dULL, "Hdr" },
    { 0x0400000000001054ULL, "Vgc" },
};

static const char *audit_name(u64 tid) {
    for (u32 i = 0; i < sizeof(g_audit_names) / sizeof(g_audit_names[0]); i++) {
        if (g_audit_names[i].tid == tid) return g_audit_names[i].nm;
    }
    return tid ? "unknown" : "none";
}

/* pack_sysdata.py pulls sysdata and the following sysprog romfs images into the pack */
static const u64 g_sysprog_ids[] = {
    0x0400000000001000ULL, 0x040000000000100cULL, 0x0400000000001001ULL,
    0x0400000000001003ULL, 0x0400000000001007ULL, 0x0400000000001008ULL,
    0x0400000000001009ULL, 0x040000000000100fULL, 0x0400000000001013ULL,
    0x0400000000001015ULL, 0x0400000000001041ULL, 0x0400000000001042ULL,
    0x0400000000001045ULL, 0x0400000000001048ULL, 0x040000000000104bULL,
    0x040000000000104cULL, 0x040000000000104dULL,
};
static const char *audit_romfs_dir(u64 dataid) {
    for (u32 i = 0; i < sizeof(g_sysprog_ids) / sizeof(g_sysprog_ids[0]); i++) {
        if (g_sysprog_ids[i] == dataid) return "sysprog";
    }
    return "sysdata";
}

static u64 audit_pid_of(const HipcParsedRequest *req, const SessionSlot *slot) {
    if (req && req->meta.send_pid) return req->pid;
    return slot ? slot->client_pid : 0ULL;
}

static void audit_evt(const HipcParsedRequest *req, const SessionSlot *slot,
                      const char *evt, const char *detail) {
    u64 pid = audit_pid_of(req, slot);
    u64 tid = pid ? fs_lookup_program_id(pid) : 0ULL;
    u64 t = svcGetSystemTick();
    dbg("[fsaudit] #%u t=%llu evt=%s pid=%llu tid=%016llx name=%s %s\n",
        (unsigned)++g_audit_seq,
        (unsigned long long)(g_audit_tick0 ? (t - g_audit_tick0) : 0ULL),
        evt, (unsigned long long)pid, (unsigned long long)tid, audit_name(tid),
        detail ? detail : "");
}

/* Per-operation Read/Write trace for savedata-backed files (locate-parser
   correlation: the friends save issues ~1.6k small writes per boot).
   Gated to savedata kind + capped per file so serial volume stays bounded. */
static void audit_op_evt(const HipcParsedRequest *req, const SessionSlot *slot,
                         const FsObj *o, const char *evt, s64 off, s64 req_sz, s64 done) {
    if (!o->fs || o->fs->a_kind[0] != 's' || !o->a_path[0]) return;
    static char det[192];
    snprintf(det, sizeof(det), "path='%s' off=%lld size=%lld done=%lld n=%u",
             o->a_path, (long long)off, (long long)req_sz, (long long)done,
             (unsigned)o->a_ops);
    audit_evt(req, slot, evt, det);
}

static void audit_set_fs(RamFs *fs, const char *kind, u64 owner) {
    if (!fs) return;
    if (!fs->a_kind[0]) {
        snprintf(fs->a_kind, sizeof(fs->a_kind), "%s", kind);
        fs->a_owner = owner;
    }
}

static void audit_fs_detail(const FsObj *o, char *d, size_t dsz) {
    if (o->fs) {
        snprintf(d, dsz, "fskey=%016llx kind=%s owner=%016llx",
                 (unsigned long long)o->fs->key,
                 o->fs->a_kind[0] ? o->fs->a_kind : "?",
                 (unsigned long long)o->fs->a_owner);
    } else {
        snprintf(d, dsz, "fs=none");
    }
}

/* SaveData content capture: base64 of the RamFile content over serial, one
   chunk per dbg line. Active only with -DNX2_FS_AUDIT; capped so the boot
   log stays bounded. Decode offline with tools/unb64 (see trace_report.py). */
static u64 g_dump_total;
#define DUMP_TOTAL_CAP  0x200000ULL   /* 2 MiB of captured bytes per boot */
#define DUMP_FILE_CAP   0x40000ULL    /* 256 KiB per file */
#define DUMP_CHUNK      300           /* bytes per line -> 400 b64 chars < dbg buf */
static struct { u64 key; char path[96]; } g_dumped[64];
static u32 g_dumped_n;

static bool audit_dump_seen(u64 key, const char *path) {
    for (u32 i = 0; i < g_dumped_n; i++) {
        if (g_dumped[i].key == key && !strncmp(g_dumped[i].path, path, sizeof(g_dumped[i].path)))
            return true;
    }
    if (g_dumped_n < 64U) {
        g_dumped[g_dumped_n].key = key;
        snprintf(g_dumped[g_dumped_n].path, sizeof(g_dumped[g_dumped_n].path), "%s", path);
        g_dumped_n++;
    }
    return false;
}

static const char g_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void b64_chunk(const u8 *in, size_t n, char *out) {
    size_t i, o = 0;
    for (i = 0; i + 3 <= n; i += 3) {
        u32 v = ((u32)in[i] << 16) | ((u32)in[i + 1] << 8) | in[i + 2];
        out[o++] = g_b64[(v >> 18) & 63]; out[o++] = g_b64[(v >> 12) & 63];
        out[o++] = g_b64[(v >> 6) & 63];  out[o++] = g_b64[v & 63];
    }
    if (n - i == 1) {
        u32 v = (u32)in[i] << 16;
        out[o++] = g_b64[(v >> 18) & 63]; out[o++] = g_b64[(v >> 12) & 63];
        out[o++] = '='; out[o++] = '=';
    } else if (n - i == 2) {
        u32 v = ((u32)in[i] << 16) | ((u32)in[i + 1] << 8);
        out[o++] = g_b64[(v >> 18) & 63]; out[o++] = g_b64[(v >> 12) & 63];
        out[o++] = g_b64[(v >> 6) & 63]; out[o++] = '=';
    }
    out[o] = 0;
}

static void audit_dump_save(FsObj *o) {
    if (!o->fs || !o->file || !o->file->used || o->file->is_dir) return;
    if (!o->fs->a_kind[0]) return;
    if (o->fs->a_kind[0] != 's') return; /* savedata* only */
    size_t sz = o->file->size;
    if (sz == 0 || sz > DUMP_FILE_CAP) return;
    if (audit_dump_seen(o->fs->key, o->a_path)) return; /* dump once per file */
    if (g_dump_total + sz > DUMP_TOTAL_CAP) {
        audit_evt(NULL, NULL, "dump_skip", o->a_path);
        return;
    }
    g_dump_total += sz;
    char b64[DUMP_CHUNK * 4 / 3 + 4];
    u8 chunk[DUMP_CHUNK];
    for (size_t off = 0; off < sz; off += DUMP_CHUNK) {
        size_t n = sz - off < DUMP_CHUNK ? sz - off : DUMP_CHUNK;
        /* Mirror the Read path: RamFile backing is sparse (data may be NULL
           and cap may be < size); bytes beyond cap read as zero. */
        size_t backed = 0;
        if (o->file->data && off < o->file->cap) {
            size_t bav = o->file->cap - off;
            backed = (n < bav) ? n : bav;
        }
        if (backed) memcpy(chunk, o->file->data + off, backed);
        if (n > backed) memset(chunk + backed, 0, n - backed);
        b64_chunk(chunk, n, b64);
        dbg("[fsdump] save=%016llx path='%s' sz=%zu off=%zu len=%zu b64=%s\n",
            (unsigned long long)o->fs->a_owner, o->a_path, sz, off, n, b64);
    }
}

static void audit_close_obj(FsObj *o, const SessionSlot *slot) {
    if (!o) return;
    if (o->type != OBJ_STORAGE && o->type != OBJ_FILE) return;
    if (o->a_ops == 0U) return;
    char detail[224];
    if (o->type == OBJ_STORAGE) {
        snprintf(detail, sizeof(detail),
                 "tag=%016llx src=%s ops=%u rbytes=%llu wbytes=%llu sz=%zu",
                 (unsigned long long)o->storage_tag,
                 o->a_src[0] ? o->a_src : "?",
                 (unsigned)o->a_ops,
                 (unsigned long long)o->a_bytes_r,
                 (unsigned long long)o->a_bytes_w,
                 o->size);
        audit_evt(NULL, slot, "close_storage", detail);
    } else {
        snprintf(detail, sizeof(detail),
                 "path='%s' ops=%u rbytes=%llu wbytes=%llu sz=%zu",
                 o->a_path, (unsigned)o->a_ops,
                 (unsigned long long)o->a_bytes_r,
                 (unsigned long long)o->a_bytes_w,
                 (o->file && o->file->used) ? o->file->size : (size_t)0);
        audit_evt(NULL, slot, "close_file", detail);
        audit_dump_save(o);
    }
}
#else /* !NX2_FS_AUDIT: compile out all trace emission */
static inline const char *audit_romfs_dir(u64 dataid) {
    (void)dataid;
    return "sysdata";
}
static inline void audit_set_fs(RamFs *fs, const char *kind, u64 owner) {
    (void)fs; (void)kind; (void)owner;
}
static inline void audit_evt(const HipcParsedRequest *req, const SessionSlot *slot,
                             const char *evt, const char *detail) {
    (void)req; (void)slot; (void)evt; (void)detail;
}
static inline void audit_fs_detail(const FsObj *o, char *d, size_t dsz) {
    (void)o; if (dsz) d[0] = '\0';
}
static inline void audit_close_obj(FsObj *o, const SessionSlot *slot) {
    (void)o; (void)slot;
}
#endif

/* -------------------------------------------------------------------------- */
/* Host SaveData MMIO Bridge (0x090D0000..0x090DFFFF)                         */
/* -------------------------------------------------------------------------- */
#define NX2_SAVE_BRIDGE_PHYS  0x090D0000ULL
#define NX2_SAVE_BRIDGE_SIZE  0x10000ULL
#define NX2_SAVE_MAGIC        0x5332584EU /* "NX2S" */
#define NX2_SAVE_META_MAGIC   0x4D32584EU /* "NX2M" */
#define NX2_SAVE_VERSION      1U
#define NX2_SAVE_SRAM_OFF     0x1000ULL
#define NX2_SAVE_SRAM_SIZE    0xF000U

#define SAVE_REG_MAGIC        0x0000ULL
#define SAVE_REG_VERSION      0x0004ULL
#define SAVE_REG_STATUS       0x0008ULL
#define SAVE_REG_CMD          0x000CULL
#define SAVE_REG_LEN          0x0010ULL
#define SAVE_REG_DOORBELL     0x0014ULL
#define SAVE_REG_RESULT       0x0018ULL
#define SAVE_REG_OUT_LEN      0x001CULL
#define SAVE_REG_ARG0         0x0020ULL
#define SAVE_REG_ARG1         0x0024ULL

#define SAVE_CMD_SAVE_META    1U
#define SAVE_CMD_DELETE_SAVE  2U
#define SAVE_CMD_CREATE_FILE  3U
#define SAVE_CMD_DELETE_FILE  4U
#define SAVE_CMD_CREATE_DIR   5U
#define SAVE_CMD_DELETE_TREE  6U
#define SAVE_CMD_RENAME_PATH  7U
#define SAVE_CMD_WRITE_CHUNK  8U
#define SAVE_CMD_SET_SIZE     9U
#define SAVE_CMD_LOAD_BEGIN   10U
#define SAVE_CMD_LOAD_READ    11U
#define SAVE_CMD_LOAD_END     12U

#define SAVE_REC_END          0U
#define SAVE_REC_SAVE         1U
#define SAVE_REC_DIR          2U
#define SAVE_REC_FILE         3U

typedef struct __attribute__((packed)) {
    u32 magic;
    u32 version;
    u64 key;
    u8  space_id;
    u8  save_type;
    u8  rank;
    u8  pad0;
    u16 index;
    u16 pad1;
    u64 app_id;
    u64 sys_save_id;
    u64 size;
    u8  uid[16];
    u8  extra_data[0x200];
} Nx2SaveMeta;

_Static_assert(sizeof(Nx2SaveMeta) == 0x240, "Nx2SaveMeta layout");

typedef struct __attribute__((packed)) {
    u64 key;
    u64 size;
    char path[128];
} SaveCmdCreateFile;

typedef struct __attribute__((packed)) {
    u64 key;
    char path[128];
} SaveCmdPath;

typedef struct __attribute__((packed)) {
    u64 key;
    u32 keep_self;
    u32 pad;
    char path[128];
} SaveCmdDeleteTree;

typedef struct __attribute__((packed)) {
    u64 key;
    char old_path[128];
    char new_path[128];
} SaveCmdRenamePath;

typedef struct __attribute__((packed)) {
    u64 key;
    u64 offset;
    u32 data_len;
    u32 pad;
    char path[128];
} SaveCmdWriteChunk;

_Static_assert(sizeof(SaveCmdWriteChunk) == 152, "SaveCmdWriteChunk layout");

typedef struct __attribute__((packed)) {
    u64 key;
    u64 new_size;
    char path[128];
} SaveCmdSetSize;

typedef struct __attribute__((packed)) {
    u64 key;
    char path[128];
} SaveStreamDirRec;

typedef struct __attribute__((packed)) {
    u64 key;
    u64 file_size;
    u64 data_len;
    char path[128];
} SaveStreamFileRec;

static u64  g_save_bridge_va = 0ULL;
static bool g_save_loading   = false;
static u8   g_save_chunk_pkt[sizeof(SaveCmdWriteChunk) + (56U * 1024U)];

static u32 save_bridge_exec(u32 cmd, const void *payload, u32 len, u32 arg0, u32 arg1, u32 *out_len) {
    if (g_save_bridge_va == 0ULL) return 100U;
    if (len > NX2_SAVE_SRAM_SIZE) len = NX2_SAVE_SRAM_SIZE;
    if (len > 0U && payload != NULL) {
        copy_to_io((volatile u8 *)(uintptr_t)(g_save_bridge_va + NX2_SAVE_SRAM_OFF),
                   (const u8 *)payload, len);
    }
    *(volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_CMD)  = cmd;
    *(volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_LEN)  = len;
    *(volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_ARG0) = arg0;
    *(volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_ARG1) = arg1;
    __asm__ volatile("dsb sy" ::: "memory");
    *(volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_DOORBELL) = 1U;
    __asm__ volatile("dsb sy" ::: "memory");
    if (out_len) {
        *out_len = *(const volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_OUT_LEN);
    }
    return *(const volatile u32 *)(uintptr_t)(g_save_bridge_va + SAVE_REG_RESULT);
}

static void save_bridge_save_meta(const RamFs *fs) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !fs || !fs->used) return;
    Nx2SaveMeta meta;
    memset(&meta, 0, sizeof(meta));
    meta.magic       = NX2_SAVE_META_MAGIC;
    meta.version     = NX2_SAVE_VERSION;
    meta.key         = fs->key;
    meta.space_id    = fs->space_id;
    meta.save_type   = fs->save_type;
    meta.rank        = fs->rank;
    meta.index       = fs->index;
    meta.app_id      = fs->app_id;
    meta.sys_save_id = fs->sys_save_id;
    meta.size        = fs->size;
    memcpy(meta.uid, fs->uid, sizeof(meta.uid));
    memcpy(meta.extra_data, fs->extra_data, sizeof(meta.extra_data));
    save_bridge_exec(SAVE_CMD_SAVE_META, &meta, (u32)sizeof(meta), 0U, 0U, NULL);
}

static void save_bridge_delete_save(u64 key) {
    if (g_save_bridge_va == 0ULL || g_save_loading) return;
    save_bridge_exec(SAVE_CMD_DELETE_SAVE, &key, (u32)sizeof(key), 0U, 0U, NULL);
}

static void save_bridge_create_file(u64 key, const char *path, u64 size) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !path) return;
    SaveCmdCreateFile pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.key  = key;
    pkt.size = size;
    snprintf(pkt.path, sizeof(pkt.path), "%s", path);
    save_bridge_exec(SAVE_CMD_CREATE_FILE, &pkt, (u32)sizeof(pkt), 0U, 0U, NULL);
}

static void save_bridge_delete_file(u64 key, const char *path) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !path) return;
    SaveCmdPath pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.key = key;
    snprintf(pkt.path, sizeof(pkt.path), "%s", path);
    save_bridge_exec(SAVE_CMD_DELETE_FILE, &pkt, (u32)sizeof(pkt), 0U, 0U, NULL);
}

static void save_bridge_create_dir(u64 key, const char *path) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !path) return;
    SaveCmdPath pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.key = key;
    snprintf(pkt.path, sizeof(pkt.path), "%s", path);
    save_bridge_exec(SAVE_CMD_CREATE_DIR, &pkt, (u32)sizeof(pkt), 0U, 0U, NULL);
}

static void save_bridge_delete_tree(u64 key, const char *path, bool keep_self) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !path) return;
    SaveCmdDeleteTree pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.key       = key;
    pkt.keep_self = keep_self ? 1U : 0U;
    snprintf(pkt.path, sizeof(pkt.path), "%s", path);
    save_bridge_exec(SAVE_CMD_DELETE_TREE, &pkt, (u32)sizeof(pkt), 0U, 0U, NULL);
}

static void save_bridge_rename_path(u64 key, const char *old_path, const char *new_path) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !old_path || !new_path) return;
    SaveCmdRenamePath pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.key = key;
    snprintf(pkt.old_path, sizeof(pkt.old_path), "%s", old_path);
    snprintf(pkt.new_path, sizeof(pkt.new_path), "%s", new_path);
    save_bridge_exec(SAVE_CMD_RENAME_PATH, &pkt, (u32)sizeof(pkt), 0U, 0U, NULL);
}

static void save_bridge_write_chunk(u64 key, const char *path, u64 offset, const u8 *data, size_t len) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !path || !data || len == 0U) return;
    const size_t max_chunk = 56U * 1024U;
    size_t pos = 0U;
    while (pos < len) {
        size_t n = len - pos;
        if (n > max_chunk) n = max_chunk;
        SaveCmdWriteChunk hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.key      = key;
        hdr.offset   = offset + (u64)pos;
        hdr.data_len = (u32)n;
        snprintf(hdr.path, sizeof(hdr.path), "%s", path);
        memcpy(g_save_chunk_pkt, &hdr, sizeof(hdr));
        memcpy(g_save_chunk_pkt + sizeof(hdr), data + pos, n);
        save_bridge_exec(SAVE_CMD_WRITE_CHUNK, g_save_chunk_pkt,
                         (u32)(sizeof(hdr) + n), 0U, 0U, NULL);
        pos += n;
    }
}

static void save_bridge_set_size(u64 key, const char *path, u64 new_size) {
    if (g_save_bridge_va == 0ULL || g_save_loading || !path) return;
    SaveCmdSetSize pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.key      = key;
    pkt.new_size = new_size;
    snprintf(pkt.path, sizeof(pkt.path), "%s", path);
    save_bridge_exec(SAVE_CMD_SET_SIZE, &pkt, (u32)sizeof(pkt), 0U, 0U, NULL);
}

/* -------------------------------------------------------------------------- */
/* Virtual RAM FileSystem & Storage helpers                                   */
/* -------------------------------------------------------------------------- */
static RamFs *find_ramfs(u64 key) {
    for (int i = 0; i < MAX_RAM_FS; i++) {
        if (g_ram_fs[i].used && g_ram_fs[i].key == key) {
            return &g_ram_fs[i];
        }
    }
    return NULL;
}

static RamFs *get_or_create_ramfs(u64 key, bool *out_created) {
    for (int i = 0; i < MAX_RAM_FS; i++) {
        if (g_ram_fs[i].used && g_ram_fs[i].key == key) {
            if (out_created) *out_created = false;
            return &g_ram_fs[i];
        }
    }
    for (int i = 0; i < MAX_RAM_FS; i++) {
        if (!g_ram_fs[i].used) {
            memset(&g_ram_fs[i], 0, sizeof(g_ram_fs[i]));
            g_ram_fs[i].used = true;
            g_ram_fs[i].key = key;
            if (out_created) *out_created = true;
            save_bridge_save_meta(&g_ram_fs[i]);
            return &g_ram_fs[i];
        }
    }
    return NULL;
}

static u64 save_key_from_attr(const FsSaveDataAttribute *attr) {
    if (!attr) return 0ULL;
    if (attr->system_save_data_id != 0ULL) {
        return attr->system_save_data_id;
    }
    u64 tag = ((u64)attr->save_data_type << 56) | ((u64)attr->save_data_index << 48);
    u64 uid_mix = 0ULL;
    memcpy(&uid_mix, attr->uid.uid, 8);
    return attr->application_id ^ tag ^ uid_mix;
}

static void populate_ramfs_attr(RamFs *fs, const FsSaveDataAttribute *attr, u8 space_id,
                                s64 avail_sz, s64 journal_sz, u64 owner_id, u32 flags) {
    if (!fs) return;
    if (attr) {
        fs->app_id = attr->application_id;
        fs->sys_save_id = attr->system_save_data_id;
        fs->save_type = attr->save_data_type;
        fs->rank = attr->save_data_rank;
        fs->index = attr->save_data_index;
        memcpy(fs->uid, attr->uid.uid, 16);
        memcpy(fs->extra_data, attr, sizeof(*attr));
    }
    fs->space_id = space_id;
    fs->size = (avail_sz > 0) ? (u64)avail_sz : 0ULL;
    memcpy(fs->extra_data + 0x40, &owner_id, 8);
    memcpy(fs->extra_data + 0x50, &flags, 4);
    memcpy(fs->extra_data + 0x58, &avail_sz, 8);
    memcpy(fs->extra_data + 0x60, &journal_sz, 8);
    save_bridge_save_meta(fs);
}

static void delete_ramfs(RamFs *fs) {
    if (!fs || !fs->used) return;
    u64 key = fs->key;
    for (int i = 0; i < MAX_RAM_FILES; i++) {
        if (fs->files[i].used) {
            free(fs->files[i].data);
        }
    }
    memset(fs, 0, sizeof(*fs));
    save_bridge_delete_save(key);
}

static void norm_path(const char *in, char *out, size_t out_sz) {
    if (!in || !in[0]) {
        snprintf(out, out_sz, "/");
        return;
    }
    size_t j = 0;
    if (in[0] != '/') {
        out[j++] = '/';
    }
    for (size_t i = 0; in[i] && j + 1 < out_sz; i++) {
        if (in[i] == '/' && j > 0 && out[j - 1] == '/') {
            continue;
        }
        out[j++] = in[i];
    }
    if (j > 1 && out[j - 1] == '/') {
        j--;
    }
    out[j] = '\0';
}

static RamFile *find_ram_file(RamFs *fs, const char *path) {
    if (!fs) return NULL;
    char np[128];
    norm_path(path, np, sizeof(np));
    for (int i = 0; i < MAX_RAM_FILES; i++) {
        if (fs->files[i].used && strcmp(fs->files[i].path, np) == 0) {
            return &fs->files[i];
        }
    }
    return NULL;
}

static Result ensure_ram_cap(RamFile *f, size_t need_cap) {
    if (!f) return MAKERESULT(2, 1);
    if (need_cap <= f->cap) return 0;
    size_t new_cap = (need_cap < 0x400) ? 0x400 : need_cap;
    u8 *nb = (u8 *)realloc(f->data, new_cap);
    if (!nb) return MAKERESULT(2, 3001);
    memset(nb + f->cap, 0, new_cap - f->cap);
    f->data = nb;
    f->cap = new_cap;
    return 0;
}

static Result create_ram_file(RamFs *fs, const char *path, size_t size) {
    if (!fs) return MAKERESULT(2, 1);
    char np[128];
    norm_path(path, np, sizeof(np));
    if (find_ram_file(fs, np)) {
        return MAKERESULT(2, 2); /* PathAlreadyExists */
    }
    for (int i = 0; i < MAX_RAM_FILES; i++) {
        if (!fs->files[i].used) {
            /* Sparse zero-backed allocation: backing RAM grows on Write. */
            fs->files[i].used = true;
            fs->files[i].is_dir = false;
            memcpy(fs->files[i].path, np, sizeof(fs->files[i].path));
            fs->files[i].data = NULL;
            fs->files[i].size = size;
            fs->files[i].cap = 0;
            save_bridge_create_file(fs->key, np, (u64)size);
            return 0;
        }
    }
    return MAKERESULT(2, 3002);
}

static Result create_ram_dir(RamFs *fs, const char *path) {
    if (!fs) return MAKERESULT(2, 1);
    char np[128];
    norm_path(path, np, sizeof(np));
    if (strcmp(np, "/") == 0 || find_ram_file(fs, np)) {
        return MAKERESULT(2, 2); /* PathAlreadyExists */
    }
    for (int i = 0; i < MAX_RAM_FILES; i++) {
        if (!fs->files[i].used) {
            fs->files[i].used = true;
            fs->files[i].is_dir = true;
            memcpy(fs->files[i].path, np, sizeof(fs->files[i].path));
            fs->files[i].data = NULL;
            fs->files[i].size = 0;
            fs->files[i].cap = 0;
            save_bridge_create_dir(fs->key, np);
            return 0;
        }
    }
    return MAKERESULT(2, 3002);
}

static Result resize_ram_file(RamFile *f, size_t new_size) {
    if (!f) return MAKERESULT(2, 1);
    if (new_size < f->cap && f->data) {
        memset(f->data + new_size, 0, f->cap - new_size);
    }
    f->size = new_size;
    return 0;
}

static void delete_ram_file(RamFile *f) {
    if (!f || !f->used) return;
    free(f->data);
    memset(f, 0, sizeof(*f));
}

typedef struct {
    u32 total_len;
    u32 stream_off;
    u32 buf_pos;
    u32 buf_len;
    u8 *buf;
} SaveStreamReader;

static bool ssr_read(SaveStreamReader *r, void *dst, size_t need) {
    u8 *out = (u8 *)dst;
    size_t got = 0U;
    while (got < need) {
        if (r->buf_pos >= r->buf_len) {
            if (r->stream_off >= r->total_len) return false;
            u32 avail = r->total_len - r->stream_off;
            u32 chunk = (avail < NX2_SAVE_SRAM_SIZE) ? avail : NX2_SAVE_SRAM_SIZE;
            u32 out_len = 0U;
            u32 brc = save_bridge_exec(SAVE_CMD_LOAD_READ, NULL, 0U, r->stream_off, chunk, &out_len);
            if (brc != 0U || out_len == 0U) return false;
            copy_from_io(r->buf,
                         (const volatile u8 *)(uintptr_t)(g_save_bridge_va + NX2_SAVE_SRAM_OFF),
                         out_len);
            r->stream_off += out_len;
            r->buf_pos = 0U;
            r->buf_len = out_len;
        }
        size_t take = r->buf_len - r->buf_pos;
        if (take > need - got) take = need - got;
        if (out != NULL) {
            memcpy(out + got, r->buf + r->buf_pos, take);
        }
        r->buf_pos += (u32)take;
        got += take;
    }
    return true;
}

static void save_bridge_load_all(void) {
    if (g_save_bridge_va == 0ULL) return;
    g_save_loading = true;

    u32 total_len = 0U;
    u32 brc = save_bridge_exec(SAVE_CMD_LOAD_BEGIN, NULL, 0U, 0U, 0U, &total_len);
    if (brc != 0U || total_len < sizeof(u32)) {
        save_bridge_exec(SAVE_CMD_LOAD_END, NULL, 0U, 0U, 0U, NULL);
        g_save_loading = false;
        dbg("[fs_nx2] save_bridge load_begin failed rc=%u len=%u\n", brc, total_len);
        return;
    }

    SaveStreamReader r;
    memset(&r, 0, sizeof(r));
    r.total_len = total_len;
    r.buf = (u8 *)malloc(NX2_SAVE_SRAM_SIZE);
    if (!r.buf) {
        save_bridge_exec(SAVE_CMD_LOAD_END, NULL, 0U, 0U, 0U, NULL);
        g_save_loading = false;
        dbg("[fs_nx2] save_bridge load OOM\n");
        return;
    }

    u32 saves = 0U, dirs = 0U, files = 0U;
    for (;;) {
        u32 rec_type = SAVE_REC_END;
        if (!ssr_read(&r, &rec_type, sizeof(rec_type)) || rec_type == SAVE_REC_END) {
            break;
        }
        if (rec_type == SAVE_REC_SAVE) {
            Nx2SaveMeta meta;
            if (!ssr_read(&r, &meta, sizeof(meta))) break;
            if (meta.magic == NX2_SAVE_META_MAGIC && meta.version == NX2_SAVE_VERSION) {
                RamFs *fs = get_or_create_ramfs(meta.key, NULL);
                if (fs) {
                    fs->space_id    = meta.space_id;
                    fs->save_type   = meta.save_type;
                    fs->rank        = meta.rank;
                    fs->index       = meta.index;
                    fs->app_id      = meta.app_id;
                    fs->sys_save_id = meta.sys_save_id;
                    fs->size        = meta.size;
                    memcpy(fs->uid, meta.uid, sizeof(fs->uid));
                    memcpy(fs->extra_data, meta.extra_data, sizeof(fs->extra_data));
                    saves++;
                }
            }
        } else if (rec_type == SAVE_REC_DIR) {
            SaveStreamDirRec rec;
            if (!ssr_read(&r, &rec, sizeof(rec))) break;
            rec.path[sizeof(rec.path) - 1U] = '\0';
            RamFs *fs = find_ramfs(rec.key);
            if (fs && R_SUCCEEDED(create_ram_dir(fs, rec.path))) {
                dirs++;
            }
        } else if (rec_type == SAVE_REC_FILE) {
            SaveStreamFileRec rec;
            if (!ssr_read(&r, &rec, sizeof(rec))) break;
            rec.path[sizeof(rec.path) - 1U] = '\0';
            RamFs *fs = find_ramfs(rec.key);
            RamFile *f = NULL;
            if (fs && R_SUCCEEDED(create_ram_file(fs, rec.path, (size_t)rec.file_size))) {
                f = find_ram_file(fs, rec.path);
                files++;
            }
            if (rec.data_len > 0ULL) {
                if (f != NULL && R_SUCCEEDED(ensure_ram_cap(f, (size_t)rec.data_len))) {
                    if (!ssr_read(&r, f->data, (size_t)rec.data_len)) break;
                } else {
                    if (!ssr_read(&r, NULL, (size_t)rec.data_len)) break;
                }
            }
        } else {
            break;
        }
    }

    free(r.buf);
    save_bridge_exec(SAVE_CMD_LOAD_END, NULL, 0U, 0U, 0U, NULL);
    g_save_loading = false;
    dbg("[fs_nx2] save_bridge loaded %u saves, %u files, %u dirs (%u B)\n",
        saves, files, dirs, total_len);
}

static void save_bridge_init(void) {
    u64 va = 0ULL, out_sz = 0ULL;
    Result rc = svcQueryMemoryMapping(&va, &out_sz, NX2_SAVE_BRIDGE_PHYS, NX2_SAVE_BRIDGE_SIZE);
    if (R_FAILED(rc) || va == 0ULL) {
        dbg("[fs_nx2] save_bridge svcQueryMemoryMapping rc=0x%x\n", rc);
        return;
    }
    u32 magic = *(const volatile u32 *)(uintptr_t)(va + SAVE_REG_MAGIC);
    u32 status = *(const volatile u32 *)(uintptr_t)(va + SAVE_REG_STATUS);
    if (magic != NX2_SAVE_MAGIC) {
        dbg("[fs_nx2] save_bridge bad magic=0x%x\n", magic);
        return;
    }
    if (status != 1U) {
        dbg("[fs_nx2] save_bridge disabled (NX2_SAVE_DIR unset)\n");
        return;
    }
    g_save_bridge_va = va;
    dbg("[fs_nx2] save_bridge mapped va=0x%llx\n", (unsigned long long)g_save_bridge_va);
    save_bridge_load_all();
}

/* -------------------------------------------------------------------------- */
/* Session & Domain object table management                                   */
/* -------------------------------------------------------------------------- */
static DomainTable *alloc_domain(ServerCtx *ctx, const FsObj *root_obj) {
    for (int i = 0; i < MAX_DOMAINS; i++) {
        if (!ctx->domains[i].used) {
            memset(&ctx->domains[i], 0, sizeof(ctx->domains[i]));
            ctx->domains[i].used = true;
            ctx->domains[i].refcnt = 1U;
            if (root_obj) {
                ctx->domains[i].objs[1] = *root_obj;
            }
            return &ctx->domains[i];
        }
    }
    return NULL;
}

static s32 add_slot(ServerCtx *ctx, Handle h, int kind, const FsObj *root_obj, DomainTable *dom) {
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
    if (root_obj) {
        ctx->slots[idx].root_obj = *root_obj;
    }
    ctx->slots[idx].dom = dom;
    if (dom) {
        dom->refcnt++;
    }
    return idx;
}

static void remove_slot(ServerCtx *ctx, s32 idx) {
    if (idx < 0 || idx >= ctx->slot_count) return;
    audit_close_obj(&ctx->slots[idx].root_obj, &ctx->slots[idx]);
    if (ctx->slots[idx].dom && ctx->slots[idx].dom->refcnt == 1U) {
        for (u32 oi = 2; oi < MAX_DOM_OBJS; oi++) {
            audit_close_obj(&ctx->slots[idx].dom->objs[oi], &ctx->slots[idx]);
        }
    }
    if (ctx->slots[idx].dom) {
        if (ctx->slots[idx].dom->refcnt > 0U) {
            ctx->slots[idx].dom->refcnt--;
        }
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

static u32 alloc_dom_obj(DomainTable *dom, const FsObj *obj) {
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

static void build_tipc_reply(ServerCtx *ctx, void *tls, u32 req_type, Result rc, u32 num_words, const u32 *words) {
    memset(tls, 0, 0x40);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = req_type,
        .num_data_words = 1U + num_words,
        .num_recv_statics = 2);
    r.recv_list[0] = hipcMakeRecvStatic(ctx->recv_static0, sizeof(ctx->recv_static0));
    r.recv_list[1] = hipcMakeRecvStatic(ctx->recv_static1, sizeof(ctx->recv_static1));
    r.data_words[0] = (u32)rc;
    if (num_words > 0U && words != NULL) {
        memcpy(&r.data_words[1], words, num_words * sizeof(u32));
    }
}

static void build_cmif_reply_full(ServerCtx *ctx, void *tls, bool is_domain, Result res, Handle copy_h,
                                  Handle move_h, u32 out_obj_id, u32 extra_words, const u32 *extra) {
    u32 ncopy = (copy_h != INVALID_HANDLE) ? 1U : 0U;
    u32 nmove = (!is_domain && move_h != INVALID_HANDLE) ? 1U : 0U;
    u32 nobj  = (is_domain && out_obj_id != 0U) ? 1U : 0U;
    u32 dom_words = is_domain ? 4U : 0U;

    HipcRequest pre = hipcMakeRequestInline(tls,
        .type = 0,
        .num_copy_handles = ncopy,
        .num_move_handles = nmove,
        .num_data_words = 1);
    uintptr_t data_off = (uintptr_t)pre.data_words - (uintptr_t)tls;
    uintptr_t aligned_off = (data_off + 15ULL) & ~15ULL;
    u32 pad_u32 = (u32)((aligned_off - data_off) / 4ULL);

    memset(tls, 0, 0x100);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = 0,
        .num_copy_handles = ncopy,
        .num_move_handles = nmove,
        .num_data_words = pad_u32 + dom_words + 4U + extra_words + nobj + 4U,
        .num_recv_statics = 2);
    if (ncopy) {
        r.copy_handles[0] = copy_h;
    }
    if (nmove) {
        r.move_handles[0] = move_h;
    }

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

static void build_cmif_reply_ex(ServerCtx *ctx, void *tls, bool is_domain, Result res, Handle move_h,
                                u32 out_obj_id, u32 extra_words, const u32 *extra) {
    build_cmif_reply_full(ctx, tls, is_domain, res, INVALID_HANDLE, move_h, out_obj_id, extra_words, extra);
}

static void reply_simple(ServerCtx *ctx, void *tls, SessionSlot *slot, Result rc, u32 extra_words, const u32 *extra) {
    build_cmif_reply_ex(ctx, tls, slot->dom != NULL, rc, INVALID_HANDLE, 0U, extra_words, extra);
}

static void reply_copy_handle(ServerCtx *ctx, void *tls, SessionSlot *slot, Result rc, Handle copy_h) {
    build_cmif_reply_full(ctx, tls, slot->dom != NULL, rc, copy_h, INVALID_HANDLE, 0U, 0U, NULL);
}

static void reply_child_obj(ServerCtx *ctx, void *tls, SessionSlot *slot, const FsObj *child) {
    if (slot->dom != NULL) {
        u32 oid = alloc_dom_obj(slot->dom, child);
        if (oid == 0U) {
            build_cmif_reply_ex(ctx, tls, true, MAKERESULT(2, 3003), INVALID_HANDLE, 0U, 0U, NULL);
            return;
        }
        build_cmif_reply_ex(ctx, tls, true, 0U, INVALID_HANDLE, oid, 0U, NULL);
    } else {
        Handle srv = INVALID_HANDLE, cli = INVALID_HANDLE;
        Result rc = svcCreateSession(&srv, &cli, 0U, 0ULL);
        if (R_FAILED(rc)) {
            build_cmif_reply_ex(ctx, tls, false, rc, INVALID_HANDLE, 0U, 0U, NULL);
            return;
        }
        if (add_slot(ctx, srv, SESS_KIND_SESSION, child, NULL) < 0) {
            svcCloseHandle(cli);
            build_cmif_reply_ex(ctx, tls, false, MAKERESULT(2, 3003), INVALID_HANDLE, 0U, 0U, NULL);
            return;
        }
        build_cmif_reply_ex(ctx, tls, false, 0U, cli, 0U, 0U, NULL);
    }
}

/* -------------------------------------------------------------------------- */
/* Incoming buffer / path extractors                                          */
/* -------------------------------------------------------------------------- */
static const char *get_path_arg(const HipcParsedRequest *req, u32 idx) {
    if (req->meta.num_send_statics > idx) {
        return (const char *)hipcGetStaticAddress(&req->data.send_statics[idx]);
    }
    if (req->meta.num_send_buffers > idx) {
        return (const char *)hipcGetBufferAddress(&req->data.send_buffers[idx]);
    }
    return NULL;
}

static void *get_in_buf(const HipcParsedRequest *req, size_t *out_sz) {
    if (req->meta.num_send_buffers > 0) {
        *out_sz = hipcGetBufferSize(&req->data.send_buffers[0]);
        return hipcGetBufferAddress(&req->data.send_buffers[0]);
    }
    if (req->meta.num_send_statics > 0) {
        *out_sz = hipcGetStaticSize(&req->data.send_statics[0]);
        return hipcGetStaticAddress(&req->data.send_statics[0]);
    }
    *out_sz = 0;
    return NULL;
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

/* -------------------------------------------------------------------------- */
/* Command handlers per object type                                           */
/* -------------------------------------------------------------------------- */
static void handle_fsp_srv(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 1: /* SetCurrentProcess */
            if (req->meta.send_pid) {
                slot->client_pid = req->pid;
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;

        case 11: { /* OpenBisFileSystem(u32 bis_id, FspPath) */
            u32 bis_id = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            const char *p = get_path_arg(req, 0);
            bool created = false;
            RamFs *fs = get_or_create_ramfs(0xB150000000000000ULL | bis_id, &created);
            dbg("[fs_nx2] OpenBisFileSystem(id=%u, path='%s') created=%d\n",
                bis_id, p ? p : "", created ? 1 : 0);
            audit_set_fs(fs, "bis", bis_id);
            {
                char ad[224];
                snprintf(ad, sizeof(ad), "bis=%u path='%s' created=%d", bis_id, p ? p : "", created ? 1 : 0);
                audit_evt(req, slot, "open_bis_fs", ad);
            }
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 3002), 0, NULL);
                return;
            }
            FsObj child = { .type = OBJ_FILESYSTEM, .fs = fs };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 12: { /* OpenBisStorage(u32 bis_id) */
            u32 bis_id = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            dbg("[fs_nx2] OpenBisStorage(id=%u)\n", bis_id);
            audit_evt(req, slot, "open_bis_storage", NULL);
            FsObj child = {
                .type = OBJ_STORAGE,
                .rw_data = g_prodinfo_buf,
                .size = sizeof(g_prodinfo_buf),
                .storage_tag = 0xB150000000000000ULL | bis_id,
                .a_src = "bis",
            };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 18: { /* OpenSdCardFileSystem */
            RamFs *fs = get_or_create_ramfs(0x5DCA0000ULL, NULL);
            audit_set_fs(fs, "sdcard", 0ULL);
            audit_evt(req, slot, "open_sdcard_fs", NULL);
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 3002), 0, NULL);
                return;
            }
            FsObj child = { .type = OBJ_FILESYSTEM, .fs = fs };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 100: { /* OpenImageDirectoryFileSystem(u32 image_directory_id) */
            u32 img_id = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            RamFs *fs = get_or_create_ramfs(0x1A6ED100ULL | (u64)img_id, NULL);
            audit_set_fs(fs, "imagedir", img_id);
            { char ad[64]; snprintf(ad, sizeof(ad), "img_dir=%u", img_id); audit_evt(req, slot, "open_imagedir_fs", ad); }
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 3002), 0, NULL);
                return;
            }
            FsObj child = { .type = OBJ_FILESYSTEM, .fs = fs };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 21: { /* DeleteSaveDataFileSystem(u64 save_data_id) */
            u64 save_id = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            RamFs *fs = find_ramfs(save_id);
            dbg("[fs_nx2] DeleteSaveData(id=0x%016llx) found=%d\n",
                (unsigned long long)save_id, fs ? 1 : 0);
            { char ad[96]; snprintf(ad, sizeof(ad), "save=%016llx found=%d", (unsigned long long)save_id, fs ? 1 : 0); audit_evt(req, slot, "delete_save", ad); }
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1002), 0, NULL);
                return;
            }
            delete_ramfs(fs);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 25: { /* DeleteSaveDataFileSystemBySaveDataSpaceId(u8 space_id@0, u64 save_id@8) */
            u64 save_id = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            RamFs *fs = find_ramfs(save_id);
            dbg("[fs_nx2] DeleteSaveDataBySpace(id=0x%016llx) found=%d\n",
                (unsigned long long)save_id, fs ? 1 : 0);
            { char ad[96]; snprintf(ad, sizeof(ad), "save=%016llx found=%d", (unsigned long long)save_id, fs ? 1 : 0); audit_evt(req, slot, "delete_save_by_space", ad); }
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1002), 0, NULL);
                return;
            }
            delete_ramfs(fs);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 28: { /* DeleteSaveDataFileSystemBySaveDataAttribute(u8 space_id@0, SaveDataAttribute@8) */
            u64 save_id = (raw_bytes >= 0x28) ? *(const u64 *)(raw + 0x20) : 0ULL;
            if (save_id == 0ULL && raw_bytes >= 0x10) save_id = *(const u64 *)(raw + 0x08);
            RamFs *fs = find_ramfs(save_id);
            { char ad[96]; snprintf(ad, sizeof(ad), "save=%016llx found=%d", (unsigned long long)save_id, fs ? 1 : 0); audit_evt(req, slot, "delete_save_by_attr", ad); }
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1002), 0, NULL);
                return;
            }
            delete_ramfs(fs);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 22:   /* CreateSaveDataFileSystem(SaveDataAttribute@0, CreationInfo@0x40, MetaInfo@0x80) */
        case 23: { /* CreateSaveDataFileSystemBySystemSaveDataId(SaveDataAttribute@0, CreationInfo@0x40) */
            FsSaveDataAttribute attr = {0};
            if (raw_bytes >= sizeof(FsSaveDataAttribute)) {
                memcpy(&attr, raw, sizeof(attr));
            }
            u64 key = save_key_from_attr(&attr);
            s64 avail_sz = (raw_bytes >= 0x48) ? *(const s64 *)(raw + 0x40) : 0;
            s64 journal_sz = (raw_bytes >= 0x50) ? *(const s64 *)(raw + 0x48) : 0;
            u64 owner_id = (raw_bytes >= 0x60) ? *(const u64 *)(raw + 0x58) : 0ULL;
            u32 flags = (raw_bytes >= 0x64) ? *(const u32 *)(raw + 0x60) : 0U;
            u8 space_id = (raw_bytes >= 0x68) ? raw[0x64] : 0U;
            bool created = false;
            RamFs *fs = (key != 0ULL) ? get_or_create_ramfs(key, &created) : NULL;
            if (fs && created) {
                populate_ramfs_attr(fs, &attr, space_id, avail_sz, journal_sz, owner_id, flags);
            }
            dbg("[fs_nx2] CreateSaveData(cmd=%u id=0x%016llx type=%u) created=%d\n",
                cmd_id, (unsigned long long)key, attr.save_data_type, created ? 1 : 0);
            audit_set_fs(fs, "savedata", attr.system_save_data_id ? attr.system_save_data_id : attr.application_id);
            { char ad[128]; snprintf(ad, sizeof(ad), "cmd=%u save=%016llx type=%u created=%d", cmd_id, (unsigned long long)key, attr.save_data_type, created ? 1 : 0); audit_evt(req, slot, "create_save", ad); }
            reply_simple(ctx, tls, slot, fs ? 0 : MAKERESULT(2, 3002), 0, NULL);
            return;
        }

        case 32: { /* ExtendSaveDataFileSystem(u8 space_id@0, u64 save_id@8, s64 avail@16, s64 journal@24) */
            u8 space_id = (raw_bytes >= 1) ? raw[0] : 0U;
            u64 save_id = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            s64 avail_sz = (raw_bytes >= 24) ? *(const s64 *)(raw + 16) : 0;
            s64 journal_sz = (raw_bytes >= 32) ? *(const s64 *)(raw + 24) : 0;
            RamFs *fs = get_or_create_ramfs(save_id, NULL);
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 3002), 0, NULL);
                return;
            }
            fs->space_id = space_id;
            if (avail_sz > 0) fs->size = (u64)avail_sz;
            memcpy(fs->extra_data + 0x58, &avail_sz, 8);
            memcpy(fs->extra_data + 0x60, &journal_sz, 8);
            save_bridge_save_meta(fs);
            dbg("[fs_nx2] ExtendSaveData(id=0x%016llx avail=0x%llx journal=0x%llx)\n",
                (unsigned long long)save_id, (long long)avail_sz, (long long)journal_sz);
            { char ad[128]; snprintf(ad, sizeof(ad), "save=%016llx avail=0x%llx", (unsigned long long)save_id, (long long)avail_sz); audit_evt(req, slot, "extend_save", ad); }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 37: { /* CreateSaveDataFileSystemWithCreationInfo2(InBuffer SaveDataCreationInfo2) */
            size_t in_sz = 0;
            const u8 *in = (const u8 *)get_in_buf(req, &in_sz);
            if (!in || in_sz < 0x70) {
                dbg("[fs_nx2] CreateSaveData2 bad buffer in=%p sz=%zu\n", in, in_sz);
                reply_simple(ctx, tls, slot, MAKERESULT(2, 6001), 0, NULL);
                return;
            }
            u8 space_id = in[0];
            u64 app_id = *(const u64 *)(in + 0x10);
            u64 save_id = *(const u64 *)(in + 0x20);
            u64 key = (save_id != 0ULL) ? save_id : app_id;
            s64 avail_sz = *(const s64 *)(in + 0x48);
            s64 journal_sz = *(const s64 *)(in + 0x50);
            u64 owner_id = *(const u64 *)(in + 0x60);
            u32 flags = *(const u32 *)(in + 0x68);

            FsSaveDataAttribute attr = {0};
            attr.application_id = app_id;
            attr.system_save_data_id = save_id;
            attr.save_data_type = in[0x01];

            bool created = false;
            RamFs *fs = get_or_create_ramfs(key, &created);
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 3002), 0, NULL);
                return;
            }
            if (created) {
                populate_ramfs_attr(fs, &attr, space_id, avail_sz, journal_sz, owner_id, flags);
            }
            dbg("[fs_nx2] CreateSaveData2(id=0x%016llx avail=0x%llx journal=0x%llx) created=%d\n",
                (unsigned long long)key, (long long)avail_sz, (long long)journal_sz,
                created ? 1 : 0);
            audit_set_fs(fs, "savedata", save_id ? save_id : app_id);
            { char ad[128]; snprintf(ad, sizeof(ad), "save=%016llx avail=0x%llx created=%d", (unsigned long long)key, (long long)avail_sz, created ? 1 : 0); audit_evt(req, slot, "create_save2", ad); }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 51:   /* OpenSaveDataFileSystem */
        case 52: { /* OpenSaveDataFileSystemBySystemSaveDataId */
            u8 space_id = (raw_bytes >= 1) ? raw[0] : 0U;
            FsSaveDataAttribute attr = {0};
            if (raw_bytes >= 8 + sizeof(FsSaveDataAttribute)) {
                memcpy(&attr, raw + 8, sizeof(attr));
            } else if (raw_bytes >= 0x28) {
                memcpy(&attr, raw + 8, 0x20);
            }
            u64 save_id = save_key_from_attr(&attr);
            if (save_id == 0ULL && raw_bytes >= 0x10) save_id = *(const u64 *)(raw + 0x08);
            RamFs *fs = find_ramfs(save_id);
            if (!fs) {
                dbg("[fs_nx2] OpenSaveData(cmd=%u space=%u id=0x%016llx) -> SaveDataNotFound\n",
                    cmd_id, space_id, (unsigned long long)save_id);
                { char ad[128]; snprintf(ad, sizeof(ad), "cmd=%u space=%u save=%016llx result=NotFound app=%016llx", cmd_id, space_id, (unsigned long long)save_id, (unsigned long long)attr.application_id); audit_evt(req, slot, "open_save", ad); }
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1002), 0, NULL);
                return;
            }
            dbg("[fs_nx2] OpenSaveData(cmd=%u space=%u id=0x%016llx) -> OK\n",
                cmd_id, space_id, (unsigned long long)save_id);
            audit_set_fs(fs, "savedata", attr.system_save_data_id ? attr.system_save_data_id : attr.application_id);
            { char ad[128]; snprintf(ad, sizeof(ad), "cmd=%u space=%u save=%016llx result=OK app=%016llx", cmd_id, space_id, (unsigned long long)save_id, (unsigned long long)attr.application_id); audit_evt(req, slot, "open_save", ad); }
            FsObj child = { .type = OBJ_FILESYSTEM, .fs = fs };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 67: { /* FindSaveDataWithFilter(u8 space_id@0, FsSaveDataFilter@8) -> (s64 count, OutBuffer<FsSaveDataInfo>) */
            u8 space_id = (raw_bytes >= 1) ? raw[0] : 0xFFU;
            FsSaveDataFilter filter = {0};
            if (raw_bytes >= 8 + sizeof(FsSaveDataFilter)) {
                memcpy(&filter, raw + 8, sizeof(filter));
            }
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            if (out && buf_sz > 0) {
                memset(out, 0, buf_sz);
            }
            s64 written = 0;
            size_t cap = (out && buf_sz >= sizeof(FsSaveDataInfo)) ? (buf_sz / sizeof(FsSaveDataInfo)) : 0;
            for (int i = 0; i < MAX_RAM_FS && (size_t)written < cap; i++) {
                RamFs *fs = &g_ram_fs[i];
                if (!fs->used) continue;
                if (space_id != 0xFFU && space_id != 0U && fs->space_id != space_id) continue;
                if (filter.filter_by_application_id && fs->app_id != filter.attr.application_id) continue;
                if (filter.filter_by_save_data_type && fs->save_type != filter.attr.save_data_type) continue;
                if (filter.filter_by_system_save_data_id && fs->sys_save_id != filter.attr.system_save_data_id) continue;
                if (filter.filter_by_user_id && memcmp(fs->uid, filter.attr.uid.uid, 16) != 0) continue;
                if (filter.filter_by_index && fs->index != filter.attr.save_data_index) continue;

                FsSaveDataInfo info = {0};
                info.save_data_id = fs->key;
                info.save_data_space_id = fs->space_id;
                info.save_data_type = fs->save_type;
                memcpy(info.uid.uid, fs->uid, 16);
                info.system_save_data_id = fs->sys_save_id ? fs->sys_save_id : fs->key;
                info.application_id = fs->app_id;
                info.size = fs->size;
                info.save_data_index = fs->index;
                info.save_data_rank = fs->rank;
                memcpy(out + (size_t)written * sizeof(FsSaveDataInfo), &info, sizeof(info));
                written++;
            }
            dbg("[fs_nx2] FindSaveDataWithFilter(space=%u app=%d sys=%d) -> %lld\n",
                space_id, filter.filter_by_application_id ? 1 : 0,
                filter.filter_by_system_save_data_id ? 1 : 0, (long long)written);
            { char ad[96]; snprintf(ad, sizeof(ad), "space=%u count=%lld", space_id, (long long)written); audit_evt(req, slot, "find_save", ad); }
            u32 words[2];
            memcpy(words, &written, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 57: { /* ReadSaveDataFileSystemExtraDataBySaveDataSpaceId(u8 space_id, u64 save_data_id) */
            u8 space_id = (raw_bytes >= 1) ? raw[0] : 0U;
            u64 save_id = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            (void)space_id;
            RamFs *fs = find_ramfs(save_id);
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1002), 0, NULL);
                return;
            }
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            if (out && buf_sz > 0) {
                memset(out, 0, buf_sz);
                size_t n = buf_sz < sizeof(fs->extra_data) ? buf_sz : sizeof(fs->extra_data);
                memcpy(out, fs->extra_data, n);
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 58: { /* ReadSaveDataFileSystemExtraData(u64 save_data_id) */
            u64 save_id = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            RamFs *fs = find_ramfs(save_id);
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1002), 0, NULL);
                return;
            }
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            if (out && buf_sz > 0) {
                memset(out, 0, buf_sz);
                size_t n = buf_sz < sizeof(fs->extra_data) ? buf_sz : sizeof(fs->extra_data);
                memcpy(out, fs->extra_data, n);
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 59:   /* WriteSaveDataFileSystemExtraData(u64 save_data_id, u8 space_id, InBuffer) */
        case 66: { /* WriteSaveDataFileSystemExtraDataWithMask */
            u64 save_id = (raw_bytes >= 8) ? *(const u64 *)raw : 0ULL;
            if (save_id < 0x100ULL && raw_bytes >= 16) {
                save_id = *(const u64 *)(raw + 8);
            }
            RamFs *fs = get_or_create_ramfs(save_id, NULL);
            if (!fs) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 3002), 0, NULL);
                return;
            }
            size_t in_sz = 0;
            const u8 *in = (const u8 *)get_in_buf(req, &in_sz);
            if (in && in_sz > 0) {
                size_t n = in_sz < sizeof(fs->extra_data) ? in_sz : sizeof(fs->extra_data);
                memcpy(fs->extra_data, in, n);
                save_bridge_save_meta(fs);
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 60: /* OpenSaveDataInfoReader */
        case 61: { /* OpenSaveDataInfoReaderBySaveDataSpaceId */
            FsObj child = { .type = OBJ_SAVE_READER };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 200:   /* OpenDataStorageByCurrentProcess */
        case 210: { /* Switch 2 (23.0.0+) OpenDataStorageByCurrentProcessForBatchRead */
            init_empty_romfs();
            u64 pid = req->meta.send_pid ? req->pid : slot->client_pid;
            u64 tid = fs_lookup_program_id(pid);
            if (tid != 0ULL && g_pack_va != 0ULL) {
                const SysdataPackEntry *match = NULL;
                for (u32 i = 0; i < g_pack_hdr.count; i++) {
                    const SysdataPackEntry *e = &g_pack_hdr.entries[i];
                    if (e->data_id == tid) {
                        match = e;
                        break;
                    }
                }
                if (match && match->offset <= SYSDATA_PACK_SIZE &&
                    match->size <= SYSDATA_PACK_SIZE - match->offset) {
                    dbg("[fs_nx2] OpenDataStorageByCurrentProcess PACK HIT cmd=%u pid=%llu tid=0x%016llx size=0x%llx\n",
                        cmd_id, (unsigned long long)pid, (unsigned long long)tid,
                        (unsigned long long)match->size);
                    { char ad[224]; snprintf(ad, sizeof(ad), "src=sysdata_pack dataid=%016llx pack_off=0x%llx size=0x%llx host=nx2_dump_23_0_1/nx2_romfs_dump/%s/%016llx.romfs",
                        (unsigned long long)tid, (unsigned long long)match->offset, (unsigned long long)match->size, audit_romfs_dir(tid), (unsigned long long)tid); audit_evt(req, slot, "open_data_cur", ad); }
                    FsObj child = {
                        .type = OBJ_STORAGE,
                        .ro_data = (const u8 *)(uintptr_t)(g_pack_va + match->offset),
                        .size = (size_t)match->size,
                        .storage_tag = tid,
                        .is_io_ro = true,
                        .a_src = "pack",
                    };
                    reply_child_obj(ctx, tls, slot, &child);
                    return;
                }
            }
            dbg("[fs_nx2] OpenDataStorageByCurrentProcess(cmd=%u pid=%llu tid=0x%016llx) -> empty_romfs\n",
                cmd_id, (unsigned long long)pid, (unsigned long long)tid);
            { char ad[128]; snprintf(ad, sizeof(ad), "src=empty_romfs cmd=%u tid=%016llx", cmd_id, (unsigned long long)tid); audit_evt(req, slot, "open_data_cur", ad); }
            FsObj child = {
                .type = OBJ_STORAGE,
                .ro_data = g_empty_romfs,
                .size = sizeof(g_empty_romfs),
                .storage_tag = 0xCAFE000000000000ULL | (((u64)cmd_id & 0xFFFFULL) << 16) | (pid & 0xFFFFULL),
                .a_src = "empty",
            };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 202: { /* OpenDataStorageByDataId(u8 storage_id, u64 data_id) */
            u32 storage_id = (raw_bytes >= 1) ? raw[0] : 0U;
            u64 data_id = (raw_bytes >= 16) ? *(const u64 *)(raw + 8) : 0ULL;
            if (g_pack_va != 0ULL) {
                const SysdataPackEntry *match = NULL;
                for (u32 i = 0; i < g_pack_hdr.count; i++) {
                    const SysdataPackEntry *e = &g_pack_hdr.entries[i];
                    if (e->data_id == data_id || (e->data_id & 0xFFFFULL) == (data_id & 0xFFFFULL)) {
                        match = e;
                        if (e->data_id == data_id) break;
                    }
                }
                if (match && match->offset <= SYSDATA_PACK_SIZE &&
                    match->size <= SYSDATA_PACK_SIZE - match->offset) {
                    dbg("[fs_nx2] OpenDataStorageByDataId PACK HIT storage=%u id=0x%016llx size=0x%llx\n",
                        storage_id, (unsigned long long)data_id, (unsigned long long)match->size);
                    { char ad[224]; snprintf(ad, sizeof(ad), "src=sysdata_pack storage=%u dataid=%016llx pack_off=0x%llx size=0x%llx host=nx2_dump_23_0_1/nx2_romfs_dump/%s/%016llx.romfs",
                        storage_id, (unsigned long long)data_id, (unsigned long long)match->offset, (unsigned long long)match->size, audit_romfs_dir(data_id), (unsigned long long)data_id); audit_evt(req, slot, "open_data_dsid", ad); }
                    FsObj child = {
                        .type = OBJ_STORAGE,
                        .ro_data = (const u8 *)(uintptr_t)(g_pack_va + match->offset),
                        .size = (size_t)match->size,
                        .storage_tag = data_id,
                        .is_io_ro = true,
                        .a_src = "pack",
                    };
                    reply_child_obj(ctx, tls, slot, &child);
                    return;
                }
            }
            const u8 *start = NULL, *end = NULL;
            switch ((u32)(data_id & 0xFFFFULL)) {
                case 0x0809U: start = g_romfs_0809; end = g_romfs_0809_end; break;
                case 0x080eU: start = g_romfs_080e; end = g_romfs_080e_end; break;
                case 0x0810U: start = g_romfs_0810; end = g_romfs_0810_end; break;
                case 0x0818U: start = g_romfs_0818; end = g_romfs_0818_end; break;
                case 0x0834U: start = g_romfs_0834; end = g_romfs_0834_end; break;
                case 0x0858U: start = g_romfs_0858; end = g_romfs_0858_end; break;
                case 0x0866U: start = g_romfs_0866; end = g_romfs_0866_end; break;
                default: break;
            }
            if (!start) {
                dbg("[fs_nx2] OpenDataStorageByDataId MISS storage=%u id=0x%016llx\n",
                    storage_id, (unsigned long long)data_id);
                { char ad[128]; snprintf(ad, sizeof(ad), "result=MISS storage=%u dataid=%016llx", storage_id, (unsigned long long)data_id); audit_evt(req, slot, "open_data_dsid", ad); }
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            size_t sz = (size_t)(end - start);
            dbg("[fs_nx2] OpenDataStorageByDataId HIT storage=%u id=0x%016llx size=0x%zx\n",
                storage_id, (unsigned long long)data_id, sz);
            { char ad[224]; snprintf(ad, sizeof(ad), "src=embedded_romfs storage=%u dataid=%016llx size=0x%zx host=nx2_dump_23_0_1/nx2_romfs_dump/sysdata/%016llx.romfs", storage_id, (unsigned long long)data_id, sz, (unsigned long long)data_id); audit_evt(req, slot, "open_data_dsid", ad); }
            FsObj child = {
                .type = OBJ_STORAGE,
                .ro_data = start,
                .size = sz,
                .storage_tag = data_id,
                .a_src = "embedded",
            };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 400: { /* OpenDeviceOperator */
            FsObj child = { .type = OBJ_DEVOP };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 500:  /* OpenSdCardDetectionEventNotifier */
        case 501:  /* OpenGameCardDetectionEventNotifier */
        case 502:  /* Switch 2 card/storage detection IEventNotifier (ns) */
        case 503:  /* Switch 2 detection IEventNotifier (ns, 0x89f8 -> 0x12710+0x9890) */
        case 510: { /* OpenSystemDataUpdateEventNotifier */
            FsObj child = { .type = OBJ_EVENT_NOTIFIER };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 38:   /* Switch 2 SD unmount/cache nop (ns, 0 outputs) */
        case 39:   /* Switch 2 SD nop (0 outputs) */
        case 611:  /* SetCurrentPosixTimeWithTimeDifference */
        case 620:  /* SetSdCardEncryptionSeed(u128) */
        case 630:  /* SetSdCardAccessibility(bool) */
        case 1003: /* DisableAutoSaveDataCreation */
        case 1004: /* SetGlobalAccessLogMode */
        case 1400: /* Switch 2 bool setter (0 outputs) */
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;

        case 631: { /* IsSdCardAccessible() -> bool */
            u32 v = 1U;
            reply_simple(ctx, tls, slot, 0, 1, &v);
            return;
        }

        case 800: { /* Switch 2 erpt/am query (nx2_erpt 0x290c0): 256B recv buf -> rc=0 */
            size_t out_sz = 0;
            void *out = get_out_buf(req, &out_sz);
            if (out && out_sz > 0) memset(out, 0, out_sz);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 1005:   /* GetGlobalAccessLogMode */
        case 1021: { /* Switch 2 bool getter (erpt) */
            u32 mode = 0U;
            reply_simple(ctx, tls, slot, 0, 1, &mode);
            return;
        }

        case 1009: { /* GetErrorInfo (nx2_erpt 0x29860) -> 128B zeroed */
            u32 zeros[32] = {0};
            reply_simple(ctx, tls, slot, 0, 32, zeros);
            return;
        }

        default: {
            u64 pid = req->meta.send_pid ? req->pid : slot->client_pid;
            dbg("[fs_nx2] UNHANDLED fsp-srv cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)pid);
            { char ad[64]; snprintf(ad, sizeof(ad), "cmd=%u raw=%u", cmd_id, raw_bytes); audit_evt(req, slot, "unhandled_fsp_cmd", ad); }
            reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
            return;
        }
    }
}

static void handle_storage(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           FsObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* Read(s64 offset, s64 size) */
            s64 offset = (raw_bytes >= 8)  ? *(const s64 *)(raw + 0) : 0;
            s64 req_sz = (raw_bytes >= 16) ? *(const s64 *)(raw + 8) : 0;
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            if (offset < 0 || req_sz < 0) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 6001), 0, NULL);
                return;
            }
            if ((obj->storage_tag >> 48) == 0xB150U || (obj->storage_tag >> 48) == 0xCAFEU) {
                dbg("[fs_nx2] Storage Read(tag=0x%llx off=0x%llx sz=0x%llx)\n",
                    (unsigned long long)obj->storage_tag,
                    (long long)offset, (long long)req_sz);
            }
            if (req_sz == 0) {
                reply_simple(ctx, tls, slot, 0, 0, NULL);
                return;
            }
            if (!out) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 6001), 0, NULL);
                return;
            }
            size_t to_copy = (size_t)req_sz;
            if (to_copy > buf_sz) to_copy = buf_sz;
            const u8 *src = obj->rw_data ? obj->rw_data : obj->ro_data;
            if ((size_t)offset < obj->size && src) {
                size_t avail = obj->size - (size_t)offset;
                size_t n = to_copy < avail ? to_copy : avail;
                if (obj->is_io_ro) {
                    copy_from_io(out, (const volatile u8 *)(src + offset), n);
                } else {
                    memcpy(out, src + offset, n);
                }
                if (to_copy > n) memset(out + n, 0, to_copy - n);
                obj->a_ops++;
                obj->a_bytes_r += (u64)n;
            } else {
                memset(out, 0, to_copy);
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 1: { /* Write(s64 offset, s64 size) */
            s64 offset = (raw_bytes >= 8)  ? *(const s64 *)(raw + 0) : 0;
            s64 req_sz = (raw_bytes >= 16) ? *(const s64 *)(raw + 8) : 0;
            size_t buf_sz = 0;
            const u8 *in = (const u8 *)get_in_buf(req, &buf_sz);
            if (obj->rw_data && in && offset >= 0 && req_sz >= 0 && (size_t)offset < obj->size) {
                size_t n = (size_t)req_sz;
                if (n > buf_sz) n = buf_sz;
                if (n > obj->size - (size_t)offset) n = obj->size - (size_t)offset;
                memcpy(obj->rw_data + offset, in, n);
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 2: { /* Flush */
            /* Debug aid: on flush, snapshot the in-RAM file to the host so
             * LogManager-written crash records become inspectable offline.
             * Enabled by NX2_FSDUMP=<path-substring>. */
            const char *filt = getenv("NX2_FSDUMP");
            if (filt && obj->rw_data && obj->size > 0 &&
                obj->a_path[0] && strstr(obj->a_path, filt)) {
                char host[256];
                const char *base = strrchr(obj->a_path, '/');
                snprintf(host, sizeof(host), "/tmp/nxboot/fsdump_%s.bin",
                         base && base[1] ? base + 1 : obj->a_path);
                FILE *fp = fopen(host, "wb");
                if (fp) {
                    fwrite(obj->rw_data, 1, (size_t)obj->size, fp);
                    fclose(fp);
                    dbg("[fs_nx2] FSDUMP '%s' -> %s (%lld B)\n", obj->a_path, host, (long long)obj->size);
                }
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }
        case 3: /* SetSize */
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;

        case 4: { /* GetSize -> s64 */
            u64 sz = (u64)obj->size;
            u32 words[2];
            memcpy(words, &sz, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 5: { /* OperateRange -> 64B zeros */
            u32 zeros[16] = {0};
            reply_simple(ctx, tls, slot, 0, 16, zeros);
            return;
        }

        case 10: { /* Switch 2 (23.0.0+) IStorageForBatchRead::BatchRead */
            size_t in_sz = 0;
            const u8 *in_buf = (const u8 *)get_in_buf(req, &in_sz);
            u32 nrecv = req->meta.num_recv_buffers;
            dbg("[fs_nx2] Storage BatchRead(tag=0x%llx nrecv=%u in_sz=%zu raw_bytes=%u)\n",
                (unsigned long long)obj->storage_tag, nrecv, in_sz, raw_bytes);
            const u8 *src = obj->rw_data ? obj->rw_data : obj->ro_data;
            for (u32 i = 0; i < nrecv; i++) {
                u8 *out = (u8 *)hipcGetBufferAddress(&req->data.recv_buffers[i]);
                size_t out_sz = hipcGetBufferSize(&req->data.recv_buffers[i]);
                if (!out || out_sz == 0) continue;
                s64 off = -1;
                if (in_buf && (size_t)(i + 1U) * sizeof(s64) <= in_sz) {
                    memcpy(&off, in_buf + (size_t)i * sizeof(s64), sizeof(s64));
                }
                if (off >= 0 && (size_t)off < obj->size && src) {
                    size_t avail = obj->size - (size_t)off;
                    size_t n = out_sz < avail ? out_sz : avail;
                    if (obj->is_io_ro) {
                        copy_from_io(out, (const volatile u8 *)(src + off), n);
                    } else {
                        memcpy(out, src + off, n);
                    }
                    if (out_sz > n) memset(out + n, 0, out_sz - n);
                    obj->a_ops++;
                    obj->a_bytes_r += (u64)n;
                } else {
                    memset(out, 0, out_sz);
                }
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        default:
            dbg("[fs_nx2] UNHANDLED IStorage cmd=%u\n", cmd_id);
            reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
            return;
    }
}

static void handle_filesystem(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              FsObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    RamFs *fs = obj->fs;
    switch (cmd_id) {
        case 0: { /* CreateFile(u32 option @0, s64 size @8) [Switch 2: cmd renumbered 1->0, struct unchanged] */
            const char *p = get_path_arg(req, 0);
            u32 option = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            s64 sz = (raw_bytes >= 16) ? *(const s64 *)(raw + 8) : 0;
            Result rc = (sz >= 0) ? create_ram_file(fs, p, (size_t)sz) : MAKERESULT(2, 6001);
            dbg("[fs_nx2] FS::CreateFile('%s', sz=%lld opt=%u) rc=0x%x\n", p ? p : "", (long long)sz, option, rc);
            {
                char ad[320]; char fd[96];
                audit_fs_detail(obj, fd, sizeof(fd));
                snprintf(ad, sizeof(ad), "path='%s' sz=%lld rc=0x%x %s", p ? p : "", (long long)sz, rc, fd);
                audit_evt(req, slot, "fs_create_file", ad);
            }
            reply_simple(ctx, tls, slot, rc, 0, NULL);
            return;
        }

        case 1: { /* DeleteFile */
            const char *p = get_path_arg(req, 0);
            RamFile *f = find_ram_file(fs, p);
            if (!f || f->is_dir) {
                dbg("[fs_nx2] FS::DeleteFile('%s') -> PathNotFound\n", p ? p : "");
                { char ad[320]; char fd[96]; audit_fs_detail(obj, fd, sizeof(fd)); snprintf(ad, sizeof(ad), "path='%s' result=NotFound %s", p ? p : "", fd); audit_evt(req, slot, "fs_delete_file", ad); }
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            { char ad[320]; char fd[96]; audit_fs_detail(obj, fd, sizeof(fd)); snprintf(ad, sizeof(ad), "path='%s' %s", f->path, fd); audit_evt(req, slot, "fs_delete_file", ad); }
            save_bridge_delete_file(fs->key, f->path);
            delete_ram_file(f);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 2: { /* CreateDirectory */
            const char *p = get_path_arg(req, 0);
            Result rc = create_ram_dir(fs, p);
            { char ad[320]; char fd[96]; audit_fs_detail(obj, fd, sizeof(fd)); snprintf(ad, sizeof(ad), "path='%s' rc=0x%x %s", p ? p : "", rc, fd); audit_evt(req, slot, "fs_create_dir", ad); }
            reply_simple(ctx, tls, slot, rc, 0, NULL);
            return;
        }

        case 3:  /* DeleteDirectory */
        case 4:  /* DeleteDirectoryRecursively */
        case 13: { /* CleanDirectoryRecursively */
            const char *p = get_path_arg(req, 0);
            char np[128];
            norm_path(p, np, sizeof(np));
            size_t nlen = strlen(np);
            bool is_root = (strcmp(np, "/") == 0);
            if (is_root && cmd_id != 13) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            for (int i = 0; i < MAX_RAM_FILES; i++) {
                RamFile *e = &fs->files[i];
                if (!e->used) continue;
                if (is_root) {
                    delete_ram_file(e);
                } else if (strcmp(e->path, np) == 0) {
                    if (cmd_id != 13) delete_ram_file(e);
                } else if (strncmp(e->path, np, nlen) == 0 && e->path[nlen] == '/') {
                    delete_ram_file(e);
                }
            }
            save_bridge_delete_tree(fs->key, np, (cmd_id == 13U) || is_root);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 10: /* Commit */
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;

        case 5: { /* RenameFile */
            const char *oldp = get_path_arg(req, 0);
            const char *newp = get_path_arg(req, 1);
            RamFile *f = find_ram_file(fs, oldp);
            if (!f || f->is_dir || !newp) {
                dbg("[fs_nx2] FS::RenameFile('%s' -> '%s') -> PathNotFound\n",
                    oldp ? oldp : "", newp ? newp : "");
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            char np[128];
            char old_np[128];
            norm_path(newp, np, sizeof(np));
            snprintf(old_np, sizeof(old_np), "%s", f->path);
            RamFile *dst = find_ram_file(fs, np);
            if (dst && dst != f) {
                delete_ram_file(dst);
            }
            memcpy(f->path, np, sizeof(f->path));
            save_bridge_rename_path(fs->key, old_np, np);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 6: { /* RenameDirectory */
            const char *oldp = get_path_arg(req, 0);
            const char *newp = get_path_arg(req, 1);
            if (!oldp || !newp) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            char onp[128], nnp[128];
            norm_path(oldp, onp, sizeof(onp));
            norm_path(newp, nnp, sizeof(nnp));
            size_t olen = strlen(onp);
            for (int i = 0; i < MAX_RAM_FILES; i++) {
                RamFile *e = &fs->files[i];
                if (!e->used) continue;
                if (strcmp(e->path, onp) == 0) {
                    snprintf(e->path, sizeof(e->path), "%s", nnp);
                } else if (strncmp(e->path, onp, olen) == 0 && e->path[olen] == '/') {
                    char tmp[128];
                    snprintf(tmp, sizeof(tmp), "%s%s", nnp, e->path + olen);
                    snprintf(e->path, sizeof(e->path), "%s", tmp);
                }
            }
            save_bridge_rename_path(fs->key, onp, nnp);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 7: { /* GetEntryType */
            const char *p = get_path_arg(req, 0);
            char np[128];
            norm_path(p, np, sizeof(np));
            if (strcmp(np, "/") == 0) {
                u32 t = FsDirEntryType_Dir;
                reply_simple(ctx, tls, slot, 0, 1, &t);
                return;
            }
            RamFile *f = find_ram_file(fs, np);
            if (!f) {
                dbg("[fs_nx2] FS::GetEntryType('%s') -> PathNotFound\n", np);
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            u32 t = f->is_dir ? FsDirEntryType_Dir : FsDirEntryType_File;
            reply_simple(ctx, tls, slot, 0, 1, &t);
            return;
        }

        case 8: { /* OpenFile(u32 mode) */
            const char *p = get_path_arg(req, 0);
            RamFile *f = find_ram_file(fs, p);
            if (!f || f->is_dir) {
                dbg("[fs_nx2] FS::OpenFile('%s') -> PathNotFound\n", p ? p : "");
                { char ad[320]; char fd[96]; audit_fs_detail(obj, fd, sizeof(fd)); snprintf(ad, sizeof(ad), "path='%s' result=NotFound %s", p ? p : "", fd); audit_evt(req, slot, "fs_open_file", ad); }
                reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
                return;
            }
            dbg("[fs_nx2] FS::OpenFile('%s', sz=%zu) -> OK\n", f->path, f->size);
            {
                char ad[320]; char fd[96];
                audit_fs_detail(obj, fd, sizeof(fd));
                snprintf(ad, sizeof(ad), "path='%s' sz=%zu %s", f->path, f->size, fd);
                audit_evt(req, slot, "fs_open_file", ad);
            }
            FsObj child = { .type = OBJ_FILE, .fs = fs, .file = f, .a_path = "", };
            snprintf(child.a_path, sizeof(child.a_path), "%.*s",
                     (int)(sizeof(child.a_path) - 1), f->path);
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 9: { /* OpenDirectory(u32 mode) */
            const char *p = get_path_arg(req, 0);
            u32 mode = (raw_bytes >= 4) ? *(const u32 *)raw : (FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles);
            if ((mode & (FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles)) == 0U) {
                mode |= (FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles);
            }
            { char ad[320]; char fd[96]; audit_fs_detail(obj, fd, sizeof(fd)); snprintf(ad, sizeof(ad), "path='%s' %s", p ? p : "", fd); audit_evt(req, slot, "fs_open_dir", ad); }
            FsObj child = { .type = OBJ_DIRECTORY, .fs = fs, .dir_cursor = 0, .dir_mode = mode };
            norm_path(p, child.a_path, sizeof(child.a_path));
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }

        case 11: /* GetFreeSpaceSize */
        case 12: { /* GetTotalSpaceSize */
            u64 sz = 64ULL * 1024ULL * 1024ULL;
            u32 words[2];
            memcpy(words, &sz, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 14: { /* GetFileTimeStampRaw */
            u32 zeros[8] = {0};
            reply_simple(ctx, tls, slot, 0, 8, zeros);
            return;
        }

        default:
            dbg("[fs_nx2] UNHANDLED IFileSystem cmd=%u\n", cmd_id);
            reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
            return;
    }
}

static void handle_file(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                        FsObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    RamFile *f = obj->file;
    if (!f || !f->used) {
        reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
        return;
    }
    switch (cmd_id) {
        case 0: { /* Read(u32 option @0, s64 offset @8, s64 size @16) */
            s64 offset = (raw_bytes >= 16) ? *(const s64 *)(raw + 8)  : 0;
            s64 req_sz = (raw_bytes >= 24) ? *(const s64 *)(raw + 16) : 0;
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            if (!out || offset < 0 || req_sz < 0) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 6001), 0, NULL);
                return;
            }
            u64 bytes_read = 0;
            if ((size_t)offset < f->size) {
                size_t avail = f->size - (size_t)offset;
                size_t n = (size_t)req_sz;
                if (n > avail) n = avail;
                if (n > buf_sz) n = buf_sz;
                size_t backed = 0;
                if (f->data && (size_t)offset < f->cap) {
                    size_t bav = f->cap - (size_t)offset;
                    backed = (n < bav) ? n : bav;
                    memcpy(out, f->data + offset, backed);
                }
                if (n > backed) {
                    memset(out + backed, 0, n - backed);
                }
                bytes_read = (u64)n;
            }
            obj->a_ops++;
            obj->a_bytes_r += bytes_read;
#ifdef NX2_FS_AUDIT
            audit_op_evt(req, slot, obj, "fs_read", offset, req_sz, (s64)bytes_read);
#endif
            u32 words[2];
            memcpy(words, &bytes_read, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 1: { /* Write(u32 option @0, s64 offset @8, s64 size @16) */
            s64 offset = (raw_bytes >= 16) ? *(const s64 *)(raw + 8)  : 0;
            s64 req_sz = (raw_bytes >= 24) ? *(const s64 *)(raw + 16) : 0;
            size_t buf_sz = 0;
            const u8 *in = (const u8 *)get_in_buf(req, &buf_sz);
            if (!in || offset < 0 || req_sz < 0) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 6001), 0, NULL);
                return;
            }
            size_t n = (size_t)req_sz;
            if (n > buf_sz) n = buf_sz;
            size_t end_off = (size_t)offset + n;
            if (n && end_off > f->cap) {
                Result rc = ensure_ram_cap(f, end_off);
                if (R_FAILED(rc)) {
                    reply_simple(ctx, tls, slot, rc, 0, NULL);
                    return;
                }
            }
            if (end_off > f->size) {
                f->size = end_off;
            }
            if (n && f->data) {
                memcpy(f->data + offset, in, n);
                if (obj->fs) {
                    save_bridge_write_chunk(obj->fs->key, f->path, (u64)offset, in, n);
                }
            }
            if (strstr(f->path, "log")) {
                /* LogManager ring file: surface written record text on serial. */
                char view[0x201];
                size_t c = 0;
                size_t lim = n < 0x200 ? n : 0x200;
                for (size_t q = 0; q < lim; q++) {
                    u8 ch = f->data[offset + q];
                    view[c++] = (ch >= 0x20 && ch <= 0x7e) ? (char)ch : '.';
                }
                view[c] = '\0';
                dbg("[fs_nx2] LOGWRITE off=%lld n=%zu: %s\n", (long long)offset, n, view);
            }
            obj->a_ops++;
            obj->a_bytes_w += (u64)n;
#ifdef NX2_FS_AUDIT
            audit_op_evt(req, slot, obj, "fs_write", offset, req_sz, (s64)n);
#endif
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 2: { /* Flush */
            const char *filt = getenv("NX2_FSDUMP");
            if (filt && f->data && f->size > 0 && strstr(f->path, filt)) {
                char host[256];
                const char *base = strrchr(f->path, '/');
                snprintf(host, sizeof(host), "/tmp/nxboot/fsdump_%s.bin",
                         base && base[1] ? base + 1 : f->path);
                FILE *fp = fopen(host, "wb");
                if (fp) {
                    fwrite(f->data, 1, f->size, fp);
                    fclose(fp);
                    dbg("[fs_nx2] FSDUMP '%s' -> %s (%zu B)\n", f->path, host, f->size);
                }
            }
            static char s_last_erpt[40];
            size_t plen = strlen(f->path);
            if (plen == 37U && f->path[0] == '/' && f->path[9] == '-' && f->path[14] == '-' &&
                f->size >= 64U && f->data != NULL && strcmp(s_last_erpt, f->path) != 0) {
                memcpy(s_last_erpt, f->path, 38U);
                char hdr[65];
                for (size_t i = 0; i < 32U; i++) {
                    static const char hx[] = "0123456789abcdef";
                    u8 b = f->data[i];
                    hdr[i * 2U] = hx[b >> 4];
                    hdr[i * 2U + 1U] = hx[b & 0xFU];
                }
                hdr[64] = '\0';
                dbg("[fs_nx2] ERPT_FLUSH '%s' sz=%zu hdr=%s\n", f->path, f->size, hdr);
                u32 lines = 0U;
                size_t i = 0U;
                while (i < f->size && lines < 24U) {
                    if (f->data[i] >= 0x20U && f->data[i] <= 0x7EU) {
                        size_t st = i;
                        while (i < f->size && f->data[i] >= 0x20U && f->data[i] <= 0x7EU) i++;
                        size_t len = i - st;
                        if (len >= 4U) {
                            char buf[64];
                            size_t c = (len < 60U) ? len : 60U;
                            memcpy(buf, f->data + st, c);
                            buf[c] = '\0';
                            char low[64];
                            for (size_t k = 0; k <= c; k++) {
                                char ch = buf[k];
                                low[k] = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
                            }
                            bool want_hex = strstr(low, "err") || strstr(low, "res") ||
                                            strstr(low, "code") || strstr(low, "prog") ||
                                            strstr(low, "abort") || strstr(low, "fatal") ||
                                            strstr(low, "trace") || strstr(low, "addr") ||
                                            strstr(low, "pc");
                            if (want_hex) {
                                char hxbuf[33];
                                size_t hn = (f->size - i < 16U) ? (f->size - i) : 16U;
                                for (size_t k = 0; k < hn; k++) {
                                    static const char hx[] = "0123456789abcdef";
                                    u8 b = f->data[i + k];
                                    hxbuf[k * 2U] = hx[b >> 4];
                                    hxbuf[k * 2U + 1U] = hx[b & 0xFU];
                                }
                                hxbuf[hn * 2U] = '\0';
                                dbg("[fs_nx2] ERPT@0x%zx '%s' +%s\n", st, buf, hxbuf);
                            } else {
                                dbg("[fs_nx2] ERPT@0x%zx '%s'\n", st, buf);
                            }
                            lines++;
                        }
                    } else {
                        i++;
                    }
                }
            }
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 3: { /* SetSize(s64 size) */
            s64 sz = (raw_bytes >= 8) ? *(const s64 *)raw : 0;
            Result rc = (sz >= 0) ? resize_ram_file(f, (size_t)sz) : MAKERESULT(2, 6001);
            if (R_SUCCEEDED(rc) && obj->fs) {
                save_bridge_set_size(obj->fs->key, f->path, (u64)sz);
            }
            reply_simple(ctx, tls, slot, rc, 0, NULL);
            return;
        }

        case 4: { /* GetSize */
            u64 sz = (u64)f->size;
            u32 words[2];
            memcpy(words, &sz, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 5: { /* OperateRange */
            u32 zeros[16] = {0};
            reply_simple(ctx, tls, slot, 0, 16, zeros);
            return;
        }

        default:
            dbg("[fs_nx2] UNHANDLED IFile cmd=%u\n", cmd_id);
            reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
            return;
    }
}

static bool dir_child_match(const FsObj *obj, const RamFile *f, const char **out_name) {
    if (!obj || !f || !f->used) return false;
    u32 mode = obj->dir_mode;
    if ((mode & (FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles)) == 0U) {
        mode |= (FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles);
    }
    if (f->is_dir && !(mode & FsDirOpenMode_ReadDirs)) return false;
    if (!f->is_dir && !(mode & FsDirOpenMode_ReadFiles)) return false;

    const char *dir = (obj->a_path[0] != '\0') ? obj->a_path : "/";
    if (strcmp(dir, "/") == 0) {
        if (f->path[0] != '/' || f->path[1] == '\0') return false;
        const char *name = f->path + 1;
        if (strchr(name, '/') != NULL) return false;
        if (out_name) *out_name = name;
        return true;
    }

    size_t dlen = strlen(dir);
    if (strncmp(f->path, dir, dlen) != 0 || f->path[dlen] != '/' || f->path[dlen + 1] == '\0') {
        return false;
    }
    const char *name = f->path + dlen + 1;
    if (strchr(name, '/') != NULL) return false;
    if (out_name) *out_name = name;
    return true;
}

static void handle_directory(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             FsObj *obj, u32 cmd_id) {
    RamFs *fs = obj->fs;
    switch (cmd_id) {
        case 0: { /* Read -> s64 entries_read */
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            if (!out) {
                reply_simple(ctx, tls, slot, MAKERESULT(2, 6001), 0, NULL);
                return;
            }
            size_t max_entries = buf_sz / sizeof(FsDirectoryEntry);
            size_t written = 0;
            FsDirectoryEntry *ents = (FsDirectoryEntry *)out;
            while (fs && obj->dir_cursor < MAX_RAM_FILES && written < max_entries) {
                RamFile *f = &fs->files[obj->dir_cursor++];
                const char *nm = NULL;
                if (dir_child_match(obj, f, &nm)) {
                    memset(&ents[written], 0, sizeof(FsDirectoryEntry));
                    snprintf(ents[written].name, sizeof(ents[written].name), "%s", nm);
                    ents[written].type = f->is_dir ? FsDirEntryType_Dir : FsDirEntryType_File;
                    ents[written].file_size = (obj->dir_mode & FsDirOpenMode_NoFileSize) ? 0 : (s64)f->size;
                    written++;
                }
            }
            u64 cnt = (u64)written;
            u32 words[2];
            memcpy(words, &cnt, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 1: { /* GetEntryCount -> s64 */
            u64 cnt = 0;
            if (fs) {
                for (int i = 0; i < MAX_RAM_FILES; i++) {
                    if (dir_child_match(obj, &fs->files[i], NULL)) cnt++;
                }
            }
            u32 words[2];
            memcpy(words, &cnt, sizeof(words));
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        default:
            reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
            return;
    }
}

static void fill_prng_bytes(u8 *out, size_t len) {
    static u32 g_rng = 0x23015EEDu;
    if (!out || len == 0) return;
    for (size_t i = 0; i < len; i++) {
        g_rng ^= g_rng << 13;
        g_rng ^= g_rng >> 17;
        g_rng ^= g_rng << 5;
        out[i] = (u8)(g_rng & 0xFFu);
    }
}

static void handle_spl_mig(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                           u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetRandomBytes */
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            fill_prng_bytes(out, buf_sz);
            dbg("[spl:mig] GetRandomBytes(sz=%zu)\n", buf_sz);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 1: { /* GetConfig(u32 item) -> u64 */
            u32 item = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            u64 val = (item == 5U) ? 1ULL : 0ULL;
            u32 words[2];
            memcpy(words, &val, sizeof(words));
            dbg("[spl:mig] GetConfig(item=%u) -> %llu\n", item, (unsigned long long)val);
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 2: { /* 13B device/model ID */
            u32 words[4] = {0};
            dbg("[spl:mig] cmd=2 -> 16B zeros\n");
            reply_simple(ctx, tls, slot, 0, 4, words);
            return;
        }

        case 3: { /* IsDevelopment() -> u8 */
            u32 dev = 0U;
            dbg("[spl:mig] IsDevelopment() -> 0\n");
            reply_simple(ctx, tls, slot, 0, 1, &dev);
            return;
        }

        case 4: { /* u32 */
            u32 val = 0U;
            dbg("[spl:mig] cmd=4 -> 0\n");
            reply_simple(ctx, tls, slot, 0, 1, &val);
            return;
        }

        case 8000: { /* u32 */
            u32 val = 0U;
            dbg("[spl:mig] cmd=8000 -> 0\n");
            reply_simple(ctx, tls, slot, 0, 1, &val);
            return;
        }

        default:
            dbg("[spl:mig] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(26, 1), 0, NULL);
            return;
    }
}

static void handle_spl_es(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                          u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    switch (cmd_id) {
        case 0: { /* GetRandomBytes */
            size_t buf_sz = 0;
            u8 *out = (u8 *)get_out_buf(req, &buf_sz);
            fill_prng_bytes(out, buf_sz);
            dbg("[spl:es] GetRandomBytes(sz=%zu)\n", buf_sz);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }

        case 1: { /* GetConfig(u32 item) -> u64 */
            u32 item = (raw_bytes >= 4) ? *(const u32 *)raw : 0U;
            u64 val = (item == 5U) ? 1ULL : 0ULL;
            u32 words[2];
            memcpy(words, &val, sizeof(words));
            dbg("[spl:es] GetConfig(item=%u) -> %llu\n", item, (unsigned long long)val);
            reply_simple(ctx, tls, slot, 0, 2, words);
            return;
        }

        case 2: { /* 13B device/model ID */
            u32 words[4] = {0};
            reply_simple(ctx, tls, slot, 0, 4, words);
            return;
        }

        case 3: { /* IsDevelopment() -> u8 */
            u32 dev = 0U;
            reply_simple(ctx, tls, slot, 0, 1, &dev);
            return;
        }

        case 4:
        case 8000: {
            u32 val = 0U;
            reply_simple(ctx, tls, slot, 0, 1, &val);
            return;
        }

        default:
            dbg("[spl:es] UNHANDLED cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(26, 1), 0, NULL);
            return;
    }
}

static void rtc_reply(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 req_type, Result rc, u32 nw, const u32 *words) {
    if (req_type >= 16U) {
        build_tipc_reply(ctx, tls, req_type, rc, nw, words);
    } else {
        reply_simple(ctx, tls, slot, rc, nw, words);
    }
}

static void handle_rtc(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req, u32 req_type, u32 cmd_id, u32 raw_words) {
    switch (cmd_id) {
        case 0: { /* GetRtcTime -> s64 */
            u64 freq = armGetSystemTickFreq();
            if (freq == 0ULL) freq = 1000000000ULL;
            u64 t = 1796083200ULL + (svcGetSystemTick() / freq);
            u32 words[2];
            memcpy(words, &t, sizeof(words));
            dbg("[rtc] GetRtcTime(type=%u) -> %llu\n", req_type, (unsigned long long)t);
            rtc_reply(ctx, tls, slot, req_type, 0, 2, words);
            return;
        }

        case 1: /* SetRtcTime */
            dbg("[rtc] SetRtcTime\n");
            rtc_reply(ctx, tls, slot, req_type, 0, 0, NULL);
            return;

        case 2: { /* GetRtcResetDetected -> bool/u32 */
            u32 det = 0U;
            dbg("[rtc] GetRtcResetDetected -> 0\n");
            rtc_reply(ctx, tls, slot, req_type, 0, 1, &det);
            return;
        }

        case 3: /* ClearRtcResetDetected */
            rtc_reply(ctx, tls, slot, req_type, 0, 0, NULL);
            return;

        case 14: { /* GetLog/Query(out buf, u32) -> u64 count = 0 (nx2_eclct 0x4aad0) */
            if (req && req->meta.num_recv_buffers > 0U && req->data.recv_buffers) {
                void *ob = hipcGetBufferAddress(&req->data.recv_buffers[0]);
                size_t bsz = hipcGetBufferSize(&req->data.recv_buffers[0]);
                if (ob && bsz > 0) memset(ob, 0, bsz);
            }
            u32 z[2] = { 0U, 0U };
            rtc_reply(ctx, tls, slot, req_type, 0, 2U, z);
            return;
        }

        case 15: /* u32 in -> void (nx2_eclct 0x4a660) */
            rtc_reply(ctx, tls, slot, req_type, 0, 0U, NULL);
            return;

        default:
            dbg("[rtc] UNHANDLED type=%u cmd=%u raw_words=%u\n", req_type, cmd_id, raw_words);
            rtc_reply(ctx, tls, slot, req_type, MAKERESULT(128, 1), 0, NULL);
            return;
    }
}

static void handle_event_notifier(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id) {
    if (cmd_id == 0U) { /* GetEventHandle -> Copy<KReadableEvent> */
        if (g_sysdata_rev == INVALID_HANDLE) {
            Result rc = svcCreateEvent(&g_sysdata_wev, &g_sysdata_rev);
            if (R_FAILED(rc)) {
                dbg("[fs_nx2] svcCreateEvent failed: 0x%x\n", rc);
                reply_simple(ctx, tls, slot, rc, 0, NULL);
                return;
            }
        }
        reply_copy_handle(ctx, tls, slot, 0, g_sysdata_rev);
        return;
    }
    dbg("[fs_nx2] UNHANDLED IEventNotifier cmd=%u\n", cmd_id);
    reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
}

static void handle_device_operator(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                                   u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    (void)raw;
    switch (cmd_id) {
        case 0: { /* IsSdCardInserted */
            u32 v = 1U;
            reply_simple(ctx, tls, slot, 0, 1, &v);
            return;
        }
        case 1:   /* GetSdCardSpeedMode */
        case 4:   /* GetSdCardProtectedAreaSize */
        case 101: { /* GetMmcSpeedMode */
            u32 v[2] = {0U, 0U};
            reply_simple(ctx, tls, slot, 0, 2, v);
            return;
        }
        case 3: { /* GetSdCardUserAreaSize */
            u32 v[2] = {0U, 1U}; /* 0x100000000ULL = 4 GiB */
            reply_simple(ctx, tls, slot, 0, 2, v);
            return;
        }
        case 2:   /* GetSdCardCid */
        case 100: /* GetMmcCid */
        case 114: { /* GetMmcExtendedCsd */
            size_t buf_sz = 0;
            void *out = get_out_buf(req, &buf_sz);
            if (out && buf_sz) memset(out, 0, buf_sz);
            reply_simple(ctx, tls, slot, 0, 0, NULL);
            return;
        }
        case 112: { /* GetMmcPatrolCount */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1, &v);
            return;
        }
        case 200: { /* IsGameCardInserted */
            u32 v = 0U;
            reply_simple(ctx, tls, slot, 0, 1, &v);
            return;
        }
        case 202: { /* GetGameCardHandle */
            reply_simple(ctx, tls, slot, MAKERESULT(2, 2500), 0, NULL);
            return;
        }
        case 800: { /* Switch 2 IDeviceOperator sub-object (ns, vtable 0x3f7728) */
            FsObj child = { .type = OBJ_DEVOP_SUB };
            reply_child_obj(ctx, tls, slot, &child);
            return;
        }
        default:
            dbg("[fs_nx2] UNHANDLED IDeviceOperator cmd=%u raw_bytes=%u pid=%llu\n",
                cmd_id, raw_bytes, (unsigned long long)req->pid);
            reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
            return;
    }
}

static void handle_devop_sub(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             u32 cmd_id, u32 raw_bytes) {
    if (cmd_id == 0U) { /* IsInserted() -> bool (0 = no SD Express card, skips SD NCM mount) */
        u32 v = 0U;
        reply_simple(ctx, tls, slot, 0, 1, &v);
        return;
    }
    if (cmd_id == 10U) { /* Open child port object (ns, vtable 0x3f7828) */
        FsObj child = { .type = OBJ_DEVOP_PORT };
        reply_child_obj(ctx, tls, slot, &child);
        return;
    }
    if (cmd_id == 20U) { /* Switch 2 IDevOpSub -> OBJ_DEVOP_DEV (nx2_erpt 0x26170) */
        FsObj child = { .type = OBJ_DEVOP_DEV };
        reply_child_obj(ctx, tls, slot, &child);
        return;
    }
    dbg("[fs_nx2] UNHANDLED IDevOpSub cmd=%u raw_bytes=%u pid=%llu\n",
        cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
}

static void handle_devop_port(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                              u32 cmd_id, u32 raw_bytes) {
    if (cmd_id == 1U) { /* Switch 2 setter (ns, 0 outputs) */
        reply_simple(ctx, tls, slot, 0, 0, NULL);
        return;
    }
    if (cmd_id == 10U || cmd_id == 20U || cmd_id == 21U) { /* nx2_erpt 0x26c20/0x27040/0x27260: recv buf + u64 */
        size_t out_sz = 0;
        void *out = get_out_buf(req, &out_sz);
        if (out && out_sz > 0) memset(out, 0, out_sz);
        u32 z[2] = {0U, 0U};
        reply_simple(ctx, tls, slot, 0, 2, z);
        return;
    }
    if (cmd_id == 11U) { /* nx2_erpt 0x26e20: recv buf + 2x u64 */
        size_t out_sz = 0;
        void *out = get_out_buf(req, &out_sz);
        if (out && out_sz > 0) memset(out, 0, out_sz);
        u32 z[4] = {0U, 0U, 0U, 0U};
        reply_simple(ctx, tls, slot, 0, 4, z);
        return;
    }
    dbg("[fs_nx2] UNHANDLED IDevOpPort cmd=%u raw_bytes=%u pid=%llu\n",
        cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
}

static void handle_devop_dev(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                             u32 cmd_id, u32 raw_bytes) {
    if (cmd_id == 10U) { /* Switch 2 IDevOpDev -> vtable 0xa00a0 (nx2_erpt 0x260d0) */
        FsObj child = { .type = OBJ_DEVOP_PORT };
        reply_child_obj(ctx, tls, slot, &child);
        return;
    }
    dbg("[fs_nx2] UNHANDLED IDevOpDev cmd=%u raw_bytes=%u pid=%llu\n",
        cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
}

static void handle_save_reader(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                               u32 cmd_id, u32 raw_bytes) {
    if (cmd_id == 0U) { /* ReadSaveDataInfo -> s64 count = 0 */
        u32 z[2] = {0U, 0U};
        reply_simple(ctx, tls, slot, 0, 2, z);
        return;
    }
    dbg("[fs_nx2] UNHANDLED ISaveDataInfoReader cmd=%u raw_bytes=%u pid=%llu\n",
        cmd_id, raw_bytes, (unsigned long long)req->pid);
    reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL);
}

/* nx2:hlp: LaunchProgram relay for clients that cannot call pm:shell safely
   (notably nx2_loader: pm answers LaunchProgram by calling back into the
   nx2:ldr port hosted by that same process). The pm:shell call runs on a
   dedicated fs thread so no synchronous caller->fs->pm->caller wait cycle
   ever forms.
   cmd 0: in u64 program_id -> queues the launch, replies immediately.
   cmd 1: -> out u32 done, Result rc carries pm:shell rc, out words[2]=pid. */
static struct {
    volatile u32 busy;   /* relay thread is running */
    volatile u32 done;   /* result valid */
    Result rc;
    u64 tid;
    u64 pid;
} g_hlp;

static void hlp_relay_thread(void *arg) {
    (void)arg;
    u64 tid = g_hlp.tid;
    Service pmsh = {0};
    Result rc = smGetService(&pmsh, "pm:shell");
    dbg("[aux_nx2] nx2:hlp relay LPX tid=0x%016llx sm rc=0x%x\n", (unsigned long long)tid, rc);
    if (R_SUCCEEDED(rc)) {
        struct { u32 flags; u32 pad; u64 program_id; u8 storage; u8 pad2[7]; u8 extra[64]; } in;
        memset(&in, 0, sizeof(in));
        in.flags = 9U;
        in.program_id = tid;
        u64 pid = 0ULL;
        rc = serviceDispatchInOut(&pmsh, 11, in, pid);
        serviceClose(&pmsh);
        g_hlp.pid = pid;
    }
    g_hlp.rc = rc;
    g_hlp.done = 1U;
    g_hlp.busy = 0U;
    dbg("[aux_nx2] nx2:hlp relay done tid=0x%016llx rc=0x%x pid=%llu\n",
        (unsigned long long)tid, rc, (unsigned long long)g_hlp.pid);
}

static void handle_hlp(ServerCtx *ctx, void *tls, SessionSlot *slot, u32 cmd_id,
                       const u8 *raw, u32 raw_bytes) {
    if (cmd_id == 0U) {
        if (raw_bytes < 8U || g_hlp.busy) {
            reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0, NULL);
            return;
        }
        u64 tid = 0ULL;
        memcpy(&tid, raw, 8);
        g_hlp.tid = tid;
        g_hlp.done = 0U;
        g_hlp.pid = 0ULL;
        g_hlp.busy = 1U;
        Thread th;
        Result rc_t = threadCreate(&th, hlp_relay_thread, NULL, NULL, 0x2000, 26, 2);
        if (R_FAILED(rc_t)) {
            g_hlp.busy = 0U;
            reply_simple(ctx, tls, slot, rc_t, 0, NULL);
            return;
        }
        threadStart(&th);
        dbg("[aux_nx2] nx2:hlp queued tid=0x%016llx\n", (unsigned long long)tid);
        reply_simple(ctx, tls, slot, 0, 0, NULL);
        return;
    }
    if (cmd_id == 1U) {
        if (!g_hlp.done) {
            reply_simple(ctx, tls, slot, MAKERESULT(7, 102) /*busy*/, 0, NULL);
            return;
        }
        u32 words[3];
        words[0] = 1U; /* done */
        memcpy(&words[1], &g_hlp.pid, 8);
        reply_simple(ctx, tls, slot, g_hlp.rc, 3U, words);
        return;
    }
    reply_simple(ctx, tls, slot, MAKERESULT(15, 1), 0, NULL);
}

static void dispatch_object(ServerCtx *ctx, void *tls, SessionSlot *slot, const HipcParsedRequest *req,
                            FsObj *obj, u32 cmd_id, const u8 *raw, u32 raw_bytes) {
    static u32 s_req_trace = 0;
    if (s_req_trace < 1500U) { s_req_trace++; dbg("[fs_req] t=%u cmd=%u rb=%u ndw=%u\n", (u32)obj->type, cmd_id, raw_bytes, req->meta.num_data_words); }
    switch (obj->type) {
        case OBJ_FSP_SRV:    handle_fsp_srv(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_STORAGE:    handle_storage(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_FILESYSTEM: handle_filesystem(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_FILE:       handle_file(ctx, tls, slot, req, obj, cmd_id, raw, raw_bytes); break;
        case OBJ_DIRECTORY:  handle_directory(ctx, tls, slot, req, obj, cmd_id); break;
        case OBJ_SPL_MIG:    handle_spl_mig(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_SPL_ES:     handle_spl_es(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_RTC:        handle_rtc(ctx, tls, slot, req, req->meta.type, cmd_id, raw_bytes / 4U); break;
        case OBJ_EVENT_NOTIFIER: handle_event_notifier(ctx, tls, slot, cmd_id); break;
        case OBJ_DEVOP:      handle_device_operator(ctx, tls, slot, req, cmd_id, raw, raw_bytes); break;
        case OBJ_DEVOP_SUB:  handle_devop_sub(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_DEVOP_PORT:  handle_devop_port(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_SAVE_READER: handle_save_reader(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_DEVOP_DEV:   handle_devop_dev(ctx, tls, slot, req, cmd_id, raw_bytes); break;
        case OBJ_HLP:        handle_hlp(ctx, tls, slot, cmd_id, raw, raw_bytes); break;
        default:             reply_simple(ctx, tls, slot, MAKERESULT(2, 1), 0, NULL); break;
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
        Result rc = svcReplyAndReceive(&idx, handles, ctx->slot_count, reply_target, UINT64_MAX);
        reply_target = INVALID_HANDLE;

        if (rc == MAKERESULT(1, 123)) { /* SessionClosed */
            if (idx >= 0 && idx < ctx->slot_count && ctx->slots[idx].kind == SESS_KIND_SESSION) {
                remove_slot(ctx, idx);
            }
            continue;
        }
        if (R_FAILED(rc) || idx < 0 || idx >= ctx->slot_count) {
            dbg("[%s] svcReplyAndReceive rc=0x%x slots=%d idx=%d\n",
                ctx->label, rc, ctx->slot_count, idx);
            continue;
        }

        SessionSlot *slot = &ctx->slots[idx];
        if (slot->kind != SESS_KIND_SESSION) {
            Handle sess = INVALID_HANDLE;
            if (R_SUCCEEDED(svcAcceptSession(&sess, slot->handle))) {
                ObjType ot = OBJ_FSP_SRV;
                if (slot->kind == SESS_KIND_SPLMIG_PORT ||
                           slot->kind == SESS_KIND_SPL_PORT ||
                           slot->kind == SESS_KIND_SPLSSL_PORT ||
                           slot->kind == SESS_KIND_CSRNG_PORT) {
                    ot = OBJ_SPL_MIG;
                } else if (slot->kind == SESS_KIND_SPLES_PORT ||
                           slot->kind == SESS_KIND_SPLDA_PORT ||
                           slot->kind == SESS_KIND_SPLLDN_PORT ||
                           slot->kind == SESS_KIND_SPLLRP_PORT) {
                    ot = OBJ_SPL_ES;
                } else if (slot->kind == SESS_KIND_RTC_PORT) {
                    ot = OBJ_RTC;
                } else if (slot->kind == SESS_KIND_HLP_PORT) {
                    ot = OBJ_HLP;
                }
                FsObj root = { .type = ot };
                add_slot(ctx, sess, SESS_KIND_SESSION, &root, NULL);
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

        if (type == 5U || type == 7U) { /* Control / ControlWithContext */
            CmifInHeader *sfci = req.data.data_words
                ? (CmifInHeader *)cmifGetAlignedDataStart(req.data.data_words, tls)
                : NULL;
            u32 ctrl_cmd = (sfci && sfci->magic == CMIF_IN_HEADER_MAGIC) ? sfci->command_id : 0xFFFFFFFFU;
            const u8 *cargs = sfci ? (const u8 *)(sfci + 1) : NULL;

            if (ctrl_cmd == 0U) { /* ConvertCurrentObjectToDomain */
                if (!slot->dom) {
                    slot->dom = alloc_domain(ctx, &slot->root_obj);
                }
                if (slot->dom) {
                    u32 oid = 1U;
                    build_cmif_reply_ex(ctx, tls, false, 0, INVALID_HANDLE, 0U, 1U, &oid);
                } else {
                    build_cmif_reply_ex(ctx, tls, false, MAKERESULT(2, 3003), INVALID_HANDLE, 0U, 0U, NULL);
                }
            } else if (ctrl_cmd == 1U) { /* CopyFromCurrentDomain */
                u32 oid = cargs ? *(const u32 *)cargs : 0U;
                FsObj target = (slot->dom && oid < MAX_DOM_OBJS)
                    ? slot->dom->objs[oid]
                    : (FsObj){ .type = OBJ_NONE };
                Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
                Result rcc = (target.type != OBJ_NONE) ? svcCreateSession(&nsrv, &ncli, 0U, 0ULL) : MAKERESULT(10, 200);
                if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, SESS_KIND_SESSION, &target, NULL) >= 0) {
                    build_cmif_reply_ex(ctx, tls, false, 0, ncli, 0U, 0U, NULL);
                } else {
                    if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                    build_cmif_reply_ex(ctx, tls, false, R_FAILED(rcc) ? rcc : MAKERESULT(2, 3003), INVALID_HANDLE, 0U, 0U, NULL);
                }
            } else if (ctrl_cmd == 2U || ctrl_cmd == 4U) { /* CloneCurrentObject / Ex */
                Handle nsrv = INVALID_HANDLE, ncli = INVALID_HANDLE;
                Result rcc = svcCreateSession(&nsrv, &ncli, 0U, 0ULL);
                if (R_SUCCEEDED(rcc) && add_slot(ctx, nsrv, SESS_KIND_SESSION, &slot->root_obj, slot->dom) >= 0) {
                    build_cmif_reply_ex(ctx, tls, false, 0, ncli, 0U, 0U, NULL);
                } else {
                    if (ncli != INVALID_HANDLE) svcCloseHandle(ncli);
                    build_cmif_reply_ex(ctx, tls, false, R_FAILED(rcc) ? rcc : MAKERESULT(2, 3003), INVALID_HANDLE, 0U, 0U, NULL);
                }
            } else if (ctrl_cmd == 3U) { /* QueryPointerBufferSize */
                u32 sz = RECV_STATIC_SZ;
                build_cmif_reply_ex(ctx, tls, false, 0, INVALID_HANDLE, 0U, 1U, &sz);
            } else {
                build_cmif_reply_ex(ctx, tls, false, 0, INVALID_HANDLE, 0U, 0U, NULL);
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
                        audit_close_obj(&slot->dom->objs[oid], slot);
                        memset(&slot->dom->objs[oid], 0, sizeof(slot->dom->objs[oid]));
                    }
                    reply_simple(ctx, tls, slot, 0, 0, NULL);
                } else {
                    CmifInHeader *sfci = (CmifInHeader *)(dom + 1);
                    u32 cmd_id = (sfci->magic == CMIF_IN_HEADER_MAGIC) ? sfci->command_id : 0xFFFFFFFFU;
                    const u8 *raw = (const u8 *)(sfci + 1);
                    uintptr_t end_p = (uintptr_t)(req.data.data_words + req.meta.num_data_words);
                    u32 raw_bytes = ((uintptr_t)raw < end_p) ? (u32)(end_p - (uintptr_t)raw) : 0U;
                    FsObj *obj = (oid < MAX_DOM_OBJS) ? &slot->dom->objs[oid] : NULL;
                    if (!obj || obj->type == OBJ_NONE) {
                        reply_simple(ctx, tls, slot, MAKERESULT(10, 200), 0, NULL);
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
            if (slot->root_obj.type == OBJ_RTC) {
                handle_rtc(ctx, tls, slot, &req, type, type - 16U, req.meta.num_data_words);
            } else if ((slot->root_obj.type == OBJ_SPL_MIG || slot->root_obj.type == OBJ_SPL_ES) && type == 16U) {
                size_t buf_sz = 0;
                u8 *out = (u8 *)get_out_buf(&req, &buf_sz);
                fill_prng_bytes(out, buf_sz);
                dbg("[csrng/spl] TIPC GetRandomBytes(sz=%zu)\n", buf_sz);
                build_tipc_reply(ctx, tls, type, 0, 0, NULL);
            } else {
                dbg("[%s] UNHANDLED TIPC obj=%d type=%u\n", ctx->label, slot->root_obj.type, type);
                build_tipc_reply(ctx, tls, type, MAKERESULT(10, 1), 0, NULL);
            }
            reply_target = slot->handle;
            continue;
        }

        reply_simple(ctx, tls, slot, 0, 0, NULL);
        reply_target = slot->handle;
    }
}

static void aux_server_thread(void *arg) {
    (void)arg;
    dbg("[aux_nx2] auxiliary thread ready (spl* + csrng + rtc)\n");
    run_server_loop(&g_aux_ctx);
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    svcSleepThread(50000000ULL);
    hosversionSet(MAKEHOSVERSION(23, 0, 1));
#ifdef NX2_FS_AUDIT
    g_audit_tick0 = svcGetSystemTick();
    dbg("[fsaudit] BEGIN t=0 build=fs_nx2 trace\n");
#endif

    {
        u64 va = 0, out_sz = 0;
        Result rc_map = svcQueryMemoryMapping(&va, &out_sz, SYSDATA_PACK_PHYS, SYSDATA_PACK_SIZE);
        if (R_SUCCEEDED(rc_map) && va != 0ULL) {
            copy_from_io((u8 *)&g_pack_hdr, (const volatile u8 *)(uintptr_t)va, sizeof(g_pack_hdr));
            if (g_pack_hdr.magic == SYSDATA_PACK_MAGIC && g_pack_hdr.count <= SYSDATA_PACK_MAX) {
                g_pack_va = va;
                dbg("[fs_nx2] sysdata pack mapped va=0x%llx count=%u\n",
                    (unsigned long long)g_pack_va, g_pack_hdr.count);
#ifdef NX2_FS_AUDIT
                for (u32 i = 0; i < g_pack_hdr.count; i++) {
                    dbg("[fsaudit] pack_entry idx=%u dataid=%016llx off=0x%llx size=0x%llx host=nx2_dump_23_0_1/nx2_romfs_dump/%s/%016llx.romfs\n",
                        (unsigned)i,
                        (unsigned long long)g_pack_hdr.entries[i].data_id,
                        (unsigned long long)g_pack_hdr.entries[i].offset,
                        (unsigned long long)g_pack_hdr.entries[i].size,
                        audit_romfs_dir(g_pack_hdr.entries[i].data_id),
                        (unsigned long long)g_pack_hdr.entries[i].data_id);
                }
#endif
            } else {
                dbg("[fs_nx2] sysdata pack bad header magic=0x%x count=%u\n",
                    g_pack_hdr.magic, g_pack_hdr.count);
                memset(&g_pack_hdr, 0, sizeof(g_pack_hdr));
            }
        } else {
            dbg("[fs_nx2] svcQueryMemoryMapping sysdata rc=0x%x\n", rc_map);
        }
    }

    save_bridge_init();

    Result rc_sm = smInitialize();
    if (R_FAILED(rc_sm)) {
        dbg("[fs_nx2] smInitialize failed: 0x%x\n", rc_sm);
        return 1;
    }

    Handle fsp_port = INVALID_HANDLE, spl_port = INVALID_HANDLE;
    Handle spl_gen_port = INVALID_HANDLE, rtc_port = INVALID_HANDLE;
    Handle spl_ssl_port = INVALID_HANDLE, csrng_port = INVALID_HANDLE, spl_es_port = INVALID_HANDLE;
    Handle spl_da_port = INVALID_HANDLE, spl_ldn_port = INVALID_HANDLE, spl_lrp_port = INVALID_HANDLE;
    Result rc_fsp     = smRegisterService(&fsp_port, smEncodeName("fsp-srv"), false, 64);
    Result rc_spl     = smRegisterService(&spl_port, smEncodeName("spl:mig"), false, 8);
    Result rc_spl_gen = smRegisterService(&spl_gen_port, smEncodeName("spl:"), false, 8);
    Result rc_rtc     = smRegisterService(&rtc_port, smEncodeName("rtc"), false, 8);
    Result rc_spl_ssl = smRegisterService(&spl_ssl_port, smEncodeName("spl:ssl"), false, 8);
    Result rc_csrng   = smRegisterService(&csrng_port, smEncodeName("csrng"), false, 16);
    Result rc_spl_es  = smRegisterService(&spl_es_port, smEncodeName("spl:es"), false, 8);
    Result rc_spl_da  = smRegisterService(&spl_da_port, smEncodeName("spl:da"), false, 8);
    Result rc_spl_ldn = smRegisterService(&spl_ldn_port, smEncodeName("spl:ldn"), false, 8);
    Result rc_spl_lrp = smRegisterService(&spl_lrp_port, smEncodeName("spl:lrp"), false, 8);
    Handle hlp_port = INVALID_HANDLE;
    Result rc_hlp = smRegisterService(&hlp_port, smEncodeName("nx2:hlp"), false, 4);
    if (R_FAILED(rc_fsp) || R_FAILED(rc_spl) || R_FAILED(rc_spl_gen) ||
        R_FAILED(rc_rtc) || R_FAILED(rc_spl_ssl) || R_FAILED(rc_csrng) || R_FAILED(rc_spl_es) ||
        R_FAILED(rc_spl_da) || R_FAILED(rc_spl_ldn) || R_FAILED(rc_spl_lrp)) {
        dbg("[fs_nx2] smRegisterService failed: fsp=0x%x splm=0x%x spl=0x%x rtc=0x%x spls=0x%x csrng=0x%x sples=0x%x splda=0x%x splldn=0x%x spllrp=0x%x\n",
            rc_fsp, rc_spl, rc_spl_gen, rc_rtc, rc_spl_ssl, rc_csrng, rc_spl_es, rc_spl_da, rc_spl_ldn, rc_spl_lrp);
        return 1;
    }

    add_slot(&g_fsp_ctx, fsp_port, SESS_KIND_FSP_PORT, NULL, NULL);
#ifdef NX2_FS_AUDIT
    {
        static const struct { u64 id; const u8 *s; const u8 *e; } emb[] = {
            { 0x0400000000000809ULL, g_romfs_0809, g_romfs_0809_end },
            { 0x040000000000080eULL, g_romfs_080e, g_romfs_080e_end },
            { 0x0400000000000810ULL, g_romfs_0810, g_romfs_0810_end },
            { 0x0400000000000818ULL, g_romfs_0818, g_romfs_0818_end },
            { 0x0400000000000834ULL, g_romfs_0834, g_romfs_0834_end },
            { 0x0400000000000858ULL, g_romfs_0858, g_romfs_0858_end },
            { 0x0400000000000866ULL, g_romfs_0866, g_romfs_0866_end },
        };
        for (u32 i = 0; i < sizeof(emb) / sizeof(emb[0]); i++) {
            dbg("[fsaudit] embedded_romfs id=%016llx size=%zu host=nx2_dump_23_0_1/nx2_romfs_dump/sysdata/%016llx.romfs\n",
                (unsigned long long)emb[i].id, (size_t)(emb[i].e - emb[i].s),
                (unsigned long long)emb[i].id);
        }
    }
#endif

    add_slot(&g_aux_ctx, spl_port,     SESS_KIND_SPLMIG_PORT, NULL, NULL);
    add_slot(&g_aux_ctx, spl_gen_port, SESS_KIND_SPL_PORT,    NULL, NULL);
    add_slot(&g_aux_ctx, rtc_port,     SESS_KIND_RTC_PORT,    NULL, NULL);
    add_slot(&g_aux_ctx, spl_ssl_port, SESS_KIND_SPLSSL_PORT, NULL, NULL);
    add_slot(&g_aux_ctx, csrng_port,   SESS_KIND_CSRNG_PORT,  NULL, NULL);
    add_slot(&g_aux_ctx, spl_es_port,  SESS_KIND_SPLES_PORT,  NULL, NULL);
    add_slot(&g_aux_ctx, spl_da_port,  SESS_KIND_SPLDA_PORT,  NULL, NULL);
    add_slot(&g_aux_ctx, spl_ldn_port, SESS_KIND_SPLLDN_PORT, NULL, NULL);
    add_slot(&g_aux_ctx, spl_lrp_port, SESS_KIND_SPLLRP_PORT, NULL, NULL);
    if (R_SUCCEEDED(rc_hlp)) {
        add_slot(&g_aux_ctx, hlp_port, SESS_KIND_HLP_PORT, NULL, NULL);
    }

    Thread aux_th;
    Result rc_th = threadCreate(&aux_th, aux_server_thread, NULL, NULL, 0x8000, 24, 3);
    if (R_SUCCEEDED(rc_th)) {
        rc_th = threadStart(&aux_th);
    }
    if (R_FAILED(rc_th)) {
        dbg("[fs_nx2] aux thread launch failed: 0x%x\n", rc_th);
        return 1;
    }

    dbg("[fs_nx2] ready (fsp-srv + spl:mig + spl: + spl:ssl + spl:es + spl:da + spl:ldn + spl:lrp + csrng + rtc)\n");
    run_server_loop(&g_fsp_ctx);
    return 0;
}
