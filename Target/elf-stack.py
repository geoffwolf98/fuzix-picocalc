"""elf-stack.py BYTES FILE...: writes in programs how much stack they need. ld has
an option for that, but it does nothing with a script like elfexe32.ld."""
import struct, sys
GNU_STACK = 0x6474E551
size = int(sys.argv[1])
if size < 1024 or size % 1024:
    sys.exit("a stack of %d bytes: not of whole KB" % size)
for name in sys.argv[2:]:
    with open(name, "r+b") as f:
        b = f.read()
        phoff, = struct.unpack_from("<I", b, 28)
        phsize, phnum = struct.unpack_from("<HH", b, 42)
        at = [o for o in range(phoff, phoff + phnum * phsize, phsize) if struct.unpack_from("<I", b, o)[0] == GNU_STACK]
        if b[:5] != b"\x7fELF\x01" or not at:
            sys.exit(name + ": has no place for the size of the stack")
        f.seek(at[0] + 20)          # p_memsz
        f.write(struct.pack("<I", size))
