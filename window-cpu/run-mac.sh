#!/bin/bash
# run-mac.sh BUILD KIND [CASE...]: measures every plug-in's window. A case is the words after "live".
b=$1; kind=$2; shift 2
server() { ps -A -o time=,comm= | awk '/WindowServer$/ { n = split ($1, t, ":"); s = 0; for (i = 1; i <= n; ++i) s = s * 60 + t[i]; print s; exit }'; }
for p in louder lowkey cleaner; do
  app="$b/$p-${kind}_artefacts/Release/$p-$kind.app/Contents/MacOS/$p-$kind"; [ -e "$app" ] || continue
  echo "===== $p $kind"
  first=1
  for c in "$@"; do
    [[ $c = *band* && $p != cleaner ]] && continue
    "$app" live $c > out.txt 2>&1 & pid=$!
    for i in $(seq 60); do grep -q OPEN out.txt && break; sleep 0.25; done
    a=$(server); sleep 0.5; [ $first = 1 ] && sample $pid 4 -mayDie -file "sample-$p-$kind.txt" > /dev/null 2>&1; [ $first = 1 ] || sleep 4; z=$(server); [ $first = 1 ] && screencapture -x "screen-$p-$kind.png"; first=0
    wait $pid; grep RESULT out.txt || tail -5 out.txt
    awk -v a="$a" -v z="$z" 'BEGIN { printf "       WindowServer used %.2f s in about 4.5 s\n", z - a }'
  done
  "$app" draw "$PWD/pictures/$p-$kind" 2>&1 | grep DRAW
done
