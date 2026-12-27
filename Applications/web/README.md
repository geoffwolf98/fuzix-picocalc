wget and curl, one program with two names. `fetch.c` is HTTP and `tls.c` the
encryption, both our own. They use BearSSL by Thomas Pornin, version of 6 April 2026
(7bea48e5e850ab4cafbe68d3765cdaba13a86d6f), under the MIT licence in `bearssl/LICENSE.txt`.

One change in BearSSL: `src/x509/x509_minimal.c` (and the `.t0` it comes from) asks
`br_x509_find_root()` for a trusted certificate by the hash of its name, where it had
a list of all of them in memory.

`roots` is the list of certificates from Mozilla, as browsers use it, taken from the
package ca-certificates of Ubuntu by `roots.py` (names as SHA-256, and the public
keys). The list is under the Mozilla Public License 2.0, https://mozilla.org/MPL/2.0/
