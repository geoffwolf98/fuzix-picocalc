#!/usr/bin/env python3
"""Every function that math.h declares has to be in the library, and to give what the
one of this computer gives, but for the last bits."""
import collections, os, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.normpath(H + "/../../../../..")
CPU = ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft"]
G = os.path.dirname(subprocess.check_output(["arm-none-eabi-gcc", *CPU, "-print-libgcc-file-name"], text=True).strip())
def build(src, out, *opt):
    r = subprocess.run(["arm-none-eabi-gcc", *CPU, "-mword-relocations", "-Os", "-w", "-fno-builtin", "-isystem", R + "/Library/include", *opt, "-c", src, "-o", out + ".o"], capture_output=True, text=True)
    if r.returncode: return r.stderr
    L = R + "/Library/libs"
    return subprocess.run(["arm-none-eabi-ld", L + "/crt0_armm0.o", out + ".o", "-o", out, "-L" + L, "-lmarmm0", "-lcarmm0", "-lmarmm0", "-lcarmm0", "-pie", "-static",
        "-no-dynamic-linker", "-z", "max-page-size=4", "-L" + G, "-lgcc", "-T", R + "/Library/elfexe32.ld", "--no-export-dynamic"], capture_output=True, text=True).stderr
def number(kind, bits):
    return struct.unpack(">d" if kind == "d" else ">f", bytes.fromhex(bits))[0]
def away(kind, a, b):
    """how many steps of the last bit"""
    x, y = number(kind, a), number(kind, b)
    if x != x or y != y: return 0 if x != x and y != y else 1e9
    top = 1 << (len(a) * 4 - 1); i, j = int(a, 16), int(b, 16)
    return abs((top - i if i >= top else i) - (top - j if j >= top else j))
bad = 0
with tempfile.TemporaryDirectory() as W:
    head = open(R + "/Library/include/math.h").read(); head = re.sub(r"#else\s+extern int __isinf.*?#endif", "#endif", head, flags=re.S)
    names = sorted(set(re.findall(r"^\s*extern\s+(?:double|float|int|long)\s+(\w+)\s*\(", head, re.M)))
    def link(n):
        open(f"{W}/{n}.c", "w").write(f"extern int {n}(); int main(void) {{ return (int)(long){n}; }}")
        return n, build(f"{W}/{n}.c", f"{W}/{n}")
    with ThreadPoolExecutor(6) as ex:
        for n, e in ex.map(link, names):
            if e: bad += 1; print("missing:", n, *re.findall(r"undefined reference to `(\w+)'", e))
    e = build(H + "/maths.c", W + "/maths")
    if e: print(e[-1500:]); sys.exit(1)
    subprocess.run(["cc", "-DHOST", "-w", "-O0", "-fno-builtin", H + "/maths.c", "-o", W + "/host", "-lm"], check=True)
    ours = subprocess.run([sys.executable, H + "/../arm/run.py", "--big", W + "/maths"], stdin=subprocess.DEVNULL, capture_output=True, text=True).stdout.replace("\r", "").split("\n")
    want = subprocess.check_output([W + "/host"], text=True).split("\n")
n = 0; worst = collections.Counter()
if "end" not in ours: bad += 1; print("it stopped after", ours[-3:])
for a, b in zip(ours, want):
    if a == b or not b[:2] in ("d ", "f "): n += b[:2] in ("d ", "f "); continue
    n += 1; *p, x = a.split(" "); *q, y = b.split(" "); k = q[0]
    if p != q: bad += 1; print("not the same line:", a, "/", b); break
    # near a zero of these a tiny error is many steps: look at the size of it
    s = away(k, x, y); small = q[1] in ("j0", "j1", "jn", "y0", "y1", "yn", "lgamma", "tgamma", "pow") and abs(number(k, x) - number(k, y)) <= (1e-14 if k == "d" else 1e-6) * max(1, abs(number(k, y)))
    worst[q[1] + " " + k] = max(worst[q[1] + " " + k], s)
    if s > 4 and not small: bad += 1; print("FAIL", *q[1:], ": %.17g, not %.17g" % (number(k, x), number(k, y)))
print("maths: %d functions in the library, %d values, %d bad" % (len(names), n, bad)); print("furthest:", *("%s %d" % x for x in worst.most_common(6)))
sys.exit(bad != 0)
