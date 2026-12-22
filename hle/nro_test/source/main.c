/* nro_test — real Switch 2 userland NRO (libounce SDK client).
 *
 * Runs as a standalone EL0 process spawned by nx2_loader from exefs_pack
 * (program id 0x0100000000010000). Uses the REAL libounce fs API end to end:
 *
 *   sm: -> fsp-srv (fsInitialize: SetCurrentProcess + sessionmgr/domain)
 *   fsp-srv 18  OpenSdCardFileSystem        -> IFileSystem
 *   IFileSystem 0  CreateFile               (Switch 2 numbering, {opt@0,sz@8})
 *   IFileSystem 8  OpenFile                 -> IFile
 *   IFile 1/2/4/0  Write/Flush/GetSize/Read (Switch 2 numbering)
 *   fsp-srv 202  OpenDataStorageByDataId    -> IStorage (BuiltInSystem 0809)
 *   IStorage 0    Read                      -> DisplayVersion "23.0.1"
 *
 * Result summary goes to svcOutputDebugString; the file /nro-test.txt left in
 * the SD RamFs is verified cross-process by nx2_loader.
 */
#include <switch.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

u32 __nx_applet_type = AppletType_None;
/* Explicit heap: with the default 0 value, libnx crt0 requests the whole heap
 * region (~0xf6600000) via svcSetHeapSize, which exhausts the physical memory
 * pool next to the loader + 11 sysmodules and blocks in KScopedMemoryReservation
 * until the parent dies. 128 MiB is plenty for a plain NRO. */
size_t __nx_heap_size = 0x8000000;
void __appInit(void) {}
void __appExit(void) {}

#define NRO_TEST_MSG      "hello nx2 nro fs!"
#define NRO_TEST_PATH     "/nro-test.txt"
#define NRO_TEST_DATA_ID  0x0400000000000809ULL /* BuiltInSystem 0809: version.txt */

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

static u32 float_bits(float f) {
    u32 u = 0U;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static void pb_inc(u32 *pb, u32 *idx, u32 subch, u32 mthd, u32 count) {
    pb[(*idx)++] = (1U << 29) | (count << 16) | (subch << 13) | mthd;
}

static Result nv_open(Service *nvdrv_s, const char *path, s32 *out_fd) {
    struct {
        s32 fd;
        u32 nv_err;
    } out = { -1, 1U };
    Result rc = serviceDispatchOut(nvdrv_s, 0, out,
        .buffer_attrs = { SfBufferAttr_HipcMapAlias | SfBufferAttr_In },
        .buffers = { { path, strlen(path) + 1 } },
    );
    if (R_SUCCEEDED(rc) && out.nv_err != 0U) rc = MAKERESULT(243, out.nv_err);
    *out_fd = out.fd;
    return rc;
}

static Result nv_ioctl(Service *nvdrv_s, s32 fd, u32 code,
                       const void *in0, size_t in0_sz,
                       void *out0, size_t out0_sz,
                       void *out1, size_t out1_sz) {
    const struct {
        u32 fd;
        u32 code;
    } req = { (u32)fd, code };
    u32 nv_err = 1U;
    Result rc;
    if (out1 && out1_sz > 0) {
        rc = serviceDispatchInOut(nvdrv_s, 1, req, nv_err,
            .buffer_attrs = {
                SfBufferAttr_HipcMapAlias | SfBufferAttr_In,
                SfBufferAttr_HipcMapAlias | SfBufferAttr_Out,
                SfBufferAttr_HipcMapAlias | SfBufferAttr_Out,
            },
            .buffers = {
                { in0, in0_sz },
                { out0, out0_sz },
                { out1, out1_sz },
            },
        );
    } else {
        rc = serviceDispatchInOut(nvdrv_s, 1, req, nv_err,
            .buffer_attrs = {
                SfBufferAttr_HipcMapAlias | SfBufferAttr_In,
                SfBufferAttr_HipcMapAlias | SfBufferAttr_Out,
            },
            .buffers = {
                { in0, in0_sz },
                { out0, out0_sz },
            },
        );
    }
    if (R_SUCCEEDED(rc) && nv_err != 0U) rc = MAKERESULT(243, nv_err);
    return rc;
}

static Result nv_ioctl2(Service *nvdrv_s, s32 fd, u32 code,
                        const void *in0, size_t in0_sz,
                        const void *in1, size_t in1_sz,
                        void *out0, size_t out0_sz) {
    const struct {
        u32 fd;
        u32 code;
    } req = { (u32)fd, code };
    u32 nv_err = 1U;
    Result rc = serviceDispatchInOut(nvdrv_s, 11, req, nv_err,
        .buffer_attrs = {
            SfBufferAttr_HipcMapAlias | SfBufferAttr_In,
            SfBufferAttr_HipcMapAlias | SfBufferAttr_In,
            SfBufferAttr_HipcMapAlias | SfBufferAttr_Out,
        },
        .buffers = {
            { in0, in0_sz },
            { in1, in1_sz },
            { out0, out0_sz },
        },
    );
    if (R_SUCCEEDED(rc) && nv_err != 0U) rc = MAKERESULT(243, nv_err);
    return rc;
}

static Result gsv200_map_buf(TipcService *gsv200, const void *cpu_ptr, size_t size, u64 gpu_va) {
    u64 cpu_start = (u64)(uintptr_t)cpu_ptr;
    u64 cpu_last = cpu_start + (u64)size - 1ULL;
    u32 reg_in[4] = {
        (u32)cpu_start, (u32)(cpu_start >> 32),
        (u32)cpu_last,  (u32)(cpu_last >> 32),
    };
    u32 mem_h = 0U;
    Result rc = tipcDispatchInOut(gsv200, 0x75 - 0x10, reg_in, mem_h);
    if (R_FAILED(rc)) return rc;

    u64 gpu_last = gpu_va + (u64)size - 1ULL;
    u32 map_in[16] = {
        1U,
        (u32)gpu_va, (u32)(gpu_va >> 32),
        (u32)gpu_last, (u32)(gpu_last >> 32),
        mem_h, 0U, 0U, 0U, 0U, 6U, 0U, 0U, 0U, 0U, 64U,
    };
    return tipcDispatchIn(gsv200, 0xe3 - 0x10, map_in);
}

static size_t tegra_gob_byte_off(u32 bx, u32 by) {
    return (size_t)(((bx & 0x3FU) >> 5) * 256U +
                    ((by & 7U) >> 1) * 64U +
                    ((bx & 0x1FU) >> 4) * 32U +
                    (by & 1U) * 16U +
                    (bx & 0xFU));
}

static bool test_gpu_and_hid(void) {
    Result rc_hid = hidInitialize();
    bool hid_ok = false;
    PadState pad = {0};
    if (R_SUCCEEDED(rc_hid)) {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad);
        padUpdate(&pad);
        hid_ok = padIsConnected(&pad);
        dbg("[nro_test] HID init rc=0x%x connected=%d\n", rc_hid, hid_ok ? 1 : 0);
    } else {
        dbg("[nro_test] HID init failed rc=0x%x\n", rc_hid);
    }

    Service gsv_srv = {0};
    TipcService gsv_gpu = {0}, gsv200 = {0}, nvdrv_tipc = {0};
    Service nvdrv_s = {0};
    void *pool = NULL;
    void *sem = NULL;
    s32 gpu_fd = -1, chan_fd = -1;
    u32 threed_class = 0U;
    u32 sem_val = 0U;
    bool ok = false;

    Result rc = smGetService(&gsv_srv, "gsv:gpu");
    if (R_FAILED(rc)) {
        dbg("[nro_test] smGetService(gsv:gpu) failed: 0x%x\n", rc);
        goto out;
    }
    tipcCreate(&gsv_gpu, gsv_srv.session);

    rc = tipcDispatch(&gsv_gpu, 0x12 - 0x10,
        .in_send_pid = true,
        .in_num_handles = 1,
        .in_handles = { CUR_PROCESS_HANDLE },
    );
    if (R_FAILED(rc)) {
        dbg("[nro_test] gsv:gpu 0x12 failed: 0x%x\n", rc);
        goto out;
    }

    rc = tipcDispatch(&gsv_gpu, 0x200 - 0x10,
        .out_num_objects = 1,
        .out_objects = &gsv200,
    );
    if (R_FAILED(rc)) {
        dbg("[nro_test] gsv:gpu 0x200 failed: 0x%x\n", rc);
        goto out;
    }

    rc = tipcDispatch(&gsv_gpu, 0x589 - 0x10,
        .out_num_objects = 1,
        .out_objects = &nvdrv_tipc,
    );
    if (R_FAILED(rc)) {
        dbg("[nro_test] gsv:gpu 0x589 failed: 0x%x\n", rc);
        goto out;
    }
    serviceCreate(&nvdrv_s, nvdrv_tipc.session);

    rc = nv_open(&nvdrv_s, "/dev/nvhost-ctrl-gpu", &gpu_fd);
    if (R_FAILED(rc)) {
        dbg("[nro_test] nv Open ctrl-gpu failed: 0x%x\n", rc);
        goto out;
    }
    rc = nv_open(&nvdrv_s, "/dev/nvhost-gpu", &chan_fd);
    if (R_FAILED(rc)) {
        dbg("[nro_test] nv Open gpu failed: 0x%x\n", rc);
        goto out;
    }

    u8 gc_in[232] = {0}, gc_out0[232] = {0}, gc_chars[216] = {0};
    rc = nv_ioctl(&nvdrv_s, gpu_fd, 0xc0e84705U,
                  gc_in, sizeof(gc_in), gc_out0, sizeof(gc_out0),
                  gc_chars, sizeof(gc_chars));
    if (R_FAILED(rc)) {
        dbg("[nro_test] GET_CHARACTERISTICS failed: 0x%x\n", rc);
        goto out;
    }
    memcpy(&threed_class, gc_chars + 0x5c, sizeof(threed_class));
    if (threed_class != 0xC797U) {
        dbg("[nro_test] unexpected threed_class=0x%x\n", threed_class);
        goto out;
    }

    struct {
        u32 class_num;
        u32 flags;
        u64 obj_id;
    } alloc_in = { 0xC797U, 0U, 0ULL }, alloc_out = {0};
    rc = nv_ioctl(&nvdrv_s, chan_fd, 0xc0104809U,
                  &alloc_in, sizeof(alloc_in), &alloc_out, sizeof(alloc_out), NULL, 0);
    if (R_FAILED(rc)) {
        dbg("[nro_test] ALLOC_OBJ_CTX failed: 0x%x\n", rc);
        goto out;
    }

    pool = aligned_alloc(0x1000, 0x20000);
    sem  = aligned_alloc(0x1000, 0x2000);
    if (!pool || !sem) {
        dbg("[nro_test] aligned_alloc failed\n");
        goto out;
    }
    memset(pool, 0, 0x20000);
    memset(sem, 0, 0x2000);

    const u64 pool_gpu = 0x0000008008000000ULL;
    const u64 sem_gpu  = 0x0000008008040000ULL;
    rc = gsv200_map_buf(&gsv200, pool, 0x20000, pool_gpu);
    if (R_FAILED(rc)) {
        dbg("[nro_test] gsv200 map pool failed: 0x%x\n", rc);
        goto out;
    }
    rc = gsv200_map_buf(&gsv200, sem, 0x2000, sem_gpu);
    if (R_FAILED(rc)) {
        dbg("[nro_test] gsv200 map sem failed: 0x%x\n", rc);
        goto out;
    }

    /* Real 128-bit Ampere GA10F Shaders (after 0x80B SPH) */
    static const u32 vs_prog[11][4] = {
        { 0x00007321U | (0U << 16) | (255U << 24), 255U | (0x80U << 8), (3U << 10), 0U }, /* ALD R0..R3, a[0x80] */
        { 0x00007321U | (4U << 16) | (255U << 24), 255U | (0x90U << 8), (3U << 10), 0U }, /* ALD R4..R7, a[0x90] */
        { 0x00007321U | (8U << 16) | (255U << 24), 255U | (0xA0U << 8), (3U << 10), 0U }, /* ALD R8..R11, a[0xA0] */
        { 0x00007a02U | (12U << 16), 0U, 0x00000f00U, 0U },                               /* MOV R12, cb0[0] */
        { 0x00007a02U | (13U << 16), (4U << 6) | (0U << 22), 0x00000f00U, 0U },           /* MOV R13, cb0[1] */
        { 0x00007221U | (0U << 16) | (0U << 24), 12U, 0U, 0U },                           /* FADD R0, R0, R12 */
        { 0x00007221U | (1U << 16) | (1U << 24), 13U, 0U, 0U },                           /* FADD R1, R1, R13 */
        { 0x00007322U | (255U << 24), 0U | (0x70U << 8), 255U | (3U << 10), 0U },         /* AST a[0x70], R0..R3 */
        { 0x00007322U | (255U << 24), 4U | (0x80U << 8), 255U | (3U << 10), 0U },         /* AST a[0x80], R4..R7 */
        { 0x00007322U | (255U << 24), 8U | (0x90U << 8), 255U | (3U << 10), 0U },         /* AST a[0x90], R8..R11 */
        { 0x0000794dU, 0U, 0x03800000U, 0U },                                             /* EXIT */
    };
    static const u32 fs_tex_prog[12][4] = {
        { 0x00007326U | (4U << 16), 255U, 0x20U | (7U << 17), 0U }, /* IPA R4..R7 = col */
        { 0x00007326U | (5U << 16), 255U, 0x21U | (7U << 17), 0U },
        { 0x00007326U | (6U << 16), 255U, 0x22U | (7U << 17), 0U },
        { 0x00007326U | (7U << 16), 255U, 0x23U | (7U << 17), 0U },
        { 0x00007326U | (8U << 16), 255U, 0x24U | (7U << 17), 0U }, /* IPA R8..R9 = uv */
        { 0x00007326U | (9U << 16), 255U, 0x25U | (7U << 17), 0U },
        { 0x00007b60U | (0U << 16) | (8U << 24), 9U | (2U << 22) | (1U << 28) | (1U << 29), 2U | (0xFU << 8) | (7U << 17), 0U }, /* TEXS 2D */
        { 0x00007220U | (0U << 16) | (0U << 24), 4U, (4U << 20), 0U }, /* FMUL R0..R3 *= R4..R7 */
        { 0x00007220U | (1U << 16) | (1U << 24), 5U, (4U << 20), 0U },
        { 0x00007220U | (2U << 16) | (2U << 24), 6U, (4U << 20), 0U },
        { 0x00007220U | (3U << 16) | (3U << 24), 7U, (4U << 20), 0U },
        { 0x0000794dU, 0U, 0x03800000U, 0U },
    };
    static const u32 fs_solid_prog[5][4] = {
        { 0x00007326U | (0U << 16), 255U, 0x20U | (7U << 17), 0U },
        { 0x00007326U | (1U << 16), 255U, 0x21U | (7U << 17), 0U },
        { 0x00007326U | (2U << 16), 255U, 0x22U | (7U << 17), 0U },
        { 0x00007326U | (3U << 16), 255U, 0x23U | (7U << 17), 0U },
        { 0x0000794dU, 0U, 0x03800000U, 0U },
    };
    memcpy((u8 *)pool + 0x1080, vs_prog, sizeof(vs_prog));
    memcpy((u8 *)pool + 0x2080, fs_tex_prog, sizeof(fs_tex_prog));
    memcpy((u8 *)pool + 0x2880, fs_solid_prog, sizeof(fs_solid_prog));

    typedef struct {
        float pos[4];
        float col[4];
        float uv[4];
    } QuadVtx;
    static const QuadVtx base_quad[4] = {
        { { -0.50f, -0.50f, 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } },
        { {  0.50f, -0.50f, 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
        { {  0.50f,  0.50f, 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } },
        { { -0.50f,  0.50f, 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
    };
    static const u16 quad_idx[6] = { 0, 1, 2, 0, 2, 3 };
    static const QuadVtx overlay_quad[4] = {
        { { -0.50f, -0.50f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, 0.0f, 1.0f } },
        { {  0.50f, -0.50f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 0.5f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
        { {  0.50f,  0.50f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 0.5f }, { 1.0f, 1.0f, 0.0f, 1.0f } },
        { { -0.50f,  0.50f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 0.5f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
    };
    memcpy((u8 *)pool + 0x3000, base_quad, sizeof(base_quad));
    memcpy((u8 *)pool + 0x3200, quad_idx, sizeof(quad_idx));
    memcpy((u8 *)pool + 0x3400, overlay_quad, sizeof(overlay_quad));

    /* CB0 base (+0x4000), CB0 tile (+0x4080), CB2 tex handle (+0x4100), TIC[0] (+0x4200) */
    u32 tic[8] = {0};
    tic[0] = 0x08U | (2U << 7) | (2U << 10) | (2U << 13) | (2U << 16) |
             (2U << 19) | (3U << 22) | (4U << 25) | (5U << 28);
    tic[1] = (u32)(pool_gpu + 0x8000ULL);
    tic[2] = ((u32)((pool_gpu + 0x8000ULL) >> 32) & 0xFFFFU) | (3U << 21);
    tic[3] = 0U;
    tic[4] = 63U | (1U << 23);
    tic[5] = 63U | (1U << 31);
    memcpy((u8 *)pool + 0x4200, tic, sizeof(tic));

    /* 64x64 Tegra BlockLinear RGBA8 2x2 quadrant checkerboard at +0x8000 */
    u8 *bl_tex = (u8 *)pool + 0x8000;
    const u32 gobs_x = (64U * 4U) / 64U;
    for (u32 y = 0U; y < 64U; y++) {
        u32 block_y = y / 8U;
        for (u32 x = 0U; x < 64U; x++) {
            bool bright = ((x < 32U) == (y < 32U));
            u8 px[4] = {
                (u8)(bright ? 40 : 20),
                (u8)(bright ? 220 : 60),
                (u8)(bright ? 160 : 120),
                255U,
            };
            u32 bx = x * 4U;
            size_t off = ((size_t)block_y * gobs_x + (bx / 64U)) * 512ULL + tegra_gob_byte_off(bx, y);
            memcpy(bl_tex + off, px, 4);
        }
    }

    const u64 vs_va       = pool_gpu + 0x1000ULL;
    const u64 fs_tex_va   = pool_gpu + 0x2000ULL;
    const u64 fs_solid_va = pool_gpu + 0x2800ULL;
    const u64 vb_base_va  = pool_gpu + 0x3000ULL;
    const u64 ib_va       = pool_gpu + 0x3200ULL;
    const u64 vb_ovl_va   = pool_gpu + 0x3400ULL;
    const u64 cb_base_va  = pool_gpu + 0x4000ULL;
    const u64 cb_tile_va  = pool_gpu + 0x4080ULL;
    const u64 cb2_va      = pool_gpu + 0x4100ULL;
    const u64 tic_va      = pool_gpu + 0x4200ULL;
    const u64 rel_va      = sem_gpu  + 0x1000ULL;

    float dx = 0.0f, dy = 0.0f;
    u32 frame = 0U;
    Result rc_pres = 0;

    for (u32 iter = 0U; iter < 60U; iter++) {
        if (iter > 0U) {
            svcSleepThread(250000000ULL);
            if (!R_SUCCEEDED(rc_hid)) continue;
            padUpdate(&pad);
            u64 btns = padGetButtons(&pad);
            if (btns == 0ULL) continue;
            if (btns & HidNpadButton_Left)  dx -= 0.04f;
            if (btns & HidNpadButton_Right) dx += 0.04f;
            if (btns & HidNpadButton_Up)    dy -= 0.04f;
            if (btns & HidNpadButton_Down)  dy += 0.04f;
            if (btns & HidNpadButton_B)     { dx = 0.0f; dy = 0.0f; }
            if (btns & HidNpadButton_Plus)  break;
        }

        u32 *pb = (u32 *)((u8 *)pool + 0x5000);
        u32 idx = 0U;

        pb_inc(pb, &idx, 0U, 0x0000U, 1U); pb[idx++] = 0xC797U;

        pb_inc(pb, &idx, 0U, 0x0360U, 4U);
        pb[idx++] = float_bits(0.08f);
        pb[idx++] = float_bits(0.12f);
        pb[idx++] = float_bits(0.22f);
        pb[idx++] = float_bits(1.00f);
        pb_inc(pb, &idx, 0U, 0x0674U, 1U); pb[idx++] = 0x3CU;

        /* TIC pool + VS + FS_tex */
        pb_inc(pb, &idx, 0U, 0x055DU, 3U); pb[idx++] = (u32)(tic_va >> 32); pb[idx++] = (u32)tic_va; pb[idx++] = 16U;
        pb_inc(pb, &idx, 0U, 0x0810U, 1U); pb[idx++] = 1U;
        pb_inc(pb, &idx, 0U, 0x0815U, 2U); pb[idx++] = (u32)(vs_va >> 32); pb[idx++] = (u32)vs_va;
        pb_inc(pb, &idx, 0U, 0x0850U, 1U); pb[idx++] = 1U;
        pb_inc(pb, &idx, 0U, 0x0855U, 2U); pb[idx++] = (u32)(fs_tex_va >> 32); pb[idx++] = (u32)fs_tex_va;

        /* Bind CB0 base (0,0) & CB2 (tex=0) */
        pb_inc(pb, &idx, 0U, 0x08E0U, 4U); pb[idx++] = 256U; pb[idx++] = (u32)(cb_base_va >> 32); pb[idx++] = (u32)cb_base_va; pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x090CU, 1U); pb[idx++] = 0x01U;
        pb_inc(pb, &idx, 0U, 0x08E0U, 4U); pb[idx++] = 256U; pb[idx++] = (u32)(cb2_va >> 32); pb[idx++] = (u32)cb2_va; pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x0924U, 1U); pb[idx++] = 0x21U;

        /* Indexed Draw 1: checkerboard quad */
        pb_inc(pb, &idx, 0U, 0x04D8U, 1U); pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x0380U, 1U); pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x0700U, 3U); pb[idx++] = 0x1030U; pb[idx++] = (u32)(vb_base_va >> 32); pb[idx++] = (u32)vb_base_va;
        pb_inc(pb, &idx, 0U, 0x05F2U, 7U);
        pb[idx++] = (u32)(ib_va >> 32); pb[idx++] = (u32)ib_va;
        pb[idx++] = (u32)((ib_va + 15ULL) >> 32); pb[idx++] = (u32)(ib_va + 15ULL);
        pb[idx++] = 1U; pb[idx++] = 0U; pb[idx++] = 6U;

        /* Indexed Draw 2: alpha-blended + scissor-clipped tile shifted by (dx, dy) */
        pb_inc(pb, &idx, 0U, 0x08E0U, 4U); pb[idx++] = 256U; pb[idx++] = (u32)(cb_tile_va >> 32); pb[idx++] = (u32)cb_tile_va; pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x08E4U, 2U); pb[idx++] = float_bits(dx); pb[idx++] = float_bits(dy);
        pb_inc(pb, &idx, 0U, 0x090CU, 1U); pb[idx++] = 0x01U;
        pb_inc(pb, &idx, 0U, 0x04D8U, 1U); pb[idx++] = 1U;
        int32_t sx0 = 500 + (int32_t)(dx * 640.0f);
        int32_t sy0 = 280 + (int32_t)(dy * 360.0f);
        if (sx0 < 0) sx0 = 0;
        if (sy0 < 0) sy0 = 0;
        u32 sx1 = (u32)(sx0 + 280);
        u32 sy1 = (u32)(sy0 + 160);
        pb_inc(pb, &idx, 0U, 0x0380U, 3U); pb[idx++] = 1U; pb[idx++] = (sx1 << 16) | (u32)sx0; pb[idx++] = (sy1 << 16) | (u32)sy0;
        pb_inc(pb, &idx, 0U, 0x0855U, 2U); pb[idx++] = (u32)(fs_solid_va >> 32); pb[idx++] = (u32)fs_solid_va;
        pb_inc(pb, &idx, 0U, 0x0700U, 3U); pb[idx++] = 0x1030U; pb[idx++] = (u32)(vb_ovl_va >> 32); pb[idx++] = (u32)vb_ovl_va;
        pb_inc(pb, &idx, 0U, 0x05F2U, 7U);
        pb[idx++] = (u32)(ib_va >> 32); pb[idx++] = (u32)ib_va;
        pb[idx++] = (u32)((ib_va + 15ULL) >> 32); pb[idx++] = (u32)(ib_va + 15ULL);
        pb[idx++] = 1U; pb[idx++] = 0U; pb[idx++] = 6U;

        /* Disable blend/scissor & release semaphore */
        pb_inc(pb, &idx, 0U, 0x04D8U, 1U); pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x0380U, 1U); pb[idx++] = 0U;
        pb_inc(pb, &idx, 0U, 0x06C0U, 4U);
        pb[idx++] = (u32)(rel_va >> 32); pb[idx++] = (u32)rel_va;
        pb[idx++] = 0xCAFE0001U + frame; pb[idx++] = (1U << 28);

        const u64 pb_va = pool_gpu + 0x5000ULL;
        u64 gpfifo_entry = (pb_va & 0xFFFFFFFFFFULL) | ((u64)idx << 42);
        struct {
            u64 gpfifo_va;
            u32 num_entries;
            u32 flags;
            u64 fence;
        } sub_in = { 0ULL, 1U, 0U, 0ULL }, sub_out = {0};

        rc = nv_ioctl2(&nvdrv_s, chan_fd, 0xc018481bU,
                       &sub_in, sizeof(sub_in),
                       &gpfifo_entry, sizeof(gpfifo_entry),
                       &sub_out, sizeof(sub_out));
        if (R_FAILED(rc)) {
            dbg("[nro_test] SUBMIT_GPFIFO_EX failed: 0x%x\n", rc);
            goto out;
        }

        u32 present_arg = frame;
        rc_pres = tipcDispatchIn(&gsv_gpu, 0x1be - 0x10, present_arg);
        if (frame == 0U) {
            sem_val = *(volatile const u32 *)sem;
            dbg("[nro_test] present rc=0x%x sem=0x%x pb_dwords=%u\n", rc_pres, sem_val, idx);
            ok = hid_ok && (threed_class == 0xC797U) && (sem_val == 0xCAFE0001U) && R_SUCCEEDED(rc_pres);
            if (ok) {
                dbg("[nro_test] GPU+HID PASS (connected=%d sem=0x%x threed=0x%x)\n",
                    hid_ok ? 1 : 0, sem_val, threed_class);
            } else {
                dbg("[nro_test] GPU+HID FAIL (connected=%d sem=0x%x threed=0x%x pres=0x%x)\n",
                    hid_ok ? 1 : 0, sem_val, threed_class, rc_pres);
                break;
            }
        }
        frame++;
    }

out:
    if (sem) free(sem);
    if (pool) free(pool);
    if (serviceIsActive(&nvdrv_s)) serviceClose(&nvdrv_s);
    if (gsv200.session != INVALID_HANDLE) tipcClose(&gsv200);
    if (gsv_gpu.session != INVALID_HANDLE) tipcClose(&gsv_gpu);
    if (R_SUCCEEDED(rc_hid)) hidExit();
    return ok;
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    u32 pass = 0, fail = 0;
    dbg("[nro_test] boot: real libounce NRO userland process\n");

    Result rc_sm = smInitialize();
    dbg("[nro_test] smInitialize rc=0x%x\n", rc_sm);
    if (R_FAILED(rc_sm)) {
        dbg("[nro_test] FATAL: sm failed\n");
        for (;;) svcSleepThread(1000000000ULL);
    }

    Result rc_fs = fsInitialize();
    dbg("[nro_test] fsInitialize (fsp-srv SetCurrentProcess+domain) rc=0x%x\n", rc_fs);
    if (R_FAILED(rc_fs)) {
        dbg("[nro_test] FATAL: fsp-srv failed\n");
        for (;;) svcSleepThread(1000000000ULL);
    }

    FsFileSystem sd;
    memset(&sd, 0, sizeof(sd));
    Result rc_sd = fsOpenSdCardFileSystem(&sd);
    dbg("[nro_test] fsOpenSdCardFileSystem (cmd 18) rc=0x%x\n", rc_sd);
    if (R_SUCCEEDED(rc_sd)) pass++; else fail++;

    Result rc_cr = fsFsCreateFile(&sd, NRO_TEST_PATH, 32, 0);
    dbg("[nro_test] fsFsCreateFile('%s', sz=32) (cmd 0 opt@0/sz@8) rc=0x%x\n", NRO_TEST_PATH, rc_cr);
    if (R_SUCCEEDED(rc_cr)) pass++; else fail++;

    FsFile f;
    memset(&f, 0, sizeof(f));
    Result rc_op = fsFsOpenFile(&sd, NRO_TEST_PATH, FsOpenMode_Read | FsOpenMode_Write, &f);
    dbg("[nro_test] fsFsOpenFile (cmd 8) rc=0x%x\n", rc_op);
    if (R_SUCCEEDED(rc_op)) pass++; else fail++;

    const char *msg = NRO_TEST_MSG;
    const u64 msg_len = (u64)strlen(msg);
    Result rc_wr = fsFileWrite(&f, 0, msg, msg_len, FsWriteOption_None);
    Result rc_fl = fsFileFlush(&f);
    dbg("[nro_test] fsFileWrite (cmd 1, %llu bytes) rc=0x%x flush rc=0x%x\n",
        (unsigned long long)msg_len, rc_wr, rc_fl);
    if (R_SUCCEEDED(rc_wr) && R_SUCCEEDED(rc_fl)) pass++; else fail++;

    s64 fsz = -1;
    Result rc_gz = fsFileGetSize(&f, &fsz);
    /* HOS semantics: writing within an existing file does NOT resize it —
     * the file keeps its CreateFile size (32). Just require it can hold msg. */
    dbg("[nro_test] fsFileGetSize (cmd 4) rc=0x%x size=%lld (expect >=%llu)\n",
        rc_gz, (long long)fsz, (unsigned long long)msg_len);
    if (R_SUCCEEDED(rc_gz) && fsz >= (s64)msg_len) pass++; else fail++;

    char rbuf[32];
    memset(rbuf, 0, sizeof(rbuf));
    u64 rn = 0;
    Result rc_rd = fsFileRead(&f, 0, rbuf, msg_len, FsReadOption_None, &rn);
    bool cmp_ok = (R_SUCCEEDED(rc_rd) && rn == msg_len && memcmp(rbuf, msg, (size_t)msg_len) == 0);
    dbg("[nro_test] fsFileRead (cmd 0) rc=0x%x read=%llu content='%s' cmp=%s\n",
        rc_rd, (unsigned long long)rn, rbuf, cmp_ok ? "OK" : "BAD");
    if (cmp_ok) pass++; else fail++;
    fsFileClose(&f);

    FsStorage st;
    memset(&st, 0, sizeof(st));
    Result rc_st = fsOpenDataStorageByDataId(&st, NRO_TEST_DATA_ID, NcmStorageId_BuiltInSystem);
    dbg("[nro_test] fsOpenDataStorageByDataId(0x%llx, BuiltInSystem) (cmd 202) rc=0x%x\n",
        (unsigned long long)NRO_TEST_DATA_ID, rc_st);
    if (R_SUCCEEDED(rc_st)) pass++; else fail++;

    char vbuf[0x40];
    memset(vbuf, 0, sizeof(vbuf));
    /* NxDisplayVersion binary: ASCII display version string at file offset 0x268. */
    Result rc_sr = fsStorageRead(&st, 0x268, vbuf, sizeof(vbuf) - 1);
    bool fw_ok = (R_SUCCEEDED(rc_sr) && strncmp(vbuf, "23.0.1", 6) == 0);
    dbg("[nro_test] fsStorageRead (IStorage cmd 0) rc=0x%x ver='%s' cmp=%s\n",
        rc_sr, vbuf, fw_ok ? "OK" : "BAD");
    if (fw_ok) pass++; else fail++;
    fsStorageClose(&st);

    Result rc_del = fsFsDeleteFile(&sd, NRO_TEST_PATH "_missing");
    dbg("[nro_test] fsFsDeleteFile(missing) rc=0x%x (expect error 0x202=%d)\n",
        rc_del, rc_del == MAKERESULT(2, 1));
    if (rc_del == MAKERESULT(2, 1)) pass++; else fail++;

    dbg("[nro_test] SD file left for loader cross-process verify: '%s'\n", NRO_TEST_PATH);
    dbg("[nro_test] === SUMMARY: pass=%u fail=%u ===\n", pass, fail);

    fsFsClose(&sd);
    fsExit();

    bool gpu_hid_ok = test_gpu_and_hid();

    smExit();

    /* Stay alive briefly so all logs flush before process exit. */
    for (int i = 0; i < 2; i++) {
        svcSleepThread(1000000000ULL);
    }
    return (fail == 0 && gpu_hid_ok) ? 0 : 1;
}
