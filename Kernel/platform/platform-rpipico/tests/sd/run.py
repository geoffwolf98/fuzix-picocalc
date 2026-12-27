#!/usr/bin/env python3
"""Makes FAT32 cards with mkfs.vfat and mtools, and compares what the kernel finds
under /sd with what was put there. Then damages them in many ways: it may find
nonsense, but has to come to an end and stay inside its memory.

run.py [SEEDS]"""
import os, random, re, subprocess, sys, tempfile, shutil
from concurrent.futures import ThreadPoolExecutor
here = os.path.dirname(os.path.abspath(__file__))
P = os.path.join(here, "../.."); K = os.path.join(P, "../.."); S = os.path.join(K, "../Standalone")
seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 150
env = dict(os.environ, MTOOLS_SKIP_CHECK="1", TZ="UTC", LC_ALL="C.UTF-8")
bad = 0
def fail(*a):
    global bad; bad += 1
    if bad < 12: print("FAIL", *a)
def run(*a):
    r = subprocess.run(a, env=env, capture_output=True, text=True, errors="replace")
    if r.returncode: sys.exit("%s: %s%s" % (a[0], r.stdout, r.stderr))
def build(w):
    cpu = open(K + "/cpu-armm0/cpu.h").read()
    cpu = "\n".join(l for l in cpu.split("\n") if "PRIMASK" not in l and "cpsi" not in l)
    open(w + "/cpu.h", "w").write(cpu.replace("uint32_t ps;", "uint32_t ps = 0;"))
    c = ["gcc", "-m32", "-funsigned-char", "-w", "-g", "-O1", "-fno-builtin", "-fno-stack-protector", "-no-pie", "-fno-pic",
        "-DTOTALMEM=256", "-DPICO_RP2350=1", "-I" + w, "-I" + P, "-I" + K + "/include", "-I" + K + "/cpu-armm0", "-I" + K + "/platform"]
    san = ["-fsanitize=address,undefined", "-fno-sanitize=alignment", "-fno-sanitize-recover=undefined"]
    objs = []
    # The rest of the kernel has harmless faults of its own: it copies 30 bytes of "."
    for d, extra, names in ((K, [], "filesys devio inode blk512 syscall_fs syscall_fs2 syscall_fs3 syscall_other"),
                            (P, san, "devfatfs fatfs fatimg"), (here, san, "sd none")):
        for x in names.split():
            objs.append("%s/%s.o" % (w, x)); run(*c, *extra, "-c", "-o", objs[-1], "%s/%s.c" % (d, x))
    run("gcc", "-m32", "-no-pie", *san, "-o", w + "/sd", *objs)
def summ(b):
    s = 0
    for c in b: s = (s * 31 + c) & 0xFFFFFFFF
    return s
def card(w, seed, spc, part):
    """A card, and what is on it: {path: (bytes, time)} with None for a folder"""
    r = random.Random(seed); img = "%s/card%d" % (w, seed); want = {}
    secs = max(66000 * spc, 70000) + 5000
    if part:
        with open(img, "wb") as f: f.truncate((secs + 2048) * 512)
        run("mkfs.vfat", "-F32", "-s", str(spc), "-S512", "-h2048", "--offset=2048", img, str(secs // 2))
        with open(img, "r+b") as f:
            f.seek(446); f.write(bytes([0, 0, 0, 0, 12, 0, 0, 0]) + (2048).to_bytes(4, "little") + secs.to_bytes(4, "little"))
            f.seek(510); f.write(b"\x55\xaa")
        at = img + "@@1M"
    else:
        with open(img, "wb") as f: f.truncate(secs * 512)
        run("mkfs.vfat", "-F32", "-s", str(spc), "-S512", img)
        at = img
    n = [0]
    def put(path, data):
        n[0] += 1; t = 1700000000 + r.randrange(40000000) * 2
        h = "%s/f%d" % (w + "/tmp%d" % seed, n[0]); os.makedirs(os.path.dirname(h), exist_ok=True)
        open(h, "wb").write(data); os.utime(h, (t, t))
        run("mcopy", "-m", "-i", at, h, "::" + path); want[path] = (data, t)
    def mkdir(path): run("mmd", "-i", at, "::" + path); want[path] = None
    junk = lambda k: r.randbytes(k)
    # Gaps, for files in pieces
    for i in range(12): put("/gap%d.bin" % i, junk(spc * 512 * r.randrange(1, 4)))
    for i in range(0, 12, 2):
        run("mdel", "-i", at, "::/gap%d.bin" % i); del want["/gap%d.bin" % i]
    put("/README.TXT", b"hello\n"); put("/big one.dat", junk(spc * 512 * 25 + 77))
    put("/config_ftp.conf", b"secret"); mkdir("/FUZIX"); put("/FUZIX/FUZIX.IMG", junk(3000))
    mkdir("/empty"); put("/nothing.txt", b""); put("/nothing2.txt", b"")
    mkdir("/deep"); mkdir("/deep/er"); mkdir("/deep/er/still"); put("/deep/er/still/x", b"x" * 513)
    put("/lower.txt", b"a"); put("/Mixed.Txt", b"b"); put("/no_ext", b"c"); put("/.hidden", b"d"); put("/a.tar.gz", junk(1024))
    put("/exactly thirty letters long.aa", junk(512)); put("/much longer than thirty letters, really.txt", junk(700))
    put("/thirteen.char", b"13"); put("/twenty six letters it.has1", b"26"); put("/caf\u00e9.txt", b"e")
    mkdir("/many")
    for i in range(r.randrange(20, 120)):
        put("/many/%s %d.txt" % ("name" * r.randrange(1, 6), i), junk(r.randrange(0, 900)))
        if r.random() < .15:
            p = [k for k in want if k.startswith("/many/")][0]; run("mdel", "-i", at, "::" + p); del want[p]
    return img, want
def seen(name): return "/sd/" + "/".join("".join(c if 32 <= ord(c) < 127 else "_" for c in x)[:30] for x in name.split("/")[1:])
def private(p): return p == "/config_ftp.conf" or p.startswith("/FUZIX")
def compare(w, seed, img, want, mode):
    root = "%s/root%d" % (w, seed); shutil.copy(w + "/new", root)
    r = subprocess.run([w + "/sd", root, img, "%o" % mode], capture_output=True, text=True, errors="replace")
    if r.returncode or not r.stdout.endswith("done\n"):
        return fail("card", seed, "\n".join(l for l in r.stdout.split("\n") if "BAD" in l) + r.stderr[:900])
    asroot, asuser = r.stdout.split("user\n")
    def lines(allowed):
        out = set()
        for p, v in want.items():
            m = 0o400 if private(p) else 0o400 | mode & 0o444
            if v is None:
                out.add("d %o %s" % (m | m >> 2, seen(p)))
                if not allowed(p): out.add("closed " + seen(p))
            elif allowed(os.path.dirname(p)):
                out.add("f %o %d %d %08x %s" % (m, len(v[0]), v[1], summ(v[0]) if allowed(p) else 0, seen(p)))
        return out
    others = mode & 4
    checks = [(asroot, lines(lambda p: True), "root"),
              (asuser, lines(lambda p: not private(p)) if others else {"closed /sd"}, "user")]
    for text, exp, who in checks:
        got = {l for l in text.split("\n") if l and l != "done" and not l.startswith("fp->")}
        for l in sorted(got ^ exp)[:5]: fail("card", seed, who, "found" if l in got else "missing", l)
def damage(w, img, seed):
    r = random.Random(seed); my = "%s/d%d" % (w, seed); root = my + "r"
    subprocess.run(["cp", "--sparse=always", img, my]); shutil.copy(w + "/new", root)
    with open(my, "r+b") as f:
        # Where something is: the first sectors of the FATs and of the data
        b = f.read(512)
        res = b[14] | b[15] << 8; fat = int.from_bytes(b[36:40], "little"); data = res + 2 * fat
        for _ in range(r.choice([1, 3, 20, 200])):
            k = r.random()
            s = (0 if k < .05 else res + r.randrange(3) if k < .4 else data + r.randrange(300))
            f.seek(s * 512); old = bytearray(f.read(512)); how = r.random(); o = r.randrange(512)
            if how < .4: old[o] ^= 1 << r.randrange(8)
            elif how < .6 and s >= res and s < data:
                old[o & ~3:(o & ~3) + 4] = r.choice([r.randrange(2, 400), 0, 1, 0x0FFFFFF7, r.getrandbits(28), 3]).to_bytes(4, "little")
            elif how < .8: old[o & ~31:(o & ~31) + 32] = r.randbytes(32)
            else: old[o & ~31 | r.choice([0, 11, 12, 13, 20, 21, 26, 27, 28, 31])] = r.randrange(256)
            f.seek(s * 512); f.write(old)
    try: r = subprocess.run([w + "/sd", root, my, "755", "q"], capture_output=True, text=True, errors="replace", timeout=60)
    except subprocess.TimeoutExpired: return fail("damaged", seed, "does not end")
    if r.returncode or "BAD" in r.stdout: fail("damaged", seed, r.stdout[-300:] + r.stderr[:700])
    os.unlink(my); os.unlink(root)
with tempfile.TemporaryDirectory() as w:
    build(w)
    with open(w + "/new", "wb") as f: f.truncate(1000 * 512)
    run(S + "/mkfs", w + "/new", "16", "1000")
    kinds = [(1, 1, 0, 0o755), (2, 1, 1, 0o755), (3, 8, 1, 0o700), (4, 2, 0, 0o755), (5, 64, 1, 0o755)]
    with ThreadPoolExecutor(6) as ex:
        cards = list(ex.map(lambda k: card(w, *k[:3]), kinds))
        list(ex.map(lambda x: compare(w, x[0][0], *x[1], x[0][3]), zip(kinds, cards)))
        list(ex.map(lambda s: damage(w, cards[(0, 3)[s & 1]][0], 1000 + s), range(seeds)))
    print("%d cards, %d files and folders, %d times damaged, %d failed" % (len(kinds), sum(len(c[1]) for c in cards), seeds, bad))
sys.exit(bad != 0)
