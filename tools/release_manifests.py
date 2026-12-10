#!/usr/bin/env python3
"""Write, or with --check verify, SOURCE-BUNDLE-MANIFEST.json and BUILD-INPUTS.json.

The published tree is every tracked file except the private CI inputs (ci/, .github/).
Writing needs git (the file list); checking needs only the extracted tree.
"""
import hashlib, json, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PRIVATE = ("ci/", ".github/")
NOT_BUILD_INPUTS = {"BUILD-INPUTS.json", "README.md", "RELEASE-BUILD-PINS.json", "RELEASE.md",
                    "docs/media/bb1-hub-card.jpg", "fmhub.json", "SOURCE-BUNDLE-MANIFEST.json"}
ALGO = ("SHA256 of UTF-8 path + one space + lowercase file SHA256 lines, sorted by path and "
        "joined with LF without trailing LF")


def sha(path):
    return hashlib.sha256((ROOT / path).read_bytes()).hexdigest()


def tree(files):
    return hashlib.sha256("\n".join(f"{p} {h}" for p, h in sorted(files.items())).encode()).hexdigest()


def build(paths):
    pins = json.loads((ROOT / "RELEASE-BUILD-PINS.json").read_text())
    inputs = {p: sha(p) for p in paths if p not in NOT_BUILD_INPUTS}
    b = {"schema": "bb1-native-build-inputs/v1", "version": pins["version"], "product": pins["product"],
         "unchanged_from_reproduced_native_build": True,
         "application_sha256": pins["expected_app_sha256"], "loader_sha256": pins["loader_sha256"],
         "fwsc_sha256": pins["expected_package_sha256"],
         "inputs_tree_sha256": tree(inputs), "inputs_tree_hash_algorithm": ALGO + ".",
         "files": dict(sorted(inputs.items()))}
    return pins, b


def manifest(pins, paths):
    files = {p: sha(p) for p in paths if p != "SOURCE-BUNDLE-MANIFEST.json"}
    return {"schema": "bb1-corresponding-source/v2", "product": pins["product"], "version": pins["version"],
            "source_commit": pins["source_commit"], "status": f"BB1 {pins['version']} corresponding source",
            "source_tree_sha256": tree(files),
            "tree_hash_algorithm": ALGO + "; excludes SOURCE-BUNDLE-MANIFEST.json itself.",
            "expected_app_sha256": pins["expected_app_sha256"],
            "expected_package_sha256": pins["expected_package_sha256"],
            "expected_loader_ota_sha256": pins["loader_sha256"],
            "files": dict(sorted(files.items()))}


def dump(name, data):
    (ROOT / name).write_text(json.dumps(data, indent=2) + "\n")


if "--check" in sys.argv:
    m = json.loads((ROOT / "SOURCE-BUNDLE-MANIFEST.json").read_text())
    paths = sorted(m["files"]) + ["SOURCE-BUNDLE-MANIFEST.json"]
    pins, b = build(paths)
    bad = [n for n, want in (("BUILD-INPUTS.json", b), ("SOURCE-BUNDLE-MANIFEST.json", manifest(pins, paths)))
           if json.loads((ROOT / n).read_text()) != want]
    if bad:
        raise SystemExit("differs from the tree: " + ", ".join(bad))
    print(f"source tree {m['source_tree_sha256']} ({len(m['files'])} files): matches")
else:
    out = subprocess.check_output(["git", "-C", str(ROOT), "ls-files", "-z"]).decode().split("\0")
    paths = sorted(p for p in out if p and not p.startswith(PRIVATE))
    for extra in ("BUILD-INPUTS.json", "SOURCE-BUNDLE-MANIFEST.json"):
        if extra not in paths:
            paths.append(extra)
    pins, b = build(paths)
    dump("BUILD-INPUTS.json", b)
    dump("SOURCE-BUNDLE-MANIFEST.json", manifest(pins, paths))
    print(f"{len(paths) - 1} files listed")
