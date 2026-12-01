#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build a FreeBSD sysroot: a release's base.txz plus binary packages and their dependencies.

usage: make_sysroot.py <base.txz> <packagesite.yaml> <repo-url> <sysroot> <package>...

SKIP_PACKAGES lists runtime-only dependencies that linking does not need (compilers, Python...).
"""
import json
import os
import subprocess
import sys
import time
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pkgsum

base, site, repo, root, *wanted = sys.argv[1:]
cache = os.path.expanduser("~/dl/pkgcache")
os.makedirs(cache, exist_ok=True)
os.makedirs(root, exist_ok=True)

if not os.path.exists(os.path.join(root, "usr/include/c++/v1/__config")):
    print("extracting", base, flush=True)
    subprocess.run(["bsdtar", "-xf", base, "-C", root, "./lib", "./usr/lib", "./usr/include", "./usr/libdata",
                    "./libexec"], check=True)

packages = {}
with open(site) as lines:
    for line in lines:
        package = json.loads(line)
        packages[package["name"]] = package

skip = set(os.environ.get("SKIP_PACKAGES", "").split())
closure, pending = [], list(wanted)
while pending:
    name = pending.pop()
    if name in closure or name in skip:
        continue
    closure.append(name)
    pending.extend(packages[name].get("deps", {}).keys())
print(len(closure), "packages", flush=True)

for name in sorted(closure):
    package = packages[name]
    path = os.path.join(cache, os.path.basename(package["repopath"]))
    if not os.path.exists(path) or not pkgsum.matches(path, package["sum"]):
        for attempt in range(8):
            try:
                urllib.request.urlretrieve(f"{repo}/{package['repopath']}", path)
                break
            except Exception as error:  # 429 from the mirror: wait and retry
                print("retry", name, error, flush=True)
                time.sleep(5 * (attempt + 1))
        if not pkgsum.matches(path, package["sum"]):
            sys.exit(f"checksum mismatch for {name}")
    subprocess.run(["bsdtar", "-xf", path, "-C", root, "--exclude", "+*"], check=True)
print("sysroot ready:", root, flush=True)
