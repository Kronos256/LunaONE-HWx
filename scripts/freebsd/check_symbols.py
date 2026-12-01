#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Resolve a FreeBSD binary's dynamic symbols against a release's libraries, as ld-elf.so.1 does.

usage: check_symbols.py <binary> <base-libs-dir> <sysroot>
The base directory holds that release's libc, libc++, libcxxrt, libthr, libm, libgcc_s and libz;
the other libraries (GTK, FFmpeg...) come from the sysroot's packages.
"""
import os
import subprocess
import sys

binary, base, sysroot = sys.argv[1:]
search = [os.path.join(base, "lib"), os.path.join(base, "usr/lib"), os.path.join(sysroot, "lib"),
          os.path.join(sysroot, "usr/lib"), os.path.join(sysroot, "usr/local/lib")]


def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True).stdout


def needed(path):
    return [line.split("[")[1].split("]")[0] for line in run("llvm-readelf", "-d", path).splitlines()
            if "(NEEDED)" in line]


def find(name):
    for directory in search:
        path = os.path.join(directory, name)
        if os.path.exists(path):
            return path
    return None


missing_libraries, libraries, pending = [], [], needed(binary)
while pending:
    name = pending.pop(0)
    if name in [entry[0] for entry in libraries] or name in missing_libraries:
        continue
    path = find(name)
    if not path:
        missing_libraries.append(name)
        continue
    libraries.append((name, path))
    pending.extend(needed(path))

defined = set()
for _, path in libraries:
    for line in run("llvm-nm", "-D", "--defined-only", path).splitlines():
        symbol = line.split()[-1].replace("@@", "@")
        defined.add(symbol)
        defined.add(symbol.split("@")[0] + "@*")

missing = []
for line in run("llvm-nm", "-D", "--undefined-only", binary).splitlines():
    kind, symbol = line.split()[-2:]
    if kind in ("w", "v"):  # weak: optional at run time
        continue
    if symbol in defined or ("@" not in symbol and symbol + "@*" in defined):
        continue
    missing.append(symbol)

print(f"{os.path.basename(binary)} vs {base}: {len(libraries)} libraries, "
      f"{len(missing_libraries)} missing libraries, {len(missing)} missing symbols")
for name in missing_libraries:
    print("  missing library:", name)
for symbol in missing[:20]:
    print("  missing symbol:", symbol)
sys.exit(1 if missing or missing_libraries else 0)
