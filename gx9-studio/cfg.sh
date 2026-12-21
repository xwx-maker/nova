set -e
python3 tools/rc_config.py
clang -O2 -fsanitize=address -DGX9_EXPERIMENT -Isdk -Isrc out/config.c -o out/testcfg
out/testcfg
