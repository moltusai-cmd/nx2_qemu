// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <bit>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace nx2::spv {

class Builder {
public:
    uint32_t NewId() { return next_id_++; }

    void Emit(uint16_t opcode, std::initializer_list<uint32_t> words) {
        const uint32_t wc = static_cast<uint32_t>(1 + words.size());
        code_.push_back((wc << 16) | opcode);
        for (uint32_t w : words) {
            code_.push_back(w);
        }
    }

    void EmitEntryPoint(uint32_t exec_model, uint32_t fn_id, const char* name,
                        std::initializer_list<uint32_t> ifaces) {
        std::vector<uint32_t> words;
        words.push_back(exec_model);
        words.push_back(fn_id);
        PushStr(words, name);
        for (uint32_t id : ifaces) {
            words.push_back(id);
        }
        const uint32_t wc = static_cast<uint32_t>(1 + words.size());
        code_.push_back((wc << 16) | 15U); // OpEntryPoint
        code_.insert(code_.end(), words.begin(), words.end());
    }

    std::vector<uint32_t> Finish() {
        std::vector<uint32_t> out;
        out.reserve(5 + code_.size());
        out.push_back(0x07230203U); // SPIR-V magic
        out.push_back(0x00010000U); // SPIR-V 1.0
        out.push_back(0U);          // generator
        out.push_back(next_id_);    // bound
        out.push_back(0U);          // schema
        out.insert(out.end(), code_.begin(), code_.end());
        return out;
    }

private:
    static void PushStr(std::vector<uint32_t>& words, const char* s) {
        uint32_t cur = 0;
        uint32_t shift = 0;
        for (const char* p = s;; ++p) {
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

    uint32_t next_id_ = 1;
    std::vector<uint32_t> code_;
};

inline std::vector<uint32_t> BuildVertexSpirv() {
    Builder b;
    // Types & IDs
    const uint32_t t_void = b.NewId();
    const uint32_t t_fn = b.NewId();
    const uint32_t t_bool = b.NewId();
    const uint32_t t_i32 = b.NewId();
    const uint32_t t_f32 = b.NewId();
    const uint32_t t_vec4 = b.NewId();
    const uint32_t t_pc_struct = b.NewId();
    const uint32_t t_ptr_in_i32 = b.NewId();
    const uint32_t t_ptr_out_vec4 = b.NewId();
    const uint32_t t_ptr_pc_struct = b.NewId();
    const uint32_t t_ptr_pc_vec4 = b.NewId();

    const uint32_t c_i32_0 = b.NewId();
    const uint32_t c_i32_1 = b.NewId();
    const uint32_t c_f32_0 = b.NewId();
    const uint32_t c_f32_half = b.NewId();
    const uint32_t c_f32_1 = b.NewId();

    const uint32_t v_vidx = b.NewId();
    const uint32_t v_pos = b.NewId();
    const uint32_t v_col = b.NewId();
    const uint32_t v_pc = b.NewId();

    const uint32_t fn_main = b.NewId();
    const uint32_t lbl_entry = b.NewId();

    // Section 1: Capabilities
    b.Emit(17, {1}); // OpCapability Shader
    // Section 4: Memory Model
    b.Emit(14, {0, 1}); // OpMemoryModel Logical GLSL450
    // Section 5: EntryPoint (Vertex=0)
    b.EmitEntryPoint(0, fn_main, "main", {v_vidx, v_pos, v_col});

    // Section 8: Annotations
    b.Emit(71, {v_vidx, 11, 42}); // OpDecorate BuiltIn VertexIndex
    b.Emit(71, {v_pos, 11, 0});   // OpDecorate BuiltIn Position
    b.Emit(71, {v_col, 30, 0});   // OpDecorate Location 0
    b.Emit(71, {t_pc_struct, 2}); // OpDecorate Block
    b.Emit(72, {t_pc_struct, 0, 35, 0});  // OpMemberDecorate Offset 0
    b.Emit(72, {t_pc_struct, 1, 35, 16}); // OpMemberDecorate Offset 16

    // Section 9: Types, Constants, Variables
    b.Emit(19, {t_void});
    b.Emit(33, {t_fn, t_void});
    b.Emit(20, {t_bool});
    b.Emit(21, {t_i32, 32, 1});
    b.Emit(22, {t_f32, 32});
    b.Emit(23, {t_vec4, t_f32, 4});
    b.Emit(30, {t_pc_struct, t_vec4, t_vec4});
    b.Emit(32, {t_ptr_in_i32, 1, t_i32});
    b.Emit(32, {t_ptr_out_vec4, 3, t_vec4});
    b.Emit(32, {t_ptr_pc_struct, 9, t_pc_struct});
    b.Emit(32, {t_ptr_pc_vec4, 9, t_vec4});

    b.Emit(43, {t_i32, c_i32_0, 0U});
    b.Emit(43, {t_i32, c_i32_1, 1U});
    b.Emit(43, {t_f32, c_f32_0, std::bit_cast<uint32_t>(0.0f)});
    b.Emit(43, {t_f32, c_f32_half, std::bit_cast<uint32_t>(0.5f)});
    b.Emit(43, {t_f32, c_f32_1, std::bit_cast<uint32_t>(1.0f)});

    b.Emit(59, {t_ptr_in_i32, v_vidx, 1});
    b.Emit(59, {t_ptr_out_vec4, v_pos, 3});
    b.Emit(59, {t_ptr_out_vec4, v_col, 3});
    b.Emit(59, {t_ptr_pc_struct, v_pc, 9});

    // Section 10: Function
    b.Emit(54, {t_void, fn_main, 0, t_fn});
    b.Emit(248, {lbl_entry});

    const uint32_t vidx = b.NewId();
    const uint32_t p_rect = b.NewId();
    const uint32_t p_col = b.NewId();
    const uint32_t rect = b.NewId();
    const uint32_t col = b.NewId();
    const uint32_t x0 = b.NewId();
    const uint32_t y0 = b.NewId();
    const uint32_t x1 = b.NewId();
    const uint32_t y1 = b.NewId();
    const uint32_t x_sum = b.NewId();
    const uint32_t cx = b.NewId();
    const uint32_t is_0 = b.NewId();
    const uint32_t is_1 = b.NewId();
    const uint32_t px_12 = b.NewId();
    const uint32_t px = b.NewId();
    const uint32_t py = b.NewId();
    const uint32_t pos = b.NewId();

    b.Emit(61, {t_i32, vidx, v_vidx});
    b.Emit(65, {t_ptr_pc_vec4, p_rect, v_pc, c_i32_0});
    b.Emit(65, {t_ptr_pc_vec4, p_col, v_pc, c_i32_1});
    b.Emit(61, {t_vec4, rect, p_rect});
    b.Emit(61, {t_vec4, col, p_col});

    b.Emit(81, {t_f32, x0, rect, 0});
    b.Emit(81, {t_f32, y0, rect, 1});
    b.Emit(81, {t_f32, x1, rect, 2});
    b.Emit(81, {t_f32, y1, rect, 3});

    b.Emit(129, {t_f32, x_sum, x0, x1});
    b.Emit(133, {t_f32, cx, x_sum, c_f32_half});

    b.Emit(170, {t_bool, is_0, vidx, c_i32_0});
    b.Emit(170, {t_bool, is_1, vidx, c_i32_1});
    b.Emit(169, {t_f32, px_12, is_1, x1, x0});
    b.Emit(169, {t_f32, px, is_0, cx, px_12});
    b.Emit(169, {t_f32, py, is_0, y0, y1});

    b.Emit(80, {t_vec4, pos, px, py, c_f32_0, c_f32_1});
    b.Emit(62, {v_pos, pos});
    b.Emit(62, {v_col, col});
    b.Emit(253, {}); // OpReturn
    b.Emit(56, {});  // OpFunctionEnd
    return b.Finish();
}

inline std::vector<uint32_t> BuildFragmentSpirv() {
    Builder b;
    const uint32_t t_void = b.NewId();
    const uint32_t t_fn = b.NewId();
    const uint32_t t_f32 = b.NewId();
    const uint32_t t_vec4 = b.NewId();
    const uint32_t t_ptr_in_vec4 = b.NewId();
    const uint32_t t_ptr_out_vec4 = b.NewId();
    const uint32_t v_in_col = b.NewId();
    const uint32_t v_out_col = b.NewId();
    const uint32_t fn_main = b.NewId();
    const uint32_t lbl_entry = b.NewId();

    b.Emit(17, {1});                            // OpCapability Shader
    b.Emit(14, {0, 1});                         // OpMemoryModel Logical GLSL450
    b.EmitEntryPoint(4, fn_main, "main", {v_in_col, v_out_col}); // Fragment=4
    b.Emit(16, {fn_main, 7});                   // OpExecutionMode OriginUpperLeft

    b.Emit(71, {v_in_col, 30, 0});  // Location 0
    b.Emit(71, {v_out_col, 30, 0}); // Location 0

    b.Emit(19, {t_void});
    b.Emit(33, {t_fn, t_void});
    b.Emit(22, {t_f32, 32});
    b.Emit(23, {t_vec4, t_f32, 4});
    b.Emit(32, {t_ptr_in_vec4, 1, t_vec4});
    b.Emit(32, {t_ptr_out_vec4, 3, t_vec4});

    b.Emit(59, {t_ptr_in_vec4, v_in_col, 1});
    b.Emit(59, {t_ptr_out_vec4, v_out_col, 3});

    b.Emit(54, {t_void, fn_main, 0, t_fn});
    b.Emit(248, {lbl_entry});
    const uint32_t col = b.NewId();
    b.Emit(61, {t_vec4, col, v_in_col});
    b.Emit(62, {v_out_col, col});
    b.Emit(253, {});
    b.Emit(56, {});
    return b.Finish();
}

} // namespace nx2::spv
