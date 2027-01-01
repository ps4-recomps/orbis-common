#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Zero-game-code and zero-host-path leak scanner for ps4-recomps repositories.

Usage:
    python3 tools/leak_scan.py [repo_root]
"""
import os
import re
import subprocess
import sys

FORBIDDEN_EXTS = (
    ".pkg", ".bin", ".elf", ".self", ".prx", ".sprx", ".sfo", ".rif",
    ".dcx", ".bnd", ".bdt", ".bhd", ".mp4", ".at9", ".so", ".dll",
    ".exe", ".appimage", ".apk", ".log", ".dat", ".cache", ".spv",
)

TEXT_PATTERNS = [
    (re.compile(r"[A-Za-z]:\\Users\\|/Users/[A-Za-z0-9._-]+/|/home/[A-Za-z0-9._-]+/"), "absolute user home path"),
    (re.compile(r"ghp_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|BEGIN (RSA |OPENSSH )?PRIVATE KEY"), "secret or private key"),
]


def tracked_files(root: str):
    out = subprocess.check_output(["git", "-C", root, "ls-files", "-z"], text=True)
    return [p for p in out.split("\0") if p]


def main() -> int:
    root = sys.argv[1] if len(sys.argv) > 1 else os.getcwd()
    findings = []
    files = tracked_files(root)
    for rel in files:
        low = rel.lower()
        if low.endswith(FORBIDDEN_EXTS):
            findings.append((rel, "forbidden binary or dump-derived extension"))
            continue
        full = os.path.join(root, rel)
        if not os.path.isfile(full):
            continue
        # Skip self-test patterns in this scanner script
        if rel.replace("\\", "/").endswith("tools/leak_scan.py"):
            continue
        try:
            with open(full, "rb") as f:
                raw = f.read(512 * 1024)
            if b"\0" in raw:
                continue
            txt = raw.decode("utf-8", errors="ignore")
        except OSError:
            continue
        for pat, desc in TEXT_PATTERNS:
            for m in pat.finditer(txt):
                # Allow self-contained dummy Virtual Online RSA key inc files if clearly marked
                if "vonline_rsa_key.inc" in rel and "PRIVATE KEY" in m.group(0):
                    continue
                findings.append((rel, f"{desc}: {m.group(0)}"))

    if findings:
        print(f"leak_scan: FAILED ({len(findings)} finding(s) across {len(files)} tracked files)")
        for rel, msg in findings:
            print(f"  FLAG: {rel} -> {msg}")
        return 1
    print(f"leak_scan: PASS ({len(files)} tracked files clean)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
