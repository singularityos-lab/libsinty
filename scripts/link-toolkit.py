#!/usr/bin/env python3
"""Make Foundation packages link the shared libraries of sit and libsinty.

usage: link-toolkit.py TOOLKIT TREE

TOOLKIT holds the sources the libraries are built from, sit and libsinty side
by side. The packages in TREE, which may be TOOLKIT itself, take them from
there instead of the registry.

The name of a library holds the digest of its package, so a program has to
depend on the very package the library was built from. The other registry
packages are held to the versions of the locks, first of all those of the
toolkit: a program and the libraries it loads have to agree on them.
"""
import os
import re
import sys
from pathlib import Path

SHARED = ("sit", "sit.gio", "sinty", "sinty.i18n", "sinty.mediasources", "sinty.messaging",
          "sinty.shellplugins")
FIELD = r"^{} (\S+)$"


def field(manifest, name):
    return re.search(FIELD.format(name), manifest.read_text(), re.M)[1]


def locked(lock):
    """The registry packages of a lock, with their versions."""
    if not lock.exists():
        return {}
    return dict(re.findall(r"^package (\S+) (\S+) \S+ registry", lock.read_text(), re.M))


def main():
    toolkit, tree = (Path(argument).resolve() for argument in sys.argv[1:3])
    packages = {field(manifest, "name"): manifest
                for manifest in toolkit.rglob("foundation.package")}
    pinned = {}
    for name in SHARED:
        pinned.update(locked(packages[name].parent / "foundation.lock"))

    manifests = list(tree.rglob("foundation.package"))
    parts = {(manifest.parent / folder).resolve() for manifest in manifests
             for folder in re.findall(r"^dependency \S+ \S+ path (\S+)", manifest.read_text(), re.M)}
    for manifest in manifests:
        # What is linked on its own gets every version, also of what it takes indirectly.
        whole = manifest.parent not in parts and (
            toolkit != tree or field(manifest, "name") in SHARED)
        own = locked(manifest.parent / "foundation.lock") if whole else {}
        versions = {**own, **pinned}
        declared = set()

        def source(match):
            name, version, rest = match.groups()
            declared.add(name)
            if name not in packages:
                return f"dependency {name} {versions.get(name, version)} registry foundation{rest}"
            folder = os.path.relpath(packages[name].parent, manifest.parent)
            link = " link shared" if name in SHARED else ""
            return f"dependency {name} {field(packages[name], 'version')} path {folder}{link}{rest}"

        text = re.sub(r"^dependency (\S+) (\S+) registry foundation(.*)$",
                      source, manifest.read_text(), flags=re.M).rstrip("\n") + "\n"
        for name in sorted(own.keys() - declared - packages.keys()):
            text += f"dependency {name} {versions[name]} registry foundation\n"
        manifest.write_text(text)


if __name__ == "__main__":
    main()
