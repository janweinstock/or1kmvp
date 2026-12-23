/******************************************************************************
 *                                                                            *
 * Copyright 2026 Jan Henrik Weinstock                                        *
 *                                                                            *
 * Licensed under the Apache License, Version 2.0 (the "License");            *
 * you may not use this file except in compliance with the License.           *
 * You may obtain a copy of the License at                                    *
 *                                                                            *
 *     http://www.apache.org/licenses/LICENSE-2.0                             *
 *                                                                            *
 * Unless required by applicable law or agreed to in writing, software        *
 * distributed under the License is distributed on an "AS IS" BASIS,          *
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.   *
 * See the License for the specific language governing permissions and        *
 * limitations under the License.                                             *
 *                                                                            *
 ******************************************************************************/

#ifndef OR1KMVP_STACKTRACE_H
#define OR1KMVP_STACKTRACE_H

#include "or1kmvp/common.h"

namespace or1kmvp {

// The stack is unwound by looking at what the prologue of each function did
// to the stack pointer and where it stored the link register. This neither
// needs frame pointers nor debug information, just function symbols.

enum : vcml::u32 {
    REG_SP = 1,
    REG_FP = 2,
    REG_LR = 9,
};

constexpr vcml::u32 insn_opcode(vcml::u32 insn) {
    return insn >> 26;
}

constexpr vcml::u32 insn_rd(vcml::u32 insn) {
    return (insn >> 21) & 0x1f;
}

constexpr vcml::u32 insn_ra(vcml::u32 insn) {
    return (insn >> 16) & 0x1f;
}

constexpr vcml::u32 insn_rb(vcml::u32 insn) {
    return (insn >> 11) & 0x1f;
}

constexpr vcml::i64 insn_imm(vcml::u32 insn) {
    return (vcml::i16)(insn & 0xffff);
}

constexpr vcml::i64 insn_store_offset(vcml::u32 insn) {
    return (vcml::i16)(((insn >> 10) & 0xf800) | (insn & 0x07ff));
}

// l.addi r1, r1, <imm>
constexpr bool insn_is_addi_sp(vcml::u32 insn) {
    return insn_opcode(insn) == 0x27 && insn_rd(insn) == REG_SP &&
           insn_ra(insn) == REG_SP;
}

// l.sw <imm>(r1), r9
constexpr bool insn_is_store_lr(vcml::u32 insn) {
    return insn_opcode(insn) == 0x35 && insn_ra(insn) == REG_SP &&
           insn_rb(insn) == REG_LR;
}

// l.jr r9
constexpr bool insn_is_return(vcml::u32 insn) {
    return insn_opcode(insn) == 0x11 && insn_rb(insn) == REG_LR;
}

// l.j and l.jr: execution does not continue behind their delay slot
constexpr bool insn_is_jump(vcml::u32 insn) {
    return insn_opcode(insn) == 0x00 || insn_opcode(insn) == 0x11;
}

// instructions that hold a destination register in bits 25..21
constexpr bool insn_has_rd(vcml::u32 insn) {
    switch (insn_opcode(insn)) {
    case 0x06: // l.movhi, l.macrc
    case 0x1a: // l.lf
    case 0x1b: // l.lwa
    case 0x20: // l.ld
    case 0x21: // l.lwz
    case 0x22: // l.lws
    case 0x23: // l.lbz
    case 0x24: // l.lbs
    case 0x25: // l.lhz
    case 0x26: // l.lhs
    case 0x27: // l.addi
    case 0x28: // l.addic
    case 0x29: // l.andi
    case 0x2a: // l.ori
    case 0x2b: // l.xori
    case 0x2c: // l.muli
    case 0x2d: // l.mfspr
    case 0x2e: // shifts with immediate
    case 0x32: // floating point
    case 0x38: // arithmetic and logic
        return true;
    default:
        return false;
    }
}

static_assert(insn_is_addi_sp(0x9c21ff98), "l.addi r1,r1,-104");
static_assert(insn_imm(0x9c21ff98) == -104, "l.addi r1,r1,-104");
static_assert(!insn_is_addi_sp(0x9c410068), "l.addi r2,r1,104");
static_assert(insn_is_store_lr(0xd4014864), "l.sw 100(r1),r9");
static_assert(insn_store_offset(0xd4014864) == 100, "l.sw 100(r1),r9");
static_assert(insn_store_offset(0xd7e14ffc) == -4, "l.sw -4(r1),r9");
static_assert(!insn_is_store_lr(0xd4011060), "l.sw 96(r1),r2");
static_assert(insn_is_return(0x44004800), "l.jr r9");
static_assert(!insn_is_return(0x44005800), "l.jr r11");
static_assert(insn_is_jump(0x44004800), "l.jr r9");
static_assert(insn_is_jump(0x03ffffac), "l.j");
static_assert(!insn_is_jump(0x07ffffc7), "l.jal");
static_assert(!insn_is_jump(0x10000065), "l.bf");
static_assert(!insn_is_jump(0x15000000), "l.nop");

inline bool read_insn(vcml::debugging::target& tgt, vcml::u64 addr,
                      vcml::u32& insn) {
    if (tgt.read_vmem_dbg(addr, &insn, sizeof(insn)) != sizeof(insn))
        return false;
    if (!tgt.is_host_endian())
        insn = mwr::bswap(insn);
    return true;
}

struct prologue {
    vcml::u64 frame = 0;   // size of the stack frame
    bool lr_saved = false; // link register has been stored on the stack
    vcml::i64 lr_pos = 0;  // position of link register, relative to the cfa
    bool known = true;
};

// Scans the instructions of a function from its beginning up to (excluding)
// pc and collects how much stack has been allocated and where the link
// register has been saved. Compilers like to place the prologue behind an
// early exit and to have several epilogues, so scanning cannot just stop at
// the first jump. Instead, code is assumed to be laid out as follows:
//   - conditional branches and calls continue with the next instruction
//   - whatever follows a return or tail call belongs to the body of the
//     function again, so it sees the stack as it was before the epilogue
//     removed the frame
inline prologue scan_prologue(vcml::debugging::target& tgt, vcml::u64 start,
                              vcml::u64 pc) {
    static const prologue unknown_prologue = { 0, false, 0, false };

    prologue p;
    prologue body;
    bool epilogue = false;
    bool returning = false;

    for (vcml::u64 addr = start; addr < pc; addr += 4) {
        vcml::u32 insn = 0;
        if (!read_insn(tgt, addr, insn))
            return unknown_prologue;

        if (insn_is_addi_sp(insn)) {
            vcml::i64 imm = insn_imm(insn);
            if (imm > 0) {
                if (!epilogue)
                    body = p;
                epilogue = true;
                p.frame -= std::min<vcml::u64>(imm, p.frame);
                p.lr_saved &= p.frame > 0; // has been restored before
            } else {
                p.frame += -imm;
            }
        } else if (insn_is_store_lr(insn)) {
            p.lr_saved = true;
            p.lr_pos = insn_store_offset(insn) - (vcml::i64)p.frame;
        } else if (insn_has_rd(insn) && insn_rd(insn) == REG_SP) {
            return unknown_prologue; // other writes to sp
        }

        // the instruction following a jump still gets executed
        if (returning) {
            if (epilogue)
                p = body;
            epilogue = false;
        }

        returning = insn_is_jump(insn);
    }

    return p;
}

// Handles functions that are about to return: the link register has already
// been restored, but the stack frame might still be around until the delay
// slot of the return instruction has been executed.
inline bool scan_epilogue(vcml::debugging::target& tgt, vcml::u64 pc,
                          prologue& p) {
    vcml::u32 insn = 0;
    vcml::u32 prev = 0;
    if (!read_insn(tgt, pc, insn))
        return false;

    vcml::u64 slot = 0;
    if (insn_is_return(insn))
        slot = pc + 4;
    else if (read_insn(tgt, pc - 4, prev) && insn_is_return(prev))
        slot = pc;
    else
        return false;

    p = prologue();
    if (read_insn(tgt, slot, insn) && insn_is_addi_sp(insn) &&
        insn_imm(insn) > 0) {
        p.frame = insn_imm(insn);
    }

    return true;
}

inline void stacktrace_walk(vcml::debugging::target& tgt,
                            std::vector<vcml::debugging::stackframe>& frames,
                            size_t limit) {
    const auto& syms = tgt.symbols();
    const vcml::u64 mask = 0xffffffff;

    vcml::u64 pc = tgt.program_counter() & mask;
    vcml::u64 sp = tgt.stack_pointer() & mask;

    frames.clear();
    for (size_t i = 0; i < limit; i++) {
        // return addresses point behind the delay slot of the call, which
        // might already be part of the next function
        const auto* func = syms.find_function(i ? pc - 4 : pc);

        prologue p;
        if (!func)
            p.known = false;
        else if (i > 0 || !scan_epilogue(tgt, pc, p))
            p = scan_prologue(tgt, func->virt_addr(), pc);

        vcml::u64 cfa = (sp + p.frame) & mask;
        vcml::debugging::stackframe frame{};
        frame.program_counter = pc;
        frame.frame_pointer = cfa;
        frame.sym = func;
        frames.push_back(frame);

        if (!p.known || (i > 0 && (p.frame == 0 || !p.lr_saved)))
            break;

        vcml::u64 lr = 0;
        if (!p.lr_saved) {
            lr = tgt.link_register();
        } else {
            vcml::u32 val = 0;
            if (!read_insn(tgt, (cfa + p.lr_pos) & mask, val))
                break;
            lr = val;
        }

        lr &= mask;
        if (lr == 0 || (lr == pc && cfa == sp))
            break;

        // nobody returns to the beginning of a function
        const auto* at = syms.find_function(lr);
        if (at && at->virt_addr() == lr)
            break;

        pc = lr;
        sp = cfa;
    }
}

} // namespace or1kmvp

#endif
