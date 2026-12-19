set -e
p="$(readlink toolchain)/../work/decoded_v15/postboot1.bin"
clang -Isdk -Isrc tools/test_level.c -o out/ltest
out/ltest "$p" out/native.bin
PYTHONPATH=../../../emu python3 tools/emu_edge.py "$p" out/native.bin
