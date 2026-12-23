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

#ifndef OR1KMVP_DISASSEMBLE_H
#define OR1KMVP_DISASSEMBLE_H

#include "or1kmvp/common.h"

namespace or1kmvp {

// Returns the mnemonic of l.j, l.jal, l.bnf and l.bf or nullptr if the given
// instruction is none of them.
constexpr const char* insn_jump_mnemonic(vcml::u32 insn) {
    switch (insn >> 26) {
    case 0x00:
        return "l.j";
    case 0x01:
        return "l.jal";
    case 0x03:
        return "l.bnf";
    case 0x04:
        return "l.bf";
    default:
        return nullptr;
    }
}

// Jumps and branches hold a 26 bit signed word offset that is relative to
// the address of the instruction itself.
constexpr vcml::u64 insn_jump_dest(vcml::u32 insn, vcml::u64 addr) {
    return (addr + ((vcml::i64)(vcml::i32)(insn << 6) >> 4)) & 0xffffffff;
}

static_assert(insn_jump_dest(0x07ffffc7, 0xc00040e4) == 0xc0004000, "l.jal");
static_assert(insn_jump_dest(0x10000065, 0xc00040f8) == 0xc000428c, "l.bf");
static_assert(insn_jump_dest(0x00000000, 0xc0000100) == 0xc0000100, "l.j");
static_assert(insn_jump_mnemonic(0x15000000) == nullptr, "l.nop");

// Disassembles the instruction located at the given address. Other than the
// disassembler of the ISS, this resolves the destinations of jumps and
// branches and names the function they belong to, for example:
//     l.jal   0xc0004000 <initcall_blacklisted>
//     l.bf    0xc000428c <do_one_initcall+0x1d0>
inline std::string disassemble(vcml::debugging::target& tgt, vcml::u32 insn,
                               vcml::u64 addr) {
    const char* jump = insn_jump_mnemonic(insn);
    if (jump == nullptr)
        return or1kiss::disassemble(insn);

    vcml::u64 dest = insn_jump_dest(insn, addr);
    std::string code = mwr::mkstr("%-7s 0x%08llx", jump,
                                  (unsigned long long)dest);

    const auto* sym = tgt.symbols().find_function(dest);
    if (sym == nullptr)
        return code;

    if (sym->virt_addr() == dest)
        return code + mwr::mkstr(" <%s>", sym->name());

    return code + mwr::mkstr(" <%s+0x%llx>", sym->name(),
                             (unsigned long long)(dest - sym->virt_addr()));
}

} // namespace or1kmvp

#endif
