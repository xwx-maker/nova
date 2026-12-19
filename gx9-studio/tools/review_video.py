"""Execute the actual built HUD decision code in an isolated ARM model."""
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB
from unicorn.arm_const import *
from pathlib import Path
from struct import pack
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A7)
for base,n in [(0x4758000,0x90000),(0x5ec0000,0x10000),(0x6137000,0x2000),(0x48a6000,4096)]:
 u.mem_map(base,n)
sym={a[2]:int(a[0],16) for l in Path('out/GX9LDR.sym').read_text().splitlines() if len(a:=l.split())==3}
u.mem_write(0x4758000,Path('out/GX9LDR.BIN').read_bytes())
rom=(Path('toolchain').resolve().parent/'work/decoded_v15/postboot1.bin').read_bytes()
off=0x48a6220-0x47f0000
u.mem_write(0x48a6220,rom[off:off+4])
def w(a,v):u.mem_write(a,pack('<I',v))
w(0x5ec7098,1)
n=0
for scr,rec in [(0x1001,0),(0x3001,0),(0x1001,0x521),(0x1001,0xa85),(0x1001,0xa86)]:
 w(0x5ec0b4c,scr)
 if rec:u.mem_write(0x6137c90+rec,b'\1')
 for mode in range(256):
  u.mem_write(0x613810c,bytes([mode]))
  u.reg_write(UC_ARM_REG_SP,0x47e7000)
  u.reg_write(UC_ARM_REG_LR,0x48a6221)
  regs=[UC_ARM_REG_R0+i for i in range(1,13)]
  for j,r in enumerate(regs):u.reg_write(r,1234+j)
  skip=scr==0x1001 and not rec and mode in [9,11,16,17,18,19,22,23,24,26,30]
  stop=0x48a62cc if skip else 0x48a6224
  u.emu_start(sym['gx9_vfmt_tramp']|1,stop,count=200)
  assert u.reg_read(UC_ARM_REG_PC)==stop and u.reg_read(UC_ARM_REG_SP)==0x47e7000
  assert all(u.reg_read(r)==1234+j for j,r in enumerate(regs))
  n+=1
 if rec:u.mem_write(0x6137c90+rec,b'\0')
print('PASS',n,'video branch cases with stock cmp/beq, stack and register checks')
