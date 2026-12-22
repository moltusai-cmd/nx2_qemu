#include <switch.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x200000;

void __appInit(void) {}
void __appExit(void) {}

#define MAX_SERVICES    320
#define MAX_DEFERRED    64
#define MAX_HANDLES     64
#define MAX_PROCS       64
#define MAX_SAC_SIZE    1024
#define MAX_SM_LOG_SEEN 512

#define KIND_SM_PORT    0
#define KIND_SMM_PORT   1
#define KIND_SM_SESS    2
#define KIND_SMM_SESS   3

typedef struct {
    bool   used;
    u64    name;
    Handle port_cli;
    Handle port_cli_app;
    u32    max_sessions;
    bool   is_light;
    u64    owner_pid;
} ServiceEntry;

typedef struct {
    bool   used;
    Handle srv_sess;
    u64    pid;
    u64    name;
    bool   is_cmif;
} DeferredReq;

typedef struct {
    bool used;
    u64  pid;
    u32  sac_sz;
    u8   sac[MAX_SAC_SIZE];
} ProcSac;

static ServiceEntry g_services[MAX_SERVICES];
static DeferredReq  g_deferred[MAX_DEFERRED];
static ProcSac      g_procs[MAX_PROCS];
static Handle       g_dummy_wev = INVALID_HANDLE;
static Handle       g_dummy_rev = INVALID_HANDLE;

typedef struct {
    bool used;
    u64  pid;
    u64  name;
} SmLogSeen;

static SmLogSeen    g_sm_log_seen[MAX_SM_LOG_SEEN];

static bool sm_log_once(u64 pid, u64 name) {
    for (int i = 0; i < MAX_SM_LOG_SEEN; i++) {
        if (!g_sm_log_seen[i].used) {
            g_sm_log_seen[i].used = true;
            g_sm_log_seen[i].pid = pid;
            g_sm_log_seen[i].name = name;
            return true;
        }
        if (g_sm_log_seen[i].pid == pid && g_sm_log_seen[i].name == name) {
            return false;
        }
    }
    return true;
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

static ServiceEntry *find_service(u64 name) {
    for (int i = 0; i < MAX_SERVICES; i++) {
        if (g_services[i].used && g_services[i].name == name) {
            return &g_services[i];
        }
    }
    return NULL;
}

static bool is_client_service_allowed(u64 pid, u64 name) {
    const ProcSac *entry = NULL;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].used && g_procs[i].pid == pid) {
            entry = &g_procs[i];
            break;
        }
    }
    if (!entry) {
        return true;
    }

    char sname[9];
    memcpy(sname, &name, 8);
    sname[8] = '\0';
    size_t nlen = strlen(sname);

    size_t pos = 0;
    while (pos < entry->sac_sz) {
        u8 ctrl = entry->sac[pos++];
        size_t elen = (size_t)(ctrl & 0x07U) + 1U;
        bool is_srv = (ctrl & 0x80U) != 0;
        if (pos + elen > entry->sac_sz) {
            break;
        }
        if (!is_srv) {
            if (entry->sac[pos + elen - 1] == '*') {
                size_t plen = elen - 1;
                if (nlen >= plen && memcmp(sname, &entry->sac[pos], plen) == 0) {
                    return true;
                }
            } else {
                if (nlen == elen && memcmp(sname, &entry->sac[pos], elen) == 0) {
                    return true;
                }
            }
        }
        pos += elen;
    }
    return false;
}

static void format_name(u64 name, char out[9]) {
    memcpy(out, &name, 8);
    for (int i = 0; i < 8; i++) {
        if (out[i] == '\0') {
            out[i] = ' ';
        }
    }
    out[8] = '\0';
}

static void write_tipc_reply(void *tls, u32 type, Result rc, Handle move_h, bool force_move_slot) {
    u32 nmove = (force_move_slot || move_h != INVALID_HANDLE) ? 1U : 0U;
    memset(tls, 0, 0x40);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = type,
        .num_move_handles = nmove,
        .num_data_words = 1);
    if (nmove) {
        r.move_handles[0] = (move_h != INVALID_HANDLE) ? move_h : 0U;
    }
    r.data_words[0] = (u32)rc;
}

static void write_cmif_reply(void *tls, Result rc, Handle move_h, u32 extra_words, const u32 *extra) {
    u32 nmove = (move_h != INVALID_HANDLE) ? 1U : 0U;
    HipcRequest pre = hipcMakeRequestInline(tls, .type = 0, .num_move_handles = nmove, .num_data_words = 1);
    uintptr_t off = (uintptr_t)pre.data_words - (uintptr_t)tls;
    uintptr_t aligned_off = (off + 15ULL) & ~15ULL;
    u32 pad_u32 = (u32)((aligned_off - off) / 4ULL);

    memset(tls, 0, 0x60);
    HipcRequest r = hipcMakeRequestInline(tls,
        .type = 0,
        .num_move_handles = nmove,
        .num_data_words = pad_u32 + 4U + extra_words + 4U);
    if (nmove) {
        r.move_handles[0] = move_h;
    }
    u32 *sfco = r.data_words + pad_u32;
    sfco[0] = CMIF_OUT_HEADER_MAGIC;
    sfco[1] = 0U;
    sfco[2] = (u32)rc;
    sfco[3] = 0U;
    for (u32 i = 0; i < extra_words; i++) {
        sfco[4U + i] = extra[i];
    }
}

static void write_sm_reply(void *tls, bool is_cmif, u32 tipc_type, Result rc, Handle move_h) {
    if (is_cmif) {
        write_cmif_reply(tls, rc, move_h, 0U, NULL);
    } else {
        bool force_move_slot = (tipc_type == 17U || tipc_type == 18U);
        write_tipc_reply(tls, tipc_type, rc, move_h, force_move_slot);
    }
}

static void deliver_immediate_reply(Handle srv_sess) {
    s32 dummy_idx = -1;
    /* Wait 0 ns on an unsignaled dummy event so SendReply completes cleanly. */
    svcReplyAndReceive(&dummy_idx, &g_dummy_rev, 1, srv_sess, 0ULL);
}

static void add_active_handle(Handle *handles, int *kinds, u64 *pids, s32 *count,
                              Handle h, int kind, u64 pid) {
    static s32 s_peak_handles = 0;
    if (*count < MAX_HANDLES) {
        handles[*count] = h;
        kinds[*count] = kind;
        pids[*count] = pid;
        (*count)++;
        if (*count > s_peak_handles) {
            s_peak_handles = *count;
            if (s_peak_handles >= 40 && (s_peak_handles % 8 == 0 || s_peak_handles >= 56)) {
                dbg("[sm_nx2] active handles peak=%d/%d\n", s_peak_handles, MAX_HANDLES);
            }
        }
    } else {
        dbg("[sm_nx2] ERROR: MAX_HANDLES reached, dropping handle!\n");
        svcCloseHandle(h);
    }
}

static void remove_active_handle(Handle *handles, int *kinds, u64 *pids, s32 *count,
                                 s32 idx, bool close_handle) {
    if (close_handle) {
        svcCloseHandle(handles[idx]);
    }
    for (s32 i = idx; i + 1 < *count; i++) {
        handles[i] = handles[i + 1];
        kinds[i] = kinds[i + 1];
        pids[i] = pids[i + 1];
    }
    (*count)--;
}

static void flush_deferred(u64 name, Handle *handles, int *kinds, u64 *pids, s32 *count) {
    ServiceEntry *svc = find_service(name);
    if (!svc) {
        return;
    }
    char fname[9];
    format_name(name, fname);
    for (int i = 0; i < MAX_DEFERRED; i++) {
        if (g_deferred[i].used && g_deferred[i].name == name) {
            Handle cli_sess = INVALID_HANDLE;
            Result rc_conn = svcConnectToPort(&cli_sess, svc->port_cli);
            dbg("[sm_nx2] FLUSH GetService('%s') pid=%llu rc=0x%x\n",
                fname, (unsigned long long)g_deferred[i].pid, rc_conn);
            write_sm_reply(armGetTls(), g_deferred[i].is_cmif, 17U, rc_conn,
                           R_SUCCEEDED(rc_conn) ? cli_sess : INVALID_HANDLE);
            deliver_immediate_reply(g_deferred[i].srv_sess);
            add_active_handle(handles, kinds, pids, count, g_deferred[i].srv_sess, KIND_SM_SESS, g_deferred[i].pid);
            g_deferred[i].used = false;
        }
    }
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    Result rc_ev = svcCreateEvent(&g_dummy_wev, &g_dummy_rev);
    Handle sm_port = INVALID_HANDLE;
    Result rc_sm = svcManageNamedPort(&sm_port, "sm:", 64);
    Handle smm_srv = INVALID_HANDLE, smm_cli = INVALID_HANDLE;
    Result rc_smm = svcCreatePort(&smm_srv, &smm_cli, 4, false, "");

    if (R_FAILED(rc_ev) || R_FAILED(rc_sm) || R_FAILED(rc_smm)) {
        dbg("[sm_nx2] init failed: ev=0x%x sm=0x%x smm=0x%x\n", rc_ev, rc_sm, rc_smm);
        return 1;
    }

    u64 smm_name = 0;
    memcpy(&smm_name, "sm:m\0\0\0\0", 8);
    g_services[0] = (ServiceEntry){
        .used = true,
        .name = smm_name,
        .port_cli = smm_cli,
        .max_sessions = 4,
        .is_light = false,
        .owner_pid = 0,
    };

    Handle handles[MAX_HANDLES];
    int kinds[MAX_HANDLES];
    u64 sess_pids[MAX_HANDLES];
    s32 count = 0;
    add_active_handle(handles, kinds, sess_pids, &count, sm_port, KIND_SM_PORT, 0);
    add_active_handle(handles, kinds, sess_pids, &count, smm_srv, KIND_SMM_PORT, 0);

    dbg("[sm_nx2] ready (sm: + sm:m)\n");

    Handle reply_target = INVALID_HANDLE;
    while (true) {
        s32 idx = -1;
        Result rc = svcReplyAndReceive(&idx, handles, count, reply_target, UINT64_MAX);
        reply_target = INVALID_HANDLE;

        if (rc == MAKERESULT(1, 123)) { /* SessionClosed */
            if (idx >= 2 && idx < count) {
                remove_active_handle(handles, kinds, sess_pids, &count, idx, true);
            }
            continue;
        }
        if (R_FAILED(rc) || idx < 0 || idx >= count) {
            continue;
        }

        if (kinds[idx] == KIND_SM_PORT || kinds[idx] == KIND_SMM_PORT) {
            Handle sess = INVALID_HANDLE;
            if (R_SUCCEEDED(svcAcceptSession(&sess, handles[idx]))) {
                int skind = (kinds[idx] == KIND_SM_PORT) ? KIND_SM_SESS : KIND_SMM_SESS;
                add_active_handle(handles, kinds, sess_pids, &count, sess, skind, 0);
            }
            continue;
        }

        void *tls = armGetTls();
        HipcParsedRequest req = hipcParseRequest(tls);
        u32 type = req.meta.type;

        if (type == 2U) { /* Close */
            memset(tls, 0, 0x40);
            hipcMakeRequestInline(tls, .type = 0, .num_data_words = 0);
            reply_target = handles[idx];
            continue;
        }

        if (kinds[idx] == KIND_SMM_SESS) {
            if (type == 16U) { /* RegisterProcess */
                u64 pid = 0;
                if (req.data.data_words && req.meta.num_data_words >= 2) {
                    memcpy(&pid, req.data.data_words, sizeof(u64));
                }
                u32 sac_sz = 0;
                if (req.meta.num_send_buffers >= 1 && req.data.send_buffers != NULL) {
                    u32 buf_idx = (req.meta.num_send_buffers >= 2) ? 1U : 0U;
                    const void *sac_ptr = hipcGetBufferAddress(&req.data.send_buffers[buf_idx]);
                    size_t raw_sz = hipcGetBufferSize(&req.data.send_buffers[buf_idx]);
                    if (sac_ptr != NULL && raw_sz > 0) {
                        sac_sz = (raw_sz > MAX_SAC_SIZE) ? MAX_SAC_SIZE : (u32)raw_sz;
                        int slot = -1;
                        for (int i = 0; i < MAX_PROCS; i++) {
                            if (g_procs[i].used && g_procs[i].pid == pid) {
                                slot = i;
                                break;
                            }
                            if (slot < 0 && !g_procs[i].used) {
                                slot = i;
                            }
                        }
                        if (slot >= 0) {
                            g_procs[slot].used = true;
                            g_procs[slot].pid = pid;
                            g_procs[slot].sac_sz = sac_sz;
                            memcpy(g_procs[slot].sac, sac_ptr, sac_sz);
                        } else {
                            dbg("[sm_nx2] WARN: MAX_PROCS reached for pid=%llu\n", (unsigned long long)pid);
                        }
                    }
                }
                dbg("[sm_nx2] sm:m RegisterProcess pid=%llu sac_sz=%u\n",
                    (unsigned long long)pid, sac_sz);
                write_tipc_reply(tls, 16U, 0, INVALID_HANDLE, false);
            } else if (type == 17U) { /* UnregisterProcess */
                u64 pid = 0;
                if (req.data.data_words && req.meta.num_data_words >= 2) {
                    memcpy(&pid, req.data.data_words, sizeof(u64));
                }
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].used && g_procs[i].pid == pid) {
                        g_procs[i].used = false;
                        g_procs[i].pid = 0;
                        g_procs[i].sac_sz = 0;
                    }
                }
                write_tipc_reply(tls, 17U, 0, INVALID_HANDLE, false);
            } else {
                write_tipc_reply(tls, type, 0, INVALID_HANDLE, false);
            }
            reply_target = handles[idx];
            continue;
        }

        /* KIND_SM_SESS: normalize CMIF (type 4/5/6/7) and TIPC (type 16..20). */
        if (type == 5U || type == 7U) { /* CMIF Control (QueryPointerBufferSize) */
            u32 ptr_sz = 0U;
            write_cmif_reply(tls, 0, INVALID_HANDLE, 1U, &ptr_sz);
            reply_target = handles[idx];
            continue;
        }

        bool is_cmif = false;
        u32 sm_cmd = 0xFFFFFFFFU;
        const u32 *cmd_args = NULL;
        u32 cmd_words = 0;

        if (type == 4U || type == 6U) {
            is_cmif = true;
            if (req.data.data_words) {
                CmifInHeader *sfci = (CmifInHeader *)cmifGetAlignedDataStart(req.data.data_words, tls);
                if (sfci->magic == CMIF_IN_HEADER_MAGIC) {
                    sm_cmd = sfci->command_id;
                    cmd_args = (const u32 *)(sfci + 1);
                    uintptr_t end_off = (uintptr_t)(req.data.data_words + req.meta.num_data_words);
                    if ((uintptr_t)cmd_args < end_off) {
                        cmd_words = (u32)((end_off - (uintptr_t)cmd_args) / 4ULL);
                    }
                }
            }
        } else if (type >= 16U && type <= 20U) {
            sm_cmd = type - 16U;
            cmd_args = req.data.data_words;
            cmd_words = req.meta.num_data_words;
        }

        if (sm_cmd == 0U) { /* RegisterClient */
            sess_pids[idx] = req.pid;
            write_sm_reply(tls, is_cmif, 16U, 0, INVALID_HANDLE);
            reply_target = handles[idx];
        } else if (sm_cmd == 1U) { /* GetServiceHandle */
            u64 name = 0;
            if (cmd_args && cmd_words >= 2) {
                memcpy(&name, cmd_args, 8);
            }
            if (!is_client_service_allowed(sess_pids[idx], name)) {
                char dname[9];
                format_name(name, dname);
                dbg("[sm_nx2] DENY GetService('%s') pid=%llu (not in SAC)\n",
                    dname, (unsigned long long)sess_pids[idx]);
                write_sm_reply(tls, is_cmif, 17U, MAKERESULT(21, 8), INVALID_HANDLE);
                reply_target = handles[idx];
            } else {
                ServiceEntry *svc = find_service(name);
                bool urgent_log = (name == 0x00753a6c61746166ULL || /* "fatal:u" */
                                   name == 0x00703a6c61746166ULL || /* "fatal:p" */
                                   (name & 0xffffffULL) == 0x32786eULL || /* "nx2:*" */
                                   sess_pids[idx] == 3ULL ||
                                   !svc);
                bool first_log = urgent_log || sm_log_once(sess_pids[idx], name);
                if (first_log &&
                    (sess_pids[idx] >= 123ULL ||
                     name == 0x00753a6c61746166ULL || /* "fatal:u" */
                     name == 0x00703a6c61746166ULL))  /* "fatal:p" */ {
                    char dname[9];
                    format_name(name, dname);
                    dbg("[sm_nx2] TRACE GetService('%s') pid=%llu found=%d\n",
                        dname, (unsigned long long)sess_pids[idx], svc ? 1 : 0);
                }
                if (svc) {
                    Handle cli_sess = INVALID_HANDLE;
                    if (first_log) {
                        char dname[9];
                        format_name(name, dname);
                        dbg("[sm_nx2] GETS('%s') pid=%llu\n", dname,
                            (unsigned long long)sess_pids[idx]);
                    }
                    if ((name & 0xffffffULL) == 0x32786eULL || sess_pids[idx] == 3ULL) {
                        char dname[9];
                        format_name(name, dname);
                        dbg("[sm_nx2] PRE-CONNECT GetService('%s') pid=%llu found=1\n",
                            dname, (unsigned long long)sess_pids[idx]);
                    }
                    Result rc_c = svcConnectToPort(&cli_sess, svc->port_cli);
                    if (R_FAILED(rc_c) || (name & 0xffffffULL) == 0x32786eULL) { /* "nx2:*" */
                        char dname[9];
                        format_name(name, dname);
                        dbg("[sm_nx2] CONNECT GetService('%s') pid=%llu rc=0x%x\n",
                            dname, (unsigned long long)sess_pids[idx], rc_c);
                    }
                    write_sm_reply(tls, is_cmif, 17U, rc_c, R_SUCCEEDED(rc_c) ? cli_sess : INVALID_HANDLE);
                    reply_target = handles[idx];
                } else {
                    int slot = -1;
                    for (int i = 0; i < MAX_DEFERRED; i++) {
                        if (!g_deferred[i].used) {
                            slot = i;
                            break;
                        }
                    }
                    if (slot >= 0) {
                        char dname[9];
                        format_name(name, dname);
                        dbg("[sm_nx2] DEFER GetService('%s') pid=%llu cmif=%d\n",
                            dname, (unsigned long long)sess_pids[idx], is_cmif ? 1 : 0);
                        g_deferred[slot] = (DeferredReq){
                            .used = true,
                            .srv_sess = handles[idx],
                            .pid = sess_pids[idx],
                            .name = name,
                            .is_cmif = is_cmif,
                        };
                        remove_active_handle(handles, kinds, sess_pids, &count, idx, false);
                    } else {
                        write_sm_reply(tls, is_cmif, 17U, MAKERESULT(21, 7), INVALID_HANDLE);
                        reply_target = handles[idx];
                    }
                }
            }
        } else if (sm_cmd == 65000U) { /* HLE: query whether a service is registered (never defers) */
            u64 name = 0;
            if (cmd_args && cmd_words >= 2) {
                memcpy(&name, cmd_args, 8);
            }
            u32 found = find_service(name) ? 1U : 0U;
            if (is_cmif) {
                write_cmif_reply(tls, 0, INVALID_HANDLE, 1U, &found);
            } else {
                write_tipc_reply(tls, 16U, 0, INVALID_HANDLE, false);
            }
            reply_target = handles[idx];
        } else if (sm_cmd == 2U) { /* RegisterService: CMIF (10/4), TIPC NX1 (4), TIPC NX2 (5) */
            u32 nx2_flags = 0;
            u64 name = 0;
            u32 max_sess = 64;
            bool is_light = false;

            if (is_cmif && cmd_args && cmd_words >= 4) {
                memcpy(&name, cmd_args, 8);
                is_light = (*((const u8 *)(cmd_args + 2)) & 1U) != 0;
                max_sess = cmd_args[3];
            } else if (!is_cmif && cmd_args && cmd_words >= 5) {
                nx2_flags = cmd_args[0];
                memcpy(&name, (const u8 *)cmd_args + 4, 8);
                max_sess = cmd_args[3];
                is_light = (cmd_args[4] & 1U) != 0;
            } else if (!is_cmif && cmd_args && cmd_words >= 4) {
                memcpy(&name, cmd_args, 8);
                max_sess = cmd_args[2];
                is_light = (cmd_args[3] & 1U) != 0;
            }

            Handle port_srv = INVALID_HANDLE, port_cli = INVALID_HANDLE;
            Result rc_cp = svcCreatePort(&port_srv, &port_cli, (s32)(max_sess ? max_sess : 64), is_light, "");

            char sname[9];
            format_name(name, sname);
            dbg("[sm_nx2] RegisterService('%s' cmif=%d words=%u flags=%u max=%u light=%d) pid=%llu rc=0x%x\n",
                sname, is_cmif ? 1 : 0, cmd_words, nx2_flags, max_sess, is_light ? 1 : 0,
                (unsigned long long)sess_pids[idx], rc_cp);

            if (R_SUCCEEDED(rc_cp)) {
                int slot = -1;
                bool dup_used = false;
                for (int i = 0; i < MAX_SERVICES; i++) {
                    if (g_services[i].used && g_services[i].name == name) {
                        slot = i;
                        dup_used = true;
                        break;
                    }
                }
                if (!dup_used) {
                    for (int i = 0; i < MAX_SERVICES; i++) {
                        if (!g_services[i].used) { slot = i; break; }
                    }
                }
                if (dup_used && nx2_flags != 2U) {
                    /* Real sm refuses duplicate registration (StateUnavailable).
                     * Letting a late registrant silently replace the port that
                     * GetService already handed out breaks applet hosting. */
                    svcCloseHandle(port_srv);
                    svcCloseHandle(port_cli);
                    write_sm_reply(tls, is_cmif, 18U, MAKERESULT(21, 2001), INVALID_HANDLE);
                    deliver_immediate_reply(handles[idx]);
                    continue;
                }
                if (slot >= 0) {
                    if (g_services[slot].used && nx2_flags == 2U && g_services[slot].port_cli != INVALID_HANDLE) {
                        if (g_services[slot].port_cli_app != INVALID_HANDLE) {
                            svcCloseHandle(g_services[slot].port_cli_app);
                        }
                        g_services[slot].port_cli_app = port_cli;
                    } else {
                        if (g_services[slot].used && g_services[slot].port_cli != INVALID_HANDLE) {
                            svcCloseHandle(g_services[slot].port_cli);
                        }
                        if (g_services[slot].used && g_services[slot].port_cli_app != INVALID_HANDLE) {
                            svcCloseHandle(g_services[slot].port_cli_app);
                        }
                        g_services[slot] = (ServiceEntry){
                            .used = true,
                            .name = name,
                            .port_cli = port_cli,
                            .port_cli_app = INVALID_HANDLE,
                            .max_sessions = max_sess,
                            .is_light = is_light,
                            .owner_pid = sess_pids[idx],
                        };
                    }
                } else {
                    svcCloseHandle(port_cli);
                }
            }

            write_sm_reply(tls, is_cmif, 18U, rc_cp, R_SUCCEEDED(rc_cp) ? port_srv : INVALID_HANDLE);
            deliver_immediate_reply(handles[idx]);
            if (R_SUCCEEDED(rc_cp)) {
                flush_deferred(name, handles, kinds, sess_pids, &count);
            }
        } else if (sm_cmd == 3U) { /* UnregisterService */
            u64 name = 0;
            if (cmd_args && cmd_words >= 2) {
                memcpy(&name, cmd_args, 8);
            }
            ServiceEntry *svc = find_service(name);
            if (svc) {
                if (svc->port_cli != INVALID_HANDLE) svcCloseHandle(svc->port_cli);
                if (svc->port_cli_app != INVALID_HANDLE) svcCloseHandle(svc->port_cli_app);
                svc->port_cli = INVALID_HANDLE;
                svc->port_cli_app = INVALID_HANDLE;
                svc->used = false;
            }
            write_sm_reply(tls, is_cmif, 19U, 0, INVALID_HANDLE);
            reply_target = handles[idx];
        } else if (sm_cmd == 4U) { /* DetachClient */
            write_sm_reply(tls, is_cmif, 20U, 0, INVALID_HANDLE);
            reply_target = handles[idx];
        } else {
            dbg("[sm_nx2] UNEXPECTED type=%u cmd=%u words=%u\n", type, sm_cmd, req.meta.num_data_words);
            write_sm_reply(tls, is_cmif, type, 0, INVALID_HANDLE);
            reply_target = handles[idx];
        }
    }
    return 0;
}
