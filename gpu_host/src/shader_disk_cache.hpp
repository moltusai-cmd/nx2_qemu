// SPDX-License-Identifier: GPL-3.0-or-later
// Persistent on-disk cache for the Maxwell -> SPIR-V compiler output.
//
// The compiler runs on the host CPU every time a guest PSO is discovered.  On
// a cold boot that work happens exactly when the guest is also busy booting,
// so it is worth caching: the cache key is a content hash of the *lowered
// Maxwell instruction stream*, which is stable across boots (unlike the shader
// virtual address / pid), so a warm cache serves the same shaders next boot.
//
// Compile failures are cached too (as negative markers): a shader the compiler
// cannot handle yet (e.g. the unsupported 0xe250 BRX family) would otherwise be
// lowered and re-attempted on every boot.

#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "maxwell_to_spirv.hpp"

namespace nx2::cache {

// Bump whenever maxwell_to_spirv.hpp semantics change, so stale entries and
// stale negative markers are ignored.
constexpr uint32_t kSpirvCacheRev = 4;
constexpr uint32_t kEntryMagic = 0x31565053u;  // "SPV1"

inline uint64_t HashInsns(std::span<const uint64_t> insns, bool is_fragment) {
    uint64_t h = 1469598103934665603ULL;  // FNV-1a 64
    for (uint64_t w : insns) {
        for (int i = 0; i < 8; i++) {
            h ^= (w >> (i * 8)) & 0xFFULL;
            h *= 1099511628211ULL;
        }
    }
    h ^= static_cast<uint64_t>(is_fragment ? 1U : 0U) << 1;
    h ^= static_cast<uint64_t>(kSpirvCacheRev) << 8;
    h ^= insns.size();
    return h;
}

class SpirvDiskCache {
  public:
    bool enabled = false;
    // Load() counts hits/load_errors without mutating the cache contents.
    mutable uint64_t hits = 0;
    mutable uint64_t misses = 0;
    mutable uint64_t neg_hits = 0;
    uint64_t stores = 0;
    mutable uint64_t load_errors = 0;

    void Enable(const std::string& dir) {
        dir_ = dir;
        enabled = true;
        std::error_code ec;
        std::filesystem::create_directories(dir_, ec);
        if (ec) {
            enabled = false;
        }
    }

    std::string path() const { return dir_; }

    bool Load(uint64_t key, nx2::spv::CompiledSpirv* out) const {
        if (!enabled) {
            return false;
        }
        std::FILE* f = std::fopen(File(key, "").c_str(), "rb");
        if (!f) {
            return false;
        }
        uint32_t magic = 0, nwords = 0;
        uint8_t flags[8]{};
        int32_t i32[8]{};
        uint32_t u32[10]{};
        bool ok = std::fread(&magic, 4, 1, f) == 1 && magic == kEntryMagic &&
                  std::fread(&nwords, 4, 1, f) == 1 && nwords > 0 && nwords < (1u << 20) &&
                  std::fread(flags, sizeof(flags), 1, f) == 1 &&
                  std::fread(i32, sizeof(i32), 1, f) == 1 &&
                  std::fread(u32, sizeof(u32), 1, f) == 1;
        std::vector<uint32_t> words(nwords);
        if (ok && std::fread(words.data(), 4, nwords, f) != nwords) {
            ok = false;
        }
        std::fclose(f);
        if (!ok) {
            load_errors++;
            return false;
        }
        out->words = std::move(words);
        out->uses_texture = flags[0] != 0;
        out->uses_tex_b = flags[1] != 0;
        out->tex_cb_word = u32[0];
        out->tex_cb_bank = i32[0];
        out->tex_ldg_off = i32[1];
        out->ldg_cb0_ptr_off = i32[2];
        for (size_t i = 0; i < nx2::spv::CompiledSpirv::kMaxLdgSlots; i++) {
            out->ldg_cb0_ptr_offs[i] = i32[4 + i];
        }
        out->cb_bank_mask = u32[1];
        out->max_cb_word = u32[2];
        out->ald_mask = u32[3];
        out->ast_mask = u32[4];
        out->ipa_mask = u32[5];
        out->ldg_max_off = u32[6];
        out->ldc_idx_count = u32[7];
        out->ldg_multi_ptr = u32[8];
        out->ldg_slot_count = std::min<uint32_t>(
            u32[9], static_cast<uint32_t>(nx2::spv::CompiledSpirv::kMaxLdgSlots));
        return true;
    }

    void Store(uint64_t key, const nx2::spv::CompiledSpirv& spv) {
        if (!enabled || spv.words.empty()) {
            return;
        }
        const std::string tmp = File(key, ".tmp");
        std::FILE* f = std::fopen(tmp.c_str(), "wb");
        if (!f) {
            return;
        }
        const uint32_t magic = kEntryMagic;
        const uint32_t nwords = static_cast<uint32_t>(spv.words.size());
        uint8_t flags[8]{};
        flags[0] = spv.uses_texture ? 1 : 0;
        flags[1] = spv.uses_tex_b ? 1 : 0;
        int32_t i32[8] = {
            spv.tex_cb_bank,         spv.tex_ldg_off,         spv.ldg_cb0_ptr_off,     0,
            spv.ldg_cb0_ptr_offs[0], spv.ldg_cb0_ptr_offs[1], spv.ldg_cb0_ptr_offs[2], spv.ldg_cb0_ptr_offs[3],
        };
        uint32_t u32[10] = {spv.tex_cb_word, spv.cb_bank_mask, spv.max_cb_word, spv.ald_mask,
                            spv.ast_mask,     spv.ipa_mask,      spv.ldg_max_off, spv.ldc_idx_count,
                            spv.ldg_multi_ptr, spv.ldg_slot_count};
        const bool ok = std::fwrite(&magic, 4, 1, f) == 1 &&
                        std::fwrite(&nwords, 4, 1, f) == 1 &&
                        std::fwrite(flags, sizeof(flags), 1, f) == 1 &&
                        std::fwrite(i32, sizeof(i32), 1, f) == 1 &&
                        std::fwrite(u32, sizeof(u32), 1, f) == 1 &&
                        std::fwrite(spv.words.data(), 4, nwords, f) == nwords;
        std::fclose(f);
        if (!ok) {
            std::remove(tmp.c_str());
            return;
        }
        std::rename(tmp.c_str(), File(key, "").c_str());
        stores++;
    }

    bool HasMiss(uint64_t key) const {
        if (!enabled) {
            return false;
        }
        std::error_code ec;
        return std::filesystem::exists(File(key, ".miss"), ec);
    }

    void StoreMiss(uint64_t key) {
        if (!enabled) {
            return;
        }
        std::FILE* f = std::fopen(File(key, ".miss").c_str(), "wb");
        if (f) {
            std::fclose(f);
        }
    }

  private:
    std::string dir_;
    std::string File(uint64_t key, const char* ext) const {
        char buf[40];
        std::snprintf(buf, sizeof(buf), "/%016llx%s", static_cast<unsigned long long>(key), ext);
        return dir_ + buf;
    }
};

}  // namespace nx2::cache
