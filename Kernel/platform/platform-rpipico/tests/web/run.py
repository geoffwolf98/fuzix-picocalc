#!/usr/bin/env python3
"""Test wget and curl (Applications/web) on this computer, against a server with bad
manners, and beside the real curl if there is one."""
import base64, os, random, shutil, socket, ssl, subprocess, sys, tempfile, threading, time
H = os.path.dirname(os.path.abspath(__file__)); W = tempfile.mkdtemp(prefix="web-"); bad = 0
A = H + "/../../../../../Applications/web"
subprocess.run(["sh", A + "/build.sh", "-pc", W + "/curl", "-DTIMEOUT=2", "-DPAUSE=0", "-fsanitize=address,undefined", '-DROOTS="%s/roots"' % W, '-DOWN_ROOTS="%s/own"' % W], check=True)
os.link(W + "/curl", W + "/wget"); D = W + "/d"; os.mkdir(D)
big = random.Random(1).randbytes(300001); asked = []; tries = {}
def serve(c):
    try:
        c.settimeout(10); q = b""
        while b"\r\n\r\n" not in q:
            d = c.recv(4000)
            if not d: return
            q += d
        h, b = q.split(b"\r\n\r\n", 1); L = h.decode("latin1").split("\r\n"); f = {x.split(":", 1)[0].lower(): x.split(":", 1)[1].strip() for x in L[1:]}
        while len(b) < int(f.get("content-length", 0)): b += c.recv(4000)
        m, p, v = L[0].split(" "); asked.append((L, b)); k = p.split("/")[1].split("?")[0]
        def r(body=b"", code="200 OK", *more, n=None): c.sendall(("HTTP/1.1 %s\r\n" % code + "".join(x + "\r\n" for x in more) + ("Content-Length: %d\r\n" % (len(body) if n is None else n)) + "\r\n").encode() + (b"" if m == "HEAD" else body))
        def ch(parts, end=b"0\r\n\r\n"): c.sendall(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n"); [c.sendall(b"%x;x=1\r\n" % len(x) + x + b"\r\n") for x in parts]; c.sendall(end)
        s = int(f["range"][6:-1]) if "range" in f else 0
        def part(b): r(b, "206 Partial", "Content-Range: bytes %d-%d/%d" % (s, len(big) - 1, len(big)), n=len(big) - s) if s else r(b, n=len(big))
        if k == "big": r(big[s:], "206 Partial", "Content-Range: bytes %d-%d/%d" % (s, len(big) - 1, len(big))) if 0 < s < len(big) else r(b"", "416 No", "Content-Range: bytes */%d" % len(big)) if s else r(big)
        elif k == "norange": r(big)
        elif k == "weak": part(big[s:s + 90000])
        elif k == "liar": r(big[:100], "206 P", "Content-Range: bytes 5-99/100") if s else r(big[:100], n=200)
        elif k == "chunks": ch([big[i:i + 7001] for i in range(0, len(big), 7001)], b"0\r\nX: y\r\n\r\n")
        elif k == "chunkcut": ch([b"abc"], b"ff\r\nxx")
        elif k == "chunkbad": ch([b"abc"], b"zz\r\nxx")
        elif k == "chunkhuge": ch([b"abc"], b"fffffffffffff\r\nxx")
        elif k == "close": c.sendall(b"HTTP/1.0 200 OK\r\n\r\n" + big)
        elif k == "cutoff": c.sendall(b"HTTP/1.0 200 OK\r\n\r\nabc")
        elif k == "lf": c.sendall(b"HTTP/1.1 200 OK\nContent-Length: 2\n\nhi")
        elif k == "wait": c.sendall(b"HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 103 E\r\nLink: x\r\n\r\n"); r(b"hi")
        elif k == "none": r(b"not here", "404 Not \x1b[2JFound")
        elif k == "empty": r(b"")
        elif k == "nothing": pass
        elif k == "silent": time.sleep(4)
        elif k == "stops": c.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nabc"); time.sleep(4)
        elif k == "junk": c.sendall(big[:5000])
        elif k == "manyheaders": c.sendall(b"HTTP/1.1 200 OK\r\n" + b"a: b\r\n" * 5000)
        elif k == "endless": c.sendall(b"HTTP/1.1 200 " + b"x" * 200000)
        elif k == "loop": r(b"", "302 F", "Location: /loop")
        elif k == "go" and len(p.split("/")) == 4 and "?" not in p: r(b"moved", p.split("/")[2] + " M", "Location: " + bytes.fromhex(p.split("/")[3]).decode("latin1"))
        elif k == "gone": r(b"", "302 F", "Location: /" + "y" * 3000)
        elif k == "echo": r(L[0].encode() + b"\n" + b)
        elif k == "random":
            R = random.Random(int(p.split("/")[2])); t = bytearray(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nLocation: http://a/b?c\r\nContent-Range: bytes 0-4/5\r\n\r\n5\r\nhello\r\n0\r\n\r\n" if R.random() < .5 else b"HTTP/1.1 302 X\r\nLocation: ../a:b/../c#d\r\nContent-Length: 5\r\n\r\nhello")
            for i in range(R.randrange(9)): t[R.randrange(len(t))] = R.randrange(256)
            c.sendall(t[:R.randrange(len(t) + 1)])
        else: r(b"<" + p.encode() + b">")
    except OSError: pass
    finally:
        try:
            if isinstance(c, ssl.SSLSocket) and k not in ("cutoff", "stops", "silent"): c.settimeout(2); c = c.unwrap()
            c.shutdown(socket.SHUT_WR)
        except (OSError, ValueError, NameError): pass
        c.close()
def server(tls=None):
    s = socket.create_server(("127.0.0.1", 0), backlog=64)
    def go():
        while True: threading.Thread(target=begin, args=(s.accept()[0],), daemon=True).start()
    def begin(c):
        try:
            c.settimeout(5)
            if tls: c = tls.wrap_socket(c, server_side=True, suppress_ragged_eofs=False)
        except OSError: return c.close()
        serve(c)
    threading.Thread(target=go, daemon=True).start(); return s.getsockname()[1]
P, Q = server(), server(); U = "http://127.0.0.1:%d/" % P; V = "http://localhost:%d/" % Q
E = dict(os.environ, ASAN_OPTIONS="exitcode=99:detect_leaks=0", UBSAN_OPTIONS="halt_on_error=1:exitcode=99")
def run(*a, inp=b""):
    asked.clear(); r = subprocess.run([W + "/" + a[0], *a[1:]], cwd=D, env=E, input=inp, capture_output=True, timeout=30)
    if r.returncode in (99, -6, -11): ok(False, a, r.stderr.decode()[:1500])
    return r.returncode, r.stdout, r.stderr.decode("latin1")
def ok(good, what, more=""):
    global bad
    if not good: bad += 1; print("FAIL ", what, more)
def is_(what, r, code, out=None): ok(r[0] == code and (out is None or r[1] == out), what, (r[0], r[1][:200], r[2][-300:]))
def sent(p): return "/go/302/" + p.encode("latin1").hex()
read = lambda n: open(D + "/" + n, "rb").read()
for k in ("big", "chunks", "close", "norange"): is_(k, run("curl", "-s", U + k), 0, big)
is_("lf", run("curl", U + "lf"), 0, b"hi"); is_("100", run("curl", U + "wait"), 0, b"hi"); is_("empty", run("curl", U + "empty"), 0, b"")
is_("404", run("curl", U + "none"), 0, b"not here"); r = run("curl", "-f", U + "none"); is_("404 -f", r, 22, b""); ok("\x1b" not in r[2] and "404" in r[2], "no codes for the screen", r)
is_("-sf", run("curl", "-sf", U + "none"), 22, b""); ok(run("curl", "-sf", U + "none")[2] == "" and run("curl", "-sSf", U + "none")[2] != "", "-sS")
for k, c in (("chunkcut", 18), ("chunkbad", 18), ("chunkhuge", 18), ("nothing", 52), ("junk", 52), ("silent", 28), ("stops", 28), ("manyheaders", 18), ("endless", 52)): is_(k, run("curl", U + k), c)
is_("loop", run("curl", "-L", U + "loop"), 47); is_("long", run("curl", "-L", U + "gone"), 3); is_("no -L", run("curl", U + sent("/x")[1:]), 0, b"moved")
for a, w in (("/x/../y", "/y"), ("z?q=1", "/go/302/z?q=1"), ("../../a/./b/", "/a/b/"), ("?n=2", "/go/302/" + b"?n=2".hex() + "?n=2"), ("//127.0.0.1:%d/h" % Q, "/h"), (V + "a b\"c", "/a%20b%22c"), (V[:-1], "/"), (V[:-1] + "?a://b", "/?a://b"), ("/s?u=http://x/../y", "/s?u=http://x/../y")):
    is_("to " + a, run("curl", "-L", U + sent(a)[1:]), 0, b"<" + w.encode() + b">")
is_("to https", run("curl", "-sL", U + sent("https://no.such.invalid/")[1:]), 6); is_("to a file", run("curl", "-sL", U + sent("file:///etc/passwd")[1:]), 1)
# passwords stay with their host
run("curl", "-L", "-u", "me:pw", "-H", "Cookie: c", "-H", "X-Me: 1", V.replace(str(Q), str(P)) + sent(V + "x")[1:])
ok(any("me:pw" == base64.b64decode(x.split()[-1]).decode() for x in asked[0][0] if x.startswith("Auth")) and not any(x[:4] in ("Auth", "Cook") for x in asked[1][0]) and "X-Me: 1" in asked[1][0], "password for others", asked)
run("curl", "-L", U.replace("//", "//a:b@") + sent("/x")[1:]); ok(sum(x == "Authorization: Basic YTpi" for a in asked for x in a[0]) == 2, "in the address", asked)
for t in ("a", "ab", "abc", "\xff\xfe:"): run("curl", "-u", t, U); ok(base64.b64decode([x for x in asked[0][0] if x.startswith("Auth")][0].split()[-1]) == t.encode(), "base64")
is_("post", run("curl", "-d", "a=1", "-d", "b=2", U + "echo"), 0, b"POST /echo HTTP/1.1\na=1&b=2")
open(D + "/f", "wb").write(big[:20000]); is_("post a file", run("curl", "-d", "@f", U + "echo"), 0, b"POST /echo HTTP/1.1\n" + big[:20000]); is_("post stdin", run("curl", "-d", "@-", U + "echo", inp=b"in"), 0, b"POST /echo HTTP/1.1\nin")
is_("post, then 302", run("curl", "-L", "-d", "x", U + sent("/echo")[1:]), 0, b"GET /echo HTTP/1.1\n"); is_("post, then 307", run("curl", "-L", "-d", "x", U + sent("/echo")[1:].replace("302", "307")), 0, b"POST /echo HTTP/1.1\nx")
is_("-X", run("curl", "-XPUT", "-dq", U + "echo"), 0, b"PUT /echo HTTP/1.1\nq"); r = run("curl", "-I", U + "big"); ok(r[0] == 0 and r[1].startswith(b"HTTP/1.1 200 OK\r\n") and r[1].endswith(b"\r\n\r\n"), "-I", r)
r = run("curl", "-i", U + "lf"); ok(r[1] == b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nhi", "-i", r); is_("inject", run("curl", U + "a b\r\nX: y"), 0, b"</a%20b%0D%0AX:%20y>"); is_("inject", run("curl", "-H", "A: b\r\nX: y", U), 2)
run("curl", "-A", "me", "-H", "Accept: x", "-H", "Host: h", U); ok({"User-Agent: me", "Accept: x", "Host: h"} <= set(asked[0][0]) and len([x for x in asked[0][0] if x[:4] in ("Host", "Acce", "User")]) == 3, "headers", asked)
for a in ("http://", "http://a:0/", "http://a:99999/", "http://a:b/", "http://" + "a" * 200, "http://a\x01b/", U + "x" * 2000, "http://:80/"): is_("bad " + a[:20], run("curl", a), 3)
is_("ftp", run("curl", "ftp://a/"), 1); is_("refused", run("curl", "http://127.0.0.1:1/"), 7); is_("no host", run("curl", "http://no.such.invalid/"), 6); is_("no scheme", run("curl", U[7:]), 0, b"</>")
# files
is_("wget", run("wget", U + "big"), 0, b""); ok(read("big") == big, "saved"); is_("wget again", run("wget", U + "big"), 0); ok(read("big.1") == big, "another name")
is_("complete", run("wget", "-c", U + "big"), 0); ok(read("big") == big, "as it was"); open(D + "/big", "wb").write(big[:12345]); is_("-c", run("wget", "-c", U + "big"), 0); ok(read("big") == big and any("bytes=12345-" in x for x in asked[0][0]), "went on")
open(D + "/big", "wb").write(big[:999]); is_("-C -", run("curl", "-C", "-", "-O", U + "big"), 0); ok(read("big") == big, "curl went on")
open(D + "/n", "wb").write(big[:999]); is_("no ranges", run("wget", "-c", "-O", "n", U + "norange"), 0); ok(read("n") == big, "from the start")
is_("weak", run("wget", "-q", U + "weak"), 0); ok(read("weak") == big and len(asked) == 4, "four pieces", len(asked)); is_("liar", run("wget", "-q", U + "liar"), 4)
is_("404", run("wget", U + "none"), 8); ok(not os.path.exists(D + "/none"), "no file"); is_("-O -", run("wget", "-qO-", U + "lf"), 0, b"hi"); r = run("wget", "-q", U); ok(r[2] == "" and read("index.html") == b"</>", "-q")
run("wget", "-q", U + "p/a%2F..%2Fb%1Bc.txt?x=/y"); ok(os.path.exists(D + "/a_.._b_c.txt"), "a safe name", os.listdir(D)); run("wget", "-q", U + "%2e%2e"); ok(os.path.exists(D + "/index.html.1"), "..", os.listdir(D)); run("wget", "-q", U + "l" * 50 + ".tar.gz"); ok(any(x.startswith("lll") and x.endswith(".gz") and len(x) == 27 for x in os.listdir(D)), "short", os.listdir(D))
is_("cannot write", run("wget", "-O", "none/x", U), 3); is_("full", run("curl", "-s", "-o", "/dev/full", U + "big"), 23); r = subprocess.run("%s/curl -s %sbig | head -c 10 | wc -c" % (W, U), shell=True, capture_output=True); ok(r.stdout.strip() == b"10" and not r.stderr, "head", r)
for a in ([], ["-Z", U], [U, U], ["-o"], ["--help"], ["-d", "@none", U]): ok(run("curl", *a)[0] in (2, 26), "usage", a)
# the same as the real one
if shutil.which("curl"):
    for a in (["-L", U + sent("../q")[1:]], ["-i", U + "lf"], ["-d", "a", "-d", "b", U + "echo"], [U + "chunks"], ["-f", U + "none"], [U + "chunkcut"], [U + "nothing"], ["-L", "--max-redirs", "10", U + "loop"]):
        x = subprocess.run(["curl", "-s", *a], capture_output=True); a = [y for y in a if y not in ("--max-redirs", "10")]; y = run("curl", "-s", *a); ok((x.returncode, x.stdout) == y[:2] or "-i" in a, "not as curl", (a, x.returncode, x.stdout[:90], y[0], y[1][:90]))
# https, with certificates of our own
def ssl_(*a, **k): subprocess.run(["openssl", *a], cwd=W, check=True, capture_output=True, **k)
def make(name, issuer=None, cn="x", san="DNS:localhost,IP:127.0.0.1", days=90, kind=("-newkey", "rsa:2048"), ca=False, start=None):
    ssl_("req", "-new", "-nodes", *kind, "-keyout", name + ".key", "-out", name + ".csr", "-subj", "/CN=" + cn)
    open(W + "/ext", "w").write("subjectAltName=%s\nbasicConstraints=critical,CA:%s\n" % (san, "TRUE" if ca else "FALSE"))
    ssl_("x509", "-req", "-in", name + ".csr", *(["-CA", issuer + ".crt", "-CAkey", issuer + ".key", "-CAcreateserial"] if issuer else ["-key", name + ".key"]), "-days", str(days), "-extfile", "ext", "-out", name + ".crt")
P256 = ("-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256"); P384 = ("-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-384")
make("ca", cn="Our CA", ca=True); make("ca2", cn="Our CA", ca=True, kind=P384); make("mid", "ca2", cn="Middle", ca=True, kind=P256); make("other", cn="Other CA", ca=True)
make("good", "ca"); make("ec", "mid", kind=P256); make("late", "ca", days=-1); make("name", "ca", san="DNS:elsewhere.net"); make("foreign", "other"); make("fake", "good"); make("self"); make("big4", "ca", kind=("-newkey", "rsa:4096"))
def tls(name, *more, hi=ssl.TLSVersion.TLSv1_2, lo=ssl.TLSVersion.TLSv1_2, ciphers=None):
    open(W + "/chain", "w").write("".join(open(W + "/%s.crt" % x).read() for x in (name, *more))); c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.minimum_version = lo; c.maximum_version = hi
    if ciphers: c.set_ciphers(ciphers)
    c.load_cert_chain(W + "/chain", W + "/%s.key" % name); return "https://localhost:%d/" % server(c)
G = tls("good"); r = run("curl", G); ok(r[0] == 60 and "no certificates" in r[2], "no roots", r)
open(W + "/two", "w").write(open(W + "/ca.crt").read() + open(W + "/ca2.crt").read()); subprocess.run([sys.executable, "-W", "ignore", A + "/roots.py", W + "/two", W + "/roots"], check=True, stdout=subprocess.DEVNULL)
EC = tls("ec", "mid"); is_("https", run("curl", G + "big"), 0, big); is_("ec, two of one name", run("curl", EC + "chunks"), 0, big); is_("4096", run("curl", tls("big4") + "big"), 0, big)
for c in ("ECDHE-RSA-AES128-GCM-SHA256", "ECDHE-RSA-AES256-GCM-SHA384", "ECDHE-RSA-CHACHA20-POLY1305"): is_(c, run("curl", tls("good", ciphers=c) + "big"), 0, big)
for n, w in (("late", "out of date"), ("name", "another server"), ("foreign", "nobody"), ("self", "nobody")): r = run("curl", tls(n)); ok(r[0] == 60 and w in r[2], n, r)
r = run("curl", tls("fake", "good")); ok(r[0] == 60 and r[1] == b"", "signed by one that may not", r); r = run("curl", tls("good", lo=ssl.TLSVersion.TLSv1_3, hi=ssl.TLSVersion.TLSv1_3)); ok(r[0] == 35 and "1.2" in r[2], "1.3", r)
open(W + "/own", "w").write("# mine\njunk\n" + open(W + "/other.crt").read() + open(W + "/self.crt").read()); is_("own CA", run("curl", tls("foreign")), 0, b"</>"); is_("own server", run("curl", tls("self")), 0, b"</>"); is_("late still", run("curl", tls("late")), 60)
is_("cut without a goodbye", run("curl", G + "cutoff"), 18); is_("the end with one", run("curl", G + "close"), 0, big); is_("stops", run("curl", G + "stops"), 28); is_("not https", run("curl", G.replace("https", "http")), 52); r = run("curl", U.replace("http", "https")); ok(r[0] in (35, 28), "http there", r)
is_("post", run("curl", "-d", "@f", G + "echo"), 0, b"POST /echo HTTP/1.1\n" + big[:20000]); is_("go to https", run("curl", "-L", U + sent(G + "x")[1:]), 0, b"</x>"); is_("weak https", run("wget", "-qO", "w", EC + "weak"), 0); ok(read("w") == big, "weak https")
run("curl", "-L", "-u", "me:pw", G + sent(U + "x")[1:]); ok(len(asked) == 2 and not any(x.startswith("Auth") for x in asked[1][0]), "password from https to http")
whole = open(W + "/roots", "rb").read()
for i in range(40): t = bytearray(whole); t[random.randrange(12)] = random.randrange(256); open(W + "/roots", "wb").write(t[:random.randrange(len(t))]); run("curl", "-s", G)
def some(n):
    for i in range(n, 240, 8): run("curl", "-sL", U + "random/%d" % i) if i % 2 else run("wget", "-qO", "r%d" % n, U + "random/%d" % i)
T = [threading.Thread(target=some, args=(n,)) for n in range(8)]; [t.start() for t in T]; [t.join() for t in T]
print("web:", bad, "bad"); shutil.rmtree(W); sys.exit(bad != 0)
