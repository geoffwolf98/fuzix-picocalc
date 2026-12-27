#!/usr/bin/env python3
"""pack.py FOLDER: the headers and the libraries for the C compiler on the device,
in FOLDER/sys, and the list of all the files in FOLDER/files. See build.sh."""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(HERE + "/../..")
OUT = os.path.abspath(sys.argv[1])
SYS = OUT + "/sys"
CPU = ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft"]
# For other processors
NOT = {"6303", "6502", "6800", "68000", "6809", "68hc11", "8080", "8085", "8086", "armm4", "esp8266", "msp430x", "ns32k",
       "pdp11", "riscv32", "super8", "tms9995", "wrx6", "z8", "z80", "65c816", "armm0", "ee200", "ddpx16", "cpu6"}

def out(*a, **k):
    return subprocess.run(a, check=True, capture_output=True, text=True, **k).stdout

def tidy(path):
    """Only what the linker needs"""
    subprocess.run(["arm-none-eabi-objcopy", "--strip-unneeded"] + sum((["-R", s] for s in
        (".comment", ".ARM.attributes", ".ARM.exidx*", ".ARM.extab*", ".note*", ".rel.ARM.exidx*")), []) + [path], check=True)

def symbols(path):
    """For each object in a library: what it has and what it wants"""
    members, m = {}, None
    for l in out("arm-none-eabi-nm", "-g", "-P", path).splitlines():
        if l.endswith("]:"):
            m = l[l.rindex("[") + 1:-2]
            assert m not in members, "two of " + m
            members[m] = set(), set()
        elif l.strip():
            name, kind = l.split()[:2]
            members[m][kind in "Uwv"].add(name)
    return members

os.makedirs(SYS + "/lib", exist_ok=True)
files = []
for d, dirs, names in os.walk(ROOT + "/Library/include"):
    dirs[:] = sorted(x for x in dirs if d != ROOT + "/Library/include" or x not in NOT)
    r = os.path.relpath(d, ROOT + "/Library/include")
    for n in sorted(names):
        if n.endswith(".h"):
            files.append((os.path.join(d, n), os.path.normpath("include/" + r + "/" + n)))
for n in sorted(os.listdir(HERE + "/include")):
    files = [f for f in files if f[1] != "include/" + n] + [(HERE + "/include/" + n, "include/" + n)]

wanted = set()
for n in ("c", "m", "curses", "termcap", "readline"):
    t = "%s/lib/lib%s.a" % (SYS, n)
    shutil.copyfile("%s/Library/libs/lib%sarmm0.a" % (ROOT, n), t)
    tidy(t)
    for has, wants in symbols(t).values():
        wanted |= wants
    files.append((t, "lib/lib%s.a" % n))
# For drawing: Applications/graph
G = ROOT + "/Applications/graph/"
subprocess.run(["arm-none-eabi-gcc", *CPU, "-O2", "-w", "-mword-relocations", "-fno-builtin", "-fno-common", "-isystem", ROOT + "/Library/include",
    "-c", G + "graph.c", "-o", SYS + "/graph.o"], check=True)
t = SYS + "/lib/libgraph.a"
if os.path.exists(t):
    os.remove(t)
subprocess.run(["arm-none-eabi-ar", "rcs", t, SYS + "/graph.o"], check=True)
tidy(t)
for has, wants in symbols(t).values():
    wanted |= wants
files += [(t, "lib/libgraph.a"), (G + "graph.h", "include/graph.h"), (G + "rose.c", "lib/graph/rose.c")]
shutil.copyfile(ROOT + "/Library/libs/crt0_armm0.o", SYS + "/lib/crt0.o")
tidy(SYS + "/lib/crt0.o")
files.append((SYS + "/lib/crt0.o", "lib/crt0.o"))

# Of GCC's library only what a program can need: half of it is for types that
# are not in C, or not in this C
t = SYS + "/lib/libgcc.a"
gcc = out("arm-none-eabi-gcc", *CPU, "-print-libgcc-file-name").strip()
shutil.copyfile(gcc, t)
have = symbols(t)
wanted |= {s for has, _ in have.values() for s in has if s.startswith("__aeabi_") and "unwind" not in s}
keep = set()
while True:
    more = {m for m, (has, _) in have.items() if m not in keep and has & wanted}
    if not more:
        break
    keep |= more
    for m in more:
        wanted |= have[m][1]
subprocess.run(["arm-none-eabi-ar", "d", t] + sorted(set(have) - keep), check=True)
tidy(t)
subprocess.run(["arm-none-eabi-ranlib", t], check=True)
files.append((t, "lib/libgcc.a"))

made = set()
total = 0
P = ROOT + "/Kernel/platform/platform-rpipico"
with open(OUT + "/files", "w") as f:
    def put(src, dst, mode):
        global total
        d, n = os.path.split("/usr/" + dst)
        parts = d.split("/")
        for i in range(3, len(parts) + 1):
            p = "/".join(parts[:i])
            if p not in made and p not in ("/usr/bin", "/usr/lib"):
                made.add(p)
                f.write("mkdir %s\nchmod 0755 %s\n" % (p, p))
        f.write("cd %s\nbget %s\nchmod %s %s\n" % (d, os.path.relpath(src, P), mode, n))
        total += os.path.getsize(src)
    for src, dst in files:
        put(src, dst, "0644")
    for n in ("cpp", "cc0", "cc1", "cc2", "ld"):
        put(OUT + "/" + n, "lib/cc/" + n, "0755")
print("%d files, %d KB, of which libgcc.a %d KB" % (len(files) + 5, total // 1024, os.path.getsize(t) // 1024))
