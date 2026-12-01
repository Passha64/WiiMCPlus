#!/bin/sh
# Runs every scenario of tools/test/scenari (or the ones named) and sums up.
#   sh tools/test/tutte.sh [scenario...]
# Results: /home/claude/prove/<scenario>/esito.txt, and riepilogo.txt there.
T=$(dirname "$(realpath "$0")")
OUT=/home/claude/prove
mkdir -p "$OUT"
[ $# -gt 0 ] && LIST="$*" || LIST=$(ls "$T/scenari" | sed 's/\.txt$//')
fail=0
: > "$OUT/riepilogo.txt"
for s in $LIST; do
	python3 "$T/prova.py" "$s" > /dev/null 2>&1
	head -1 "$OUT/$s/esito.txt" 2>/dev/null | tee -a "$OUT/riepilogo.txt" || echo "$s: NON ESEGUITA" | tee -a "$OUT/riepilogo.txt"
	grep -q PASSATA "$OUT/$s/esito.txt" 2>/dev/null || fail=$((fail + 1))
done
echo "fallite: $fail" | tee -a "$OUT/riepilogo.txt"
[ $fail -eq 0 ]
