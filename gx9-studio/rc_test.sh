set -e
for n in rc model thumb effects color edge;do
 clang -O2 -Isdk -Isrc -fsanitize=address,undefined tools/test_$n.c -o out/test_$n
 if [ $n = thumb ];then out/test_thumb /Volumes/LUMIX/DCIM/110_PANA/P110037[7-9].JPG >out/thumb.raw;else out/test_$n;fi
done
sh cfg.sh
python3 tools/route_rc2.py
clang -O2 -fsanitize=address,undefined -Isdk -Isrc out/route.c -o out/route
out/route
