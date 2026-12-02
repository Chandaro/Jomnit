"""Compact replay of simulated rides (for debugging without long output).
   python -I tools/replay.py <genSeed> <ride> [<ride> ...] [--last N] [--every K]"""
import os
import re
import subprocess
import sys

exe = os.path.join(os.path.dirname(os.path.abspath(__file__)), "simtest.exe")
args = [a for a in sys.argv[1:] if not a.startswith("--")]
last = int(sys.argv[sys.argv.index("--last") + 1]) if "--last" in sys.argv else 36
cp = sys.argv[sys.argv.index("--crashprob") + 1] if "--crashprob" in sys.argv else "0"
city = sys.argv[sys.argv.index("--city") + 1] if "--city" in sys.argv else "0.65"
every = int(sys.argv[sys.argv.index("--every") + 1]) if "--every" in sys.argv else 4
seed, rides = args[0], [a for a in args[1:] if a.isdigit() and a not in (str(last), str(every))]
rides = [a for a in rides if a not in (cp, city)] or rides
for r in rides:
    out = subprocess.run([exe, "probe", seed, r, cp, city] + (["--cambodia"] if "--cambodia" in sys.argv else []), capture_output=True, text=True).stdout.splitlines()
    rows = [l for l in out if l.startswith("t=")]
    print("ride", r, "|", out[0][:100], "|", out[-1][:110])
    for l in rows[-last::every]:
        d = dict(re.findall(r"(\w+)=\s*([-\w.]+)", l))
        print(f" t{d['t']} v{d['v']} lean{d['lean']} tgt{d['tgt']} st{d['steer']} k{d['pathK']} lat{d['latErr']} "
              f"bF{d['bF']} bR{d['bR']} Fz{d['FzF']}/{d['FzR']} sat{d['sat']} lk{d['lock']} {d['surfF']} @({d.get('x')},{d.get('y')})")
