#!/usr/bin/env python3
"""The C compiler for the device, on an emulated processor. Each of its programs runs
there as cc would start it, and then the program that they made. Build utils first.
run.py -n writes what is expected again, from programs that GCC made."""
import concurrent.futures, os, subprocess, sys, tempfile, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE + "/../arm")
import run
ROOT = os.path.normpath(HERE + "/../../../../..")
CC = os.path.normpath(HERE + "/../../utils/cc-build")
LIB = ROOT + "/Library"
ROSE = 0x793e5173	# the picture that rose.c ends with
PROGRAMS = {"language": ["language"], "macros": ["macros"], "numbers": ["numbers"], "two": ["two-a", "two-b"]}

# What has to end with a message and not with a crash. {} is something many times.
WRONG = [
    ("int main(void) { return foo; }", "x.c:1: error: unknown name 'foo'"),
    ("int main(void) { return 1 }", 'x.c:1: error: expected ";"'),
    ("int main(void) { int i; i.x = 1; return 0; }", "x.c:1: error:"),
    ("int main(void) { return 0;", "x.c:"),
    ('char *s = "abc', "error: no end of string"),
    ("int a; /* no end", "No end of comment"),
    ("#if 1 /* no end", "No end of comment"),
    ("struct s { struct s a; } b;", "error: struct in itself"),
    ("struct s a = { 1 };", "error:"),
    ("int f(a, b) int a; char c; { return a; }", "error: bad argument"),
    ('#include "x.c"', "x.c"),
    ("int f(int a) { return " + "(" * 3000 + "a" + ")" * 3000 + "; }", "too complex"),
    ("int f(int a) { " + "{" * 3000 + "a++;" + "}" * 3000 + " return a; }", "too complex"),
    ("int f(int a) { " + "if (a) " * 3000 + "a++; return a; }", "too complex"),
    ("int " + "(" * 3000 + "a" + ")" * 3000 + ";", "too complex"),
    ("int f(int a) { return " + "f(" * 3000 + "a" + ")" * 3000 + "; }", "too complex"),
    ("#if " + "(" * 3000 + "1" + ")" * 3000 + "\n#endif", "too complex"),
    ("int nothing(void); int main(void) { return nothing(); }", "ld: nothing is not defined"),
    ("int main(void) { return 0; } int puts(const char *s) { return 0; } int putchar; int x; int printf;", None),
]

def step(d, program, args, i=None, o=None):
    """The output on the terminal, or an exception with it"""
    text, code, _ = run.run(CC + "/" + program, args, limit=50, files=(i, o), cwd=d)
    text = text.decode("latin1")
    if code != 0:
        raise RuntimeError(text if isinstance(code, int) else "%s %s: %s" % (program, code, text))
    return text

def make(d, sources):
    """The program, as cc makes it"""
    text = ""
    for s in sources:
        a = ["-D__STDC__=1", "-D__FCC__", "-D__ARM_EABI__", "-D__FUZIX__", "-Iinc1", "-Iinc2", "-Iinc3", s + ".c"]
        text += step(d, "cpp", a, None, d + "/i") + step(d, "cc0", ["names"], d + "/i", d + "/t")
        text += step(d, "cc1", ["names"], d + "/t", d + "/i") + step(d, "cc2", ["names"], d + "/i", d + "/" + s + ".o")
    text += step(d, "ld", ["-Llib", "lib/crt0.o"] + [s + ".o" for s in sources] + ["-o", "out", "-lgraph", "-lm", "-lc", "-lgcc"])
    if text:
        raise RuntimeError(text)
    return d + "/out"

def make_gcc(d, sources):
    cpu = ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft", "-mword-relocations"]
    subprocess.run(["arm-none-eabi-gcc", "-w", "-O1", "-fwrapv", "-fno-builtin", "-I" + LIB + "/include", "-c"] + cpu + [s + ".c" for s in sources], cwd=d, check=True)
    gcc = os.path.dirname(subprocess.check_output(["arm-none-eabi-gcc", "-print-libgcc-file-name"] + cpu, text=True))
    subprocess.run(["arm-none-eabi-ld", LIB + "/libs/crt0_armm0.o"] + [s + ".o" for s in sources] + ["-o", "out", "-L" + LIB + "/libs",
        "-lmarmm0", "-lcarmm0", "-L" + gcc, "-lgcc", "-pie", "-static", "-no-dynamic-linker", "-z", "max-page-size=4",
        "-T", LIB + "/elfexe32.ld", "--no-export-dynamic"], cwd=d, check=True)
    return d + "/out"

def folder(top, name):
    d = top + "/" + name
    os.mkdir(d)
    for n, to in ("inc1", ROOT + "/Applications/cc/include"), ("inc2", LIB + "/include"), ("inc3", ROOT + "/Applications/graph"), ("lib", CC + "/sys/lib"):
        os.symlink(to, d + "/" + n)
    for n in os.listdir(HERE):
        if n.endswith((".c", ".h")):
            os.symlink(HERE + "/" + n, d + "/" + n)
    return d

def program(top, name, how):
    try:
        text, code, _ = run.run(how(folder(top, name), PROGRAMS[name]), [], limit=30)
    except RuntimeError as e:
        text, code = str(e).encode("latin1"), "not made"
    return "--- %s\n%s[%s]\n" % (name, text.decode("latin1").replace("\r", ""), code)

def wrong(top, n):
    source, want = WRONG[n]
    d = folder(top, "wrong%d" % n)
    with open(d + "/x.c", "w") as f:
        f.write(source + "\n")
    try:
        make(d, ["x"])
        got = None
    except RuntimeError as e:
        got = str(e)
    if (got is None) != (want is None) or want and (want not in got or "crashed" in got or "too long" in got):
        return "%r: wanted %r, got %r" % (source[:70], want, got and got[:300])

def drawing(top):
    """The example for the drawing library, and what is on the display when it ends"""
    d = folder(top, "drawing")
    os.symlink(ROOT + "/Applications/graph/rose.c", d + "/rose.c")
    out = make(d, ["rose"])
    run.big = True
    text, code, _ = run.run(out, [], b"\0q", limit=30, tty=True, cwd=d)
    if code != 0 or not os.path.exists(d + "/screen.ppm"):
        return "drawing: %r [%s]" % (text, code)
    b = open(d + "/screen.ppm", "rb").read()
    if os.environ.get("KEEP"):
        open(os.environ["KEEP"] + "/rose.ppm", "wb").write(b)
    if zlib.crc32(b) != ROSE:
        return "drawing: another picture, %#x" % zlib.crc32(b)

def main():
    new = sys.argv[1:] == ["-n"]
    run.build()
    with tempfile.TemporaryDirectory() as top, concurrent.futures.ThreadPoolExecutor(6) as ex:
        out = "".join(ex.map(lambda n: program(top, n, make_gcc if new else make), PROGRAMS))
        if new:
            open(HERE + "/expected", "w").write(out)
            return 0
        bad = [b for b in ex.map(lambda n: wrong(top, n), range(len(WRONG))) if b]
        bad += filter(None, [drawing(top)])
    if out != open(HERE + "/expected").read():
        bad.append("not as expected:\n" + out)
    print("\n".join(bad))
    print("%d programs, %d wrong ones, %d bad" % (len(PROGRAMS), len(WRONG), len(bad)))
    return bad != []

if __name__ == "__main__":
    sys.exit(main())
