"""Offline Unicorn verification of gx9_vfmt on DC-GX9 v1.5 postboot1.bin.
Executes 0x048a619a (slot-90 stock video format renderer) with external UI/graphics
APIs stubbed and verifies:
  1. Thumb-2 BL encoding at GX9_VFMT_SITE (0x048a621c) + gx9_vfmt_tramp register/stack safety
  2. Photo modes in plain live view (not recording) skip all draw calls cleanly
  3. Movie mode (0x0d), recording in photo mode, unknown modes, playback, and disabled
     session execute the exact stock draw sequence identically to unpatched postboot1.bin
"""
import struct
import sys
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_HOOK_CODE
from unicorn.arm_const import (
    UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
    UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7,
    UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11,
    UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_CPU_ARM_CORTEX_A7,
)

PB1_BASE = 0x047F0000
VFMT_START = 0x048A610E
VFMT_END = 0x048A62E6
VFMT_SITE = 0x048A621C
TRAMP_ADDR = 0x04780100
HIDE_FN_ADDR = 0x04780200
STOP_ADDR = 0x01000000
STACK_TOP = 0x01010000

PHOTO_MODES = (0x09, 0x0B, 0x10, 0x11, 0x12, 0x13, 0x16, 0x17, 0x18, 0x1A, 0x1E)
MOVIE_AND_UNKNOWN = (0x0D, 0x00, 0x01, 0x0C, 0x0E, 0x0F, 0x14, 0x15, 0x1F, 0xFF)


def encode_thumb2_bl(site, target):
    offset = target - (site + 4)
    assert -16777216 <= offset <= 16777214 and (offset & 1) == 0
    s = (offset >> 24) & 1
    i1 = (offset >> 23) & 1
    i2 = (offset >> 22) & 1
    j1 = (~(i1 ^ s)) & 1
    j2 = (~(i2 ^ s)) & 1
    imm10 = (offset >> 12) & 0x3FF
    imm11 = (offset >> 1) & 0x7FF
    hw1 = 0xF000 | (s << 10) | imm10
    hw2 = 0xD000 | (j1 << 13) | (j2 << 11) | imm11
    return struct.pack("<HH", hw1, hw2)


def assemble_vfmt_tramp():
    # push {r1-r4, r12, lr} = 0xe92d 0x501e
    # bl HIDE_FN_ADDR
    # pop {r1-r4, r12, pc}  = 0xe8bd 0x901e
    push_op = struct.pack("<HH", 0xE92D, 0x501E)
    bl_op = encode_thumb2_bl(TRAMP_ADDR + 4, HIDE_FN_ADDR)
    pop_op = struct.pack("<HH", 0xE8BD, 0x901E)
    return push_op + bl_op + pop_op


def main():
    pb1 = Path(sys.argv[1]).read_bytes()
    assert len(pb1) >= (VFMT_END - PB1_BASE)

    # Verify site original word and patch encoding
    assert struct.unpack_from("<I", pb1, VFMT_SITE - PB1_BASE)[0] == 0xBF002000

    # Prepare two-word slot struct passed in r0 to 0x048a619a
    arg_struct_addr = 0x07FE4AF8
    # +0=main_icon(0x1234), +2=pad/flags(1), +4=color(0xff00ff),
    # +8=sub_icon(0x2345), +10=sub_flags(1), +12=d0, +16=d1, +20=d2
    arg_struct = struct.pack("<HBBIIHBBIII", 0x1234, 0, 1, 0x00FFFFFF, 0x2345, 1, 0, 0, 0, 0, 0)[:20]

    def run_case(patched, hide_fn):
        u = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
        u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A7)
        u.mem_map(PB1_BASE, 0x500000)
        u.mem_write(PB1_BASE, pb1)
        u.mem_map(0x04780000, 0x10000)
        u.mem_write(TRAMP_ADDR, assemble_vfmt_tramp())
        # HIDE_FN_ADDR stubbed by code hook; place bx lr just in case
        u.mem_write(HIDE_FN_ADDR, struct.pack("<H", 0x4770))
        if patched:
            u.mem_write(VFMT_SITE, encode_thumb2_bl(VFMT_SITE, TRAMP_ADDR))

        u.mem_map(0x07FD0000, 0x20000)
        u.mem_write(arg_struct_addr, arg_struct)
        u.mem_map(STOP_ADDR, 0x10000)

        calls = []

        def on_stub(cpu, addr, size, _):
            if addr == HIDE_FN_ADDR:
                cpu.reg_write(UC_ARM_REG_R0, 1 if hide_fn() else 0)
            elif addr == 0x0489ACF8:
                cpu.reg_write(UC_ARM_REG_R0, 1)
            elif addr in (0x048D5D4C, 0x048A58D2, 0x0489A4EA, 0x0489A4AE):
                cpu.reg_write(UC_ARM_REG_R0, 0)
            elif addr == 0x048D2E66:
                cpu.reg_write(UC_ARM_REG_R0, 24)
            elif addr == 0x04918758:
                x_ptr = cpu.reg_read(UC_ARM_REG_R0)
                y_ptr = cpu.reg_read(UC_ARM_REG_R1)
                slot = cpu.reg_read(UC_ARM_REG_R2)
                cpu.mem_write(x_ptr, struct.pack("<H", 240))
                cpu.mem_write(y_ptr, struct.pack("<H", 14))
                calls.append(("slot", slot))
            elif addr == 0x048A610E:
                p0 = cpu.reg_read(UC_ARM_REG_R0)
                p1 = cpu.reg_read(UC_ARM_REG_R1)
                cpu.mem_write(p0, struct.pack("<B", 1))
                cpu.mem_write(p1, struct.pack("<H", 30))
                calls.append(("fmt_sel",))
            elif addr in (0x048D0F02, 0x04951D50):
                x = cpu.reg_read(UC_ARM_REG_R0)
                y = cpu.reg_read(UC_ARM_REG_R1)
                icon = cpu.reg_read(UC_ARM_REG_R2)
                calls.append(("draw", addr, x, y, icon))
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        for a in (
            HIDE_FN_ADDR, 0x0489ACF8, 0x048D5D4C, 0x048A58D2,
            0x0489A4EA, 0x0489A4AE, 0x048D2E66, 0x04918758,
            0x048A610E, 0x048D0F02, 0x04951D50,
        ):
            u.hook_add(UC_HOOK_CODE, on_stub, begin=a, end=a)

        sentinels = {
            UC_ARM_REG_R4: 0x44440004,
            UC_ARM_REG_R5: 0x55550005,
            UC_ARM_REG_R6: 0x66660006,
            UC_ARM_REG_R7: 0x77770007,
            UC_ARM_REG_R8: 0x88880008,
            UC_ARM_REG_R9: 0x99990009,
            UC_ARM_REG_R10: 0xAAAA000A,
            UC_ARM_REG_R11: 0xBBBB000B,
        }
        for reg, val in sentinels.items():
            u.reg_write(reg, val)
        u.reg_write(UC_ARM_REG_R0, arg_struct_addr)
        u.reg_write(UC_ARM_REG_R1, 0)
        u.reg_write(UC_ARM_REG_SP, STACK_TOP)
        u.reg_write(UC_ARM_REG_LR, STOP_ADDR | 1)

        u.emu_start(0x048A619B, STOP_ADDR, count=10000)
        assert u.reg_read(UC_ARM_REG_PC) == STOP_ADDR
        assert u.reg_read(UC_ARM_REG_SP) == STACK_TOP
        for reg, val in sentinels.items():
            assert u.reg_read(reg) == val, f"callee-saved register {reg} clobbered"
        return calls

    stock_calls = run_case(False, lambda: 0)
    assert len([c for c in stock_calls if c[0] == "draw"]) == 2
    assert ("slot", 90) in stock_calls and ("fmt_sel",) in stock_calls

    def hide_model(cam_mode, ui_screen, mode, recording, disabled):
        if disabled or not (cam_mode == 1 and ui_screen == 0x1001):
            return 0
        return 1 if (mode in PHOTO_MODES and not recording) else 0

    n_cases = 0
    for mode in PHOTO_MODES:
        c = run_case(True, lambda m=mode: hide_model(1, 0x1001, m, 0, 0))
        assert c == [], f"photo mode {mode:#x} drew unexpectedly: {c}"
        n_cases += 1

        c_rec = run_case(True, lambda m=mode: hide_model(1, 0x1001, m, 1, 0))
        assert c_rec == stock_calls, f"recording in mode {mode:#x} differed from stock"
        n_cases += 1

    for mode in MOVIE_AND_UNKNOWN:
        c_mv = run_case(True, lambda m=mode: hide_model(1, 0x1001, m, 0, 0))
        assert c_mv == stock_calls, f"movie/unknown mode {mode:#x} differed from stock"
        n_cases += 1

    for cam_mode, ui_screen, disabled in [(6, 0x1001, 0), (1, 0x3001, 0), (1, 0x1001, 1)]:
        c_keep = run_case(True, lambda cm=cam_mode, us=ui_screen, d=disabled: hide_model(cm, us, 0x10, 0, d))
        assert c_keep == stock_calls
        n_cases += 1

    print(f"PASS emu_vfmt: {n_cases} ARM Thumb-2 executions verified (0 draws in photo LV, exact stock match in movie/rec/unknown/non-LV/disabled)")


if __name__ == "__main__":
    main()
