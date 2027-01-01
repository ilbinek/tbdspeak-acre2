#!/usr/bin/env python3
"""
Builds the ACRE2 plugin for TBDSpeak: main.wasm, audio.wasm and the package
acre2-<version>.tbdplugin, in build.

    python build.py             the package
    python build.py --folder    the unpacked plugin only, to load as a folder in TBDSpeak

The compiler is the WASI SDK. WASI_SDK_PATH says where it is; without it, the release
below is downloaded once, compared with its hash, and unpacked beside the build.
The same sources make the same package, byte for byte, on the same system:
the WASI SDK's own library differs between Windows and Linux.
"""

import argparse
import concurrent.futures
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

# What the plugin says when the mod asks for its version, which has to be the mod's own or ACRE2 warns
# every player. Raise it with every release of the mod.
MOD_VERSION = "2.15.0.1066"

SDK_VERSION = "35"
SDK_URL = "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-{0}/wasi-sdk-{0}.0-{1}.tar.gz"
SDK_SHA256 = {
    "x86_64-windows": "1b7b1a913800d15a033e70ec0d2ea5809023e683e08d0d57fd88c752545935ab",
    "x86_64-linux": "92848e3c1e3ba924d88489232ab916af7e7ff143ae9dd5f0e437ee0ba4e88d72",
}

ROOT = os.path.dirname(os.path.abspath(__file__))
OUTPUT = os.path.join(ROOT, "build")

# ACRE2's own code, without what the plugin replaces (the pipes, the log) or does not use
SHARED = ["acre2/ACRE2Shared/" + n for n in ("TextMessage.cpp", "ini.cpp", "ini_reader.cpp")]
DSP = ["acre2/ACRE2Core/DspFilters/" + n for n in (
    "Biquad.cpp", "Butterworth.cpp", "Cascade.cpp", "Design.cpp", "Filter.cpp",
    "PoleFilter.cpp", "RBJ.cpp", "State.cpp")]
SOUND = ["acre2/ACRE2Core/" + n for n in (
    "AcreDsp.cpp", "FilterPosition.cpp", "FilterRadio.cpp", "FilterVolume.cpp", "PinkNoise.cpp", "Player.cpp",
    "PositionalMixdownEffect.cpp", "RadioEffect.cpp", "SoundEngine.cpp", "SoundMixer.cpp", "SoundMonoChannel.cpp",
    "VolumeEffect.cpp")]
ENGINE = ["acre2/ACRE2Core/" + n for n in ("AcreSettings.cpp", "Engine.cpp", "RpcEngine.cpp", "SoundPlayback.cpp", "Wave.cpp")]
COMPAT = ["plugin/compat/" + n for n in ("X3DAudio.cpp", "rand.cpp")]

FLAGS = [
    "--target=wasm32-wasip1", "-O2", "-std=c++17", "-fno-exceptions", "-DNDEBUG",
    "-fms-extensions", "-Wno-invalid-token-paste",  # Macros.h is written for Microsoft's preprocessor
    "-Wno-writable-strings", "-Wno-null-conversion", "-Wno-deprecated-declarations", "-Wno-literal-conversion", "-Wno-reserved-user-defined-literal",
    # Only what every WebAssembly engine has, whatever the compiler's own idea of it is
    "-mcpu=mvp", "-mbulk-memory", "-mnontrapping-fptoint", "-msign-ext", "-mmutable-globals",
    "-ffile-prefix-map=" + ROOT + "=.", "-g0",
]
INCLUDES = ["plugin/compat", "plugin/kit", "acre2/ACRE2Shared", "acre2/ACRE2Core", "plugin/audio"]

MODULES = {
    "main": {
        "sources": SHARED + DSP + SOUND + ENGINE + COMPAT,
        "folder": "main",
        "flags": [],
        "link": ["-Wl,-z,stack-size=1048576"],
    },
    "audio": {
        "sources": DSP + SOUND + COMPAT,
        "folder": "audio",
        # Nothing is ever destroyed, and so nothing registers to be
        "flags": ["-fno-c++-static-destructors", "-fno-rtti", "-ffp-contract=off", "-O3", "-flto", "-msimd128"],
        "link": ["-Wl,-z,stack-size=262144", "-Wl,--initial-memory=16777216", "-Wl,--max-memory=16777216"],
    },
}


def fail(text):
    sys.exit("build.py: " + text)


def sdk_path():
    path = os.environ.get("WASI_SDK_PATH")
    if path:
        return path
    host = "x86_64-windows" if platform.system() == "Windows" else "x86_64-linux"
    if platform.machine().lower() not in ("amd64", "x86_64"):
        fail("set WASI_SDK_PATH to a WASI SDK " + SDK_VERSION + " for this computer")
    folder = os.path.join(OUTPUT, "sdk")
    path = os.path.join(folder, "wasi-sdk-{}.0-{}".format(SDK_VERSION, host))
    if os.path.isdir(path):
        return path
    os.makedirs(folder, exist_ok=True)
    archive = path + ".tar.gz"
    url = SDK_URL.format(SDK_VERSION, host)
    print("Downloading", url)
    digest = hashlib.sha256()
    with urllib.request.urlopen(url) as response, open(archive, "wb") as out:
        while True:
            part = response.read(1 << 20)
            if not part:
                break
            digest.update(part)
            out.write(part)
    if digest.hexdigest() != SDK_SHA256[host]:
        os.remove(archive)
        fail("the WASI SDK is not the one that was expected: " + digest.hexdigest())
    unpacked = path + ".part"
    shutil.rmtree(unpacked, ignore_errors=True)
    with tarfile.open(archive) as tar:
        tar.extractall(unpacked, filter="data")
    os.rename(os.path.join(unpacked, os.path.basename(path)), path)
    os.rmdir(unpacked)
    os.remove(archive)
    return path


def run(command):
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, errors="replace")
    return result.returncode, result.stdout + result.stderr


def build(sdk, name, jobs, defines):
    module = MODULES[name]
    own = sorted(f for f in os.listdir(os.path.join(ROOT, "plugin", module["folder"])) if f.endswith(".cpp"))
    sources = module["sources"] + ["plugin/{}/{}".format(module["folder"], f) for f in own]
    objects = os.path.join(OUTPUT, "obj", name)
    shutil.rmtree(objects, ignore_errors=True)
    os.makedirs(objects)
    compiler = os.path.join(sdk, "bin", "clang++")
    common = [compiler] + FLAGS + module["flags"] + defines + ["-I" + i for i in INCLUDES]

    def compile_one(source):
        target = os.path.join(objects, source.replace("/", "_") + ".o")
        quiet = [] if source.startswith("plugin/") else ["-w"]
        return target, run(common + quiet + ["-c", source, "-o", target])

    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        results = list(pool.map(compile_one, sources))
    failed = False
    for (_, (code, text)), source in zip(results, sources):
        if text.strip():
            print(text)
        failed = failed or code != 0
    if failed:
        fail(name + " did not compile")

    target = os.path.join(OUTPUT, "acre2", name + ".wasm")
    code, text = run([compiler] + FLAGS[:2] + ["-mexec-model=reactor", "-Wl,--strip-all", "-Wl,--no-entry"] + module["link"]
                     + [r[0] for r in results] + ["-o", target])
    if text.strip():
        print(text)
    if code != 0:
        fail(name + " did not link")
    print("{}: {} bytes".format(target, os.path.getsize(target)))


def check_texts(folder):
    """Every text of the interface and of plugin.json has its translations, and no other has."""
    with open(os.path.join(ROOT, "plugin", "main", "Interface.cpp"), encoding="utf-8") as f:
        source = f.read()
    texts = set(re.findall(r'text\((?:value \? )?"([^"]+)"', source)) | {"yes", "no"}
    with open(os.path.join(folder, "plugin.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    texts |= {manifest["description"], manifest["window"]}
    for name in sorted(os.listdir(os.path.join(folder, "i18n"))):
        with open(os.path.join(folder, "i18n", name), encoding="utf-8") as f:
            translated = {k for k, v in json.load(f).items() if v}
        if translated != texts:
            fail("i18n/{}: not translated {}, not used {}".format(name, sorted(texts - translated), sorted(translated - texts)))


def package(folder):
    with open(os.path.join(folder, "plugin.json"), encoding="utf-8") as f:
        version = json.load(f)["version"]
    target = os.path.join(OUTPUT, "acre2-{}.tbdplugin".format(version))
    files = []
    for path, _, names in os.walk(folder):
        files += [os.path.relpath(os.path.join(path, n), folder).replace(os.sep, "/") for n in names]
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for name in sorted(files):
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o644 << 16
            with open(os.path.join(folder, name), "rb") as f:
                data = f.read()
            if not name.endswith(".wasm"):
                data = data.replace(b"\r\n", b"\n")  # as Git has them on Windows
            out.writestr(info, data)
    with open(target, "rb") as f:
        print("{}  {}".format(hashlib.sha256(f.read()).hexdigest(), target))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--folder", action="store_true", help="only the unpacked plugin, no package")
    parser.add_argument("--only", choices=sorted(MODULES), help="one module only")
    parser.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    parser.add_argument("--mod-version", default=MOD_VERSION, help="the version of the mod it is for, " + MOD_VERSION + " by default")
    parser.add_argument("-D", dest="defines", action="append", default=[], help="defines for the compiler, for tests")
    arguments = parser.parse_args()

    if not re.fullmatch(r"\d+\.\d+\.\d+\.\d+", arguments.mod_version):
        fail("a version of the mod is four numbers")

    sdk = sdk_path()
    folder = os.path.join(OUTPUT, "acre2")
    os.makedirs(folder, exist_ok=True)
    shutil.copytree(os.path.join(ROOT, "plugin", "package"), folder, dirs_exist_ok=True)
    os.makedirs(os.path.join(folder, "assets"), exist_ok=True)
    shutil.copyfile(os.path.join(ROOT, "LICENSE"), os.path.join(folder, "assets", "LICENSE.txt"))
    check_texts(folder)
    for name in [arguments.only] if arguments.only else sorted(MODULES):
        build(sdk, name, arguments.jobs, ['-DACRE_VERSION="{}"'.format(arguments.mod_version)] + ["-D" + d for d in arguments.defines])
    if not arguments.folder and not arguments.only:
        package(folder)


if __name__ == "__main__":
    main()
