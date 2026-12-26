#!/usr/bin/env python3
"""Test ftpd on this computer, with Python's and curl's FTP clients."""
import ftplib, io, os, random, signal, socket, subprocess, sys, tempfile, time
H = os.path.dirname(os.path.abspath(__file__)); bad = 0
W = tempfile.mkdtemp(prefix="ftpd-")
def ok(good, what, more=""):
    global bad
    if not good: bad += 1; print("FAIL ", what, more)
def fails(f, *a):
    try: f(*a); return ""
    except ftplib.Error as e: return str(e)
subprocess.run(["cc", "-w", "-g", "-DON_PC", '-DCONF="%s/conf"' % W, "-fsanitize=address,undefined", "-o", W + "/ftpd",
                H + "/../../utils/ftpd.c"], check=True)
log = open(W + "/log", "w"); C = W + "/conf"
def refuses(text):
    open(C, "w").write(text); r = subprocess.run([W + "/ftpd"], capture_output=True, text=True, timeout=5); os.unlink(C)
    return r.returncode == 1 and "needs" in r.stderr and "secret" not in r.stderr
ok(refuses("#ftp_user=me\n#ftp_password=secret\n") and refuses("") and refuses("ftp_user=me\nftp_password=" + "x" * 64), "no login in its file")
# its own file goes before the card
open(C, "w").write("# mine\r\nftp_user=other\r\nftp_password=a b=c\r\n")
subprocess.run([W + "/ftpd"], check=True, stdout=log, stderr=log)
f = ftplib.FTP(); f.connect("127.0.0.1", 2121, 10); ok(f.login("other", "a b=c")[:3] == "230", "its own file"); f.quit()
subprocess.run(["pkill", "-f", "^" + W + "/ftpd"]); time.sleep(.3); os.unlink(C)
subprocess.run([W + "/ftpd"], check=True, stdout=log, stderr=log, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0:log_path=" + W + "/asan"))
D = W + "/files"; os.mkdir(D)
ok(open(C).read() == "ftp_user=me\nftp_password=secret\n" and os.stat(C).st_mode & 0o777 == 0o600, "copied from the card")
def client():
    f = ftplib.FTP(); f.connect("127.0.0.1", 2121, 10); f.login("me", "secret"); f.cwd(D); return f
try:
    f = ftplib.FTP(); f.connect("127.0.0.1", 2121, 10)
    ok("530" in fails(f.cwd, "/"), "nothing without a password")
    ok("530" in fails(f.login, "me", "secre"), "wrong password")
    ok("530" in fails(f.login, "you", "secret"), "wrong name")
    f.close()
    f = client(); ok(f.pwd() == D, "pwd")
    big = random.randbytes(300001)
    for active in (0, 1):
        f.set_pasv(not active)
        f.storbinary("STOR big", io.BytesIO(big)); b = io.BytesIO(); f.retrbinary("RETR big", b.write)
        ok(b.getvalue() == big and open(D + "/big", "rb").read() == big, "there and back", active)
    f.set_pasv(True); f.af = socket.AF_INET6; f.storbinary("STOR e", io.BytesIO(b"")); f.af = socket.AF_INET
    ok(os.path.getsize(D + "/e") == 0, "EPSV, empty file")
    b = io.BytesIO(); f.retrbinary("RETR big", b.write, rest=299990); ok(b.getvalue() == big[299990:], "from the middle")
    f.storbinary("STOR big", io.BytesIO(b"xy"), rest=1); ok(open(D + "/big", "rb").read() == big[:1] + b"xy" + big[3:], "write in the middle")
    f.storbinary("APPE e", io.BytesIO(b"end")); f.storbinary("APPE e", io.BytesIO(b"end")); ok(open(D + "/e").read() == "endend", "append")
    os.chmod(D + "/e", 0o750); f.storbinary("STOR e", io.BytesIO(b"new")); ok(os.stat(D + "/e").st_mode & 0o777 == 0o750, "keeps the mode")
    ok(f.size("e") == 3, "size"); f.mkd("sub"); f.cwd("sub"); f.cwd(".."); f.rename("e", "sub/f")
    l = []; f.dir(l.append); ok(len(l) == 2 and l[0][0] in "-d" and any(x.endswith(" 300001 ") or " 300001 " in x for x in l), "list", l)
    ok(sorted(f.nlst()) == ["big", "sub"] and f.nlst("sub") == ["f"], "nlst")
    ok("550" in fails(f.rmd, "sub"), "rmdir of a full one"); f.delete("sub/f"); f.rmd("sub"); ok(os.listdir(D) == ["big"], "deleted")
    ok("550" in fails(f.retrbinary, "RETR none", print) and "550" in fails(f.retrbinary, "RETR " + D, print), "no such file")
    ok("553" in fails(f.sendcmd, "DELE " + "x" * 252), "long name")
    ok("50" in fails(f.sendcmd, "FOO bar") and "50" in fails(f.sendcmd, "x" * 3000), "rubbish")
    ok("425" in fails(f.sendcmd, "RETR big"), "no PASV"); ok("501" in fails(f.sendcmd, "PORT 1,2,3,4,99,99"), "PORT to another")
    for i in range(400): os.symlink("big", D + "/a file with a name %03d" % i)
    ok(len(f.nlst()) == 401, "a long list"); [os.unlink(D + "/a file with a name %03d" % i) for i in range(400)]
    # a connection that goes away half way
    s = f.transfercmd("STOR big"); s.sendall(b"z" * 5000); time.sleep(.2)
    ok(open(D + "/big", "rb").read(1) == big[:1] and os.path.exists(D + "/big.ftp"), "old file until the end")
    s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\1\0\0\0\0\0\0\0"); s.close(); e = fails(f.voidresp)
    ok("451" in e and sorted(os.listdir(D)) == ["big"] and os.path.getsize(D + "/big") == 300001, "lost connection", e)
    g = client(); ok(g.nlst() == ["big"] and f.nlst() == ["big"], "two at once"); g.quit(); f.quit()
    c = ["curl", "-sS", "-u", "me:secret", "--max-time", "20"]; u = "ftp://127.0.0.1:2121/" + D + "/"
    open(W + "/x", "wb").write(big)
    subprocess.run(c + ["-T", W + "/x", u + "c1"], check=True); r = subprocess.run(c + [u + "c1"], capture_output=True)
    ok(r.stdout == big, "curl", r.stderr); r = subprocess.run(c + ["-Q", "DELE " + D + "/c1", u], capture_output=True); ok(b"big" in r.stdout, "curl list", r.stderr)
    # rubbish
    for i in range(30):
        s = socket.create_connection(("127.0.0.1", 2121), 5); s.sendall(b"USER me\r\nPASS secret\r\nCWD " + D.encode() + b"\r\n")
        words = [b"LIST", b"STOR", b"PASV", b"RETR", b"REST", b"RNTO", b"RNFR", b"PORT", b"SIZE", b"EPSV", b"NLST", b"MODE", b"TYPE"]
        for j in range(40): s.sendall(random.choice(words) + b" " + random.randbytes(random.choice((0, 3, 300))).replace(b"/", b"") + b"\r\n") if random.random() < .9 else None
        s.close()
    f = client(); f.voidcmd("NOOP"); f.quit()
finally:
    subprocess.run(["pkill", "-f", "^" + W + "/ftpd"])
a = [x for x in os.listdir(W) if x.startswith("asan")]
ok(not a, "memory faults", a and open(W + "/" + a[0]).read()[:1500])
subprocess.run(["rm", "-rf", W]); print("ftpd:", bad, "bad"); sys.exit(bad != 0)
