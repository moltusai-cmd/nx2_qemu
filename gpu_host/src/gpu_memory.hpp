// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace nx2 {

struct GpuMemorySpace {
    static constexpr size_t kPageSize = 4096;
    static constexpr uint64_t kPageMask = ~0xFFFULL;

    std::unordered_map<uint64_t, std::array<uint8_t, kPageSize>> pages;
    uint64_t bytes_written = 0;

    void WriteBytes(uint64_t gpu_va, const uint8_t* src, size_t len) {
        if (!src || len == 0) {
            return;
        }
        size_t done = 0;
        while (done < len) {
            const uint64_t cur = gpu_va + done;
            const uint64_t page_base = cur & kPageMask;
            const size_t page_off = static_cast<size_t>(cur & 0xFFFULL);
            const size_t n = std::min(len - done, kPageSize - page_off);
            auto& page = pages[page_base];
            std::memcpy(page.data() + page_off, src + done, n);
            done += n;
        }
        bytes_written += len;
    }

    bool HasPage(uint64_t gpu_va) const {
        return pages.find(gpu_va & kPageMask) != pages.end();
    }

    size_t PageCount() const {
        return pages.size();
    }

    bool ReadBytes(uint64_t gpu_va, uint8_t* dst, size_t len) const {
        if (!dst || len == 0) {
            return true;
        }
        if (!HasPage(gpu_va)) {
            std::memset(dst, 0, len);
            return false;
        }
        size_t done = 0;
        while (done < len) {
            const uint64_t cur = gpu_va + done;
            const uint64_t page_base = cur & kPageMask;
            const size_t page_off = static_cast<size_t>(cur & 0xFFFULL);
            const size_t n = std::min(len - done, kPageSize - page_off);
            auto it = pages.find(page_base);
            if (it != pages.end()) {
                std::memcpy(dst + done, it->second.data() + page_off, n);
            } else {
                std::memset(dst + done, 0, n);
            }
            done += n;
        }
        return true;
    }

    uint32_t ReadU32(uint64_t gpu_va, bool* ok = nullptr) const {
        uint8_t b[4]{};
        const bool present = ReadBytes(gpu_va, b, sizeof(b));
        if (ok) {
            *ok = present;
        }
        uint32_t v = 0;
        std::memcpy(&v, b, sizeof(v));
        return v;
    }
};

} // namespace nx2
