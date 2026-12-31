window-cpu/run-mac.sh "$1" old "1" "1 band"
window-cpu/run-mac.sh "$1" new "1" "1 nopage" "1.5" "1 band" "1 nopage band"
python3 window-cpu/tree.py sample-*.txt
python3 -m venv ../v && ../v/bin/pip -q install numpy pillow
for p in louder lowkey cleaner; do echo "== $p, old against new"; ../v/bin/python window-cpu/compare.py pictures/$p-old pictures/$p-new; done
# What the screen really showed: the names and buttons above the graphs, old on top of new.
../v/bin/python - <<'P'
import base64, io
from PIL import Image
for p in ['louder', 'lowkey', 'cleaner']:
    try: a, b = (Image.open(f'screen-{p}-{k}.png').convert('RGB') for k in ['old', 'new'])
    except Exception as e: print(p, e); continue
    print(p, 'screen', a.size); box = (20, 60, 420, 300); o = Image.new('RGB', (800, 240)); o.paste(a.crop(box), (0, 0)); o.paste(b.crop(box), (400, 0))
    f = io.BytesIO(); o.save(f, 'PNG'); s = base64.b64encode(f.getvalue()).decode()
    for i in range(0, len(s), 4000): print('PIC', p, s[i:i + 4000])
P
