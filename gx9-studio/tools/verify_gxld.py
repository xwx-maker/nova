#!/usr/bin/env python3
"""Strict safety & ABI verifier for NOVAX9-Port GX9LDR.BIN."""
import re, struct, sys

if len(sys.argv) != 4:
    sys.exit("usage: verify_gxld.py GX9LDR.BIN GX9LDR.sym GX9LDR.dis")

bin_path, sym_path, dis_path = sys.argv[1:4]
data = open(bin_path, "rb").read()
syms = {}
for ln in open(sym_path):
    parts = ln.strip().split()
    if len(parts) >= 3:
        syms[parts[2]] = int(parts[0], 16)

# 1. Verify 12-byte hoangphi01/novax9 GXLD header
magic, hdr_size, hdr_entry = struct.unpack_from("<III", data, 0)
assert magic == 0x444C5847, f"Bad magic: {magic:#010x}"
assert hdr_size == len(data), f"Header size {hdr_size:#x} != actual file size {len(data):#x}"
assert hdr_entry == 0x0000000D, f"Entry offset {hdr_entry:#010x} != 0x0000000d (+0x0C Thumb)"

# 2. Verify memory map invariants
img_start = syms["__image_start"]
img_end   = syms["__image_end"]
bss_start = syms["__bss_start"]
bss_end   = syms["__bss_end"]
entry_sym = syms["gx9_novax9_entry"]

assert img_start == 0x04758000, f"__image_start {img_start:#010x} != 0x04758000"
assert entry_sym == 0x0475800C, f"gx9_novax9_entry {entry_sym:#010x} != 0x0475800c"
assert img_end - img_start == len(data), f"ELF image span != binary len"
assert len(data) <= 0x38000, f"Binary too large: {len(data)} > 229376"
assert bss_end < 0x047DF000, f"__bss_end {bss_end:#010x} collides with 0x047e0000 flash loader!"

# 3. Verify Thumb-2 BL range for every trampoline (must be within +-16 MiB)
tramps = [
    ("gx9_key_tramp",         0x041B5C2C),
    ("gx9_touch_tramp",       0x03F79462),
    ("gx9_hud_tramp",         0x047F9E0C),
    ("gx9_vfmt_tramp",        0x048A621C),
    ("gx9_vis_tramp",         0x0407F9AA),
    ("gx9_lut_tramp",         0x0403F31E),
    ("gx9_isp_tramp",         0x0403F042),
    ("gx9_grain_tramp",       0x041E0B84),
    ("gx9_grain_chk_tramp",   0x040FA398),
    ("gx9_grain_blend_tramp", 0x0403B9FA),
    ("gx9_skip_blur_tramp",   0x0403B696),
]
for name, site in tramps:
    addr = syms[name]
    dist = abs(addr - (site + 4))
    assert dist < 0x1000000, f"{name} ({addr:#x}) out of Thumb-2 BL range from {site:#x} (dist={dist:#x})"

# 4. Verify ZERO VFP / NEON instructions (pure Zero-FPU)
dis = open(dis_path).read()
vfp_hits = re.findall(r"^\s*[0-9a-f]+:\s+[0-9a-f ]+\s+(v[a-z]\S*)", dis, re.M)
assert not vfp_hits, f"Found forbidden VFP/NEON instructions: {vfp_hits[:10]}"

# 5. Verify ZERO NAND/Flash/EEPROM write references
for forbidden in ("nand_write", "flash_write", "eep_write"):
    assert forbidden not in syms, f"Forbidden write symbol: {forbidden}"

margin = 0x047E0000 - bss_end
print("PASS: NOVAX9-Port GX9LDR.BIN verification succeeded!")
print(f"  Header     : magic='GXLD', size={hdr_size} bytes ({hdr_size:#x}), entry={hdr_entry:#010x} (+0x0C Thumb)")
print(f"  RAM layout : __image={img_start:#010x}..{img_end:#010x} ({len(data)/1024:.1f} KiB)")
print(f"               __bss  ={bss_start:#010x}..{bss_end:#010x} ({(bss_end-bss_start)/1024:.1f} KiB)")
print(f"  Safety gap : {margin} bytes ({margin/1024:.1f} KiB) below 0x047e0000 flash loader")
print(f"  BL ranges  : all {len(tramps)} trampolines within +-16 MiB Thumb-2 BL window")
print(f"  Zero-FPU   : 0 VFP/NEON instructions")
