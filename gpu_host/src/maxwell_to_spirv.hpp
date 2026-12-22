// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nx2::spv {

class DynamicBuilder {
public:
    uint32_t NewId() { return next_id_++; }

    void EmitHdr(uint16_t opcode, std::initializer_list<uint32_t> words) {
        EmitTo(hdr_, opcode, words);
    }

    void EmitDecl(uint16_t opcode, std::initializer_list<uint32_t> words) {
        EmitTo(decl_, opcode, words);
    }

    void EmitBody(uint16_t opcode, std::initializer_list<uint32_t> words) {
        EmitTo(body_, opcode, words);
    }

    void EmitExtImport(uint32_t res_id, const char* name) {
        std::vector<uint32_t> words;
        words.push_back(res_id);
        AppendString(words, name);
        const uint32_t wc = static_cast<uint32_t>(1 + words.size());
        hdr_.push_back((wc << 16) | 11U); // OpExtInstImport
        hdr_.insert(hdr_.end(), words.begin(), words.end());
    }

    void EmitEntryPoint(uint32_t exec_model, uint32_t fn_id, const char* name,
                        std::span<const uint32_t> ifaces) {
        std::vector<uint32_t> words;
        words.push_back(exec_model);
        words.push_back(fn_id);
        AppendString(words, name);
        for (uint32_t id : ifaces) {
            words.push_back(id);
        }
        const uint32_t wc = static_cast<uint32_t>(1 + words.size());
        hdr_.push_back((wc << 16) | 15U); // OpEntryPoint
        hdr_.insert(hdr_.end(), words.begin(), words.end());
    }

    std::vector<uint32_t> Finish() {
        std::vector<uint32_t> out;
        out.reserve(5 + hdr_.size() + decl_.size() + body_.size());
        out.push_back(0x07230203U); // SPIR-V magic
        out.push_back(0x00010000U); // SPIR-V 1.0
        out.push_back(0U);
        out.push_back(next_id_);
        out.push_back(0U);
        out.insert(out.end(), hdr_.begin(), hdr_.end());
        out.insert(out.end(), decl_.begin(), decl_.end());
        out.insert(out.end(), body_.begin(), body_.end());
        return out;
    }

private:
    static void AppendString(std::vector<uint32_t>& words, const char* name) {
        uint32_t cur = 0;
        uint32_t shift = 0;
        for (const char* p = name;; ++p) {
            const uint8_t ch = static_cast<uint8_t>(*p);
            cur |= static_cast<uint32_t>(ch) << shift;
            shift += 8;
            if (shift == 32) {
                words.push_back(cur);
                cur = 0;
                shift = 0;
            }
            if (ch == 0) {
                if (shift > 0) {
                    words.push_back(cur);
                }
                break;
            }
        }
    }

    static void EmitTo(std::vector<uint32_t>& dst, uint16_t opcode,
                       std::initializer_list<uint32_t> words) {
        const uint32_t wc = static_cast<uint32_t>(1 + words.size());
        dst.push_back((wc << 16) | opcode);
        for (uint32_t w : words) {
            dst.push_back(w);
        }
    }

    uint32_t next_id_ = 1;
    std::vector<uint32_t> hdr_;
    std::vector<uint32_t> decl_;
    std::vector<uint32_t> body_;
};

struct CompiledSpirv {
    static constexpr size_t kMaxLdgSlots = 4U;
    static constexpr uint32_t kLdgSlotWords = 16384U;
    static constexpr uint32_t kLdgTotalWords = kMaxLdgSlots * kLdgSlotWords;

    std::vector<uint32_t> words;
    bool uses_texture = false;
    bool uses_tex_b = false;
    uint32_t tex_cb_word = 0;
    int32_t tex_cb_bank = -1;
    int32_t tex_ldg_off = -1;
    int32_t ldg_cb0_ptr_off = -1;
    std::array<int32_t, kMaxLdgSlots> ldg_cb0_ptr_offs{-1, -1, -1, -1};
    uint32_t ldg_slot_count = 0;
    uint32_t cb_bank_mask = 0;
    uint32_t max_cb_word = 0;
    uint32_t ald_mask = 0;
    uint32_t ast_mask = 0;
    uint32_t ipa_mask = 0;
    uint32_t ldg_max_off = 0;
    uint32_t ldc_idx_count = 0;
    uint32_t ldg_multi_ptr = 0;
};

// Recompiles lowered Maxwell 64-bit SASS (from Eglantine Shader::Ampere::LowerToMaxwell)
// directly into a SPIR-V 1.0 Vertex or Fragment shader matching VulkanRenderer's pipeline layout.
inline CompiledSpirv CompileMaxwellToSpirvEx(std::span<const uint64_t> insns,
                                             bool is_fragment,
                                             std::string* out_err = nullptr,
                                             std::span<const uint32_t> source_insn_offsets = {}) {
    DynamicBuilder b;
    CompiledSpirv out{};

    const uint32_t ext_glsl = b.NewId();
    const uint32_t t_void = b.NewId();
    const uint32_t t_fn = b.NewId();
    const uint32_t t_bool = b.NewId();
    const uint32_t t_i32 = b.NewId();
    const uint32_t t_u32 = b.NewId();
    const uint32_t t_f32 = b.NewId();
    const uint32_t t_vec2 = b.NewId();
    const uint32_t t_uvec2 = b.NewId();
    const uint32_t t_vec4 = b.NewId();
    const uint32_t t_img2d = b.NewId();
    const uint32_t t_sampled_img = b.NewId();
    const uint32_t t_arr_vec4 = b.NewId();
    const uint32_t t_cb_struct = b.NewId();
    const uint32_t t_arr_ldg = b.NewId();
    const uint32_t t_ldg_struct = b.NewId();
    const uint32_t t_ptr_in_vec4 = b.NewId();
    const uint32_t t_ptr_in_u32 = b.NewId();
    const uint32_t t_ptr_out_vec4 = b.NewId();
    const uint32_t t_ptr_ubo_struct = b.NewId();
    const uint32_t t_ptr_ubo_ldg = b.NewId();
    const uint32_t t_ptr_ubo_vec4 = b.NewId();
    const uint32_t t_ptr_ssbo_u32 = b.NewId();
    const uint32_t t_ptr_uc_img = b.NewId();

    const uint32_t c_u32_1024 = b.NewId();
    const uint32_t c_u32_ldg_total = b.NewId();
    const uint32_t c_f32_0 = b.NewId();
    const uint32_t c_f32_1 = b.NewId();
    const uint32_t c_bool_true = b.NewId();
    const uint32_t c_bool_false = b.NewId();

    constexpr uint32_t kMaxVaryings = 16U;
    const uint32_t v_cb0 = b.NewId();
    const uint32_t v_cb1 = b.NewId();
    const uint32_t v_tex0 = is_fragment ? b.NewId() : 0U;
    const uint32_t v_in0 = is_fragment ? 0U : b.NewId();
    const uint32_t v_in1 = is_fragment ? 0U : b.NewId();
    const uint32_t v_in2 = is_fragment ? 0U : b.NewId();
    const uint32_t v_vertex_id = is_fragment ? 0U : b.NewId();
    const uint32_t v_instance_id = is_fragment ? 0U : b.NewId();
    const uint32_t v_out0 = b.NewId();
    std::array<uint32_t, kMaxVaryings> v_frag_in{};
    std::array<uint32_t, kMaxVaryings> v_vert_out{};
    for (uint32_t i = 0; i < kMaxVaryings; i++) {
        if (is_fragment) v_frag_in[i] = b.NewId();
        else v_vert_out[i] = b.NewId();
    }

    const uint32_t fn_main = b.NewId();
    const uint32_t lbl_entry = b.NewId();

    // Section 1..4: Capabilities + ExtInstImport + Memory Model
    b.EmitHdr(17, {1}); // OpCapability Shader
    b.EmitHdr(17, {50}); // OpCapability ImageQuery
    b.EmitExtImport(ext_glsl, "GLSL.std.450");
    b.EmitHdr(14, {0, 1}); // OpMemoryModel Logical GLSL450

    // Section 5 & 6: EntryPoint + ExecutionMode (Input/Output variables only)
    if (is_fragment) {
        std::vector<uint32_t> ifaces(v_frag_in.begin(), v_frag_in.end());
        ifaces.push_back(v_out0);
        b.EmitEntryPoint(4, fn_main, "main", ifaces);
        b.EmitHdr(16, {fn_main, 7}); // OriginUpperLeft
    } else {
        std::vector<uint32_t> ifaces{v_in0, v_in1, v_in2, v_vertex_id, v_instance_id, v_out0};
        ifaces.insert(ifaces.end(), v_vert_out.begin(), v_vert_out.end());
        b.EmitEntryPoint(0, fn_main, "main", ifaces);
    }

    // Section 8: Annotations
    b.EmitHdr(71, {t_arr_vec4, 6, 16});     // ArrayStride 16
    b.EmitHdr(71, {t_cb_struct, 2});        // Block
    b.EmitHdr(72, {t_cb_struct, 0, 35, 0}); // Offset 0
    b.EmitHdr(71, {t_arr_ldg, 6, 4});       // ArrayStride 4
    b.EmitHdr(71, {t_ldg_struct, 3});       // BufferBlock (SPIR-V 1.0 SSBO)
    b.EmitHdr(72, {t_ldg_struct, 0, 35, 0}); // Offset 0
    b.EmitHdr(71, {v_cb0, 34, 0});                              // DescriptorSet 0
    b.EmitHdr(71, {v_cb0, 33, is_fragment ? 3U : 0U});          // Binding 0 (VS) / 3 (FS)
    b.EmitHdr(71, {v_cb1, 24});                                 // NonWritable
    b.EmitHdr(71, {v_cb1, 34, 0});                              // DescriptorSet 0
    b.EmitHdr(71, {v_cb1, 33, is_fragment ? 4U : 1U});          // Binding 1 (VS) / 4 (FS)
    if (is_fragment) {
        b.EmitHdr(71, {v_tex0, 34, 0}); // DescriptorSet 0
        b.EmitHdr(71, {v_tex0, 33, 2}); // Binding 2
        for (uint32_t i = 0; i < kMaxVaryings; i++) {
            b.EmitHdr(71, {v_frag_in[i], 30, i}); // Location i
        }
        b.EmitHdr(71, {v_out0, 30, 0}); // Location 0 (color out)
    } else {
        b.EmitHdr(71, {v_in0, 30, 0});  // Location 0 (pos in)
        b.EmitHdr(71, {v_in1, 30, 1});  // Location 1 (color in)
        b.EmitHdr(71, {v_in2, 30, 2});  // Location 2 (uv in)
        b.EmitHdr(71, {v_vertex_id, 11, 42});   // BuiltIn VertexIndex
        b.EmitHdr(71, {v_instance_id, 11, 43}); // BuiltIn InstanceIndex
        b.EmitHdr(71, {v_out0, 11, 0}); // BuiltIn Position
        for (uint32_t i = 0; i < kMaxVaryings; i++) {
            b.EmitHdr(71, {v_vert_out[i], 30, i}); // Location i
        }
    }

    // Section 9: Types, Base Constants & Global Variables
    b.EmitHdr(19, {t_void});
    b.EmitHdr(33, {t_fn, t_void});
    b.EmitHdr(20, {t_bool});
    b.EmitHdr(21, {t_i32, 32, 1});
    b.EmitHdr(21, {t_u32, 32, 0});
    b.EmitHdr(22, {t_f32, 32});
    b.EmitHdr(23, {t_vec2, t_f32, 2});
    b.EmitHdr(23, {t_uvec2, t_u32, 2});
    b.EmitHdr(23, {t_vec4, t_f32, 4});
    b.EmitHdr(25, {t_img2d, t_f32, 1, 0, 0, 0, 1, 0});
    b.EmitHdr(27, {t_sampled_img, t_img2d});
    b.EmitHdr(43, {t_u32, c_u32_1024, 1024U});
    b.EmitHdr(28, {t_arr_vec4, t_vec4, c_u32_1024});
    b.EmitHdr(30, {t_cb_struct, t_arr_vec4});
    b.EmitHdr(43, {t_u32, c_u32_ldg_total, CompiledSpirv::kLdgTotalWords});
    b.EmitHdr(28, {t_arr_ldg, t_u32, c_u32_ldg_total});
    b.EmitHdr(30, {t_ldg_struct, t_arr_ldg});
    b.EmitHdr(32, {t_ptr_in_vec4, 1, t_vec4});
    b.EmitHdr(32, {t_ptr_in_u32, 1, t_u32});
    b.EmitHdr(32, {t_ptr_out_vec4, 3, t_vec4});
    b.EmitHdr(32, {t_ptr_ubo_struct, 2, t_cb_struct});
    b.EmitHdr(32, {t_ptr_ubo_ldg, 2, t_ldg_struct});
    b.EmitHdr(32, {t_ptr_ubo_vec4, 2, t_vec4});
    b.EmitHdr(32, {t_ptr_ssbo_u32, 2, t_u32});
    b.EmitHdr(32, {t_ptr_uc_img, 0, t_sampled_img});

    b.EmitHdr(43, {t_f32, c_f32_0, std::bit_cast<uint32_t>(0.0f)});
    b.EmitHdr(43, {t_f32, c_f32_1, std::bit_cast<uint32_t>(1.0f)});
    b.EmitHdr(41, {t_bool, c_bool_true});
    b.EmitHdr(42, {t_bool, c_bool_false});

    b.EmitHdr(59, {t_ptr_ubo_struct, v_cb0, 2});
    b.EmitHdr(59, {t_ptr_ubo_ldg, v_cb1, 2});
    if (is_fragment) {
        b.EmitHdr(59, {t_ptr_uc_img, v_tex0, 0});
        for (uint32_t i = 0; i < kMaxVaryings; i++) {
            b.EmitHdr(59, {t_ptr_in_vec4, v_frag_in[i], 1});
        }
        b.EmitHdr(59, {t_ptr_out_vec4, v_out0, 3});
    } else {
        b.EmitHdr(59, {t_ptr_in_vec4, v_in0, 1});
        b.EmitHdr(59, {t_ptr_in_vec4, v_in1, 1});
        b.EmitHdr(59, {t_ptr_in_vec4, v_in2, 1});
        b.EmitHdr(59, {t_ptr_in_u32, v_vertex_id, 1});
        b.EmitHdr(59, {t_ptr_in_u32, v_instance_id, 1});
        b.EmitHdr(59, {t_ptr_out_vec4, v_out0, 3});
        for (uint32_t i = 0; i < kMaxVaryings; i++) {
            b.EmitHdr(59, {t_ptr_out_vec4, v_vert_out[i], 3});
        }
    }

    // Dynamic Section 9 constant caches
    std::unordered_map<uint32_t, uint32_t> f32_consts;
    std::unordered_map<int32_t, uint32_t> i32_consts;
    std::unordered_map<uint32_t, uint32_t> u32_consts;
    auto get_f32_const = [&](uint32_t bits) -> uint32_t {
        if (bits == 0U) return c_f32_0;
        if (bits == std::bit_cast<uint32_t>(1.0f)) return c_f32_1;
        auto it = f32_consts.find(bits);
        if (it != f32_consts.end()) return it->second;
        uint32_t id = b.NewId();
        b.EmitDecl(43, {t_f32, id, bits});
        f32_consts[bits] = id;
        return id;
    };
    auto get_i32_const = [&](int32_t val) -> uint32_t {
        auto it = i32_consts.find(val);
        if (it != i32_consts.end()) return it->second;
        uint32_t id = b.NewId();
        b.EmitDecl(43, {t_i32, id, static_cast<uint32_t>(val)});
        i32_consts[val] = id;
        return id;
    };
    auto get_u32_const = [&](uint32_t val) -> uint32_t {
        auto it = u32_consts.find(val);
        if (it != u32_consts.end()) return it->second;
        uint32_t id = b.NewId();
        b.EmitDecl(43, {t_u32, id, val});
        u32_consts[val] = id;
        return id;
    };
    const uint32_t c_i32_0 = get_i32_const(0);
    const uint32_t c_u32_0 = get_u32_const(0U);

    // Section 10: Function main()
    b.EmitBody(54, {t_void, fn_main, 0, t_fn});
    b.EmitBody(248, {lbl_entry});

    uint32_t loaded_in0 = 0U, loaded_in1 = 0U, loaded_in2 = 0U;
    uint32_t loaded_vertex_id = 0U, loaded_instance_id = 0U;
    std::array<uint32_t, kMaxVaryings> loaded_frag_in{};
    if (is_fragment) {
        for (uint32_t i = 0; i < kMaxVaryings; i++) {
            loaded_frag_in[i] = b.NewId();
            b.EmitBody(61, {t_vec4, loaded_frag_in[i], v_frag_in[i]});
        }
    } else {
        loaded_in0 = b.NewId();
        b.EmitBody(61, {t_vec4, loaded_in0, v_in0});
        loaded_in1 = b.NewId();
        b.EmitBody(61, {t_vec4, loaded_in1, v_in1});
        loaded_in2 = b.NewId();
        b.EmitBody(61, {t_vec4, loaded_in2, v_in2});
        loaded_vertex_id = b.NewId();
        b.EmitBody(61, {t_u32, loaded_vertex_id, v_vertex_id});
        loaded_instance_id = b.NewId();
        b.EmitBody(61, {t_u32, loaded_instance_id, v_instance_id});
    }

    std::array<uint32_t, 256> regs;
    regs.fill(c_f32_0);
    std::array<int32_t, 256> reg_cb0_ptr_off;
    reg_cb0_ptr_off.fill(-1);
    std::array<int32_t, 256> reg_cb_bank;
    std::array<uint32_t, 256> reg_cb_word;
    std::array<int32_t, 256> reg_ldg_off;
    std::array<int32_t, 256> reg_ldg_slot;
    std::array<uint32_t, 256> reg_ldg_base_lo;
    reg_cb_bank.fill(-1);
    reg_cb_word.fill(0U);
    reg_ldg_off.fill(-1);
    reg_ldg_slot.fill(-1);
    reg_ldg_base_lo.fill(0U);
    struct PendingSwitchCase {
        size_t start_idx;
        size_t end_idx;
        uint32_t cond_id;
    };
    std::vector<PendingSwitchCase> pending_switch_cases;
    std::unordered_set<size_t> skip_switch_end_bras;
    std::array<uint32_t, 8> preds;
    preds.fill(c_bool_true);
    std::array<uint32_t, 4> out_pos{c_f32_0, c_f32_0, c_f32_0, c_f32_1};
    std::array<std::array<uint32_t, 4>, kMaxVaryings> out_var;
    for (uint32_t i = 0; i < kMaxVaryings; i++) {
        out_var[i] = {c_f32_0, c_f32_0, c_f32_0, (i == 0U) ? c_f32_1 : c_f32_0};
    }
    std::vector<std::pair<size_t, uint32_t>> active_guards;

    auto eval_pred = [&](uint32_t pidx, uint32_t neg) -> uint32_t {
        uint32_t pid = ((pidx & 7U) == 7U) ? c_bool_true : preds[pidx & 7U];
        if (neg) {
            uint32_t nid = b.NewId();
            b.EmitBody(168, {t_bool, nid, pid}); // OpLogicalNot
            pid = nid;
        }
        return pid;
    };

    auto eval_exec_cond = [&](uint64_t insn) -> uint32_t {
        const uint32_t gpred = static_cast<uint32_t>((insn >> 16) & 7U);
        const uint32_t gneg = static_cast<uint32_t>((insn >> 19) & 1U);
        uint32_t cond = 0U;
        for (const auto& guard : active_guards) {
            if (cond == 0U) {
                cond = guard.second;
            } else {
                const uint32_t cid = b.NewId();
                b.EmitBody(167, {t_bool, cid, cond, guard.second}); // OpLogicalAnd
                cond = cid;
            }
        }
        if (!(gpred == 7U && gneg == 0U)) {
            const uint32_t gp = eval_pred(gpred, gneg);
            if (cond == 0U) {
                cond = gp;
            } else {
                const uint32_t cid = b.NewId();
                b.EmitBody(167, {t_bool, cid, cond, gp});
                cond = cid;
            }
        }
        return cond;
    };

    auto set_reg = [&](uint32_t idx, uint32_t val_id, uint64_t insn = 0x70000ULL) {
        if (idx >= 255U) return;
        reg_cb_bank[idx] = -1;
        reg_ldg_off[idx] = -1;
        reg_ldg_slot[idx] = -1;
        reg_ldg_base_lo[idx] = 0U;
        const uint32_t cond = eval_exec_cond(insn);
        if (cond == 0U) {
            regs[idx] = val_id;
        } else {
            const uint32_t sel = b.NewId();
            b.EmitBody(169, {t_f32, sel, cond, val_id, regs[idx]}); // OpSelect
            regs[idx] = sel;
        }
    };

    auto set_pred = [&](uint32_t pidx, uint32_t val_id, uint64_t insn = 0x70000ULL) {
        if (pidx >= 7U) return;
        const uint32_t cond = eval_exec_cond(insn);
        if (cond == 0U) {
            preds[pidx] = val_id;
        } else {
            const uint32_t sel = b.NewId();
            b.EmitBody(169, {t_bool, sel, cond, val_id, preds[pidx]});
            preds[pidx] = sel;
        }
    };

    auto load_ubo_word = [&](uint32_t v_cb, uint32_t abs_word_idx) -> uint32_t {
        const uint32_t vec_idx = get_i32_const(static_cast<int32_t>(abs_word_idx / 4U));
        const uint32_t ptr_id = b.NewId();
        const uint32_t vec_id = b.NewId();
        const uint32_t res_id = b.NewId();
        b.EmitBody(65, {t_ptr_ubo_vec4, ptr_id, v_cb, c_i32_0, vec_idx});
        b.EmitBody(61, {t_vec4, vec_id, ptr_id});
        b.EmitBody(81, {t_f32, res_id, vec_id, abs_word_idx % 4U});
        return res_id;
    };

    auto read_cbuf = [&](uint32_t bank, uint32_t word_idx) -> uint32_t {
        if (bank < 32U) out.cb_bank_mask |= (1U << bank);
        if (word_idx > out.max_cb_word) out.max_cb_word = word_idx;
        if (bank >= 8U || word_idx >= 512U) {
            return c_f32_0;
        }
        return load_ubo_word(v_cb0, bank * 512U + word_idx);
    };

    auto load_cbuf_dyn_word = [&](uint32_t bank, uint32_t word_u32) -> uint32_t {
        if (bank < 32U) out.cb_bank_mask |= (1U << bank);
        if (bank >= 8U) {
            return c_f32_0;
        }
        const uint32_t clamped = b.NewId();
        b.EmitBody(12, {t_u32, clamped, ext_glsl, 38U, word_u32, get_u32_const(511U)}); // UMin
        uint32_t abs_word = clamped;
        if (bank > 0U) {
            abs_word = b.NewId();
            b.EmitBody(128, {t_u32, abs_word, clamped, get_u32_const(bank * 512U)});
        }
        const uint32_t vec_idx = b.NewId();
        const uint32_t comp = b.NewId();
        b.EmitBody(194, {t_u32, vec_idx, abs_word, get_u32_const(2U)});
        b.EmitBody(199, {t_u32, comp, abs_word, get_u32_const(3U)});
        const uint32_t ptr_id = b.NewId();
        const uint32_t vec_id = b.NewId();
        b.EmitBody(65, {t_ptr_ubo_vec4, ptr_id, v_cb0, c_i32_0, vec_idx});
        b.EmitBody(61, {t_vec4, vec_id, ptr_id});
        uint32_t elems[4]{};
        for (uint32_t c = 0; c < 4U; c++) {
            elems[c] = b.NewId();
            b.EmitBody(81, {t_f32, elems[c], vec_id, c});
        }
        uint32_t cur = elems[0];
        for (uint32_t c = 1; c < 4U; c++) {
            const uint32_t eq = b.NewId();
            const uint32_t sel = b.NewId();
            b.EmitBody(170, {t_bool, eq, comp, get_u32_const(c)});
            b.EmitBody(169, {t_f32, sel, eq, elems[c], cur});
            cur = sel;
        }
        return cur;
    };

    auto alloc_ldg_slot = [&](int32_t cb0_byte_off) -> int32_t {
        for (uint32_t i = 0; i < out.ldg_slot_count; i++) {
            if (out.ldg_cb0_ptr_offs[i] == cb0_byte_off) {
                return static_cast<int32_t>(i);
            }
        }
        if (out.ldg_slot_count >= CompiledSpirv::kMaxLdgSlots) {
            return -1;
        }
        const uint32_t idx = out.ldg_slot_count++;
        out.ldg_cb0_ptr_offs[idx] = cb0_byte_off;
        if (out.ldg_cb0_ptr_off < 0) {
            out.ldg_cb0_ptr_off = out.ldg_cb0_ptr_offs[0];
        }
        return static_cast<int32_t>(idx);
    };

    auto read_ldg_u32 = [&](uint32_t slot, uint32_t dyn_word_u32) -> uint32_t {
        const uint32_t clamped = b.NewId();
        b.EmitBody(12, {t_u32, clamped, ext_glsl, 38U, dyn_word_u32,
                        get_u32_const(CompiledSpirv::kLdgSlotWords - 1U)}); // UMin
        uint32_t idx_id = clamped;
        if (slot > 0U) {
            idx_id = b.NewId();
            b.EmitBody(128, {t_u32, idx_id, clamped,
                             get_u32_const(slot * CompiledSpirv::kLdgSlotWords)});
        }
        const uint32_t ptr_id = b.NewId();
        const uint32_t val_id = b.NewId();
        b.EmitBody(65, {t_ptr_ssbo_u32, ptr_id, v_cb1, c_i32_0, idx_id});
        b.EmitBody(61, {t_u32, val_id, ptr_id});
        return val_id;
    };

    auto apply_fmod = [&](uint32_t id, bool abs_bit, bool neg_bit) -> uint32_t {
        uint32_t cur = id;
        if (abs_bit) {
            uint32_t aid = b.NewId();
            b.EmitBody(12, {t_f32, aid, ext_glsl, 4U, cur}); // FAbs
            cur = aid;
        }
        if (neg_bit) {
            uint32_t nid = b.NewId();
            b.EmitBody(127, {t_f32, nid, cur}); // OpFNegate
            cur = nid;
        }
        return cur;
    };

    auto apply_sat = [&](uint32_t id, uint64_t insn) -> uint32_t {
        if (((insn >> 50) & 1ULL) == 0ULL) return id;
        const uint32_t sid = b.NewId();
        b.EmitBody(12, {t_f32, sid, ext_glsl, 43U, id, c_f32_0, c_f32_1}); // FClamp
        return sid;
    };

    auto decode_imm20_f32 = [&](uint64_t w) -> uint32_t {
        const uint32_t bits = static_cast<uint32_t>(
            (((w >> 20) & 0x7FFFFULL) << 12) | (((w >> 56) & 1ULL) << 31));
        return get_f32_const(bits);
    };

    auto decode_imm20_u32 = [&](uint64_t w) -> uint32_t {
        uint32_t imm = static_cast<uint32_t>((w >> 20) & 0x7FFFFU);
        if ((w >> 39) & 1ULL) imm |= 0xFFF80000U;
        return get_f32_const(imm);
    };

    auto decode_imm20_s56 = [&](uint64_t w) -> uint32_t {
        uint32_t imm = static_cast<uint32_t>((w >> 20) & 0x7FFFFU);
        if ((w >> 56) & 1ULL) imm |= 0xFFF80000U;
        return get_f32_const(imm);
    };

    auto f2u = [&](uint32_t fid) -> uint32_t {
        const uint32_t uid = b.NewId();
        b.EmitBody(124, {t_u32, uid, fid}); // OpBitcast
        return uid;
    };
    auto u2f = [&](uint32_t uid) -> uint32_t {
        const uint32_t fid = b.NewId();
        b.EmitBody(124, {t_f32, fid, uid}); // OpBitcast
        return fid;
    };

    auto emit_lop3 = [&](uint32_t ua, uint32_t ub, uint32_t uc, uint32_t lut) -> uint32_t {
        auto bit_bin = [&](uint16_t spv_op, uint32_t x, uint32_t y) -> uint32_t {
            const uint32_t id = b.NewId();
            b.EmitBody(spv_op, {t_u32, id, x, y});
            return id;
        };
        auto bit_not = [&](uint32_t x) -> uint32_t {
            const uint32_t id = b.NewId();
            b.EmitBody(200, {t_u32, id, x}); // OpNot
            return id;
        };
        switch (lut) {
        case 0x00U: return c_u32_0;
        case 0xFFU: return get_u32_const(0xFFFFFFFFU);
        case 0xF0U: return ua;
        case 0xCCU: return ub;
        case 0xAAU: return uc;
        case 0x0FU: return bit_not(ua);
        case 0x33U: return bit_not(ub);
        case 0x55U: return bit_not(uc);
        case 0xC0U: return bit_bin(199U, ua, ub);
        case 0xA0U: return bit_bin(199U, ua, uc);
        case 0x88U: return bit_bin(199U, ub, uc);
        case 0xFCU: return bit_bin(197U, ua, ub);
        case 0xFAU: return bit_bin(197U, ua, uc);
        case 0xEEU: return bit_bin(197U, ub, uc);
        case 0x3CU: return bit_bin(198U, ua, ub);
        case 0x5AU: return bit_bin(198U, ua, uc);
        case 0x66U: return bit_bin(198U, ub, uc);
        case 0x80U: return bit_bin(199U, bit_bin(199U, ua, ub), uc);
        case 0xFEU: return bit_bin(197U, bit_bin(197U, ua, ub), uc);
        case 0x96U: return bit_bin(198U, bit_bin(198U, ua, ub), uc);
        default: break;
        }
        const uint32_t na = bit_not(ua);
        const uint32_t nb = bit_not(ub);
        const uint32_t nc = bit_not(uc);
        uint32_t acc = 0;
        for (uint32_t m = 0; m < 8U; m++) {
            if (((lut >> m) & 1U) == 0U) continue;
            const uint32_t ta = (m & 4U) ? ua : na;
            const uint32_t tb = (m & 2U) ? ub : nb;
            const uint32_t tc = (m & 1U) ? uc : nc;
            const uint32_t term = bit_bin(199U, bit_bin(199U, ta, tb), tc);
            acc = (acc == 0U) ? term : bit_bin(197U, acc, term);
        }
        return (acc != 0U) ? acc : c_u32_0;
    };

    auto maxwell_addr_of = [](size_t i) -> uint32_t {
        return 0x50U + static_cast<uint32_t>(i) * 8U + static_cast<uint32_t>((i + 1U) / 3U) * 8U;
    };

    bool saw_exit = false;
    std::vector<uint64_t> unknown_insns;
    for (size_t idx = 0; idx < insns.size(); ++idx) {
        std::erase_if(active_guards, [&](const auto& g) { return g.first <= idx; });
        for (const auto& sc : pending_switch_cases) {
            if (sc.start_idx == idx) {
                active_guards.emplace_back(sc.end_idx, sc.cond_id);
            }
        }
        const uint64_t w = insns[idx];
        const uint32_t op16 = static_cast<uint32_t>((w >> 48) & 0xFFFFULL);
        const uint32_t op12 = static_cast<uint32_t>((w >> 52) & 0xFFFULL);
        const uint32_t op8 = static_cast<uint32_t>((w >> 56) & 0xFFULL);

        const uint32_t gpred = static_cast<uint32_t>((w >> 16) & 7U);
        const uint32_t gneg = static_cast<uint32_t>((w >> 19) & 1U);
        if (gpred == 7U && gneg == 1U) {
            continue; // @!PT never executes
        }

        if (op12 == 0x010U) { // MOV32I
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t imm = static_cast<uint32_t>((w >> 20) & 0xFFFFFFFFULL);
            set_reg(dst, get_f32_const(imm), w);
        } else if (op16 == 0x5c98U) { // MOV reg
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t src = static_cast<uint32_t>((w >> 20) & 0xFFULL);
            const int32_t s_cb0_ptr = reg_cb0_ptr_off[src];
            const int32_t s_cb_bank = reg_cb_bank[src];
            const uint32_t s_cb_word = reg_cb_word[src];
            const int32_t s_ldg_off = reg_ldg_off[src];
            const int32_t s_ldg_slot = reg_ldg_slot[src];
            const uint32_t s_ldg_base = reg_ldg_base_lo[src];
            const int32_t prev_slot = (dst < 255U) ? reg_ldg_slot[dst] : -1;
            const uint32_t prev_base = (dst < 255U) ? reg_ldg_base_lo[dst] : 0U;
            const bool uncond = (gpred == 7U && gneg == 0U && active_guards.empty());
            set_reg(dst, regs[src], w);
            if (dst < 255U) {
                reg_cb0_ptr_off[dst] = s_cb0_ptr;
                reg_cb_bank[dst] = s_cb_bank;
                reg_cb_word[dst] = s_cb_word;
                reg_ldg_off[dst] = s_ldg_off;
                if (s_ldg_slot >= 0 && (uncond || (prev_slot == s_ldg_slot && prev_base == s_ldg_base))) {
                    reg_ldg_slot[dst] = s_ldg_slot;
                    reg_ldg_base_lo[dst] = s_ldg_base;
                }
            }
        } else if (op16 == 0x4c98U) { // MOV cbuf
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t word_off = static_cast<uint32_t>((w >> 20) & 0x3FFFULL);
            const uint32_t bank = static_cast<uint32_t>((w >> 34) & 0x1FULL);
            set_reg(dst, read_cbuf(bank, word_off), w);
            if (dst < 255U) {
                reg_cb_bank[dst] = static_cast<int32_t>(bank);
                reg_cb_word[dst] = word_off;
                reg_ldg_off[dst] = -1;
            }
        } else if ((w >> 49) == (0xefd8ULL >> 1)) { // ALD
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t addr = static_cast<uint32_t>((w >> 20) & 0x3FFULL);
            const uint32_t comps = static_cast<uint32_t>(((w >> 47) & 3ULL) + 1ULL);
            for (uint32_t c = 0; c < comps; c++) {
                const uint32_t cur = addr + c * 4U;
                if (cur >= 0x70U && cur < 0x270U) {
                    out.ald_mask |= (1U << ((cur - 0x70U) / 16U));
                }
                uint32_t v = c_f32_0;
                if (cur >= 0x80U && cur < 0x90U) {
                    const uint32_t eid = b.NewId();
                    b.EmitBody(81, {t_f32, eid, loaded_in0, (cur - 0x80U) / 4U});
                    v = eid;
                } else if (cur >= 0x90U && cur < 0xA0U) {
                    const uint32_t eid = b.NewId();
                    b.EmitBody(81, {t_f32, eid, loaded_in1, (cur - 0x90U) / 4U});
                    v = eid;
                } else if (!is_fragment && cur >= 0xA0U && cur < 0xB0U) {
                    const uint32_t eid = b.NewId();
                    b.EmitBody(81, {t_f32, eid, loaded_in2, (cur - 0xA0U) / 4U});
                    v = eid;
                } else if (!is_fragment && cur == 0x2f8U) {
                    v = u2f(loaded_instance_id);
                } else if (!is_fragment && cur == 0x2fcU) {
                    v = u2f(loaded_vertex_id);
                }
                set_reg(dst + c, v, w);
            }
        } else if ((w >> 49) == (0xeff0ULL >> 1)) { // AST
            const uint32_t src = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t addr = static_cast<uint32_t>((w >> 20) & 0x3FFULL);
            const uint32_t comps = static_cast<uint32_t>(((w >> 47) & 3ULL) + 1ULL);
            const uint32_t cond = eval_exec_cond(w);
            auto write_out = [&](uint32_t& slot, uint32_t rid) {
                if (cond == 0U) {
                    slot = rid;
                } else {
                    const uint32_t sel = b.NewId();
                    b.EmitBody(169, {t_f32, sel, cond, rid, slot});
                    slot = sel;
                }
            };
            for (uint32_t c = 0; c < comps; c++) {
                const uint32_t cur = addr + c * 4U;
                if (cur >= 0x70U && cur < 0x270U) {
                    out.ast_mask |= (1U << ((cur - 0x70U) / 16U));
                }
                const uint32_t rid = (src + c < 256U) ? regs[src + c] : c_f32_0;
                if (cur >= 0x70U && cur < 0x80U) {
                    write_out(out_pos[(cur - 0x70U) / 4U], rid);
                } else if (cur >= 0x80U && cur < 0x80U + kMaxVaryings * 16U) {
                    write_out(out_var[(cur - 0x80U) / 16U][((cur - 0x80U) % 16U) / 4U], rid);
                }
            }
        } else if (op8 == 0xe0U) { // IPA
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t byte_off = static_cast<uint32_t>(((w >> 30) & 0xFFULL) * 4U);
            if (byte_off >= 0x70U && byte_off < 0x270U) {
                out.ipa_mask |= (1U << ((byte_off - 0x70U) / 16U));
            }
            if (is_fragment && byte_off == 0x7CU) {
                set_reg(dst, c_f32_1, w);
            } else if (is_fragment && byte_off >= 0x80U && byte_off < 0x80U + kMaxVaryings * 16U) {
                const uint32_t lin = loaded_frag_in[(byte_off - 0x80U) / 16U];
                const uint32_t eid = b.NewId();
                b.EmitBody(81, {t_f32, eid, lin, ((byte_off - 0x80U) % 16U) / 4U});
                set_reg(dst, eid, w);
            }
        } else if ((op16 & ~4U) == 0x5c58U || (op16 & ~4U) == 0x4c58U || (op16 & ~4U) == 0x3858U) { // FADD
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = apply_fmod(regs[(w >> 8) & 0xFFULL], (w >> 46) & 1ULL, (w >> 45) & 1ULL);
            uint32_t rb = 0;
            if ((op16 & 0xF000U) == 0x5000U) rb = regs[(w >> 20) & 0xFFULL];
            else if ((op16 & 0xF000U) == 0x4000U) rb = read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFU);
            else rb = decode_imm20_f32(w);
            rb = apply_fmod(rb, (w >> 49) & 1ULL, (w >> 48) & 1ULL);
            const uint32_t id = b.NewId();
            b.EmitBody(129, {t_f32, id, ra, rb});
            set_reg(dst, apply_sat(id, w), w);
        } else if ((op16 & ~4U) == 0x5c68U || (op16 & ~4U) == 0x4c68U || (op16 & ~4U) == 0x3868U) { // FMUL
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = apply_fmod(regs[(w >> 8) & 0xFFULL], false, false);
            uint32_t rb = 0;
            if ((op16 & 0xF000U) == 0x5000U) rb = regs[(w >> 20) & 0xFFULL];
            else if ((op16 & 0xF000U) == 0x4000U) rb = read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFU);
            else rb = decode_imm20_f32(w);
            rb = apply_fmod(rb, false, (w >> 48) & 1ULL);
            const uint32_t id = b.NewId();
            b.EmitBody(133, {t_f32, id, ra, rb});
            set_reg(dst, apply_sat(id, w), w);
        } else if (op12 == 0x1e0U) { // FMUL32I
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = regs[(w >> 8) & 0xFFULL];
            const uint32_t imm = static_cast<uint32_t>((w >> 20) & 0xFFFFFFFFULL);
            const uint32_t id = b.NewId();
            b.EmitBody(133, {t_f32, id, ra, get_f32_const(imm)});
            set_reg(dst, id, w);
        } else if ((op16 & 0xFFC0U) == 0x5980U || (op16 & 0xFFC0U) == 0x4980U) { // FFMA
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = regs[(w >> 8) & 0xFFULL];
            const uint32_t rb = ((op16 & 0xF000U) == 0x5000U)
                ? regs[(w >> 20) & 0xFFULL]
                : read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFU);
            const uint32_t rc = regs[(w >> 39) & 0xFFULL];
            const uint32_t mul_id = b.NewId();
            const uint32_t add_id = b.NewId();
            b.EmitBody(133, {t_f32, mul_id, ra, rb});
            b.EmitBody(129, {t_f32, add_id, mul_id, rc});
            set_reg(dst, apply_sat(add_id, w), w);
        } else if ((op16 & ~4U) == 0x5c60U || (op16 & ~4U) == 0x4c60U || (op16 & ~4U) == 0x3860U) { // FMNMX
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = regs[(w >> 8) & 0xFFULL];
            uint32_t rb = 0;
            if ((op16 & 0xF000U) == 0x5000U) rb = regs[(w >> 20) & 0xFFULL];
            else if ((op16 & 0xF000U) == 0x4000U) rb = read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFU);
            else rb = decode_imm20_f32(w);
            const uint32_t ps = static_cast<uint32_t>((w >> 39) & 7U);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1U);
            const uint32_t fmin_id = b.NewId();
            const uint32_t fmax_id = b.NewId();
            b.EmitBody(12, {t_f32, fmin_id, ext_glsl, 37U, ra, rb}); // FMin
            b.EmitBody(12, {t_f32, fmax_id, ext_glsl, 40U, ra, rb}); // FMax
            uint32_t res_id = fmin_id;
            if (ps == 7U) {
                res_id = pneg ? fmax_id : fmin_id;
            } else {
                const uint32_t cond = eval_pred(ps, pneg);
                res_id = b.NewId();
                b.EmitBody(169, {t_f32, res_id, cond, fmin_id, fmax_id});
            }
            set_reg(dst, res_id, w);
        } else if (op16 == 0x5080U) { // MUFU
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = regs[(w >> 8) & 0xFFULL];
            const uint32_t m_op = static_cast<uint32_t>((w >> 20) & 0x3FULL);
            const uint32_t id = b.NewId();
            switch (m_op) {
            case 0U: b.EmitBody(12, {t_f32, id, ext_glsl, 14U, ra}); break; // Cos
            case 1U: b.EmitBody(12, {t_f32, id, ext_glsl, 13U, ra}); break; // Sin
            case 2U: b.EmitBody(12, {t_f32, id, ext_glsl, 29U, ra}); break; // Exp2
            case 3U: b.EmitBody(12, {t_f32, id, ext_glsl, 30U, ra}); break; // Log2
            case 4U: b.EmitBody(136, {t_f32, id, c_f32_1, ra}); break;     // Rcp (1/x)
            case 5U: b.EmitBody(12, {t_f32, id, ext_glsl, 32U, ra}); break; // InverseSqrt
            case 8U: b.EmitBody(12, {t_f32, id, ext_glsl, 31U, ra}); break; // Sqrt
            default: b.EmitBody(129, {t_f32, id, ra, c_f32_0}); break;
            }
            set_reg(dst, id, w);
        } else if ((op16 & 0xFFF0U) == 0x5bb0U || (op16 & 0xFFF0U) == 0x4bb0U || (op16 & 0xFEF0U) == 0x36b0U) { // FSETP
            const uint32_t pd2 = static_cast<uint32_t>(w & 7ULL);
            const uint32_t pd1 = static_cast<uint32_t>((w >> 3) & 7ULL);
            const uint32_t ra = apply_fmod(regs[(w >> 8) & 0xFFULL], ((w >> 7) & 1ULL) != 0ULL, ((w >> 43) & 1ULL) != 0ULL);
            uint32_t rb_raw = 0;
            if ((op16 & 0xF000U) == 0x5000U) rb_raw = regs[(w >> 20) & 0xFFULL];
            else if ((op16 & 0xF000U) == 0x4000U) rb_raw = read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFULL);
            else rb_raw = decode_imm20_f32(w);
            const uint32_t rb = apply_fmod(rb_raw, ((w >> 44) & 1ULL) != 0ULL, ((w >> 6) & 1ULL) != 0ULL);
            const uint32_t pin = static_cast<uint32_t>((w >> 39) & 7ULL);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1ULL);
            const uint32_t combine = static_cast<uint32_t>((w >> 45) & 3ULL);
            const uint32_t cmp = static_cast<uint32_t>((w >> 48) & 0xFULL);
            uint16_t spv_cmp = 180; // OpFOrdEqual
            bool want_val = true;
            bool fixed = false;
            switch (cmp) {
            case 0U: fixed = true; want_val = false; break;
            case 1U: spv_cmp = 184; break; // LT
            case 2U: spv_cmp = 180; break; // EQ
            case 3U: spv_cmp = 188; break; // LE
            case 4U: spv_cmp = 186; break; // GT
            case 5U: spv_cmp = 183; break; // NE
            case 6U: spv_cmp = 190; break; // GE
            case 7U: fixed = true; want_val = true; break;
            case 8U: fixed = true; want_val = false; break;
            case 9U: spv_cmp = 184; break;
            case 10U: spv_cmp = 180; break;
            case 11U: spv_cmp = 188; break;
            case 12U: spv_cmp = 186; break;
            case 13U: spv_cmp = 183; break;
            case 14U: spv_cmp = 190; break;
            default: fixed = true; want_val = true; break;
            }
            uint32_t res_b = fixed ? (want_val ? c_bool_true : c_bool_false) : b.NewId();
            if (!fixed) {
                b.EmitBody(spv_cmp, {t_bool, res_b, ra, rb});
            }
            auto apply_combine = [&](uint32_t bval) -> uint32_t {
                if (pin == 7U && pneg == 0U && combine == 0U) return bval;
                const uint32_t in_p = eval_pred(pin, pneg);
                const uint16_t comb_op = (combine == 0U) ? 167U : (combine == 1U) ? 166U : 165U;
                const uint32_t cid = b.NewId();
                b.EmitBody(comb_op, {t_bool, cid, bval, in_p});
                return cid;
            };
            if (pd1 < 7U) set_pred(pd1, apply_combine(res_b), w);
            if (pd2 < 7U) {
                const uint32_t inv = b.NewId();
                b.EmitBody(168, {t_bool, inv, res_b});
                set_pred(pd2, apply_combine(inv), w);
            }
        } else if ((op16 & ~4U) == 0x5ca0U || (op16 & ~4U) == 0x4ca0U || (op16 & ~0x0104U) == 0x38a0U) { // SEL
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra_idx = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t ra = regs[ra_idx];
            const int32_t sa = reg_ldg_slot[ra_idx];
            const uint32_t ba = reg_ldg_base_lo[ra_idx];
            int32_t sb = -1;
            uint32_t bb = 0U;
            uint32_t rb = 0;
            if ((op16 & 0xF000U) == 0x5000U) {
                const uint32_t rb_idx = static_cast<uint32_t>((w >> 20) & 0xFFULL);
                rb = regs[rb_idx];
                sb = reg_ldg_slot[rb_idx];
                bb = reg_ldg_base_lo[rb_idx];
            } else if ((op16 & 0xF000U) == 0x4000U) {
                rb = read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFULL);
            } else {
                rb = decode_imm20_s56(w);
            }
            const int32_t prev_slot = (dst < 255U) ? reg_ldg_slot[dst] : -1;
            const uint32_t prev_base = (dst < 255U) ? reg_ldg_base_lo[dst] : 0U;
            const bool uncond = (gpred == 7U && gneg == 0U && active_guards.empty());
            const uint32_t ps = static_cast<uint32_t>((w >> 39) & 7U);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1U);
            const uint32_t cond = eval_pred(ps, pneg);
            const uint32_t id = b.NewId();
            b.EmitBody(169, {t_f32, id, cond, ra, rb});
            set_reg(dst, id, w);
            int32_t ps_out = -1;
            uint32_t pb_out = 0U;
            if (sa >= 0 && (sb < 0 || (sb == sa && bb == ba))) {
                ps_out = sa;
                pb_out = ba;
            } else if (sb >= 0 && sa < 0) {
                ps_out = sb;
                pb_out = bb;
            }
            if (dst < 255U && ps_out >= 0 && (uncond || (prev_slot == ps_out && prev_base == pb_out))) {
                reg_ldg_slot[dst] = ps_out;
                reg_ldg_base_lo[dst] = pb_out;
            }
        } else if ((op16 & 0xFFF8U) == 0x5c10U || (op12 & 0xFEFU) == 0x1c0U) { // IADD / IADD32I (bit 56 = neg_a)
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra_idx = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const int32_t sa = reg_ldg_slot[ra_idx];
            const uint32_t ba = reg_ldg_base_lo[ra_idx];
            int32_t sb = -1;
            uint32_t bb = 0U;
            bool neg_a = false;
            bool neg_b = false;
            uint32_t ua = f2u(regs[ra_idx]);
            uint32_t ub = 0;
            if ((op12 & 0xFEFU) == 0x1c0U) {
                const uint32_t imm = static_cast<uint32_t>((w >> 20) & 0xFFFFFFFFULL);
                neg_a = ((w >> 56) & 1ULL) != 0ULL;
                if (neg_a) {
                    const uint32_t na = b.NewId();
                    b.EmitBody(130, {t_u32, na, c_u32_0, ua}); // OpISub
                    ua = na;
                }
                ub = get_u32_const(imm);
            } else {
                const uint32_t rb_idx = static_cast<uint32_t>((w >> 20) & 0xFFULL);
                sb = reg_ldg_slot[rb_idx];
                bb = reg_ldg_base_lo[rb_idx];
                ub = f2u(regs[rb_idx]);
                neg_b = ((w >> 48) & 1ULL) != 0ULL;
                neg_a = ((w >> 49) & 1ULL) != 0ULL;
                if (neg_a) {
                    const uint32_t na = b.NewId();
                    b.EmitBody(130, {t_u32, na, c_u32_0, ua}); // OpISub
                    ua = na;
                }
                if (neg_b) {
                    const uint32_t nb = b.NewId();
                    b.EmitBody(130, {t_u32, nb, c_u32_0, ub}); // OpISub
                    ub = nb;
                }
            }
            const int32_t prev_slot = (dst < 255U) ? reg_ldg_slot[dst] : -1;
            const uint32_t prev_base = (dst < 255U) ? reg_ldg_base_lo[dst] : 0U;
            const bool uncond = (gpred == 7U && gneg == 0U && active_guards.empty());
            const uint32_t sum = b.NewId();
            b.EmitBody(128, {t_u32, sum, ua, ub}); // OpIAdd
            set_reg(dst, u2f(sum), w);
            int32_t pslot = -1;
            uint32_t pbase = 0U;
            if (!neg_a && !neg_b) {
                if (sa >= 0 && sb < 0) {
                    pslot = sa;
                    pbase = ba;
                } else if (sb >= 0 && sa < 0) {
                    pslot = sb;
                    pbase = bb;
                }
            }
            if (dst < 255U && pslot >= 0 && (uncond || (prev_slot == pslot && prev_base == pbase))) {
                reg_ldg_slot[dst] = pslot;
                reg_ldg_base_lo[dst] = pbase;
            }
        } else if ((op16 & 0xFFF8U) == 0x5c18U) { // ISCADD
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra_idx = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t rb_idx = static_cast<uint32_t>((w >> 20) & 0xFFULL);
            const int32_t sa = reg_ldg_slot[ra_idx];
            const uint32_t ba = reg_ldg_base_lo[ra_idx];
            const int32_t sb = reg_ldg_slot[rb_idx];
            const uint32_t bb = reg_ldg_base_lo[rb_idx];
            uint32_t ua = f2u(regs[ra_idx]);
            uint32_t ub = f2u(regs[rb_idx]);
            const uint32_t scale = static_cast<uint32_t>((w >> 39) & 0x1FULL);
            const bool neg_b = ((w >> 48) & 1ULL) != 0ULL;
            const bool neg_a = ((w >> 49) & 1ULL) != 0ULL;
            if (scale > 0U) {
                const uint32_t sh = b.NewId();
                b.EmitBody(196, {t_u32, sh, ua, get_u32_const(scale)}); // OpShiftLeftLogical
                ua = sh;
            }
            if (neg_a) {
                const uint32_t na = b.NewId();
                b.EmitBody(130, {t_u32, na, c_u32_0, ua});
                ua = na;
            }
            if (neg_b) {
                const uint32_t nb = b.NewId();
                b.EmitBody(130, {t_u32, nb, c_u32_0, ub});
                ub = nb;
            }
            const int32_t prev_slot = (dst < 255U) ? reg_ldg_slot[dst] : -1;
            const uint32_t prev_base = (dst < 255U) ? reg_ldg_base_lo[dst] : 0U;
            const bool uncond = (gpred == 7U && gneg == 0U && active_guards.empty());
            const uint32_t sum = b.NewId();
            b.EmitBody(128, {t_u32, sum, ua, ub});
            set_reg(dst, u2f(sum), w);
            int32_t pslot = -1;
            uint32_t pbase = 0U;
            if (!neg_b && sb >= 0 && sa < 0) {
                pslot = sb;
                pbase = bb;
            } else if (scale == 0U && !neg_a && !neg_b && sa >= 0 && sb < 0) {
                pslot = sa;
                pbase = ba;
            }
            if (dst < 255U && pslot >= 0 && (uncond || (prev_slot == pslot && prev_base == pbase))) {
                reg_ldg_slot[dst] = pslot;
                reg_ldg_base_lo[dst] = pbase;
            }
        } else if ((op16 & ~4U) == 0x5c48U || (op16 & ~4U) == 0x3848U ||
                   (op16 & 0xFFF8U) == 0x5c28U || (op16 & 0xFFF8U) == 0x3828U) { // SHL / SHR
            const bool is_shl = ((op16 & ~4U) == 0x5c48U || (op16 & ~4U) == 0x3848U);
            const bool is_imm = (op16 & 0xF000U) == 0x3000U;
            const bool is_signed = !is_shl && (((w >> 48) & 1ULL) != 0ULL);
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ua = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t ub = is_imm
                ? get_u32_const(static_cast<uint32_t>((w >> 20) & 0x3FULL))
                : f2u(regs[(w >> 20) & 0xFFULL]);
            const uint32_t res = b.NewId();
            if (is_signed) {
                const uint32_t ia = b.NewId();
                b.EmitBody(124, {t_i32, ia, ua});
                b.EmitBody(195, {t_i32, res, ia, ub}); // OpShiftRightArithmetic
            } else {
                b.EmitBody(is_shl ? 196U : 194U, {t_u32, res, ua, ub});
            }
            set_reg(dst, u2f(res), w);
        } else if ((op16 & 0xFFF8U) == 0x5c40U || (op16 & 0xFEF8U) == 0x3840U) { // LOP
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            uint32_t ua = f2u(regs[(w >> 8) & 0xFFULL]);
            uint32_t ub = ((op16 & 0xF000U) == 0x3000U)
                ? f2u(decode_imm20_u32(w))
                : f2u(regs[(w >> 20) & 0xFFULL]);
            if ((w >> 39) & 1ULL) {
                const uint32_t inv = b.NewId();
                b.EmitBody(200, {t_u32, inv, ua}); // OpNot
                ua = inv;
            }
            if ((w >> 40) & 1ULL) {
                const uint32_t inv = b.NewId();
                b.EmitBody(200, {t_u32, inv, ub});
                ub = inv;
            }
            const uint32_t lop_op = static_cast<uint32_t>((w >> 41) & 3U);
            const uint32_t res = (lop_op == 3U) ? ub : b.NewId();
            if (lop_op != 3U) {
                const uint16_t spv_op = (lop_op == 0U) ? 199U : (lop_op == 1U) ? 197U : 198U; // AND / OR / XOR
                b.EmitBody(spv_op, {t_u32, res, ua, ub});
            }
            set_reg(dst, u2f(res), w);
            const uint32_t pt = static_cast<uint32_t>((w >> 48) & 7ULL);
            if (pt < 7U) {
                const uint32_t nz = b.NewId();
                b.EmitBody(171, {t_bool, nz, res, c_u32_0}); // OpINotEqual
                set_pred(pt, nz, w);
            }
        } else if ((op16 & 0xFFFAU) == 0x5c20U || (op16 & 0xFEFAU) == 0x3820U) { // IMNMX
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ua = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t ub = ((op16 & 0xF000U) == 0x3000U)
                ? f2u(decode_imm20_s56(w))
                : f2u(regs[(w >> 20) & 0xFFULL]);
            const bool is_signed = ((w >> 48) & 1ULL) != 0ULL;
            const uint32_t ps = static_cast<uint32_t>((w >> 39) & 7U);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1U);
            uint32_t min_id = b.NewId();
            uint32_t max_id = b.NewId();
            uint32_t res_t = t_u32;
            if (is_signed) {
                const uint32_t ia = b.NewId();
                const uint32_t ib = b.NewId();
                b.EmitBody(124, {t_i32, ia, ua});
                b.EmitBody(124, {t_i32, ib, ub});
                b.EmitBody(12, {t_i32, min_id, ext_glsl, 39U, ia, ib}); // SMin
                b.EmitBody(12, {t_i32, max_id, ext_glsl, 42U, ia, ib}); // SMax
                res_t = t_i32;
            } else {
                b.EmitBody(12, {t_u32, min_id, ext_glsl, 38U, ua, ub}); // UMin
                b.EmitBody(12, {t_u32, max_id, ext_glsl, 41U, ua, ub}); // UMax
            }
            uint32_t sel_id = min_id;
            if (ps == 7U) {
                sel_id = pneg ? max_id : min_id;
            } else {
                const uint32_t cond = eval_pred(ps, pneg);
                sel_id = b.NewId();
                b.EmitBody(169, {res_t, sel_id, cond, min_id, max_id});
            }
            set_reg(dst, u2f(sel_id), w);
        } else if ((op16 & 0xFF00U) == 0x5800U) { // FSET / FSET.BF
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = regs[(w >> 8) & 0xFFULL];
            const uint32_t rb = regs[(w >> 20) & 0xFFULL];
            const uint32_t pin = static_cast<uint32_t>((w >> 39) & 7ULL);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1ULL);
            const uint32_t combine = static_cast<uint32_t>((w >> 45) & 3ULL);
            const uint32_t cmp = static_cast<uint32_t>((w >> 48) & 0xFULL);
            const bool bf = ((w >> 52) & 1ULL) != 0ULL;
            uint32_t res_b = c_bool_false;
            if (cmp == 0U || cmp == 8U) {
                if (cmp == 8U) {
                    const uint32_t oa = b.NewId();
                    const uint32_t ob = b.NewId();
                    const uint32_t both = b.NewId();
                    res_b = b.NewId();
                    b.EmitBody(180, {t_bool, oa, ra, ra});
                    b.EmitBody(180, {t_bool, ob, rb, rb});
                    b.EmitBody(167, {t_bool, both, oa, ob});
                    b.EmitBody(168, {t_bool, res_b, both}); // !ordered
                }
            } else if (cmp == 7U) {
                const uint32_t oa = b.NewId();
                const uint32_t ob = b.NewId();
                res_b = b.NewId();
                b.EmitBody(180, {t_bool, oa, ra, ra});
                b.EmitBody(180, {t_bool, ob, rb, rb});
                b.EmitBody(167, {t_bool, res_b, oa, ob}); // NUM (neither NaN)
            } else if (cmp == 15U) {
                res_b = c_bool_true;
            } else {
                static constexpr uint16_t kOrdOps[6]{184U, 180U, 188U, 186U, 183U, 190U};
                static constexpr uint16_t kUnordOps[6]{185U, 181U, 189U, 187U, 183U, 191U};
                const uint32_t idx_c = (cmp < 8U) ? (cmp - 1U) : (cmp - 9U);
                const uint16_t spv_cmp = (idx_c < 6U) ? ((cmp < 8U) ? kOrdOps[idx_c] : kUnordOps[idx_c]) : 180U;
                res_b = b.NewId();
                b.EmitBody(spv_cmp, {t_bool, res_b, ra, rb});
            }
            uint32_t final_b = res_b;
            if (!(pin == 7U && pneg == 0U && combine == 0U)) {
                const uint32_t in_p = eval_pred(pin, pneg);
                const uint16_t comb_op = (combine == 0U) ? 167U : (combine == 1U) ? 166U : 165U;
                final_b = b.NewId();
                b.EmitBody(comb_op, {t_bool, final_b, res_b, in_p});
            }
            const uint32_t true_f = bf ? c_f32_1 : get_f32_const(0xFFFFFFFFU);
            const uint32_t out_f = b.NewId();
            b.EmitBody(169, {t_f32, out_f, final_b, true_f, c_f32_0});
            set_reg(dst, out_f, w);
        } else if ((op16 & 0xFFF8U) == 0x5cb0U) { // F2I
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const bool is_signed = ((w >> 12) & 1ULL) != 0ULL;
            const uint32_t src = regs[(w >> 20) & 0xFFULL];
            const uint32_t rnd = static_cast<uint32_t>((w >> 39) & 3ULL);
            const uint32_t rnd_inst = (rnd == 0U) ? 2U : (rnd == 1U) ? 8U : (rnd == 2U) ? 9U : 3U; // RoundEven/Floor/Ceil/Trunc
            const uint32_t r_id = b.NewId();
            b.EmitBody(12, {t_f32, r_id, ext_glsl, rnd_inst, src});
            const uint32_t conv_id = b.NewId();
            b.EmitBody(is_signed ? 110U : 109U, {is_signed ? t_i32 : t_u32, conv_id, r_id}); // OpConvertFToS / OpConvertFToU
            set_reg(dst, u2f(conv_id), w);
        } else if ((op16 & 0xFFF8U) == 0x5cb8U) { // I2F
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t src_sz = static_cast<uint32_t>((w >> 10) & 3ULL);
            const bool is_signed = ((w >> 13) & 1ULL) != 0ULL;
            const uint32_t bsel = static_cast<uint32_t>((w >> 41) & 3ULL);
            uint32_t uval = f2u(regs[(w >> 20) & 0xFFULL]);
            uint32_t conv_in = uval;
            if (src_sz == 0U || src_sz == 1U) {
                const uint32_t bit_off = get_u32_const(bsel * 8U);
                const uint32_t bit_cnt = get_u32_const((src_sz == 0U) ? 8U : 16U);
                const uint32_t ext_id = b.NewId();
                if (is_signed) {
                    const uint32_t ival = b.NewId();
                    b.EmitBody(124, {t_i32, ival, uval});
                    b.EmitBody(202, {t_i32, ext_id, ival, bit_off, bit_cnt});
                } else {
                    b.EmitBody(203, {t_u32, ext_id, uval, bit_off, bit_cnt});
                }
                conv_in = ext_id;
            } else if (is_signed) {
                const uint32_t ival = b.NewId();
                b.EmitBody(124, {t_i32, ival, uval});
                conv_in = ival;
            }
            const uint32_t f_id = b.NewId();
            b.EmitBody(is_signed ? 111U : 112U, {t_f32, f_id, conv_in}); // OpConvertSToF / OpConvertUToF
            set_reg(dst, f_id, w);
        } else if ((op16 & 0xFFF8U) == 0x5ca8U || (op16 & 0xFFF8U) == 0x4ca8U) { // F2F
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t dst_sz = static_cast<uint32_t>((w >> 8) & 3ULL);
            const uint32_t src_sz = static_cast<uint32_t>((w >> 10) & 3ULL);
            const bool high = ((w >> 41) & 1ULL) != 0ULL;
            const bool neg = ((w >> 45) & 1ULL) != 0ULL;
            const bool abs_b = ((w >> 49) & 1ULL) != 0ULL;
            const uint32_t src = ((op16 & 0xF000U) == 0x5000U)
                ? regs[(w >> 20) & 0xFFULL]
                : read_cbuf((w >> 34) & 0x1FULL, (w >> 20) & 0x3FFFULL);
            uint32_t out_f = src;
            if (src_sz == 1U && dst_sz == 2U) {
                const uint32_t vec2_id = b.NewId();
                const uint32_t lane_id = b.NewId();
                b.EmitBody(12, {t_vec2, vec2_id, ext_glsl, 62U, f2u(src)}); // UnpackHalf2x16
                b.EmitBody(81, {t_f32, lane_id, vec2_id, high ? 1U : 0U});
                out_f = apply_fmod(lane_id, abs_b, neg);
            } else if (src_sz == 2U && dst_sz == 1U) {
                const uint32_t mod_f = apply_fmod(src, abs_b, neg);
                const uint32_t vec2_id = b.NewId();
                const uint32_t pk_id = b.NewId();
                b.EmitBody(80, {t_vec2, vec2_id, mod_f, c_f32_0});
                b.EmitBody(12, {t_u32, pk_id, ext_glsl, 58U, vec2_id}); // PackHalf2x16
                out_f = u2f(pk_id);
            } else {
                out_f = apply_sat(apply_fmod(src, abs_b, neg), w);
            }
            set_reg(dst, out_f, w);
        } else if ((op16 & 0xFFC0U) == 0x5b00U || (op16 & 0xFEC0U) == 0x3600U) { // XMAD
            const bool is_imm = (op16 & 0xF000U) == 0x3000U;
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const bool a_hi = ((w >> 53) & 1ULL) != 0ULL;
            const bool b_hi = !is_imm && (((w >> 35) & 1ULL) != 0ULL);
            const uint32_t mode = static_cast<uint32_t>((w >> 50) & 3ULL);
            const uint32_t ua = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t uc = f2u(regs[(w >> 39) & 0xFFULL]);
            const uint32_t c_16 = get_u32_const(16U);
            const uint32_t ha = b.NewId();
            b.EmitBody(203, {t_u32, ha, ua, a_hi ? c_16 : c_u32_0, c_16});
            uint32_t hb = 0;
            if (is_imm) {
                hb = get_u32_const(static_cast<uint32_t>((w >> 20) & 0xFFFFULL));
            } else {
                hb = b.NewId();
                b.EmitBody(203, {t_u32, hb, f2u(regs[(w >> 20) & 0xFFULL]), b_hi ? c_16 : c_u32_0, c_16});
            }
            uint32_t prod = b.NewId();
            b.EmitBody(132, {t_u32, prod, ha, hb}); // OpIMul
            if (mode == 3U) {
                const uint32_t psl = b.NewId();
                b.EmitBody(196, {t_u32, psl, prod, c_16});
                prod = psl;
            }
            uint32_t add_c = uc;
            if (mode == 1U) {
                add_c = b.NewId();
                b.EmitBody(203, {t_u32, add_c, uc, c_u32_0, c_16});
            } else if (mode == 2U) {
                add_c = b.NewId();
                b.EmitBody(203, {t_u32, add_c, uc, c_16, c_16});
            }
            const uint32_t sum = b.NewId();
            b.EmitBody(128, {t_u32, sum, prod, add_c});
            set_reg(dst, u2f(sum), w);
        } else if (op16 == 0x38e8U) { // P2R
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t base_u = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t mask = static_cast<uint32_t>((w >> 20) & 0x7FULL);
            const uint32_t bshift = static_cast<uint32_t>(((w >> 41) & 3ULL) * 8ULL);
            const uint32_t keep_mask = get_u32_const(~(mask << bshift));
            uint32_t acc = b.NewId();
            b.EmitBody(199, {t_u32, acc, base_u, keep_mask}); // OpBitwiseAnd
            for (uint32_t k = 0; k < 7U; k++) {
                if (((mask >> k) & 1U) == 0U) continue;
                const uint32_t bit_u = b.NewId();
                const uint32_t nxt = b.NewId();
                b.EmitBody(169, {t_u32, bit_u, preds[k], get_u32_const(1U << (bshift + k)), c_u32_0});
                b.EmitBody(197, {t_u32, nxt, acc, bit_u}); // OpBitwiseOr
                acc = nxt;
            }
            set_reg(dst, u2f(acc), w);
        } else if (op16 == 0x38f0U) { // R2P
            const uint32_t src_u = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t mask = static_cast<uint32_t>((w >> 20) & 0x7FULL);
            const uint32_t bshift = static_cast<uint32_t>(((w >> 41) & 3ULL) * 8ULL);
            for (uint32_t k = 0; k < 7U; k++) {
                if (((mask >> k) & 1U) == 0U) continue;
                const uint32_t masked = b.NewId();
                const uint32_t pb = b.NewId();
                b.EmitBody(199, {t_u32, masked, src_u, get_u32_const(1U << (bshift + k))});
                b.EmitBody(171, {t_bool, pb, masked, c_u32_0});
                set_pred(k, pb, w);
            }
        } else if ((op16 & 0xFFF8U) == 0xef10U) { // SHFL
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t lane = static_cast<uint32_t>((w >> 20) & 0x1FULL);
            const uint32_t mode = static_cast<uint32_t>((w >> 30) & 3ULL);
            const uint32_t pt = static_cast<uint32_t>((w >> 48) & 7ULL);
            uint32_t val = regs[ra];
            if (is_fragment && mode == 3U && (lane == 1U || lane == 2U)) {
                const uint32_t d = b.NewId();
                const uint32_t sum = b.NewId();
                b.EmitBody(lane == 1U ? 207U : 208U, {t_f32, d, regs[ra]}); // OpDPdx / OpDPdy
                b.EmitBody(129, {t_f32, sum, regs[ra], d});
                val = sum;
            }
            set_reg(dst, val, w);
            if (pt < 7U) set_pred(pt, c_bool_true, w);
        } else if (op16 == 0x50f8U) { // FSWZADD
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = regs[(w >> 8) & 0xFFULL];
            const uint32_t rb = regs[(w >> 20) & 0xFFULL];
            const uint32_t l0 = static_cast<uint32_t>((w >> 28) & 3ULL);
            uint32_t res = rb;
            if (l0 == 0U) {
                res = b.NewId();
                b.EmitBody(129, {t_f32, res, ra, rb}); // OpFAdd
            } else if (l0 == 1U) {
                res = b.NewId();
                b.EmitBody(131, {t_f32, res, rb, ra}); // rb - ra
            } else if (l0 == 2U) {
                res = b.NewId();
                b.EmitBody(131, {t_f32, res, ra, rb}); // ra - rb
            }
            set_reg(dst, res, w);
        } else if ((op16 & 0xFFF8U) == 0x3800U) { // BFE
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t src_u = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t off = get_u32_const(static_cast<uint32_t>((w >> 20) & 0xFFULL));
            const uint32_t cnt = get_u32_const(static_cast<uint32_t>((w >> 28) & 0xFFULL));
            const bool is_signed = ((w >> 48) & 1ULL) != 0ULL;
            const uint32_t ext_id = b.NewId();
            if (is_signed) {
                const uint32_t ival = b.NewId();
                b.EmitBody(124, {t_i32, ival, src_u});
                b.EmitBody(202, {t_i32, ext_id, ival, off, cnt});
            } else {
                b.EmitBody(203, {t_u32, ext_id, src_u, off, cnt});
            }
            set_reg(dst, u2f(ext_id), w);
        } else if ((op16 & 0xFFF8U) == 0x5ce0U) { // I2I
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            set_reg(dst, regs[(w >> 20) & 0xFFULL], w);
        } else if (op16 == 0x5090U) { // PSETP
            const uint32_t pd2 = static_cast<uint32_t>(w & 7ULL);
            const uint32_t pd1 = static_cast<uint32_t>((w >> 3) & 7ULL);
            const uint32_t pa = eval_pred(static_cast<uint32_t>((w >> 12) & 7ULL),
                                          static_cast<uint32_t>((w >> 15) & 1ULL));
            const uint32_t pb = eval_pred(static_cast<uint32_t>((w >> 29) & 7ULL),
                                          static_cast<uint32_t>((w >> 32) & 1ULL));
            const uint32_t pc = eval_pred(static_cast<uint32_t>((w >> 39) & 7ULL),
                                          static_cast<uint32_t>((w >> 42) & 1ULL));
            auto pred_comb_op = [](uint32_t c) -> uint16_t {
                return (c == 0U) ? 167U : (c == 1U) ? 166U : 165U; // AND / OR / XOR(NotEqual)
            };
            const uint32_t t1 = b.NewId();
            const uint32_t res = b.NewId();
            b.EmitBody(pred_comb_op(static_cast<uint32_t>((w >> 24) & 3ULL)), {t_bool, t1, pa, pb});
            b.EmitBody(pred_comb_op(static_cast<uint32_t>((w >> 45) & 3ULL)), {t_bool, res, t1, pc});
            if (pd1 < 7U) set_pred(pd1, res, w);
            if (pd2 < 7U) {
                const uint32_t inv = b.NewId();
                b.EmitBody(168, {t_bool, inv, res});
                set_pred(pd2, inv, w);
            }
        } else if ((op16 & 0xFFF8U) == 0x50d8U) { // VOTE
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t pin = static_cast<uint32_t>((w >> 39) & 7ULL);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1ULL);
            const uint32_t pd = static_cast<uint32_t>((w >> 45) & 7ULL);
            const uint32_t p = eval_pred(pin, pneg);
            const uint32_t ballot = b.NewId();
            b.EmitBody(169, {t_u32, ballot, p, get_u32_const(1U), c_u32_0});
            set_reg(dst, u2f(ballot), w);
            if (pd < 7U) set_pred(pd, p, w);
        } else if ((op16 & 0xFFF8U) == 0x5c30U) { // FLO
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t src_u = f2u(regs[(w >> 20) & 0xFFULL]);
            const bool is_signed = ((w >> 48) & 1ULL) != 0ULL;
            const uint32_t res = b.NewId();
            if (is_signed) {
                const uint32_t ival = b.NewId();
                b.EmitBody(124, {t_i32, ival, src_u});
                b.EmitBody(12, {t_i32, res, ext_glsl, 74U, ival}); // FindSMsb
            } else {
                b.EmitBody(12, {t_u32, res, ext_glsl, 73U, src_u}); // FindUMsb
            }
            set_reg(dst, u2f(res), w);
        } else if (is_fragment && (op8 == 0xd8U || op8 == 0xd0U)) { // TEXS (2D)
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t rb = static_cast<uint32_t>((w >> 20) & 0xFFULL);
            const uint32_t dst2 = static_cast<uint32_t>((w >> 28) & 0xFFULL);
            const uint32_t cb_word = static_cast<uint32_t>((w >> 36) & 0x1FFFULL);
            const uint32_t swz = static_cast<uint32_t>((w >> 50) & 7ULL);

            out.uses_texture = true;
            out.tex_cb_word = cb_word;

            const uint32_t smp_id = b.NewId();
            const uint32_t uv_id = b.NewId();
            const uint32_t texel_id = b.NewId();
            b.EmitBody(61, {t_sampled_img, smp_id, v_tex0});
            b.EmitBody(80, {t_vec2, uv_id, regs[ra], regs[rb]});
            b.EmitBody(87, {t_vec4, texel_id, smp_id, uv_id});

            static constexpr std::array<uint32_t, 5> rgba_masks{7U, 11U, 13U, 14U, 15U};
            static constexpr std::array<uint32_t, 8> rg_masks{1U, 2U, 4U, 8U, 3U, 9U, 10U, 12U};
            const bool split = (dst2 != 255U);
            const uint32_t mask = split ? rgba_masks[std::min(swz, 4U)] : rg_masks[swz & 7U];
            uint32_t out_slot = 0;
            for (uint32_t c = 0; c < 4U; c++) {
                if ((mask & (1U << c)) == 0U) continue;
                const uint32_t cid = b.NewId();
                b.EmitBody(81, {t_f32, cid, texel_id, c});
                uint32_t target = (out_slot < 2U) ? (dst + out_slot) : (dst2 + (out_slot - 2U));
                if (dst == 255U || (out_slot >= 2U && dst2 == 255U)) target = 255U;
                set_reg(target, cid, w);
                out_slot++;
            }
        } else if (is_fragment && (op8 == 0xc0U || (op16 & 0xFF80U) == 0xde80U)) { // TEX / TEX.B
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t mask = static_cast<uint32_t>((w >> 31) & 0xFULL);

            out.uses_texture = true;
            if (op8 == 0xc0U) {
                out.tex_cb_word = static_cast<uint32_t>((w >> 36) & 0x1FFFULL);
            } else {
                out.uses_tex_b = true;
                const uint32_t hreg = static_cast<uint32_t>((w >> 20) & 0xFFULL);
                if (reg_cb_bank[hreg] >= 0) {
                    out.tex_cb_bank = reg_cb_bank[hreg];
                    out.tex_cb_word = reg_cb_word[hreg];
                    out.tex_ldg_off = -1;
                } else if (reg_ldg_off[hreg] >= 0) {
                    out.tex_ldg_off = reg_ldg_off[hreg];
                    out.tex_cb_bank = -1;
                    out.tex_cb_word = 0U;
                } else {
                    out.tex_cb_word = 0U;
                }
            }

            const uint32_t smp_id = b.NewId();
            const uint32_t uv_id = b.NewId();
            const uint32_t texel_id = b.NewId();
            b.EmitBody(61, {t_sampled_img, smp_id, v_tex0});
            b.EmitBody(80, {t_vec2, uv_id, regs[ra], regs[std::min(ra + 1U, 255U)]});
            b.EmitBody(87, {t_vec4, texel_id, smp_id, uv_id});

            uint32_t out_slot = 0;
            for (uint32_t c = 0; c < 4U; c++) {
                if ((mask & (1U << c)) == 0U) continue;
                const uint32_t cid = b.NewId();
                b.EmitBody(81, {t_f32, cid, texel_id, c});
                set_reg(dst + out_slot, cid, w);
                out_slot++;
            }
        } else if (is_fragment && (op16 == 0xdf48U || op16 == 0xdf50U)) { // TXQ / TXQ.B (texture dimensions)
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t mask = static_cast<uint32_t>((w >> 31) & 0xFULL);

            if (!out.uses_texture) {
                out.uses_texture = true;
                if (op16 == 0xdf48U) {
                    out.tex_cb_word = static_cast<uint32_t>((w >> 36) & 0x1FFFULL);
                } else {
                    out.uses_tex_b = true;
                }
            }

            const uint32_t lod_reg = (op16 == 0xdf48U) ? ra : std::min(ra + 1U, 255U);
            const uint32_t lod_u32 = f2u(regs[lod_reg]);
            const uint32_t smp_id = b.NewId();
            const uint32_t img_id = b.NewId();
            const uint32_t sz_id = b.NewId();
            b.EmitBody(61, {t_sampled_img, smp_id, v_tex0});
            b.EmitBody(100, {t_img2d, img_id, smp_id}); // OpImage
            b.EmitBody(103, {t_uvec2, sz_id, img_id, lod_u32}); // OpImageQuerySizeLod

            uint32_t out_slot = 0;
            for (uint32_t c = 0; c < 4U; c++) {
                if ((mask & (1U << c)) == 0U) continue;
                uint32_t val_u32 = 0U;
                if (c < 2U) {
                    val_u32 = b.NewId();
                    b.EmitBody(81, {t_u32, val_u32, sz_id, c}); // OpCompositeExtract
                } else {
                    val_u32 = get_u32_const(1U);
                }
                set_reg(dst + out_slot, u2f(val_u32), w);
                out_slot++;
            }
        } else if (is_fragment && (op8 & 0xFCU) == 0xc8U) { // TLD4 (texture gather)
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ra = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t mask = static_cast<uint32_t>((w >> 31) & 0xFULL);
            const uint32_t comp = static_cast<uint32_t>((w >> 56) & 3ULL);

            out.uses_texture = true;
            out.tex_cb_word = static_cast<uint32_t>((w >> 36) & 0x1FFFULL);

            const uint32_t smp_id = b.NewId();
            const uint32_t uv_id = b.NewId();
            const uint32_t texel_id = b.NewId();
            b.EmitBody(61, {t_sampled_img, smp_id, v_tex0});
            b.EmitBody(80, {t_vec2, uv_id, regs[ra], regs[std::min(ra + 1U, 255U)]});
            b.EmitBody(96, {t_vec4, texel_id, smp_id, uv_id, get_u32_const(comp)}); // OpImageGather

            uint32_t out_slot = 0;
            for (uint32_t c = 0; c < 4U; c++) {
                if ((mask & (1U << c)) == 0U) continue;
                const uint32_t cid = b.NewId();
                b.EmitBody(81, {t_f32, cid, texel_id, c});
                set_reg(dst + out_slot, cid, w);
                out_slot++;
            }
        } else if ((op16 & 0xFFF8U) == 0xef90U) { // LDC
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t idx_reg = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const uint32_t byte_off = static_cast<uint32_t>((w >> 20) & 0xFFFFULL);
            const uint32_t bank = static_cast<uint32_t>((w >> 36) & 0x1FULL);
            const uint32_t width = static_cast<uint32_t>((w >> 48) & 7ULL);
            if (idx_reg != 255U) {
                out.ldc_idx_count++;
                uint32_t byte_addr = f2u(regs[idx_reg]);
                if (byte_off != 0U) {
                    const uint32_t add_id = b.NewId();
                    b.EmitBody(128, {t_u32, add_id, byte_addr, get_u32_const(byte_off)});
                    byte_addr = add_id;
                }
                const uint32_t word_u32 = b.NewId();
                b.EmitBody(194, {t_u32, word_u32, byte_addr, get_u32_const(2U)}); // >> 2
                if (width == 5U) {
                    set_reg(dst, load_cbuf_dyn_word(bank, word_u32), w);
                    if (dst + 1U < 255U) {
                        const uint32_t w1 = b.NewId();
                        b.EmitBody(128, {t_u32, w1, word_u32, get_u32_const(1U)});
                        set_reg(dst + 1U, load_cbuf_dyn_word(bank, w1), w);
                    }
                } else if (width == 4U) {
                    set_reg(dst, load_cbuf_dyn_word(bank, word_u32), w);
                } else {
                    const uint32_t uword = f2u(load_cbuf_dyn_word(bank, word_u32));
                    const uint32_t byte_lane = b.NewId();
                    const uint32_t bit_off = b.NewId();
                    b.EmitBody(199, {t_u32, byte_lane, byte_addr, get_u32_const(3U)});
                    b.EmitBody(196, {t_u32, bit_off, byte_lane, get_u32_const(3U)});
                    const uint32_t bit_cnt = get_u32_const((width < 2U) ? 8U : 16U);
                    const bool is_signed = (width == 1U || width == 3U);
                    const uint32_t ext_id = b.NewId();
                    if (is_signed) {
                        const uint32_t iword = b.NewId();
                        b.EmitBody(124, {t_i32, iword, uword});
                        b.EmitBody(202, {t_i32, ext_id, iword, bit_off, bit_cnt}); // OpBitFieldSExtract
                    } else {
                        b.EmitBody(203, {t_u32, ext_id, uword, bit_off, bit_cnt}); // OpBitFieldUExtract
                    }
                    set_reg(dst, u2f(ext_id), w);
                }
            } else if (width == 5U) {
                set_reg(dst, read_cbuf(bank, byte_off >> 2), w);
                if (dst < 255U) {
                    reg_cb_bank[dst] = static_cast<int32_t>(bank);
                    reg_cb_word[dst] = byte_off >> 2;
                }
                if (dst + 1U < 255U) {
                    set_reg(dst + 1U, read_cbuf(bank, (byte_off >> 2) + 1U), w);
                    reg_cb_bank[dst + 1U] = static_cast<int32_t>(bank);
                    reg_cb_word[dst + 1U] = (byte_off >> 2) + 1U;
                }
                if (bank == 0U && dst < 255U) {
                    reg_cb0_ptr_off[dst] = static_cast<int32_t>(byte_off);
                    const int32_t slot = alloc_ldg_slot(static_cast<int32_t>(byte_off));
                    if (slot >= 0) {
                        reg_ldg_slot[dst] = slot;
                        reg_ldg_base_lo[dst] = f2u(regs[dst]);
                    }
                }
            } else if (width == 4U) {
                set_reg(dst, read_cbuf(bank, byte_off >> 2), w);
                if (dst < 255U) {
                    reg_cb_bank[dst] = static_cast<int32_t>(bank);
                    reg_cb_word[dst] = byte_off >> 2;
                }
            } else {
                const uint32_t uword = f2u(read_cbuf(bank, byte_off >> 2));
                const uint32_t bit_off = get_u32_const((byte_off & 3U) * 8U);
                const uint32_t bit_cnt = get_u32_const((width < 2U) ? 8U : 16U);
                const bool is_signed = (width == 1U || width == 3U);
                const uint32_t ext_id = b.NewId();
                if (is_signed) {
                    const uint32_t iword = b.NewId();
                    b.EmitBody(124, {t_i32, iword, uword});
                    b.EmitBody(202, {t_i32, ext_id, iword, bit_off, bit_cnt}); // OpBitFieldSExtract
                } else {
                    b.EmitBody(203, {t_u32, ext_id, uword, bit_off, bit_cnt}); // OpBitFieldUExtract
                }
                set_reg(dst, u2f(ext_id), w);
            }
        } else if ((op16 & 0xFFF8U) == 0x5be0U) { // LOP3.LUT
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ua = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t ub = f2u(regs[(w >> 20) & 0xFFULL]);
            const uint32_t uc = f2u(regs[(w >> 39) & 0xFFULL]);
            const uint32_t lut = static_cast<uint32_t>((w >> 28) & 0xFFULL);
            const uint32_t pt = static_cast<uint32_t>((w >> 48) & 7ULL);
            const uint32_t res_u = emit_lop3(ua, ub, uc, lut);
            set_reg(dst, u2f(res_u), w);
            if (pt < 7U) {
                const uint32_t nz = b.NewId();
                b.EmitBody(171, {t_bool, nz, res_u, c_u32_0}); // OpINotEqual
                set_pred(pt, nz, w);
            }
        } else if ((op16 & 0xFFF0U) == 0x5b60U || (op16 & 0xFFF0U) == 0x4b60U || (op16 & 0xFEF0U) == 0x3660U) { // ISETP
            const uint32_t pd2 = static_cast<uint32_t>(w & 7ULL);
            const uint32_t pd1 = static_cast<uint32_t>((w >> 3) & 7ULL);
            const uint32_t ra = f2u(regs[(w >> 8) & 0xFFULL]);
            uint32_t rb = 0;
            if ((op16 & 0xF000U) == 0x5000U) rb = f2u(regs[(w >> 20) & 0xFFULL]);
            else if ((op16 & 0xF000U) == 0x4000U) rb = f2u(read_cbuf((w >> 34) & 0x1FU, (w >> 20) & 0x3FFFULL));
            else rb = f2u(decode_imm20_s56(w));
            const uint32_t pin = static_cast<uint32_t>((w >> 39) & 7ULL);
            const uint32_t pneg = static_cast<uint32_t>((w >> 42) & 1ULL);
            const uint32_t combine = static_cast<uint32_t>((w >> 45) & 3ULL);
            const bool is_signed = ((w >> 48) & 1ULL) != 0ULL;
            const uint32_t cmp = static_cast<uint32_t>((w >> 49) & 7ULL);
            uint32_t lhs = ra;
            uint32_t rhs = rb;
            uint32_t cmp_t = t_u32;
            if (is_signed && cmp != 2U && cmp != 5U) {
                const uint32_t ia = b.NewId();
                const uint32_t ib = b.NewId();
                b.EmitBody(124, {t_i32, ia, ra});
                b.EmitBody(124, {t_i32, ib, rb});
                lhs = ia;
                rhs = ib;
                cmp_t = t_i32;
            }
            (void)cmp_t;
            uint16_t spv_cmp = 170U; // OpIEqual
            bool fixed = false;
            bool want_val = true;
            switch (cmp) {
            case 0U: fixed = true; want_val = false; break;
            case 1U: spv_cmp = is_signed ? 177U : 176U; break; // LT
            case 2U: spv_cmp = 170U; break;                     // EQ
            case 3U: spv_cmp = is_signed ? 179U : 178U; break; // LE
            case 4U: spv_cmp = is_signed ? 173U : 172U; break; // GT
            case 5U: spv_cmp = 171U; break;                     // NE
            case 6U: spv_cmp = is_signed ? 175U : 174U; break; // GE
            default: fixed = true; want_val = true; break;
            }
            const uint32_t res_b = fixed ? (want_val ? c_bool_true : c_bool_false) : b.NewId();
            if (!fixed) {
                b.EmitBody(spv_cmp, {t_bool, res_b, lhs, rhs});
            }
            auto apply_combine = [&](uint32_t bval) -> uint32_t {
                if (pin == 7U && pneg == 0U && combine == 0U) return bval;
                const uint32_t in_p = eval_pred(pin, pneg);
                const uint16_t comb_op = (combine == 0U) ? 167U : (combine == 1U) ? 166U : 165U;
                const uint32_t cid = b.NewId();
                b.EmitBody(comb_op, {t_bool, cid, bval, in_p});
                return cid;
            };
            if (pd1 < 7U) set_pred(pd1, apply_combine(res_b), w);
            if (pd2 < 7U) {
                const uint32_t inv = b.NewId();
                b.EmitBody(168, {t_bool, inv, res_b});
                set_pred(pd2, apply_combine(inv), w);
            }
        } else if ((op16 & 0xFFF8U) == 0xeed0U) { // LDG (multi-slot dynamic offset SSBO)
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t addr_reg = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            const int32_t off24 = static_cast<int32_t>(static_cast<uint32_t>((w >> 20) & 0xFFFFFFULL) << 8) >> 8;
            const uint32_t size = static_cast<uint32_t>((w >> 48) & 7ULL);
            const int32_t slot = reg_ldg_slot[addr_reg];
            const uint32_t base_lo = reg_ldg_base_lo[addr_reg];
            const uint32_t count = (size == 6U) ? 4U : (size == 5U) ? 2U : 1U;
            if (off24 >= 0) {
                const uint32_t end_off = static_cast<uint32_t>(off24) + count * 4U;
                if (end_off > out.ldg_max_off) out.ldg_max_off = end_off;
            }
            if (slot >= 0 && base_lo != 0U) {
                const uint32_t dyn_off = b.NewId();
                b.EmitBody(130, {t_u32, dyn_off, f2u(regs[addr_reg]), base_lo}); // OpISub
                uint32_t total_off = dyn_off;
                if (off24 != 0) {
                    const uint32_t add_off = b.NewId();
                    b.EmitBody(128, {t_u32, add_off, dyn_off,
                                     get_u32_const(static_cast<uint32_t>(off24))}); // OpIAdd
                    total_off = add_off;
                }
                const uint32_t base_word = b.NewId();
                b.EmitBody(194, {t_u32, base_word, total_off, get_u32_const(2U)}); // >> 2
                for (uint32_t c = 0; c < count; c++) {
                    uint32_t word_idx = base_word;
                    if (c > 0U) {
                        word_idx = b.NewId();
                        b.EmitBody(128, {t_u32, word_idx, base_word, get_u32_const(c)});
                    }
                    const uint32_t uword = read_ldg_u32(static_cast<uint32_t>(slot), word_idx);
                    uint32_t v = 0;
                    if (size >= 4U) {
                        v = u2f(uword);
                    } else {
                        const uint32_t byte_lane = b.NewId();
                        const uint32_t bit_off = b.NewId();
                        b.EmitBody(199, {t_u32, byte_lane, total_off, get_u32_const(3U)});
                        b.EmitBody(196, {t_u32, bit_off, byte_lane, get_u32_const(3U)});
                        const uint32_t bit_cnt = get_u32_const((size < 2U) ? 8U : 16U);
                        const bool is_signed = (size == 1U || size == 3U);
                        const uint32_t ext_id = b.NewId();
                        if (is_signed) {
                            const uint32_t iword = b.NewId();
                            b.EmitBody(124, {t_i32, iword, uword});
                            b.EmitBody(202, {t_i32, ext_id, iword, bit_off, bit_cnt});
                        } else {
                            b.EmitBody(203, {t_u32, ext_id, uword, bit_off, bit_cnt});
                        }
                        v = u2f(ext_id);
                    }
                    set_reg(dst + c, v, w);
                    if (slot == 0 && off24 >= 0 && size >= 4U && dst + c < 255U) {
                        reg_ldg_off[dst + c] = off24 + static_cast<int32_t>(c * 4U);
                    }
                }
            } else {
                out.ldg_multi_ptr++;
                for (uint32_t c = 0; c < count; c++) {
                    uint32_t v = c_f32_0;
                    if (off24 >= 0) {
                        const uint32_t boff = static_cast<uint32_t>(off24);
                        const uint32_t uword = read_ldg_u32(0U, get_u32_const((boff >> 2) + c));
                        if (size >= 4U) {
                            v = u2f(uword);
                        } else {
                            const uint32_t u0 = read_ldg_u32(0U, get_u32_const(boff >> 2));
                            const uint32_t bit_off = get_u32_const((boff & 3U) * 8U);
                            const uint32_t bit_cnt = get_u32_const((size < 2U) ? 8U : 16U);
                            const bool is_signed = (size == 1U || size == 3U);
                            const uint32_t ext_id = b.NewId();
                            if (is_signed) {
                                const uint32_t iword = b.NewId();
                                b.EmitBody(124, {t_i32, iword, u0});
                                b.EmitBody(202, {t_i32, ext_id, iword, bit_off, bit_cnt});
                            } else {
                                b.EmitBody(203, {t_u32, ext_id, u0, bit_off, bit_cnt});
                            }
                            v = u2f(ext_id);
                        }
                    }
                    set_reg(dst + c, v, w);
                    if (off24 >= 0 && size >= 4U && dst + c < 255U) {
                        reg_ldg_off[dst + c] = off24 + static_cast<int32_t>(c * 4U);
                    }
                }
            }
        } else if (op16 == 0xe330U) { // KIL (fragment discard)
            if (is_fragment) {
                const uint32_t cond = eval_exec_cond(w);
                const uint32_t kcond = (cond == 0U) ? c_bool_true : cond;
                const uint32_t lbl_kill = b.NewId();
                const uint32_t lbl_cont = b.NewId();
                b.EmitBody(247, {lbl_cont, 0U}); // OpSelectionMerge
                b.EmitBody(250, {kcond, lbl_kill, lbl_cont}); // OpBranchConditional
                b.EmitBody(248, {lbl_kill}); // OpLabel
                b.EmitBody(252, {}); // OpKill
                b.EmitBody(248, {lbl_cont}); // OpLabel
            }
        } else if ((op16 & 0xFFF0U) == 0xe250U) { // BRX
            const int32_t rel = static_cast<int32_t>(static_cast<uint32_t>((w >> 20) & 0xFFFFFFULL) << 8) >> 8;
            const uint32_t base_addr = static_cast<uint32_t>(
                static_cast<int64_t>(maxwell_addr_of(idx)) + 8 + rel);
            const uint32_t ra = static_cast<uint32_t>((w >> 8) & 0xFFULL);
            uint32_t target_addr = f2u(regs[ra]);
            if (base_addr != 0U) {
                const uint32_t sum = b.NewId();
                b.EmitBody(128, {t_u32, sum, target_addr, get_u32_const(base_addr)});
                target_addr = sum;
            }
            size_t merge_idx = 0;
            bool found_merge = false;
            for (size_t j = idx + 1; j < insns.size(); ++j) {
                const uint64_t wj = insns[j];
                if (((wj >> 48) & 0xFFFFULL) == 0xe240ULL && ((wj >> 16) & 0xFULL) == 7ULL) {
                    const int32_t rj = static_cast<int32_t>(static_cast<uint32_t>((wj >> 20) & 0xFFFFFFULL) << 8) >> 8;
                    const int64_t taddr = static_cast<int64_t>(maxwell_addr_of(j)) + 8 + rj;
                    for (size_t k = j + 1; k <= insns.size(); ++k) {
                        if (static_cast<int64_t>(maxwell_addr_of(k)) == taddr) {
                            merge_idx = k;
                            found_merge = true;
                            break;
                        }
                    }
                    if (found_merge) break;
                }
            }
            if (found_merge && merge_idx > idx + 1U) {
                std::vector<std::pair<size_t, size_t>> cases;
                size_t cs = idx + 1U;
                for (size_t j = idx + 1U; j < merge_idx; ++j) {
                    const uint64_t wj = insns[j];
                    if (((wj >> 48) & 0xFFFFULL) == 0xe240ULL && ((wj >> 16) & 0xFULL) == 7ULL) {
                        const int32_t rj = static_cast<int32_t>(static_cast<uint32_t>((wj >> 20) & 0xFFFFFFULL) << 8) >> 8;
                        if (static_cast<int64_t>(maxwell_addr_of(j)) + 8 + rj ==
                            static_cast<int64_t>(maxwell_addr_of(merge_idx))) {
                            skip_switch_end_bras.insert(j);
                            cases.emplace_back(cs, j + 1U);
                            cs = j + 1U;
                        }
                    }
                }
                if (cs < merge_idx) {
                    cases.emplace_back(cs, merge_idx);
                }
                const uint32_t outer_cond = eval_exec_cond(w);
                for (const auto& [case_start, case_end] : cases) {
                    uint32_t eq = 0U;
                    if (!source_insn_offsets.empty()) {
                        for (size_t ai = 0; ai < source_insn_offsets.size(); ++ai) {
                            if (source_insn_offsets[ai] == case_start) {
                                const uint32_t cmp_id = b.NewId();
                                b.EmitBody(170, {t_bool, cmp_id, target_addr,
                                                 get_u32_const(static_cast<uint32_t>(ai * 16ULL))});
                                if (eq == 0U) {
                                    eq = cmp_id;
                                } else {
                                    const uint32_t or_id = b.NewId();
                                    b.EmitBody(166, {t_bool, or_id, eq, cmp_id});
                                    eq = or_id;
                                }
                            }
                        }
                        if (eq == 0U) eq = c_bool_false;
                    } else {
                        eq = b.NewId();
                        b.EmitBody(170, {t_bool, eq, target_addr,
                                         get_u32_const(maxwell_addr_of(case_start))});
                    }
                    uint32_t cond = eq;
                    if (outer_cond != 0U) {
                        cond = b.NewId();
                        b.EmitBody(167, {t_bool, cond, outer_cond, eq});
                    }
                    pending_switch_cases.push_back({case_start, case_end, cond});
                }
            } else {
                if (std::find(unknown_insns.begin(), unknown_insns.end(), w) == unknown_insns.end()) {
                    unknown_insns.push_back(w);
                }
            }
        } else if (op16 == 0xe240U) { // BRA
            if (skip_switch_end_bras.contains(idx)) {
                continue;
            }
            const int32_t rel = static_cast<int32_t>(static_cast<uint32_t>((w >> 20) & 0xFFFFFFULL) << 8) >> 8;
            const int64_t target_addr = static_cast<int64_t>(maxwell_addr_of(idx)) + 8 + rel;
            size_t target_idx = idx;
            bool found_fwd = false;
            for (size_t j = idx + 1; j <= insns.size(); ++j) {
                if (static_cast<int64_t>(maxwell_addr_of(j)) == target_addr) {
                    target_idx = j;
                    found_fwd = true;
                    break;
                }
            }
            if (found_fwd) {
                const uint32_t bcond = eval_exec_cond(w);
                if (bcond == 0U) {
                    active_guards.emplace_back(target_idx, c_bool_false);
                } else {
                    const uint32_t keep = b.NewId();
                    b.EmitBody(168, {t_bool, keep, bcond});
                    active_guards.emplace_back(target_idx, keep);
                }
            } else if (target_addr == static_cast<int64_t>(maxwell_addr_of(idx))) {
                saw_exit = true;
                const uint32_t econd = eval_exec_cond(w);
                if (econd == 0U) {
                    break;
                }
                const uint32_t keep = b.NewId();
                b.EmitBody(168, {t_bool, keep, econd});
                active_guards.emplace_back(insns.size(), keep);
            } else {
                if (std::find(unknown_insns.begin(), unknown_insns.end(), w) == unknown_insns.end()) {
                    unknown_insns.push_back(w);
                }
            }
        } else if (op8 == 0x04U) { // LOP32I
            const uint32_t dst = static_cast<uint32_t>(w & 0xFFULL);
            const uint32_t ua = f2u(regs[(w >> 8) & 0xFFULL]);
            const uint32_t imm = static_cast<uint32_t>((w >> 20) & 0xFFFFFFFFULL);
            const uint32_t ub = get_u32_const(imm);
            const uint32_t lop_op = static_cast<uint32_t>((w >> 53) & 3ULL);
            uint32_t res = ub;
            if (lop_op != 3U) {
                const uint16_t spv_op = (lop_op == 0U) ? 199U : (lop_op == 1U) ? 197U : 198U; // AND / OR / XOR
                res = b.NewId();
                b.EmitBody(spv_op, {t_u32, res, ua, ub});
            }
            set_reg(dst, u2f(res), w);
        } else if (op16 == 0xef98U) { // MEMBAR
            continue;
        } else if (op16 == 0x50b0U) { // NOP
            continue;
        } else if (op16 == 0xe300U) { // EXIT
            saw_exit = true;
            const uint32_t econd = eval_exec_cond(w);
            if (econd == 0U) {
                break;
            }
            const uint32_t keep = b.NewId();
            b.EmitBody(168, {t_bool, keep, econd});
            active_guards.emplace_back(insns.size(), keep);
        } else {
            if (std::find(unknown_insns.begin(), unknown_insns.end(), w) == unknown_insns.end()) {
                unknown_insns.push_back(w);
            }
        }
    }

    if (!unknown_insns.empty()) {
        if (out_err) {
            std::string msg = "unsupported maxwell insn";
            const size_t limit = std::min<size_t>(unknown_insns.size(), 8U);
            for (size_t i = 0; i < limit; i++) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), " 0x%016llx",
                              static_cast<unsigned long long>(unknown_insns[i]));
                msg += buf;
            }
            if (unknown_insns.size() > limit) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), " (+%zu more)", unknown_insns.size() - limit);
                msg += buf;
            }
            *out_err = msg;
        }
        return {};
    }

    if (!saw_exit) {
        if (out_err) *out_err = "missing EXIT in maxwell shader";
        return {};
    }

    if (is_fragment) {
        const uint32_t out_vec = b.NewId();
        b.EmitBody(80, {t_vec4, out_vec, regs[0], regs[1], regs[2], regs[3]});
        b.EmitBody(62, {v_out0, out_vec});
    } else {
        const uint32_t pos_vec = b.NewId();
        const uint32_t c_f32_half = get_f32_const(std::bit_cast<uint32_t>(0.5f));
        const uint32_t z_half = b.NewId();
        const uint32_t w_half = b.NewId();
        const uint32_t z_vk = b.NewId();
        b.EmitBody(133, {t_f32, z_half, out_pos[2], c_f32_half}); // 0.5 * z
        b.EmitBody(133, {t_f32, w_half, out_pos[3], c_f32_half}); // 0.5 * w
        b.EmitBody(129, {t_f32, z_vk, z_half, w_half});           // 0.5*z + 0.5*w
        b.EmitBody(80, {t_vec4, pos_vec, out_pos[0], out_pos[1], z_vk, out_pos[3]});
        b.EmitBody(62, {v_out0, pos_vec});
        for (uint32_t i = 0; i < kMaxVaryings; i++) {
            const uint32_t var_vec = b.NewId();
            b.EmitBody(80, {t_vec4, var_vec, out_var[i][0], out_var[i][1], out_var[i][2], out_var[i][3]});
            b.EmitBody(62, {v_vert_out[i], var_vec});
        }
    }

    b.EmitBody(253, {}); // OpReturn
    b.EmitBody(56, {});  // OpFunctionEnd
    out.words = b.Finish();
    return out;
}

inline std::vector<uint32_t> CompileMaxwellToSpirv(std::span<const uint64_t> insns,
                                                   bool is_fragment,
                                                   std::string* out_err = nullptr) {
    return CompileMaxwellToSpirvEx(insns, is_fragment, out_err).words;
}

} // namespace nx2::spv
