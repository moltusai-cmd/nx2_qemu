/*
 * Switch 2 Hybrid OS -> Host Disk SaveData MMIO Bridge
 *
 * Exposes a 64 KiB MMIO window (0x090D0000..0x090DFFFF on mach-virt)
 * allowing fs_nx2 to persist SaveData metadata and files synchronously
 * to a host directory configured via NX2_SAVE_DIR.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "hw/sysbus.h"
#include "qemu/module.h"
#include "qapi/error.h"

#include <dirent.h>
#include <sys/stat.h>

#define TYPE_NX2_SAVE_BRIDGE "nx2-save-bridge"
OBJECT_DECLARE_SIMPLE_TYPE(Nx2SaveBridgeState, NX2_SAVE_BRIDGE)

#define NX2_SAVE_MAGIC       0x5332584EU /* "NX2S" */
#define NX2_SAVE_META_MAGIC  0x4D32584EU /* "NX2M" */
#define NX2_SAVE_VERSION     1U
#define NX2_SAVE_MMIO_SIZE   0x10000U
#define NX2_SAVE_SRAM_OFF    0x1000U
#define NX2_SAVE_SRAM_SIZE   0xF000U

#define REG_MAGIC            0x0000U
#define REG_VERSION          0x0004U
#define REG_STATUS           0x0008U
#define REG_CMD              0x000CU
#define REG_LEN              0x0010U
#define REG_DOORBELL         0x0014U
#define REG_RESULT           0x0018U
#define REG_OUT_LEN          0x001CU
#define REG_ARG0             0x0020U
#define REG_ARG1             0x0024U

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

#define REC_END               0U
#define REC_SAVE              1U
#define REC_DIR               2U
#define REC_FILE              3U

typedef struct QEMU_PACKED Nx2SaveMeta {
    uint32_t magic;
    uint32_t version;
    uint64_t key;
    uint8_t  space_id;
    uint8_t  save_type;
    uint8_t  rank;
    uint8_t  pad0;
    uint16_t index;
    uint16_t pad1;
    uint64_t app_id;
    uint64_t sys_save_id;
    uint64_t size;
    uint8_t  uid[16];
    uint8_t  extra_data[0x200];
} Nx2SaveMeta;

QEMU_BUILD_BUG_ON(sizeof(Nx2SaveMeta) != 0x240);

typedef struct QEMU_PACKED CmdDeleteSavePayload {
    uint64_t key;
} CmdDeleteSavePayload;

typedef struct QEMU_PACKED CmdCreateFilePayload {
    uint64_t key;
    uint64_t size;
    char     path[128];
} CmdCreateFilePayload;

typedef struct QEMU_PACKED CmdDeleteFilePayload {
    uint64_t key;
    char     path[128];
} CmdDeleteFilePayload;

typedef struct QEMU_PACKED CmdCreateDirPayload {
    uint64_t key;
    char     path[128];
} CmdCreateDirPayload;

typedef struct QEMU_PACKED CmdDeleteTreePayload {
    uint64_t key;
    uint32_t keep_self;
    uint32_t pad;
    char     path[128];
} CmdDeleteTreePayload;

typedef struct QEMU_PACKED CmdRenamePathPayload {
    uint64_t key;
    char     old_path[128];
    char     new_path[128];
} CmdRenamePathPayload;

typedef struct QEMU_PACKED CmdWriteChunkPayload {
    uint64_t key;
    uint64_t offset;
    uint32_t data_len;
    uint32_t pad;
    char     path[128];
} CmdWriteChunkPayload;

QEMU_BUILD_BUG_ON(sizeof(CmdWriteChunkPayload) != 152);

typedef struct QEMU_PACKED CmdSetSizePayload {
    uint64_t key;
    uint64_t new_size;
    char     path[128];
} CmdSetSizePayload;

typedef struct QEMU_PACKED StreamRecDir {
    uint32_t rec_type;
    uint64_t key;
    char     path[128];
} StreamRecDir;

typedef struct QEMU_PACKED StreamRecFile {
    uint32_t rec_type;
    uint64_t key;
    uint64_t file_size;
    uint64_t data_len;
    char     path[128];
} StreamRecFile;

typedef struct Nx2SaveBridgeState {
    SysBusDevice parent_obj;
    MemoryRegion container;
    MemoryRegion iomem;
    MemoryRegion sram_ram;
    QemuMutex lock;
    bool enabled;
    char *save_dir;
    uint32_t cmd;
    uint32_t len;
    uint32_t result;
    uint32_t out_len;
    uint32_t arg0;
    uint32_t arg1;
    uint8_t *load_buf;
    size_t load_len;
} Nx2SaveBridgeState;

static bool mkdir_p(const char *path)
{
    if (!path || !path[0]) {
        return false;
    }
    g_autofree char *tmp = g_strdup(path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                return false;
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        return false;
    }
    return true;
}

static bool write_all_fd(int fd, const uint8_t *buf, size_t len)
{
    size_t done = 0;
    while (done < len) {
        ssize_t n = write(fd, buf + done, len - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        done += (size_t)n;
    }
    return true;
}

static bool pwrite_all_fd(int fd, const uint8_t *buf, size_t len, off_t off)
{
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(fd, buf + done, len - done, off + (off_t)done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        done += (size_t)n;
    }
    return true;
}

static bool remove_rf(const char *path)
{
    struct stat st;
    if (lstat(path, &st) != 0) {
        return errno == ENOENT;
    }
    if (!S_ISDIR(st.st_mode)) {
        return unlink(path) == 0 || errno == ENOENT;
    }
    DIR *d = opendir(path);
    if (!d) {
        return errno == ENOENT;
    }
    bool ok = true;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        g_autofree char *child = g_build_filename(path, ent->d_name, NULL);
        if (!remove_rf(child)) {
            ok = false;
        }
    }
    closedir(d);
    if (rmdir(path) != 0 && errno != ENOENT) {
        ok = false;
    }
    return ok;
}

static bool remove_children(const char *dir_path)
{
    DIR *d = opendir(dir_path);
    if (!d) {
        return errno == ENOENT;
    }
    bool ok = true;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        g_autofree char *child = g_build_filename(dir_path, ent->d_name, NULL);
        if (!remove_rf(child)) {
            ok = false;
        }
    }
    closedir(d);
    return ok;
}

static bool sanitize_rel_path(const char *raw_path, size_t max_len,
                              char *rel_out, size_t rel_out_sz, bool allow_root)
{
    if (!raw_path || max_len == 0 || rel_out_sz < 2) {
        return false;
    }
    size_t slen = strnlen(raw_path, max_len);
    g_autofree char *copy = g_strndup(raw_path, slen);
    size_t i = 0;
    size_t j = 0;
    bool in_seg = false;
    size_t seg_start = 0;

    while (copy[i] != '\0') {
        char c = copy[i++];
        if (c == '\\') {
            return false;
        }
        if (c == '/') {
            if (in_seg) {
                size_t seg_len = j - seg_start;
                if ((seg_len == 1 && rel_out[seg_start] == '.') ||
                    (seg_len == 2 && rel_out[seg_start] == '.' && rel_out[seg_start + 1] == '.')) {
                    return false;
                }
                if (j + 1 >= rel_out_sz) {
                    return false;
                }
                rel_out[j++] = '/';
                in_seg = false;
            }
            continue;
        }
        if (!in_seg) {
            in_seg = true;
            seg_start = j;
        }
        if (j + 1 >= rel_out_sz) {
            return false;
        }
        rel_out[j++] = c;
    }
    if (in_seg) {
        size_t seg_len = j - seg_start;
        if ((seg_len == 1 && rel_out[seg_start] == '.') ||
            (seg_len == 2 && rel_out[seg_start] == '.' && rel_out[seg_start + 1] == '.')) {
            return false;
        }
    } else if (j > 0 && rel_out[j - 1] == '/') {
        j--;
    }
    rel_out[j] = '\0';
    if (j == 0) {
        return allow_root;
    }
    return true;
}

static char *build_save_files_path(const Nx2SaveBridgeState *s, uint64_t key,
                                   const char *rel_path)
{
    char key_hex[32];
    snprintf(key_hex, sizeof(key_hex), "%016" PRIx64, key);
    if (!rel_path || rel_path[0] == '\0') {
        return g_build_filename(s->save_dir, key_hex, "files", NULL);
    }
    return g_build_filename(s->save_dir, key_hex, "files", rel_path, NULL);
}

static bool ensure_parent_dir(const char *file_path)
{
    g_autofree char *dir = g_path_get_dirname(file_path);
    return mkdir_p(dir);
}

static bool is_hex16(const char *name)
{
    if (!name || strlen(name) != 16) {
        return false;
    }
    for (int i = 0; i < 16; i++) {
        if (!g_ascii_isxdigit(name[i])) {
            return false;
        }
    }
    return true;
}

static gint cmp_str_ptr(gconstpointer a, gconstpointer b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static bool walk_files_append(GByteArray *arr, uint64_t key,
                              const char *host_dir, const char *guest_prefix)
{
    DIR *d = opendir(host_dir);
    if (!d) {
        return true;
    }
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        g_ptr_array_add(names, g_strdup(ent->d_name));
    }
    closedir(d);

    g_ptr_array_sort(names, cmp_str_ptr);

    for (guint idx = 0; idx < names->len; idx++) {
        const char *name = g_ptr_array_index(names, idx);
        g_autofree char *child_host = g_build_filename(host_dir, name, NULL);
        g_autofree char *child_guest = (strcmp(guest_prefix, "/") == 0)
                                           ? g_strdup_printf("/%s", name)
                                           : g_strdup_printf("%s/%s", guest_prefix, name);
        if (strlen(child_guest) >= 128) {
            continue;
        }
        struct stat st;
        if (lstat(child_host, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            StreamRecDir rec;
            memset(&rec, 0, sizeof(rec));
            rec.rec_type = cpu_to_le32(REC_DIR);
            rec.key = cpu_to_le64(key);
            snprintf(rec.path, sizeof(rec.path), "%s", child_guest);
            g_byte_array_append(arr, (const guint8 *)&rec, sizeof(rec));
            if (!walk_files_append(arr, key, child_host, child_guest)) {
                g_ptr_array_free(names, TRUE);
                return false;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (st.st_size < 0 || (uint64_t)st.st_size > (128ULL * 1024ULL * 1024ULL)) {
                continue;
            }
            size_t file_sz = (size_t)st.st_size;
            g_autofree uint8_t *buf = file_sz ? g_malloc(file_sz) : NULL;
            size_t read_total = 0;
            if (file_sz > 0) {
                int fd = open(child_host, O_RDONLY);
                if (fd < 0) {
                    continue;
                }
                while (read_total < file_sz) {
                    ssize_t n = read(fd, buf + read_total, file_sz - read_total);
                    if (n < 0) {
                        if (errno == EINTR) {
                            continue;
                        }
                        break;
                    }
                    if (n == 0) {
                        break;
                    }
                    read_total += (size_t)n;
                }
                close(fd);
                if (read_total < file_sz) {
                    file_sz = read_total;
                }
            }
            size_t trimmed_len = file_sz;
            while (trimmed_len > 0 && buf[trimmed_len - 1] == 0) {
                trimmed_len--;
            }

            StreamRecFile rec;
            memset(&rec, 0, sizeof(rec));
            rec.rec_type = cpu_to_le32(REC_FILE);
            rec.key = cpu_to_le64(key);
            rec.file_size = cpu_to_le64((uint64_t)st.st_size);
            rec.data_len = cpu_to_le64((uint64_t)trimmed_len);
            snprintf(rec.path, sizeof(rec.path), "%s", child_guest);
            g_byte_array_append(arr, (const guint8 *)&rec, sizeof(rec));
            if (trimmed_len > 0) {
                g_byte_array_append(arr, buf, (guint)trimmed_len);
            }
        }
    }

    g_ptr_array_free(names, TRUE);
    return true;
}

static uint32_t handle_save_meta(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(Nx2SaveMeta)) {
        return 1U;
    }
    Nx2SaveMeta meta;
    memcpy(&meta, sram, sizeof(meta));
    if (le32_to_cpu(meta.magic) != NX2_SAVE_META_MAGIC ||
        le32_to_cpu(meta.version) != NX2_SAVE_VERSION) {
        return 2U;
    }
    uint64_t key = le64_to_cpu(meta.key);
    char key_hex[32];
    snprintf(key_hex, sizeof(key_hex), "%016" PRIx64, key);

    g_autofree char *files_dir = g_build_filename(s->save_dir, key_hex, "files", NULL);
    if (!mkdir_p(files_dir)) {
        return 3U;
    }

    g_autofree char *meta_tmp = g_build_filename(s->save_dir, key_hex, "meta.bin.tmp", NULL);
    g_autofree char *meta_dst = g_build_filename(s->save_dir, key_hex, "meta.bin", NULL);
    int fd = open(meta_tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return 4U;
    }
    bool ok = write_all_fd(fd, (const uint8_t *)&meta, sizeof(meta));
    if (close(fd) != 0) {
        ok = false;
    }
    if (!ok || rename(meta_tmp, meta_dst) != 0) {
        unlink(meta_tmp);
        return 5U;
    }
    return 0U;
}

static uint32_t handle_delete_save(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdDeleteSavePayload)) {
        return 1U;
    }
    CmdDeleteSavePayload p;
    memcpy(&p, sram, sizeof(p));
    char key_hex[32];
    snprintf(key_hex, sizeof(key_hex), "%016" PRIx64, le64_to_cpu(p.key));
    g_autofree char *save_path = g_build_filename(s->save_dir, key_hex, NULL);
    return remove_rf(save_path) ? 0U : 6U;
}

static uint32_t handle_create_file(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdCreateFilePayload)) {
        return 1U;
    }
    CmdCreateFilePayload p;
    memcpy(&p, sram, sizeof(p));
    char rel[128];
    if (!sanitize_rel_path(p.path, sizeof(p.path), rel, sizeof(rel), false)) {
        return 2U;
    }
    g_autofree char *host = build_save_files_path(s, le64_to_cpu(p.key), rel);
    if (!ensure_parent_dir(host)) {
        return 3U;
    }
    int fd = open(host, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return 4U;
    }
    uint64_t sz = le64_to_cpu(p.size);
    int trc = (sz <= (uint64_t)OFF_MAX) ? ftruncate(fd, (off_t)sz) : -1;
    close(fd);
    return (trc == 0) ? 0U : 5U;
}

static uint32_t handle_delete_file(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdDeleteFilePayload)) {
        return 1U;
    }
    CmdDeleteFilePayload p;
    memcpy(&p, sram, sizeof(p));
    char rel[128];
    if (!sanitize_rel_path(p.path, sizeof(p.path), rel, sizeof(rel), false)) {
        return 2U;
    }
    g_autofree char *host = build_save_files_path(s, le64_to_cpu(p.key), rel);
    if (unlink(host) != 0 && errno != ENOENT) {
        return 4U;
    }
    return 0U;
}

static uint32_t handle_create_dir(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdCreateDirPayload)) {
        return 1U;
    }
    CmdCreateDirPayload p;
    memcpy(&p, sram, sizeof(p));
    char rel[128];
    if (!sanitize_rel_path(p.path, sizeof(p.path), rel, sizeof(rel), true)) {
        return 2U;
    }
    g_autofree char *host = build_save_files_path(s, le64_to_cpu(p.key), rel);
    return mkdir_p(host) ? 0U : 3U;
}

static uint32_t handle_delete_tree(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdDeleteTreePayload)) {
        return 1U;
    }
    CmdDeleteTreePayload p;
    memcpy(&p, sram, sizeof(p));
    char rel[128];
    if (!sanitize_rel_path(p.path, sizeof(p.path), rel, sizeof(rel), true)) {
        return 2U;
    }
    uint64_t key = le64_to_cpu(p.key);
    g_autofree char *host = build_save_files_path(s, key, rel);
    if (rel[0] == '\0') {
        return remove_children(host) ? 0U : 6U;
    }
    if (!remove_rf(host)) {
        return 6U;
    }
    if (le32_to_cpu(p.keep_self) != 0) {
        return mkdir_p(host) ? 0U : 3U;
    }
    return 0U;
}

static uint32_t handle_rename_path(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdRenamePathPayload)) {
        return 1U;
    }
    CmdRenamePathPayload p;
    memcpy(&p, sram, sizeof(p));
    char old_rel[128];
    char new_rel[128];
    if (!sanitize_rel_path(p.old_path, sizeof(p.old_path), old_rel, sizeof(old_rel), false) ||
        !sanitize_rel_path(p.new_path, sizeof(p.new_path), new_rel, sizeof(new_rel), false)) {
        return 2U;
    }
    uint64_t key = le64_to_cpu(p.key);
    g_autofree char *old_host = build_save_files_path(s, key, old_rel);
    g_autofree char *new_host = build_save_files_path(s, key, new_rel);
    if (!ensure_parent_dir(new_host)) {
        return 3U;
    }
    struct stat st;
    if (lstat(new_host, &st) == 0 && !S_ISDIR(st.st_mode)) {
        unlink(new_host);
    }
    return (rename(old_host, new_host) == 0) ? 0U : 5U;
}

static uint32_t handle_write_chunk(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdWriteChunkPayload)) {
        return 1U;
    }
    CmdWriteChunkPayload p;
    memcpy(&p, sram, sizeof(p));
    uint32_t data_len = le32_to_cpu(p.data_len);
    if (len < sizeof(CmdWriteChunkPayload) + data_len) {
        return 1U;
    }
    char rel[128];
    if (!sanitize_rel_path(p.path, sizeof(p.path), rel, sizeof(rel), false)) {
        return 2U;
    }
    g_autofree char *host = build_save_files_path(s, le64_to_cpu(p.key), rel);
    if (!ensure_parent_dir(host)) {
        return 3U;
    }
    int fd = open(host, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return 4U;
    }
    uint64_t offset = le64_to_cpu(p.offset);
    bool ok = (offset <= (uint64_t)OFF_MAX);
    if (ok && data_len > 0) {
        ok = pwrite_all_fd(fd, sram + sizeof(CmdWriteChunkPayload), data_len, (off_t)offset);
    }
    close(fd);
    return ok ? 0U : 5U;
}

static uint32_t handle_set_size(Nx2SaveBridgeState *s, const uint8_t *sram, uint32_t len)
{
    if (len < sizeof(CmdSetSizePayload)) {
        return 1U;
    }
    CmdSetSizePayload p;
    memcpy(&p, sram, sizeof(p));
    char rel[128];
    if (!sanitize_rel_path(p.path, sizeof(p.path), rel, sizeof(rel), false)) {
        return 2U;
    }
    g_autofree char *host = build_save_files_path(s, le64_to_cpu(p.key), rel);
    if (!ensure_parent_dir(host)) {
        return 3U;
    }
    int fd = open(host, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return 4U;
    }
    uint64_t sz = le64_to_cpu(p.new_size);
    int trc = (sz <= (uint64_t)OFF_MAX) ? ftruncate(fd, (off_t)sz) : -1;
    close(fd);
    return (trc == 0) ? 0U : 5U;
}

static uint32_t handle_load_begin(Nx2SaveBridgeState *s)
{
    g_free(s->load_buf);
    s->load_buf = NULL;
    s->load_len = 0;

    GByteArray *arr = g_byte_array_new();
    DIR *d = opendir(s->save_dir);
    if (d) {
        GPtrArray *save_names = g_ptr_array_new_with_free_func(g_free);
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (is_hex16(ent->d_name)) {
                g_ptr_array_add(save_names, g_strdup(ent->d_name));
            }
        }
        closedir(d);
        g_ptr_array_sort(save_names, cmp_str_ptr);

        for (guint i = 0; i < save_names->len; i++) {
            const char *sname = g_ptr_array_index(save_names, i);
            g_autofree char *meta_path = g_build_filename(s->save_dir, sname, "meta.bin", NULL);
            int fd = open(meta_path, O_RDONLY);
            if (fd < 0) {
                continue;
            }
            Nx2SaveMeta meta;
            size_t got = 0;
            while (got < sizeof(meta)) {
                ssize_t n = read(fd, ((uint8_t *)&meta) + got, sizeof(meta) - got);
                if (n <= 0) {
                    if (n < 0 && errno == EINTR) {
                        continue;
                    }
                    break;
                }
                got += (size_t)n;
            }
            close(fd);
            if (got != sizeof(meta) ||
                le32_to_cpu(meta.magic) != NX2_SAVE_META_MAGIC ||
                le32_to_cpu(meta.version) != NX2_SAVE_VERSION) {
                continue;
            }
            uint32_t rec_type = cpu_to_le32(REC_SAVE);
            g_byte_array_append(arr, (const guint8 *)&rec_type, sizeof(rec_type));
            g_byte_array_append(arr, (const guint8 *)&meta, sizeof(meta));

            g_autofree char *files_dir = g_build_filename(s->save_dir, sname, "files", NULL);
            walk_files_append(arr, le64_to_cpu(meta.key), files_dir, "/");
        }
        g_ptr_array_free(save_names, TRUE);
    }

    uint32_t end_rec = cpu_to_le32(REC_END);
    g_byte_array_append(arr, (const guint8 *)&end_rec, sizeof(end_rec));

    s->load_len = arr->len;
    s->load_buf = g_byte_array_free(arr, FALSE);
    s->out_len = (uint32_t)s->load_len;
    return 0U;
}

static uint32_t handle_load_read(Nx2SaveBridgeState *s, uint8_t *sram)
{
    if (!s->load_buf || s->arg0 >= s->load_len) {
        s->out_len = 0;
        return 0U;
    }
    size_t rem = s->load_len - s->arg0;
    uint32_t req = s->arg1;
    if (req > NX2_SAVE_SRAM_SIZE) {
        req = NX2_SAVE_SRAM_SIZE;
    }
    if ((size_t)req > rem) {
        req = (uint32_t)rem;
    }
    if (req > 0) {
        memcpy(sram, s->load_buf + s->arg0, req);
    }
    s->out_len = req;
    return 0U;
}

static uint32_t handle_load_end(Nx2SaveBridgeState *s)
{
    g_free(s->load_buf);
    s->load_buf = NULL;
    s->load_len = 0;
    s->out_len = 0;
    return 0U;
}

static void nx2_save_bridge_exec_locked(Nx2SaveBridgeState *s)
{
    s->out_len = 0;
    if (!s->enabled) {
        s->result = 100U;
        return;
    }
    uint8_t *sram = (uint8_t *)memory_region_get_ram_ptr(&s->sram_ram);
    uint32_t len = s->len;
    if (len > NX2_SAVE_SRAM_SIZE) {
        len = NX2_SAVE_SRAM_SIZE;
    }

    switch (s->cmd) {
    case SAVE_CMD_SAVE_META:
        s->result = handle_save_meta(s, sram, len);
        break;
    case SAVE_CMD_DELETE_SAVE:
        s->result = handle_delete_save(s, sram, len);
        break;
    case SAVE_CMD_CREATE_FILE:
        s->result = handle_create_file(s, sram, len);
        break;
    case SAVE_CMD_DELETE_FILE:
        s->result = handle_delete_file(s, sram, len);
        break;
    case SAVE_CMD_CREATE_DIR:
        s->result = handle_create_dir(s, sram, len);
        break;
    case SAVE_CMD_DELETE_TREE:
        s->result = handle_delete_tree(s, sram, len);
        break;
    case SAVE_CMD_RENAME_PATH:
        s->result = handle_rename_path(s, sram, len);
        break;
    case SAVE_CMD_WRITE_CHUNK:
        s->result = handle_write_chunk(s, sram, len);
        break;
    case SAVE_CMD_SET_SIZE:
        s->result = handle_set_size(s, sram, len);
        break;
    case SAVE_CMD_LOAD_BEGIN:
        s->result = handle_load_begin(s);
        break;
    case SAVE_CMD_LOAD_READ:
        s->result = handle_load_read(s, sram);
        break;
    case SAVE_CMD_LOAD_END:
        s->result = handle_load_end(s);
        break;
    default:
        s->result = 99U;
        break;
    }
}

static uint64_t nx2_save_bridge_read(void *opaque, hwaddr offset, unsigned size)
{
    Nx2SaveBridgeState *s = NX2_SAVE_BRIDGE(opaque);
    uint64_t val = 0;
    (void)size;

    qemu_mutex_lock(&s->lock);
    switch (offset) {
    case REG_MAGIC:
        val = NX2_SAVE_MAGIC;
        break;
    case REG_VERSION:
        val = NX2_SAVE_VERSION;
        break;
    case REG_STATUS:
        val = s->enabled ? 1ULL : 0ULL;
        break;
    case REG_CMD:
        val = s->cmd;
        break;
    case REG_LEN:
        val = s->len;
        break;
    case REG_RESULT:
        val = s->result;
        break;
    case REG_OUT_LEN:
        val = s->out_len;
        break;
    case REG_ARG0:
        val = s->arg0;
        break;
    case REG_ARG1:
        val = s->arg1;
        break;
    default:
        val = 0;
        break;
    }
    qemu_mutex_unlock(&s->lock);
    return val;
}

static void nx2_save_bridge_write(void *opaque, hwaddr offset,
                                  uint64_t value, unsigned size)
{
    Nx2SaveBridgeState *s = NX2_SAVE_BRIDGE(opaque);
    (void)size;

    qemu_mutex_lock(&s->lock);
    switch (offset) {
    case REG_CMD:
        s->cmd = (uint32_t)value;
        break;
    case REG_LEN:
        s->len = ((uint32_t)value <= NX2_SAVE_SRAM_SIZE)
                     ? (uint32_t)value
                     : NX2_SAVE_SRAM_SIZE;
        break;
    case REG_DOORBELL:
        if (value != 0) {
            nx2_save_bridge_exec_locked(s);
        }
        break;
    case REG_ARG0:
        s->arg0 = (uint32_t)value;
        break;
    case REG_ARG1:
        s->arg1 = (uint32_t)value;
        break;
    default:
        break;
    }
    qemu_mutex_unlock(&s->lock);
}

static const MemoryRegionOps nx2_save_bridge_ops = {
    .read = nx2_save_bridge_read,
    .write = nx2_save_bridge_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 8,
    .impl.min_access_size = 1,
    .impl.max_access_size = 8,
};

static void nx2_save_bridge_init(Object *obj)
{
    Nx2SaveBridgeState *s = NX2_SAVE_BRIDGE(obj);
    SysBusDevice *dev = SYS_BUS_DEVICE(obj);

    s->enabled = false;
    s->save_dir = NULL;
    s->cmd = 0;
    s->len = 0;
    s->result = 0;
    s->out_len = 0;
    s->arg0 = 0;
    s->arg1 = 0;
    s->load_buf = NULL;
    s->load_len = 0;

    const char *dir = getenv("NX2_SAVE_DIR");
    if (dir && dir[0] != '\0') {
        s->save_dir = g_strdup(dir);
        if (mkdir_p(s->save_dir)) {
            s->enabled = true;
        }
    }

    qemu_mutex_init(&s->lock);
    memory_region_init(&s->container, obj, TYPE_NX2_SAVE_BRIDGE, NX2_SAVE_MMIO_SIZE);
    memory_region_init_io(&s->iomem, obj, &nx2_save_bridge_ops, s,
                          TYPE_NX2_SAVE_BRIDGE ".regs", NX2_SAVE_SRAM_OFF);
    memory_region_init_ram(&s->sram_ram, obj, TYPE_NX2_SAVE_BRIDGE ".sram",
                           NX2_SAVE_SRAM_SIZE, &error_fatal);
    memory_region_add_subregion(&s->container, 0, &s->iomem);
    memory_region_add_subregion(&s->container, NX2_SAVE_SRAM_OFF, &s->sram_ram);
    sysbus_init_mmio(dev, &s->container);
}

static void nx2_save_bridge_finalize(Object *obj)
{
    Nx2SaveBridgeState *s = NX2_SAVE_BRIDGE(obj);

    qemu_mutex_lock(&s->lock);
    g_free(s->load_buf);
    s->load_buf = NULL;
    g_free(s->save_dir);
    s->save_dir = NULL;
    qemu_mutex_unlock(&s->lock);
    qemu_mutex_destroy(&s->lock);
}

static void nx2_save_bridge_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    dc->user_creatable = false;
    (void)data;
}

static const TypeInfo nx2_save_bridge_info = {
    .name              = TYPE_NX2_SAVE_BRIDGE,
    .parent            = TYPE_SYS_BUS_DEVICE,
    .instance_size     = sizeof(Nx2SaveBridgeState),
    .instance_init     = nx2_save_bridge_init,
    .instance_finalize = nx2_save_bridge_finalize,
    .class_init        = nx2_save_bridge_class_init,
};

static void nx2_save_bridge_register_types(void)
{
    type_register_static(&nx2_save_bridge_info);
}

type_init(nx2_save_bridge_register_types)
