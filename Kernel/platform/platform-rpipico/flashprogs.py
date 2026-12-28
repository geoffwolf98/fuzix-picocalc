#!/usr/bin/env python3
"""Put programs in the flash, behind the kernel: make flashprogs

flashprogs.py KERNEL.elf KERNEL.uf2 OUT.uf2 [PROGRAM...]

Links each program again, in effect: its code to where it will be in the flash
and its data to where FUZIX has it in memory. That needs PROGRAM.relocs, from
Target/ld-relocs.sh. The PROGRAM files get a mark in their header by which the
kernel knows that it has the same (flashprog.c, and flashprog.h has the numbers).
"""
import hashlib, os, struct, sys

FLASH, FLASH_END = 0x10070000, 0x10400000
MAGIC, MOST = 0x31504C46, 64
UDATA = 1536                # UDATA_SIZE in config.h
STAMP, STAMP_SIZE = 9, 7
HEAD, ENTRY = "<5I", "<8s16s7I"     # struct flash_dir and struct flash_prog
ABS32, REL32, THM_CALL, RELATIVE, THM_JUMP24, PREL31, NONE = 2, 3, 10, 23, 30, 42, 0

class Elf:
    def __init__(self, path):
        self.path, self.b = path, open(path, "rb").read()
        if self.b[:4] != b"\x7fELF":
            sys.exit(path + ": not a program")
        self.entry, self.phoff, shoff = struct.unpack_from("<III", self.b, 24)
        self.phnum, _, shnum, shstr = struct.unpack_from("<4H", self.b, 44)
        self.ph = [struct.unpack_from("<8I", self.b, self.phoff + 32 * i) for i in range(self.phnum)]
        self.sh = [struct.unpack_from("<10I", self.b, shoff + 40 * i) for i in range(shnum)]
        self.names = [self.text(self.sh[shstr][4] + s[0]) for s in self.sh]
        self.sym = []
        for s in self.sh:
            if s[1] == 2:
                for o in range(s[4], s[4] + s[5], 16):
                    n, v, _, _, _, sec = struct.unpack_from("<IIIBBH", self.b, o)
                    self.sym.append((self.text(self.sh[s[6]][4] + n), v, sec))
    def text(self, o):
        return self.b[o:self.b.index(b"\0", o)].decode()
    def symbol(self, name):
        for n, v, _ in self.sym:
            if n == name:
                return v
        sys.exit("%s: no %s" % (self.path, name))

def place(path, flash, progload):
    """The code for this address in the flash, and the data for that memory.
    Returns text, data, data_at, top, entry"""
    def no(why, *a):
        sys.exit("%s can not go in the flash: %s" % (path, why % a))
    e, d = Elf(path), None
    if not os.path.exists(path + ".relocs"):
        no("there is no %s.relocs", path)
    d = Elf(path + ".relocs")
    loads = [p for p in e.ph if p[0] == 1]
    dyn = [p for p in e.ph if p[0] == 2][0]
    if len(loads) != 3 or loads[0][2] != 0 or loads[2][2] != dyn[2]:
        no("it is not laid out as elfexe32.ld does")
    T, D = loads[0], loads[1]
    text = bytearray(e.b[T[1]:T[1] + T[4]])
    data = bytearray(e.b[D[1]:D[1] + D[4]])
    # The same program as the one with the names in it?
    for a, b in zip([p for p in d.ph if p[0] == 1][:2], (text, data)):
        if d.b[a[1]:a[1] + len(b)] != b:
            no("%s.relocs is of another one", path)
    # As far as it was from a multiple of 16
    at = D[2] % 16
    shift = D[2] - at
    top = dyn[2]
    def region(sec):
        """0 code, 1 data, None: a number, not an address"""
        if sec == 0 or sec == 0xFFF1:
            return None
        if sec >= 0xFF00 or not d.sh[sec][2] & 2:
            no("address in section %x", sec)
        a = d.sh[sec][3]
        return 0 if a < T[2] + T[5] and not (a == D[2] and d.names[sec] != ".ARM.exidx") else 1
    new = [flash, (progload - shift) & 0xFFFFFFFF]
    def word(a):
        b, o = (text, a) if a < T[4] else (data, a - D[2])
        if o < 0 or o + 4 > len(b):
            no("address to change at %x", a)
        return b, o
    done = set()
    for i, s in enumerate(d.sh):
        if s[1] != 9 or not d.names[i].startswith(".rel.") or d.names[i] == ".rel.dyn" or not d.sh[s[7]][2] & 2:
            continue
        here = region(s[7])
        for o in range(s[4], s[4] + s[5], 8):
            a, info = struct.unpack_from("<II", d.b, o)
            kind, (name, value, sec) = info & 255, d.sym[info >> 8]
            to = region(sec)
            if kind == NONE:
                continue
            if kind == ABS32:
                if to is None:
                    continue
                b, p = word(a)
                v = struct.unpack_from("<I", b, p)[0]
                struct.pack_into("<I", b, p, v + new[to] & 0xFFFFFFFF)
                done.add(a)
            elif kind in (THM_CALL, THM_JUMP24, REL32, PREL31):
                if to != here and not (to is None and value == 0):
                    no("%s is used from too far away at %x", name, a)
            elif kind != 40:            # V4BX
                no("relocation %d at %x", kind, a)
    # Are those all that the kernel would change?
    rel = [s for s, n in zip(d.sh, d.names) if n == ".rel.dyn"][0]
    want = set()
    for o in range(rel[4], rel[4] + rel[5], 8):
        a, info = struct.unpack_from("<II", d.b, o)
        if info & 255 != RELATIVE:
            no("relocation %d", info & 255)
        want.add(a)
    if want != done:
        no("%d addresses are not in %s.relocs", len(want ^ done), path)
    return bytes(text), bytes(data), at, top - shift, e.entry + flash

GNU_STACK = 0x6474E551
def stack(path):
    """What the program says that it needs of stack, 0 if it says nothing"""
    n = [p[5] or 4096 for p in Elf(path).ph if p[0] == GNU_STACK]
    if n and (n[0] % 1024 or n[0] > 255 * 1024):
        sys.exit("%s: a stack of %d bytes, not of whole KB" % (path, n[0]))
    return n[0] if n else 0

def pad(b, n):
    return b + bytes(-len(b) % n)

def stamp(path, clear=False):
    """Marks the file, and returns the mark: a sum of all the rest of it"""
    with open(path, "r+b") as f:
        b = bytearray(f.read())
        b[STAMP:STAMP + STAMP_SIZE] = bytes(STAMP_SIZE)
        s = bytes(STAMP_SIZE) if clear else hashlib.sha256(b).digest()[:STAMP_SIZE]
        f.seek(STAMP)
        if f.read(STAMP_SIZE) != s:
            t = os.stat(path)
            f.seek(STAMP)
            f.write(s)
            f.flush()
            os.utime(path, ns=(t.st_atime_ns, t.st_mtime_ns))
    return s

def block(programs, progload, flash=FLASH, mark=stamp):
    """All that goes in the flash"""
    if len(programs) > MOST:
        sys.exit("more than %d programs" % MOST)
    at = struct.calcsize(HEAD) + struct.calcsize(ENTRY) * len(programs)
    entries, body = b"", b""
    for path in programs:
        body += bytes(-(at + len(body)) % 16)
        t0 = flash + at + len(body)
        text, data, data_at, top, entry = place(path, t0, progload)
        assert at + len(body) == t0 - flash
        body += pad(text, 16)
        d0 = flash + at + len(body)
        body += pad(data, 4)
        name = os.path.basename(path)
        entries += struct.pack(ENTRY, mark(path) + bytes([stack(path) // 1024]), name.encode()[:15], t0, len(text), d0, len(data), data_at, top, entry)
        print("%-12s %6d bytes of code in flash, %6d of memory at the start instead of %d" % (name, len(text), top + (stack(path) or 4096), len(text) + top + (stack(path) or 4096)))
    rest = struct.pack("<II", progload, len(programs)) + entries + body
    assert 12 + len(rest) == at + len(body)
    size = 12 + len(rest)
    if flash + size > FLASH_END:
        sys.exit("too much for the flash")
    return struct.pack("<III", MAGIC, size, sum(struct.unpack("<%dI" % (len(rest) // 4), rest)) & 0xFFFFFFFF) + rest

def add_uf2(uf2, more, address):
    """The .uf2 file with this behind it. All blocks count each other."""
    b = [uf2[i:i + 512] for i in range(0, len(uf2), 512)]
    head = [struct.unpack_from("<8I", x) for x in b]
    # The first one can be for a fault in the chip, and stands by itself
    own = 1 if head[0][3] == 0x10FFFF00 else 0
    if any(h[0] != 0x0A324655 or h[1] != 0x9E5D5157 or h[4] != 256 for h in head) or head[-1][3] + 256 > address or \
       any(x[5] != i or x[6] != len(b) - own for i, x in enumerate(head[own:])):
        sys.exit("not a .uf2 file as expected, or the kernel is too large")
    flags, family = head[-1][2], head[-1][7]
    # uf2loader up to 2.4.1 wants no gap between the blocks
    end = head[-1][3] + 256
    more = b"\xff" * (address - end) + pad(more, 256)
    address = end
    n = len(b) - own + len(more) // 256
    out = b"".join(b[:own])
    for i, x in enumerate(b[own:]):
        out += x[:20] + struct.pack("<II", i, n) + x[28:]
    for i in range(0, len(more), 256):
        out += struct.pack("<8I", 0x0A324655, 0x9E5D5157, flags, address + i, 256, len(b) - own + i // 256, n, family) + more[i:i + 256].ljust(476, b"\0") + struct.pack("<I", 0x0AB16F30)
    return out

def main(elf, uf2, out, *programs):
    # Those that were in the list before are ordinary programs again
    record = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".flash-marked")
    if os.path.exists(record):
        for p in open(record).read().split():
            if p not in programs and os.path.exists(p):
                stamp(p, clear=True)
    progload = Elf(elf).symbol("progbase") + UDATA
    b = block(programs, progload) if programs else b""
    open(record, "w").write("\n".join(programs))
    u = open(uf2, "rb").read()
    open(out, "wb").write(add_uf2(u, b, FLASH) if b else u)
    print("%s: %d programs, %d kB more" % (out, len(programs), len(b) / 1024))

if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
