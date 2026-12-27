#!/usr/bin/env python3
"""roots.py ca-certificates.crt roots: pack the certificates that browsers trust.

8 bytes "ROOTS 1\\n", the number of them, then for each its name (SHA-256) and where
its key is, sorted. A key: type (1 RSA, 2 EC), curve or length of the exponent, length
of the modulus or point, then those bytes. Numbers are little endian."""
import hashlib, re, struct, sys
from cryptography import x509
from cryptography.hazmat.primitives.asymmetric import rsa, ec
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
CURVE = {"secp256r1": 23, "secp384r1": 24, "secp521r1": 25}
big = lambda n: n.to_bytes((n.bit_length() + 7) // 8, "big")
keys = []
for p in re.findall(rb"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----", open(sys.argv[1], "rb").read(), re.S):
    c = x509.load_pem_x509_certificate(p); k = c.public_key(); name = hashlib.sha256(c.subject.public_bytes()).digest()
    # The name as it stands in the certificate, or its hash would be another
    assert c.subject.public_bytes() in c.public_bytes(Encoding.DER)
    if isinstance(k, rsa.RSAPublicKey):
        n = k.public_numbers(); e = big(n.e); n = big(n.n); assert len(n) + len(e) <= 520; keys.append((name, struct.pack("<BBH", 1, len(e), len(n)) + n + e))
    elif isinstance(k, ec.EllipticCurvePublicKey) and k.curve.name in CURVE:
        q = k.public_bytes(Encoding.X962, PublicFormat.UncompressedPoint); keys.append((name, struct.pack("<BBH", 2, CURVE[k.curve.name], len(q)) + q))
    else: print("left out:", c.subject.rfc4514_string())
keys = sorted(set(keys)); at = 12 + 36 * len(keys); index = data = b""
for n, k in keys: index += n + struct.pack("<I", at + len(data)); data += k
open(sys.argv[2], "wb").write(b"ROOTS 1\n" + struct.pack("<I", len(keys)) + index + data)
print(len(keys), "certificates,", at + len(data), "bytes")
