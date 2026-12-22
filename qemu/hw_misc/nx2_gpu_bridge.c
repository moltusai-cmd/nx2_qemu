/*
 * Switch 2 Hybrid OS -> Host GPU/Display UNIX Socket MMIO Bridge
 *
 * Exposes a 64 KiB MMIO window (0x090C0000..0x090CFFFF on mach-virt)
 * allowing pm_nx2 to stream GPFIFO pushbuffers, VA maps, swapchains,
 * and semaphore releases to a host Vulkan/Eglantine GPU daemon.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "hw/sysbus.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qemu/timer.h"
#include "qapi/error.h"

#include <sys/socket.h>
#include <sys/un.h>

#define TYPE_NX2_GPU_BRIDGE "nx2-gpu-bridge"
OBJECT_DECLARE_SIMPLE_TYPE(Nx2GpuBridgeState, NX2_GPU_BRIDGE)

#define NX2_GPU_MAGIC      0x4732584EU /* "NX2G" */
#define NX2_INPUT_MAGIC    0x4932584EU /* "NX2I" */
#define NX2_GPU_VERSION    1U
#define NX2_GPU_MMIO_SIZE  0x10000U
#define NX2_GPU_SRAM_OFF   0x1000U
#define NX2_GPU_SRAM_SIZE  0xF000U

#define REG_MAGIC          0x0000U
#define REG_VERSION        0x0004U
#define REG_STATUS         0x0008U
#define REG_PKT_TYPE       0x000CU
#define REG_PKT_LEN        0x0010U
#define REG_DOORBELL       0x0014U
#define REG_INPUT_SEQ      0x0020U
#define REG_INPUT_BTNS_LO  0x0024U
#define REG_INPUT_BTNS_HI  0x0028U
#define REG_INPUT_STICKS   0x002CU
#define REG_INPUT_TOUCH    0x0030U

typedef struct Nx2GpuBridgeState {
    SysBusDevice parent_obj;
    MemoryRegion container;
    MemoryRegion iomem;
    MemoryRegion sram_ram;
    QemuMutex lock;
    int fd;
    int64_t last_try_us;
    uint32_t pkt_type;
    uint32_t pkt_len;
    uint32_t input_seq;
    uint32_t input_btns_lo;
    uint32_t input_btns_hi;
    uint32_t input_sticks;
    uint32_t input_touch;
    uint8_t rx_buf[24];
    uint32_t rx_len;
} Nx2GpuBridgeState;

static void nx2_gpu_bridge_close_locked(Nx2GpuBridgeState *s)
{
    if (s->fd >= 0) {
        close(s->fd);
        s->fd = -1;
    }
}

static bool nx2_gpu_bridge_ensure_conn_locked(Nx2GpuBridgeState *s)
{
    if (s->fd >= 0) {
        return true;
    }
    int64_t now = qemu_clock_get_us(QEMU_CLOCK_REALTIME);
    if (s->last_try_us != 0 && (now - s->last_try_us) < 250000) {
        return false;
    }
    s->last_try_us = now;

    const char *sock_path = getenv("NX2_GPU_SOCK");
    if (!sock_path || sock_path[0] == '\0') {
        sock_path = "/tmp/nxboot/nx2_gpu.sock";
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        return false;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(addr.sun_path)) {
        close(fd);
        return false;
    }
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path);

    if (connect(fd, (const struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return false;
    }

    int sndbuf = 4 * 1024 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));

    s->fd = fd;
    return true;
}

static bool nx2_gpu_send_all(int fd, const uint8_t *buf, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        sent += (size_t)n;
    }
    return true;
}

static void nx2_gpu_bridge_flush_pkt_locked(Nx2GpuBridgeState *s)
{
    uint32_t len = s->pkt_len;
    if (len > NX2_GPU_SRAM_SIZE) {
        len = NX2_GPU_SRAM_SIZE;
    }
    if (!nx2_gpu_bridge_ensure_conn_locked(s)) {
        return;
    }

    uint32_t hdr[3] = {
        cpu_to_le32(NX2_GPU_MAGIC),
        cpu_to_le32(s->pkt_type),
        cpu_to_le32(len),
    };
    const uint8_t *sram_ptr = (const uint8_t *)memory_region_get_ram_ptr(&s->sram_ram);
    if (!nx2_gpu_send_all(s->fd, (const uint8_t *)hdr, sizeof(hdr)) ||
        (len > 0 && !nx2_gpu_send_all(s->fd, sram_ptr, len))) {
        nx2_gpu_bridge_close_locked(s);
    }
}

static void nx2_gpu_bridge_poll_input_locked(Nx2GpuBridgeState *s)
{
    if (s->fd < 0) {
        return;
    }
    for (;;) {
        ssize_t n = recv(s->fd, s->rx_buf + s->rx_len,
                         sizeof(s->rx_buf) - s->rx_len, MSG_DONTWAIT);
        if (n > 0) {
            s->rx_len += (uint32_t)n;
            if (s->rx_len == sizeof(s->rx_buf)) {
                uint32_t magic;
                memcpy(&magic, s->rx_buf, 4);
                magic = le32_to_cpu(magic);
                if (magic == NX2_INPUT_MAGIC) {
                    uint32_t w[5];
                    memcpy(w, s->rx_buf + 4, 20);
                    s->input_seq = le32_to_cpu(w[0]);
                    s->input_btns_lo = le32_to_cpu(w[1]);
                    s->input_btns_hi = le32_to_cpu(w[2]);
                    s->input_sticks = le32_to_cpu(w[3]);
                    s->input_touch = le32_to_cpu(w[4]);
                    s->rx_len = 0;
                } else {
                    memmove(s->rx_buf, s->rx_buf + 1, sizeof(s->rx_buf) - 1U);
                    s->rx_len = sizeof(s->rx_buf) - 1U;
                }
            }
        } else if (n == 0) {
            s->rx_len = 0;
            nx2_gpu_bridge_close_locked(s);
            break;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                break;
            }
            s->rx_len = 0;
            nx2_gpu_bridge_close_locked(s);
            break;
        }
    }
}

static uint64_t nx2_gpu_bridge_read(void *opaque, hwaddr offset, unsigned size)
{
    Nx2GpuBridgeState *s = NX2_GPU_BRIDGE(opaque);
    uint64_t val = 0;

    qemu_mutex_lock(&s->lock);
    switch (offset) {
    case REG_MAGIC:
        val = NX2_GPU_MAGIC;
        break;
    case REG_VERSION:
        val = NX2_GPU_VERSION;
        break;
    case REG_STATUS:
        val = nx2_gpu_bridge_ensure_conn_locked(s) ? 1ULL : 0ULL;
        break;
    case REG_PKT_TYPE:
        val = s->pkt_type;
        break;
    case REG_PKT_LEN:
        val = s->pkt_len;
        break;
    case REG_INPUT_SEQ:
        nx2_gpu_bridge_poll_input_locked(s);
        val = s->input_seq;
        break;
    case REG_INPUT_BTNS_LO:
        val = s->input_btns_lo;
        break;
    case REG_INPUT_BTNS_HI:
        val = s->input_btns_hi;
        break;
    case REG_INPUT_STICKS:
        val = s->input_sticks;
        break;
    case REG_INPUT_TOUCH:
        val = s->input_touch;
        break;
    default:
        val = 0;
        break;
    }
    qemu_mutex_unlock(&s->lock);
    return val;
}

static void nx2_gpu_bridge_write(void *opaque, hwaddr offset,
                                 uint64_t value, unsigned size)
{
    Nx2GpuBridgeState *s = NX2_GPU_BRIDGE(opaque);

    qemu_mutex_lock(&s->lock);
    switch (offset) {
    case REG_PKT_TYPE:
        s->pkt_type = (uint32_t)value;
        break;
    case REG_PKT_LEN:
        s->pkt_len = ((uint32_t)value <= NX2_GPU_SRAM_SIZE)
                         ? (uint32_t)value
                         : NX2_GPU_SRAM_SIZE;
        break;
    case REG_DOORBELL:
        if (value != 0) {
            nx2_gpu_bridge_flush_pkt_locked(s);
        }
        break;
    default:
        break;
    }
    qemu_mutex_unlock(&s->lock);
}

static const MemoryRegionOps nx2_gpu_bridge_ops = {
    .read = nx2_gpu_bridge_read,
    .write = nx2_gpu_bridge_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 8,
    .impl.min_access_size = 1,
    .impl.max_access_size = 8,
};

static void nx2_gpu_bridge_init(Object *obj)
{
    Nx2GpuBridgeState *s = NX2_GPU_BRIDGE(obj);
    SysBusDevice *dev = SYS_BUS_DEVICE(obj);

    s->fd = -1;
    s->last_try_us = 0;
    s->pkt_type = 0;
    s->pkt_len = 0;
    s->input_touch = 0;
    qemu_mutex_init(&s->lock);
    memory_region_init(&s->container, obj, TYPE_NX2_GPU_BRIDGE, NX2_GPU_MMIO_SIZE);
    memory_region_init_io(&s->iomem, obj, &nx2_gpu_bridge_ops, s,
                          TYPE_NX2_GPU_BRIDGE ".regs", NX2_GPU_SRAM_OFF);
    memory_region_init_ram(&s->sram_ram, obj, TYPE_NX2_GPU_BRIDGE ".sram",
                           NX2_GPU_SRAM_SIZE, &error_fatal);
    memory_region_add_subregion(&s->container, 0, &s->iomem);
    memory_region_add_subregion(&s->container, NX2_GPU_SRAM_OFF, &s->sram_ram);
    sysbus_init_mmio(dev, &s->container);
}

static void nx2_gpu_bridge_finalize(Object *obj)
{
    Nx2GpuBridgeState *s = NX2_GPU_BRIDGE(obj);

    qemu_mutex_lock(&s->lock);
    nx2_gpu_bridge_close_locked(s);
    qemu_mutex_unlock(&s->lock);
    qemu_mutex_destroy(&s->lock);
}

static void nx2_gpu_bridge_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    dc->user_creatable = false;
}

static const TypeInfo nx2_gpu_bridge_info = {
    .name          = TYPE_NX2_GPU_BRIDGE,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(Nx2GpuBridgeState),
    .instance_init = nx2_gpu_bridge_init,
    .instance_finalize = nx2_gpu_bridge_finalize,
    .class_init    = nx2_gpu_bridge_class_init,
};

static void nx2_gpu_bridge_register_types(void)
{
    type_register_static(&nx2_gpu_bridge_info);
}

type_init(nx2_gpu_bridge_register_types)
