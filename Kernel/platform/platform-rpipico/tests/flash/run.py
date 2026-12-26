#!/usr/bin/env python3
"""Programs that run from the flash: does the kernel find them, start them, and
take the file on the disk when the flash has another version?"""
import os, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
P, R = HERE + "/../..", HERE + "/../../../../.."
sys.path.insert(0, P)
sys.dont_write_bytecode = True
import flashprogs
CPU = "-mcpu=cortex-m33 -mthumb -mfloat-abi=soft -fno-strict-aliasing".split()

def sh(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode:
        sys.exit(" ".join(a) + "\n" + r.stdout + r.stderr)
    return r.stdout

def main():
    bad = 0
    with tempfile.TemporaryDirectory() as W:
        s = open(P + "/misc.c").read()
        a = s.index("usize_t valaddr(")
        open(W + "/valaddr.inc", "w").write(s[a:s.index("/* vim", a)])
        sh("arm-none-eabi-gcc", *CPU, "-Os", "-mgeneral-regs-only", "-std=gnu11", "-w", "-ffunction-sections", "-DTOTALMEM=336", "-DPICO_RP2350=1",
           "-I" + W, "-I" + P, "-I" + P + "/../../include", "-I" + P + "/../../cpu-armm0", "-nostartfiles", "--specs=nosys.specs", "-Wl,--gc-sections",
           "-T", P + "/tests/qemu/link.ld", HERE + "/test.c", P + "/flashprog.c", P + "/elf.c", P + "/../../syscall_execelf32.c",
           P + "/../../syscall_exec.c", P + "/../../usermem.c", "-o", W + "/kernel")
        sh("arm-none-eabi-gcc", *CPU, "-mword-relocations", "-Os", "-w", "-fno-builtin", "-isystem", R + "/Library/include", "-c", HERE + "/hello.c", "-o", W + "/hello.o")
        lib = os.path.dirname(sh("arm-none-eabi-gcc", *CPU, "-print-libgcc-file-name").strip())
        sh("sh", R + "/Target/ld-relocs.sh", R + "/Library/libs/crt0_armm0.o", W + "/hello.o", "-o", W + "/hello.debug", "-L" + R + "/Library/libs", "-lcarmm0",
           "-pie", "-static", "-no-dynamic-linker", "-z", "max-page-size=4", "-L" + lib, "-lgcc", "-T", R + "/Library/elfexe32.ld", "--no-export-dynamic")
        sh("arm-none-eabi-strip", "-o", W + "/hello", W + "/hello.debug")
        plain = open(W + "/hello", "rb").read()
        load = flashprogs.Elf(W + "/kernel").symbol("progbase") + flashprogs.UDATA
        so = sys.stdout
        sys.stdout = open(os.devnull, "w")
        flash = flashprogs.block([W + "/hello"], load)
        elsewhere = flashprogs.block([W + "/hello"], load + 4096)
        sys.stdout = so
        marked = open(W + "/hello", "rb").read()
        other = bytearray(marked); other[12] ^= 1
        hurt = bytearray(flash); hurt[-9] ^= 4

        def run(file, inside):
            open(W + "/file", "wb").write(struct.pack("<I", len(file)) + file)
            open(W + "/flash", "wb").write(inside)
            r = subprocess.run(["qemu-system-arm", "-M", "mps2-an505", "-nographic", "-semihosting", "-kernel", W + "/kernel",
                "-device", "loader,file=%s/file,addr=0x38180000,force-raw=on" % W, "-device", "loader,file=%s/flash,addr=%#x,force-raw=on" % (W, flashprogs.FLASH)],
                stdin=subprocess.DEVNULL, capture_output=True, timeout=40)
            return (r.stdout + r.stderr[:600]).decode("latin1").replace("\r", "")
        works = "constant\nhello last two 42 5 0 AC\n"
        if os.getenv("KEEP"):
            subprocess.run(["cp", "-r", W, os.getenv("KEEP")])
        def check(what, out, flashed, message, missed):
            """All three starts have to be the same"""
            nonlocal bad
            ok = out.count(works) == 3 and out.count("exit 7") == 3 and out.count("code in flash") == (3 if flashed else 0)
            ok = ok and out.count("another version") == missed and message in out and "read kernel 0\n" in out and "write flash 0\n" in out
            ok = ok and ("hello3\n" in out) == flashed and (out.count("from the card 52\n") == 3) == flashed
            if flashed:
                ok = ok and "read flash 16\n" in out and "read past the end 4\n" in out
            if not ok:
                bad += 1
                print("FAIL %s:\n%s" % (what, out))
        check("in the flash", run(marked, flash), True, "programs in flash", 0)
        check("another version", run(bytes(other), flash), False, "programs in flash", 1)
        check("without a mark", run(plain, flash), False, "programs in flash", 0)
        check("nothing in the flash", run(marked, b"\xff" * 4096), False, "", 1)
        check("damaged", run(marked, bytes(hurt)), False, "damaged", 1)
        check("for another kernel", run(marked, elsewhere), False, "another kernel", 1)
        flashprogs.stamp(W + "/hello", clear=True)
        if open(W + "/hello", "rb").read() != plain:
            bad += 1
            print("FAIL: taking the mark off again")
        # The .uf2 file
        k = b"".join(struct.pack("<8I", 0x0A324655, 0x9E5D5157, 0x2000, 0x10000000 + 256 * i, 256, i, 3, 0xE48BFF59) + bytes([i]) * 476 + struct.pack("<I", 0x0AB16F30) for i in range(3))
        u = flashprogs.add_uf2(k, flash, flashprogs.FLASH)
        h = [struct.unpack_from("<8I", u, o) for o in range(0, len(u), 512)]
        n = len(h)
        # Block after block, or the loader says "Bad UF2 file"
        if [x[3] for x in h] != [0x10000000 + 256 * i for i in range(n)] or [x[5] for x in h] != list(range(n)) or {x[6] for x in h} != {n} or b"".join(u[o + 32:o + 288] for o in range(0, len(u), 512))[flashprogs.FLASH - 0x10000000:][:len(flash)] != flash:
            bad += 1
            print("FAIL: .uf2 file")
    print("8 checks, %d bad" % bad)
    return bad != 0

sys.exit(main())
