# Measures each of the plug-ins twice as it opens and twice with its knobs pushed hard.
import json, re, subprocess, sys, tempfile, os
app = sys.argv[1]
S = {}
for r in ("Shadow", "Shade", "Sheen"): S.update({r+" On":1, r+" Presence":1, r+" Move":1, r+" Width":1, r+" Duck":.5, r+" Color":.7, r+" Mix":.5})
S["Sheen Amount"] = 1
C = {}
for i in range(1, 7): C.update({f"Band {i} In Use":1, f"Band {i} On":1, f"Band {i} Mode":1})
P = {
 "Fkr Upr": {"Layers":1, "Drive":1, "Width":1},
 "Tape Sht": {"Warm":1, "Color":.9, "Rust":1, "Wobble":1, "Wobble Mode":1, "Aggression":1},
 "Ghost Echo": {"Wet":1, "Feedback":.9, "Color":.9, "Widen":1, "Reverb":1, "Presence":1, "Sidechain":1, "???":.9},
 "Make 'Er Louderer": {"Inflate Amount":1, "Inflate Clean to Thick":1, "Clip Gain":1, "Clip Soft to Hard":1, "Limit Gain":1, "Limit Smooth to Punchy":1},
 "Lowkey Louderer": {"Lift Amount":1, "Soft to Hard":1, "Limit Gain":1},
 "Sucky Sucky": {"Suck":1, "Gain Match":1},
 "Reliant Meter": None,
 "Make 'Er Cleanerer": C,
 "Sh'Reverb": S }
def rating(p): return 1 + sum(p >= u for u in (.5, 1, 2, 3.5, 5, 8, 11, 15, 25))
out = subprocess.run([app, "--list"], capture_output=True, text=True).stdout
found = [l.split(" | ") for l in out.splitlines() if l.startswith("AudioUnit") and "All My Wavs" in l]
print("\n".join(" | ".join(f) for f in found), flush=True)
d = tempfile.mkdtemp()
def run(how, job):
    a, b = os.path.join(d, "job"), os.path.join(d, "result")
    open(a, "w").write(json.dumps(job)); open(b, "w").close()
    try: r = subprocess.run([app, how, a, b], capture_output=True, text=True, timeout=240)
    except subprocess.TimeoutExpired: return None, "took too long"
    return open(b).read(), r.stdout
for turn in (1, 2):
    for name, hard in P.items():
        f = next((f for f in found if name.lower() in f[2].lower()), None)
        if f is None: print(name, "NOT FOUND", flush=True); continue
        job = dict(format=f[0], maker=f[1], name=f[2], version=f[3], id=f[4], rate=48000, block=512, window=False, state="")
        for kind, knobs in (("open", None), ("hard", hard)):
            if kind == "hard" and not hard: continue
            if knobs: job["knobs"] = knobs
            text, said = run("--measure", job)
            try: r = json.loads(text)
            except Exception: print(f"CASE {name} {kind} no result: {said}", flush=True); continue
            print(f"CASE {name:20}{kind} {rating(r['sound'])}/10 sound {r['sound']:6.2f} worst {r['worst']:6.2f} live {r['live']:6.2f} {r['version']} {r['error']}", flush=True)
            if r["error"] and turn == 1: print(run("--knobs", job)[1], flush=True)
