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

#include <gtest/gtest.h>
#include <gmock/gmock.h>

#include "or1kmvp/system.h"

using namespace testing;
using vcml::debugging::breakpoint;
using vcml::debugging::disassembly;
using vcml::debugging::stackframe;
using vcml::debugging::target;

static std::vector<std::string> names(const std::vector<stackframe>& frames) {
    std::vector<std::string> result;
    result.reserve(frames.size());
    for (const auto& frame : frames)
        result.push_back(frame.sym ? frame.sym->name() : "???");
    return result;
}

// Boots the linux kernel and inspects the processor at certain functions
// using its debugging interface.
class debugger : public vcml::debugging::subscriber
{
public:
    enum : vcml::u64 { KERNEL_BASE = 0xc0000000 };

    target* cpu;

    const breakpoint* bp_paging_init;
    const breakpoint* bp_initcall;
    const breakpoint* bp_kobject_get;
    const breakpoint* bp_slob_free;

    size_t steps;
    size_t returns;
    size_t delay_slots;
    size_t nested_get_device;
    size_t nested_kfree;

    vcml::u64 entry_sp;
    vcml::u64 entry_lr;

    // functions that get checked whenever they are entered or left
    struct call {
        vcml::u64 sp;
        vcml::u64 lr;
    };

    std::map<const breakpoint*, const vcml::debugging::symbol*> entries;
    std::map<vcml::u64, const vcml::debugging::symbol*> return_insns;
    std::vector<call> calls;
    std::vector<const breakpoint*> pending;

    bool paging_init_done;
    bool initcall_done;

    debugger():
        cpu(target::find("system.cpu0")),
        bp_paging_init(),
        bp_initcall(),
        bp_kobject_get(),
        bp_slob_free(),
        steps(),
        returns(),
        delay_slots(),
        nested_get_device(),
        nested_kfree(),
        entry_sp(),
        entry_lr(),
        entries(),
        return_insns(),
        calls(),
        pending(),
        paging_init_done(),
        initcall_done() {}

    const breakpoint* stop_at(const std::string& function) {
        const auto* sym = cpu->symbols().find_function(function);
        EXPECT_NE(sym, nullptr) << "no such function: " << function;
        return sym ? cpu->insert_breakpoint(sym->virt_addr(), this) : nullptr;
    }

    void setup() {
        bp_paging_init = stop_at("paging_init");
        bp_initcall = stop_at("do_one_initcall");
        bp_kobject_get = stop_at("kobject_get");
        bp_slob_free = stop_at("slob_free");

        // both functions set up their stack frame behind an early exit;
        // kfree additionally returns from several places
        track("kfree");
        track("get_device");
    }

    void track(const std::string& function) {
        const breakpoint* entry = stop_at(function);
        ASSERT_NE(entry, nullptr);
        entries[entry] = nullptr;
    }

    void find_returns(const breakpoint& entry) {
        // stop again whenever the function is about to return
        std::vector<disassembly> code;
        const auto* func = entry.function();
        ASSERT_NE(func, nullptr);
        EXPECT_TRUE(cpu->disassemble(func->memory(), code));

        size_t count = 0;
        for (const auto& insn : code) {
            if (insn.code != "l.jr    r9")
                continue;

            count++;
            return_insns[insn.addr] = func;
            EXPECT_NE(cpu->insert_breakpoint(insn.addr + 0, this), nullptr);
            EXPECT_NE(cpu->insert_breakpoint(insn.addr + 4, this), nullptr);
        }

        EXPECT_GT(count, 0) << func->name() << " never returns";
        entries[&entry] = func;
    }

    std::vector<stackframe> stacktrace() {
        std::vector<stackframe> frames;
        cpu->stacktrace(frames, 32);
        EXPECT_FALSE(frames.empty());

        // the stack grows towards lower addresses
        for (size_t i = 1; i < frames.size(); i++)
            EXPECT_GE(frames[i].frame_pointer, frames[i - 1].frame_pointer);

        return frames;
    }

    vcml::u32 read_reg(const std::string& name) {
        vcml::u32 val = 0;
        const auto* reg = cpu->find_cpureg(name);
        EXPECT_NE(reg, nullptr) << "no such register: " << name;
        if (reg) {
            EXPECT_TRUE(reg->read(&val, sizeof(val)));
        }
        return val;
    }

    void check_paging_init(const breakpoint& bp) {
        // registers
        EXPECT_EQ(cpu->program_counter(), bp.address());
        EXPECT_EQ(read_reg("npc"), cpu->program_counter());
        EXPECT_EQ(read_reg("r1"), cpu->stack_pointer());
        EXPECT_EQ(read_reg("r2"), cpu->frame_pointer());
        EXPECT_EQ(read_reg("r9"), cpu->link_register());
        EXPECT_EQ(read_reg("r0"), 0);

        // the kernel has just enabled the mmu and runs from its linear map
        vcml::u64 size = 0;
        vcml::u64 phys = 0;
        EXPECT_TRUE(cpu->page_size(size));
        EXPECT_EQ(size, 8192);
        EXPECT_TRUE(cpu->virt_to_phys(bp.address(), phys));
        EXPECT_EQ(phys, bp.address() - KERNEL_BASE);
        EXPECT_TRUE(cpu->virt_to_phys(cpu->stack_pointer(), phys));
        EXPECT_EQ(phys, cpu->stack_pointer() - KERNEL_BASE);
        EXPECT_FALSE(cpu->virt_to_phys(0x10000000, phys));

        // virtual and physical memory hold the same instruction
        vcml::u32 vinsn = 0;
        vcml::u32 pinsn = 1;
        EXPECT_EQ(cpu->read_vmem_dbg(bp.address(), &vinsn, 4), 4);
        EXPECT_EQ(cpu->read_pmem_dbg(bp.address() - KERNEL_BASE, &pinsn, 4),
                  4);
        EXPECT_EQ(vinsn, pinsn);

        // stack frame gets allocated first
        std::vector<disassembly> code;
        EXPECT_TRUE(cpu->disassemble(bp.address(), 4, code));
        ASSERT_EQ(code.size(), 4);
        EXPECT_EQ(code[0].addr, bp.address());
        EXPECT_EQ(code[0].size, 4);
        EXPECT_EQ(code[0].code, "l.addi  r1,r1,-68");
        EXPECT_EQ(code[0].sym, bp.function());
        EXPECT_EQ(code[3].addr, bp.address() + 12);

        // nothing has been put on the stack yet
        auto frames = stacktrace();
        EXPECT_THAT(names(frames),
                    ElementsAre("paging_init", "setup_arch", "start_kernel"));
        EXPECT_EQ(frames[0].program_counter, bp.address());
        EXPECT_EQ(frames[0].frame_pointer, cpu->stack_pointer());
        EXPECT_EQ(frames[1].program_counter, cpu->link_register());

        std::vector<stackframe> limited;
        cpu->stacktrace(limited, 2);
        EXPECT_EQ(limited.size(), 2);

        // now walk through the function prologue, instruction by instruction
        entry_sp = cpu->stack_pointer();
        entry_lr = cpu->link_register();
        cpu->request_singlestep(this);
    }

    void check_initcall(const breakpoint& bp) {
        auto frames = stacktrace();
        EXPECT_THAT(names(frames),
                    ElementsAre("do_one_initcall", "kernel_init_freeable",
                                "kernel_init", "ret_from_fork"));

        // jump destinations are resolved to symbols
        std::vector<disassembly> code;
        vcml::range func(bp.address(), bp.address() + 0x2f);
        EXPECT_TRUE(cpu->disassemble(func, code));
        ASSERT_EQ(code.size(), 12);
        EXPECT_EQ(code[7].code, "l.addi  r2,r1,0x68");
        EXPECT_EQ(code[10].code, "l.jal   0xc0004000 <initcall_blacklisted>");
        EXPECT_EQ(code[11].code, "l.nop   0");

        // unaligned instructions do not exist
        std::string text;
        vcml::u8 insn[4] = { 0x15, 0x00, 0x00, 0x00 };
        vcml::u64 addr = bp.address() + 2;
        EXPECT_FALSE(cpu->disassemble(insn, addr, text));

        // branches may end up in the middle of a function
        vcml::u8 branch[4] = { 0x10, 0x00, 0x00, 0x65 };
        addr = bp.address() + 0x3c;
        EXPECT_TRUE(cpu->disassemble(branch, addr, text));
        EXPECT_EQ(text, "l.bf    0xc000428c <do_one_initcall+0x1d0>");
        EXPECT_EQ(addr, bp.address() + 0x40);
    }

    void check_entry(const breakpoint& bp) {
        auto frames = stacktrace();
        ASSERT_GE(frames.size(), 2);
        EXPECT_EQ(frames[0].sym, bp.function());
        EXPECT_EQ(frames[0].frame_pointer, cpu->stack_pointer());
        EXPECT_EQ(frames[1].program_counter, cpu->link_register());
        calls.push_back({ cpu->stack_pointer(), cpu->link_register() });

        // the kernel cannot be read before it has set up its page tables
        // and breakpoints must not be inserted while one is being reported
        if (entries[&bp] == nullptr && !mwr::stl_contains(pending, &bp)) {
            pending.push_back(&bp);
            cpu->request_singlestep(this);
        }
    }

    void check_return(const breakpoint& bp) {
        // the link register has already been restored, the stack frame
        // might still be around until the delay slot has been executed
        ASSERT_FALSE(calls.empty());
        auto frames = stacktrace();
        ASSERT_GE(frames.size(), 2);
        EXPECT_EQ(frames[0].sym, bp.function());
        EXPECT_EQ(frames[0].frame_pointer, calls.back().sp);
        EXPECT_EQ(frames[1].program_counter, calls.back().lr);

        if (return_insns.count(bp.address())) {
            returns++;
        } else {
            delay_slots++;
            calls.pop_back();
        }
    }

    void check_nested(const breakpoint& bp, const char* function,
                      size_t& count) {
        // only look at calls from the given function, whose invocation has
        // been recorded when it was entered
        const auto* caller = cpu->symbols().find_function(function);
        ASSERT_NE(caller, nullptr);
        if (!caller->memory().includes(cpu->link_register()))
            return;

        ASSERT_FALSE(calls.empty());
        auto frames = stacktrace();
        ASSERT_GE(frames.size(), 3);
        EXPECT_EQ(frames[0].sym, bp.function());
        EXPECT_EQ(frames[1].sym, caller);
        EXPECT_EQ(frames[1].program_counter, cpu->link_register());
        EXPECT_EQ(frames[1].frame_pointer, calls.back().sp);
        EXPECT_EQ(frames[2].program_counter, calls.back().lr);
        count++;
    }

    bool done() const {
        return steps == 40 && returns > 100 && delay_slots > 100 &&
               nested_get_device > 10 && nested_kfree > 10 &&
               paging_init_done && initcall_done;
    }

    virtual void notify_breakpoint_hit(const breakpoint& bp,
                                       const sc_core::sc_time& t) override {
        if (&bp == bp_paging_init) {
            check_paging_init(bp);
            paging_init_done = true;
        } else if (&bp == bp_initcall) {
            if (!initcall_done)
                check_initcall(bp);
            initcall_done = true;
        } else if (&bp == bp_kobject_get) {
            // called right behind the prologue of get_device
            check_nested(bp, "get_device", nested_get_device);
        } else if (&bp == bp_slob_free) {
            // called from a place in kfree that is behind its first return
            check_nested(bp, "kfree", nested_kfree);
        } else if (entries.count(&bp)) {
            check_entry(bp);
        } else {
            check_return(bp);
        }

        if (done() || Test::HasFatalFailure())
            sc_core::sc_stop();
    }

    virtual void notify_step_complete(target& tgt,
                                      const sc_core::sc_time& t) override {
        for (const breakpoint* entry : pending)
            find_returns(*entry);
        pending.clear();

        if (!paging_init_done || steps >= 40)
            return;

        // no matter how far the prologue got, the callers stay the same
        auto frames = stacktrace();
        ASSERT_GE(frames.size(), 3);

        auto funcs = names(frames);
        EXPECT_EQ(funcs[funcs.size() - 1], "start_kernel");
        EXPECT_EQ(funcs[funcs.size() - 2], "setup_arch");
        EXPECT_EQ(funcs[funcs.size() - 3], "paging_init");

        if (frames.size() == 3) {
            EXPECT_EQ(frames[0].frame_pointer, entry_sp);
            EXPECT_EQ(frames[1].program_counter, entry_lr);
        }

        // stepping needs to be requested for each instruction
        if (++steps < 40)
            cpu->request_singlestep(this);
    }
};

TEST(debugging, linux_kernel) {
    vcml::broker broker("test");
    broker.define("system.mem.images",
                  std::string(OR1KMVP_SW_DIR "/vmlinux-5.4@0x00000000 ") +
                      OR1KMVP_SW_DIR "/or1kmvp-up.dtb@0x04000000");
    broker.define("system.cpu0.symbols", OR1KMVP_SW_DIR "/vmlinux-5.4.elf");
    broker.define("system.cpu0.r3", "0x04000000");
    broker.define("system.sdcard0.image", OR1KMVP_SW_DIR "/sdcard0.gpt");
    broker.define("system.sdcard0.readonly", "true");
    broker.define("system.sdcard1.image", "ramdisk:8MiB");
    broker.define("system.quantum", "4us");

    or1kmvp::system system("system");
    debugger dbg;
    ASSERT_NE(dbg.cpu, nullptr);
    EXPECT_STREQ(dbg.cpu->arch(), "or1k");
    EXPECT_TRUE(dbg.cpu->is_big_endian());

    dbg.setup();
    ASSERT_NE(dbg.bp_paging_init, nullptr);
    ASSERT_NE(dbg.bp_initcall, nullptr);
    ASSERT_NE(dbg.bp_kobject_get, nullptr);
    ASSERT_NE(dbg.bp_slob_free, nullptr);
    ASSERT_FALSE(HasFatalFailure());

    EXPECT_EQ(system.run(), EXIT_SUCCESS);

    EXPECT_EQ(dbg.steps, 40);
    EXPECT_GT(dbg.returns, 100);
    EXPECT_GT(dbg.delay_slots, 100);
    EXPECT_GT(dbg.nested_get_device, 10);
    EXPECT_GT(dbg.nested_kfree, 10);
    EXPECT_TRUE(dbg.done());
}

extern "C" int sc_main(int argc, char** argv) {
    InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
