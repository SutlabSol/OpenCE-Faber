#!/usr/bin/env python3
"""Synchronize or verify FaberCE (OpenCE : Faber) SemVer strings across source, docs, and metadata."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FORGE_ENGINE_H = ROOT / "port" / "forge" / "include" / "forge_engine.h"
CREDITS_C = ROOT / "port" / "linux" / "game" / "faber_credits.c"
STATS_C = ROOT / "port" / "linux" / "game" / "firefight_stats.c"
README_MD = ROOT / "README.md"
ASSET_PROV = ROOT / "ASSET_PROVENANCE.json"
CHANGELOG_MD = ROOT / "CHANGELOG.md"

SEMVER_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)$")


def read_forge_version() -> str:
    text = FORGE_ENGINE_H.read_text(encoding="utf-8")
    m = re.search(r'#define\s+FORGE_VERSION_STRING\s+"(\d+\.\d+\.\d+)"', text)
    if not m:
        raise ValueError(f"Could not find FORGE_VERSION_STRING in {FORGE_ENGINE_H}")
    return m.group(1)


def _sub_required(text: str, pattern: str, repl: str, label: str, count: int = 0) -> str:
    new_text, n = re.subn(pattern, repl, text, count=count)
    if n == 0:
        raise RuntimeError(f"Pattern not found while updating {label}: {pattern}")
    return new_text


def check_sync(quiet: bool = False) -> tuple[bool, list[str], str]:
    errors: list[str] = []
    ver = read_forge_version()

    credits_txt = CREDITS_C.read_text(encoding="utf-8")
    if f'#define FABER_CREDITS_VERSION "{ver}"' not in credits_txt:
        errors.append(f"{CREDITS_C.relative_to(ROOT)}: FABER_CREDITS_VERSION != '{ver}'")

    stats_txt = STATS_C.read_text(encoding="utf-8")
    if f'"client_version": "{ver}"' not in stats_txt and f'\\"client_version\\": \\"{ver}\\"' not in stats_txt:
        errors.append(f"{STATS_C.relative_to(ROOT)}: client_version != '{ver}'")

    readme_txt = README_MD.read_text(encoding="utf-8")
    if f"FaberCE v{ver}" not in readme_txt:
        errors.append(f"README.md: missing 'FaberCE v{ver}'")

    prov = json.loads(ASSET_PROV.read_text(encoding="utf-8"))
    if prov.get("version") != ver:
        errors.append(f"ASSET_PROVENANCE.json: version '{prov.get('version')}' != '{ver}'")

    cl_txt = CHANGELOG_MD.read_text(encoding="utf-8")
    if f"## FaberCE v{ver}" not in cl_txt:
        errors.append(f"CHANGELOG.md: missing '## FaberCE v{ver}'")

    if not quiet:
        if errors:
            for e in errors:
                print(f"[FAIL] {e}", file=sys.stderr)
        else:
            print(f"[PASS] FaberCE version {ver} synchronized across headers, C sources, docs, and manifest.")
    return (len(errors) == 0), errors, ver


def write_version(new_ver: str) -> None:
    t = FORGE_ENGINE_H.read_text(encoding="utf-8")
    t = _sub_required(t, r'(Network Protocol Isolation \(v)\d+\.\d+\.\d+', rf"\g<1>{new_ver}", "forge_engine.h comment")
    t = _sub_required(t, r'(#define\s+FORGE_VERSION_STRING\s+")\d+\.\d+\.\d+(")', rf"\g<1>{new_ver}\2", "forge_engine.h FORGE_VERSION_STRING")
    FORGE_ENGINE_H.write_text(t, encoding="utf-8")

    t = CREDITS_C.read_text(encoding="utf-8")
    t = _sub_required(t, r'(#define\s+FABER_CREDITS_VERSION\s+")\d+\.\d+\.\d+(")', rf"\g<1>{new_ver}\2", "faber_credits.c")
    CREDITS_C.write_text(t, encoding="utf-8")

    t = STATS_C.read_text(encoding="utf-8")
    t = _sub_required(t, r'((?:\\)?"client_version(?:\\)?"\s*:\s*(?:\\)?")\d+\.\d+\.\d+((?:\\)?")', rf"\g<1>{new_ver}\2", "firefight_stats.c")
    STATS_C.write_text(t, encoding="utf-8")

    t = README_MD.read_text(encoding="utf-8")
    t = _sub_required(t, r'(FaberCE v)\d+\.\d+\.\d+', rf"\g<1>{new_ver}", "README.md")
    README_MD.write_text(t, encoding="utf-8")

    t = ASSET_PROV.read_text(encoding="utf-8")
    t = _sub_required(t, r'("version"\s*:\s*")\d+\.\d+\.\d+(")', rf"\g<1>{new_ver}\2", "ASSET_PROVENANCE.json", count=1)
    ASSET_PROV.write_text(t, encoding="utf-8")

    cl = CHANGELOG_MD.read_text(encoding="utf-8")
    if f"## FaberCE v{new_ver}" not in cl:
        heading = f"## FaberCE v{new_ver}\n- Maintenance release.\n\n"
        if cl.startswith("# Changelog"):
            idx = cl.find("\n")
            cl = cl[: idx + 1] + "\n" + heading + cl[idx + 1 :].lstrip("\r\n")
        else:
            cl = heading + cl
        CHANGELOG_MD.write_text(cl, encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser(description="Bump or verify FaberCE SemVer version.")
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--check", action="store_true", help="Verify all version strings match.")
    g.add_argument("--patch", action="store_true", help="Increment PATCH (X.Y.Z -> X.Y.(Z+1)).")
    g.add_argument("--minor", action="store_true", help="Increment MINOR (X.Y.Z -> X.(Y+1).0).")
    g.add_argument("--major", action="store_true", help="Increment MAJOR (X.Y.Z -> (X+1).0.0).")
    g.add_argument("--set", dest="set_ver", metavar="X.Y.Z", help="Set exact SemVer version.")
    args = ap.parse_args()

    if args.check:
        ok, _, _ = check_sync()
        return 0 if ok else 1

    cur = read_forge_version()
    maj, mnr, pat = (int(x) for x in cur.split("."))
    if args.patch:
        new_ver = f"{maj}.{mnr}.{pat + 1}"
    elif args.minor:
        new_ver = f"{maj}.{mnr + 1}.0"
    elif args.major:
        new_ver = f"{maj + 1}.0.0"
    else:
        raw = args.set_ver.strip()
        if not SEMVER_RE.match(raw):
            print(f"[FAIL] Invalid SemVer string: '{raw}'", file=sys.stderr)
            return 2
        new_ver = raw

    write_version(new_ver)
    print(f"Bumped FaberCE version: {cur} -> {new_ver}")
    ok, _, _ = check_sync()
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
