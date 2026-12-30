#!/usr/bin/env python3
"""Run the real ARM programs of the image on an emulated Cortex-M33, in the
memory that FUZIX would give them. Needs qemu-system-arm. Build first.

run.py                     all the tests
run.py PROGRAM [ARG...]    one program, with standard input
run.py --tty PROGRAM ...   the same, as if that was typed on a keyboard
run.py --big ...           with 320 KB of memory, also for a small program
run.py --flash ...         its code in the flash, where nothing can be written, as
                           flashprogs.py puts it there
"""
import concurrent.futures, os, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
P = HERE + "/../.."
BASE, JOB = 0x38010000, 0x38080000
SPACE = 65536 - 1536                    # PROGSIZE in config.h
BIG = 320 * 1024 - 1536                 # what a larger program can get
sys.path.insert(0, P)
sys.dont_write_bytecode = True
import flashprogs
in_flash = big = False
W = tempfile.TemporaryDirectory()

def build():
    subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft", "-Os", "-w", "-ffreestanding",
        "-nostdlib", "-T", P + "/tests/qemu/link.ld", HERE + "/runner.c", "-o", W.name + "/runner"], check=True)

def load(path, args, inp, tty=False, files=None):
    """As in syscall_execelf32.c"""
    f = open(path, "rb").read()
    entry, phoff = struct.unpack_from("<II", f, 24)
    phsize, phnum = struct.unpack_from("<HH", f, 42)
    space = SPACE if len(f) < 60000 and not files and not big else BIG
    m = bytearray(b"\xA5" * space)
    if in_flash:
        text, data, at, end, entry = flashprogs.place(path, flashprogs.FLASH, BASE)
        m[at:end] = data.ljust(end - at, b"\0")
        return start(m, end, end, path, args, inp, tty, entry - BASE & 0xFFFFFFFF, files) + (text,)
    dyn = None
    for i in range(phnum):
        t, off, va, _, fsz, msz, flags, _ = struct.unpack_from("<8I", f, phoff + i * phsize)
        if t == 2: dyn = va
        if t == 1:
            m[va:va + msz] = f[off:off + fsz].ljust(msz, b"\0")
    top = (dyn + 3 & ~3) + (flashprogs.stack(path) or 4096)
    assert top < space, "too big"
    tags = {}
    p = dyn
    while struct.unpack_from("<I", m, p)[0]:
        k, v = struct.unpack_from("<II", m, p)
        tags[k] = v
        p += 8
    for r in range(tags.get(17, 0), tags.get(17, 0) + tags.get(18, 0), 8):
        o, info = struct.unpack_from("<II", m, r)
        assert info & 255 == 23
        struct.pack_into("<I", m, o, struct.unpack_from("<I", m, o)[0] + BASE & 0xFFFFFFFF)
    return start(m, dyn, dyn, path, args, inp, tty, entry, files) + (b"",)

def start(m, dyn, top, path, args, inp, tty, entry, files):
    space = len(m)
    says = flashprogs.stack(path)       # it is held to that, as in protect.c
    top = (top + 3 & ~3) + (says or 4096)
    assert top < space, "too big"
    m[dyn:top] = b"\xA5" * (top - dyn)   # to see how much is used
    p = top - 4
    def put(l):
        nonlocal p
        ptr = []
        for s in l:
            b = s.encode("latin1") + b"\0"
            p -= len(b); m[p:p + len(b)] = b; ptr.append(BASE + p)
        p &= ~3
        p -= 4 * len(ptr) + 4
        struct.pack_into("<%dI" % (len(ptr) + 1), m, p, *ptr, 0)
        return p
    argv = put([os.path.basename(path)] + args)
    put(["PATH=/bin", "TZ=UTC"] + ["TERM=" + t for t in [os.environ.get("RUN_TERM")] if t])
    p -= 8
    struct.pack_into("<II", m, p, len(args) + 1, BASE + argv)
    names, at = b"", []
    for f in files or (None, None):
        at.append(JOB + 40 + len(inp) + len(names) if f else 0)
        names += f.encode() + b"\0" if f else b""
    head = struct.pack("<10I", BASE + entry & 0xFFFFFFFF, BASE + p, BASE + top, BASE + space, len(inp), BASE + dyn, (BASE + dyn + 7 & ~7) if says else 0, tty, *at)
    return bytes(m), head + inp + names

def run(path, args, inp=b"", limit=40, tty=False, files=None, cwd=None):
    """files: names for the standard input and output, or None for each. Returns the output, the exit code (or what went wrong), and how many
    bytes of its stack were never used"""
    m, job, text = load(path, args, inp, tty, files)
    with tempfile.TemporaryDirectory(dir=W.name) as d:
        open(d + "/m", "wb").write(m); open(d + "/j", "wb").write(job)
        flash = []
        if text:
            open(d + "/f", "wb").write(text)
            flash = ["-device", "loader,file=%s/f,addr=%#x,force-raw=on" % (d, flashprogs.FLASH)]
        try:
            r = subprocess.run(["qemu-system-arm", "-M", "mps2-an505", "-nographic", "-semihosting", "-kernel", W.name + "/runner",
                "-device", "loader,file=%s/m,addr=%#x,force-raw=on" % (d, BASE), "-device", "loader,file=%s/j,addr=%#x,force-raw=on" % (d, JOB)] + flash,
                stdin=subprocess.DEVNULL, capture_output=True, timeout=limit, cwd=cwd)
        except subprocess.TimeoutExpired:
            return b"", "took too long", 0
    o = r.stdout + r.stderr
    i = o.rfind(b"\n@@")
    if i < 0:
        return o, "no result", 0
    kind, v = o[i + 3:i + 4], int(o[i + 4:i + 12], 16)
    return o[:i], v & 255 if kind == b"x" else "crashed at %x" % (v - BASE), v >> 8

def awk_tests():
    """The programs of tests/awk that need no files and no other programs"""
    inp = open(P + "/tests/awk/in", "rb").read()
    for t in open(P + "/tests/awk/expected", encoding="latin1").read().split("--- ")[1:]:
        prog, rest = t.split("\n", 1)
        if '"sort"' in prog or "| getline" in prog or "/dev/stderr" in prog or "systime" in prog or "FILENAME" in prog:
            continue
        out, code = rest.rsplit("=", 1)
        yield prog, inp, out, int(code)

def main():
    global in_flash, big
    build()
    if sys.argv[1:2] == ["--big"]:
        big = True
        del sys.argv[1]
    if sys.argv[1:2] == ["--flash"]:
        in_flash = True
        del sys.argv[1]
    tty = sys.argv[1:2] == ["--tty"]
    if tty:
        del sys.argv[1]
    if len(sys.argv) > 1:
        o, code, left = run(sys.argv[1], sys.argv[2:], b"" if sys.stdin.isatty() else sys.stdin.buffer.read(), tty=2 if os.environ.get("RUN_SSH") else tty)
        sys.stdout.buffer.write(o)
        print("[%s, %d of the %d bytes of stack never used]" % (code, left, flashprogs.stack(sys.argv[1]) or 4096), file=sys.stderr)
        return code != 0
    A = P + "/utils/awk/awk"
    jobs = list(awk_tests())
    deep = 'function f(n) { return n ? 1 + f(n - 1) : sprintf("%%.3f", 0.5) + 0 } BEGIN { print f(%d) }'
    with concurrent.futures.ThreadPoolExecutor(4) as ex:
        got = list(ex.map(lambda j: run(A, [j[0]], j[1]), jobs))
        nest = list(ex.map(lambda n: run(A, [deep % n]), range(1, 41, 3)))
        # Fill the memory: it has to say so, not crash
        full = run(A, ['BEGIN { while (1) a[i++] = "some text " i }'])
    bad = 0
    for (prog, _, out, code), (o, c, _) in zip(jobs, got):
        o = o.decode("latin1").replace("\r", "")
        if o != out or c != code:
            bad += 1
            print("FAIL %s\n wanted %r =%s\n got    %r =%s" % (prog, out, code, o, c))
    # How many different words can it count?
    lo, hi = 1, 2000
    while hi - lo > 1:
        n = (lo + hi) // 2
        o, c, _ = run(A, ['{ n[$1]++ } END { for (w in n) c++; print c }'], b"".join(b"word%d\n" % i for i in range(n)))
        lo, hi = (n, hi) if c == 0 and o == b"%d\n" % n else (lo, n)
    if lo < 100:
        bad += 1
    most = 0
    for n, (o, c, _) in zip(range(1, 41, 3), nest):
        if c == 0 and o == b"%g\n" % (n + 0.5):
            most = n
        elif c != 2 or b"too deeply" not in o and b"out of memory" not in o:
            bad += 1
            print("FAIL %d levels: %r =%s" % (n, o, c))
    if full[1] != 2 or b"memory" not in full[0]:
        bad += 1
        print("FAIL out of memory:", full)
    print("%d awk programs, %d bad, functions work %d deep, counts %d words" % (len(jobs), bad, most, lo))
    return bad != 0

if __name__ == "__main__":
    sys.exit(main())
