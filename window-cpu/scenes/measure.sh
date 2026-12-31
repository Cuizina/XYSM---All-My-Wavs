# The runner is shared and swings a lot, so the plug-ins take turns, and the middle one of five counts.
for round in 1 2 3 4 5; do for c in "sucky-sucky 0" "shreverb 1" "shreverb 2" "ghost-echo 0"; do
  set -- $c; "$1/$1_artefacts/Release/$1.app/Contents/MacOS/$1" $2 2>&1 | grep "RESULT\|LINE\|SCREEN" | sed "s/^/$1 /"
done; done | tee all.txt
python3 - <<'P'
import statistics as s, collections
d = collections.defaultdict(list)
for l in open('all.txt'):
    w = l.split()
    if w[1] == 'RESULT' and 'sound' in w[4:5]: d[w[0], w[2], w[3]].append((float(w[5]), float(w[7])))
for k, v in d.items(): print('MIDDLE', *k, 'sound %.2f rest %.2f' % tuple(s.median(x) for x in zip(*v)), 'all rest', [x[1] for x in v])
P
