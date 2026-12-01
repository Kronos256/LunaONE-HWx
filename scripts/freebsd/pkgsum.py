# SPDX-License-Identifier: GPL-3.0-only
# Checks a FreeBSD package against the "sum" of its repository's packagesite.yaml.
import hashlib

ALPHABET = "ybndrfg8ejkmcpqxot1uwisza345h769"


def base32(data):
    # pkg's own base32 (libpkg/pkg_checksum.c): low bits first.
    out, remain = [], -1
    for i, byte in enumerate(data):
        step = i % 5
        if step == 0:
            out.append(ALPHABET[byte & 0x1F]); remain = byte >> 5
        elif step == 1:
            x = remain | byte << 3
            out += [ALPHABET[x & 0x1F], ALPHABET[x >> 5 & 0x1F]]; remain = x >> 10
        elif step == 2:
            x = remain | byte << 1
            out.append(ALPHABET[x & 0x1F]); remain = x >> 5
        elif step == 3:
            x = remain | byte << 4
            out += [ALPHABET[x & 0x1F], ALPHABET[x >> 5 & 0x1F]]; remain = x >> 10 & 0x3
        else:
            x = remain | byte << 2
            out += [ALPHABET[x & 0x1F], ALPHABET[x >> 5 & 0x1F]]; remain = -1
    if remain >= 0:
        out.append(ALPHABET[remain])
    return "".join(out)


def matches(path, expected):
    data = open(path, "rb").read()
    kind, _, value = expected.partition("$")
    if not value:  # plain hex SHA-256
        return hashlib.sha256(data).hexdigest() == expected
    if kind == "2":
        return base32(hashlib.blake2b(data).digest()) == value
    if kind == "0":
        return base32(hashlib.sha256(data).digest()) == value
    if kind == "1":
        return hashlib.sha256(data).hexdigest() == value
    raise ValueError("unknown checksum type " + kind)
