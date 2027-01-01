#!/usr/bin/env python3
"""
Says whether ACRE2 has a newer release than the one the plugin is for, and what has changed in
the code the plugin uses. Fails if there is one.
"""

import os
import re
import subprocess
import sys
import tempfile

ACRE2 = "https://github.com/IDI-Systems/acre2.git"
# acre2/ is made from the first two; plugin/main takes the place of the third
FOLDERS = ["extensions/src/" + n for n in ("ACRE2Core", "ACRE2Shared", "ACRE2TS")]


def git(*arguments):
    return subprocess.run(["git", *arguments], capture_output=True, text=True, check=True).stdout


def main():
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build.py"), encoding="utf-8") as f:
        have = re.search(r'^MOD_VERSION = "([\d.]+)"', f.read(), re.M).group(1)
    tags = re.findall(r"refs/tags/v(\d+\.\d+\.\d+\.\d+)$", git("ls-remote", "--tags", "--refs", ACRE2), re.M)
    newest = max(tags, key=lambda v: [int(n) for n in v.split(".")])
    print("The plugin is for ACRE2 {}, the newest is {}.".format(have, newest))
    if newest == have:
        return
    with tempfile.TemporaryDirectory() as folder:
        git("init", "-q", "--bare", folder)
        git("-C", folder, "remote", "add", "origin", ACRE2)
        git("-C", folder, "fetch", "-q", "--depth=1", "--filter=blob:none", "origin", *("refs/tags/v{0}:refs/tags/v{0}".format(v) for v in (have, newest)))
        changed = git("-C", folder, "diff", "--stat", "v" + have, "v" + newest, "--", *FOLDERS)
    print("In the code the plugin uses:\n" + changed if changed else "Nothing has changed in the code the plugin uses.")
    sys.exit("README.md says how to update.")


if __name__ == "__main__":
    main()
