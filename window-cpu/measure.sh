# The runner is shared and swings a lot, so the middle one of five counts.
app=./scene_artefacts/Release/scene.app/Contents/MacOS/scene
for round in 1 2 3 4 5; do $app 0 2>&1 | grep "RESULT\|LINE\|SCREEN"; done | tee all.txt
python3 - <<'P'
import statistics as s, collections
d = collections.defaultdict(list)
for l in open('all.txt'):
    w = l.split()
    if w[0] == 'RESULT' and 'sound' in w: d[w[2]].append((float(w[4]), float(w[6])))
for k, v in d.items(): print('MIDDLE', k, 'sound %.2f rest %.2f' % tuple(s.median(x) for x in zip(*v)), 'all rest', [x[1] for x in v])
P
# Where the time goes, in the three parts of the scene.
$app 0 > /dev/null 2>&1 & pid=$!
sleep 17.6; for part in reels tape radio; do sample $pid 2 -mayDie -file $part.txt > /dev/null 2>&1; echo "== $part"; sed -n '/Sort by top of stack/,/Binary Images/p' $part.txt | head -16; sleep 1.6; done; wait
