/*
 * tcpout.c - NX2RF protocol emitter (guest side).
 *
 * Streams dumped RomFS images to a PC receiver over one TCP connection, with
 * no SD involvement at all: payload, manifest rows and log lines all travel
 * as frames (see include/nx2_romfs_wire.h).
 *
 * The OutSink API below is what the dump loops call, so the same loop body
 * works in SD mode and in TCP mode.
 */

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <switch.h>

#include "nx2_romfs_wire.h"
#include "tcpout.h"

static int g_fd = -1;
static u32 g_chunk_max = 1024U * 1024U;
static char g_peer[64];
static bool g_peer_dead = false;
static bool g_bsd_up = false;      /* BSD initialized but not yet torn down */

/* Scratch buffers for whole frames: one for the frame we are building, one
 * for the frame we are waiting for. Sized from the wire limits, never
 * allocated per file so a long batch cannot fragment the heap. */
static u8 *g_tx = NULL;
static u8 *g_rx = NULL;

/* --- raw socket helpers ------------------------------------------------ */

static int SockSendAll(const void *data, size_t len) {
    const u8 *p = (const u8 *)data;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(g_fd, p + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static int SockRecvAll(void *data, size_t len) {
    u8 *p = (u8 *)data;
    size_t got = 0;
    while (got < len) {
        ssize_t n = recv(g_fd, p + got, len - got, 0);
        if (n == 0) return -1;            /* peer closed */
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        got += (size_t)n;
    }
    return 0;
}

/* Send one frame: header built from the body, then body. */
static int SendFrame(u16 type, const void *body, size_t body_len) {
    if (g_fd < 0 || g_peer_dead) return -1;
    Nx2rfFrameHdr hdr = {0};
    nx2rf_build_hdr(&hdr, type, NX2RF_F_GUEST2HOST, body, body_len);
    if (SockSendAll(&hdr, sizeof(hdr)) != 0) { g_peer_dead = true; return -1; }
    if (body_len && SockSendAll(body, body_len) != 0) { g_peer_dead = true; return -1; }
    return 0;
}

/* Receive one frame into g_rx. Rejects anything that is not a host->guest
 * frame before touching the payload, so a mis-wired peer cannot desync us. */
static int RecvFrame(Nx2rfFrameHdr *hdr_out, bool wait) {
    if (g_fd < 0) return -1;
    if (SockRecvAll(hdr_out, sizeof(*hdr_out)) != 0) { g_peer_dead = true; return -1; }
    if (hdr_out->magic != NX2RF_MAGIC) return -2;
    if (hdr_out->body_len > NX2RF_MAX_BODY) return -2;
    if (SockRecvAll(g_rx, hdr_out->body_len) != 0) { g_peer_dead = true; return -1; }
    const Nx2rfFrameHdr *h = hdr_out;
    u32 crc = nx2rf_crc32(g_rx, h->body_len);
    if (crc != h->body_crc32) return -2;
    if (!(h->flags & NX2RF_F_HOST2GUEST)) return -2;
    (void)wait;
    return 0;
}

/* Wait for the frame type we expect, reporting NACK and skipping the
 * interleaved LOG-free protocol we do not emit. Returns the body in g_rx. */
static int RecvExpect(u16 want_type, Nx2rfFrameHdr *hdr_out, u32 *result_out) {
    /* The caller inspects hdr_out->body_len after this returns, so the frame
     * header has to be written through that pointer (an earlier version read
     * into a local copy, which made every caller length check meaningless). */
    for (u32 i = 0; i < 16; i++) {
        int r = RecvFrame(hdr_out, true);
        if (r != 0) return r;
        if (hdr_out->type == want_type) {
            if (result_out && hdr_out->body_len >= 8)
                *result_out = ((const Nx2rfFileAck *)g_rx)->result;
            return 0;
        }
        if (hdr_out->type == NX2RF_FRAME_NACK) {
            if (hdr_out->body_len >= sizeof(Nx2rfNack)) {
                const Nx2rfNack *n = (const Nx2rfNack *)g_rx;
                if (result_out) *result_out = n->result;
            }
            return -3;
        }
        /* Unexpected but harmless (e.g. a late RUN_END_ACK): keep reading. */
    }
    return -4;
}

/* --- public API -------------------------------------------------------- */

bool TcpOut_Connected(void) { return g_fd >= 0 && !g_peer_dead; }
u32 TcpOut_ChunkMax(void) { return g_chunk_max; }
const char *TcpOut_Peer(void) { return g_peer; }

/* Any failure after BSD init has to release the socket subsystem: a stale
 * session makes the next socketInitializeDefault() fail (sockets rc 3929), so
 * a retry used to be impossible without restarting the app. */
static int InitFail(int rc) {
    TcpOut_Close();
    return rc;
}

int TcpOut_Init(const char *host, u16 port, const Nx2rfHello *hello) {
    if (g_fd >= 0 || g_bsd_up) TcpOut_Close();   /* start from a clean slate */
    g_peer_dead = false;
    snprintf(g_peer, sizeof(g_peer), "%s:%u", host ? host : "?", (unsigned)port);

    Result bsd_rc = socketInitializeDefault();
    if (R_FAILED(bsd_rc)) return -(int)bsd_rc;
    g_bsd_up = true;

    g_tx = malloc(NX2RF_MAX_BODY);
    g_rx = malloc(NX2RF_MAX_BODY);
    if (!g_tx || !g_rx) return InitFail(-ENOMEM);

    g_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_fd < 0) return InitFail(-errno);

    int one = 1;
    setsockopt(g_fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    if (inet_pton(AF_INET, host, &sa.sin_addr) != 1) return InitFail(-EINVAL);

    struct timeval tv;                 /* 30 s: a dead receiver must surface */
    tv.tv_sec = 30;
    tv.tv_usec = 0;
    setsockopt(g_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(g_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(g_fd, (struct sockaddr *)&sa, sizeof(sa)) != 0)
        return InitFail(-errno);

    Nx2rfHello h = *hello;
    h.version = NX2RF_VERSION;
    h.version_min = NX2RF_VERSION_MIN;
    if (h.chunk_max == 0 || h.chunk_max > NX2RF_MAX_BODY - sizeof(Nx2rfChunkHdr))
        h.chunk_max = 1024U * 1024U;

    if (SendFrame(NX2RF_FRAME_HELLO, &h, sizeof(h)) != 0) return InitFail(-EIO);

    Nx2rfFrameHdr hdr;
    int r = RecvExpect(NX2RF_FRAME_HELLO_ACK, &hdr, NULL);
    if (r != 0) return InitFail(r == -3 ? -EPROTO : -EIO);
    if (hdr.body_len < sizeof(Nx2rfHelloAck)) return InitFail(-EPROTO);

    const Nx2rfHelloAck *ack = (const Nx2rfHelloAck *)g_rx;
    if (ack->result != NX2RF_OK) return InitFail(-(int)(s64)ack->result);
    if (ack->version != NX2RF_VERSION) return InitFail(-EPROTO);
    if (ack->chunk_max && ack->chunk_max < g_chunk_max) g_chunk_max = ack->chunk_max;
    return 0;
}

const char *Nx2rfResultName(u32 result) {
    switch (result) {
        case NX2RF_OK: return "OK";
        case NX2RF_ERR_VERSION_MISMATCH: return "VERSION_MISMATCH";
        case NX2RF_ERR_PROTOCOL: return "PROTOCOL";
        case NX2RF_ERR_IO: return "IO";
        case NX2RF_ERR_SIZE: return "SIZE";
        case NX2RF_ERR_SHA: return "SHA";
        case NX2RF_ERR_UNSUPPORTED: return "UNSUPPORTED";
        case NX2RF_ERR_OFFSET: return "OFFSET";
        case NX2RF_ERR_CRC: return "CRC";
        default: return "UNKNOWN";
    }
}

void TcpOut_LogV(u64 tid, u32 level, const char *fmt, va_list args) {
    if (!TcpOut_Connected()) return;
    Nx2rfLog rec;
    memset(&rec, 0, sizeof(rec));
    int n = vsnprintf(rec.line, sizeof(rec.line), fmt, args);
    if (n < 0) return;
    rec.tid = tid;
    rec.level = level;
    rec.line_len = (u32)(n < (int)sizeof(rec.line) ? n : (int)sizeof(rec.line) - 1);
    SendFrame(NX2RF_FRAME_LOG, &rec, sizeof(rec));
}

void TcpOut_Log(u64 tid, u32 level, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    TcpOut_LogV(tid, level, fmt, args);
    va_end(args);
}

int TcpOut_BeginFile(u64 tid, u32 title_ver, const char *rel_name, u64 size,
                     u32 *out_action, u64 *out_resume_off) {
    Nx2rfFileHdr fh;
    memset(&fh, 0, sizeof(fh));
    fh.tid = tid;
    fh.version = title_ver;
    fh.action = NX2RF_ACT_DUMP;
    fh.size = size;
    fh.resume_off = 0;
    fh.chunk_size = g_chunk_max;
    snprintf(fh.name, sizeof(fh.name), "%s", rel_name);

    if (SendFrame(NX2RF_FRAME_FILE_HDR, &fh, sizeof(fh)) != 0) return -EIO;

    Nx2rfFrameHdr hdr;
    u32 result = 0;
    int r = RecvExpect(NX2RF_FRAME_FILE_HDR_ACK, &hdr, &result);
    if (r != 0) return r == -3 ? -(int)result : -EIO;
    if (hdr.body_len < sizeof(Nx2rfFileHdrAck)) return -EPROTO;

    const Nx2rfFileHdrAck *ack = (const Nx2rfFileHdrAck *)g_rx;
    if (ack->result != NX2RF_OK) return -(int)ack->result;
    *out_action = ack->action;
    *out_resume_off = (ack->action == NX2RF_ACT_RESUME) ? ack->resume_off : 0ULL;
    if (*out_resume_off > size) *out_resume_off = size;
    return 0;
}

int TcpOut_SendChunk(u64 tid, u64 off, const u8 *data, u32 len) {
    if (len == 0) return 0;
    if (len > g_chunk_max) return -E2BIG;
    if (NX2RF_CHUNK_HDR_SIZE + len > NX2RF_MAX_BODY) return -E2BIG;

    Nx2rfChunkHdr *ch = (Nx2rfChunkHdr *)g_tx;
    ch->tid = tid;
    ch->off = off;
    ch->len = len;
    ch->_pad = 0;
    memcpy(g_tx + NX2RF_CHUNK_HDR_SIZE, data, len);
    if (SendFrame(NX2RF_FRAME_CHUNK, g_tx, NX2RF_CHUNK_HDR_SIZE + len) != 0) return -EIO;
    return 0;
}

int TcpOut_EndFile(u64 tid, u64 bytes_sent, u32 emit_result, const u8 sha[32],
                   u64 *out_stored, u32 *out_result, u8 out_sha[32]) {
    Nx2rfFileEnd fe;
    memset(&fe, 0, sizeof(fe));
    fe.tid = tid;
    fe.bytes_sent = bytes_sent;
    fe.result = emit_result;
    if (sha) memcpy(fe.sha256, sha, sizeof(fe.sha256));

    if (SendFrame(NX2RF_FRAME_FILE_END, &fe, sizeof(fe)) != 0) return -EIO;

    Nx2rfFrameHdr hdr;
    u32 result = 0;
    int r = RecvExpect(NX2RF_FRAME_FILE_ACK, &hdr, &result);
    if (r != 0) return r == -3 ? -(int)result : -EIO;
    if (hdr.body_len < sizeof(Nx2rfFileAck)) return -EPROTO;

    const Nx2rfFileAck *ack = (const Nx2rfFileAck *)g_rx;
    if (out_stored) *out_stored = ack->bytes_stored;
    if (out_result) *out_result = ack->result;
    if (out_sha) memcpy(out_sha, ack->sha256, 32);
    return 0;
}

int TcpOut_ManifestRow(const Nx2rfManifestRow *row) {
    if (SendFrame(NX2RF_FRAME_MANIFEST_ROW, row, sizeof(*row)) != 0) return -EIO;
    return 0;
}

int TcpOut_Finish(u32 offered, u32 completed, u64 bytes,
                  u32 *out_stored, u32 *out_skipped, u32 *out_partial, u32 *out_failed) {
    Nx2rfRunEnd re;
    memset(&re, 0, sizeof(re));
    re.files_offered = offered;
    re.files_completed = completed;
    re.bytes_sent = bytes;
    re.result = NX2RF_OK;

    if (SendFrame(NX2RF_FRAME_RUN_END, &re, sizeof(re)) != 0) return -EIO;

    Nx2rfFrameHdr hdr;
    int r = RecvExpect(NX2RF_FRAME_RUN_END_ACK, &hdr, NULL);
    if (r != 0) return r == -3 ? r : -EIO;
    if (hdr.body_len < sizeof(Nx2rfRunEndAck)) return -EPROTO;
    const Nx2rfRunEndAck *ack = (const Nx2rfRunEndAck *)g_rx;
    if (out_stored) *out_stored = ack->files_stored;
    if (out_skipped) *out_skipped = ack->files_skipped;
    if (out_partial) *out_partial = ack->files_partial;
    if (out_failed) *out_failed = ack->files_failed;
    return 0;
}

void TcpOut_Close(void) {
    if (g_fd >= 0) {
        shutdown(g_fd, SHUT_WR);
        close(g_fd);
        g_fd = -1;
    }
    free(g_tx); g_tx = NULL;
    free(g_rx); g_rx = NULL;
    g_bsd_up = false;
    socketExit();
}
