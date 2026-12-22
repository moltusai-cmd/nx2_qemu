// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "gpu_memory.hpp"

namespace nx2::tex {

struct TicDesc {
    uint32_t format = 0;
    uint32_t x_swz = 2;
    uint32_t y_swz = 3;
    uint32_t z_swz = 4;
    uint32_t w_swz = 5;
    uint64_t address = 0;
    uint32_t header_version = 0;
    uint32_t block_height_log2 = 0;
    uint32_t pitch = 0;
    uint32_t width = 1;
    uint32_t height = 1;
    bool srgb = false;

    static TicDesc Parse(const uint32_t w[8]) {
        TicDesc d;
        d.format = w[0] & 0x7FU;
        d.x_swz = (w[0] >> 19) & 7U;
        d.y_swz = (w[0] >> 22) & 7U;
        d.z_swz = (w[0] >> 25) & 7U;
        d.w_swz = (w[0] >> 28) & 7U;
        d.address = (static_cast<uint64_t>(w[2] & 0xFFFFU) << 32) | static_cast<uint64_t>(w[1]);
        d.header_version = (w[2] >> 21) & 7U;
        d.block_height_log2 = (w[3] >> 3) & 7U;
        d.pitch = (w[3] & 0xFFFFU) << 5;
        d.width = (w[4] & 0xFFFFU) + 1U;
        d.srgb = ((w[4] >> 22) & 1U) != 0U;
        d.height = (w[5] & 0xFFFFU) + 1U;
        return d;
    }

    bool IsPitch() const { return header_version == 1U || header_version == 2U; }
    bool IsBlockLinear() const { return header_version == 3U || header_version == 4U; }
};

inline size_t TegraGobByteOffset(uint32_t bx, uint32_t by, bool native_tiling = false) {
    uint32_t off = ((bx & 0x3FU) >> 5) * 256U +
                   ((by & 7U) >> 1) * 64U +
                   ((bx & 0x1FU) >> 4) * 32U +
                   (by & 1U) * 16U +
                   (bx & 0xFU);
    if (native_tiling) {
        const uint32_t diff = ((off >> 5) ^ (off >> 6)) & 1U;
        off ^= (diff << 5) ^ (diff << 6);
    }
    return static_cast<size_t>(off);
}

inline size_t TegraBlockLinearSize(uint32_t width_bytes, uint32_t row_count, uint32_t block_height_log2) {
    const uint32_t gob_y_blocks = 1U << std::min(block_height_log2, 5U);
    const uint32_t gobs_x = (width_bytes + 63U) / 64U;
    const uint32_t block_h_rows = 8U * gob_y_blocks;
    const uint32_t blocks_y = (row_count + block_h_rows - 1U) / block_h_rows;
    return static_cast<size_t>(blocks_y) * gobs_x * gob_y_blocks * 512ULL;
}

inline void DecodeTegraBlockLinear(const uint8_t* src, size_t src_size, uint8_t* dst,
                                   uint32_t width_bytes, uint32_t row_count,
                                   uint32_t bpp, uint32_t block_height_log2,
                                   bool native_tiling = false) {
    const uint32_t gob_y_blocks = 1U << std::min(block_height_log2, 5U);
    const uint32_t gobs_x = (width_bytes + 63U) / 64U;
    for (uint32_t y = 0; y < row_count; ++y) {
        const uint32_t block_y = y / (8U * gob_y_blocks);
        const uint32_t in_block_gob_y = (y / 8U) % gob_y_blocks;
        uint8_t* dst_row = dst + static_cast<size_t>(y) * width_bytes;
        for (uint32_t x = 0; x < width_bytes; x += bpp) {
            const uint32_t gob_x = x / 64U;
            const size_t src_off =
                (static_cast<size_t>(block_y * gobs_x + gob_x) * gob_y_blocks + in_block_gob_y) * 512ULL +
                TegraGobByteOffset(x, y, native_tiling);
            if (src_off + bpp <= src_size) {
                std::memcpy(dst_row + x, src + src_off, bpp);
            } else {
                std::memset(dst_row + x, 0, bpp);
            }
        }
    }
}

namespace detail {

inline void UnpackRgb565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
    const uint32_t r5 = (c >> 11) & 0x1FU;
    const uint32_t g6 = (c >> 5) & 0x3FU;
    const uint32_t b5 = c & 0x1FU;
    r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
    g = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
    b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
}

inline void DecodeBc1Block(const uint8_t* blk, std::array<uint8_t, 64>& out, bool force_opaque_alpha) {
    const uint16_t c0 = static_cast<uint16_t>(blk[0] | (blk[1] << 8));
    const uint16_t c1 = static_cast<uint16_t>(blk[2] | (blk[3] << 8));
    std::array<std::array<uint8_t, 4>, 4> pal{};
    UnpackRgb565(c0, pal[0][0], pal[0][1], pal[0][2]); pal[0][3] = 255;
    UnpackRgb565(c1, pal[1][0], pal[1][1], pal[1][2]); pal[1][3] = 255;
    if (c0 > c1 || force_opaque_alpha) {
        for (int i = 0; i < 3; ++i) {
            pal[2][i] = static_cast<uint8_t>((2 * pal[0][i] + pal[1][i]) / 3);
            pal[3][i] = static_cast<uint8_t>((pal[0][i] + 2 * pal[1][i]) / 3);
        }
        pal[2][3] = 255;
        pal[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) {
            pal[2][i] = static_cast<uint8_t>((pal[0][i] + pal[1][i]) / 2);
            pal[3][i] = 0;
        }
        pal[2][3] = 255;
        pal[3][3] = 0;
    }
    const uint32_t bits = static_cast<uint32_t>(blk[4]) |
                          (static_cast<uint32_t>(blk[5]) << 8) |
                          (static_cast<uint32_t>(blk[6]) << 16) |
                          (static_cast<uint32_t>(blk[7]) << 24);
    for (int i = 0; i < 16; ++i) {
        const uint32_t idx = (bits >> (2 * i)) & 3U;
        std::memcpy(&out[i * 4], pal[idx].data(), 4);
    }
}

inline void DecodeBc2Block(const uint8_t* blk, std::array<uint8_t, 64>& out) {
    DecodeBc1Block(blk + 8, out, true);
    for (int i = 0; i < 16; ++i) {
        const uint8_t b = blk[i / 2];
        const uint8_t a4 = (i & 1) ? (b >> 4) : (b & 0xFU);
        out[i * 4 + 3] = static_cast<uint8_t>(a4 * 17U);
    }
}

inline void DecodeBc4Channel(const uint8_t* blk, std::array<uint8_t, 16>& out) {
    uint8_t vals[8]{};
    vals[0] = blk[0];
    vals[1] = blk[1];
    if (vals[0] > vals[1]) {
        for (int i = 1; i <= 6; ++i) {
            vals[1 + i] = static_cast<uint8_t>(((7 - i) * vals[0] + i * vals[1]) / 7);
        }
    } else {
        for (int i = 1; i <= 4; ++i) {
            vals[1 + i] = static_cast<uint8_t>(((5 - i) * vals[0] + i * vals[1]) / 5);
        }
        vals[6] = 0;
        vals[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) {
        bits |= static_cast<uint64_t>(blk[2 + i]) << (8 * i);
    }
    for (int i = 0; i < 16; ++i) {
        out[i] = vals[(bits >> (3 * i)) & 7ULL];
    }
}

inline void DecodeBc3Block(const uint8_t* blk, std::array<uint8_t, 64>& out) {
    DecodeBc1Block(blk + 8, out, true);
    std::array<uint8_t, 16> alphas{};
    DecodeBc4Channel(blk, alphas);
    for (int i = 0; i < 16; ++i) {
        out[i * 4 + 3] = alphas[i];
    }
}

inline void DecodeBc4Block(const uint8_t* blk, std::array<uint8_t, 64>& out) {
    std::array<uint8_t, 16> ch0{};
    DecodeBc4Channel(blk, ch0);
    for (int i = 0; i < 16; ++i) {
        out[i * 4 + 0] = ch0[i];
        out[i * 4 + 1] = 0;
        out[i * 4 + 2] = 0;
        out[i * 4 + 3] = 255;
    }
}

inline void DecodeBc5Block(const uint8_t* blk, std::array<uint8_t, 64>& out) {
    std::array<uint8_t, 16> ch0{};
    std::array<uint8_t, 16> ch1{};
    DecodeBc4Channel(blk, ch0);
    DecodeBc4Channel(blk + 8, ch1);
    for (int i = 0; i < 16; ++i) {
        out[i * 4 + 0] = ch0[i];
        out[i * 4 + 1] = ch1[i];
        out[i * 4 + 2] = 0;
        out[i * 4 + 3] = 255;
    }
}

inline uint8_t ApplySwizzle(uint32_t swz, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    switch (swz) {
    case 0: return 0;
    case 2: return r;
    case 3: return g;
    case 4: return b;
    case 5: return a;
    case 6:
    case 7: return 255;
    default: return 0;
    }
}

} // namespace detail

inline bool ReadTicSurfaceLinear(const GpuMemorySpace& mem,
                                 const TicDesc& d,
                                 uint32_t elem_h,
                                 uint32_t bpp,
                                 uint32_t width_bytes,
                                 std::vector<uint8_t>& out_linear,
                                 bool native_tiling) {
    out_linear.assign(static_cast<size_t>(width_bytes) * elem_h, 0);
    if (d.IsPitch()) {
        const uint32_t stride = std::max(d.pitch, width_bytes);
        if (stride == width_bytes) {
            mem.ReadBytes(d.address, out_linear.data(), out_linear.size());
        } else {
            for (uint32_t y = 0; y < elem_h; ++y) {
                mem.ReadBytes(d.address + static_cast<uint64_t>(y) * stride,
                              out_linear.data() + static_cast<size_t>(y) * width_bytes, width_bytes);
            }
        }
        return true;
    }
    if (d.IsBlockLinear()) {
        const size_t bl_sz = TegraBlockLinearSize(width_bytes, elem_h, d.block_height_log2);
        std::vector<uint8_t> raw(bl_sz, 0);
        mem.ReadBytes(d.address, raw.data(), raw.size());
        DecodeTegraBlockLinear(raw.data(), raw.size(), out_linear.data(),
                               width_bytes, elem_h, bpp, d.block_height_log2, native_tiling);
        return true;
    }
    return false;
}

inline bool DecodeTicTextureToRgba8(const GpuMemorySpace& mem,
                                    const uint32_t tic_words[8],
                                    uint32_t& out_w,
                                    uint32_t& out_h,
                                    std::vector<uint8_t>& out_rgba,
                                    uint64_t& out_hash,
                                    bool native_tiling = false) {
    const TicDesc d = TicDesc::Parse(tic_words);
    if (d.address == 0ULL || d.width == 0U || d.height == 0U ||
        d.width > 2048U || d.height > 2048U || !mem.HasPage(d.address)) {
        return false;
    }

    uint32_t bpp = 0;
    bool is_bc = false;
    switch (d.format) {
    case 0x07: case 0x08: bpp = 4U; break; // X8B8G8R8 / A8B8G8R8
    case 0x1D: bpp = 1U; break;            // R8
    case 0x12: case 0x14: case 0x15: case 0x18: bpp = 2U; break; // A4B4G4R4 / A1B5G5R5 / B5G6R5 / G8R8
    case 0x24: bpp = 8U; is_bc = true; break; // DXT1 / BC1
    case 0x25: case 0x26: bpp = 16U; is_bc = true; break; // DXT23 / DXT45
    case 0x27: bpp = 8U; is_bc = true; break; // DXN1 / BC4
    case 0x28: bpp = 16U; is_bc = true; break; // DXN2 / BC5
    default:
        return false;
    }

    const uint32_t elem_w = is_bc ? ((d.width + 3U) / 4U) : d.width;
    const uint32_t elem_h = is_bc ? ((d.height + 3U) / 4U) : d.height;
    const uint32_t width_bytes = elem_w * bpp;

    std::vector<uint8_t> linear;
    if (!ReadTicSurfaceLinear(mem, d, elem_h, bpp, width_bytes, linear, native_tiling)) {
        return false;
    }

    out_w = d.width;
    out_h = d.height;
    out_rgba.resize(static_cast<size_t>(out_w) * out_h * 4U);

    if (is_bc) {
        std::array<uint8_t, 64> blk_px{};
        for (uint32_t by = 0; by < elem_h; ++by) {
            for (uint32_t bx = 0; bx < elem_w; ++bx) {
                const uint8_t* src_blk = linear.data() + (static_cast<size_t>(by) * elem_w + bx) * bpp;
                if (d.format == 0x24) {
                    detail::DecodeBc1Block(src_blk, blk_px, false);
                } else if (d.format == 0x25) {
                    detail::DecodeBc2Block(src_blk, blk_px);
                } else if (d.format == 0x26) {
                    detail::DecodeBc3Block(src_blk, blk_px);
                } else if (d.format == 0x27) {
                    detail::DecodeBc4Block(src_blk, blk_px);
                } else {
                    detail::DecodeBc5Block(src_blk, blk_px);
                }
                for (uint32_t py = 0; py < 4U; ++py) {
                    const uint32_t y = by * 4U + py;
                    if (y >= out_h) continue;
                    for (uint32_t px = 0; px < 4U; ++px) {
                        const uint32_t x = bx * 4U + px;
                        if (x >= out_w) continue;
                        const size_t s = (py * 4U + px) * 4U;
                        uint8_t* dst = out_rgba.data() + (static_cast<size_t>(y) * out_w + x) * 4U;
                        dst[0] = blk_px[s + 0];
                        dst[1] = blk_px[s + 1];
                        dst[2] = blk_px[s + 2];
                        dst[3] = blk_px[s + 3];
                    }
                }
            }
        }
    } else {
        for (uint32_t y = 0; y < out_h; ++y) {
            for (uint32_t x = 0; x < out_w; ++x) {
                const uint8_t* s = linear.data() + (static_cast<size_t>(y) * elem_w + x) * bpp;
                uint8_t r = 0, g = 0, b = 0, a = 255;
                switch (d.format) {
                case 0x07:
                    r = s[0]; g = s[1]; b = s[2]; a = 255;
                    break;
                case 0x08:
                    r = s[0]; g = s[1]; b = s[2]; a = s[3];
                    break;
                case 0x1D:
                    r = s[0]; g = 0; b = 0; a = 255;
                    break;
                case 0x18:
                    r = s[0]; g = s[1]; b = 0; a = 255;
                    break;
                case 0x12: {
                    const uint16_t v = static_cast<uint16_t>(s[0] | (s[1] << 8));
                    r = static_cast<uint8_t>((v & 0xFU) * 17U);
                    g = static_cast<uint8_t>(((v >> 4) & 0xFU) * 17U);
                    b = static_cast<uint8_t>(((v >> 8) & 0xFU) * 17U);
                    a = static_cast<uint8_t>(((v >> 12) & 0xFU) * 17U);
                    break;
                }
                case 0x14: {
                    const uint16_t v = static_cast<uint16_t>(s[0] | (s[1] << 8));
                    const uint32_t r5 = v & 0x1FU;
                    const uint32_t g5 = (v >> 5) & 0x1FU;
                    const uint32_t b5 = (v >> 10) & 0x1FU;
                    r = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
                    g = static_cast<uint8_t>((g5 << 3) | (g5 >> 2));
                    b = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
                    a = ((v >> 15) & 1U) ? 255 : 0;
                    break;
                }
                case 0x15: {
                    const uint16_t v = static_cast<uint16_t>(s[0] | (s[1] << 8));
                    detail::UnpackRgb565(v, r, g, b);
                    a = 255;
                    break;
                }
                default: break;
                }
                uint8_t* dst = out_rgba.data() + (static_cast<size_t>(y) * out_w + x) * 4U;
                dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = a;
            }
        }
    }

    const bool default_swz = (d.x_swz == 2U && d.y_swz == 3U && d.z_swz == 4U && d.w_swz == 5U);
    if (!default_swz) {
        for (size_t i = 0; i < out_rgba.size(); i += 4U) {
            const uint8_t r = out_rgba[i + 0];
            const uint8_t g = out_rgba[i + 1];
            const uint8_t b = out_rgba[i + 2];
            const uint8_t a = out_rgba[i + 3];
            out_rgba[i + 0] = detail::ApplySwizzle(d.x_swz, r, g, b, a);
            out_rgba[i + 1] = detail::ApplySwizzle(d.y_swz, r, g, b, a);
            out_rgba[i + 2] = detail::ApplySwizzle(d.z_swz, r, g, b, a);
            out_rgba[i + 3] = detail::ApplySwizzle(d.w_swz, r, g, b, a);
        }
    }

    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](const void* p, size_t len) {
        const auto* u = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < len; ++i) {
            h ^= u[i];
            h *= 1099511628211ULL;
        }
    };
    mix(&out_w, sizeof(out_w));
    mix(&out_h, sizeof(out_h));
    mix(out_rgba.data(), out_rgba.size());
    out_hash = h;
    return true;
}

struct DecodedTexture {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t astc_bw = 0;
    uint32_t astc_bh = 0;
    bool srgb = false;
    uint32_t x_swz = 2;
    uint32_t y_swz = 3;
    uint32_t z_swz = 4;
    uint32_t w_swz = 5;
    std::vector<uint8_t> data;
    uint64_t hash = 0;
};

inline bool AstcBlockDims(uint32_t fmt, uint32_t& bw, uint32_t& bh) {
    switch (fmt) {
    case 0x40: bw = 4U; bh = 4U; return true;
    case 0x41: bw = 5U; bh = 5U; return true;
    case 0x42: bw = 6U; bh = 6U; return true;
    case 0x44: bw = 8U; bh = 8U; return true;
    case 0x45: bw = 10U; bh = 10U; return true;
    case 0x46: bw = 12U; bh = 12U; return true;
    case 0x50: bw = 5U; bh = 4U; return true;
    case 0x51: bw = 6U; bh = 5U; return true;
    case 0x52: bw = 8U; bh = 6U; return true;
    case 0x53: bw = 10U; bh = 8U; return true;
    case 0x54: bw = 12U; bh = 10U; return true;
    case 0x55: bw = 8U; bh = 5U; return true;
    case 0x56: bw = 10U; bh = 5U; return true;
    case 0x57: bw = 10U; bh = 6U; return true;
    default: return false;
    }
}

inline bool DecodeTicTexture(const GpuMemorySpace& mem,
                             const uint32_t tic_words[8],
                             DecodedTexture& out,
                             bool native_tiling = false) {
    const TicDesc d = TicDesc::Parse(tic_words);
    uint32_t bw = 0, bh = 0;
    if (AstcBlockDims(d.format, bw, bh)) {
        if (d.address == 0ULL || d.width == 0U || d.height == 0U ||
            d.width > 2048U || d.height > 2048U || !mem.HasPage(d.address)) {
            return false;
        }
        const uint32_t elem_w = (d.width + bw - 1U) / bw;
        const uint32_t elem_h = (d.height + bh - 1U) / bh;
        const uint32_t width_bytes = elem_w * 16U;
        if (!ReadTicSurfaceLinear(mem, d, elem_h, 16U, width_bytes, out.data, native_tiling)) {
            return false;
        }
        out.width = d.width;
        out.height = d.height;
        out.astc_bw = bw;
        out.astc_bh = bh;
        out.srgb = d.srgb;
        out.x_swz = d.x_swz;
        out.y_swz = d.y_swz;
        out.z_swz = d.z_swz;
        out.w_swz = d.w_swz;
        uint64_t h = 14695981039346656037ULL;
        auto mix = [&](const void* p, size_t len) {
            const auto* u = static_cast<const uint8_t*>(p);
            for (size_t i = 0; i < len; ++i) {
                h ^= u[i];
                h *= 1099511628211ULL;
            }
        };
        mix(&out.width, sizeof(out.width));
        mix(&out.height, sizeof(out.height));
        mix(&out.astc_bw, sizeof(out.astc_bw));
        mix(&out.astc_bh, sizeof(out.astc_bh));
        mix(&out.srgb, sizeof(out.srgb));
        mix(&out.x_swz, sizeof(out.x_swz));
        mix(&out.y_swz, sizeof(out.y_swz));
        mix(&out.z_swz, sizeof(out.z_swz));
        mix(&out.w_swz, sizeof(out.w_swz));
        mix(out.data.data(), out.data.size());
        out.hash = h;
        return true;
    }

    out.astc_bw = 0;
    out.astc_bh = 0;
    out.srgb = d.srgb;
    out.x_swz = 2;
    out.y_swz = 3;
    out.z_swz = 4;
    out.w_swz = 5;
    return DecodeTicTextureToRgba8(mem, tic_words, out.width, out.height, out.data, out.hash, native_tiling);
}

} // namespace nx2::tex
