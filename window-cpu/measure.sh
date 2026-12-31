# The runner is shared and swings a lot, so old and new take turns, and the middle one of five counts.
b=$1
app() { echo "$b/$1-$2_artefacts/Release/$1-$2.app/Contents/MacOS/$1-$2"; }
for round in 1 2 3 4 5; do
  for c in "louder live 1" "lowkey live 1" "cleaner live 1" "cleaner live 1 band"; do
    set -- $c; p=$1; shift
    for k in old new metal; do "$(app $p $k)" "$@" 2>&1 | grep RESULT | sed "s/^/$p $k /"; done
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

# What the screen shows, old next to Metal.
for p in louder lowkey cleaner; do for k in old metal; do "$(app $p $k)" live 1 > /dev/null 2>&1 & sleep 7; screencapture -x screen-$p-$k.png; wait; done; done
python3 -m venv ../v && ../v/bin/pip -q install numpy pillow
../v/bin/python - <<'P'
import base64, io
from PIL import Image
for p in ['louder', 'lowkey', 'cleaner']:
    a, b = (Image.open(f'screen-{p}-{k}.png').convert('RGB') for k in ['old', 'metal'])
    print(p, 'screen', a.size, 'pixel', a.getpixel((40, 120)), b.getpixel((40, 120))); box = (20, 60, 1140, 720); o = Image.new('RGB', (1120, 1320)); o.paste(a.crop(box), (0, 0)); o.paste(b.crop(box), (0, 660))
    f = io.BytesIO(); o.save(f, 'JPEG', quality=88); s = base64.b64encode(f.getvalue()).decode()
    for i in range(0, len(s), 4000): print('PIC', p, s[i:i + 4000])
P
