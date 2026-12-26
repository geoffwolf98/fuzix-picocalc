#!/usr/bin/env python3
"""Host tests for FUZIX.IMG on FAT32. Works only on ordinary files in a
temporary directory. Needs cc, mkfs.vfat and mtools.

Usage: tests/run.py [WORKDIR]     (after a build, so filesystem.img exists)
"""
import hashlib, os, random, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PLAT = os.path.dirname(HERE)
W = tempfile.mkdtemp(prefix="fatimg-", dir=sys.argv[1] if len(sys.argv) > 1 else None)
H = W + "/harness"
FS = PLAT + "/filesystem.img"
failures = []

def run(*a, ok=True):
    r = subprocess.run([str(x) for x in a], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, env=dict(os.environ, MTOOLS_SKIP_CHECK="1"))
    out = r.stdout.decode(errors="replace")
    if ok and r.returncode:
        raise SystemExit("%s failed (%d):\n%s" % (a, r.returncode, out))
    return out if ok else (r.returncode, out)

def check(name, good, detail=""):
    print(("ok    " if good else "FAIL  ") + name)
    if not good:
        failures.append(name)
        print("      " + str(detail))

def data(p):
    with open(p, "rb") as f:
        return f.read()

def noise(name, size):
    p = W + "/" + name
    with open(p, "wb") as f:
        f.write(random.randbytes(size))
    return p

class Card:
    """A card image, with its own FAT32 reader for poking at the metadata"""
    def __init__(self, name, mb, spc, part=2048, extra=()):
        self.p = W + "/" + name
        with open(self.p, "wb") as f:
            f.truncate(mb << 20)
            if part:
                f.seek(446)
                f.write(struct.pack("<B3sB3sII", 0, b"\0" * 3, 0x0C, b"\0" * 3,
                                    part, (mb << 11) - part))
                f.seek(510); f.write(b"\x55\xAA")
        self.off = part << 9
        run("mkfs.vfat", "-F32", "-s", spc, "-S", 512, "--offset", part, *extra,
            self.p, ((mb << 11) - part) // 2)
        self.d = "%s@@%d" % (self.p, self.off)
        b = self.rd(self.off, 512)
        self.spc = b[13]
        self.fat = self.off + struct.unpack_from("<H", b, 14)[0] * 512
        self.fatsz = struct.unpack_from("<I", b, 36)[0] * 512
        self.data = self.fat + b[16] * self.fatsz
        run("mmd", "-i", self.d, "::FUZIX")
    def rd(self, o, n):
        with open(self.p, "rb") as f:
            f.seek(o); return f.read(n)
    def wr(self, o, b):
        with open(self.p, "r+b") as f:
            f.seek(o); f.write(b)
    def put(self, src, dst):
        run("mcopy", "-o", "-i", self.d, src, "::" + dst)
    def get(self, src):
        p = W + "/out.tmp"
        run("mcopy", "-n", "-o", "-i", self.d, "::" + src, p)
        return data(p)
    def rm(self, *names):
        run("mdel", "-i", self.d, *["::" + n for n in names])
    def entry(self, c, n):
        return self.fat + 4 * c + n * self.fatsz
    def next(self, c, v=None):
        if v is None:
            return struct.unpack("<I", self.rd(self.entry(c, 0), 4))[0] & 0x0FFFFFFF
        for n in range(2):
            self.wr(self.entry(c, n), struct.pack("<I", v))
    def clus(self, o):
        """First cluster in the directory entry at o"""
        return struct.unpack("<H", self.rd(o + 26, 2))[0] | \
            struct.unpack("<H", self.rd(o + 20, 2))[0] << 16
    def dirent(self, name):
        """Card offset of a name in /FUZIX (first cluster is enough here)"""
        def look(c, nm):
            o = self.data + (c - 2) * self.spc * 512
            for i in range(0, self.spc * 512, 32):
                if self.rd(o + i, 11) == nm:
                    return o + i
        d = look(2, b"FUZIX      ")
        return look(self.clus(d), name) if name else d
    def chain(self, name):
        c = self.clus(self.dirent(name)); r = []
        while c < 0x0FFFFFF8:
            r.append(c); c = self.next(c)
        return r
    def sectors(self, name):
        return [(self.data >> 9) + (c - 2) * self.spc + i
                for c in self.chain(name) for i in range(self.spc)]
    def probe(self):
        out = run(H, self.p, "probe")
        return out.strip().splitlines()[-1], out

def digest_outside(card, sectors):
    """Hash of every byte of the card except the given sectors"""
    skip = set(sectors); h = hashlib.sha256()
    with open(card.p, "rb") as f:
        i = 0
        while True:
            s = f.read(512)
            if not s:
                return h.hexdigest()
            if i not in skip:
                h.update(s)
            i += 1

def through(card, minor, want):
    r, out = run(H, card.p, "read", minor, W + "/dev.tmp", ok=False)
    return r == 0 and data(W + "/dev.tmp") == want

run("cc", "-std=gnu11", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined", "-DCONFIG_WIFI",
    "-I" + HERE + "/stub", "-I" + PLAT, "-I" + PLAT + "/../../dev", "-I" + PLAT + "/../../include", "-o", H,
    HERE + "/harness.c", PLAT + "/fatimg.c", PLAT + "/klog.c", PLAT + "/wificonf.c",
    PLAT + "/../../dev/blkdev.c")
random.seed(1)
fs = data(FS); n = len(fs) // 512

# Layouts
for name, mb, spc, part, extra in (("mbr", 64, 1, 2048, ()), ("superfloppy", 64, 1, 0, ()),
                                   ("spc8", 300, 8, 8192, ()), ("onefat", 64, 1, 63, ("-f", "1"))):
    c = Card(name, mb, spc, part, extra); c.put(FS, "FUZIX/FUZIX.IMG")
    s, out = c.probe()
    check(name + ": attaches", s == "mode=image root=0 hda=%d" % n, out)
    check(name + ": reads back exactly", through(c, 0, fs))

# Lower case names, as copied by hand
c = Card("lower", 64, 1); run("mmd", "-i", c.d, "::other"); c.put(FS, "FUZIX/fuzix.img")
check("lower case name", c.probe()[0].startswith("mode=image root=0"), c.probe()[1])

# Fragmented, with neighbours that must survive
c = Card("frag", 64, 1)
files = {}
i = 0
while True:
    p = noise("f%d" % i, 64 << 10)
    r, out = run("mcopy", "-i", c.d, p, "::F%d" % i, ok=False)
    if r:
        run("mdel", "-i", c.d, "::F%d" % i, ok=False); break
    files["F%d" % i] = data(p); i += 1
gone = ["F%d" % k for k in range(0, i, 2)][:120]
c.rm(*gone)
for k in gone: del files[k]
c.put(FS, "FUZIX/FUZIX.IMG")
swap = noise("swap", 256 << 10); c.put(swap, "FUZIX/SWAP.IMG")
rescue = W + "/rescue"; shutil.copy(FS, rescue); c.put(rescue, "FUZIX/RESCUE.IMG")
ch = c.chain(b"FUZIX   IMG")
ext = 1 + sum(b != a + 1 for a, b in zip(ch, ch[1:]))
s, out = c.probe()
check("fragmented: really is (%d extents)" % ext, ext > 10)
check("fragmented: all three attach", s == "mode=image root=0 hda=%d hdb=512 hdc=%d" % (n, n), out)
check("fragmented: root reads back", through(c, 0, fs))
check("fragmented: swap reads back", through(c, 16, data(swap)))
check("fragmented: rescue reads back", through(c, 32, fs))

used = c.sectors(b"FUZIX   IMG")[:n]
before = digest_outside(c, used)
new = bytearray(random.randbytes(len(fs))); new[512:1024] = fs[512:1024]
open(W + "/new", "wb").write(new)
run(H, c.p, "write", 0, W + "/new")
check("write: lands in the file", c.get("FUZIX/FUZIX.IMG") == bytes(new))
check("write: nothing else on the card changed", digest_outside(c, used) == before)
r, out = run(H, c.p, "write", 32, W + "/new", ok=False)
check("rescue image is read only", r == 5 and c.get("FUZIX/RESCUE.IMG") == fs, (r, out))

both = used + c.sectors(b"SWAP    IMG")[:512]
before = digest_outside(c, both)
r, out = run(H, c.p, "attack", ok=False)
check("attack: only in range writes accepted", r == 0 and "%d writes" % (n + 512) in out, out)
check("attack: card intact outside the images", digest_outside(c, both) == before)
check("attack: all %d neighbours intact" % len(files),
      all(c.get(k) == v for k, v in files.items()))

# A program has written over the map: whatever changed, only the image is written to
used = c.sectors(b"FUZIX   IMG")[:n]; before = digest_outside(c, used)
r, out = run(H, c.p, "damage", ok=False); last = out.strip().splitlines()[-1].split()
check("damaged map: stopped (%s)" % " ".join(last), r == 0 and last[0] == "damage:" and int(last[1]) > 800, out[-300:])
check("damaged map: nothing else on the card changed", digest_outside(c, used) == before)

# Cards with faults that still work, or partly
def faulty(name, breaker, says, want, files=()):
    c = Card("faulty", 64, 1); c.put(FS, "FUZIX/FUZIX.IMG")
    for src, dst in files: c.put(src, dst)
    breaker(c); s, out = c.probe()
    check("faulty: " + name, s == "mode=image root=0 hda=%d" % n + want and (says in out if says else "CARD" not in out), out)
def one_fat(c):     # the second copy says something else
    ch = c.chain(b"FUZIX   IMG"); c.wr(c.entry(ch[7], 1), struct.pack("<I", ch[20]))
def other(c):       # the same, about a cluster that is not ours
    c.wr(c.entry(max(c.chain(b"FUZIX   IMG")) + 50, 1), struct.pack("<I", 9))
def share(a, b):    # b begins with a cluster of a
    def f(c): c.wr(c.dirent(b) + 26, struct.pack("<H", c.chain(a)[-512]))
    return f
half = W + "/half"; open(half, "wb").write(b" " * 512 * 512)
faulty("none", lambda c: None, "", "")
faulty("not removed cleanly (Linux)", lambda c: c.wr(c.off + 65, b"\x01"), "not removed cleanly", "")
faulty("not removed cleanly (Windows)", lambda c: c.next(1, 0x07FFFFFF), "not removed cleanly", "")
faulty("errors (Windows)", lambda c: c.next(1, 0x0BFFFFFF), "not removed cleanly", "")
faulty("file tables differ", one_fat, "do not agree", "")
faulty("file tables differ elsewhere", other, "", "")
faulty("swap shares space", share(b"FUZIX   IMG", b"SWAP    IMG"), "SWAP.IMG: has the same space", "", ((half, "FUZIX/SWAP.IMG"),))
faulty("log shares space", share(b"FUZIX   IMG", b"LOG     TXT"), "LOG.TXT: has the same space", "", ((half, "FUZIX/LOG.TXT"),))

# cardcheck, also with so little memory that it needs many passes
CC = W + "/cardcheck"
run("cc", "-std=gnu11", "-Wall", "-g", "-fsanitize=address,undefined", "-DHOST", "-o", CC, PLAT + "/utils/cardcheck.c", PLAT + "/fatimg.c")
def cardcheck(name, breaker, code, says, spc=1):
    c = Card("cc", 64 if spc == 1 else 600, spc)
    c.put(FS, "FUZIX/FUZIX.IMG"); c.put(half, "FUZIX/SWAP.IMG")
    run("mmd", "-i", c.d, "::music", "::music/An album with a long name", "::empty")
    for k in range(40): c.put(W + "/half", "music/A long file name, number %d.mp3" % k) if k < 6 else c.put(W + "/conf0", "music/An album with a long name/%d.txt" % k)
    breaker(c); before = digest_outside(c, ()); whole = None
    for part in (0, 4096, 1000):
        r, out = run(CC, c.p, part, ok=False)
        check("cardcheck: %s (%d)" % (name, part), r == code and all(x in out for x in says) and "Sanitizer" not in out, (r, out[-700:]))
        whole = whole or sorted(set(out.splitlines())); check("cardcheck: %s, the same in parts (%d)" % (name, part), sorted(set(out.splitlines())) == whole, out[-700:])
    check("cardcheck: %s, nothing changed" % name, digest_outside(c, ()) == before)
open(W + "/conf0", "wb").write(b"hello")
def at(c, *names):  # card offset of the entry of a short name
    d = 2
    for nm in names:
        o = None; k = d
        while o is None and 2 <= k < 0x0FFFFFF8:
            b = c.data + (k - 2) * c.spc * 512
            for i in range(0, c.spc * 512, 32):
                if c.rd(b + i, 11) == nm: o = b + i; break
            k = c.next(k)
        d = c.clus(o)
    return o
def first(c, *names): return c.clus(at(c, *names))
def setfirst(c, o, v): c.wr(o + 26, struct.pack("<H", v & 0xFFFF)); c.wr(o + 20, struct.pack("<H", v >> 16))
MUS, SONG, SONG2 = b"MUSIC      ", b"ALONGF~1MP3", b"ALONGF~2MP3"
cardcheck("good", lambda c: None, 0, ("files in 4 folders", "are fine"))
cardcheck("good, large clusters", lambda c: None, 0, ("are fine",), 8)
cardcheck("a file in our space", lambda c: setfirst(c, at(c, MUS, SONG), c.chain(b"FUZIX   IMG")[-512]), 1,
          ("/MUSIC/A long file name, number 0.mp3: HAS SPACE", "DANGER", "belong to no file"))
cardcheck("two files the same", lambda c: setfirst(c, at(c, MUS, SONG2), first(c, MUS, SONG)), 1, ("shares space with another", "own space is not shared"))
cardcheck("our two files the same", share(b"FUZIX   IMG", b"SWAP    IMG"), 1, ("DANGER",))
cardcheck("cut short", lambda c: c.next(first(c, MUS, SONG), 0x0FFFFFFF), 1, ("cut short",))
cardcheck("free cluster", lambda c: c.next(first(c, MUS, SONG), 0), 1, ("list of clusters is damaged",))
cardcheck("goes in circles", lambda c: c.next(first(c, MUS, SONG), first(c, MUS, SONG)), 1, ("0.mp3: ",))
cardcheck("folder in itself", lambda c: setfirst(c, at(c, MUS, b"ANALBU~1   "), first(c, MUS)), 1, ("inside itself",))
cardcheck("lost clusters", lambda c: c.next(100000, 0x0FFFFFFF), 0, ("belong to no file",))
cardcheck("tables differ", other, 1, ("differ in 1 places",))
cardcheck("marked", lambda c: c.wr(c.off + 65, b"\x01"), 0, ("not removed cleanly",))

# Things that are not image cards fall back to partitions
c = Card("nofile", 64, 1)
check("no file: partition mode", c.probe()[0].startswith("mode=partition root=2"))
p = W + "/blank"; open(p, "wb").truncate(1 << 20)
check("blank card: partition mode", "mode=partition root=2" in run(H, p, "probe"))
c = Card("isdir", 64, 1); run("mmd", "-i", c.d, "::FUZIX/FUZIX.IMG")
check("FUZIX.IMG is a directory: partition mode", c.probe()[0].startswith("mode=partition"))

# Things that are must never expose the card, even when broken
def broken(name, breaker, says, mapped=False, rescue=False):
    c = Card("broken", 64, 1); c.put(FS, "FUZIX/FUZIX.IMG")
    if rescue: c.put(FS, "FUZIX/RESCUE.IMG")
    breaker(c)
    s, out = c.probe()
    want = "mode=image root=%d" % (32 if rescue else 65535)
    if mapped: want += " hda=%d" % n
    if rescue: want += " hdc=%d" % n
    check("broken: " + name, s == want and says in out, out)

def ent(c): return c.dirent(b"FUZIX   IMG")
def link(at, to):
    def f(c):
        ch = c.chain(b"FUZIX   IMG"); c.next(ch[at], to(ch) if callable(to) else to)
    return f
size = lambda v: lambda c: c.wr(ent(c) + 28, struct.pack("<I", v))
magic = lambda c: c.wr(c.sectors(b"FUZIX   IMG")[1] * 512, b"\0\0")
CH = "damaged cluster chain"
broken("odd size", size(len(fs) - 7), "multiple of 512")
broken("empty", size(0), "multiple of 512")
broken("chain ends early", link(100, 0x0FFFFFFF), CH)
broken("chain runs on", size(len(fs) - 5120), CH)
broken("chain loops", link(-1, lambda ch: ch[0]), CH)
broken("chain loops early", link(50, lambda ch: ch[10]), CH)
broken("free cluster in chain", link(9, 0), CH)
broken("reserved cluster in chain", link(9, 1), CH)
broken("bad cluster in chain", link(9, 0x0FFFFFF7), CH)
broken("cluster off the card", link(9, 0x0ABCDEF0), CH)
broken("size bigger than card", size(0xFFFFFE00), CH)
broken("directory points nowhere", lambda c: c.wr(c.dirent(None) + 26, b"\0\0"), CH)
broken("volume bigger than partition", lambda c: c.wr(c.off + 32, b"\xff\xff\xff\x7f"), "bad FAT32")
broken("partition bigger than card", lambda c: c.wr(446 + 12, b"\xff\xff\xff\x7f"), "bad FAT32")
broken("wrong superblock", magic, "not a FUZIX", mapped=True)
broken("wrong superblock, rescue boots", magic, "not a FUZIX", mapped=True, rescue=True)
broken("damaged chain, rescue boots", link(9, 0), CH, rescue=True)
broken("main missing, rescue boots", lambda c: c.rm("FUZIX/FUZIX.IMG"), "not found", rescue=True)
if os.path.exists(PLAT + "/RESCUE.IMG"):          # made by mkrescue.sh
    c = Card("rescue", 64, 1); c.put(PLAT + "/RESCUE.IMG", "FUZIX/RESCUE.IMG")
    s, out = c.probe()
    check("the real RESCUE.IMG boots", s.startswith("mode=image root=32"), out)
    check("the real RESCUE.IMG reads back", through(c, 32, data(PLAT + "/RESCUE.IMG")))

def shred(c):
    # Relink the file so that every cluster is its own extent
    ch = c.chain(b"FUZIX   IMG"); o = ch[::-1]
    for a, b in zip(o, o[1:]): c.next(a, b)
    c.next(o[-1], 0x0FFFFFFF); c.wr(ent(c) + 26, struct.pack("<H", o[0]))
broken("too many extents", shred, "too fragmented")

# Kernel log
c = Card("log", 64, 1); c.put(FS, "FUZIX/FUZIX.IMG")
open(W + "/blanklog", "wb").write(b" " * 65536); c.put(W + "/blanklog", "FUZIX/LOG.TXT")
ls = c.sectors(b"LOG     TXT")[:128]; before = digest_outside(c, ls)
out = run(H, c.p, "log", "first message", 3)
log = c.get("FUZIX/LOG.TXT")
check("log: written", log.startswith(b"== FUZIX boot 00001 ==\nfirst message\nfirst message\nfirst message\n "), log[:80])
check("log: dmesg", out.endswith("DMESG" + "first message\n" * 3), out)
text = "from a program, longer than its buffer of 32 bytes"
run(H, c.p, "tolog", text + "\x1b\xc3\r\n"); log = c.get("FUZIX/LOG.TXT")
check("log: from a program", log[16384:].startswith(b"== FUZIX boot 00002 ==\n" + text.encode() + b"????\n "), log[16384:16500])
for k in range(3, 6): run(H, c.p, "log", "boot %d" % k, 1)
log = c.get("FUZIX/LOG.TXT")
heads = [log[k * 16384:][:30] for k in range(4)]
check("log: keeps the last four boots", [h[14:19] for h in heads] == [b"00005", b"00002", b"00003", b"00004"], heads)
check("log: old text is cleared", b"first" not in log)
out = run(H, c.p, "log", "a longer line to fill the slot " + "x" * 40, 1000)
log = c.get("FUZIX/LOG.TXT")
check("log: wraps inside its slot", len(log) == 65536 and b"boot 00006" in log[16384:16500] and
      b"boot 00003" in log[32768:32800] and b"boot 00005" in log[:30])
d = out[out.index("DMESG") + 5:]
check("log: dmesg keeps the last 4K", len(d) == 4096 and d.endswith("x\n"), len(d))
check("log: nothing else on the card changed", digest_outside(c, ls) == before)

# Wi-Fi settings: a long name in the root directory
c = Card("wifi", 64, 1); c.put(FS, "FUZIX/FUZIX.IMG")
def wifi(): return run(H, c.p, "wifi").strip().splitlines()[-1]
def conf(text, name="config_ftp.conf"):
    open(W + "/conf", "wb").write(text); c.put(W + "/conf", name)
check("wifi: no file", wifi() == "error 2", wifi())
for k in ("config_ftp.con", "config_ftp.conf2", "config_ftp", "config_ftq.conf", "xconfig_ftp.conf"):
    conf(b"ssid=wrong\npassword=wrongwrong\n", k)
check("wifi: names that are only alike", wifi() == "error 2", wifi())
for k in range(40): conf(b"x", "Some other long file name, number %d.text" % k)
conf(b"# mine\r\nSSID = My Net\r\nftp=1\r\npassword=a=b c#12\r\ncountry=de\r\n", "Config_FTP.conf")
check("wifi: found among many, any case", wifi() == "[My Net][a=b c#12][DE]", wifi())
c.rm("Config_FTP.conf"); check("wifi: deleted", wifi() == "error 2", wifi())
for what, text, want in (
    ("no newline at the end", b"ssid=n\npassword=12345678", "[n][12345678][GB]"),
    ("Windows mark", b"\xef\xbb\xbfssid=n\npassword=12345678\n", "[n][12345678][GB]"),
    ("open network", b"ssid=n\n", "[n][][GB]"),
    ("longest", b"ssid=" + b"s" * 32 + b"\npassword=" + b"p" * 63, "[%s][%s][GB]" % ("s" * 32, "p" * 63)),
    ("name too long", b"ssid=" + b"s" * 33, "error 22"),
    ("password too long", b"ssid=n\npassword=" + b"p" * 64, "error 22"),
    ("password too short", b"ssid=n\npassword=1234567", "error 22"),
    ("no name", b"password=12345678\n", "error 22"),
    ("bad country", b"ssid=n\ncountry=GBR\n", "error 22"),
    ("exactly a sector", b"ssid=n\n#" + b"x" * 504, "[n][][GB]"),
    ("longer than a sector", b"ssid=n\n#" + b"x" * 5000, "[n][][GB]"),
    ("noise", random.randbytes(512), "error 22")):
    conf(text); check("wifi: " + what, wifi() == want, wifi())

def ftp(): return run(H, c.p, "ftp").strip().splitlines()[-1]
conf(b"ssid=n\npassword=12345678\nftp_user=me\nftp_password=a b\r\n")
check("wifi: with a name for FTP", wifi() == "[n][12345678][GB]" and ftp() == "[me][a b]", ftp())
conf(b"ssid=n\nftp_user=me\nftp_password=\n"); check("ftp: no password", ftp() == "error 22", ftp())
conf(b"ftp_user=me\nftp_password=" + b"x" * 64); check("ftp: too long", ftp() == "error 22", ftp())
c.rm("config_ftp.conf"); check("ftp: no file", ftp() == "error 2", ftp())

# Full size: 32MB root on a 32GB card with 32KB clusters
big = PLAT + "/filesystem-32m.img"
if os.path.exists(big):
    c = Card("full", 32000, 64, 8192); c.put(big, "FUZIX/FUZIX.IMG")
    s, out = c.probe()
    check("32MB image on a 32GB card", s == "mode=image root=0 hda=%d" % (os.path.getsize(big) // 512), out)
    check("32MB image reads back", through(c, 0, data(big)))

shutil.rmtree(W)
print("\n%d failed" % len(failures) if failures else "\nall passed")
sys.exit(bool(failures))
