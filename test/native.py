#!/usr/bin/env python3
"""
Builds what the tests need of the original, with Microsoft's compiler: run it where cl.exe
is found ("x64 Native Tools Command Prompt").

    python native.py <folder> --acre2 <clone of ACRE2> [--changed] [--pipes acre_ref] [--sanitize]

<folder>/reference.exe is ACRE2 with a TeamSpeak for tests (reference.cpp), and arma.exe an
Arma for tests (arma.cpp). The sources are those of the clone at COMMIT; with --changed the
sound engine is the one here. The pipes get names of their own, so that no TeamSpeak or
Arma on this computer notices.
"""

import argparse
import glob
import io
import os
import shutil
import subprocess
import sys
import tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
COMMIT = "v2.15.0.1066"  # what acre2/ was made from


def run(command, cwd):
    result = subprocess.run(command, cwd=cwd, capture_output=True, text=True, errors="replace")
    if result.returncode != 0:
        sys.exit("\n".join(l for l in (result.stdout + result.stderr).splitlines() if "error" in l.lower())[:4000] or "failed: " + command[0])


def copy_with_pipes(source, target, pipes):
    with open(source, encoding="utf-8", errors="surrogateescape", newline="") as f:
        text = f.read()
    if "acre_comm_pipe_" not in text:
        sys.exit("there are no names of pipes in " + source)
    with open(target, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(text.replace("acre_comm_pipe_", pipes + "_"))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder")
    parser.add_argument("--acre2", required=True)
    parser.add_argument("--changed", action="store_true")
    parser.add_argument("--pipes", default="acre_test")
    parser.add_argument("--sanitize", action="store_true")
    arguments = parser.parse_args()
    folder = os.path.abspath(arguments.folder)
    objects = os.path.join(folder, "obj")
    shutil.rmtree(objects, ignore_errors=True)
    os.makedirs(objects)

    source = os.path.join(folder, "source")
    shutil.rmtree(source, ignore_errors=True)
    archive = subprocess.run(["git", "archive", COMMIT + ":extensions/src"], cwd=arguments.acre2, capture_output=True, check=True).stdout
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        tar.extractall(source, filter="data")
    if arguments.changed:
        for name in ("ACRE2Core", "ACRE2Shared"):
            shutil.copytree(os.path.join(os.path.dirname(HERE), "acre2", name), os.path.join(source, name), dirs_exist_ok=True)

    init = os.path.join(objects, "TSCallbacks_init.cpp")
    extension = os.path.join(objects, "CallExt.cpp")
    copy_with_pipes(os.path.join(source, "ACRE2TS", "TSCallbacks_init.cpp"), init, arguments.pipes)
    copy_with_pipes(os.path.join(source, "ACRE2Arma", "arma2ts", "CallExt_DllMain.cpp"), extension, arguments.pipes)

    sources = [f for g in ("ACRE2Core", "ACRE2Core/DspFilters", "ACRE2Shared", "ACRE2TS") for f in glob.glob(os.path.join(source, g, "*.cpp"))]
    sources = [f for f in sources if not f.endswith("TSCallbacks_init.cpp")] + [init, extension, os.path.join(HERE, "reference.cpp"), os.path.join(HERE, "arma.cpp")]
    flags = ["/nologo", "/c", "/MP4", "/EHsc", "/MD", "/std:c++17", "/DWIN32", "/D_WINDOWS", "/DNDEBUG", "/D_CRT_SECURE_NO_WARNINGS"]
    flags += ["/O1", "/Zi", "/Fdobj\\", "/fsanitize=address"] if arguments.sanitize else ["/O2"]
    flags += ["/I" + os.path.join(source, i) for i in ("ACRE2Shared", "ACRE2Core", "ACRE2TS", "ACRE2TS/inc")]
    run(["ml64", "/nologo", "/c", "/Foobj\\api_compat.obj", os.path.join(source, "ACRE2TS", "api_compat.asm")], folder)
    run(["cl"] + flags + ["/Foobj\\"] + sources, folder)
    built = [os.path.join("obj", f) for f in os.listdir(objects) if f.endswith(".obj")]
    # The Windows SDK has X3DAudio in xaudio2.lib, without the old DirectX SDK
    link = ["link", "/nologo", "/NODEFAULTLIB:x3daudio.lib"] + (["/DEBUG", "/INCREMENTAL:NO"] if arguments.sanitize else [])
    arma = os.path.join("obj", "arma.obj")
    run(link + ["/OUT:reference.exe"] + [o for o in built if o != arma] + ["xaudio2.lib", "user32.lib", "winmm.lib"], folder)
    run(link + ["/OUT:arma.exe", arma, os.path.join("obj", "CallExt.obj"), "user32.lib", "shell32.lib"], folder)
    print(folder)


if __name__ == "__main__":
    main()
