#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <switch.h>

_Static_assert(sizeof(FsCodeInfo) == 0x1A4, "Switch 2 FsCodeInfo size mismatch");

#define LOG_PATH          "sdmc:/nx2_fw_dumper.log"
#define FW_DUMP_DIR       "sdmc:/nx2_fw_dump"
#define EXEFS_DUMP_DIR    "sdmc:/nx2_exefs_dump"
#define ROMFS_DUMP_DIR    "sdmc:/nx2_romfs_dump"
#define BIS_BOOT_DUMP_DIR "sdmc:/nx2_bis_boot_dump"

#define IO_BUF_SIZE       (1024 * 1024)
#define MAX_BIS_PART_SIZE (256LL * 1024 * 1024)
#define MAX_META_KEYS     1024
#define MAX_CONTENT_INFO  64
#define MAX_SEEN_IDS      2048
#define MAX_DIR_ENTRIES   32
#define MAX_BIP_TIDS      8

#define ANSI_RESET   "\x1b[0m"
#define ANSI_RED     "\x1b[31m"
#define ANSI_GREEN   "\x1b[32m"
#define ANSI_YELLOW  "\x1b[33m"
#define ANSI_CYAN    "\x1b[36m"

typedef struct {
    FsBisPartitionId id;
    const char *name;
} BisBootPartitionSpec;

/* Strictly system/boot BIS partitions; Calibration, User, and UserDataRoot are excluded. */
static const BisBootPartitionSpec kBisBootPartitions[] = {
    { FsBisPartitionId_BootPartition1Root,         "00_BootPartition1Root" },
    { FsBisPartitionId_BootPartition2Root,         "10_BootPartition2Root" },
    { FsBisPartitionId_BootConfigAndPackage2Part1, "21_BCPKG2_Part1" },
    { FsBisPartitionId_BootConfigAndPackage2Part2, "22_BCPKG2_Part2" },
    { FsBisPartitionId_BootConfigAndPackage2Part3, "23_BCPKG2_Part3" },
    { FsBisPartitionId_BootConfigAndPackage2Part4, "24_BCPKG2_Part4" },
    { FsBisPartitionId_BootConfigAndPackage2Part5, "25_BCPKG2_Part5" },
    { FsBisPartitionId_BootConfigAndPackage2Part6, "26_BCPKG2_Part6" },
    { FsBisPartitionId_DeviceTreeBlob,             "35_DeviceTreeBlob" },
    { FsBisPartitionId_System0,                    "36_System0" },
};

typedef struct {
    bool ncm_init_ok;
    bool db_ok;
    bool cs_ok;
    bool fsldr_init_ok;
    bool fsldr_ok;
    bool romfs_data_ok;
    bool romfs_prog_ok;
    FsContentAttributes code_attr;

    NcmContentMetaDatabase db;
    NcmContentStorage cs;

    s32 meta_counts[6]; /* indices 1..5 */
    s32 storage_content_count;
    u32 bis_boot_readable;

    u64 probe_tid;
    u64 qlaunch_tid;
    u64 probe_sysdata_tid;
    u64 bip_tids[MAX_BIP_TIDS];
    size_t bip_count;
} DumperState;

static FILE *g_log_file = NULL;
static u8 *g_io_buf = NULL;
static DumperState g_state;

static void LogOpen(void) {
    g_log_file = fopen(LOG_PATH, "a");
    if (g_log_file) {
        fprintf(g_log_file, "\n=== nx2-fw-dumper v2.0.0 session start ===\n");
        fflush(g_log_file);
    }
}

static void LogClose(void) {
    if (g_log_file) {
        fflush(g_log_file);
        fclose(g_log_file);
        g_log_file = NULL;
    }
}

static void LogFileOnly(const char *fmt, ...) {
    if (!g_log_file) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(g_log_file, fmt, args);
    va_end(args);
    fflush(g_log_file);
}

static void LogMsg(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);

    if (g_log_file) {
        va_start(args, fmt);
        vfprintf(g_log_file, fmt, args);
        va_end(args);
        fflush(g_log_file);
    }
    consoleUpdate(NULL);
}

static void FormatHex(const u8 *data, size_t len, char *out, size_t out_sz) {
    static const char hex[] = "0123456789abcdef";
    size_t i;
    if (out_sz == 0) return;
    for (i = 0; i < len && (i * 2 + 2) < out_sz; i++) {
        out[i * 2]     = hex[(data[i] >> 4) & 0xf];
        out[i * 2 + 1] = hex[data[i] & 0xf];
    }
    out[i * 2] = '\0';
}

static bool EnsureDir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    if (mkdir(path, 0777) == 0) return true;
    return errno == EEXIST;
}

static bool FileExistsExactSize(const char *path, s64 expected_size) {
    struct stat st;
    if (stat(path, &st) != 0) return false;
    return S_ISREG(st.st_mode) && (s64)st.st_size == expected_size;
}

static FILE *OpenManifestAppend(const char *path, const char *header) {
    struct stat st;
    bool need_header = (stat(path, &st) != 0 || st.st_size == 0);
    FILE *fp = fopen(path, "a");
    if (fp && need_header && header) {
        fprintf(fp, "%s", header);
        fflush(fp);
    }
    return fp;
}

static bool CheckCancelPressed(PadState *pad) {
    padUpdate(pad);
    return (padGetButtonsDown(pad) & HidNpadButton_B) != 0;
}

static const char *MetaTypeName(u8 type) {
    switch (type) {
        case NcmContentMetaType_SystemProgram:        return "SystemProgram";
        case NcmContentMetaType_SystemData:           return "SystemData";
        case NcmContentMetaType_SystemUpdate:         return "SystemUpdate";
        case NcmContentMetaType_BootImagePackage:     return "BootImagePackage";
        case NcmContentMetaType_BootImagePackageSafe: return "BootImagePackageSafe";
        default:                                      return "Unknown";
    }
}

static const char *ContentTypeName(u8 type) {
    switch (type) {
        case NcmContentType_Meta:             return "Meta";
        case NcmContentType_Program:          return "Program";
        case NcmContentType_Data:             return "Data";
        case NcmContentType_Control:          return "Control";
        case NcmContentType_HtmlDocument:     return "HtmlDocument";
        case NcmContentType_LegalInformation: return "LegalInformation";
        case NcmContentType_DeltaFragment:    return "DeltaFragment";
        default:                              return "Unknown";
    }
}

static bool IsPreferredProbeTid(u64 tid) {
    u32 low = (u32)(tid & 0xFFFFFFFFULL);
    return low == 0x0000001fU ||
           low == 0x00000025U ||
           low == 0x00000037U ||
           low == 0x00001000U;
}

static int ProbePriority(u64 tid) {
    u32 low = (u32)(tid & 0xFFFFFFFFULL);
    if (low == 0x0000001fU) return 1;
    if (low == 0x00000025U) return 2;
    if (low == 0x00000037U) return 3;
    if (low == 0x00001000U) return 4;
    return 5;
}

static Result ListMetaKeysByType(NcmContentMetaDatabase *db,
                                 NcmContentMetaType meta_type,
                                 NcmContentMetaKey *keys,
                                 s32 max_keys,
                                 s32 *out_total,
                                 s32 *out_written) {
    *out_total = 0;
    *out_written = 0;
    return ncmContentMetaDatabaseList(db,
                                      out_total,
                                      out_written,
                                      keys,
                                      max_keys,
                                      meta_type,
                                      0,
                                      0,
                                      UINT64_MAX,
                                      NcmContentInstallType_Full);
}

static bool SeenListContains(const NcmContentId *seen, s32 count, const NcmContentId *cid) {
    for (s32 i = 0; i < count; i++) {
        if (memcmp(seen[i].c, cid->c, sizeof(cid->c)) == 0) {
            return true;
        }
    }
    return false;
}

static void SeenListAdd(NcmContentId *seen, s32 *count, s32 max_count, const NcmContentId *cid) {
    if (*count >= max_count) return;
    if (SeenListContains(seen, *count, cid)) return;
    seen[*count] = *cid;
    (*count)++;
}

static void ProbeDataStorageRomfs(const char *label, u64 tid, bool by_program_id) {
    FsStorage st;
    memset(&st, 0, sizeof(st));
    Result rc = by_program_id
        ? fsOpenDataStorageByProgramId(&st, tid)
        : fsOpenDataStorageByDataId(&st, tid, NcmStorageId_BuiltInSystem);
    if (R_FAILED(rc)) {
        LogMsg("  %-18s tid=%016llx: rc=0x%08x\n",
               label, (unsigned long long)tid, rc);
        return;
    }

    s64 sz = 0;
    Result src = fsStorageGetSize(&st, &sz);
    memset(g_io_buf, 0, 0x200);
    Result rrc = (sz > 0) ? fsStorageRead(&st, 0, g_io_buf, (sz >= 0x200) ? 0x200 : (u64)sz) : 0;
    LogMsg("  %-18s tid=%016llx: rc=0x%08x size=%lld (rc=0x%08x) magic=%02x%02x%02x%02x (r=0x%08x)\n",
           label, (unsigned long long)tid, rc,
           (long long)sz, src,
           g_io_buf[0], g_io_buf[1], g_io_buf[2], g_io_buf[3], rrc);
    if (R_SUCCEEDED(src) && R_SUCCEEDED(rrc)) {
        if (by_program_id) g_state.romfs_prog_ok = true;
        else g_state.romfs_data_ok = true;
    }
    fsStorageClose(&st);
}

static void RunStartupProbe(void) {
    u32 hos_ver = hosversionGet();
    LogMsg("=== NX2 Full Firmware Dumper v2.0.0 ===\n");
    LogMsg("HOS: %u.%u.%u (0x%08x) | sizeof(FsCodeInfo)=0x%zx\n",
           HOSVER_MAJOR(hos_ver), HOSVER_MINOR(hos_ver), HOSVER_MICRO(hos_ver),
           hos_ver, sizeof(FsCodeInfo));

    /* Probe 1: ncm + MetaDatabase */
    Result rc = ncmInitialize();
    LogMsg("[Probe 1] ncmInitialize: rc=0x%08x\n", rc);
    if (R_SUCCEEDED(rc)) {
        g_state.ncm_init_ok = true;
        rc = ncmOpenContentMetaDatabase(&g_state.db, NcmStorageId_BuiltInSystem);
        LogMsg("  MetaDB(BuiltInSystem): rc=0x%08x\n", rc);
        if (R_SUCCEEDED(rc)) {
            g_state.db_ok = true;
            NcmContentMetaKey *keys = calloc(MAX_META_KEYS, sizeof(NcmContentMetaKey));
            if (!keys) {
                LogMsg("  ERR: calloc meta keys failed\n");
            } else {
                int best_prio = 99;
                for (u8 t = 1; t <= 5; t++) {
                    s32 total = 0, written = 0;
                    Result lrc = ListMetaKeysByType(&g_state.db, (NcmContentMetaType)t,
                                                    keys, MAX_META_KEYS, &total, &written);
                    g_state.meta_counts[t] = total;
                    LogMsg("  %-20s (type=%u): rc=0x%08x total=%d\n",
                           MetaTypeName(t), t, lrc, total);
                    if (R_SUCCEEDED(lrc)) {
                        for (s32 i = 0; i < written; i++) {
                            if (t == NcmContentMetaType_SystemProgram) {
                                int prio = ProbePriority(keys[i].id);
                                if (g_state.probe_tid == 0 || prio < best_prio) {
                                    g_state.probe_tid = keys[i].id;
                                    best_prio = prio;
                                }
                                if ((u32)(keys[i].id & 0xFFFFFFFFULL) == 0x00001000U) {
                                    g_state.qlaunch_tid = keys[i].id;
                                }
                                if (IsPreferredProbeTid(keys[i].id)) {
                                    LogFileOnly("  SystemProgram key tid=%016llx ver=0x%08x\n",
                                                (unsigned long long)keys[i].id, keys[i].version);
                                }
                            } else if (t == NcmContentMetaType_SystemData) {
                                if (g_state.probe_sysdata_tid == 0) {
                                    g_state.probe_sysdata_tid = keys[i].id;
                                }
                            } else if (t == NcmContentMetaType_SystemUpdate ||
                                       t == NcmContentMetaType_BootImagePackage ||
                                       t == NcmContentMetaType_BootImagePackageSafe) {
                                LogMsg("    tid=%016llx ver=0x%08x\n",
                                       (unsigned long long)keys[i].id, keys[i].version);
                                if (t != NcmContentMetaType_SystemUpdate &&
                                    g_state.bip_count < MAX_BIP_TIDS) {
                                    g_state.bip_tids[g_state.bip_count++] = keys[i].id;
                                }
                            }
                        }
                    }
                }
                free(keys);
            }
        }

        /* Probe 2: ncm ContentStorage */
        rc = ncmOpenContentStorage(&g_state.cs, NcmStorageId_BuiltInSystem);
        LogMsg("[Probe 2] ContentStorage(BuiltInSystem): rc=0x%08x\n", rc);
        if (R_SUCCEEDED(rc)) {
            g_state.cs_ok = true;
            s32 cnt = 0;
            Result crc = ncmContentStorageGetContentCount(&g_state.cs, &cnt);
            g_state.storage_content_count = cnt;
            LogMsg("  GetContentCount: rc=0x%08x count=%d\n", crc, cnt);
            if (R_SUCCEEDED(crc) && cnt > 0) {
                NcmContentId cid;
                s32 got = 0;
                Result lrc = ncmContentStorageListContentId(&g_state.cs, &cid, 1, &got, 0);
                if (R_SUCCEEDED(lrc) && got == 1) {
                    char cid_hex[33];
                    s64 csize = 0;
                    u8 hdr[16];
                    memset(hdr, 0, sizeof(hdr));
                    FormatHex(cid.c, sizeof(cid.c), cid_hex, sizeof(cid_hex));
                    Result src = ncmContentStorageGetSizeFromContentId(&g_state.cs, &csize, &cid);
                    Result rrc = ncmContentStorageReadContentIdFile(&g_state.cs, hdr, sizeof(hdr), &cid, 0);
                    LogMsg("  TestRead cid=%s size=%lld magic=%02x%02x%02x%02x rc=0x%08x/0x%08x\n",
                           cid_hex, (long long)csize,
                           hdr[0], hdr[1], hdr[2], hdr[3], src, rrc);
                }
            }
        }
    }

    /* Probe 3: fsOpenBisFileSystem(System) */
    FsFileSystem bis;
    memset(&bis, 0, sizeof(bis));
    rc = fsOpenBisFileSystem(&bis, FsBisPartitionId_System, "");
    LogMsg("[Probe 3] fsOpenBisFileSystem(System): rc=0x%08x\n", rc);
    if (R_SUCCEEDED(rc)) {
        FsDir dir;
        memset(&dir, 0, sizeof(dir));
        Result drc = fsFsOpenDirectory(&bis, "/Contents/registered",
                                       FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles, &dir);
        if (R_SUCCEEDED(drc)) {
            s64 ent_cnt = 0;
            Result erc = fsDirGetEntryCount(&dir, &ent_cnt);
            LogMsg("  BIS /Contents/registered: open rc=0x%08x count=%lld (rc=0x%08x)\n",
                   drc, (long long)ent_cnt, erc);
            fsDirClose(&dir);
        } else {
            LogMsg("  BIS /Contents/registered open rc=0x%08x\n", drc);
        }
        fsFsClose(&bis);
    }

    /* Probe 4: fsp-ldr OpenCodeFileSystem */
    rc = fsldrInitialize();
    LogMsg("[Probe 4] fsldrInitialize: rc=0x%08x\n", rc);
    if (R_SUCCEEDED(rc)) {
        g_state.fsldr_init_ok = true;
        if (g_state.probe_tid == 0) {
            g_state.probe_tid = 0x040000000000001fULL;
        }
        const FsContentAttributes attrs[3] = {
            (FsContentAttributes)1,
            FsContentAttributes_None,
            FsContentAttributes_All
        };
        for (size_t i = 0; i < 3; i++) {
            FsCodeInfo ci;
            FsFileSystem code_fs;
            memset(&ci, 0, sizeof(ci));
            memset(&code_fs, 0, sizeof(code_fs));
            Result orc = fsldrOpenCodeFileSystem(&ci, g_state.probe_tid,
                                                 NcmStorageId_BuiltInSystem, "",
                                                 attrs[i], &code_fs);
            LogMsg("  OpenCodeFileSystem(%016llx, attr=0x%x): rc=0x%08x\n",
                   (unsigned long long)g_state.probe_tid, (unsigned)attrs[i], orc);
            if (R_SUCCEEDED(orc)) {
                g_state.fsldr_ok = true;
                g_state.code_attr = attrs[i];
                fsFsClose(&code_fs);
                break;
            }
        }
    }

    /* Probe 5: Decrypted RomFS via DataStorage */
    LogMsg("[Probe 5] Decrypted RomFS (DataStorage):\n");
    for (size_t i = 0; i < g_state.bip_count; i++) {
        ProbeDataStorageRomfs("BIP_DataId", g_state.bip_tids[i], false);
    }
    if (g_state.probe_sysdata_tid != 0) {
        ProbeDataStorageRomfs("SysData_DataId", g_state.probe_sysdata_tid, false);
    }
    if (g_state.qlaunch_tid != 0) {
        ProbeDataStorageRomfs("Program_RomFS", g_state.qlaunch_tid, true);
    }

    /* Probe 6: BIS Boot / Package2 / DeviceTreeBlob partitions */
    LogMsg("[Probe 6] BIS Boot / Package2 / DTB (fsOpenBisStorage):\n");
    size_t num_parts = sizeof(kBisBootPartitions) / sizeof(kBisBootPartitions[0]);
    for (size_t i = 0; i < num_parts; i++) {
        FsStorage st;
        memset(&st, 0, sizeof(st));
        Result brc = fsOpenBisStorage(&st, kBisBootPartitions[i].id);
        if (R_FAILED(brc)) {
            LogMsg("  %-22s (id=%2d): open rc=0x%08x\n",
                   kBisBootPartitions[i].name, (int)kBisBootPartitions[i].id, brc);
            continue;
        }
        s64 sz = 0;
        Result src = fsStorageGetSize(&st, &sz);
        memset(g_io_buf, 0, 0x200);
        Result rrc = (sz >= 0x200) ? fsStorageRead(&st, 0, g_io_buf, 0x200) : 0;
        if (R_SUCCEEDED(src) && R_SUCCEEDED(rrc)) {
            g_state.bis_boot_readable++;
        }
        LogMsg("  %-22s (id=%2d): size=%lld (rc=0x%08x) magic=%02x%02x%02x%02x (r=0x%08x)\n",
               kBisBootPartitions[i].name, (int)kBisBootPartitions[i].id,
               (long long)sz, src,
               g_io_buf[0], g_io_buf[1], g_io_buf[2], g_io_buf[3], rrc);
        fsStorageClose(&st);
    }
}

static Result DumpFsStorageToFile(FsStorage *st,
                                  const char *out_path,
                                  s64 total_size,
                                  u64 *out_bytes,
                                  char *sha_hex_out,
                                  size_t sha_hex_sz) {
    *out_bytes = 0;
    if (sha_hex_sz > 0) sha_hex_out[0] = '\0';
    if (total_size <= 0) return 0;

    char tmp_path[512];
    snprintf(tmp_path, sizeof(tmp_path), "%s.part", out_path);

    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) return MAKERESULT(Module_Libnx, LibnxError_IoError);

    Sha256Context sha;
    sha256ContextCreate(&sha);

    s64 off = 0;
    Result rc = 0;
    while (off < total_size) {
        s64 rem = total_size - off;
        u64 want = (rem > (s64)IO_BUF_SIZE) ? IO_BUF_SIZE : (u64)rem;
        rc = fsStorageRead(st, off, g_io_buf, want);
        if (R_FAILED(rc)) break;
        if (fwrite(g_io_buf, 1, (size_t)want, fp) != (size_t)want) {
            rc = MAKERESULT(Module_Libnx, LibnxError_IoError);
            break;
        }
        sha256ContextUpdate(&sha, g_io_buf, (size_t)want);
        off += (s64)want;
    }

    if (fflush(fp) != 0 && R_SUCCEEDED(rc)) {
        rc = MAKERESULT(Module_Libnx, LibnxError_IoError);
    }
    fclose(fp);

    if (R_FAILED(rc)) {
        remove(tmp_path);
        return rc;
    }

    remove(out_path);
    if (rename(tmp_path, out_path) != 0) {
        remove(tmp_path);
        return MAKERESULT(Module_Libnx, LibnxError_IoError);
    }

    u8 hash[SHA256_HASH_SIZE];
    sha256ContextGetHash(&sha, hash);
    FormatHex(hash, sizeof(hash), sha_hex_out, sha_hex_sz);
    *out_bytes = (u64)off;
    return 0;
}

static Result DumpSingleNca(const NcmContentId *cid,
                            const char *out_path,
                            s64 expected_size,
                            u64 *out_bytes_written,
                            bool *out_hash_ok,
                            char *sha_hex_out,
                            size_t sha_hex_sz) {
    *out_bytes_written = 0;
    *out_hash_ok = false;
    if (sha_hex_sz > 0) sha_hex_out[0] = '\0';

    s64 actual_size = expected_size;
    if (actual_size <= 0) {
        Result src = ncmContentStorageGetSizeFromContentId(&g_state.cs, &actual_size, cid);
        if (R_FAILED(src)) return src;
    }

    char tmp_path[512];
    snprintf(tmp_path, sizeof(tmp_path), "%s.part", out_path);

    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) {
        return MAKERESULT(Module_Libnx, LibnxError_IoError);
    }

    Sha256Context sha;
    sha256ContextCreate(&sha);

    s64 offset = 0;
    Result rc = 0;
    while (offset < actual_size) {
        s64 rem = actual_size - offset;
        size_t chunk = (rem > (s64)IO_BUF_SIZE) ? IO_BUF_SIZE : (size_t)rem;
        rc = ncmContentStorageReadContentIdFile(&g_state.cs, g_io_buf, chunk, cid, offset);
        if (R_FAILED(rc)) break;
        if (fwrite(g_io_buf, 1, chunk, fp) != chunk) {
            rc = MAKERESULT(Module_Libnx, LibnxError_IoError);
            break;
        }
        sha256ContextUpdate(&sha, g_io_buf, chunk);
        offset += (s64)chunk;
    }

    if (fflush(fp) != 0 && R_SUCCEEDED(rc)) {
        rc = MAKERESULT(Module_Libnx, LibnxError_IoError);
    }
    fclose(fp);

    if (R_FAILED(rc)) {
        remove(tmp_path);
        return rc;
    }

    remove(out_path);
    if (rename(tmp_path, out_path) != 0) {
        remove(tmp_path);
        return MAKERESULT(Module_Libnx, LibnxError_IoError);
    }

    u8 hash[SHA256_HASH_SIZE];
    sha256ContextGetHash(&sha, hash);
    FormatHex(hash, sizeof(hash), sha_hex_out, sha_hex_sz);
    *out_hash_ok = (memcmp(hash, cid->c, sizeof(cid->c)) == 0);
    *out_bytes_written = (u64)actual_size;
    return 0;
}

static void DumpInstallableFirmware(PadState *pad) {
    if (!g_state.db_ok || !g_state.cs_ok) {
        LogMsg(ANSI_RED "\n[A] Unavailable: ncm MetaDB or ContentStorage not initialized.\n" ANSI_RESET);
        return;
    }
    if (!EnsureDir(FW_DUMP_DIR)) {
        LogMsg(ANSI_RED "\n[A] Failed to create %s (errno=%d)\n" ANSI_RESET, FW_DUMP_DIR, errno);
        return;
    }

    NcmContentMetaKey *keys = calloc(MAX_META_KEYS, sizeof(NcmContentMetaKey));
    NcmContentInfo *infos = calloc(MAX_CONTENT_INFO, sizeof(NcmContentInfo));
    NcmContentId *seen = calloc(MAX_SEEN_IDS, sizeof(NcmContentId));
    NcmContentId *batch = calloc(64, sizeof(NcmContentId));
    if (!keys || !infos || !seen || !batch) {
        LogMsg(ANSI_RED "\n[A] Out of memory allocating buffers.\n" ANSI_RESET);
        free(keys);
        free(infos);
        free(seen);
        free(batch);
        return;
    }

    FILE *manifest = OpenManifestAppend(
        FW_DUMP_DIR "/manifest.txt",
        "# nx2-fw-dumper BuiltInSystem manifest\n"
        "# source\ttid\tver\tmeta_type\tcontent_type\tfilename\tsize\tsha256\tstatus\n");
    if (!manifest) {
        LogMsg(ANSI_RED "\n[A] Cannot open manifest.txt (errno=%d)\n" ANSI_RESET, errno);
        free(keys);
        free(infos);
        free(seen);
        free(batch);
        return;
    }

    time_t t0 = time(NULL);
    s32 seen_cnt = 0;
    u32 dumped = 0, skipped = 0, errors = 0, hash_warns = 0;
    u64 total_bytes = 0;
    bool cancelled = false;

    LogMsg(ANSI_CYAN "\n=== [A] Dumping BuiltInSystem NCAs to %s ===\n" ANSI_RESET, FW_DUMP_DIR);
    LogMsg("Press [B] between files to cancel cleanly.\n");

    for (u8 mt = 1; mt <= 5 && !cancelled; mt++) {
        s32 total = 0, written = 0;
        Result lrc = ListMetaKeysByType(&g_state.db, (NcmContentMetaType)mt,
                                        keys, MAX_META_KEYS, &total, &written);
        if (R_FAILED(lrc)) {
            LogMsg("  ERR List(%s): rc=0x%08x\n", MetaTypeName(mt), lrc);
            errors++;
            continue;
        }
        LogMsg("  [%s] %d metas...\n", MetaTypeName(mt), written);

        for (s32 ki = 0; ki < written && !cancelled; ki++) {
            if (CheckCancelPressed(pad)) {
                cancelled = true;
                break;
            }

            NcmContentId meta_cid;
            if (R_SUCCEEDED(ncmContentMetaDatabaseGetContentIdByType(&g_state.db, &meta_cid,
                                                                     &keys[ki], NcmContentType_Meta)) &&
                !SeenListContains(seen, seen_cnt, &meta_cid)) {
                SeenListAdd(seen, &seen_cnt, MAX_SEEN_IDS, &meta_cid);
                s64 meta_sz = 0;
                if (R_SUCCEEDED(ncmContentStorageGetSizeFromContentId(&g_state.cs, &meta_sz, &meta_cid))) {
                    char mhex[33], mfile[64], mpath[256];
                    FormatHex(meta_cid.c, sizeof(meta_cid.c), mhex, sizeof(mhex));
                    snprintf(mfile, sizeof(mfile), "%s.cnmt.nca", mhex);
                    snprintf(mpath, sizeof(mpath), "%s/%s", FW_DUMP_DIR, mfile);
                    if (FileExistsExactSize(mpath, meta_sz)) {
                        skipped++;
                        total_bytes += (u64)meta_sz;
                    } else {
                        u64 wb = 0;
                        bool hok = false;
                        char shex[65];
                        Result drc = DumpSingleNca(&meta_cid, mpath, meta_sz, &wb, &hok, shex, sizeof(shex));
                        if (R_SUCCEEDED(drc)) {
                            dumped++;
                            total_bytes += wb;
                            if (!hok) hash_warns++;
                            fprintf(manifest, "meta\t%016llx\t0x%08x\t%s\tMeta\t%s\t%llu\t%s\t%s\n",
                                    (unsigned long long)keys[ki].id, keys[ki].version,
                                    MetaTypeName(mt), mfile, (unsigned long long)wb, shex,
                                    hok ? "OK" : "HASH_WARN");
                            LogFileOnly("  OK %s (%llu B) sha256=%s %s\n",
                                        mfile, (unsigned long long)wb, shex, hok ? "" : "[HASH_WARN]");
                        } else {
                            errors++;
                            fprintf(manifest, "meta\t%016llx\t0x%08x\t%s\tMeta\t%s\t%lld\t-\tERR_0x%08x\n",
                                    (unsigned long long)keys[ki].id, keys[ki].version,
                                    MetaTypeName(mt), mfile, (long long)meta_sz, drc);
                            LogMsg("    ERR %s rc=0x%08x\n", mfile, drc);
                        }
                    }
                }
            }

            s32 ci_written = 0;
            Result crc = ncmContentMetaDatabaseListContentInfo(&g_state.db, &ci_written,
                                                               infos, MAX_CONTENT_INFO,
                                                               &keys[ki], 0);
            if (R_FAILED(crc)) {
                LogMsg("    ERR ListContentInfo(%016llx): rc=0x%08x\n",
                       (unsigned long long)keys[ki].id, crc);
                errors++;
                continue;
            }

            for (s32 ii = 0; ii < ci_written && !cancelled; ii++) {
                if (CheckCancelPressed(pad)) {
                    cancelled = true;
                    break;
                }
                const NcmContentInfo *info = &infos[ii];
                if (SeenListContains(seen, seen_cnt, &info->content_id)) {
                    continue;
                }
                SeenListAdd(seen, &seen_cnt, MAX_SEEN_IDS, &info->content_id);

                u64 expected_u64 = 0;
                ncmContentInfoSizeToU64(info, &expected_u64);
                s64 expected_s64 = (s64)expected_u64;

                char cid_hex[33], filename[64], out_path[256];
                FormatHex(info->content_id.c, sizeof(info->content_id.c), cid_hex, sizeof(cid_hex));
                snprintf(filename, sizeof(filename), "%s%s",
                         cid_hex,
                         (info->content_type == NcmContentType_Meta) ? ".cnmt.nca" : ".nca");
                snprintf(out_path, sizeof(out_path), "%s/%s", FW_DUMP_DIR, filename);

                if (FileExistsExactSize(out_path, expected_s64)) {
                    skipped++;
                    total_bytes += expected_u64;
                    continue;
                }

                u64 written_bytes = 0;
                bool hash_ok = false;
                char sha_hex[65];
                Result drc = DumpSingleNca(&info->content_id, out_path, expected_s64,
                                           &written_bytes, &hash_ok, sha_hex, sizeof(sha_hex));
                if (R_SUCCEEDED(drc)) {
                    dumped++;
                    total_bytes += written_bytes;
                    if (!hash_ok) hash_warns++;
                    fprintf(manifest, "meta\t%016llx\t0x%08x\t%s\t%s\t%s\t%llu\t%s\t%s\n",
                            (unsigned long long)keys[ki].id, keys[ki].version,
                            MetaTypeName(mt), ContentTypeName(info->content_type),
                            filename, (unsigned long long)written_bytes, sha_hex,
                            hash_ok ? "OK" : "HASH_WARN");
                    LogFileOnly("  OK %s (%llu B) sha256=%s %s\n",
                                filename, (unsigned long long)written_bytes, sha_hex,
                                hash_ok ? "" : "[HASH_WARN]");
                    if ((dumped % 15) == 0 || !hash_ok || expected_u64 >= (5ULL * 1024ULL * 1024ULL)) {
                        LogMsg("    [%u] %s (%.2f MB)%s\n",
                               dumped, filename, (double)written_bytes / (1024.0 * 1024.0),
                               hash_ok ? "" : " [HASH_WARN]");
                    }
                } else {
                    errors++;
                    fprintf(manifest, "meta\t%016llx\t0x%08x\t%s\t%s\t%s\t%llu\t-\tERR_0x%08x\n",
                            (unsigned long long)keys[ki].id, keys[ki].version,
                            MetaTypeName(mt), ContentTypeName(info->content_type),
                            filename, (unsigned long long)expected_u64, drc);
                    LogMsg("    ERR %s rc=0x%08x\n", filename, drc);
                }
            }
        }
    }

    /* Sweep ContentStorage for any registered NCA not referenced in meta DB */
    if (!cancelled && g_state.storage_content_count > 0) {
        LogMsg("  Sweeping ContentStorage (%d entries) for extra NCAs...\n",
               g_state.storage_content_count);
        s32 offset = 0;
        while (offset < g_state.storage_content_count && !cancelled) {
            if (CheckCancelPressed(pad)) {
                cancelled = true;
                break;
            }
            s32 got = 0;
            Result lrc = ncmContentStorageListContentId(&g_state.cs, batch, 64, &got, offset);
            if (R_FAILED(lrc) || got <= 0) {
                if (R_FAILED(lrc)) {
                    LogMsg("  ERR ListContentId(off=%d): rc=0x%08x\n", offset, lrc);
                    errors++;
                }
                break;
            }
            for (s32 i = 0; i < got && !cancelled; i++) {
                if (CheckCancelPressed(pad)) {
                    cancelled = true;
                    break;
                }
                if (SeenListContains(seen, seen_cnt, &batch[i])) continue;
                SeenListAdd(seen, &seen_cnt, MAX_SEEN_IDS, &batch[i]);

                s64 expected_s64 = 0;
                Result src = ncmContentStorageGetSizeFromContentId(&g_state.cs, &expected_s64, &batch[i]);
                if (R_FAILED(src)) {
                    errors++;
                    continue;
                }

                char cid_hex[33], filename[64], out_path[256];
                FormatHex(batch[i].c, sizeof(batch[i].c), cid_hex, sizeof(cid_hex));
                snprintf(filename, sizeof(filename), "%s.nca", cid_hex);
                snprintf(out_path, sizeof(out_path), "%s/%s", FW_DUMP_DIR, filename);

                if (FileExistsExactSize(out_path, expected_s64)) {
                    skipped++;
                    total_bytes += (u64)expected_s64;
                    continue;
                }

                u64 written_bytes = 0;
                bool hash_ok = false;
                char sha_hex[65];
                Result drc = DumpSingleNca(&batch[i], out_path, expected_s64,
                                           &written_bytes, &hash_ok, sha_hex, sizeof(sha_hex));
                if (R_SUCCEEDED(drc)) {
                    dumped++;
                    total_bytes += written_bytes;
                    if (!hash_ok) hash_warns++;
                    fprintf(manifest, "extra\t-\t-\tExtra\tUnknown\t%s\t%llu\t%s\t%s\n",
                            filename, (unsigned long long)written_bytes, sha_hex,
                            hash_ok ? "OK" : "HASH_WARN");
                    LogMsg("    [extra %u] %s (%.2f MB)%s\n",
                           dumped, filename, (double)written_bytes / (1024.0 * 1024.0),
                           hash_ok ? "" : " [HASH_WARN]");
                } else {
                    errors++;
                    fprintf(manifest, "extra\t-\t-\tExtra\tUnknown\t%s\t%lld\t-\tERR_0x%08x\n",
                            filename, (long long)expected_s64, drc);
                    LogMsg("    ERR extra %s rc=0x%08x\n", filename, drc);
                }
            }
            offset += got;
        }
    }

    fclose(manifest);
    free(keys);
    free(infos);
    free(seen);
    free(batch);

    long elapsed = (long)(time(NULL) - t0);
    LogMsg(ANSI_GREEN "\n[A] NCAs %s in %ld s: dumped=%u skipped=%u errors=%u hash_warns=%u total=%.2f MB\n" ANSI_RESET,
           cancelled ? "CANCELLED" : "DONE",
           elapsed, dumped, skipped, errors, hash_warns,
           (double)total_bytes / (1024.0 * 1024.0));
}

static Result DumpFsFileWithSha(FsFileSystem *fs,
                                const char *fs_path,
                                const char *sd_path,
                                u64 *out_size,
                                char *sha_hex_out,
                                size_t sha_hex_sz) {
    *out_size = 0;
    if (sha_hex_sz > 0) sha_hex_out[0] = '\0';

    FsFile f;
    memset(&f, 0, sizeof(f));
    Result rc = fsFsOpenFile(fs, fs_path, FsOpenMode_Read, &f);
    if (R_FAILED(rc)) return rc;

    s64 fsize = 0;
    rc = fsFileGetSize(&f, &fsize);
    if (R_FAILED(rc)) {
        fsFileClose(&f);
        return rc;
    }

    char tmp_path[512];
    snprintf(tmp_path, sizeof(tmp_path), "%s.part", sd_path);

    FILE *out = fopen(tmp_path, "wb");
    if (!out) {
        fsFileClose(&f);
        return MAKERESULT(Module_Libnx, LibnxError_IoError);
    }

    Sha256Context sha;
    sha256ContextCreate(&sha);

    s64 off = 0;
    while (off < fsize) {
        s64 rem = fsize - off;
        u64 want = (rem > (s64)IO_BUF_SIZE) ? IO_BUF_SIZE : (u64)rem;
        u64 got = 0;
        rc = fsFileRead(&f, off, g_io_buf, want, FsReadOption_None, &got);
        if (R_FAILED(rc) || got == 0) break;
        if (fwrite(g_io_buf, 1, (size_t)got, out) != (size_t)got) {
            rc = MAKERESULT(Module_Libnx, LibnxError_IoError);
            break;
        }
        sha256ContextUpdate(&sha, g_io_buf, (size_t)got);
        off += (s64)got;
    }

    if (fflush(out) != 0 && R_SUCCEEDED(rc)) {
        rc = MAKERESULT(Module_Libnx, LibnxError_IoError);
    }
    fclose(out);
    fsFileClose(&f);

    if (R_FAILED(rc)) {
        remove(tmp_path);
        return rc;
    }

    remove(sd_path);
    if (rename(tmp_path, sd_path) != 0) {
        remove(tmp_path);
        return MAKERESULT(Module_Libnx, LibnxError_IoError);
    }

    u8 hash[SHA256_HASH_SIZE];
    sha256ContextGetHash(&sha, hash);
    FormatHex(hash, sizeof(hash), sha_hex_out, sha_hex_sz);
    *out_size = (u64)off;
    return 0;
}

static void DumpSystemExefs(PadState *pad) {
    if (!g_state.db_ok || !g_state.fsldr_init_ok) {
        LogMsg(ANSI_RED "\n[X] Unavailable: ncm MetaDB or fsp-ldr not initialized.\n" ANSI_RESET);
        return;
    }
    if (!g_state.fsldr_ok) {
        LogMsg(ANSI_YELLOW "\nWarning: startup OpenCodeFileSystem probe failed; trying attr=0x1 anyway.\n" ANSI_RESET);
        g_state.code_attr = (FsContentAttributes)1;
    }
    if (!EnsureDir(EXEFS_DUMP_DIR)) {
        LogMsg(ANSI_RED "\n[X] Failed to create %s (errno=%d)\n" ANSI_RESET, EXEFS_DUMP_DIR, errno);
        return;
    }

    NcmContentMetaKey *keys = calloc(MAX_META_KEYS, sizeof(NcmContentMetaKey));
    FsDirectoryEntry *entries = calloc(MAX_DIR_ENTRIES, sizeof(FsDirectoryEntry));
    if (!keys || !entries) {
        LogMsg(ANSI_RED "\n[X] Out of memory allocating ExeFS buffers.\n" ANSI_RESET);
        free(keys);
        free(entries);
        return;
    }

    s32 total = 0, written = 0;
    Result lrc = ListMetaKeysByType(&g_state.db, NcmContentMetaType_SystemProgram,
                                    keys, MAX_META_KEYS, &total, &written);
    if (R_FAILED(lrc)) {
        LogMsg(ANSI_RED "\n[X] List(SystemProgram) failed: rc=0x%08x\n" ANSI_RESET, lrc);
        free(keys);
        free(entries);
        return;
    }

    FILE *manifest = OpenManifestAppend(
        EXEFS_DUMP_DIR "/manifest.txt",
        "# nx2-fw-dumper SystemProgram ExeFS manifest\n"
        "# tid\tver\tfile\tsize\tsha256\n");
    if (!manifest) {
        LogMsg(ANSI_RED "\n[X] Cannot open %s/manifest.txt (errno=%d)\n" ANSI_RESET, EXEFS_DUMP_DIR, errno);
        free(keys);
        free(entries);
        return;
    }

    time_t t0 = time(NULL);
    u32 ok_titles = 0, skip_titles = 0, file_dumped = 0, file_skipped = 0, err_count = 0;
    u64 total_bytes = 0;
    bool cancelled = false;

    LogMsg(ANSI_CYAN "\n=== [X] Dumping ALL Decrypted System ExeFS to %s ===\n" ANSI_RESET, EXEFS_DUMP_DIR);
    LogMsg("Scanning %d SystemProgram entries (press [B] to cancel)...\n", written);

    for (s32 i = 0; i < written && !cancelled; i++) {
        if (CheckCancelPressed(pad)) {
            cancelled = true;
            break;
        }
        u64 tid = keys[i].id;

        FsCodeInfo ci;
        FsFileSystem code_fs;
        memset(&ci, 0, sizeof(ci));
        memset(&code_fs, 0, sizeof(code_fs));

        Result orc = fsldrOpenCodeFileSystem(&ci, tid, NcmStorageId_BuiltInSystem, "",
                                             g_state.code_attr, &code_fs);
        if (R_FAILED(orc)) {
            skip_titles++;
            LogMsg("  SKIP tid=%016llx ver=0x%08x rc=0x%08x\n",
                   (unsigned long long)tid, keys[i].version, orc);
            continue;
        }

        char tid_dir[256];
        snprintf(tid_dir, sizeof(tid_dir), "%s/%016llx", EXEFS_DUMP_DIR, (unsigned long long)tid);
        if (!EnsureDir(tid_dir)) {
            err_count++;
            fsFsClose(&code_fs);
            continue;
        }

        char ci_path[320];
        snprintf(ci_path, sizeof(ci_path), "%s/code_info.bin", tid_dir);
        if (!FileExistsExactSize(ci_path, (s64)sizeof(ci))) {
            FILE *ci_fp = fopen(ci_path, "wb");
            if (ci_fp) {
                fwrite(&ci, 1, sizeof(ci), ci_fp);
                fclose(ci_fp);
            }
        }

        FsDir dir;
        memset(&dir, 0, sizeof(dir));
        Result drc = fsFsOpenDirectory(&code_fs, "/", FsDirOpenMode_ReadFiles, &dir);
        if (R_FAILED(drc)) {
            err_count++;
            LogMsg("  ERR OpenDir tid=%016llx rc=0x%08x\n", (unsigned long long)tid, drc);
            fsFsClose(&code_fs);
            continue;
        }

        ok_titles++;
        u32 title_new_files = 0;
        u64 title_bytes = 0;
        for (;;) {
            s64 n = 0;
            Result rrc = fsDirRead(&dir, &n, MAX_DIR_ENTRIES, entries);
            if (R_FAILED(rrc)) {
                err_count++;
                LogMsg("  ERR DirRead tid=%016llx rc=0x%08x\n", (unsigned long long)tid, rrc);
                break;
            }
            if (n <= 0) break;

            for (s64 j = 0; j < n; j++) {
                char fs_path[320], sd_path[384], sha_hex[65];
                snprintf(fs_path, sizeof(fs_path), "/%s", entries[j].name);
                snprintf(sd_path, sizeof(sd_path), "%s/%s", tid_dir, entries[j].name);

                if (entries[j].file_size >= 0 && FileExistsExactSize(sd_path, entries[j].file_size)) {
                    file_skipped++;
                    title_bytes += (u64)entries[j].file_size;
                    total_bytes += (u64)entries[j].file_size;
                    continue;
                }

                u64 out_sz = 0;
                Result frc = DumpFsFileWithSha(&code_fs, fs_path, sd_path, &out_sz, sha_hex, sizeof(sha_hex));
                if (R_SUCCEEDED(frc)) {
                    file_dumped++;
                    title_new_files++;
                    title_bytes += out_sz;
                    total_bytes += out_sz;
                    fprintf(manifest, "%016llx\t0x%08x\t%s\t%llu\t%s\n",
                            (unsigned long long)tid, keys[i].version,
                            entries[j].name, (unsigned long long)out_sz, sha_hex);
                    LogFileOnly("  %016llx/%-12s %10llu B  sha256=%s\n",
                                (unsigned long long)tid, entries[j].name,
                                (unsigned long long)out_sz, sha_hex);
                } else {
                    err_count++;
                    LogMsg("  ERR %016llx/%s rc=0x%08x\n",
                           (unsigned long long)tid, entries[j].name, frc);
                }
            }
        }

        if (title_new_files > 0) {
            LogMsg("  OK %016llx (ver=0x%08x): +%u files (%.2f MB)\n",
                   (unsigned long long)tid, keys[i].version,
                   title_new_files, (double)title_bytes / (1024.0 * 1024.0));
        }

        fsDirClose(&dir);
        fsFsClose(&code_fs);
    }

    fclose(manifest);
    free(keys);
    free(entries);

    long elapsed = (long)(time(NULL) - t0);
    LogMsg(ANSI_GREEN "\n[X] ExeFS %s in %ld s: titles=%u skip_err=%u new_files=%u existed=%u err=%u total=%.2f MB\n" ANSI_RESET,
           cancelled ? "CANCELLED" : "DONE",
           elapsed, ok_titles, skip_titles, file_dumped, file_skipped, err_count,
           (double)total_bytes / (1024.0 * 1024.0));
}

static void DumpAllSystemRomfs(PadState *pad) {
    if (!g_state.db_ok) {
        LogMsg(ANSI_RED "\n[Y] Unavailable: ncm MetaDB not initialized.\n" ANSI_RESET);
        return;
    }
    if (!EnsureDir(ROMFS_DUMP_DIR) ||
        !EnsureDir(ROMFS_DUMP_DIR "/bip") ||
        !EnsureDir(ROMFS_DUMP_DIR "/sysdata") ||
        !EnsureDir(ROMFS_DUMP_DIR "/sysprog") ||
        !EnsureDir(ROMFS_DUMP_DIR "/sysupdate")) {
        LogMsg(ANSI_RED "\n[Y] Failed to create %s subdirectories.\n" ANSI_RESET, ROMFS_DUMP_DIR);
        return;
    }

    NcmContentMetaKey *keys = calloc(MAX_META_KEYS, sizeof(NcmContentMetaKey));
    if (!keys) {
        LogMsg(ANSI_RED "\n[Y] Out of memory allocating meta keys.\n" ANSI_RESET);
        return;
    }

    FILE *manifest = OpenManifestAppend(
        ROMFS_DUMP_DIR "/manifest.txt",
        "# nx2-fw-dumper Decrypted RomFS manifest\n"
        "# category\ttid\tver\tfilename\tsize\tsha256\n");
    if (!manifest) {
        LogMsg(ANSI_RED "\n[Y] Cannot open %s/manifest.txt (errno=%d)\n" ANSI_RESET, ROMFS_DUMP_DIR, errno);
        free(keys);
        return;
    }

    static const struct {
        NcmContentMetaType mt;
        const char *subdir;
        bool by_prog_id;
    } kRomfsGroups[] = {
        { NcmContentMetaType_BootImagePackage,     "bip",       false },
        { NcmContentMetaType_BootImagePackageSafe, "bip",       false },
        { NcmContentMetaType_SystemUpdate,         "sysupdate", false },
        { NcmContentMetaType_SystemData,           "sysdata",   false },
        { NcmContentMetaType_SystemProgram,        "sysprog",   true  },
    };

    time_t t0 = time(NULL);
    u32 dumped = 0, skipped = 0, no_romfs = 0, errors = 0;
    u64 total_bytes = 0;
    bool cancelled = false;

    LogMsg(ANSI_CYAN "\n=== [Y] Dumping ALL Decrypted System RomFS to %s ===\n" ANSI_RESET, ROMFS_DUMP_DIR);
    LogMsg("Press [B] between titles to cancel cleanly.\n");

    for (size_t g = 0; g < (sizeof(kRomfsGroups) / sizeof(kRomfsGroups[0])) && !cancelled; g++) {
        s32 total = 0, written = 0;
        Result lrc = ListMetaKeysByType(&g_state.db, kRomfsGroups[g].mt,
                                        keys, MAX_META_KEYS, &total, &written);
        if (R_FAILED(lrc)) {
            LogMsg("  ERR List(%s): rc=0x%08x\n", MetaTypeName((u8)kRomfsGroups[g].mt), lrc);
            errors++;
            continue;
        }
        LogMsg("  [%s] scanning %d metas -> %s/...\n",
               MetaTypeName((u8)kRomfsGroups[g].mt), written, kRomfsGroups[g].subdir);

        for (s32 i = 0; i < written && !cancelled; i++) {
            if (CheckCancelPressed(pad)) {
                cancelled = true;
                break;
            }
            u64 tid = keys[i].id;
            FsStorage st;
            memset(&st, 0, sizeof(st));

            Result orc = kRomfsGroups[g].by_prog_id
                ? fsOpenDataStorageByProgramId(&st, tid)
                : fsOpenDataStorageByDataId(&st, tid, NcmStorageId_BuiltInSystem);
            if (R_FAILED(orc)) {
                no_romfs++;
                continue;
            }

            s64 sz = 0;
            Result src = fsStorageGetSize(&st, &sz);
            if (R_FAILED(src) || sz <= 0) {
                errors++;
                LogMsg("    ERR GetSize(%016llx): rc=0x%08x sz=%lld\n",
                       (unsigned long long)tid, src, (long long)sz);
                fsStorageClose(&st);
                continue;
            }

            char rel_name[96], out_path[320], sha_hex[65];
            snprintf(rel_name, sizeof(rel_name), "%s/%016llx.romfs",
                     kRomfsGroups[g].subdir, (unsigned long long)tid);
            snprintf(out_path, sizeof(out_path), "%s/%s", ROMFS_DUMP_DIR, rel_name);

            if (FileExistsExactSize(out_path, sz)) {
                skipped++;
                total_bytes += (u64)sz;
                fsStorageClose(&st);
                continue;
            }

            u64 wb = 0;
            Result drc = DumpFsStorageToFile(&st, out_path, sz, &wb, sha_hex, sizeof(sha_hex));
            fsStorageClose(&st);

            if (R_SUCCEEDED(drc)) {
                dumped++;
                total_bytes += wb;
                fprintf(manifest, "%s\t%016llx\t0x%08x\t%s\t%llu\t%s\n",
                        kRomfsGroups[g].subdir, (unsigned long long)tid,
                        keys[i].version, rel_name, (unsigned long long)wb, sha_hex);
                LogFileOnly("  OK %-28s %10llu B  sha256=%s\n",
                            rel_name, (unsigned long long)wb, sha_hex);
                if (!kRomfsGroups[g].by_prog_id || (dumped % 10) == 0 || wb >= (4ULL * 1024ULL * 1024ULL)) {
                    LogMsg("    [%u] %s (%.2f MB)\n",
                           dumped, rel_name, (double)wb / (1024.0 * 1024.0));
                }
            } else {
                errors++;
                LogMsg("    ERR %s rc=0x%08x\n", rel_name, drc);
            }
        }
    }

    fclose(manifest);
    free(keys);

    long elapsed = (long)(time(NULL) - t0);
    LogMsg(ANSI_GREEN "\n[Y] RomFS %s in %ld s: dumped=%u skipped=%u no_romfs=%u errors=%u total=%.2f MB\n" ANSI_RESET,
           cancelled ? "CANCELLED" : "DONE",
           elapsed, dumped, skipped, no_romfs, errors,
           (double)total_bytes / (1024.0 * 1024.0));
}

static void DumpBisBootPartitions(PadState *pad) {
    if (!EnsureDir(BIS_BOOT_DUMP_DIR)) {
        LogMsg(ANSI_RED "\n[L] Failed to create %s (errno=%d)\n" ANSI_RESET, BIS_BOOT_DUMP_DIR, errno);
        return;
    }

    FILE *manifest = OpenManifestAppend(
        BIS_BOOT_DUMP_DIR "/manifest.txt",
        "# nx2-fw-dumper BIS Boot/Package2/DTB manifest\n"
        "# id\tname\tsize\tsha256\tstatus\n");
    if (!manifest) {
        LogMsg(ANSI_RED "\n[L] Cannot open %s/manifest.txt (errno=%d)\n" ANSI_RESET, BIS_BOOT_DUMP_DIR, errno);
        return;
    }

    time_t t0 = time(NULL);
    u32 dumped = 0, skipped = 0, locked = 0, errors = 0;
    u64 total_bytes = 0;
    bool cancelled = false;
    size_t num_parts = sizeof(kBisBootPartitions) / sizeof(kBisBootPartitions[0]);

    LogMsg(ANSI_CYAN "\n=== [L] Dumping BIS Boot / Package2 / DTB to %s ===\n" ANSI_RESET, BIS_BOOT_DUMP_DIR);

    for (size_t i = 0; i < num_parts && !cancelled; i++) {
        if (CheckCancelPressed(pad)) {
            cancelled = true;
            break;
        }
        const BisBootPartitionSpec *spec = &kBisBootPartitions[i];
        FsStorage st;
        memset(&st, 0, sizeof(st));
        Result orc = fsOpenBisStorage(&st, spec->id);
        if (R_FAILED(orc)) {
            locked++;
            fprintf(manifest, "%d\t%s\t0\t-\tOPEN_ERR_0x%08x\n", (int)spec->id, spec->name, orc);
            LogMsg("  LOCKED %-22s (id=%2d): open rc=0x%08x\n", spec->name, (int)spec->id, orc);
            continue;
        }

        s64 sz = 0;
        Result src = fsStorageGetSize(&st, &sz);
        if (R_FAILED(src) || sz <= 0) {
            errors++;
            fprintf(manifest, "%d\t%s\t0\t-\tSIZE_ERR_0x%08x\n", (int)spec->id, spec->name, src);
            LogMsg("  ERR %-22s: GetSize rc=0x%08x sz=%lld\n", spec->name, src, (long long)sz);
            fsStorageClose(&st);
            continue;
        }

        if (sz > MAX_BIS_PART_SIZE) {
            skipped++;
            fprintf(manifest, "%d\t%s\t%lld\t-\tSKIP_TOO_LARGE\n", (int)spec->id, spec->name, (long long)sz);
            LogMsg("  SKIP %-22s: %.2f MB > 256 MB cap\n",
                   spec->name, (double)sz / (1024.0 * 1024.0));
            fsStorageClose(&st);
            continue;
        }

        char out_path[320];
        snprintf(out_path, sizeof(out_path), "%s/%s.bin", BIS_BOOT_DUMP_DIR, spec->name);
        if (FileExistsExactSize(out_path, sz)) {
            skipped++;
            total_bytes += (u64)sz;
            LogMsg("  EXISTS %-22s (%.2f MB)\n", spec->name, (double)sz / (1024.0 * 1024.0));
            fsStorageClose(&st);
            continue;
        }

        u64 wb = 0;
        char sha_hex[65];
        Result drc = DumpFsStorageToFile(&st, out_path, sz, &wb, sha_hex, sizeof(sha_hex));
        fsStorageClose(&st);

        if (R_SUCCEEDED(drc)) {
            dumped++;
            total_bytes += wb;
            fprintf(manifest, "%d\t%s\t%llu\t%s\tOK\n",
                    (int)spec->id, spec->name, (unsigned long long)wb, sha_hex);
            LogMsg("  OK %-22s (%.2f MB) sha=%.16s...\n",
                   spec->name, (double)wb / (1024.0 * 1024.0), sha_hex);
        } else {
            errors++;
            fprintf(manifest, "%d\t%s\t%lld\t-\tREAD_ERR_0x%08x\n",
                    (int)spec->id, spec->name, (long long)sz, drc);
            LogMsg("  ERR %-22s: read rc=0x%08x\n", spec->name, drc);
        }
    }

    fclose(manifest);

    long elapsed = (long)(time(NULL) - t0);
    LogMsg(ANSI_GREEN "\n[L] BIS Boot %s in %ld s: dumped=%u skipped=%u locked=%u errors=%u total=%.2f MB\n" ANSI_RESET,
           cancelled ? "CANCELLED" : "DONE",
           elapsed, dumped, skipped, locked, errors,
           (double)total_bytes / (1024.0 * 1024.0));
}

static void DumpEverything(PadState *pad) {
    LogMsg(ANSI_CYAN "\n=== [R] FULL FIRMWARE DUMP: [L] + [X] + [Y] + [A] ===\n" ANSI_RESET);
    DumpBisBootPartitions(pad);
    if (!CheckCancelPressed(pad)) DumpSystemExefs(pad);
    if (!CheckCancelPressed(pad)) DumpAllSystemRomfs(pad);
    if (!CheckCancelPressed(pad)) DumpInstallableFirmware(pad);
    LogMsg(ANSI_GREEN "\n=== [R] Full Firmware Dump sequence finished! ===\n" ANSI_RESET);
}

static void PrintMenu(void) {
    LogMsg("\n------------------------------------------------------------\n");
    LogMsg("Status: MetaDB=%s CS=%s(%d) fsp-ldr=%s RomFS=%s/%s BIS-Boot=%u\n",
           g_state.db_ok ? "OK" : "FAIL",
           g_state.cs_ok ? "OK" : "FAIL",
           g_state.storage_content_count,
           g_state.fsldr_ok ? "OK" : "FAIL",
           g_state.romfs_data_ok ? "Data" : "-",
           g_state.romfs_prog_ok ? "Prog" : "-",
           g_state.bis_boot_readable);
    LogMsg("  [R] Dump FULL Firmware (ALL: Boot/DTB + ExeFS + RomFS + NCAs)\n");
    LogMsg("  [A] Dump 299 BuiltInSystem NCAs      -> %s/\n", FW_DUMP_DIR);
    LogMsg("  [X] Dump 90 SystemProgram ExeFS       -> %s/\n", EXEFS_DUMP_DIR);
    LogMsg("  [Y] Dump ALL Decrypted RomFS          -> %s/\n", ROMFS_DUMP_DIR);
    LogMsg("  [L] Dump Boot / Package2 / DTB BIS    -> %s/\n", BIS_BOOT_DUMP_DIR);
    LogMsg("  [+] Exit   (log: %s)\n", LOG_PATH);
    LogMsg("------------------------------------------------------------\n");
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    memset(&g_state, 0, sizeof(g_state));
    LogOpen();

    g_io_buf = aligned_alloc(0x1000, IO_BUF_SIZE);
    if (!g_io_buf) {
        LogMsg(ANSI_RED "Failed to allocate %d-byte page-aligned IO buffer!\n" ANSI_RESET, IO_BUF_SIZE);
    } else {
        RunStartupProbe();
    }

    PrintMenu();

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);

        if (kDown & HidNpadButton_Plus) {
            break;
        }
        if (g_io_buf && (kDown & HidNpadButton_R)) {
            DumpEverything(&pad);
            PrintMenu();
        } else if (g_io_buf && (kDown & HidNpadButton_A)) {
            DumpInstallableFirmware(&pad);
            PrintMenu();
        } else if (g_io_buf && (kDown & HidNpadButton_X)) {
            DumpSystemExefs(&pad);
            PrintMenu();
        } else if (g_io_buf && (kDown & HidNpadButton_Y)) {
            DumpAllSystemRomfs(&pad);
            PrintMenu();
        } else if (g_io_buf && (kDown & HidNpadButton_L)) {
            DumpBisBootPartitions(&pad);
            PrintMenu();
        }

        consoleUpdate(NULL);
    }

    if (g_state.cs_ok) ncmContentStorageClose(&g_state.cs);
    if (g_state.db_ok) ncmContentMetaDatabaseClose(&g_state.db);
    if (g_state.fsldr_init_ok) fsldrExit();
    if (g_state.ncm_init_ok) ncmExit();

    free(g_io_buf);
    g_io_buf = NULL;

    LogMsg("Exiting nx2-fw-dumper cleanly.\n");
    LogClose();
    consoleExit(NULL);
    return 0;
}
