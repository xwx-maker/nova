set -eu
export GX9_EXPERIMENT=1
sh build.sh >out/build154.log 2>&1 || { tail -15 out/build154.log;exit 1; }
tail -7 out/build154.log
TC_LINK="$(readlink toolchain 2>/dev/null || true)"
if [ -n "$TC_LINK" ]; then
 FW_ROOT="$TC_LINK/.."
else
 FW_ROOT="/Users/xuwenxiang/.gemini/antigravity/scratch/novax9-port"
fi
python3 tools/check_v14.py "$FW_ROOT"
for t in host card; do
 clang -O2 -DGX9_EXPERIMENT -fsanitize=address -Isdk -Isrc tools/test_$t.c -o out/test_$t
done
out/test_host ../../beforeNova/NOVALUTS.BIN >out/tests154.log
tail -4 out/tests154.log
for f in /Volumes/LUMIX/LUTS/*.cube;do out/test_card "$f";done
clang -O2 -fsanitize=address -DGX9_HOST_TEST -DGX9_EXPERIMENT -Isdk -Isrc tools/sim_ui.c -o out/sim
out/sim out/NOVAUI.BIN ../../beforeNova/NOVALUTS.BIN >out/sim154.log
tail -3 out/sim154.log
