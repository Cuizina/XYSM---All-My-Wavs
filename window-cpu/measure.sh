# The runner is shared and swings a lot, so old and new take turns, and the middle one of five counts.
b=$1
app() { echo "$b/$1-$2_artefacts/Release/$1-$2.app/Contents/MacOS/$1-$2"; }
for round in 1 2 3 4 5; do
  for c in "louder live 1" "lowkey live 1" "cleaner live 1" "cleaner live 1 band"; do
    set -- $c; p=$1; shift
    for k in old new; do "$(app $p $k)" "$@" 2>&1 | grep RESULT | sed "s/^/$p $k /"; done
  done
done | tee all.txt
python3 - <<'P'
import re, statistics as s, collections
d = collections.defaultdict(list)
for l in open('all.txt'):
    m = re.match(r'(\w+) (\w+) RESULT (.*?): window \+([\d.-]+)% .*?, ([\d.]+) pictures.*?, ([\d.]+) ms', l)
    if m: d[m[1], m[3], m[2]].append(tuple(map(float, m.groups()[3:])))
for k, v in d.items(): print('MIDDLE', *k, 'window %.1f%%, %.1f pictures, own thread %.1f ms' % tuple(s.median(x) for x in zip(*v)), 'all', [x[0] for x in v])
P
