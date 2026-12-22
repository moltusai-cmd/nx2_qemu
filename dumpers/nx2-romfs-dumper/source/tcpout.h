/*
 * tcpout.h - NX2RF emitter used by nx2-romfs-dumper in TCP mode.
 * See include/nx2_romfs_wire.h for the wire format and README.md for the
 * protocol contract shared with tools/romfs_receiver.py.
 */

#ifndef NX2_TCP_OUT_H
#define NX2_TCP_OUT_H

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#include "nx2_romfs_wire.h"

/* Connect, send HELLO, wait for HELLO_ACK. Returns 0 or a negative errno /
 * protocol code; on success the emitter is ready for BeginFile(). */
int TcpOut_Init(const char *host, uint16_t port, const Nx2rfHello *hello);

bool TcpOut_Connected(void);
uint32_t TcpOut_ChunkMax(void);
const char *TcpOut_Peer(void);

/* One progress line, mirrored from the on-screen log. */
void TcpOut_Log(uint64_t tid, uint32_t level, const char *fmt, ...);
void TcpOut_LogV(uint64_t tid, uint32_t level, const char *fmt, va_list args);

/* "SHA" / "SIZE" / ... for the guest-side log. */
const char *Nx2rfResultName(uint32_t result);

/* Offer one file. The receiver decides: DUMP (send from 0), RESUME (send from
 * *out_resume_off) or SKIP (*out_action == NX2RF_ACT_SKIP, send nothing). */
int TcpOut_BeginFile(uint64_t tid, uint32_t title_ver, const char *rel_name,
                     uint64_t size, uint32_t *out_action,
                     uint64_t *out_resume_off);

int TcpOut_SendChunk(uint64_t tid, uint64_t off, const uint8_t *data, uint32_t len);

/* Close one file and wait for the receiver verdict. out_result carries the
 * receiver-side result code (NX2RF_OK / NX2RF_ERR_SIZE / NX2RF_ERR_SHA / ...). */
int TcpOut_EndFile(uint64_t tid, uint64_t bytes_sent, uint32_t emit_result,
                   const uint8_t sha[32], uint64_t *out_stored,
                   uint32_t *out_result, uint8_t out_sha[32]);

int TcpOut_ManifestRow(const Nx2rfManifestRow *row);

int TcpOut_Finish(uint32_t offered, uint32_t completed, uint64_t bytes,
                  uint32_t *out_stored, uint32_t *out_skipped,
                  uint32_t *out_partial, uint32_t *out_failed);

void TcpOut_Close(void);

#endif /* NX2_TCP_OUT_H */
