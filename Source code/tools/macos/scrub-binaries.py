#!/usr/bin/env python3
"""Replaces build-machine paths inside a finished app with neutral text of the same length.

usage: scrub-binaries.py APP NEEDLE [NEEDLE ...]

Compiled programs carry the folders they were built in (asserts, debug text). A public build
must not carry anyone's folder names, so each NEEDLE (a folder path) is overwritten in every
file of the app with "/build" or "/user" followed by padding, keeping every file the same size.
The app is signed again afterwards by the packaging script.
"""
import os
import sys


def neutral(needle: bytes) -> bytes:
    stem = b"/build" if not needle.startswith(b"/Users/") else b"/user"
    return stem + b"/" * (len(needle) - len(stem))


def main() -> int:
    app, needles = sys.argv[1], [n.encode() for n in sys.argv[2:] if len(n) > 6]
    changed = 0
    for root, _, files in os.walk(app):
        for name in files:
            path = os.path.join(root, name)
            if os.path.islink(path) or not os.path.isfile(path):
                continue
            try:
                data = open(path, "rb").read()
            except OSError:
                continue
            new = data
            for needle in needles:
                if needle in new:
                    new = new.replace(needle, neutral(needle))
            if new != data:
                with open(path, "wb") as out:
                    out.write(new)
                changed += 1
    print(f"scrubbed {changed} files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
