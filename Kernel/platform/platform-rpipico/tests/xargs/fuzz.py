#!/usr/bin/env python3
"""xargs with random names and limits: every name comes out once, in the right order, no
run is over a limit, and no run could have taken the next name as well."""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__))
seed = int(sys.argv[1]) if len(sys.argv) > 1 else 1; rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 400
def one(n):
    r = random.Random(seed * 100000 + n); top = r.choice([1, 5, 30, 63, 64, 65, 128, 300, 480, 3900])
    names = ["".join(r.choices("abcxyz/._-0123", k=r.randint(1, top))) for _ in range(r.choice([0, 1, 19, 20, 21, 40, r.randint(2, 150), r.randint(480, 1300)]))]
    inp = r.choice(["", " ", "\n\n"]) + "".join(x + r.choice(["\n", " ", "\t", "\n\n", " \t\n"]) for x in names)
    if r.random() < .3: inp = inp.rstrip()
    most, size, opt = 500, 4000, []
    if r.random() < .4: most = r.choice([r.randint(1, 30), r.randint(400, 600)]); opt += ["-n", str(most)]
    if r.random() < .4: size = r.choice([r.randint(20, 600), r.randint(600, 4500)]); opt += ["-s", str(size)]
    most = min(most, 500); size = min(size, 4000); fixed = ["./cmd"] + ["-x"] * r.randint(0, 5)
    base = sum(len(x) + 1 for x in fixed); big = [x for x in names if base + len(x) + 1 > size]
    p = subprocess.run(["./x", *opt, *fixed], input=inp, capture_output=True, text=True, cwd=W)
    runs = [l.split(" ")[len(fixed) - 1:] for l in p.stdout.splitlines()]; got = [x for l in runs for x in l]
    want = names[:names.index(big[0])] if big else names
    why = None
    if "Sanitizer" in p.stderr or p.returncode < 0: why = p.stderr[-1500:]
    elif p.returncode != bool(big): why = "ends with %d" % p.returncode
    elif got != want: why = "%d names, not %d" % (len(got), len(want))
    for i, l in enumerate(runs):
        use = base + sum(len(x) + 1 for x in l)
        if len(l) > most or use > size: why = "over the limit"
        if i + 1 < len(runs) and len(l) < most and use + len(runs[i + 1][0]) + 1 <= size: why = "too few in a run"
    return why and (n, opt, len(names), why)
with tempfile.TemporaryDirectory() as W:
    subprocess.run(["cc", "-w", "-g", "-fsanitize=address,undefined", "-o", W + "/x", H + "/../../../../../Applications/util/xargs.c"], check=True)
    open(W + "/c.c", "w").write('#include <stdio.h>\nint main(int c, char **v) { for (int i = 1; i < c; i++) printf(i > 1 ? " %s" : "%s", v[i]); puts(""); return 0; }')
    subprocess.run(["cc", "-o", W + "/cmd", W + "/c.c"], check=True)
    with ThreadPoolExecutor(6) as ex: bad = [x for x in ex.map(one, range(rounds)) if x]
for x in bad[:5]: print("FAIL round %d %s, %d names: %s" % x)
print("xargs: %d random rounds, %d bad" % (rounds, len(bad))); sys.exit(bool(bad))
