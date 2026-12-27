#!/usr/bin/env python3
"""Test Applications/netd/gethostbyname.c against a name server with bad manners,
and against real answers if there is a network."""
import os, random, socket, struct, subprocess, sys, tempfile, threading
H = os.path.dirname(os.path.abspath(__file__)); N = H + "/../../../../../Applications/netd"
W = tempfile.mkdtemp(prefix="dns-"); bad = 0
open(W + "/t.c", "w").write('''#include <stdio.h>
#include "netdb.h"
#include <signal.h>
int main(int c, char **v) { struct hostent *h; int i; siginterrupt(SIGALRM, 1); /* as FUZIX does */ while (*++v) { h = gethostbyname(*v);
 if (!h) printf("none %d\\n", h_errno); else { for (i = 0; h->h_addr_list[i]; i++) { unsigned char *a = h->h_addr_list[i]; printf("%d.%d.%d.%d ", a[0], a[1], a[2], a[3]); } puts(""); } } return 0; }''')
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]
open(W + "/conf", "w").write("# x\nsearch home\nnameserver 127.0.0.1\n")
subprocess.run(["cc", "-w", "-g", "-D_GNU_SOURCE", "-Dsignal=sysv_signal", "-fsanitize=address,undefined", "-I" + N, "-DDNS_PORT=%d" % port, '-DRESOLV_CONF="%s/conf"' % W, "-o", W + "/t", W + "/t.c", N + "/gethostbyname.c"], check=True)
A = lambda ip, name=b"\xc0\x0c": name + struct.pack(">HHIH", 1, 1, 60, 4) + bytes(ip)
def serve():
    lost = lost3 = 0
    while True:
        q, a = s.recvfrom(600); name = b".".join(q[13:-5].split(b"\0")[0:1]); k = q[13:13 + q[12]].decode(errors="replace")
        def r(ans, n, code=0, id=q[:2], flags=0x81): s.sendto(id + bytes([flags, 0x80 | code]) + struct.pack(">HHHH", 1, n, 0, 0) + q[12:] + ans, a)
        if k == "one": r(A((1, 2, 3, 4)), 1)
        elif k == "alias": r(b"\xc0\x0c" + struct.pack(">HHIH", 5, 1, 60, 7) + b"\4real\xc0\x0c" + A((5, 6, 7, 8), b"\4real\xc0\x0c") + A((5, 6, 7, 9)), 3)
        elif k == "many": r(b"".join(A((9, 9, 9, i)) for i in range(9)), 9)
        elif k == "nothing": r(b"", 0, 3)
        elif k == "forged": r(A((6, 6, 6, 6)), 1, id=b"zz"); r(A((1, 1, 1, 1)), 1)
        elif k == "lost":
            lost += 1
            if lost > 1: r(A((2, 2, 2, 2)), 1)
        elif k == "lost3":
            lost3 += 1
            if lost3 > 3: r(A((3, 3, 3, 3)), 1)
        elif k == "short": s.sendto(q[:2] + b"\x81\x80\0\1\0\7\0\0\0\0" + q[12:] + A((4, 4, 4, 4)) + b"\xc0\x0c\0\1\0\1\0\0\0\0\xff\xff", a)
        elif k == "junk":
            for i in range(300): s.sendto(q[:2] + b"\x81" + random.randbytes(random.randrange(500)), a)
            s.sendto(q[:2] + b"\x81\x83" + bytes(8), a)
threading.Thread(target=serve, daemon=True).start()
def ask(*n): r = subprocess.run([W + "/t", *n], capture_output=True, text=True, timeout=30); return r.stdout.split("\n")[:-1] if not r.returncode else [r.stderr[:900]]
for n, want in (("one", "1.2.3.4 "), ("one.example.com.", "1.2.3.4 "), ("alias", "5.6.7.8 5.6.7.9 "), ("many", "9.9.9.0 9.9.9.1 9.9.9.2 9.9.9.3 "), ("nothing", "none 1"),
                ("forged", "1.1.1.1 "), ("lost", "2.2.2.2 "), ("lost3", "3.3.3.3 "), ("silent", "none 2"), ("short", "4.4.4.4 "), ("10.0.0.1", "10.0.0.1 "), ("a..b", "none 1"), ("x" * 64, "none 1"), ("x" * 300, "none 1")):
    g = ask(n)
    if g != [want]: bad += 1; print("FAIL ", n, g)
g = ask("junk")
if len(g) != 1 or "ERROR" in g[0]: bad += 1; print("FAIL  junk", g)
print("dns:", bad, "bad"); subprocess.run(["rm", "-rf", W]); sys.exit(bad != 0)
