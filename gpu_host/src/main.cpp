// SPDX-License-Identifier: GPL-3.0-or-later
// Host Vulkan & Switch 2 (GA10F / Ampere) GPFIFO, MME64, Compute & SASS Execution Daemon

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <sstream>
#include <cctype>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "gpu_memory.hpp"
#include "maxwell_to_spirv.hpp"
#include "shader_disk_cache.hpp"
#include "texture_decode.hpp"
#include "vulkan_renderer.hpp"
#include "video_core/macro_turing.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "shader_recompiler/frontend/ampere/lower_to_maxwell.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace nx2 {

std::atomic<bool> g_running{true};
FILE* g_log = nullptr;
std::mutex g_log_mtx;

void Log(const char* fmt, ...) {
    std::lock_guard<std::mutex> lk(g_log_mtx);
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    if (g_log) {
        va_start(args, fmt);
        std::vfprintf(g_log, fmt, args);
        va_end(args);
        std::fflush(g_log);
    }
}

static uint64_t NowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

namespace {

constexpr uint32_t kBridgeMagic = 0x4732584EU; // "NX2G"
constexpr uint32_t kInputMagic  = 0x4932584EU; // "NX2I"

std::atomic<int> g_client_fd{-1};
std::mutex g_tx_mtx;
uint32_t g_input_seq = 0;

void SendInputPacket(uint64_t btns, int16_t lx, int16_t ly, uint32_t touch_packed = 0U) {
    int fd = g_client_fd.load(std::memory_order_acquire);
    if (fd < 0) return;
    std::lock_guard<std::mutex> lk(g_tx_mtx);
    const uint32_t seq = ++g_input_seq;
    static uint32_t s_in_logs = 0;
    if (s_in_logs < 128U) {
        s_in_logs++;
        Log("[input] seq=%u btns=0x%llx touch=(down=%u x=%u y=%u)\n",
            seq, static_cast<unsigned long long>(btns),
            (touch_packed >> 31) & 1U, touch_packed & 0xFFFFU, (touch_packed >> 16) & 0x7FFFU);
    }
    uint32_t pkt[6] = {
        kInputMagic,
        seq,
        static_cast<uint32_t>(btns & 0xFFFFFFFFULL),
        static_cast<uint32_t>(btns >> 32),
        static_cast<uint32_t>(static_cast<uint16_t>(lx)) |
            (static_cast<uint32_t>(static_cast<uint16_t>(ly)) << 16),
        touch_packed,
    };
    const uint8_t* p = reinterpret_cast<const uint8_t*>(pkt);
    size_t sent = 0;
    while (sent < sizeof(pkt)) {
        ssize_t n = ::send(fd, p + sent, sizeof(pkt) - sent, MSG_NOSIGNAL);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            break;
        }
        sent += static_cast<size_t>(n);
    }
}

enum class PktType : uint32_t {
    RegisterMem = 1,
    MapVa = 2,
    UnmapVa = 3,
    CreateSwapchain = 4,
    SubmitGpfifoChunk = 5,
    Present = 6,
    SemaphoreWrite = 7,
    AllocObjCtx = 8,
    MemData = 9,
};

struct RegMemPkt {
    uint64_t pid;
    uint64_t cpu_start;
    uint64_t size;
    uint32_t handle;
    uint32_t pad;
};
static_assert(sizeof(RegMemPkt) == 32);

struct MapVaPkt {
    uint64_t pid;
    uint64_t gpu_start;
    uint64_t cpu_start;
    uint64_t size;
};
static_assert(sizeof(MapVaPkt) == 32);

struct UnmapVaPkt {
    uint64_t pid;
    uint64_t gpu_start;
    uint64_t size;
};
static_assert(sizeof(UnmapVaPkt) == 24);

struct SwapchainPkt {
    uint64_t pid;
    uint64_t gpu_va;
    uint64_t size;
    uint32_t img_id;
    uint32_t width;
    uint32_t height;
    uint32_t fmt;
};
static_assert(sizeof(SwapchainPkt) == 40);

struct GpfifoHeaderPkt {
    uint64_t pid;
    uint64_t gpu_addr;
    uint32_t fd;
    uint32_t dwords;
};
static_assert(sizeof(GpfifoHeaderPkt) == 24);

struct SemaphoreWritePkt {
    uint64_t pid;
    uint64_t gpu_va;
    uint64_t cpu_va;
    uint32_t payload;
    uint32_t size;
};
static_assert(sizeof(SemaphoreWritePkt) == 32);

struct AllocObjPkt {
    uint64_t pid;
    uint32_t fd;
    uint32_t class_num;
    uint32_t flags;
    uint32_t pad;
};
static_assert(sizeof(AllocObjPkt) == 24);

struct MemDataHeaderPkt {
    uint64_t pid;
    uint64_t gpu_va;
    uint32_t size;
    uint32_t pad;
};
static_assert(sizeof(MemDataHeaderPkt) == 24);

struct PresentPkt {
    uint64_t pid;
    uint64_t gpu_va;
    uint32_t img_id;
    uint32_t frame_idx;
};
static_assert(sizeof(PresentPkt) == 24);

/* BRX probe: NX2_GPU_SHADER_DUMP=<n> prints n instruction words of context
 * around every word the Maxwell->SPIR-V compiler reported as unsupported, so a
 * new opcode can be decoded against its real neighbours. Disabled unless the
 * variable is set; it only ever runs on a cold (non-cached) compile. */
static size_t ShaderDumpWords() {
    static size_t words = 0;
    static bool done = false;
    if (!done) {
        done = true;
        const char *e = std::getenv("NX2_GPU_SHADER_DUMP");
        words = e ? static_cast<size_t>(std::strtoul(e, nullptr, 10)) : 0U;
    }
    return words;
}

static void DumpUnknownWindows(uint64_t pid, const char *tag, uint64_t shader_va,
                               const std::vector<uint64_t> &insns, const std::string &err) {
    const bool has_brx = (err.find("e250") != std::string::npos);
    size_t ctx = ShaderDumpWords();
    if (ctx == 0U && !has_brx) {
        return;
    }
    if (has_brx && insns.size() <= 1200U) {
        Log("[brx-dump] pid=%llu %s va=0x%llx total=%zu\n",
            static_cast<unsigned long long>(pid), tag,
            static_cast<unsigned long long>(shader_va), insns.size());
        std::string line;
        for (size_t k = 0; k < insns.size(); k++) {
            char buf[24];
            std::snprintf(buf, sizeof(buf), " %016llx", static_cast<unsigned long long>(insns[k]));
            line += buf;
            if ((k % 8U) == 7U || k + 1U == insns.size()) {
                Log("[brx-dump] +%04zu:%s\n", (k / 8U) * 8U, line.c_str());
                line.clear();
            }
        }
        return;
    }
    if (ctx == 0U) {
        ctx = 64U;
    }
    /* The compiler lists the offending words in err as " 0x%016llx". */
    for (size_t pos = 0;;) {
        pos = err.find("0x", pos);
        if (pos == std::string::npos) {
            break;
        }
        const uint64_t bad = std::strtoull(err.c_str() + pos + 2, nullptr, 16);
        pos += 18;
        for (size_t i = 0; i < insns.size(); i++) {
            if (insns[i] != bad) {
                continue;
            }
            const size_t lo = (i > ctx) ? (i - ctx) : 0U;
            const size_t hi = (i + ctx < insns.size()) ? (i + ctx) : insns.size() - 1U;
            Log("[brx-dump] pid=%llu %s va=0x%llx idx=%zu win=%zu..%zu\n",
                static_cast<unsigned long long>(pid), tag,
                static_cast<unsigned long long>(shader_va), i, lo, hi);
            std::string line;
            for (size_t k = lo; k <= hi; k++) {
                char buf[24];
                std::snprintf(buf, sizeof(buf), " %016llx", static_cast<unsigned long long>(insns[k]));
                line += buf;
                if (((k - lo) % 8U) == 7U || k == hi) {
                    Log("[brx-dump] +%04zu:%s\n", lo + ((k - lo) / 8U) * 8U, line.c_str());
                    line.clear();
                }
            }
        }
    }
}

void SignalHandler(int) {
    g_running.store(false, std::memory_order_release);
}

struct ChannelPuller {
    uint64_t pid = 0;
    uint32_t fd = 0;
    uint32_t method = 0;
    uint32_t subchannel = 0;
    uint32_t method_count = 0;
    uint32_t mode = 0;
    std::array<uint32_t, 8> bound_class{};
    std::vector<uint32_t> alloc_classes;

    // 3D Engine (0xC797)
    std::array<uint32_t, 0x1000> regs{};
    std::array<uint32_t, 0x1000> shadow_regs{};
    std::array<std::array<uint64_t, 18>, 6> stage_cb{};
    uint32_t shadow_ram_control = 0;
    std::array<uint32_t, 0x8000> mme_code{};
    std::array<uint32_t, 0x80> mme_positions{};
    Tegra::TuringMacroInterpreter mme_interp;
    uint32_t mme_write_offset = 0;
    uint32_t mme_start_ptr = 0;
    uint32_t pending_macro = 0;
    std::vector<uint32_t> pending_macro_params;

    // Compute Engine (0xC7C0) — shares 3D MME code until compute uploads its own
    std::array<uint32_t, 0x1000> compute_regs{};
    bool compute_mme_uploaded = false;
    std::array<uint32_t, 0x8000> compute_mme_code{};
    std::array<uint32_t, 0x80> compute_mme_positions{};
    Tegra::TuringMacroInterpreter compute_mme_interp;
    uint32_t compute_mme_write_offset = 0;
    uint32_t compute_mme_start_ptr = 0;
    uint32_t compute_pending_macro = 0;
    std::vector<uint32_t> compute_pending_params;

    // DMA Copy Engine (0xC7B5)
    std::array<uint32_t, 0x400> dma_regs{};

    // Inline-to-Memory Engine (0xA140 KEPLER_I2M & 3D 0x0060..0x006D)
    struct InlineUploadState {
        uint64_t dst_va = 0;
        uint32_t line_length_in = 0;
        uint32_t line_count = 0;
        uint32_t pitch_out = 0;
        uint32_t write_offset = 0;
        uint32_t total_bytes = 0;
        bool is_linear = true;
        bool active = false;
    };
    std::array<uint32_t, 0x80> i2m_regs{};
    InlineUploadState i2m_upload{};
    InlineUploadState threed_upload{};

    uint64_t total_dwords = 0;
    uint64_t total_methods = 0;
    uint64_t dma_launches = 0;
    uint64_t i2m_launches = 0;
    uint64_t threed_draws = 0;
    uint64_t clears = 0;
    uint64_t sem_releases = 0;
    uint64_t mme_words_uploaded = 0;
    uint64_t mme_macros_bound = 0;
    uint64_t mme_calls = 0;
    uint64_t mme_emits = 0;
    uint64_t mme_errors = 0;
    uint64_t mme_dma_reads = 0;
    uint64_t compute_mme_calls = 0;
    uint64_t compute_mme_emits = 0;
    uint64_t compute_mme_errors = 0;
    uint64_t compute_launches = 0;
    uint32_t current_instance_id = 0;
    bool drew_indexed_in_begin = false;

    std::unordered_map<uint32_t, uint64_t> method_hist;
};

struct SwapchainDesc {
    uint64_t pid = 0;
    uint64_t gpu_va = 0;
    uint64_t size = 0;
    uint32_t img_id = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t fmt = 0;
};

struct GpuState {
    VulkanRenderer* vk = nullptr;
    std::mutex mtx;
    uint64_t total_packets = 0;
    uint64_t reg_mem_count = 0;
    uint64_t map_va_count = 0;
    uint64_t unmap_va_count = 0;
    uint64_t alloc_obj_count = 0;
    uint64_t mem_data_pkts = 0;
    uint64_t mem_data_bytes = 0;
    uint64_t gpfifo_chunks = 0;
    uint64_t gpfifo_dwords = 0;
    uint64_t present_count = 0;
    uint64_t sem_writes = 0;
    uint64_t mme_error_logs = 0;
    uint64_t mme_dma_logs = 0;
    uint64_t dma_launch_logs = 0;
    uint64_t i2m_launch_logs = 0;
    uint64_t mem_diag_logs = 0;
    uint64_t compute_launch_logs = 0;
    uint64_t shaders_discovered = 0;
    uint64_t shaders_lowered_ok = 0;
    uint64_t shaders_lowered_err = 0;
    uint64_t shaders_maxwell_insns = 0;
    uint64_t shaders_spirv_ok = 0;
    uint64_t unmapped_shader_logs = 0;
    uint64_t sys_draw_logs = 0;
    uint64_t sys_clear_logs = 0;
    uint64_t dumped_sys_shaders = 0;
    uint64_t fb_sample_logs = 0;

    std::set<uint64_t> logged_mme_err_keys;
    std::set<uint64_t> fb_checked_psos;
    std::set<uint32_t> logged_tex_fail_ids;
    std::set<uint32_t> logged_tex_ok_ids;
    std::unordered_map<uint64_t, bool> lowered_shaders;
    std::unordered_map<uint64_t, nx2::spv::CompiledSpirv> compiled_spirv;
    nx2::cache::SpirvDiskCache spirv_cache;
    uint64_t spirv_compile_us = 0;
    std::unordered_map<uint64_t, uint32_t> pso_draw_logs;
    std::unordered_map<uint64_t, GpuMemorySpace> pid_gpu_mem;
    std::map<std::pair<uint64_t, uint32_t>, ChannelPuller> channels;
    std::vector<SwapchainDesc> swapchains;
    std::unordered_map<uint64_t, uint32_t> pid_mem_regions;
    std::unordered_map<uint64_t, uint32_t> pid_va_maps;
    struct LayerBuffer {
        std::vector<uint32_t> pixels;
        bool has_content = false;
        bool pending_clear = false;
        float clear_rgba[4]{0.0f, 0.0f, 0.0f, 0.0f};
        uint64_t frame_draws = 0;
        uint32_t empty_clears = 0;
    };

    std::map<uint64_t, LayerBuffer> layers;
    std::set<uint64_t> logged_clear_pids;
    uint64_t active_vk_pid = 0ULL;
    uint64_t last_draw_ms = 0ULL;
    std::vector<uint32_t> front_fb;
    std::vector<float> vs_ldg_scratch;
    std::vector<float> fs_ldg_scratch;
    bool has_front_fb = false;
    bool layers_dirty = false;
    bool hud_dirty = false;
    uint64_t last_hud_present_ms = 0ULL;

    std::deque<std::string> recent_events;
    bool dirty_fb = true;

    void PushEventLocked(const std::string& s) {
        recent_events.push_back(s);
        while (recent_events.size() > 14) {
            recent_events.pop_front();
        }
        if (!has_front_fb) {
            dirty_fb = true;
        } else {
            hud_dirty = true;
        }
    }

    void CompositeFrontBufferLocked() {
        const size_t fb_size = static_cast<size_t>(kFbWidth) * kFbHeight;
        bool has_real_layer = false;
        for (const auto& [pid, lb] : layers) {
            if (pid != 999ULL && lb.has_content && lb.pixels.size() == fb_size) {
                has_real_layer = true;
                break;
            }
        }
        std::vector<uint64_t> order;
        auto push_if_valid = [&](uint64_t pid) {
            auto it = layers.find(pid);
            if (it != layers.end() && it->second.has_content && it->second.pixels.size() == fb_size) {
                order.push_back(pid);
            }
        };
        push_if_valid(123ULL); // System / HomeMenu at bottom
        for (const auto& [pid, lb] : layers) {
            if (has_real_layer && pid == 999ULL) continue;
            if (pid != 123ULL && pid != 124ULL && lb.has_content && lb.pixels.size() == fb_size) {
                order.push_back(pid);
            }
        }
        push_if_valid(124ULL); // Overlay on top

        front_fb.assign(fb_size, 0xFF000000U);
        for (size_t li = 0; li < order.size(); li++) {
            const std::vector<uint32_t>& lp = layers[order[li]].pixels;
            if (li == 0U) {
                for (size_t i = 0; i < fb_size; i++) {
                    front_fb[i] = lp[i] | 0xFF000000U;
                }
            } else {
                // Premultiplied SRC_OVER matching VulkanRenderer blend state
                for (size_t i = 0; i < fb_size; i++) {
                    const uint32_t sp = lp[i];
                    const uint32_t a = (sp >> 24) & 0xFFU;
                    if (a == 0U) continue;
                    if (a == 255U) {
                        front_fb[i] = sp | 0xFF000000U;
                        continue;
                    }
                    const uint32_t dp = front_fb[i];
                    const uint32_t inv = 255U - a;
                    const uint32_t r = std::min<uint32_t>(
                        255U, ((sp >> 16) & 0xFFU) + (((((dp >> 16) & 0xFFU) * inv) + 127U) / 255U));
                    const uint32_t g = std::min<uint32_t>(
                        255U, ((sp >> 8) & 0xFFU) + (((((dp >> 8) & 0xFFU) * inv) + 127U) / 255U));
                    const uint32_t b = std::min<uint32_t>(
                        255U, (sp & 0xFFU) + ((((dp & 0xFFU) * inv) + 127U) / 255U));
                    front_fb[i] = 0xFF000000U | (r << 16) | (g << 8) | b;
                }
            }
        }
        has_front_fb = true;
        dirty_fb = true;
    }

    void SnapshotActiveLayerLocked() {
        if (active_vk_pid == 0ULL || !vk || !vk->pipeline_ready) return;
        auto it = layers.find(active_vk_pid);
        if (it == layers.end() || it->second.frame_draws == 0ULL) return;
        std::vector<uint32_t> snap;
        if (vk->Readback(snap) && snap.size() == static_cast<size_t>(kFbWidth) * kFbHeight) {
            it->second.pixels = std::move(snap);
            it->second.has_content = true;
            it->second.frame_draws = 0ULL;
            it->second.empty_clears = 0U;
            layers_dirty = true;
            dirty_fb = true;
        }
    }

    void BeginLayerClearLocked(uint64_t pid, float r, float g, float b, float a) {
        LayerBuffer& lb = layers[pid];
        if (active_vk_pid == pid && lb.frame_draws > 0ULL) {
            SnapshotActiveLayerLocked();
        } else if (lb.frame_draws == 0ULL && lb.pending_clear) {
            lb.empty_clears++;
            if (lb.empty_clears >= 3U && lb.has_content && lb.clear_rgba[3] < 0.01f) {
                lb.has_content = false;
                layers_dirty = true;
                dirty_fb = true;
            }
        }
        lb.pending_clear = true;
        lb.clear_rgba[0] = r;
        lb.clear_rgba[1] = g;
        lb.clear_rgba[2] = b;
        lb.clear_rgba[3] = a;
    }

    void PrepareLayerDrawLocked(uint64_t pid) {
        if (active_vk_pid != pid) {
            SnapshotActiveLayerLocked();
            active_vk_pid = pid;
        }
        LayerBuffer& lb = layers[pid];
        if (lb.pending_clear && vk && vk->pipeline_ready) {
            vk->ClearColor(lb.clear_rgba[0], lb.clear_rgba[1], lb.clear_rgba[2], lb.clear_rgba[3]);
            lb.pending_clear = false;
            lb.empty_clears = 0U;
        }
    }

    void MarkLayerDrawLocked(uint64_t pid) {
        LayerBuffer& lb = layers[pid];
        lb.frame_draws++;
        lb.empty_clears = 0U;
        last_draw_ms = NowMs();
    }

    void FlushSettledFrame(uint64_t idle_ms) {
        std::lock_guard<std::mutex> lk(mtx);
        if (active_vk_pid == 0ULL) return;
        auto it = layers.find(active_vk_pid);
        if (it == layers.end() || it->second.frame_draws == 0ULL) return;
        const uint64_t now = NowMs();
        if (idle_ms == 0ULL || (now >= last_draw_ms && (now - last_draw_ms) >= idle_ms)) {
            SnapshotActiveLayerLocked();
        }
    }

    static const char* EngineName(uint32_t cls) {
        switch (cls & 0xFFFFU) {
        case 0xC797U: return "AMPERE_B(3D)";
        case 0xC7C0U: return "AMPERE_COMPUTE_B";
        case 0xC7B5U: return "AMPERE_DMA_COPY_B";
        case 0x902DU: return "FERMI_2D";
        case 0xA140U: return "KEPLER_I2M";
        case 0xB197U: return "MAXWELL_B(3D)";
        case 0xB1C0U: return "MAXWELL_COMPUTE_B";
        case 0xB0B5U: return "MAXWELL_DMA";
        default:      return "UNBOUND";
        }
    }

    static int DefaultSubchannelForClass(uint32_t cls) {
        switch (cls & 0xFFFFU) {
        case 0xC797U:
        case 0xB197U: return 0;
        case 0xC7C0U:
        case 0xB1C0U: return 1;
        case 0xA140U: return 2;
        case 0x902DU: return 3;
        case 0xC7B5U:
        case 0xB0B5U: return 4;
        default:      return -1;
        }
    }

    static uint64_t ShaderCacheKey(uint64_t pid, uint64_t va, uint64_t kind) {
        return (va ^ (pid * 0x9E3779B97F4A7C15ULL) ^ (kind * 0x517CC1B727220A95ULL));
    }

    void TryLowerAmpereShaderLocked(uint64_t pid, uint64_t shader_va, bool is_compute, bool is_fragment = false) {
        if (shader_va == 0ULL) {
            return;
        }
        const uint64_t kind = is_compute ? 2ULL : (is_fragment ? 1ULL : 0ULL);
        const uint64_t key = ShaderCacheKey(pid, shader_va, kind);
        if (lowered_shaders.find(key) != lowered_shaders.end()) {
            return;
        }
        auto mem_it = pid_gpu_mem.find(pid);
        if (mem_it == pid_gpu_mem.end() || !mem_it->second.HasPage(shader_va)) {
            if (unmapped_shader_logs < 16U) {
                unmapped_shader_logs++;
                Log("[shader] pid=%llu %s @0x%llx not in synced GpuMemorySpace\n",
                    static_cast<unsigned long long>(pid),
                    is_compute ? "COMP" : (is_fragment ? "FS" : "VS"),
                    static_cast<unsigned long long>(shader_va));
            }
            return;
        }
        lowered_shaders[key] = true;
        shaders_discovered++;

        // 3D shaders start with a 0x80-byte Ampere SPH header; Compute QMD code_loc points straight to SASS
        const uint64_t code_va = is_compute ? shader_va : (shader_va + 0x80ULL);
        std::vector<Shader::Ampere::Instruction> insns;
        constexpr size_t kMaxInsns = 2048;
        for (size_t i = 0; i < kMaxInsns; i++) {
            const uint64_t addr = code_va + static_cast<uint64_t>(i) * 16ULL;
            if (!mem_it->second.HasPage(addr)) {
                break;
            }
            Shader::Ampere::Instruction ins{};
            if (!mem_it->second.ReadBytes(addr, reinterpret_cast<uint8_t*>(ins.words.data()), 16)) {
                break;
            }
            if (ins.words[0] == 0U && ins.words[1] == 0U && ins.words[2] == 0U && ins.words[3] == 0U) {
                break;
            }
            insns.push_back(ins);
        }
        if (insns.empty()) {
            shaders_lowered_err++;
            return;
        }

        const char* tag = is_compute ? "COMP" : (is_fragment ? "FS" : "VS");
        Shader::Ampere::LoweredProgram lowered = Shader::Ampere::LowerToMaxwell(insns);
        if (lowered) {
            shaders_lowered_ok++;
            shaders_maxwell_insns += lowered.instructions.size();
            Log("[shader] LowerToMaxwell OK pid=%llu %s @0x%llx (%zu sass -> %zu maxwell insns)\n",
                static_cast<unsigned long long>(pid), tag,
                static_cast<unsigned long long>(shader_va),
                insns.size(), lowered.instructions.size());
            if (!is_compute) {
                // Persistent cache first: the same shader bytes come back every
                // boot, so a warm cache removes host compile work from the boot.
                const uint64_t ckey = nx2::cache::HashInsns(lowered.instructions, is_fragment);
                nx2::spv::CompiledSpirv cached{};
                if (spirv_cache.Load(ckey, &cached)) {
                    compiled_spirv[key] = std::move(cached);
                    Log("[shader] SPIRV cache HIT pid=%llu %s @0x%llx key=0x%llx (hits=%llu miss=%llu neg=%llu)\n",
                        static_cast<unsigned long long>(pid), tag,
                        static_cast<unsigned long long>(shader_va),
                        static_cast<unsigned long long>(ckey),
                        static_cast<unsigned long long>(spirv_cache.hits),
                        static_cast<unsigned long long>(spirv_cache.misses),
                        static_cast<unsigned long long>(spirv_cache.neg_hits));
                    spirv_cache.hits++;
                } else if (spirv_cache.HasMiss(ckey)) {
                    Log("[shader] SPIRV cache NEG pid=%llu %s @0x%llx key=0x%llx (known unsupported, not recompiled)\n",
                        static_cast<unsigned long long>(pid), tag,
                        static_cast<unsigned long long>(shader_va),
                        static_cast<unsigned long long>(ckey));
                    spirv_cache.neg_hits++;
                } else {
                    spirv_cache.misses++;
                    std::string spv_err;
                    const auto t_cmp = std::chrono::steady_clock::now();
                    auto spv = nx2::spv::CompileMaxwellToSpirvEx(
                        lowered.instructions, is_fragment, &spv_err, lowered.source_instruction_offsets);
                    const long long cmp_us = static_cast<long long>(
                        std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t_cmp).count());
                    spirv_compile_us += static_cast<uint64_t>(cmp_us > 0 ? cmp_us : 0);
                    if (!spv.words.empty()) {
                        shaders_spirv_ok++;
                        spirv_cache.Store(ckey, spv);
                    const size_t wc = spv.words.size();
                    const bool utex = spv.uses_texture;
                    const bool utexb = spv.uses_tex_b;
                    const int32_t ldg_off = spv.ldg_cb0_ptr_off;
                    const uint32_t ldg_max = spv.ldg_max_off;
                    const uint32_t banks = spv.cb_bank_mask;
                    const uint32_t maxcb = spv.max_cb_word;
                    const uint32_t ald = spv.ald_mask;
                    const uint32_t ast = spv.ast_mask;
                    const uint32_t ipa = spv.ipa_mask;
                    const int32_t tbank = spv.tex_cb_bank;
                    const uint32_t tword = spv.tex_cb_word;
                    const int32_t tldg = spv.tex_ldg_off;
                    const uint32_t ldc_idx = spv.ldc_idx_count;
                    const uint32_t ldg_multi = spv.ldg_multi_ptr;
                    compiled_spirv[key] = std::move(spv);
                    Log("[shader] CompileMaxwellToSpirv OK pid=%llu %s @0x%llx key=0x%llx compile_us=%lld (%zu words, tex=%u texb=%u tex_src=(cb=%d[%u],ldg=%d) ldg=%d(slots=%u:[%d,%d,%d,%d]) ldg_max=%u banks=0x%x maxcb=%u ald=0x%x ast=0x%x ipa=0x%x ldc_idx=%u ldg_multi=%u)\n",
                        static_cast<unsigned long long>(pid), tag,
                        static_cast<unsigned long long>(shader_va),
                        static_cast<unsigned long long>(ckey), cmp_us, wc, utex ? 1U : 0U, utexb ? 1U : 0U,
                        tbank, tword, tldg, ldg_off,
                        compiled_spirv[key].ldg_slot_count,
                        compiled_spirv[key].ldg_cb0_ptr_offs[0], compiled_spirv[key].ldg_cb0_ptr_offs[1],
                        compiled_spirv[key].ldg_cb0_ptr_offs[2], compiled_spirv[key].ldg_cb0_ptr_offs[3],
                        ldg_max, banks, maxcb, ald, ast, ipa, ldc_idx, ldg_multi);
                    if (pid != 999ULL && dumped_sys_shaders < 2U) {
                        dumped_sys_shaders++;
                        std::string line;
                        for (size_t i = 0; i < lowered.instructions.size(); i++) {
                            char buf[24];
                            std::snprintf(buf, sizeof(buf), " %016llx",
                                          static_cast<unsigned long long>(lowered.instructions[i]));
                            line += buf;
                            if ((i % 8U) == 7U || i + 1U == lowered.instructions.size()) {
                                Log("[shader-hex] pid=%llu %s +%03zu:%s\n",
                                    static_cast<unsigned long long>(pid), tag, (i / 8U) * 8U, line.c_str());
                                line.clear();
                            }
                        }
                    }
                } else {
                    spirv_cache.StoreMiss(ckey);
                    DumpUnknownWindows(pid, tag, shader_va, lowered.instructions, spv_err);
                    Log("[shader] CompileMaxwellToSpirv SKIP pid=%llu %s @0x%llx key=0x%llx compile_us=%lld: %s\n",
                        static_cast<unsigned long long>(pid), tag,
                        static_cast<unsigned long long>(shader_va),
                        static_cast<unsigned long long>(ckey), cmp_us, spv_err.c_str());
                }
                }
            }
        } else {
            shaders_lowered_err++;
            Log("[shader] LowerToMaxwell ERR pid=%llu %s @0x%llx (%zu sass): '%.*s' at off=%u\n",
                static_cast<unsigned long long>(pid), tag,
                static_cast<unsigned long long>(shader_va), insns.size(),
                static_cast<int>(lowered.error.size()), lowered.error.data(),
                lowered.error_offset);
        }
    }

    void BeginInlineUploadLocked(ChannelPuller& ch, ChannelPuller::InlineUploadState& up,
                                 const uint32_t* regs_base, uint32_t exec_val, const char* tag) {
        const uint32_t line_len = regs_base[0x60U];
        const uint32_t line_cnt = regs_base[0x61U] ? regs_base[0x61U] : 1U;
        const uint64_t dst_va = (static_cast<uint64_t>(regs_base[0x62U] & 0xFFU) << 32) | regs_base[0x63U];
        const uint32_t pitch_out = regs_base[0x64U] ? regs_base[0x64U] : line_len;
        const uint64_t total64 = static_cast<uint64_t>(line_len) * line_cnt;
        up.dst_va = dst_va;
        up.line_length_in = line_len;
        up.line_count = line_cnt;
        up.pitch_out = pitch_out;
        up.write_offset = 0U;
        up.total_bytes = (total64 <= 16ULL * 1024ULL * 1024ULL) ? static_cast<uint32_t>(total64) : 0U;
        up.is_linear = (exec_val & 1U) != 0U;
        up.active = (dst_va != 0ULL && line_len > 0U && up.total_bytes > 0U);
        ch.i2m_launches++;
        if (i2m_launch_logs < 12U) {
            i2m_launch_logs++;
            Log("[%s] pid=%llu fd=%u linear=%u dst=0x%llx len=%u lines=%u pitch=%u\n",
                tag, static_cast<unsigned long long>(ch.pid), ch.fd,
                up.is_linear ? 1U : 0U, static_cast<unsigned long long>(dst_va),
                line_len, line_cnt, pitch_out);
        }
    }

    void PushInlineUploadWordLocked(ChannelPuller& ch, ChannelPuller::InlineUploadState& up, uint32_t word) {
        if (!up.active || up.write_offset >= up.total_bytes || up.line_length_in == 0U) {
            return;
        }
        const uint32_t rem = std::min<uint32_t>(4U, up.total_bytes - up.write_offset);
        uint8_t bytes[4]{
            static_cast<uint8_t>(word & 0xFFU),
            static_cast<uint8_t>((word >> 8) & 0xFFU),
            static_cast<uint8_t>((word >> 16) & 0xFFU),
            static_cast<uint8_t>((word >> 24) & 0xFFU),
        };
        GpuMemorySpace& mem = pid_gpu_mem[ch.pid];
        const uint32_t line0 = up.write_offset / up.line_length_in;
        const uint32_t col0 = up.write_offset % up.line_length_in;
        if (col0 + rem <= up.line_length_in) {
            const uint64_t addr = up.dst_va + static_cast<uint64_t>(line0) * up.pitch_out + col0;
            mem.WriteBytes(addr, bytes, rem);
        } else {
            for (uint32_t k = 0; k < rem; k++) {
                const uint32_t pos = up.write_offset + k;
                const uint32_t line = pos / up.line_length_in;
                const uint32_t col = pos % up.line_length_in;
                const uint64_t addr = up.dst_va + static_cast<uint64_t>(line) * up.pitch_out + col;
                mem.WriteBytes(addr, &bytes[k], 1U);
            }
        }
        up.write_offset += rem;
    }

    void ExecI2mMethodLocked(ChannelPuller& ch, uint32_t method, uint32_t val) {
        if (method < ch.i2m_regs.size()) {
            ch.i2m_regs[method] = val;
        }
        if (method == 0x006CU) {
            BeginInlineUploadLocked(ch, ch.i2m_upload, ch.i2m_regs.data(), val, "i2m");
        } else if (method == 0x006DU) {
            PushInlineUploadWordLocked(ch, ch.i2m_upload, val);
        }
    }

    void Exec3DRegWriteLocked(ChannelPuller& ch, uint32_t method, uint32_t raw_val) {
        if (method == 0x0049U) {
            ch.shadow_ram_control = raw_val & 3U;
            if (method < ch.regs.size()) ch.regs[method] = raw_val;
            return;
        }

        uint32_t val = raw_val;
        if (ch.shadow_ram_control == 1U || ch.shadow_ram_control == 2U) {
            if (method < ch.shadow_regs.size()) ch.shadow_regs[method] = raw_val;
        } else if (ch.shadow_ram_control == 3U) {
            if (method < ch.shadow_regs.size()) val = ch.shadow_regs[method];
        }

        if (method < ch.regs.size()) {
            ch.regs[method] = val;
        }

        // LoadMME (byte offset 0x0114 -> methods 0x0045..0x0048)
        if (method == 0x0045U) {
            const uint64_t off = static_cast<uint64_t>(val) * 3ULL;
            ch.mme_write_offset = (off < ch.mme_code.size())
                                      ? static_cast<uint32_t>(off)
                                      : static_cast<uint32_t>(ch.mme_code.size());
            return;
        }
        if (method == 0x0046U) {
            if (ch.mme_write_offset < ch.mme_code.size()) {
                ch.mme_code[ch.mme_write_offset++] = val;
            }
            ch.mme_words_uploaded++;
            return;
        }
        if (method == 0x0047U) {
            ch.mme_start_ptr = val;
            return;
        }
        if (method == 0x0048U) {
            if (ch.mme_start_ptr < ch.mme_positions.size()) {
                ch.mme_positions[ch.mme_start_ptr++] = val;
            }
            ch.mme_macros_bound++;
            return;
        }
        if (method == 0x006CU) {
            BeginInlineUploadLocked(ch, ch.threed_upload, ch.regs.data(), val, "3d-i2m");
            return;
        }
        if (method == 0x006DU) {
            PushInlineUploadWordLocked(ch, ch.threed_upload, val);
            return;
        }
        if (method >= 0x08E4U && method <= 0x08F3U) {
            const uint64_t cb_va = (static_cast<uint64_t>(ch.regs[0x08E1U] & 0xFFU) << 32) | ch.regs[0x08E2U];
            const uint32_t cb_off = ch.regs[0x08E3U];
            if (cb_va != 0ULL) {
                pid_gpu_mem[ch.pid].WriteBytes(cb_va + cb_off, reinterpret_cast<const uint8_t*>(&val), 4U);
                ch.regs[0x08E3U] = cb_off + 4U;
            }
            return;
        }
        if (method >= 0x0900U && method < 0x0930U && ((method - 0x0900U) & 7U) == 4U) {
            const size_t stg = (method - 0x0900U) >> 3;
            const size_t slot = (val >> 4) & 0x1FU;
            if (stg < ch.stage_cb.size() && slot < ch.stage_cb[stg].size() && (val & 1U) != 0U) {
                ch.stage_cb[stg][slot] = (static_cast<uint64_t>(ch.regs[0x08E1U] & 0xFFU) << 32) | ch.regs[0x08E2U];
            }
            return;
        }
        if (method == 0x08C4U) {
            // falcon[4] / FECS firmware call 4: hardware sets shadow_scratch[0] = 1
            ch.regs[0x0D00U] = 1U;
            return;
        }
        if (method == 0x06C3U && ((val & 3U) == 0U || (val & 3U) == 2U)) {
            ch.sem_releases++;
            return;
        }
        // ClearSurface (byte 0x19D0 -> method 0x0674)
        if (method == 0x0674U) {
            if ((val & 0x3CU) != 0U) {
                auto safe_c = [&](uint32_t raw) {
                    float f = std::bit_cast<float>(raw);
                    return std::isfinite(f) ? std::clamp(f, 0.0f, 1.0f) : 0.0f;
                };
                float r = safe_c(ch.regs[0x0360U]);
                float g = safe_c(ch.regs[0x0361U]);
                float b = safe_c(ch.regs[0x0362U]);
                float a = safe_c(ch.regs[0x0363U]);
                ch.clears++;
                const uint64_t rt0_va = (static_cast<uint64_t>(ch.regs[0x0200U] & 0xFFU) << 32) | ch.regs[0x0201U];
                const uint32_t rt0_w = ch.regs[0x0202U];
                const uint32_t rt0_h = ch.regs[0x0203U];
                const bool offscreen_rt = (rt0_w > 0U && rt0_h > 0U && (rt0_w < 640U || rt0_h < 360U));
                if (sys_clear_logs < 8U || logged_clear_pids.insert(ch.pid).second) {
                    sys_clear_logs++;
                    Log("[clear3d] pid=%llu fd=%u rt0=0x%llx (%ux%u) offscreen=%d rgba=(%.2f,%.2f,%.2f,%.2f)\n",
                        static_cast<unsigned long long>(ch.pid), ch.fd,
                        static_cast<unsigned long long>(rt0_va), rt0_w, rt0_h,
                        offscreen_rt ? 1 : 0, r, g, b, a);
                }
                if (vk && vk->pipeline_ready && !offscreen_rt) {
                    BeginLayerClearLocked(ch.pid, r, g, b, a);
                }
                char buf[160];
                std::snprintf(buf, sizeof(buf),
                              "Clear3D pid=%llu fd=%u rgba=(%.2f,%.2f,%.2f,%.2f)",
                              static_cast<unsigned long long>(ch.pid), ch.fd, r, g, b, a);
                PushEventLocked(buf);
            }
            return;
        }
        // Draw::vertex_begin_gl (0x0586), vertex_end_gl (0x0585) or IndexBuffer::count > 0 (0x05F8)
        if (method == 0x0586U) {
            const uint32_t inst_mode = (val >> 26) & 3U;
            if (inst_mode == 0U) {
                ch.current_instance_id = 0U;
            } else if (inst_mode == 1U) {
                ch.current_instance_id++;
            }
            ch.drew_indexed_in_begin = false;
            return;
        }
        if (method == 0x0585U) {
            if (!ch.drew_indexed_in_begin) ExecuteDrawLocked(ch, false);
            ch.drew_indexed_in_begin = false;
            return;
        }
        if (method == 0x05F8U && val > 0U) {
            ch.drew_indexed_in_begin = true;
            ExecuteDrawLocked(ch, true);
            return;
        }
    }

    static VkComponentSwizzle TicSwizzleToVk(uint32_t s) {
        switch (s) {
        case 0U: return VK_COMPONENT_SWIZZLE_ZERO;
        case 2U: return VK_COMPONENT_SWIZZLE_R;
        case 3U: return VK_COMPONENT_SWIZZLE_G;
        case 4U: return VK_COMPONENT_SWIZZLE_B;
        case 5U: return VK_COMPONENT_SWIZZLE_A;
        case 6U:
        case 7U: return VK_COMPONENT_SWIZZLE_ONE;
        default: return VK_COMPONENT_SWIZZLE_IDENTITY;
        }
    }

    static VkFormat AstcDimsToVkFormat(uint32_t bw, uint32_t bh, bool srgb) {
        if (bw == 4U && bh == 4U) return srgb ? VK_FORMAT_ASTC_4x4_SRGB_BLOCK : VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
        if (bw == 5U && bh == 4U) return srgb ? VK_FORMAT_ASTC_5x4_SRGB_BLOCK : VK_FORMAT_ASTC_5x4_UNORM_BLOCK;
        if (bw == 5U && bh == 5U) return srgb ? VK_FORMAT_ASTC_5x5_SRGB_BLOCK : VK_FORMAT_ASTC_5x5_UNORM_BLOCK;
        if (bw == 6U && bh == 5U) return srgb ? VK_FORMAT_ASTC_6x5_SRGB_BLOCK : VK_FORMAT_ASTC_6x5_UNORM_BLOCK;
        if (bw == 6U && bh == 6U) return srgb ? VK_FORMAT_ASTC_6x6_SRGB_BLOCK : VK_FORMAT_ASTC_6x6_UNORM_BLOCK;
        if (bw == 8U && bh == 5U) return srgb ? VK_FORMAT_ASTC_8x5_SRGB_BLOCK : VK_FORMAT_ASTC_8x5_UNORM_BLOCK;
        if (bw == 8U && bh == 6U) return srgb ? VK_FORMAT_ASTC_8x6_SRGB_BLOCK : VK_FORMAT_ASTC_8x6_UNORM_BLOCK;
        if (bw == 8U && bh == 8U) return srgb ? VK_FORMAT_ASTC_8x8_SRGB_BLOCK : VK_FORMAT_ASTC_8x8_UNORM_BLOCK;
        if (bw == 10U && bh == 5U) return srgb ? VK_FORMAT_ASTC_10x5_SRGB_BLOCK : VK_FORMAT_ASTC_10x5_UNORM_BLOCK;
        if (bw == 10U && bh == 6U) return srgb ? VK_FORMAT_ASTC_10x6_SRGB_BLOCK : VK_FORMAT_ASTC_10x6_UNORM_BLOCK;
        if (bw == 10U && bh == 8U) return srgb ? VK_FORMAT_ASTC_10x8_SRGB_BLOCK : VK_FORMAT_ASTC_10x8_UNORM_BLOCK;
        if (bw == 10U && bh == 10U) return srgb ? VK_FORMAT_ASTC_10x10_SRGB_BLOCK : VK_FORMAT_ASTC_10x10_UNORM_BLOCK;
        if (bw == 12U && bh == 10U) return srgb ? VK_FORMAT_ASTC_12x10_SRGB_BLOCK : VK_FORMAT_ASTC_12x10_UNORM_BLOCK;
        if (bw == 12U && bh == 12U) return srgb ? VK_FORMAT_ASTC_12x12_SRGB_BLOCK : VK_FORMAT_ASTC_12x12_UNORM_BLOCK;
        return VK_FORMAT_UNDEFINED;
    }

    static float HalfToFloat(uint16_t h) {
        const uint32_t sign = static_cast<uint32_t>(h & 0x8000U) << 16;
        const uint32_t exp = (h >> 10) & 0x1FU;
        const uint32_t mant = h & 0x3FFU;
        if (exp == 0U) {
            if (mant == 0U) return std::bit_cast<float>(sign);
            float f = static_cast<float>(mant) / 1024.0f * (1.0f / 16384.0f);
            return sign ? -f : f;
        }
        if (exp == 31U) {
            return std::bit_cast<float>(sign | 0x7F800000U | (mant << 13));
        }
        return std::bit_cast<float>(sign | ((exp + 112U) << 23) | (mant << 13));
    }

    static void DecodeMaxwellAttrib(const GpuMemorySpace& mem, const ChannelPuller& ch,
                                    uint32_t attr_reg, uint32_t vert_idx,
                                    float out[4], const float def[4]) {
        for (int c = 0; c < 4; c++) out[c] = def[c];
        const uint32_t stream = attr_reg & 0x1FU;
        const bool is_const = ((attr_reg >> 6) & 1U) != 0U;
        const uint32_t off = (attr_reg >> 7) & 0x3FFFU;
        const uint32_t sz = (attr_reg >> 21) & 0x3FU;
        const uint32_t type = (attr_reg >> 27) & 7U;
        const bool bgra = ((attr_reg >> 31) & 1U) != 0U;
        const uint32_t s_stride = ch.regs[0x0700U + stream * 4U] & 0xFFFU;
        const uint64_t s_va = (static_cast<uint64_t>(ch.regs[0x0701U + stream * 4U] & 0xFFU) << 32) |
                              ch.regs[0x0702U + stream * 4U];
        if (is_const || s_va == 0ULL || sz == 0U) return;
        const uint64_t addr = s_va + static_cast<uint64_t>(vert_idx) * s_stride + off;
        uint8_t raw[16]{};
        if (!mem.HasPage(addr) || !mem.ReadBytes(addr, raw, sizeof(raw))) return;

        auto rd_u16 = [&](size_t b) { return static_cast<uint16_t>(raw[b] | (raw[b + 1] << 8)); };
        auto rd_u32 = [&](size_t b) {
            return static_cast<uint32_t>(raw[b]) | (static_cast<uint32_t>(raw[b + 1]) << 8) |
                   (static_cast<uint32_t>(raw[b + 2]) << 16) | (static_cast<uint32_t>(raw[b + 3]) << 24);
        };
        auto conv32 = [&](uint32_t v) -> float {
            if (type == 3U) return static_cast<float>(static_cast<int32_t>(v));
            if (type == 4U) return static_cast<float>(v);
            return std::bit_cast<float>(v);
        };
        auto conv16 = [&](uint16_t v) -> float {
            if (type == 1U) return std::max(-1.0f, static_cast<float>(static_cast<int16_t>(v)) / 32767.0f);
            if (type == 2U) return static_cast<float>(v) / 65535.0f;
            if (type == 3U) return static_cast<float>(static_cast<int16_t>(v));
            if (type == 4U || type == 5U) return static_cast<float>(v);
            return HalfToFloat(v);
        };
        auto conv8 = [&](uint8_t v) -> float {
            if (type == 1U) return std::max(-1.0f, static_cast<float>(static_cast<int8_t>(v)) / 127.0f);
            if (type == 3U) return static_cast<float>(static_cast<int8_t>(v));
            if (type == 4U || type == 5U) return static_cast<float>(v);
            return static_cast<float>(v) / 255.0f;
        };

        switch (sz) {
        case 0x01U: for (int c = 0; c < 4; c++) out[c] = conv32(rd_u32(c * 4)); break;
        case 0x02U: for (int c = 0; c < 3; c++) out[c] = conv32(rd_u32(c * 4)); break;
        case 0x04U: for (int c = 0; c < 2; c++) out[c] = conv32(rd_u32(c * 4)); break;
        case 0x12U: out[0] = conv32(rd_u32(0)); break;
        case 0x03U: for (int c = 0; c < 4; c++) out[c] = conv16(rd_u16(c * 2)); break;
        case 0x0FU: for (int c = 0; c < 2; c++) out[c] = conv16(rd_u16(c * 2)); break;
        case 0x1BU: out[0] = conv16(rd_u16(0)); break;
        case 0x0AU:
        case 0x33U:
            for (int c = 0; c < 4; c++) out[c] = conv8(raw[c]);
            if (bgra) std::swap(out[0], out[2]);
            break;
        default: break;
        }
    }

    void ExecuteDrawLocked(ChannelPuller& ch, bool indexed) {
        ch.threed_draws++;
        const uint64_t prog_base =
            (static_cast<uint64_t>(ch.regs[0x0582U]) << 32) | ch.regs[0x0583U];
        auto resolve_stage_va = [&](size_t stage) -> uint64_t {
            const uint32_t base = static_cast<uint32_t>(0x0800U + stage * 0x10U);
            const bool enabled = (stage == 1) || ((ch.regs[base] & 1U) != 0U);
            if (!enabled) return 0ULL;
            uint64_t va = (static_cast<uint64_t>(ch.regs[base + 5U] & 0xFFU) << 32) |
                          ch.regs[base + 6U];
            if (va == 0ULL && prog_base != 0ULL) {
                va = prog_base + ch.regs[base + 1U];
            }
            return va;
        };
        for (size_t stage = 0; stage < 6; stage++) {
            TryLowerAmpereShaderLocked(ch.pid, resolve_stage_va(stage), false, stage == 5);
        }

        const uint32_t rt0_w = ch.regs[0x0202U];
        const uint32_t rt0_h = ch.regs[0x0203U];
        const bool scale_rt0 = (rt0_w >= 640U && rt0_h >= 360U && (rt0_w > kFbWidth || rt0_h > kFbHeight));
        auto scale_x = [&](uint32_t x, bool is_size) -> uint32_t {
            if (!scale_rt0) return x;
            uint32_t v = static_cast<uint32_t>((static_cast<uint64_t>(x) * kFbWidth + (is_size ? rt0_w / 2ULL : 0ULL)) / rt0_w);
            return (is_size && x > 0U && v == 0U) ? 1U : v;
        };
        auto scale_y = [&](uint32_t y, bool is_size) -> uint32_t {
            if (!scale_rt0) return y;
            uint32_t v = static_cast<uint32_t>((static_cast<uint64_t>(y) * kFbHeight + (is_size ? rt0_h / 2ULL : 0ULL)) / rt0_h);
            return (is_size && y > 0U && v == 0U) ? 1U : v;
        };

        uint32_t vp_x = scale_x(ch.regs[0x0300U] & 0xFFFFU, false);
        uint32_t vp_w = scale_x((ch.regs[0x0300U] >> 16) & 0xFFFFU, true);
        uint32_t vp_y = scale_y(ch.regs[0x0301U] & 0xFFFFU, false);
        uint32_t vp_h = scale_y((ch.regs[0x0301U] >> 16) & 0xFFFFU, true);
        if (vp_w == 0 || vp_w > kFbWidth) {
            vp_x = 0;
            vp_w = kFbWidth;
        }
        if (vp_h == 0 || vp_h > kFbHeight) {
            vp_y = 0;
            vp_h = kFbHeight;
        }

        uint32_t sci_x = vp_x, sci_y = vp_y, sci_w = vp_w, sci_h = vp_h;
        if ((ch.regs[0x0380U] & 1U) != 0U) {
            const uint32_t sx0 = ch.regs[0x0381U] & 0xFFFFU;
            const uint32_t sx1 = (ch.regs[0x0381U] >> 16) & 0xFFFFU;
            const uint32_t sy0 = ch.regs[0x0382U] & 0xFFFFU;
            const uint32_t sy1 = (ch.regs[0x0382U] >> 16) & 0xFFFFU;
            if (sx1 > sx0 && sy1 > sy0) {
                sci_x = std::min(scale_x(sx0, false), kFbWidth - 1U);
                sci_y = std::min(scale_y(sy0, false), kFbHeight - 1U);
                sci_w = std::clamp(scale_x(sx1 - sx0, true), 1U, kFbWidth - sci_x);
                sci_h = std::clamp(scale_y(sy1 - sy0, true), 1U, kFbHeight - sci_y);
            }
        }

        const bool blend_enable = (ch.regs[0x04D8U] & 1U) != 0U || (ch.regs[0x04CF] & 1U) != 0U;

        auto pick_cb = [&](size_t slot) -> uint64_t {
            if (slot < 18U) {
                if (ch.stage_cb[1][slot]) return ch.stage_cb[1][slot];
                if (ch.stage_cb[4][slot]) return ch.stage_cb[4][slot];
                if (ch.stage_cb[5][slot]) return ch.stage_cb[5][slot];
                if (ch.stage_cb[0][slot]) return ch.stage_cb[0][slot];
            }
            return 0ULL;
        };

        bool rendered_compiled = false;
        const uint64_t vs_va = resolve_stage_va(1);
        const uint64_t fs_va = resolve_stage_va(5);
        const uint64_t vs_key = ShaderCacheKey(ch.pid, vs_va, 0ULL);
        const uint64_t fs_key = ShaderCacheKey(ch.pid, fs_va, 1ULL);
        auto vs_it = compiled_spirv.find(vs_key);
        auto fs_it = compiled_spirv.find(fs_key);
        const uint32_t stride = ch.regs[0x0700U] & 0xFFFU;
        const uint64_t vb_va = (static_cast<uint64_t>(ch.regs[0x0701U] & 0xFFU) << 32) | ch.regs[0x0702U];
        const uint64_t ib_va = (static_cast<uint64_t>(ch.regs[0x05F2U] & 0xFFU) << 32) | ch.regs[0x05F3U];
        const uint32_t raw_icnt = ch.regs[0x05F8U];
        uint32_t vcnt = ch.regs[0x035EU];
        uint32_t icnt = 0;
        std::vector<uint32_t> indices;

        uint64_t cb0_va = ch.stage_cb[0][0]
            ? ch.stage_cb[0][0]
            : (pick_cb(0)
                ? pick_cb(0)
                : ((static_cast<uint64_t>(ch.regs[0x08E1U] & 0xFFU) << 32) | ch.regs[0x08E2U]));
        uint64_t ldg_va = 0ULL;
        uint64_t fs_ldg_va = 0ULL;
        uint64_t tic_va_dbg = 0ULL;
        uint32_t tex_handle = 0U;
        bool tex_uploaded = false;
        uint32_t tex_uw = 0U, tex_uh = 0U;
        const uint32_t a0_reg = ch.regs[0x0458U];
        const uint32_t a1_reg = ch.regs[0x0459U];
        const uint32_t a2_reg = ch.regs[0x045AU];
        float v0_sample[4]{}, v0_col[4]{}, v0_uv[4]{};
        float vs_cb4_sample[8]{}, fs_cb7_sample[8]{};
        float vs_cb4_r23[8]{}, vs_ldg_sample[8]{};
        int64_t fb_nonblack = -1;
        uint64_t pso_key = vs_key ^ (fs_key * 0x9E3779B97F4A7C15ULL);
        auto mem_it = pid_gpu_mem.find(ch.pid);
        const bool has_vb = (vb_va != 0ULL && mem_it != pid_gpu_mem.end() && mem_it->second.HasPage(vb_va));
        const bool has_ib = (ib_va != 0ULL && mem_it != pid_gpu_mem.end() && mem_it->second.HasPage(ib_va));
        if (vk && vk->pipeline_ready &&
            vs_it != compiled_spirv.end() && fs_it != compiled_spirv.end() &&
            stride >= 8U && has_vb) {
            if (indexed) {
                const uint32_t fmt = ch.regs[0x05F6U];
                const uint32_t first = ch.regs[0x05F7U];
                if (raw_icnt >= 3U && has_ib) {
                    icnt = std::min<uint32_t>(raw_icnt, static_cast<uint32_t>(VulkanRenderer::kMaxCompiledIndices));
                    indices.resize(icnt);
                    const uint32_t ib_sz = (fmt == 0U) ? 1U : (fmt == 1U) ? 2U : 4U;
                    uint32_t max_v = 0;
                    for (uint32_t i = 0; i < icnt; i++) {
                        uint8_t raw_b[4]{};
                        mem_it->second.ReadBytes(ib_va + static_cast<uint64_t>(first + i) * ib_sz, raw_b, ib_sz);
                        uint32_t iv = (ib_sz == 1U) ? raw_b[0]
                                    : (ib_sz == 2U) ? static_cast<uint32_t>(raw_b[0] | (raw_b[1] << 8))
                                                    : (static_cast<uint32_t>(raw_b[0]) |
                                                       (static_cast<uint32_t>(raw_b[1]) << 8) |
                                                       (static_cast<uint32_t>(raw_b[2]) << 16) |
                                                       (static_cast<uint32_t>(raw_b[3]) << 24));
                        indices[i] = iv;
                        if (iv > max_v) max_v = iv;
                    }
                    vcnt = max_v + 1U;
                }
            }

            if (vcnt >= 3U && (!indexed || icnt >= 3U)) {
                std::vector<float> vs_cb_all(VulkanRenderer::kCbTotalFloats, 0.0f);
                std::vector<float> fs_cb_all(VulkanRenderer::kCbTotalFloats, 0.0f);
                const size_t vs_ldg_slots = std::min<size_t>(
                    vs_it->second.ldg_slot_count, VulkanRenderer::kLdgSlots);
                const size_t fs_ldg_slots = std::min<size_t>(
                    fs_it->second.ldg_slot_count, VulkanRenderer::kLdgSlots);
                if (vs_ldg_scratch.size() != VulkanRenderer::kLdgFloats) {
                    vs_ldg_scratch.assign(VulkanRenderer::kLdgFloats, 0.0f);
                } else if (vs_ldg_slots > 0U) {
                    std::fill_n(vs_ldg_scratch.data(), vs_ldg_slots * VulkanRenderer::kLdgSlotWords, 0.0f);
                }
                if (fs_ldg_scratch.size() != VulkanRenderer::kLdgFloats) {
                    fs_ldg_scratch.assign(VulkanRenderer::kLdgFloats, 0.0f);
                } else if (fs_ldg_slots > 0U) {
                    std::fill_n(fs_ldg_scratch.data(), fs_ldg_slots * VulkanRenderer::kLdgSlotWords, 0.0f);
                }

                for (size_t b = 0; b < VulkanRenderer::kCbBanks; b++) {
                    uint64_t vs_b_va = ch.stage_cb[0][b];
                    if (!vs_b_va) vs_b_va = ch.stage_cb[1][b];
                    if (!vs_b_va && b == 0U) vs_b_va = cb0_va;
                    if (vs_b_va != 0ULL && mem_it->second.HasPage(vs_b_va)) {
                        mem_it->second.ReadBytes(
                            vs_b_va,
                            reinterpret_cast<uint8_t*>(&vs_cb_all[b * VulkanRenderer::kCbBankFloats]),
                            VulkanRenderer::kCbBankBytes);
                    }

                    uint64_t fs_b_va = ch.stage_cb[4][b];
                    if (!fs_b_va && b <= 1U && ch.stage_cb[0][b] == 0ULL && ch.stage_cb[1][b] != 0ULL) {
                        fs_b_va = ch.stage_cb[1][b];
                    }
                    if (!fs_b_va && b == 0U) fs_b_va = cb0_va;
                    if (fs_b_va != 0ULL && mem_it->second.HasPage(fs_b_va)) {
                        mem_it->second.ReadBytes(
                            fs_b_va,
                            reinterpret_cast<uint8_t*>(&fs_cb_all[b * VulkanRenderer::kCbBankFloats]),
                            VulkanRenderer::kCbBankBytes);
                    }
                }

                for (size_t s = 0; s < vs_ldg_slots; s++) {
                    const int32_t cb0_off = vs_it->second.ldg_cb0_ptr_offs[s];
                    if (cb0_off < 0 || cb0_va == 0ULL) continue;
                    const uint64_t ptr_va = cb0_va + static_cast<uint64_t>(cb0_off);
                    if (mem_it->second.HasPage(ptr_va)) {
                        uint64_t slot_va = 0ULL;
                        mem_it->second.ReadBytes(ptr_va, reinterpret_cast<uint8_t*>(&slot_va), sizeof(slot_va));
                        if (s == 0U) ldg_va = slot_va;
                        if (slot_va != 0ULL && mem_it->second.HasPage(slot_va)) {
                            mem_it->second.ReadBytes(
                                slot_va,
                                reinterpret_cast<uint8_t*>(&vs_ldg_scratch[s * VulkanRenderer::kLdgSlotWords]),
                                VulkanRenderer::kLdgSlotBytes);
                        }
                    }
                }

                const uint64_t fs_cb0_va = ch.stage_cb[4][0] ? ch.stage_cb[4][0] : cb0_va;
                for (size_t s = 0; s < fs_ldg_slots; s++) {
                    const int32_t cb0_off = fs_it->second.ldg_cb0_ptr_offs[s];
                    if (cb0_off < 0 || fs_cb0_va == 0ULL) continue;
                    const uint64_t ptr_va = fs_cb0_va + static_cast<uint64_t>(cb0_off);
                    if (mem_it->second.HasPage(ptr_va)) {
                        uint64_t slot_va = 0ULL;
                        mem_it->second.ReadBytes(ptr_va, reinterpret_cast<uint8_t*>(&slot_va), sizeof(slot_va));
                        if (s == 0U) fs_ldg_va = slot_va;
                        if (slot_va != 0ULL && mem_it->second.HasPage(slot_va)) {
                            mem_it->second.ReadBytes(
                                slot_va,
                                reinterpret_cast<uint8_t*>(&fs_ldg_scratch[s * VulkanRenderer::kLdgSlotWords]),
                                VulkanRenderer::kLdgSlotBytes);
                        }
                    }
                }

                for (int c = 0; c < 8; c++) {
                    vs_cb4_sample[c] = vs_cb_all[4U * VulkanRenderer::kCbBankFloats + c];
                    vs_cb4_r23[c] = vs_cb_all[4U * VulkanRenderer::kCbBankFloats + 8U + c];
                    fs_cb7_sample[c] = fs_cb_all[7U * VulkanRenderer::kCbBankFloats + c];
                    vs_ldg_sample[c] = vs_ldg_scratch[c];
                }

                if (fs_it->second.uses_texture) {
                    const uint64_t tic_va = (static_cast<uint64_t>(ch.regs[0x055DU] & 0xFFU) << 32) |
                                            ch.regs[0x055EU];
                    tic_va_dbg = tic_va;
                    if (tic_va != 0ULL && mem_it->second.HasPage(tic_va)) {
                        if (fs_it->second.tex_ldg_off >= 0 && fs_ldg_va != 0ULL &&
                            mem_it->second.HasPage(fs_ldg_va + static_cast<uint64_t>(fs_it->second.tex_ldg_off))) {
                            tex_handle = mem_it->second.ReadU32(
                                fs_ldg_va + static_cast<uint64_t>(fs_it->second.tex_ldg_off));
                        } else if (fs_it->second.tex_cb_bank >= 0 && fs_it->second.tex_cb_bank < 18) {
                            const uint64_t cb_tex_va = ch.stage_cb[4][fs_it->second.tex_cb_bank];
                            if (cb_tex_va != 0ULL && mem_it->second.HasPage(cb_tex_va)) {
                                tex_handle = mem_it->second.ReadU32(
                                    cb_tex_va + static_cast<uint64_t>(fs_it->second.tex_cb_word) * 4ULL);
                            }
                        } else {
                            const uint32_t bslot = (ch.regs[0x0982U] & 0x1FU) ? (ch.regs[0x0982U] & 0x1FU) : 2U;
                            const uint64_t cb_tex_va = ch.stage_cb[4][bslot] ? ch.stage_cb[4][bslot] : pick_cb(2);
                            if (cb_tex_va != 0ULL && mem_it->second.HasPage(cb_tex_va)) {
                                tex_handle = mem_it->second.ReadU32(
                                    cb_tex_va + static_cast<uint64_t>(fs_it->second.tex_cb_word) * 4ULL);
                            }
                        }
                        const uint32_t tic_id = tex_handle & 0xFFFFFU;
                        uint32_t tic_words[8]{};
                        if (mem_it->second.ReadBytes(tic_va + static_cast<uint64_t>(tic_id) * 32ULL,
                                                     reinterpret_cast<uint8_t*>(tic_words), sizeof(tic_words))) {
                            const bool native_tiling = (ch.pid != 999ULL);
                            nx2::tex::DecodedTexture dtex;
                            if (nx2::tex::DecodeTicTexture(mem_it->second, tic_words, dtex, native_tiling)) {
                                if (dtex.astc_bw > 0U) {
                                    const VkFormat vfmt = AstcDimsToVkFormat(dtex.astc_bw, dtex.astc_bh, dtex.srgb);
                                    if (vk->astc_ldr_supported && vfmt != VK_FORMAT_UNDEFINED) {
                                        const VkComponentMapping swz{
                                            TicSwizzleToVk(dtex.x_swz),
                                            TicSwizzleToVk(dtex.y_swz),
                                            TicSwizzleToVk(dtex.z_swz),
                                            TicSwizzleToVk(dtex.w_swz),
                                        };
                                        tex_uploaded = vk->UploadTextureEx(
                                            dtex.hash, dtex.width, dtex.height, vfmt,
                                            dtex.data.data(), dtex.data.size(), swz);
                                    }
                                } else {
                                    tex_uploaded = vk->UploadTextureRGBA8(
                                        dtex.hash, dtex.width, dtex.height, dtex.data.data());
                                }
                                if (tex_uploaded) {
                                    tex_uw = dtex.width;
                                    tex_uh = dtex.height;
                                    if (ch.pid != 999ULL &&
                                        logged_tex_ok_ids.size() < 16U && logged_tex_ok_ids.insert(tic_id).second) {
                                        const auto td = nx2::tex::TicDesc::Parse(tic_words);
                                        size_t nz = 0, nz5a = 0;
                                        for (uint8_t b : dtex.data) {
                                            if (b != 0U) nz++;
                                            if (b != 0U && b != 0x5AU) nz5a++;
                                        }
                                        std::string hex16;
                                        const size_t nhex = std::min<size_t>(16U, dtex.data.size());
                                        for (size_t hi = 0; hi < nhex; hi++) {
                                            char hb[4];
                                            std::snprintf(hb, sizeof(hb), "%s%02x", hi ? " " : "", dtex.data[hi]);
                                            hex16 += hb;
                                        }
                                        Log("[tex-ok] pid=%llu pso=0x%llx tex_h=0x%x(tic_id=0x%x) fmt=0x%x astc=%ux%u "
                                            "srgb=%u hv=%u %ux%u addr=0x%llx bh=%u swz=(%u,%u,%u,%u) "
                                            "nz=%zu/%zu(non5a=%zu) first16=[%s]\n",
                                            static_cast<unsigned long long>(ch.pid),
                                            static_cast<unsigned long long>(pso_key),
                                            tex_handle, tic_id, td.format, dtex.astc_bw, dtex.astc_bh,
                                            dtex.srgb ? 1U : 0U, td.header_version, dtex.width, dtex.height,
                                            static_cast<unsigned long long>(td.address), td.block_height_log2,
                                            td.x_swz, td.y_swz, td.z_swz, td.w_swz,
                                            nz, dtex.data.size(), nz5a, hex16.c_str());
                                        if (tic_id == 0x2b5U && !dtex.data.empty()) {
                                            std::ofstream df("/tmp/nxboot/tex_2b5.bin", std::ios::binary | std::ios::trunc);
                                            if (df.is_open()) {
                                                df.write(reinterpret_cast<const char*>(dtex.data.data()),
                                                         static_cast<std::streamsize>(dtex.data.size()));
                                            }
                                        }
                                    }
                                }
                            }
                            if (!tex_uploaded && ch.pid != 999ULL &&
                                logged_tex_fail_ids.size() < 16U && logged_tex_fail_ids.insert(tic_id).second) {
                                const auto td = nx2::tex::TicDesc::Parse(tic_words);
                                Log("[tex-fail] pid=%llu pso=0x%llx tex_h=0x%x(tic_id=0x%x) src=(cb=%d[%u],ldg=%d) "
                                    "tic_va=0x%llx fmt=0x%x hv=%u %ux%u addr=0x%llx(mapped=%d) bh=%u pitch=%u "
                                    "swz=(%u,%u,%u,%u) raw=[%08x %08x %08x %08x %08x %08x %08x %08x]\n",
                                    static_cast<unsigned long long>(ch.pid),
                                    static_cast<unsigned long long>(pso_key),
                                    tex_handle, tic_id,
                                    fs_it->second.tex_cb_bank, fs_it->second.tex_cb_word, fs_it->second.tex_ldg_off,
                                    static_cast<unsigned long long>(tic_va),
                                    td.format, td.header_version, td.width, td.height,
                                    static_cast<unsigned long long>(td.address),
                                    (td.address != 0ULL && mem_it->second.HasPage(td.address)) ? 1 : 0,
                                    td.block_height_log2, td.pitch,
                                    td.x_swz, td.y_swz, td.z_swz, td.w_swz,
                                    tic_words[0], tic_words[1], tic_words[2], tic_words[3],
                                    tic_words[4], tic_words[5], tic_words[6], tic_words[7]);
                            }
                        }
                    }
                }

                const uint32_t n = std::min<uint32_t>(vcnt, static_cast<uint32_t>(VulkanRenderer::kMaxCompiledVerts));
                std::vector<VulkanRenderer::CompiledVertex> verts(n);
                static constexpr float kDefPos[4]{0.0f, 0.0f, 0.0f, 1.0f};
                static constexpr float kDefCol[4]{1.0f, 1.0f, 1.0f, 1.0f};
                static constexpr float kDefUv[4]{0.0f, 0.0f, 0.0f, 1.0f};
                for (uint32_t i = 0; i < n; i++) {
                    if (a0_reg != 0U) {
                        DecodeMaxwellAttrib(mem_it->second, ch, a0_reg, i, verts[i].pos, kDefPos);
                        DecodeMaxwellAttrib(mem_it->second, ch, a1_reg, i, verts[i].col, kDefCol);
                        DecodeMaxwellAttrib(mem_it->second, ch, a2_reg, i, verts[i].uv, kDefUv);
                    } else {
                        const uint64_t vaddr = vb_va + static_cast<uint64_t>(i) * stride;
                        if (stride >= sizeof(VulkanRenderer::CompiledVertex)) {
                            mem_it->second.ReadBytes(vaddr, reinterpret_cast<uint8_t*>(&verts[i]),
                                                     sizeof(VulkanRenderer::CompiledVertex));
                        } else if (stride >= 32U) {
                            mem_it->second.ReadBytes(vaddr, reinterpret_cast<uint8_t*>(&verts[i]), 32U);
                            verts[i].uv[0] = 0.0f; verts[i].uv[1] = 0.0f;
                            verts[i].uv[2] = 0.0f; verts[i].uv[3] = 1.0f;
                        } else {
                            verts[i].pos[0] = 0.0f; verts[i].pos[1] = 0.0f;
                            verts[i].pos[2] = 0.0f; verts[i].pos[3] = 1.0f;
                            mem_it->second.ReadBytes(vaddr, reinterpret_cast<uint8_t*>(verts[i].pos),
                                                     std::min<uint32_t>(stride, 16U));
                            verts[i].col[0] = 1.0f; verts[i].col[1] = 1.0f;
                            verts[i].col[2] = 1.0f; verts[i].col[3] = 1.0f;
                            verts[i].uv[0] = 0.0f; verts[i].uv[1] = 0.0f;
                            verts[i].uv[2] = 0.0f; verts[i].uv[3] = 1.0f;
                        }
                    }
                }
                if (n > 0U) {
                    for (int c = 0; c < 4; c++) {
                        v0_sample[c] = verts[0].pos[c];
                        v0_col[c] = verts[0].col[c];
                        v0_uv[c] = verts[0].uv[c];
                    }
                }

                const uint32_t wo = ch.regs[0x04EBU];
                const bool flip_y = (ch.pid != 999ULL && (wo & 1U) == 0U);
                PrepareLayerDrawLocked(ch.pid);
                rendered_compiled = vk->DrawCompiled(
                    pso_key, vs_it->second.words, fs_it->second.words,
                    verts.data(), n, vs_cb_all.data(), vs_ldg_scratch.data(),
                    indices.empty() ? nullptr : indices.data(), icnt,
                    blend_enable, vp_x, vp_y, vp_w, vp_h, sci_x, sci_y, sci_w, sci_h,
                    fs_cb_all.data(), fs_ldg_scratch.data(), flip_y,
                    vs_ldg_slots * VulkanRenderer::kLdgSlotBytes,
                    fs_ldg_slots * VulkanRenderer::kLdgSlotBytes,
                    ch.current_instance_id);
                if (rendered_compiled) {
                    MarkLayerDrawLocked(ch.pid);
                }
                if (rendered_compiled && ch.pid != 999ULL) {
                    const bool first_pso = (fb_checked_psos.size() < 8U && fb_checked_psos.insert(pso_key).second);
                    const bool periodic = ((ch.threed_draws % 250U) == 0U && fb_sample_logs < 12U);
                    if (first_pso || periodic) {
                        std::vector<uint32_t> tmp_fb;
                        if (vk->Readback(tmp_fb)) {
                            size_t nonblack = 0;
                            for (uint32_t px : tmp_fb) {
                                if ((px & 0x00FFFFFFU) != 0U) nonblack++;
                            }
                            if (first_pso) {
                                fb_nonblack = static_cast<int64_t>(nonblack);
                                if (nonblack == 0U && mem_diag_logs < 4U) {
                                    mem_diag_logs++;
                                    std::string ldg_hex, cb7_hex;
                                    for (size_t wi = 0; wi < 16U; wi++) {
                                        char hb[16];
                                        uint32_t lw = std::bit_cast<uint32_t>(vs_ldg_scratch[wi]);
                                        uint32_t cw = std::bit_cast<uint32_t>(fs_cb_all[7U * VulkanRenderer::kCbBankFloats + wi]);
                                        std::snprintf(hb, sizeof(hb), "%s%08x", wi ? " " : "", lw);
                                        ldg_hex += hb;
                                        std::snprintf(hb, sizeof(hb), "%s%08x", wi ? " " : "", cw);
                                        cb7_hex += hb;
                                    }
                                    Log("[draw3d-mem] pid=%llu pso=0x%llx vs_ldg=[%s] fs_cb7=[%s]\n",
                                        static_cast<unsigned long long>(ch.pid),
                                        static_cast<unsigned long long>(pso_key),
                                        ldg_hex.c_str(), cb7_hex.c_str());
                                }
                            }
                            if (periodic) {
                                fb_sample_logs++;
                                Log("[draw3d-fb] pid=%llu draw=%llu pso=0x%llx tex_h=0x%x tex_ok=%d(%ux%u) fb_nb=%zu fs_cb7=(%.3f,%.3f,%.3f,%.3f)\n",
                                    static_cast<unsigned long long>(ch.pid),
                                    static_cast<unsigned long long>(ch.threed_draws),
                                    static_cast<unsigned long long>(pso_key),
                                    tex_handle, tex_uploaded ? 1 : 0, tex_uw, tex_uh, nonblack,
                                    fs_cb7_sample[0], fs_cb7_sample[1], fs_cb7_sample[2], fs_cb7_sample[3]);
                            }
                        }
                    }
                }
            }
        }
        if (sys_draw_logs < 64U && pso_draw_logs[pso_key] < 2U) {
            sys_draw_logs++;
            pso_draw_logs[pso_key]++;
            Log("[draw3d] pid=%llu pso=0x%llx compiled=%d rt0=(%ux%u) idx=%d dm=%u blend=%u wo=0x%x vcnt=%u icnt=%u "
                "vp=(%u,%u,%ux%u) sci=(%u,%u,%ux%u) fb_nb=%lld "
                "a0=0x%x a1=0x%x a2=0x%x v0.pos=(%.2f,%.2f,%.2f,%.2f) v0.col=(%.2f,%.2f,%.2f,%.2f) v0.uv=(%.2f,%.2f) "
                "vs_ldg=0x%llx fs_ldg=0x%llx tic=0x%llx tex_h=0x%x tex_ok=%d(%ux%u)\n",
                static_cast<unsigned long long>(ch.pid),
                static_cast<unsigned long long>(pso_key),
                rendered_compiled ? 1 : 0, rt0_w, rt0_h,
                indexed ? 1 : 0, ch.regs[0x0359U], blend_enable ? 1U : 0U, ch.regs[0x04EBU], vcnt, icnt,
                vp_x, vp_y, vp_w, vp_h, sci_x, sci_y, sci_w, sci_h,
                static_cast<long long>(fb_nonblack),
                a0_reg, a1_reg, a2_reg,
                v0_sample[0], v0_sample[1], v0_sample[2], v0_sample[3],
                v0_col[0], v0_col[1], v0_col[2], v0_col[3],
                v0_uv[0], v0_uv[1],
                static_cast<unsigned long long>(ldg_va),
                static_cast<unsigned long long>(fs_ldg_va),
                static_cast<unsigned long long>(tic_va_dbg),
                tex_handle, tex_uploaded ? 1 : 0, tex_uw, tex_uh);
            Log("[draw3d-cb] pso=0x%llx vs_cb=[0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx] "
                "fs_cb=[0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx] "
                "vs_cb4=(%.3f,%.3f,%.3f,%.3f, %.3f,%.3f,%.3f,%.3f) "
                "vs_cb4_r23=(%.3f,%.3f,%.3f,%.3f, %.3f,%.3f,%.3f,%.3f) "
                "vs_ldg=(%.3f,%.3f,%.3f,%.3f, %.3f,%.3f,%.3f,%.3f) "
                "fs_cb7=(%.3f,%.3f,%.3f,%.3f, %.3f,%.3f,%.3f,%.3f)\n",
                static_cast<unsigned long long>(pso_key),
                static_cast<unsigned long long>(ch.stage_cb[0][0]),
                static_cast<unsigned long long>(ch.stage_cb[0][1]),
                static_cast<unsigned long long>(ch.stage_cb[0][2]),
                static_cast<unsigned long long>(ch.stage_cb[0][3]),
                static_cast<unsigned long long>(ch.stage_cb[0][4]),
                static_cast<unsigned long long>(ch.stage_cb[0][5]),
                static_cast<unsigned long long>(ch.stage_cb[0][6]),
                static_cast<unsigned long long>(ch.stage_cb[0][7]),
                static_cast<unsigned long long>(ch.stage_cb[4][0]),
                static_cast<unsigned long long>(ch.stage_cb[4][1]),
                static_cast<unsigned long long>(ch.stage_cb[4][2]),
                static_cast<unsigned long long>(ch.stage_cb[4][3]),
                static_cast<unsigned long long>(ch.stage_cb[4][4]),
                static_cast<unsigned long long>(ch.stage_cb[4][5]),
                static_cast<unsigned long long>(ch.stage_cb[4][6]),
                static_cast<unsigned long long>(ch.stage_cb[4][7]),
                vs_cb4_sample[0], vs_cb4_sample[1], vs_cb4_sample[2], vs_cb4_sample[3],
                vs_cb4_sample[4], vs_cb4_sample[5], vs_cb4_sample[6], vs_cb4_sample[7],
                vs_cb4_r23[0], vs_cb4_r23[1], vs_cb4_r23[2], vs_cb4_r23[3],
                vs_cb4_r23[4], vs_cb4_r23[5], vs_cb4_r23[6], vs_cb4_r23[7],
                vs_ldg_sample[0], vs_ldg_sample[1], vs_ldg_sample[2], vs_ldg_sample[3],
                vs_ldg_sample[4], vs_ldg_sample[5], vs_ldg_sample[6], vs_ldg_sample[7],
                fs_cb7_sample[0], fs_cb7_sample[1], fs_cb7_sample[2], fs_cb7_sample[3],
                fs_cb7_sample[4], fs_cb7_sample[5], fs_cb7_sample[6], fs_cb7_sample[7]);
        }
        if (!rendered_compiled && ch.pid == 999ULL && vk && vk->pipeline_ready) {
            PrepareLayerDrawLocked(ch.pid);
            vk->DrawTriangle(-0.6f, -0.6f, 0.6f, 0.6f,
                             0.95f, 0.45f, 0.15f, 1.0f,
                             vp_x, vp_y, vp_w, vp_h);
            MarkLayerDrawLocked(ch.pid);
        }
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      "Draw3D%s pid=%llu fd=%u cnt=%u idx=%u vp=(%u,%u,%ux%u)",
                      rendered_compiled ? "[SASS]" : "",
                      static_cast<unsigned long long>(ch.pid), ch.fd, vcnt, icnt,
                      vp_x, vp_y, vp_w, vp_h);
        PushEventLocked(buf);
    }

    void ExecComputeRegWriteLocked(ChannelPuller& ch, uint32_t method, uint32_t val) {
        if (method < ch.compute_regs.size()) {
            ch.compute_regs[method] = val;
        }
        if (method == 0x0045U) {
            ch.compute_mme_uploaded = true;
            const uint64_t off = static_cast<uint64_t>(val) * 3ULL;
            ch.compute_mme_write_offset = (off < ch.compute_mme_code.size())
                                              ? static_cast<uint32_t>(off)
                                              : static_cast<uint32_t>(ch.compute_mme_code.size());
            return;
        }
        if (method == 0x0046U) {
            if (ch.compute_mme_write_offset < ch.compute_mme_code.size()) {
                ch.compute_mme_code[ch.compute_mme_write_offset++] = val;
            }
            return;
        }
        if (method == 0x0047U) {
            ch.compute_mme_uploaded = true;
            ch.compute_mme_start_ptr = val;
            return;
        }
        if (method == 0x0048U) {
            if (ch.compute_mme_start_ptr < ch.compute_mme_positions.size()) {
                ch.compute_mme_positions[ch.compute_mme_start_ptr++] = val;
            }
            return;
        }
        if (method == 0x006CU) {
            BeginInlineUploadLocked(ch, ch.threed_upload, ch.regs.data(), val, "3d-i2m");
            return;
        }
        if (method == 0x006DU) {
            PushInlineUploadWordLocked(ch, ch.threed_upload, val);
            return;
        }
        if (method >= 0x08E4U && method <= 0x08F3U) {
            const uint64_t cb_va = (static_cast<uint64_t>(ch.regs[0x08E1U] & 0xFFU) << 32) | ch.regs[0x08E2U];
            const uint32_t cb_off = ch.regs[0x08E3U];
            if (cb_va != 0ULL) {
                pid_gpu_mem[ch.pid].WriteBytes(cb_va + cb_off, reinterpret_cast<const uint8_t*>(&val), 4U);
                ch.regs[0x08E3U] = cb_off + 4U;
            }
            return;
        }
        if (method >= 0x0900U && method < 0x0930U && ((method - 0x0900U) & 7U) == 4U) {
            const size_t stg = (method - 0x0900U) >> 3;
            const size_t slot = (val >> 4) & 0x1FU;
            if (stg < ch.stage_cb.size() && slot < ch.stage_cb[stg].size() && (val & 1U) != 0U) {
                ch.stage_cb[stg][slot] = (static_cast<uint64_t>(ch.regs[0x08E1U] & 0xFFU) << 32) | ch.regs[0x08E2U];
            }
            return;
        }
        if (method == 0x08C4U) {
            ch.compute_regs[0x0D00U] = 1U;
            return;
        }
        if (method == 0x06C3U && ((val & 3U) == 0U || (val & 3U) == 2U)) {
            ch.sem_releases++;
            return;
        }
        // KeplerCompute::launch = method 0x00AF, descriptor @ launch_desc_loc (0x00AD << 8)
        if (method == 0x00AFU) {
            ch.compute_launches++;
            const uint64_t qmd_va = static_cast<uint64_t>(ch.compute_regs[0x00ADU]) << 8;
            auto mem_it = pid_gpu_mem.find(ch.pid);
            if (qmd_va != 0ULL && mem_it != pid_gpu_mem.end() && mem_it->second.HasPage(qmd_va)) {
                std::array<uint32_t, 64> qmd{};
                mem_it->second.ReadBytes(qmd_va, reinterpret_cast<uint8_t*>(qmd.data()), sizeof(qmd));
                const uint32_t gx = qmd[12];
                const uint32_t gy = qmd[13] & 0xFFFFU;
                const uint32_t gz = qmd[14] & 0xFFFFU;
                const uint32_t bx = qmd[18] >> 16;
                const uint32_t by = qmd[19] & 0xFFFFU;
                const uint32_t bz = qmd[19] >> 16;
                const uint64_t code_va = (static_cast<uint64_t>(qmd[49] & 0x1FFFFU) << 32) | qmd[48];
                if (compute_launch_logs < 16U) {
                    compute_launch_logs++;
                    Log("[compute] launch pid=%llu fd=%u qmd=0x%llx grid=(%u,%u,%u) blk=(%u,%u,%u) code=0x%llx\n",
                        static_cast<unsigned long long>(ch.pid), ch.fd,
                        static_cast<unsigned long long>(qmd_va),
                        gx, gy, gz, bx, by, bz, static_cast<unsigned long long>(code_va));
                }
                TryLowerAmpereShaderLocked(ch.pid, code_va, true);
            } else if (compute_launch_logs < 16U) {
                compute_launch_logs++;
                Log("[compute] launch pid=%llu fd=%u qmd=0x%llx (unmapped)\n",
                    static_cast<unsigned long long>(ch.pid), ch.fd,
                    static_cast<unsigned long long>(qmd_va));
            }
            return;
        }
    }

    void DumpMmeDiagLocked(ChannelPuller& ch, bool is_compute, uint32_t m, uint32_t entry,
                           uint32_t start_pc, const Tegra::TuringMacroInterpreter::Result& res,
                           const std::array<uint32_t, 0x8000>& code,
                           const std::vector<uint32_t>& orig_params,
                           const std::vector<std::pair<uint32_t, uint32_t>>& emits) {
        const uint64_t key = (static_cast<uint64_t>(is_compute ? 1U : 0U) << 48) |
                             (static_cast<uint64_t>(entry) << 32) | res.pc;
        if (!logged_mme_err_keys.insert(key).second || logged_mme_err_keys.size() > 8U) {
            return;
        }
        Log("[mme64-diag] eng=%s pid=%llu fd=%u macro=0x%x(entry=%u start=%u fail_pc=%u) err='%.*s' params=%zu consumed=%zu\n",
            is_compute ? "COMP" : "3D",
            static_cast<unsigned long long>(ch.pid), ch.fd, m, entry, start_pc, res.pc,
            static_cast<int>(res.error.size()), res.error.data(), orig_params.size(), res.consumed);
        std::string pstr;
        for (size_t i = 0; i < std::min<size_t>(8, orig_params.size()); i++) {
            char b[24];
            std::snprintf(b, sizeof(b), "%s0x%x", i ? "," : "", orig_params[i]);
            pstr += b;
        }
        if (!pstr.empty()) Log("[mme64-diag]   params: %s\n", pstr.c_str());

        std::string estr;
        for (size_t i = 0; i < std::min<size_t>(8, emits.size()); i++) {
            char b[32];
            std::snprintf(b, sizeof(b), "%s(0x%x=0x%x)", i ? " " : "", emits[i].first, emits[i].second);
            estr += b;
        }
        if (!estr.empty()) Log("[mme64-diag]   first emits: %s\n", estr.c_str());

        const uint32_t lo = start_pc;
        const uint32_t hi = std::min<uint32_t>(
            static_cast<uint32_t>(code.size() / 3U),
            std::max(start_pc + 18U, res.pc + 3U));
        for (uint32_t pc = lo; pc < hi; pc++) {
            const std::array<uint32_t, 3> bits{code[pc * 3U + 2U], code[pc * 3U + 1U], code[pc * 3U]};
            const auto d = Tegra::TuringMacroInterpreter::Decode(bits);
            Log("[mme64-diag]   pc=%3u [%08x %08x %08x] end=%d pred=(%u,r%u) "
                "alu0(op=%u dst=%u a=%u b=%u imm=0x%x) alu1(op=%u dst=%u a=%u b=%u imm=0x%x) "
                "out0(%u,%u) out1(%u,%u)\n",
                pc, bits[2], bits[1], bits[0], d.end ? 1 : 0, d.pred_mode, d.pred_reg,
                d.op[0], d.dst[0], d.src_a[0], d.src_b[0], d.imm[0],
                d.op[1], d.dst[1], d.src_a[1], d.src_b[1], d.imm[1],
                d.out_method[0], d.out_emit[0], d.out_method[1], d.out_emit[1]);
        }
    }

    void RunMmeEngineLocked(ChannelPuller& ch, bool is_compute) {
        uint32_t& pend_m = is_compute ? ch.compute_pending_macro : ch.pending_macro;
        if (pend_m == 0U) {
            return;
        }
        std::vector<uint32_t>& pend_p = is_compute ? ch.compute_pending_params : ch.pending_macro_params;
        const uint32_t m = pend_m;
        const std::vector<uint32_t> orig_params = std::move(pend_p);
        pend_m = 0U;
        pend_p.clear();

        const bool use_comp_mme = is_compute && ch.compute_mme_uploaded;
        const auto& code = use_comp_mme ? ch.compute_mme_code : ch.mme_code;
        const auto& positions = use_comp_mme ? ch.compute_mme_positions : ch.mme_positions;
        auto& interp = is_compute ? ch.compute_mme_interp : ch.mme_interp;
        auto& regs = is_compute ? ch.compute_regs : ch.regs;

        const uint32_t entry = ((m - 0x0E00U) >> 1) & 0x7FU;
        const uint32_t start_pc = positions[entry];
        std::vector<uint32_t> fifo = orig_params;
        std::vector<std::pair<uint32_t, uint32_t>> first_emits;

        const auto read_cb = [&](Tegra::TuringMacroInterpreter::Word addr) -> Tegra::TuringMacroInterpreter::Word {
            return (addr < regs.size()) ? regs[addr] : 0U;
        };
        const auto emit_cb = [&](Tegra::TuringMacroInterpreter::Word em_method,
                                 Tegra::TuringMacroInterpreter::Word em_val) -> bool {
            if (em_method >= 0x0E00U) {
                return false;
            }
            if (first_emits.size() < 8U) {
                first_emits.emplace_back(em_method, em_val);
            }
            if (is_compute) {
                ch.compute_mme_emits++;
                ExecComputeRegWriteLocked(ch, em_method, em_val);
            } else {
                ch.mme_emits++;
                Exec3DRegWriteLocked(ch, em_method, em_val);
            }

            // Turing MME DMA reads (MemAddressA/B 0x154/0x155, DataRamAddress 0x156, DmaRead 0x157, DmaReadFifoed 0x158)
            constexpr uint32_t kMemAddrA = 0x0154U;
            constexpr uint32_t kMemAddrB = 0x0155U;
            constexpr uint32_t kDataRamAddr = 0x0156U;
            constexpr uint32_t kDmaRead = 0x0157U;
            constexpr uint32_t kDmaReadFifoed = 0x0158U;
            if (em_method == kDmaRead || em_method == kDmaReadFifoed) {
                const uint64_t src = (static_cast<uint64_t>(regs[kMemAddrA] & 0x1FFFFFFU) << 32) | regs[kMemAddrB];
                const uint32_t ram = regs[kDataRamAddr];
                const uint32_t count = std::min<uint32_t>(em_val, 0x1000U);
                ch.mme_dma_reads++;
                auto mem_it = pid_gpu_mem.find(ch.pid);
                const bool has_mem = (mem_it != pid_gpu_mem.end() && mem_it->second.HasPage(src));
                if (mme_dma_logs < 16U) {
                    mme_dma_logs++;
                    Log("[mme-dma] %s pid=%llu fd=%u macro=0x%x src=0x%llx cnt=%u ram=0x%x fifoed=%d mapped=%d\n",
                        is_compute ? "COMP" : "3D",
                        static_cast<unsigned long long>(ch.pid), ch.fd, m,
                        static_cast<unsigned long long>(src), count, ram,
                        em_method == kDmaReadFifoed ? 1 : 0, has_mem ? 1 : 0);
                }
                for (uint32_t i = 0; i < count; i++) {
                    const uint32_t w = has_mem ? mem_it->second.ReadU32(src + static_cast<uint64_t>(i) * 4ULL) : 0U;
                    if (em_method == kDmaReadFifoed) {
                        fifo.push_back(w);
                    } else if (ram + i < interp.active_dram->size()) {
                        (*interp.active_dram)[ram + i] = w;
                    }
                }
            }
            return true;
        };

        const auto res = interp.Execute(
            std::span<const uint32_t>(code), start_pc, fifo, read_cb, emit_cb);
        if (is_compute) {
            ch.compute_mme_calls++;
        } else {
            ch.mme_calls++;
        }
        if (!res.success) {
            if (is_compute) ch.compute_mme_errors++;
            else ch.mme_errors++;
            if (mme_error_logs < 16U) {
                mme_error_logs++;
                Log("[mme64] eng=%s pid=%llu fd=%u macro=0x%x(entry=%u pc=%u) err='%.*s' at pc=%u\n",
                    is_compute ? "COMP" : "3D",
                    static_cast<unsigned long long>(ch.pid), ch.fd, m, entry, start_pc,
                    static_cast<int>(res.error.size()), res.error.data(), res.pc);
            }
            DumpMmeDiagLocked(ch, is_compute, m, entry, start_pc, res, code, orig_params, first_emits);
        }
    }

    void FlushMacroLocked(ChannelPuller& ch) {
        RunMmeEngineLocked(ch, false);
        RunMmeEngineLocked(ch, true);
    }

    void Exec3DMethodLocked(ChannelPuller& ch, uint32_t method, uint32_t val, bool is_last_call) {
        if (ch.pending_macro != 0U && method != ch.pending_macro + 1U) {
            RunMmeEngineLocked(ch, false);
        }
        if (method >= 0x0E00U) {
            if ((method & 1U) == 0U) {
                RunMmeEngineLocked(ch, false);
                ch.pending_macro = method;
                ch.pending_macro_params.clear();
                ch.pending_macro_params.push_back(val);
            } else if (ch.pending_macro != 0U) {
                ch.pending_macro_params.push_back(val);
            }
            if (is_last_call) {
                RunMmeEngineLocked(ch, false);
            }
            return;
        }
        Exec3DRegWriteLocked(ch, method, val);
    }

    void ExecComputeMethodLocked(ChannelPuller& ch, uint32_t method, uint32_t val, bool is_last_call) {
        if (ch.compute_pending_macro != 0U && method != ch.compute_pending_macro + 1U) {
            RunMmeEngineLocked(ch, true);
        }
        if (method >= 0x0E00U) {
            if ((method & 1U) == 0U) {
                RunMmeEngineLocked(ch, true);
                ch.compute_pending_macro = method;
                ch.compute_pending_params.clear();
                ch.compute_pending_params.push_back(val);
            } else if (ch.compute_pending_macro != 0U) {
                ch.compute_pending_params.push_back(val);
            }
            if (is_last_call) {
                RunMmeEngineLocked(ch, true);
            }
            return;
        }
        ExecComputeRegWriteLocked(ch, method, val);
    }

    void ExecDmaMethodLocked(ChannelPuller& ch, uint32_t method, uint32_t val) {
        if (method < ch.dma_regs.size()) {
            ch.dma_regs[method] = val;
        }
        if (method == 0x00C0U) {
            ch.dma_launches++;
            uint32_t sem_type = (val >> 3) & 3U;
            if (sem_type == 1U || sem_type == 2U) {
                ch.sem_releases++;
            }
            const uint64_t src = (static_cast<uint64_t>(ch.dma_regs[0x0100U] & 0xFFU) << 32) | ch.dma_regs[0x0101U];
            const uint64_t dst = (static_cast<uint64_t>(ch.dma_regs[0x0102U] & 0xFFU) << 32) | ch.dma_regs[0x0103U];
            const uint32_t pitch_in = ch.dma_regs[0x0104U];
            const uint32_t pitch_out = ch.dma_regs[0x0105U];
            const uint32_t len = ch.dma_regs[0x0106U];
            const uint32_t cnt = ch.dma_regs[0x0107U] ? ch.dma_regs[0x0107U] : 1U;
            const bool src_pitch = ((val >> 7) & 1U) != 0U;
            const bool dst_pitch = ((val >> 8) & 1U) != 0U;
            if (src != 0ULL && dst != 0ULL && len > 0U &&
                ((src_pitch && dst_pitch) || cnt == 1U) &&
                static_cast<uint64_t>(len) * cnt <= 16ULL * 1024ULL * 1024ULL) {
                GpuMemorySpace& mem = pid_gpu_mem[ch.pid];
                std::vector<uint8_t> tmp(len);
                const uint32_t p_in = pitch_in ? pitch_in : len;
                const uint32_t p_out = pitch_out ? pitch_out : len;
                for (uint32_t l = 0; l < cnt; l++) {
                    const uint64_t saddr = src + static_cast<uint64_t>(l) * p_in;
                    const uint64_t daddr = dst + static_cast<uint64_t>(l) * p_out;
                    if (mem.HasPage(saddr) && mem.ReadBytes(saddr, tmp.data(), len)) {
                        mem.WriteBytes(daddr, tmp.data(), len);
                    }
                }
            }
            if (dma_launch_logs < 8U) {
                dma_launch_logs++;
                Log("[dma] pid=%llu fd=%u launch=0x%x src=0x%llx dst=0x%llx %ux%u (pi=%u po=%u sp=%u dp=%u)\n",
                    static_cast<unsigned long long>(ch.pid), ch.fd, val,
                    static_cast<unsigned long long>(src), static_cast<unsigned long long>(dst),
                    len, cnt, pitch_in, pitch_out, src_pitch ? 1U : 0U, dst_pitch ? 1U : 0U);
            }
        }
    }

    void ExecMethodLocked(ChannelPuller& ch, uint32_t subch, uint32_t method, uint32_t val, bool is_last_call) {
        subch &= 7U;
        ch.total_methods++;
        ch.method_hist[(subch << 16) | (method & 0xFFFFU)]++;

        if (method == 0x0000U) {
            FlushMacroLocked(ch);
            ch.bound_class[subch] = val & 0xFFFFU;
            char buf[160];
            std::snprintf(buf, sizeof(buf), "Bind sub=%u pid=%llu fd=%u class=0x%04x (%s)",
                          subch, static_cast<unsigned long long>(ch.pid), ch.fd,
                          ch.bound_class[subch], EngineName(ch.bound_class[subch]));
            Log("[gpu_host] %s\n", buf);
            PushEventLocked(buf);
            return;
        }
        if (method == 0x0007U && (val & 0xFU) == 2U) {
            ch.sem_releases++;
            return;
        }
        if (method == 0x001BU && (val & 7U) == 1U) {
            ch.sem_releases++;
            return;
        }

        uint32_t cls = ch.bound_class[subch];
        if (cls == 0xA140U || (cls == 0U && subch == 2U)) {
            FlushMacroLocked(ch);
            ExecI2mMethodLocked(ch, method, val);
            return;
        }
        if (cls == 0xC7B5U || cls == 0xB0B5U || (cls == 0U && subch == 4U)) {
            FlushMacroLocked(ch);
            ExecDmaMethodLocked(ch, method, val);
            return;
        }
        if (cls == 0xC7C0U || cls == 0xB1C0U || (cls == 0U && subch == 1U)) {
            RunMmeEngineLocked(ch, false);
            ExecComputeMethodLocked(ch, method, val, is_last_call);
            return;
        }
        if (cls == 0xC797U || cls == 0xB197U || (cls == 0U && subch == 0U)) {
            RunMmeEngineLocked(ch, true);
            Exec3DMethodLocked(ch, method, val, is_last_call);
            return;
        }
        if (method == 0x06C3U && ((val & 3U) == 0U || (val & 3U) == 2U)) {
            ch.sem_releases++;
        }
    }

    void ProcessGpfifoChunk(const GpfifoHeaderPkt& hdr, const uint32_t* words) {
        std::lock_guard<std::mutex> lk(mtx);
        gpfifo_chunks++;
        gpfifo_dwords += hdr.dwords;

        ChannelPuller& ch = channels[{hdr.pid, hdr.fd}];
        ch.pid = hdr.pid;
        ch.fd = hdr.fd;
        ch.total_dwords += hdr.dwords;

        uint64_t prev_dma = ch.dma_launches;
        uint64_t prev_draw = ch.threed_draws;
        uint64_t prev_clr = ch.clears;
        uint64_t prev_mme = ch.mme_calls + ch.compute_mme_calls;
        uint64_t prev_comp = ch.compute_launches;
        uint64_t prev_sem = ch.sem_releases;

        for (uint32_t i = 0; i < hdr.dwords; i++) {
            uint32_t w = words[i];
            if (ch.method_count > 0) {
                const bool is_last = (ch.method_count == 1U);
                ExecMethodLocked(ch, ch.subchannel, ch.method, w, is_last);
                if (ch.mode == 0U || ch.mode == 1U) {
                    ch.method++;
                } else if (ch.mode == 5U) {
                    ch.method++;
                    ch.mode = 3U;
                }
                ch.method_count--;
            } else {
                if (w == 0U) {
                    continue;
                }
                uint32_t mode = (w >> 29) & 7U;
                uint32_t subch = (w >> 13) & 7U;
                uint32_t method = w & 0x1FFFU;
                uint32_t count = (w >> 16) & 0x1FFFU;
                if (mode == 4U) {
                    ExecMethodLocked(ch, subch, method, count, true);
                } else if (mode <= 5U) {
                    ch.mode = mode;
                    ch.subchannel = subch;
                    ch.method = method;
                    ch.method_count = count;
                }
            }
        }
        // Keep pending_macro open across 256-dword chunk boundaries!

        uint64_t cur_mme = ch.mme_calls + ch.compute_mme_calls;
        if (gpfifo_chunks <= 32 || (ch.threed_draws > prev_draw) || (ch.clears > prev_clr) ||
            (ch.dma_launches > prev_dma) || (cur_mme > prev_mme) || (ch.compute_launches > prev_comp)) {
            char buf[200];
            std::snprintf(buf, sizeof(buf),
                          "PB pid=%llu fd=%u dw=%u +clr=%llu +draw=%llu +comp=%llu +mme=%llu +dma=%llu +sem=%llu",
                          static_cast<unsigned long long>(hdr.pid), hdr.fd, hdr.dwords,
                          static_cast<unsigned long long>(ch.clears - prev_clr),
                          static_cast<unsigned long long>(ch.threed_draws - prev_draw),
                          static_cast<unsigned long long>(ch.compute_launches - prev_comp),
                          static_cast<unsigned long long>(cur_mme - prev_mme),
                          static_cast<unsigned long long>(ch.dma_launches - prev_dma),
                          static_cast<unsigned long long>(ch.sem_releases - prev_sem));
            PushEventLocked(buf);
        }
    }
};

// Minimal 5x7 ASCII font for telemetry HUD (covers ASCII 32..126)
static void DrawGlyph5x7(std::vector<uint32_t>& fb, int x, int y, char c, uint32_t color, int scale) {
    static const std::array<uint8_t, 5> kBlank{0, 0, 0, 0, 0};
    auto glyph = [&](char ch) -> std::array<uint8_t, 5> {
        switch (ch) {
        case 'A': return {0x7E, 0x11, 0x11, 0x11, 0x7E};
        case 'B': return {0x7F, 0x49, 0x49, 0x49, 0x36};
        case 'C': return {0x3E, 0x41, 0x41, 0x41, 0x22};
        case 'D': return {0x7F, 0x41, 0x41, 0x22, 0x1C};
        case 'E': return {0x7F, 0x49, 0x49, 0x49, 0x41};
        case 'F': return {0x7F, 0x09, 0x09, 0x09, 0x01};
        case 'G': return {0x3E, 0x41, 0x49, 0x49, 0x7A};
        case 'H': return {0x7F, 0x08, 0x08, 0x08, 0x7F};
        case 'I': return {0x00, 0x41, 0x7F, 0x41, 0x00};
        case 'J': return {0x20, 0x40, 0x41, 0x3F, 0x01};
        case 'K': return {0x7F, 0x08, 0x14, 0x22, 0x41};
        case 'L': return {0x7F, 0x40, 0x40, 0x40, 0x40};
        case 'M': return {0x7F, 0x02, 0x0C, 0x02, 0x7F};
        case 'N': return {0x7F, 0x04, 0x08, 0x10, 0x7F};
        case 'O': return {0x3E, 0x41, 0x41, 0x41, 0x3E};
        case 'P': return {0x7F, 0x09, 0x09, 0x09, 0x06};
        case 'Q': return {0x3E, 0x41, 0x51, 0x21, 0x5E};
        case 'R': return {0x7F, 0x09, 0x19, 0x29, 0x46};
        case 'S': return {0x46, 0x49, 0x49, 0x49, 0x31};
        case 'T': return {0x01, 0x01, 0x7F, 0x01, 0x01};
        case 'U': return {0x3F, 0x40, 0x40, 0x40, 0x3F};
        case 'V': return {0x1F, 0x20, 0x40, 0x20, 0x1F};
        case 'W': return {0x3F, 0x40, 0x38, 0x40, 0x3F};
        case 'X': return {0x63, 0x14, 0x08, 0x14, 0x63};
        case 'Y': return {0x07, 0x08, 0x70, 0x08, 0x07};
        case 'Z': return {0x61, 0x51, 0x49, 0x45, 0x43};
        case 'a': return {0x20, 0x54, 0x54, 0x54, 0x78};
        case 'b': return {0x7F, 0x48, 0x44, 0x44, 0x38};
        case 'c': return {0x38, 0x44, 0x44, 0x44, 0x20};
        case 'd': return {0x38, 0x44, 0x44, 0x48, 0x7F};
        case 'e': return {0x38, 0x54, 0x54, 0x54, 0x18};
        case 'f': return {0x08, 0x7E, 0x09, 0x01, 0x02};
        case 'g': return {0x0C, 0x52, 0x52, 0x52, 0x3E};
        case 'h': return {0x7F, 0x08, 0x04, 0x04, 0x78};
        case 'i': return {0x00, 0x44, 0x7D, 0x40, 0x00};
        case 'j': return {0x20, 0x40, 0x44, 0x3D, 0x00};
        case 'k': return {0x7F, 0x10, 0x28, 0x44, 0x00};
        case 'l': return {0x00, 0x41, 0x7F, 0x40, 0x00};
        case 'm': return {0x7C, 0x04, 0x18, 0x04, 0x78};
        case 'n': return {0x7C, 0x08, 0x04, 0x04, 0x78};
        case 'o': return {0x38, 0x44, 0x44, 0x44, 0x38};
        case 'p': return {0x7C, 0x14, 0x14, 0x14, 0x08};
        case 'q': return {0x08, 0x14, 0x14, 0x18, 0x7C};
        case 'r': return {0x7C, 0x08, 0x04, 0x04, 0x08};
        case 's': return {0x48, 0x54, 0x54, 0x54, 0x20};
        case 't': return {0x04, 0x3F, 0x44, 0x40, 0x20};
        case 'u': return {0x3C, 0x40, 0x40, 0x20, 0x7C};
        case 'v': return {0x1C, 0x20, 0x40, 0x20, 0x1C};
        case 'w': return {0x3C, 0x40, 0x30, 0x40, 0x3C};
        case 'x': return {0x44, 0x28, 0x10, 0x28, 0x44};
        case 'y': return {0x0C, 0x50, 0x50, 0x50, 0x3C};
        case 'z': return {0x44, 0x64, 0x54, 0x4C, 0x44};
        case '0': return {0x3E, 0x51, 0x49, 0x45, 0x3E};
        case '1': return {0x00, 0x42, 0x7F, 0x40, 0x00};
        case '2': return {0x42, 0x61, 0x51, 0x49, 0x46};
        case '3': return {0x21, 0x41, 0x45, 0x4B, 0x31};
        case '4': return {0x18, 0x14, 0x12, 0x7F, 0x10};
        case '5': return {0x27, 0x45, 0x45, 0x45, 0x39};
        case '6': return {0x3C, 0x4A, 0x49, 0x49, 0x30};
        case '7': return {0x01, 0x71, 0x09, 0x05, 0x03};
        case '8': return {0x36, 0x49, 0x49, 0x49, 0x36};
        case '9': return {0x06, 0x49, 0x49, 0x29, 0x1E};
        case ':': return {0x00, 0x36, 0x36, 0x00, 0x00};
        case '.': return {0x00, 0x60, 0x60, 0x00, 0x00};
        case ',': return {0x00, 0x50, 0x30, 0x00, 0x00};
        case '-': return {0x08, 0x08, 0x08, 0x08, 0x08};
        case '+': return {0x08, 0x08, 0x3E, 0x08, 0x08};
        case '=': return {0x14, 0x14, 0x14, 0x14, 0x14};
        case '/': return {0x20, 0x10, 0x08, 0x04, 0x02};
        case '(': return {0x00, 0x1C, 0x22, 0x41, 0x00};
        case ')': return {0x00, 0x41, 0x22, 0x1C, 0x00};
        case '[': return {0x00, 0x7F, 0x41, 0x41, 0x00};
        case ']': return {0x00, 0x41, 0x41, 0x7F, 0x00};
        case '_': return {0x40, 0x40, 0x40, 0x40, 0x40};
        case '|': return {0x00, 0x00, 0x7F, 0x00, 0x00};
        case '@': return {0x32, 0x49, 0x79, 0x41, 0x3E};
        default:  return kBlank;
        }
    };
    const auto bits = glyph(c);
    for (int col = 0; col < 5; col++) {
        uint8_t m = bits[col];
        for (int row = 0; row < 7; row++) {
            if ((m & (1U << row)) == 0) continue;
            for (int sy = 0; sy < scale; sy++) {
                int py = y + row * scale + sy;
                if (py < 0 || py >= static_cast<int>(kFbHeight)) continue;
                for (int sx = 0; sx < scale; sx++) {
                    int px = x + col * scale + sx;
                    if (px < 0 || px >= static_cast<int>(kFbWidth)) continue;
                    fb[static_cast<size_t>(py) * kFbWidth + px] = color;
                }
            }
        }
    }
}

void DrawText(std::vector<uint32_t>& fb, int x, int y, const std::string& s, uint32_t color, int scale) {
    int cx = x;
    for (char c : s) {
        DrawGlyph5x7(fb, cx, y, c, color, scale);
        cx += 6 * scale;
    }
}

void RenderFrame(std::vector<uint32_t>& fb, VulkanRenderer& vk, GpuState& st, bool force_flush = false) {
    if (force_flush) {
        st.FlushSettledFrame(0ULL);
    }
    uint64_t clr_cnt = 0;
    uint64_t drw_cnt = 0;
    {
        std::lock_guard<std::mutex> lkv(vk.mtx);
        clr_cnt = vk.vk_clears;
        drw_cnt = vk.vk_draws;
    }

    std::lock_guard<std::mutex> lk(st.mtx);
    if (st.layers_dirty) {
        st.CompositeFrontBufferLocked();
        st.layers_dirty = false;
    }
    if (st.has_front_fb && st.front_fb.size() == static_cast<size_t>(kFbWidth) * kFbHeight) {
        fb = st.front_fb;
        for (uint32_t y = 0; y < 48; y++) {
            for (uint32_t x = 0; x < kFbWidth; x++) {
                fb[static_cast<size_t>(y) * kFbWidth + x] = 0xFF141E30U;
            }
        }
        char bar[224];
        std::snprintf(bar, sizeof(bar),
                      "NX2 VULKAN | %s | clr=%llu drw=%llu mem=%lluKiB sass=%llu(%llui)",
                      vk.gpu_name.c_str(),
                      static_cast<unsigned long long>(clr_cnt),
                      static_cast<unsigned long long>(drw_cnt),
                      static_cast<unsigned long long>(st.mem_data_bytes / 1024ULL),
                      static_cast<unsigned long long>(st.shaders_lowered_ok),
                      static_cast<unsigned long long>(st.shaders_maxwell_insns));
        DrawText(fb, 16, 16, bar, 0xFF7EE787U, 2);
        st.dirty_fb = false;
        st.hud_dirty = false;
        st.last_hud_present_ms = NowMs();
        return;
    }

    fb.assign(static_cast<size_t>(kFbWidth) * kFbHeight, 0xFF101622U);
    for (uint32_t y = 0; y < 68; y++) {
        for (uint32_t x = 0; x < kFbWidth; x++) {
            fb[static_cast<size_t>(y) * kFbWidth + x] = 0xFF1A2840U;
        }
    }
    DrawText(fb, 24, 18, "SWITCH 2 / OUNCE HLE GPU BRIDGE (GA10F + MME64 + VULKAN)", 0xFF5CE1E6U, 2);

    char line[256];
    std::snprintf(line, sizeof(line), "Host Vulkan: %s (API %s, pipeline=%s)",
                  vk.gpu_name.c_str(), vk.api_ver.c_str(), vk.pipeline_ready ? "ON" : "OFF");
    DrawText(fb, 24, 90, line, 0xFFE6EDF3U, 2);

    std::snprintf(line, sizeof(line),
                  "Pkts=%llu  Mem=%llu(%lluKiB)  Alloc=%llu  Swap=%zu  SASS=%llu/%llu",
                  static_cast<unsigned long long>(st.total_packets),
                  static_cast<unsigned long long>(st.mem_data_pkts),
                  static_cast<unsigned long long>(st.mem_data_bytes / 1024ULL),
                  static_cast<unsigned long long>(st.alloc_obj_count),
                  st.swapchains.size(),
                  static_cast<unsigned long long>(st.shaders_lowered_ok),
                  static_cast<unsigned long long>(st.shaders_discovered));
    DrawText(fb, 24, 120, line, 0xFFA5D6FFU, 2);

    std::snprintf(line, sizeof(line),
                  "GPFIFO Chunks=%llu  Dwords=%llu  SemWrites=%llu  Channels=%zu",
                  static_cast<unsigned long long>(st.gpfifo_chunks),
                  static_cast<unsigned long long>(st.gpfifo_dwords),
                  static_cast<unsigned long long>(st.sem_writes),
                  st.channels.size());
    DrawText(fb, 24, 150, line, 0xFF7EE787U, 2);

    int y = 200;
    for (const auto& [key, ch] : st.channels) {
        std::snprintf(line, sizeof(line),
                      "CH pid=%llu fd=%u dw=%llu 3d=%llu/%llu c=%llu/%llu dma=%llu cls=[%x,%x,%x]",
                      static_cast<unsigned long long>(ch.pid), ch.fd,
                      static_cast<unsigned long long>(ch.total_dwords),
                      static_cast<unsigned long long>(ch.mme_calls),
                      static_cast<unsigned long long>(ch.mme_errors),
                      static_cast<unsigned long long>(ch.compute_mme_calls),
                      static_cast<unsigned long long>(ch.compute_launches),
                      static_cast<unsigned long long>(ch.dma_launches),
                      ch.bound_class[0], ch.bound_class[1], ch.bound_class[4]);
        DrawText(fb, 24, y, line, 0xFFFFE082U, 2);
        y += 26;
        if (y > 360) break;
    }

    y = 390;
    DrawText(fb, 24, y - 28, "Recent Switch 2 GPU Events:", 0xFFD2A8FFU, 2);
    for (const std::string& ev : st.recent_events) {
        DrawText(fb, 24, y, ev, 0xFFC9D1D9U, 2);
        y += 22;
    }
    st.dirty_fb = false;
}

bool WritePpm(const std::string& path, const std::vector<uint32_t>& fb) {
    const std::string tmp_path = path + ".tmp";
    std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    char hdr[64];
    int n = std::snprintf(hdr, sizeof(hdr), "P6\n%u %u\n255\n", kFbWidth, kFbHeight);
    out.write(hdr, n);
    std::vector<uint8_t> rgb(static_cast<size_t>(kFbWidth) * 3U);
    for (uint32_t y = 0; y < kFbHeight; y++) {
        const uint32_t* row = fb.data() + static_cast<size_t>(y) * kFbWidth;
        for (uint32_t x = 0; x < kFbWidth; x++) {
            uint32_t px = row[x]; // 0xAARRGGBB
            rgb[x * 3 + 0] = static_cast<uint8_t>((px >> 16) & 0xFFU);
            rgb[x * 3 + 1] = static_cast<uint8_t>((px >> 8) & 0xFFU);
            rgb[x * 3 + 2] = static_cast<uint8_t>(px & 0xFFU);
        }
        out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    }
    out.flush();
    bool ok = static_cast<bool>(out);
    out.close();
    if (!ok) {
        std::remove(tmp_path.c_str());
        return false;
    }
    return std::rename(tmp_path.c_str(), path.c_str()) == 0;
}

bool ReadExact(int fd, void* dst, size_t len) {
    uint8_t* p = static_cast<uint8_t*>(dst);
    size_t got = 0;
    while (got < len && g_running.load(std::memory_order_acquire)) {
        struct pollfd pfd{fd, POLLIN, 0};
        int pr = poll(&pfd, 1, 200);
        if (pr == 0) continue;
        if (pr < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        ssize_t n = recv(fd, p + got, len - got, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return got == len;
}

void HandlePacket(GpuState& st, uint32_t pkt_type, const std::vector<uint8_t>& buf) {
    {
        std::lock_guard<std::mutex> lk(st.mtx);
        st.total_packets++;
    }
    switch (static_cast<PktType>(pkt_type)) {
    case PktType::RegisterMem:
        if (buf.size() >= sizeof(RegMemPkt)) {
            RegMemPkt p{};
            std::memcpy(&p, buf.data(), sizeof(p));
            std::lock_guard<std::mutex> lk(st.mtx);
            st.reg_mem_count++;
            st.pid_mem_regions[p.pid]++;
            if (st.reg_mem_count <= 16) {
                char msg[160];
                std::snprintf(msg, sizeof(msg), "RegMem pid=%llu h=%u cpu=0x%llx sz=0x%llx",
                              static_cast<unsigned long long>(p.pid), p.handle,
                              static_cast<unsigned long long>(p.cpu_start),
                              static_cast<unsigned long long>(p.size));
                st.PushEventLocked(msg);
            }
        }
        break;
    case PktType::MapVa:
        if (buf.size() >= sizeof(MapVaPkt)) {
            MapVaPkt p{};
            std::memcpy(&p, buf.data(), sizeof(p));
            std::lock_guard<std::mutex> lk(st.mtx);
            st.map_va_count++;
            st.pid_va_maps[p.pid]++;
            if (st.map_va_count <= 16) {
                char msg[160];
                std::snprintf(msg, sizeof(msg), "MapVA pid=%llu gpu=0x%llx->0x%llx sz=0x%llx",
                              static_cast<unsigned long long>(p.pid),
                              static_cast<unsigned long long>(p.gpu_start),
                              static_cast<unsigned long long>(p.cpu_start),
                              static_cast<unsigned long long>(p.size));
                st.PushEventLocked(msg);
            }
        }
        break;
    case PktType::UnmapVa:
        if (buf.size() >= sizeof(UnmapVaPkt)) {
            std::lock_guard<std::mutex> lk(st.mtx);
            st.unmap_va_count++;
        }
        break;
    case PktType::CreateSwapchain:
        if (buf.size() >= sizeof(SwapchainPkt)) {
            SwapchainPkt p{};
            std::memcpy(&p, buf.data(), sizeof(p));
            std::lock_guard<std::mutex> lk(st.mtx);
            st.swapchains.push_back(SwapchainDesc{
                p.pid, p.gpu_va, p.size, p.img_id, p.width, p.height, p.fmt});
            if (st.swapchains.size() <= 8 || st.swapchains.size() == 16 || st.swapchains.size() == 32) {
                char msg[160];
                std::snprintf(msg, sizeof(msg), "Swapchain id=%u %ux%u fmt=%u va=0x%llx",
                              p.img_id, p.width, p.height, p.fmt,
                              static_cast<unsigned long long>(p.gpu_va));
                st.PushEventLocked(msg);
            }
        }
        break;
    case PktType::SubmitGpfifoChunk:
        if (buf.size() >= sizeof(GpfifoHeaderPkt)) {
            GpfifoHeaderPkt hdr{};
            std::memcpy(&hdr, buf.data(), sizeof(hdr));
            size_t avail_words = (buf.size() - sizeof(GpfifoHeaderPkt)) / 4U;
            if (hdr.dwords > avail_words) {
                hdr.dwords = static_cast<uint32_t>(avail_words);
            }
            const uint32_t* words =
                reinterpret_cast<const uint32_t*>(buf.data() + sizeof(GpfifoHeaderPkt));
            st.ProcessGpfifoChunk(hdr, words);
        }
        break;
    case PktType::Present: {
        std::lock_guard<std::mutex> lk(st.mtx);
        st.present_count++;
        if (buf.size() >= sizeof(PresentPkt)) {
            PresentPkt p{};
            std::memcpy(&p, buf.data(), sizeof(p));
            char msg[160];
            std::snprintf(msg, sizeof(msg), "Present #%llu pid=%llu img=%u frm=%u",
                          static_cast<unsigned long long>(st.present_count),
                          static_cast<unsigned long long>(p.pid), p.img_id, p.frame_idx);
            st.PushEventLocked(msg);
        } else {
            st.PushEventLocked("Present #" + std::to_string(st.present_count));
        }
        break;
    }
    case PktType::SemaphoreWrite:
        if (buf.size() >= sizeof(SemaphoreWritePkt)) {
            std::lock_guard<std::mutex> lk(st.mtx);
            st.sem_writes++;
        }
        break;
    case PktType::AllocObjCtx:
        if (buf.size() >= sizeof(AllocObjPkt)) {
            AllocObjPkt p{};
            std::memcpy(&p, buf.data(), sizeof(p));
            std::lock_guard<std::mutex> lk(st.mtx);
            st.alloc_obj_count++;
            ChannelPuller& ch = st.channels[{p.pid, p.fd}];
            ch.pid = p.pid;
            ch.fd = p.fd;
            ch.alloc_classes.push_back(p.class_num);
            int def_sub = GpuState::DefaultSubchannelForClass(p.class_num);
            if (def_sub >= 0 && ch.bound_class[def_sub] == 0U) {
                ch.bound_class[def_sub] = p.class_num & 0xFFFFU;
            }
            char msg[160];
            std::snprintf(msg, sizeof(msg), "AllocObj pid=%llu fd=%u class=0x%04x (%s)",
                          static_cast<unsigned long long>(p.pid), p.fd,
                          p.class_num & 0xFFFFU, GpuState::EngineName(p.class_num));
            Log("[gpu_host] %s\n", msg);
            st.PushEventLocked(msg);
        }
        break;
    case PktType::MemData:
        if (buf.size() >= sizeof(MemDataHeaderPkt)) {
            MemDataHeaderPkt hdr{};
            std::memcpy(&hdr, buf.data(), sizeof(hdr));
            const size_t avail = std::min<size_t>(hdr.size, buf.size() - sizeof(MemDataHeaderPkt));
            const uint8_t* data = buf.data() + sizeof(MemDataHeaderPkt);
            std::lock_guard<std::mutex> lk(st.mtx);
            st.mem_data_pkts++;
            st.mem_data_bytes += avail;
            st.pid_gpu_mem[hdr.pid].WriteBytes(hdr.gpu_va, data, avail);
            if (st.mem_data_pkts <= 8U) {
                char msg[160];
                std::snprintf(msg, sizeof(msg), "MemSync pid=%llu va=0x%llx sz=0x%zx",
                              static_cast<unsigned long long>(hdr.pid),
                              static_cast<unsigned long long>(hdr.gpu_va), avail);
                st.PushEventLocked(msg);
            }
        }
        break;
    default:
        break;
    }
}

void SocketServerThread(const std::string& sock_path, GpuState& st) {
    ::unlink(sock_path.c_str());
    int srv = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) {
        Log("[gpu_host] socket() failed: %s\n", std::strerror(errno));
        return;
    }

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (sock_path.size() >= sizeof(addr.sun_path)) {
        Log("[gpu_host] socket path too long: %s\n", sock_path.c_str());
        ::close(srv);
        return;
    }
    std::snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path.c_str());
    if (::bind(srv, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(srv, 4) != 0) {
        Log("[gpu_host] bind/listen(%s) failed: %s\n", sock_path.c_str(), std::strerror(errno));
        ::close(srv);
        return;
    }

    Log("[gpu_host] listening on %s\n", sock_path.c_str());

    while (g_running.load(std::memory_order_acquire)) {
        struct pollfd pfd{srv, POLLIN, 0};
        int pr = ::poll(&pfd, 1, 200);
        if (pr <= 0) continue;

        int cli = ::accept(srv, nullptr, nullptr);
        if (cli < 0) continue;
        int rcvbuf = 4 * 1024 * 1024;
        ::setsockopt(cli, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));
        g_client_fd.store(cli, std::memory_order_release);
        Log("[gpu_host] QEMU bridge connected (fd=%d)\n", cli);

        std::mutex q_mtx;
        std::condition_variable q_cv;
        std::deque<std::pair<uint32_t, std::vector<uint8_t>>> pkt_q;
        bool q_eof = false;
        std::thread worker([&]() {
            while (true) {
                std::pair<uint32_t, std::vector<uint8_t>> pkt;
                {
                    std::unique_lock<std::mutex> lk(q_mtx);
                    q_cv.wait(lk, [&]() { return !pkt_q.empty() || q_eof; });
                    if (pkt_q.empty()) break;
                    pkt = std::move(pkt_q.front());
                    pkt_q.pop_front();
                }
                HandlePacket(st, pkt.first, pkt.second);
            }
        });

        while (g_running.load(std::memory_order_acquire)) {
            uint32_t hdr[3]{};
            if (!ReadExact(cli, hdr, sizeof(hdr))) break;
            if (hdr[0] != kBridgeMagic || hdr[2] > 0x10000U) {
                Log("[gpu_host] bad packet magic=0x%08x len=%u\n", hdr[0], hdr[2]);
                break;
            }
            std::vector<uint8_t> payload(hdr[2]);
            if (hdr[2] > 0 && !ReadExact(cli, payload.data(), hdr[2])) break;
            {
                std::lock_guard<std::mutex> lk(q_mtx);
                pkt_q.emplace_back(hdr[1], std::move(payload));
            }
            q_cv.notify_one();
        }
        {
            std::lock_guard<std::mutex> lk(q_mtx);
            q_eof = true;
        }
        q_cv.notify_all();
        if (worker.joinable()) worker.join();
        {
            std::lock_guard<std::mutex> lk(g_tx_mtx);
            g_client_fd.store(-1, std::memory_order_release);
            ::close(cli);
        }
        Log("[gpu_host] QEMU bridge disconnected\n");
    }
    ::close(srv);
    ::unlink(sock_path.c_str());
}

void PushMmeInsn(std::vector<uint32_t>& out,
                 bool end,
                 uint32_t imm0, uint32_t out_m0, uint32_t out_e0,
                 uint32_t imm1, uint32_t out_m1, uint32_t out_e1) {
    uint64_t lo = 0;
    uint64_t hi = 0;
    auto set_bits = [&](uint32_t bit, uint32_t cnt, uint64_t v) {
        uint64_t mask = (1ULL << cnt) - 1ULL;
        v &= mask;
        if (bit + cnt <= 64U) {
            lo |= (v << bit);
        } else if (bit >= 64U) {
            hi |= (v << (bit - 64U));
        } else {
            uint32_t low_cnt = 64U - bit;
            lo |= (v << bit);
            hi |= (v >> low_cnt);
        }
    };
    set_bits(0, 1, end ? 1ULL : 0ULL);
    set_bits(15, 5, 24);
    set_bits(20, 5, 24);
    set_bits(25, 5, 24);
    set_bits(30, 16, imm0);

    set_bits(51, 5, 24);
    set_bits(56, 5, 24);
    set_bits(61, 5, 24);
    set_bits(66, 16, imm1);

    set_bits(82, 3, out_m0);
    set_bits(85, 4, out_e0);
    set_bits(89, 3, out_m1);
    set_bits(92, 4, out_e1);

    uint32_t bits0 = static_cast<uint32_t>(lo & 0xFFFFFFFFULL);
    uint32_t bits1 = static_cast<uint32_t>((lo >> 32) & 0xFFFFFFFFULL);
    uint32_t bits2 = static_cast<uint32_t>(hi & 0xFFFFFFFFULL);

    out.push_back(bits2);
    out.push_back(bits1);
    out.push_back(bits0);
}

Shader::Ampere::Instruction EncodeAmpereAld(uint32_t dst, uint32_t addr, uint32_t comps) {
    return {{0x00007321U | (dst << 16) | (255U << 24), 255U | (addr << 8), ((comps - 1U) << 10), 0U}};
}
Shader::Ampere::Instruction EncodeAmpereAst(uint32_t addr, uint32_t src, uint32_t comps) {
    return {{0x00007322U | (255U << 24), src | (addr << 8), 255U | ((comps - 1U) << 10), 0U}};
}
Shader::Ampere::Instruction EncodeAmpereMovCbuf(uint32_t dst, uint32_t bank, uint32_t byte_off) {
    return {{0x00007a02U | (dst << 16), (byte_off << 6) | (bank << 22), 0x00000f00U, 0U}};
}
Shader::Ampere::Instruction EncodeAmpereFadd(uint32_t dst, uint32_t ra, uint32_t rb) {
    return {{0x00007221U | (dst << 16) | (ra << 24), rb, 0U, 0U}};
}
Shader::Ampere::Instruction EncodeAmpereFmul(uint32_t dst, uint32_t ra, uint32_t rb) {
    return {{0x00007220U | (dst << 16) | (ra << 24), rb, (4U << 20), 0U}};
}
Shader::Ampere::Instruction EncodeAmpereTex2dRgba(uint32_t dst, uint32_t dst2, uint32_t u_reg, uint32_t v_reg, uint32_t cb_word) {
    return {{0x00007b60U | (dst << 16) | (u_reg << 24),
             v_reg | ((cb_word & 0x3FFFU) << 8) | (2U << 22) | (1U << 28) | (1U << 29),
             dst2 | (0xFU << 8) | (7U << 17),
             0U}};
}
Shader::Ampere::Instruction EncodeAmpereIpa(uint32_t dst, uint32_t attr_word) {
    return {{0x00007326U | (dst << 16), 255U, attr_word | (7U << 17), 0U}};
}
Shader::Ampere::Instruction EncodeAmpereExit() {
    return {{0x0000794dU, 0U, 0x03800000U, 0U}};
}

int RunSelfTest(VulkanRenderer& vk, const std::string& dump_ppm_path) {
    Log("[self-test] Starting Switch 2 MME64 + Compute + Texture(BL) + Indexed + Blend + Scissor self-test\n");
    if (!vk.pipeline_ready) {
        Log("[self-test] FAIL: Vulkan pipeline not ready\n");
        return 1;
    }

    const std::array<Shader::Ampere::Instruction, 3> compute_prog{{
        {{0x00007802U, 0x3f800000U, 0x00000f00U, 0x00000000U}}, // MOV R0, 1.0f
        {{0x00007918U, 0x00000000U, 0x00000000U, 0x00000000U}}, // NOP
        EncodeAmpereExit(),
    }};
    const std::array<Shader::Ampere::Instruction, 11> vs_prog{{
        EncodeAmpereAld(0, 0x80U, 4U),       // R0..R3 = in_pos
        EncodeAmpereAld(4, 0x90U, 4U),       // R4..R7 = in_col
        EncodeAmpereAld(8, 0xA0U, 4U),       // R8..R11 = in_uv
        EncodeAmpereMovCbuf(12, 0U, 0U),     // R12 = cb0[0]
        EncodeAmpereMovCbuf(13, 1U, 0U),     // R13 = cb1[0]
        EncodeAmpereFadd(0, 0U, 12U),        // R0 = pos.x + cb0[0]
        EncodeAmpereFmul(4, 4U, 13U),        // R4 = col.r * cb1[0]
        EncodeAmpereAst(0x70U, 0U, 4U),      // out_pos = R0..R3
        EncodeAmpereAst(0x80U, 4U, 4U),      // out_col = R4..R7
        EncodeAmpereAst(0x90U, 8U, 4U),      // out_uv  = R8..R11
        EncodeAmpereExit(),
    }};
    const std::array<Shader::Ampere::Instruction, 12> fs_tex_prog{{
        EncodeAmpereIpa(4, 0x20U),                 // R4 = in_col.r
        EncodeAmpereIpa(5, 0x21U),                 // R5 = in_col.g
        EncodeAmpereIpa(6, 0x22U),                 // R6 = in_col.b
        EncodeAmpereIpa(7, 0x23U),                 // R7 = in_col.a
        EncodeAmpereIpa(8, 0x24U),                 // R8 = in_uv.u
        EncodeAmpereIpa(9, 0x25U),                 // R9 = in_uv.v
        EncodeAmpereTex2dRgba(0, 2, 8U, 9U, 0U),   // R0..R3 = tex2D(cb2[0], R8..R9)
        EncodeAmpereFmul(0, 0U, 4U),               // R0..R3 *= R4..R7
        EncodeAmpereFmul(1, 1U, 5U),
        EncodeAmpereFmul(2, 2U, 6U),
        EncodeAmpereFmul(3, 3U, 7U),
        EncodeAmpereExit(),
    }};
    const std::array<Shader::Ampere::Instruction, 5> fs_solid_prog{{
        EncodeAmpereIpa(0, 0x20U),
        EncodeAmpereIpa(1, 0x21U),
        EncodeAmpereIpa(2, 0x22U),
        EncodeAmpereIpa(3, 0x23U),
        EncodeAmpereExit(),
    }};

    GpuState st;
    st.vk = &vk;
    constexpr uint64_t kPid = 999;
    auto& gm = st.pid_gpu_mem[kPid];

    // 1. Clear params for MME DmaReadFifoed @ 0x20000000
    const std::array<uint32_t, 5> dma_clear_vals{{
        std::bit_cast<uint32_t>(0.125f),
        std::bit_cast<uint32_t>(0.25f),
        std::bit_cast<uint32_t>(0.5f),
        std::bit_cast<uint32_t>(1.0f),
        0x3CU,
    }};
    gm.WriteBytes(0x20000000ULL, reinterpret_cast<const uint8_t*>(dma_clear_vals.data()), sizeof(dma_clear_vals));

    // 2. QMD @ 0x20010000 & Compute SASS @ 0x20020000
    std::array<uint32_t, 64> qmd{};
    qmd[12] = 4; qmd[13] = 2; qmd[14] = 1;
    qmd[18] = 8U << 16; qmd[19] = (1U << 16) | 4U;
    qmd[48] = 0x20020000U; qmd[49] = 0U;
    gm.WriteBytes(0x20010000ULL, reinterpret_cast<const uint8_t*>(qmd.data()), sizeof(qmd));
    gm.WriteBytes(0x20020000ULL, reinterpret_cast<const uint8_t*>(compute_prog.data()), sizeof(compute_prog));

    // 3. 3D Shaders (VS @ 0x20030000, FS_tex @ 0x20040000, FS_solid @ 0x20048000)
    std::array<uint8_t, 0x80> sph{};
    gm.WriteBytes(0x20030000ULL, sph.data(), sph.size());
    gm.WriteBytes(0x20030080ULL, reinterpret_cast<const uint8_t*>(vs_prog.data()), sizeof(vs_prog));
    gm.WriteBytes(0x20040000ULL, sph.data(), sph.size());
    gm.WriteBytes(0x20040080ULL, reinterpret_cast<const uint8_t*>(fs_tex_prog.data()), sizeof(fs_tex_prog));
    gm.WriteBytes(0x20048000ULL, sph.data(), sph.size());
    gm.WriteBytes(0x20048080ULL, reinterpret_cast<const uint8_t*>(fs_solid_prog.data()), sizeof(fs_solid_prog));

    // 4. Indexed base checkerboard quad (4 verts @ 0x20050000, 6 u16 idx @ 0x20052000)
    //    & alpha-blended overlay quad (4 verts @ 0x20054000)
    const std::array<VulkanRenderer::CompiledVertex, 4> base_quad{{
        {{-0.5f, -0.5f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        {{ 0.5f, -0.5f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{ 0.5f,  0.5f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 0.0f, 1.0f}},
        {{-0.5f,  0.5f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
    }};
    const std::array<uint16_t, 6> quad_idx{{0, 1, 2, 0, 2, 3}};
    const std::array<VulkanRenderer::CompiledVertex, 4> overlay_quad{{
        {{-0.5f, -0.5f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 0.5f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        {{ 0.5f, -0.5f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 0.5f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{ 0.5f,  0.5f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 0.5f}, {1.0f, 1.0f, 0.0f, 1.0f}},
        {{-0.5f,  0.5f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 0.5f}, {0.0f, 1.0f, 0.0f, 1.0f}},
    }};
    gm.WriteBytes(0x20050000ULL, reinterpret_cast<const uint8_t*>(base_quad.data()), sizeof(base_quad));
    gm.WriteBytes(0x20052000ULL, reinterpret_cast<const uint8_t*>(quad_idx.data()), sizeof(quad_idx));
    gm.WriteBytes(0x20054000ULL, reinterpret_cast<const uint8_t*>(overlay_quad.data()), sizeof(overlay_quad));

    // 5. CB0 (shift=0), CB1 (tint=1.0), CB2 (tex_handle=0), TIC[0] @ 0x20070000, 64x64 BL texture @ 0x20080000
    std::array<float, 64> cb0{}, cb1{};
    cb1[0] = 1.0f;
    std::array<uint32_t, 64> cb2{};
    cb2[0] = 0U;
    gm.WriteBytes(0x20060000ULL, reinterpret_cast<const uint8_t*>(cb0.data()), sizeof(cb0));
    gm.WriteBytes(0x20061000ULL, reinterpret_cast<const uint8_t*>(cb1.data()), sizeof(cb1));
    gm.WriteBytes(0x20062000ULL, reinterpret_cast<const uint8_t*>(cb2.data()), sizeof(cb2));

    std::array<uint32_t, 8> tic{};
    tic[0] = 0x08U | (2U << 7) | (2U << 10) | (2U << 13) | (2U << 16) |
             (2U << 19) | (3U << 22) | (4U << 25) | (5U << 28); // A8B8G8R8, RGBA swizzle
    tic[1] = 0x20080000U;
    tic[2] = (3U << 21); // header_version = BlockLinear
    tic[3] = 0U;         // block_height_log2 = 0 (1 GOB high)
    tic[4] = 63U | (1U << 23); // width-1=63, 2D
    tic[5] = 63U | (1U << 31); // height-1=63, normalized_coords=1
    gm.WriteBytes(0x20070000ULL, reinterpret_cast<const uint8_t*>(tic.data()), sizeof(tic));

    // Encode 64x64 RGBA8 2x2 quadrant checkerboard into Tegra BlockLinear (block_height_log2=0):
    // top-left & bottom-right = emerald (40,220,160,255), top-right & bottom-left = navy (20,60,120,255)
    std::vector<uint8_t> bl_tex(nx2::tex::TegraBlockLinearSize(64U * 4U, 64U, 0U), 0);
    const uint32_t gobs_x = (64U * 4U) / 64U;
    for (uint32_t y = 0; y < 64U; ++y) {
        const uint32_t block_y = y / 8U;
        for (uint32_t x = 0; x < 64U; ++x) {
            const bool bright = ((x < 32U) == (y < 32U));
            const uint8_t px[4] = {
                static_cast<uint8_t>(bright ? 40 : 20),
                static_cast<uint8_t>(bright ? 220 : 60),
                static_cast<uint8_t>(bright ? 160 : 120),
                255U,
            };
            const uint32_t bx = x * 4U;
            const size_t off = (static_cast<size_t>(block_y) * gobs_x + (bx / 64U)) * 512ULL +
                               nx2::tex::TegraGobByteOffset(bx, y);
            std::memcpy(bl_tex.data() + off, px, 4);
        }
    }
    gm.WriteBytes(0x20080000ULL, bl_tex.data(), bl_tex.size());

    std::vector<uint32_t> mme_words;
    PushMmeInsn(mme_words, false, 0x1154U, 5U, 3U, 0U, 0U, 4U);
    PushMmeInsn(mme_words, false, 0x0158U, 5U, 6U, 5U, 0U, 0U);
    PushMmeInsn(mme_words, false, 0x1360U, 5U, 3U, 0U, 0U, 4U);
    PushMmeInsn(mme_words, true,  0U,      0U, 3U, 0U, 0U, 4U);
    PushMmeInsn(mme_words, false, 0x0674U, 5U, 3U, 0U, 0U, 0U);
    PushMmeInsn(mme_words, true,  0x00ADU, 5U, 3U, 0U, 0U, 0U);
    PushMmeInsn(mme_words, false, 0x00AFU, 5U, 6U, 1U, 0U, 0U);

    auto mk_hdr = [](uint32_t mode, uint32_t count, uint32_t subch, uint32_t method) {
        return ((mode & 7U) << 29) | ((count & 0x1FFFU) << 16) | ((subch & 7U) << 13) | (method & 0x1FFFU);
    };

    std::vector<uint32_t> pb;
    pb.push_back(mk_hdr(0, 1, 0, 0x0000U)); pb.push_back(0x0000C797U);
    pb.push_back(mk_hdr(0, 1, 1, 0x0000U)); pb.push_back(0x0000C7C0U);

    pb.push_back(mk_hdr(0, 1, 0, 0x0045U)); pb.push_back(0U);
    pb.push_back(mk_hdr(3, static_cast<uint32_t>(mme_words.size()), 0, 0x0046U));
    pb.insert(pb.end(), mme_words.begin(), mme_words.end());
    pb.push_back(mk_hdr(0, 1, 0, 0x0047U)); pb.push_back(0U);
    pb.push_back(mk_hdr(0, 1, 0, 0x0048U)); pb.push_back(0U);
    pb.push_back(mk_hdr(0, 1, 0, 0x0047U)); pb.push_back(1U);
    pb.push_back(mk_hdr(0, 1, 0, 0x0048U)); pb.push_back(5U);

    pb.push_back(mk_hdr(5, 2, 0, 0x0E00U)); pb.push_back(0U); pb.push_back(0x20000000U);
    pb.push_back(mk_hdr(0, 1, 1, 0x0E02U)); pb.push_back(0x200100U);

    // TIC pool @ 0x20070000 (0x055D..0x055F)
    pb.push_back(mk_hdr(1, 3, 0, 0x055DU)); pb.push_back(0U); pb.push_back(0x20070000U); pb.push_back(16U);

    // Bind VS @ 0x20030000 & FS_tex @ 0x20040000
    pb.push_back(mk_hdr(1, 2, 0, 0x0815U)); pb.push_back(0U); pb.push_back(0x20030000U);
    pb.push_back(mk_hdr(0, 1, 0, 0x0850U)); pb.push_back(1U);
    pb.push_back(mk_hdr(1, 2, 0, 0x0855U)); pb.push_back(0U); pb.push_back(0x20040000U);

    // Bind CB0, CB1, CB2
    pb.push_back(mk_hdr(1, 4, 0, 0x08E0U)); pb.push_back(256U); pb.push_back(0U); pb.push_back(0x20060000U); pb.push_back(0U);
    pb.push_back(mk_hdr(0, 1, 0, 0x090CU)); pb.push_back(0x01U);
    pb.push_back(mk_hdr(1, 4, 0, 0x08E0U)); pb.push_back(256U); pb.push_back(0U); pb.push_back(0x20061000U); pb.push_back(0U);
    pb.push_back(mk_hdr(0, 1, 0, 0x090CU)); pb.push_back(0x11U);
    pb.push_back(mk_hdr(1, 4, 0, 0x08E0U)); pb.push_back(256U); pb.push_back(0U); pb.push_back(0x20062000U); pb.push_back(0U);
    pb.push_back(mk_hdr(0, 1, 0, 0x0924U)); pb.push_back(0x21U);

    // Indexed draw 1: textured checkerboard quad (stride=48 @ 0x20050000, U16 indices @ 0x20052000)
    pb.push_back(mk_hdr(1, 3, 0, 0x0700U)); pb.push_back(0x1030U); pb.push_back(0U); pb.push_back(0x20050000U);
    pb.push_back(mk_hdr(1, 7, 0, 0x05F2U));
    pb.push_back(0U); pb.push_back(0x20052000U); pb.push_back(0U); pb.push_back(0x20052FFFU);
    pb.push_back(1U); pb.push_back(0U); pb.push_back(6U);

    // Draw 2: Alpha-blended + Scissor-clipped red overlay inside x=[500..780], y=[280..440]
    pb.push_back(mk_hdr(0, 1, 0, 0x04D8U)); pb.push_back(1U);
    pb.push_back(mk_hdr(1, 3, 0, 0x0380U)); pb.push_back(1U); pb.push_back((780U << 16) | 500U); pb.push_back((440U << 16) | 280U);
    pb.push_back(mk_hdr(1, 2, 0, 0x0855U)); pb.push_back(0U); pb.push_back(0x20048000U);
    pb.push_back(mk_hdr(1, 3, 0, 0x0700U)); pb.push_back(0x1030U); pb.push_back(0U); pb.push_back(0x20054000U);
    pb.push_back(mk_hdr(1, 7, 0, 0x05F2U));
    pb.push_back(0U); pb.push_back(0x20052000U); pb.push_back(0U); pb.push_back(0x20052FFFU);
    pb.push_back(1U); pb.push_back(0U); pb.push_back(6U);

    GpfifoHeaderPkt gh{};
    gh.pid = kPid;
    gh.gpu_addr = 0x1000000ULL;
    gh.fd = 1;
    gh.dwords = static_cast<uint32_t>(pb.size());
    st.ProcessGpfifoChunk(gh, pb.data());

    const auto& ch = st.channels.at({kPid, 1});
    if (ch.mme_words_uploaded != mme_words.size() || ch.mme_macros_bound != 2 ||
        ch.mme_calls != 1 || ch.mme_dma_reads != 1 || ch.mme_errors != 0 ||
        ch.compute_mme_calls != 1 || ch.compute_mme_errors != 0 || ch.compute_launches != 1 ||
        st.shaders_lowered_ok < 4 || st.shaders_spirv_ok < 3 || st.shaders_lowered_err != 0 ||
        vk.vk_clears != 1 || vk.vk_compiled_draws != 2 || vk.vk_indexed_draws != 2 || vk.vk_tex_uploads != 1) {
        Log("[self-test] FAIL counters: mme3d=%llu(dma=%llu err=%llu) comp=%llu(launch=%llu err=%llu) "
            "sass=%llu spv=%llu err=%llu clr=%llu compiled=%llu indexed=%llu tex=%llu\n",
            static_cast<unsigned long long>(ch.mme_calls),
            static_cast<unsigned long long>(ch.mme_dma_reads),
            static_cast<unsigned long long>(ch.mme_errors),
            static_cast<unsigned long long>(ch.compute_mme_calls),
            static_cast<unsigned long long>(ch.compute_launches),
            static_cast<unsigned long long>(ch.compute_mme_errors),
            static_cast<unsigned long long>(st.shaders_lowered_ok),
            static_cast<unsigned long long>(st.shaders_spirv_ok),
            static_cast<unsigned long long>(st.shaders_lowered_err),
            static_cast<unsigned long long>(vk.vk_clears),
            static_cast<unsigned long long>(vk.vk_compiled_draws),
            static_cast<unsigned long long>(vk.vk_indexed_draws),
            static_cast<unsigned long long>(vk.vk_tex_uploads));
        return 1;
    }

    std::vector<uint32_t> fb;
    if (!vk.Readback(fb) || fb.size() != static_cast<size_t>(kFbWidth) * kFbHeight) {
        Log("[self-test] FAIL: Vulkan Readback failed\n");
        return 1;
    }

    auto near_rgb = [](uint32_t px, int er, int eg, int eb, int tol) {
        int r = static_cast<int>((px >> 16) & 0xFFU);
        int g = static_cast<int>((px >> 8) & 0xFFU);
        int b = static_cast<int>(px & 0xFFU);
        return std::abs(r - er) <= tol && std::abs(g - eg) <= tol && std::abs(b - eb) <= tol;
    };
    const uint32_t corner = fb[static_cast<size_t>(10) * kFbWidth + 10];
    const uint32_t q_bright = fb[static_cast<size_t>(220) * kFbWidth + 420];
    const uint32_t q_dark = fb[static_cast<size_t>(220) * kFbWidth + 860];
    const uint32_t blended_bright = fb[static_cast<size_t>(300) * kFbWidth + 560];
    const uint32_t outside_scissor = fb[static_cast<size_t>(480) * kFbWidth + 420];
    if (!near_rgb(corner, 32, 64, 128, 3) ||
        !near_rgb(q_bright, 40, 220, 160, 4) ||
        !near_rgb(q_dark, 20, 60, 120, 4) ||
        !near_rgb(blended_bright, 148, 110, 80, 5) ||
        !near_rgb(outside_scissor, 20, 60, 120, 4)) {
        Log("[self-test] FAIL pixels: corner=0x%08x q_bright=0x%08x q_dark=0x%08x blended=0x%08x outside=0x%08x\n",
            corner, q_bright, q_dark, blended_bright, outside_scissor);
        return 1;
    }
    Log("[self-test] Pixels verified: corner=0x%08x bright=0x%08x dark=0x%08x blend=0x%08x outside=0x%08x "
        "(sass=4 spv=3 indexed=2 tex=1)\n",
        corner, q_bright, q_dark, blended_bright, outside_scissor);

    if (!dump_ppm_path.empty()) {
        std::vector<uint32_t> disp;
        RenderFrame(disp, vk, st);
        bool ok = WritePpm(dump_ppm_path, disp);
        Log("[self-test] WritePpm(%s): %s\n", dump_ppm_path.c_str(), ok ? "OK" : "FAIL");
        if (!ok) return 1;
    }

    if (vk.astc_ldr_supported) {
        static constexpr std::array<uint8_t, 16> kAstcVoidCyan{
            0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
            0x00, 0x20, 0x00, 0xE0, 0xFF, 0xFF, 0xFF, 0xFF};
        std::vector<uint8_t> astc_blocks(16U * 16U, 0);
        for (size_t i = 0; i < 16U; ++i) {
            std::memcpy(astc_blocks.data() + i * 16U, kAstcVoidCyan.data(), 16U);
        }
        const VkComponentMapping id_swz{
            VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G,
            VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_A};
        if (!vk.UploadTextureEx(0xA57C4401ULL, 16U, 16U, VK_FORMAT_ASTC_4x4_UNORM_BLOCK,
                                astc_blocks.data(), astc_blocks.size(), id_swz)) {
            Log("[self-test] FAIL: ASTC 4x4 UploadTextureEx failed\n");
            return 1;
        }
        if (!vk.ClearColor(0.0f, 0.0f, 0.0f, 1.0f)) {
            Log("[self-test] FAIL: ASTC ClearColor failed\n");
            return 1;
        }
        const auto vs_it = st.compiled_spirv.find(st.ShaderCacheKey(kPid, 0x20030000ULL, 0ULL));
        const auto fs_it = st.compiled_spirv.find(st.ShaderCacheKey(kPid, 0x20040000ULL, 1ULL));
        if (vs_it == st.compiled_spirv.end() || fs_it == st.compiled_spirv.end()) {
            Log("[self-test] FAIL: missing compiled shaders for ASTC test\n");
            return 1;
        }
        const std::array<VulkanRenderer::CompiledVertex, 4> top_quad{{
            {{-0.5f, 0.2f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
            {{ 0.5f, 0.2f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
            {{ 0.5f, 0.8f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 0.0f, 1.0f}},
            {{-0.5f, 0.8f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
        }};
        const std::array<uint32_t, 6> qidx{0, 1, 2, 0, 2, 3};
        std::vector<float> test_cb(VulkanRenderer::kCbTotalFloats, 0.0f);
        test_cb[VulkanRenderer::kCbBankFloats] = 1.0f;
        if (!vk.DrawCompiled(0xA57C4401ULL, vs_it->second.words, fs_it->second.words,
                             top_quad.data(), 4U, test_cb.data(), nullptr,
                             qidx.data(), 6U, false, 0U, 0U, kFbWidth, kFbHeight,
                             0U, 0U, kFbWidth, kFbHeight, test_cb.data(), nullptr, true)) {
            Log("[self-test] FAIL: ASTC DrawCompiled(flip_y=true) failed\n");
            return 1;
        }
        std::vector<uint32_t> astc_fb;
        if (!vk.Readback(astc_fb) || astc_fb.size() != static_cast<size_t>(kFbWidth) * kFbHeight) {
            Log("[self-test] FAIL: ASTC Readback failed\n");
            return 1;
        }
        const uint32_t top_px = astc_fb[static_cast<size_t>(180) * kFbWidth + 640];
        const uint32_t bot_px = astc_fb[static_cast<size_t>(540) * kFbWidth + 640];
        if (!near_rgb(top_px, 32, 224, 255, 6) || !near_rgb(bot_px, 0, 0, 0, 3)) {
            Log("[self-test] FAIL ASTC+flip_y pixels: top=0x%08x bot=0x%08x\n", top_px, bot_px);
            return 1;
        }
        Log("[self-test] ASTC 4x4 + flip_y verified: top=0x%08x bot=0x%08x\n", top_px, bot_px);
    }

    Log("[self-test] ALL CHECKS PASSED\n");
    return 0;
}

} // namespace
} // namespace nx2

int main(int argc, char** argv) {
    using namespace nx2;

    std::string sock_path = "/tmp/nxboot/nx2_gpu.sock";
    std::string input_file_path;
    std::string log_path;
    std::string dump_ppm_path;
    bool use_window = false;
    bool self_test = false;
    const auto default_cache_dir = []() -> std::string {
        if (const char* xdg = std::getenv("XDG_CACHE_HOME"); xdg && xdg[0] != '\0') {
            return std::string(xdg) + "/nx2_gpu_host/spirv";
        }
        if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
            return std::string(home) + "/.cache/nx2_gpu_host/spirv";
        }
        return "/tmp/nx2_gpu_host_cache";
    }();
    bool spirv_cache_on = true;
    std::string spirv_cache_dir = default_cache_dir;
    bool pipeline_cache_on = true;
    std::string pipeline_cache_dir = default_cache_dir;

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--sock" && i + 1 < argc) sock_path = argv[++i];
        else if (a == "--log" && i + 1 < argc) log_path = argv[++i];
        else if (a == "--dump-ppm" && i + 1 < argc) dump_ppm_path = argv[++i];
        else if (a == "--window") use_window = true;
        else if (a == "--headless") use_window = false;
        else if (a == "--self-test") self_test = true;
        else if (a == "--spirv-cache" && i + 1 < argc) spirv_cache_dir = argv[++i];
        else if (a == "--input-file" && i + 1 < argc) input_file_path = argv[++i];
        else if (a == "--no-spirv-cache") spirv_cache_on = false;
        else if (a == "--pipeline-cache" && i + 1 < argc) pipeline_cache_dir = argv[++i];
        else if (a == "--no-pipeline-cache") pipeline_cache_on = false;
    }

    if (!log_path.empty()) {
        g_log = std::fopen(log_path.c_str(), "w");
    }

    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);
    std::signal(SIGPIPE, SIG_IGN);

    VulkanRenderer vk;
    if (pipeline_cache_on && !pipeline_cache_dir.empty()) {
        std::error_code pec;
        std::filesystem::create_directories(pipeline_cache_dir, pec);
        if (!pec) {
            vk.SetPipelineCachePath(pipeline_cache_dir + "/pipeline.cache");
        }
    }
    vk.Init();

    if (self_test) {
        int rc = RunSelfTest(vk, dump_ppm_path);
        if (g_log) std::fclose(g_log);
        return rc;
    }

    GpuState state;
    state.vk = &vk;
    if (spirv_cache_on) {
        state.spirv_cache.Enable(spirv_cache_dir);
    }
    Log("[gpu_host] SPIR-V disk cache enabled=%u dir=%s\n",
        state.spirv_cache.enabled ? 1U : 0U, spirv_cache_dir.c_str());

    if (!input_file_path.empty()) {
        std::thread([path = input_file_path] {
            /* Wait until the QEMU bridge client is connected. */
            while (g_client_fd.load(std::memory_order_acquire) < 0) {
                if (g_running.load()) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            std::ifstream in(path);
            if (!in) { Log("[input-file] cannot open %s\n", path.c_str()); return; }
            std::string line;
            while (std::getline(in, line) && !g_running.load()) {
                if (line.empty() || line[0] == '#') continue;
                std::istringstream ls(line);
                std::string op;
                ls >> op;
                auto upper = op;
                for (auto &c : upper) c = (char)toupper((unsigned char)c);
                if (op == "sleep") {
                    int ms = 0; ls >> ms;
                    for (int s = 0; s < ms && !g_running.load(); s += 50) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    }
                } else if (op == "tap") {
                    int x = 0, y = 0, hold = 180; ls >> x >> y; ls >> hold;
                    uint32_t pk_down = 0x80000000U | ((uint32_t)y << 16) | (uint32_t)x;
                    SendInputPacket(0, 0, 0, pk_down);
                    for (int s = 0; s < hold && !g_running.load(); s += 50) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    }
                    SendInputPacket(0, 0, 0, 0U);
                } else if (op == "press") {
                    std::string btn; ls >> btn;
                    for (auto &c : btn) c = (char)toupper((unsigned char)c);
                    uint64_t mask = 0;
                    if (btn == "A") mask = 1ULL << 9;
                    else if (btn == "B") mask = 1ULL << 8;
                    else if (btn == "X") mask = 1ULL << 10;
                    else if (btn == "Y") mask = 1ULL << 11;
                    else if (btn == "UP") mask = 1ULL << 4;
                    else if (btn == "DOWN") mask = 1ULL << 5;
                    else if (btn == "LEFT") mask = 1ULL << 6;
                    else if (btn == "RIGHT") mask = 1ULL << 7;
                    else if (btn == "PLUS") mask = 1ULL << 13;
                    else if (btn == "MINUS") mask = 1ULL << 12;
                    else if (btn == "HOME") mask = 1ULL << 27;
                    int hold = 200; ls >> hold;
                    SendInputPacket(mask, 0, 0, 0U);
                    for (int s = 0; s < hold && !g_running.load(); s += 50) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    }
                    SendInputPacket(0, 0, 0, 0U);
                }
            }
        }).detach();
    }
    std::vector<uint32_t> fb(static_cast<size_t>(kFbWidth) * kFbHeight, 0xFF101622U);

    Display* x11_dpy = nullptr;
    Window x11_win = 0;
    GC x11_gc = nullptr;
    XImage* x11_img = nullptr;
    if (use_window) {
        x11_dpy = XOpenDisplay(nullptr);
        if (x11_dpy) {
            int scr = DefaultScreen(x11_dpy);
            x11_win = XCreateSimpleWindow(x11_dpy, RootWindow(x11_dpy, scr), 40, 40,
                                          kFbWidth, kFbHeight, 0,
                                          BlackPixel(x11_dpy, scr), BlackPixel(x11_dpy, scr));
            XStoreName(x11_dpy, x11_win, "NX2 Hybrid HLE GPU (GA10F + MME64 + SPIR-V + Vulkan)");
            XSelectInput(x11_dpy, x11_win,
                         ExposureMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask |
                         ButtonPressMask | ButtonReleaseMask | Button1MotionMask);
            XMapWindow(x11_dpy, x11_win);
            x11_gc = DefaultGC(x11_dpy, scr);
            x11_img = XCreateImage(x11_dpy, DefaultVisual(x11_dpy, scr),
                                   static_cast<unsigned>(DefaultDepth(x11_dpy, scr)),
                                   ZPixmap, 0, reinterpret_cast<char*>(fb.data()),
                                   kFbWidth, kFbHeight, 32,
                                   static_cast<int>(kFbWidth * 4U));
            Log("[display] opened X11 window %ux%u\n", kFbWidth, kFbHeight);
        } else {
            Log("[display] XOpenDisplay failed, continuing headless\n");
        }
    }

    std::thread srv_thread(SocketServerThread, sock_path, std::ref(state));

    uint64_t x11_btns = 0;
    bool x11_touch_down = false;
    int x11_touch_x = 0;
    int x11_touch_y = 0;
    uint64_t last_ppm_ms = 0ULL;
    while (g_running.load(std::memory_order_acquire)) {
        state.FlushSettledFrame(400ULL);
        bool should_present = false;
        {
            std::lock_guard<std::mutex> lk(state.mtx);
            should_present = state.dirty_fb ||
                             (state.has_front_fb && state.hud_dirty &&
                              (NowMs() - state.last_hud_present_ms) >= 250ULL);
        }
        if (should_present) {
            RenderFrame(fb, vk, state, false);
            if (x11_dpy && x11_img) {
                XPutImage(x11_dpy, x11_win, x11_gc, x11_img, 0, 0, 0, 0, kFbWidth, kFbHeight);
                XFlush(x11_dpy);
            }
            if (!dump_ppm_path.empty() && (NowMs() - last_ppm_ms) >= 500ULL) {
                WritePpm(dump_ppm_path, fb);
                last_ppm_ms = NowMs();
            }
        }
        if (x11_dpy) {
            bool input_changed = false;
            while (XPending(x11_dpy) > 0) {
                XEvent ev;
                XNextEvent(x11_dpy, &ev);
                if (ev.type == Expose && x11_img) {
                    XPutImage(x11_dpy, x11_win, x11_gc, x11_img, 0, 0, 0, 0, kFbWidth, kFbHeight);
                } else if (ev.type == KeyPress || ev.type == KeyRelease) {
                    KeySym ks = XLookupKeysym(&ev.xkey, 0);
                    uint64_t bit = 0;
                    switch (ks) {
                    case XK_z: case XK_Return: case XK_space: bit = (1ULL << 0); break;  // A
                    case XK_x: case XK_BackSpace:             bit = (1ULL << 1); break;  // B
                    case XK_c:                                bit = (1ULL << 2); break;  // X
                    case XK_v:                                bit = (1ULL << 3); break;  // Y
                    case XK_Escape:                           bit = (1ULL << 10); break; // Plus
                    case XK_a: case XK_Left:                  bit = (1ULL << 12); break; // Left
                    case XK_w: case XK_Up:                    bit = (1ULL << 13); break; // Up
                    case XK_d: case XK_Right:                 bit = (1ULL << 14); break; // Right
                    case XK_s: case XK_Down:                  bit = (1ULL << 15); break; // Down
                    default: break;
                    }
                    if (bit != 0ULL) {
                        if (ev.type == KeyPress) x11_btns |= bit;
                        else x11_btns &= ~bit;
                        input_changed = true;
                    }
                } else if (ev.type == ButtonPress && ev.xbutton.button == Button1) {
                    x11_touch_down = true;
                    x11_touch_x = std::clamp(ev.xbutton.x, 0, static_cast<int>(kFbWidth - 1));
                    x11_touch_y = std::clamp(ev.xbutton.y, 0, static_cast<int>(kFbHeight - 1));
                    input_changed = true;
                } else if (ev.type == ButtonRelease && ev.xbutton.button == Button1) {
                    x11_touch_down = false;
                    x11_touch_x = std::clamp(ev.xbutton.x, 0, static_cast<int>(kFbWidth - 1));
                    x11_touch_y = std::clamp(ev.xbutton.y, 0, static_cast<int>(kFbHeight - 1));
                    input_changed = true;
                } else if (ev.type == MotionNotify && x11_touch_down) {
                    const int nx = std::clamp(ev.xmotion.x, 0, static_cast<int>(kFbWidth - 1));
                    const int ny = std::clamp(ev.xmotion.y, 0, static_cast<int>(kFbHeight - 1));
                    if (nx != x11_touch_x || ny != x11_touch_y) {
                        x11_touch_x = nx;
                        x11_touch_y = ny;
                        input_changed = true;
                    }
                }
            }
            if (input_changed) {
                const uint32_t touch_packed =
                    (x11_touch_down ? 0x80000000U : 0U) |
                    ((static_cast<uint32_t>(x11_touch_y) & 0x7FFFU) << 16) |
                    (static_cast<uint32_t>(x11_touch_x) & 0xFFFFU);
                SendInputPacket(x11_btns, 0, 0, touch_packed);
            }
        }
        ::usleep(16000);
    }

    RenderFrame(fb, vk, state, true);
    if (!dump_ppm_path.empty()) {
        bool ok = WritePpm(dump_ppm_path, fb);
        Log("[display] dump PPM %s: %s\n", dump_ppm_path.c_str(), ok ? "OK" : "FAIL");
    }

    {
        std::lock_guard<std::mutex> lk(state.mtx);
        for (auto& [key, ch] : state.channels) {
            state.FlushMacroLocked(ch);
        }
        Log("[gpu_host] SUMMARY: pkts=%llu reg_mem=%llu map_va=%llu alloc_obj=%llu "
            "mem_pkts=%llu(%llu B) swapchains=%zu gpfifo_chunks=%llu gpfifo_dwords=%llu "
            "sem_writes=%llu presents=%llu shaders(disc=%llu ok=%llu spv=%llu err=%llu insns=%llu) "
            "vk(clr=%llu drw=%llu compiled=%llu indexed=%llu tex=%llu)\n",
            static_cast<unsigned long long>(state.total_packets),
            static_cast<unsigned long long>(state.reg_mem_count),
            static_cast<unsigned long long>(state.map_va_count),
            static_cast<unsigned long long>(state.alloc_obj_count),
            static_cast<unsigned long long>(state.mem_data_pkts),
            static_cast<unsigned long long>(state.mem_data_bytes),
            state.swapchains.size(),
            static_cast<unsigned long long>(state.gpfifo_chunks),
            static_cast<unsigned long long>(state.gpfifo_dwords),
            static_cast<unsigned long long>(state.sem_writes),
            static_cast<unsigned long long>(state.present_count),
            static_cast<unsigned long long>(state.shaders_discovered),
            static_cast<unsigned long long>(state.shaders_lowered_ok),
            static_cast<unsigned long long>(state.shaders_spirv_ok),
            static_cast<unsigned long long>(state.shaders_lowered_err),
            static_cast<unsigned long long>(state.shaders_maxwell_insns),
            static_cast<unsigned long long>(vk.vk_clears),
            static_cast<unsigned long long>(vk.vk_draws),
            static_cast<unsigned long long>(vk.vk_compiled_draws),
            static_cast<unsigned long long>(vk.vk_indexed_draws),
            static_cast<unsigned long long>(vk.vk_tex_uploads));
        Log("[gpu_host] shader-cache enabled=%u hits=%llu miss=%llu neg=%llu stores=%llu load_err=%llu compile_us_total=%llu\n",
            state.spirv_cache.enabled ? 1U : 0U,
            static_cast<unsigned long long>(state.spirv_cache.hits),
            static_cast<unsigned long long>(state.spirv_cache.misses),
            static_cast<unsigned long long>(state.spirv_cache.neg_hits),
            static_cast<unsigned long long>(state.spirv_cache.stores),
            static_cast<unsigned long long>(state.spirv_cache.load_errors),
            static_cast<unsigned long long>(state.spirv_compile_us));
        for (const auto& [key, ch] : state.channels) {
            Log("[gpu_host]   CH pid=%llu fd=%u dwords=%llu methods=%llu "
                "mme3d(up=%llu bnd=%llu call=%llu emit=%llu dma_rd=%llu err=%llu) "
                "comp(mme=%llu emit=%llu launch=%llu err=%llu) "
                "clr=%llu draw=%llu i2m=%llu dma=%llu sem=%llu cls=[%x,%x,%x,%x,%x]\n",
                static_cast<unsigned long long>(ch.pid), ch.fd,
                static_cast<unsigned long long>(ch.total_dwords),
                static_cast<unsigned long long>(ch.total_methods),
                static_cast<unsigned long long>(ch.mme_words_uploaded),
                static_cast<unsigned long long>(ch.mme_macros_bound),
                static_cast<unsigned long long>(ch.mme_calls),
                static_cast<unsigned long long>(ch.mme_emits),
                static_cast<unsigned long long>(ch.mme_dma_reads),
                static_cast<unsigned long long>(ch.mme_errors),
                static_cast<unsigned long long>(ch.compute_mme_calls),
                static_cast<unsigned long long>(ch.compute_mme_emits),
                static_cast<unsigned long long>(ch.compute_launches),
                static_cast<unsigned long long>(ch.compute_mme_errors),
                static_cast<unsigned long long>(ch.clears),
                static_cast<unsigned long long>(ch.threed_draws),
                static_cast<unsigned long long>(ch.i2m_launches),
                static_cast<unsigned long long>(ch.dma_launches),
                static_cast<unsigned long long>(ch.sem_releases),
                ch.bound_class[0], ch.bound_class[1], ch.bound_class[2],
                ch.bound_class[3], ch.bound_class[4]);
            std::vector<std::pair<uint32_t, uint64_t>> hist(ch.method_hist.begin(), ch.method_hist.end());
            std::sort(hist.begin(), hist.end(),
                      [](const auto& a, const auto& b) { return a.second > b.second; });
            std::string top;
            for (size_t i = 0; i < std::min<size_t>(10, hist.size()); i++) {
                char buf[48];
                uint32_t s = hist[i].first >> 16;
                uint32_t m = hist[i].first & 0xFFFFU;
                std::snprintf(buf, sizeof(buf), " sub%u:0x%04x=%llu",
                              s, m, static_cast<unsigned long long>(hist[i].second));
                top += buf;
            }
            if (!top.empty()) {
                Log("[gpu_host]     top methods:%s\n", top.c_str());
            }
            std::string other;
            size_t other_cnt = 0;
            for (const auto& kv : hist) {
                const uint32_t s = kv.first >> 16;
                if (s >= 2U && s <= 5U) {
                    char buf[48];
                    const uint32_t m = kv.first & 0xFFFFU;
                    std::snprintf(buf, sizeof(buf), " sub%u:0x%04x=%llu",
                                  s, m, static_cast<unsigned long long>(kv.second));
                    other += buf;
                    if (++other_cnt >= 20U) break;
                }
            }
            if (!other.empty()) {
                Log("[gpu_host]     other subch:%s\n", other.c_str());
            }
        }
    }

    if (srv_thread.joinable()) srv_thread.join();
    if (x11_img) {
        x11_img->data = nullptr;
        XDestroyImage(x11_img);
    }
    if (x11_dpy) XCloseDisplay(x11_dpy);
    if (g_log) std::fclose(g_log);
    return 0;
}
