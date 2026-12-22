/*
 * nx2_romfs_wire.h - Wire protocol shared by the Switch 2 RomFS dumper (guest,
 * libounce C) and the PC receiver (tools/romfs_receiver.py).
 *
 * Version 1 contract (see README.md "Protocole TCP" for the full spec):
 *   - Byte stream over one TCP connection, all integers little-endian,
 *     64-bit where stated. No alignment padding inside frames.
 *   - Every PDU starts with Nx2rfFrameHdr (20 bytes) followed by exactly
 *     `body_len` bytes of body. A body is self-describing through its own
 *     leading Nx2rf* struct; CHUNK bodies carry `len` extra data bytes after
 *     Nx2rfChunkHdr.
 *   - Framing is strict: read 16, read body_len, verify body_crc32, dispatch.
 *     Unknown `type` is a protocol error and both sides close the connection.
 *   - Direction is marked in the frame flags, so a mis-wired peer is detected
 *     on the first frame instead of desynchronising the stream.
 *   - One file = FILE_HDR, then >= 0 CHUNK frames in strictly increasing,
 *     non-overlapping order, then FILE_END. The receiver streams each chunk
 *     straight to disk, so the whole batch never has to fit in PC RAM.
 *   - Integrity: every frame carries CRC32 of its body; every file carries
 *     the SHA-256 of the *whole* file in FILE_END, which the receiver also
 *     computes incrementally while writing.
 *   - Recovery: the receiver may reject a file (NACK) or ask for it to be
 *     resumed. On reconnect the emitter re-sends the handshake and the file
 *     headers; the receiver answers FILE_HDR with `resume_off` = the number of
 *     bytes it already holds and has hashed, and the emitter must send chunks
 *     starting exactly at that offset.
 *
 * The layout is fixed by these structs: both sides must agree byte for byte.
 * `_pad` fields exist to keep the reserved space explicit and to keep 64-bit
 * fields naturally aligned; they must be written as zero.
 */

#ifndef NX2_ROMFS_WIRE_H
#define NX2_ROMFS_WIRE_H

#include <stdint.h>
#include <string.h>

#define NX2RF_MAGIC         0x46523245u  /* 'E','2','R','F' little-endian */
#define NX2RF_VERSION       1u
#define NX2RF_VERSION_MIN   1u

/* Largest body any side may emit. The receiver accepts up to 2 MiB payload
 * chunks (1 MiB is the emulator-safe default); the emitter uses this to size
 * its staging buffer. */
#define NX2RF_MAX_BODY      (2u * 1024u * 1024u)
#define NX2RF_MAX_NAME      128u
#define NX2RF_MAX_LINE      512u
#define NX2RF_SHA256_LEN    32u

/* --- frame direction / flags (Nx2rfFrameHdr.flags) ---------------------- */
#define NX2RF_F_GUEST2HOST  0x00000001u  /* emitted by the console          */
#define NX2RF_F_HOST2GUEST  0x00000002u  /* emitted by the PC receiver      */
#define NX2RF_F_LAST_OF_RUN 0x00000004u  /* last frame the sender will send */

/* --- frame types ------------------------------------------------------- */
typedef enum Nx2rfFrameType {
    NX2RF_FRAME_HELLO        = 1,  /* G->H  start of a run                 */
    NX2RF_FRAME_HELLO_ACK    = 2,  /* H->G  protocol accepted / refused    */
    NX2RF_FRAME_FILE_HDR     = 3,  /* G->H  a file is about to be streamed */
    NX2RF_FRAME_FILE_HDR_ACK = 4,  /* H->G  skip / accept / resume         */
    NX2RF_FRAME_CHUNK        = 5,  /* G->H  file payload slice             */
    NX2RF_FRAME_FILE_END     = 6,  /* G->H  whole-file SHA-256 + status    */
    NX2RF_FRAME_FILE_ACK     = 7,  /* H->G  stored / rejected              */
    NX2RF_FRAME_LOG          = 8,  /* G->H  human-readable progress line   */
    NX2RF_FRAME_NACK         = 9,  /* H->G  protocol / file error          */
    NX2RF_FRAME_MANIFEST_ROW = 10, /* G->H  manifest metadata for one file */
    NX2RF_FRAME_RUN_END      = 11, /* G->H  batch finished, summary        */
    NX2RF_FRAME_RUN_END_ACK  = 12, /* H->G  receiver counters              */
} Nx2rfFrameType;

/* --- result codes ------------------------------------------------------ */
#define NX2RF_OK                    0x00000000u
#define NX2RF_ERR_VERSION_MISMATCH  0x00000101u
#define NX2RF_ERR_PROTOCOL          0x00000102u  /* bad framing / unknown type */
#define NX2RF_ERR_IO                0x00000103u  /* receiver could not write   */
#define NX2RF_ERR_SIZE              0x00000104u  /* received != declared size  */
#define NX2RF_ERR_SHA               0x00000105u  /* digest mismatch            */
#define NX2RF_ERR_UNSUPPORTED       0x00000106u  /* frame type not understood  */
#define NX2RF_ERR_OFFSET            0x00000107u  /* chunk not at resume offset */
#define NX2RF_ERR_CRC               0x00000108u  /* body CRC32 mismatch        */

/* --- FILE_HDR / FILE_ACK actions -------------------------------------- */
#define NX2RF_ACT_DUMP            0u  /* stream the whole file            */
#define NX2RF_ACT_SKIP            1u  /* receiver already holds it        */
#define NX2RF_ACT_RESUME          2u  /* stream from resume_off onward    */

/* --- frame header (20 bytes) ------------------------------------------- */
typedef struct Nx2rfFrameHdr {
    uint32_t magic;      /* NX2RF_MAGIC                                  */
    uint16_t type;       /* Nx2rfFrameType                               */
    uint16_t flags;      /* NX2RF_F_*                                    */
    uint32_t version;    /* protocol version of the sender               */
    uint32_t body_len;   /* bytes after this header                      */
    uint32_t body_crc32; /* CRC32 (IEEE, reflected) over the body        */
} Nx2rfFrameHdr;

/* --- HELLO (G->H): who is talking and what it intends to send --------- */
typedef struct Nx2rfHello {
    uint32_t version;        /* NX2RF_VERSION                            */
    uint32_t version_min;    /* lowest version the sender also speaks    */
    uint32_t chunk_max;      /* largest CHUNK len the sender will emit   */
    uint32_t file_count;     /* files it intends to offer this run       */
    uint32_t total_bytes;    /* declared sum of those file sizes         */
    uint32_t build_version;  /* dumper APP_VERSION, e.g. 0x010500 for 1.5.0 */
    uint16_t mode;           /* 0 = sysprog batch, 1 = single target     */
    uint16_t _pad;
    char     build_string[NX2RF_MAX_LINE]; /* "NX2 SysProg RomFS Dumper 1.5.0" */
} Nx2rfHello;

/* --- HELLO_ACK (H->G): accept or refuse the run ----------------------- */
typedef struct Nx2rfHelloAck {
    uint32_t version;        /* version the receiver will use            */
    uint32_t result;         /* NX2RF_OK or NX2RF_ERR_*                  */
    uint32_t chunk_max;      /* largest chunk the receiver accepts       */
    uint32_t flags;          /* reserved, zero                           */
    char     line[NX2RF_MAX_LINE]; /* human-readable receiver banner     */
} Nx2rfHelloAck;

/* --- FILE_HDR (G->H): fixed identity of the next payload -------------
 * `resume_off`/`sha_expect` are filled in by the *receiver* when it echoes
 * the header back in FILE_HDR_ACK; in the emitter's own header they are 0. */
typedef struct Nx2rfFileHdr {
    uint64_t tid;                          /* program id                 */
    uint32_t version;                      /* title version (CNMT ver)   */
    uint32_t action;                       /* NX2RF_ACT_DUMP (emitter)   */
    uint64_t size;                         /* whole file size in bytes   */
    uint64_t resume_off;                   /* bytes already validated    */
    uint64_t chunk_size;                   /* nominal chunk size used    */
    uint8_t  sha_expect[NX2RF_SHA256_LEN]; /* expected whole-file sha256 */
    char     name[NX2RF_MAX_NAME];         /* relative path, e.g.
                                              "sysprog/040000000000100e.romfs" */
} Nx2rfFileHdr;

/* --- FILE_HDR_ACK (H->G): what the receiver wants -------------------- */
typedef struct Nx2rfFileHdrAck {
    uint64_t tid;
    uint32_t action;        /* NX2RF_ACT_SKIP / _DUMP / _RESUME          */
    uint32_t result;        /* NX2RF_OK or NX2RF_ERR_*                   */
    uint64_t resume_off;    /* only meaningful for NX2RF_ACT_RESUME      */
    uint64_t size_declared; /* size on disk for a partial / full file    */
    uint8_t  sha_expect[NX2RF_SHA256_LEN]; /* digest the receiver will check */
    uint8_t  reserved[8];                  /* explicit tail padding -> 72 */
} Nx2rfFileHdrAck;

/* --- CHUNK (G->H): `len` raw bytes follow this 24-byte header --------- */
/* Body size of a CHUNK frame is therefore 24 + len. */
typedef struct Nx2rfChunkHdr {
    uint64_t tid;
    uint64_t off;     /* absolute file offset of this slice */
    uint32_t len;     /* payload bytes after the header, <= chunk_max */
    uint32_t _pad;
} Nx2rfChunkHdr;

/* --- FILE_END (G->H): closes one file --------------------------------- */
typedef struct Nx2rfFileEnd {
    uint64_t tid;
    uint64_t bytes_sent;                /* bytes actually streamed       */
    uint32_t result;                    /* NX2RF_OK, or why it is partial */
    uint32_t _pad;
    uint8_t  sha256[NX2RF_SHA256_LEN];  /* digest over the WHOLE file    */
} Nx2rfFileEnd;

/* --- FILE_ACK (H->G): store result for one file ----------------------- */
typedef struct Nx2rfFileAck {
    uint64_t tid;
    uint64_t bytes_stored;              /* bytes on disk after this file */
    uint32_t result;                    /* NX2RF_OK / NX2RF_ERR_SIZE / SHA / IO */
    uint32_t _pad;
    uint8_t  sha256[NX2RF_SHA256_LEN];  /* digest the receiver computed  */
} Nx2rfFileAck;

/* --- LOG (G->H): one progress line, NUL terminated -------------------- */
typedef struct Nx2rfLog {
    uint64_t tid;            /* 0 when the line is not about one file    */
    uint32_t level;          /* 0 info, 1 warn, 2 error                  */
    uint32_t line_len;       /* bytes used in line (may be < sizeof)     */
    char     line[NX2RF_MAX_LINE];
} Nx2rfLog;

/* --- MANIFEST_ROW (G->H): metadata for a file that was stored --------
 * Sent right after FILE_ACK. The receiver turns these rows into the same
 * tab-separated manifest.txt the SD dumps produce, so the PC-side format
 * does not change. `sha256_hex` is 64 lowercase hex chars + NUL. */
#define NX2RF_SHA_HEX_LEN 64u
#define NX2RF_CAT_LEN     16u
typedef struct Nx2rfManifestRow {
    uint64_t tid;
    uint64_t size;
    uint32_t version;
    uint32_t _pad;
    char     category[NX2RF_CAT_LEN];        /* "sysprog" / "sysdata" / "bip" */
    char     filename[NX2RF_MAX_NAME];       /* "sysprog/040...e.romfs"       */
    char     sha256_hex[NX2RF_SHA_HEX_LEN + 8];
} Nx2rfManifestRow;

/* --- NACK (H->G) ------------------------------------------------------- */
typedef struct Nx2rfNack {
    uint32_t result;      /* NX2RF_ERR_*                                 */
    uint32_t last_type;   /* frame type that caused it                   */
    uint64_t tid;         /* 0 when not file-related                     */
    uint64_t offset;      /* byte offset where the problem was seen      */
    char     line[NX2RF_MAX_LINE];
} Nx2rfNack;

/* --- RUN_END (G->H) and RUN_END_ACK (H->G) ---------------------------- */
typedef struct Nx2rfRunEnd {
    uint32_t files_offered;
    uint32_t files_completed;
    uint64_t bytes_sent;
    uint32_t result;
    uint32_t _pad;
} Nx2rfRunEnd;

typedef struct Nx2rfRunEndAck {
    uint32_t files_stored;
    uint32_t files_skipped;
    uint32_t files_partial;
    uint32_t files_failed;
    uint64_t bytes_stored;
    uint32_t result;
    uint32_t _pad;
} Nx2rfRunEndAck;

/* --- size checks: both sides rely on these ----------------------------
 * These are the exact wire sizes; tools/romfs_receiver.py builds the same
 * layouts with struct formats and asserts the same numbers. */
#define NX2RF_FRAME_HDR_SIZE  20u
#define NX2RF_HELLO_SIZE      540u
#define NX2RF_HELLO_ACK_SIZE  528u
#define NX2RF_FILE_HDR_SIZE   200u
#define NX2RF_FILE_HDR_ACK_SIZE 72u
#define NX2RF_CHUNK_HDR_SIZE  24u
#define NX2RF_FILE_END_SIZE   56u
#define NX2RF_FILE_ACK_SIZE   56u
#define NX2RF_LOG_SIZE        528u
#define NX2RF_MANIFEST_ROW_SIZE 240u
#define NX2RF_NACK_SIZE       536u
#define NX2RF_RUN_END_SIZE    24u
#define NX2RF_RUN_END_ACK_SIZE 32u

_Static_assert(sizeof(Nx2rfFrameHdr) == NX2RF_FRAME_HDR_SIZE, "Nx2rfFrameHdr must be 20 bytes");
_Static_assert(sizeof(Nx2rfChunkHdr) == NX2RF_CHUNK_HDR_SIZE, "Nx2rfChunkHdr must be 24 bytes");
_Static_assert(sizeof(Nx2rfFileHdr) == NX2RF_FILE_HDR_SIZE, "Nx2rfFileHdr must be 200 bytes");
_Static_assert(sizeof(Nx2rfFileHdrAck) == NX2RF_FILE_HDR_ACK_SIZE, "Nx2rfFileHdrAck must be 72 bytes");
_Static_assert(sizeof(Nx2rfFileEnd) == NX2RF_FILE_END_SIZE, "Nx2rfFileEnd must be 56 bytes");
_Static_assert(sizeof(Nx2rfFileAck) == NX2RF_FILE_ACK_SIZE, "Nx2rfFileAck must be 56 bytes");
_Static_assert(sizeof(Nx2rfNack) == NX2RF_NACK_SIZE, "Nx2rfNack must be 536 bytes");
_Static_assert(sizeof(Nx2rfManifestRow) == NX2RF_MANIFEST_ROW_SIZE, "Nx2rfManifestRow must be 240 bytes");
_Static_assert(sizeof(Nx2rfHello) == NX2RF_HELLO_SIZE, "Nx2rfHello must be 540 bytes");
_Static_assert(sizeof(Nx2rfHelloAck) == NX2RF_HELLO_ACK_SIZE, "Nx2rfHelloAck must be 528 bytes");
_Static_assert(sizeof(Nx2rfLog) == NX2RF_LOG_SIZE, "Nx2rfLog must be 528 bytes");
_Static_assert(sizeof(Nx2rfRunEnd) == NX2RF_RUN_END_SIZE, "Nx2rfRunEnd must be 24 bytes");
_Static_assert(sizeof(Nx2rfRunEndAck) == NX2RF_RUN_END_ACK_SIZE, "Nx2rfRunEndAck must be 32 bytes");

/* --- frame helpers (used by the emitter; the receiver mirrors them) ---- */

/* IEEE reflected CRC32, same polynomial as zlib. Table-free so the guest
 * side needs no extra .rodata; the receiver uses zlib.crc32 instead. */
static inline uint32_t nx2rf_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    uint32_t k;
    for (i = 0; i < len; i++) {
        crc ^= p[i];
        for (k = 0; k < 8; k++)
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFu;
}

/* Fill a frame header for a body that is already in memory. The body must
 * itself start with its Nx2rf* struct so the receiver can read it directly. */
static inline void nx2rf_build_hdr(Nx2rfFrameHdr *hdr, uint16_t type,
                                   uint16_t flags, const void *body,
                                   size_t body_len) {
    hdr->magic = NX2RF_MAGIC;
    hdr->type = type;
    hdr->flags = flags;
    hdr->version = NX2RF_VERSION;
    hdr->body_len = (uint32_t)body_len;
    hdr->body_crc32 = nx2rf_crc32(body, body_len);
}

/* Receiver-side validation: returns NX2RF_OK or NX2RF_ERR_*. */
static inline uint32_t nx2rf_check_hdr(const Nx2rfFrameHdr *hdr,
                                       uint32_t expect_dir,
                                       const void *body) {
    if (hdr->magic != NX2RF_MAGIC)
        return NX2RF_ERR_PROTOCOL;
    if (hdr->version < NX2RF_VERSION_MIN || hdr->version > NX2RF_VERSION)
        return NX2RF_ERR_VERSION_MISMATCH;
    if (!(hdr->flags & expect_dir))
        return NX2RF_ERR_PROTOCOL;
    if (hdr->body_len > NX2RF_MAX_BODY)
        return NX2RF_ERR_PROTOCOL;
    if (nx2rf_crc32(body, hdr->body_len) != hdr->body_crc32)
        return NX2RF_ERR_CRC;
    return NX2RF_OK;
}

#endif /* NX2_ROMFS_WIRE_H */
