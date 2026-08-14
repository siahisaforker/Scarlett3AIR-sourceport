#!/usr/bin/env python3
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import urllib.request

RELEASE_API = "https://api.github.com/repos/Exzap/CafeGLSL/releases/latest"


def fail(message):
    raise SystemExit(f"error: {message}")


def valid_rpl(path):
    if not path.is_file() or path.stat().st_size < 65536:
        return False
    header = path.read_bytes()[:20]
    return header[:6] == b"\x7fELF\x01\x02" and header[18:20] == b"\x00\x14"


def valid_scripts(path):
    return path.is_file() and path.stat().st_size > 1024 and path.read_bytes()[:4] == b"LMD|"


def request_json(url):
    request = urllib.request.Request(url, headers={"User-Agent": "sonic3air-wiiu-bootstrap"})
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def download(url, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    request = urllib.request.Request(url, headers={"User-Agent": "sonic3air-wiiu-bootstrap"})
    with tempfile.NamedTemporaryFile(dir=destination.parent, delete=False) as temp:
        temp_path = Path(temp.name)
        try:
            with urllib.request.urlopen(request, timeout=60) as response:
                shutil.copyfileobj(response, temp)
            temp_path.replace(destination)
        except BaseException:
            temp_path.unlink(missing_ok=True)
            raise


def acquire_cafeglsl(root, supplied, force):
    output = root / "third_party/wiiu/glslcompiler.rpl"
    if supplied:
        source = supplied.resolve()
        if not valid_rpl(source):
            fail(f"not a Wii U PowerPC RPL: {source}")
        output.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, output)
    elif force or not valid_rpl(output):
        print("Resolving the latest CafeGLSL release...")
        try:
            release = request_json(RELEASE_API)
            asset = next(item for item in release["assets"] if item["name"].lower() == "glslcompiler.rpl")
            print(f"Downloading CafeGLSL {release['tag_name']}...")
            download(asset["browser_download_url"], output)
        except (OSError, KeyError, StopIteration, ValueError) as error:
            fail(f"CafeGLSL download failed: {error}\nUse --cafeglsl /path/to/glslcompiler.rpl")
    if not valid_rpl(output):
        output.unlink(missing_ok=True)
        fail("the downloaded CafeGLSL asset is not a Wii U PowerPC RPL")
    print(f"CafeGLSL ready: {output}")


def generate_scripts(root, supplied, force):
    output = root / "Oxygen/sonic3air/saves/scripts.bin"
    if supplied:
        source = supplied.resolve()
        if not valid_scripts(source):
            fail(f"not a LemonScript cache: {source}")
        output.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, output)
    elif force or not valid_scripts(output):
        subprocess.run(["cmake", "--preset", "desktop-release"], cwd=root, check=True)
        subprocess.run([
            "cmake", "--build", "--preset", "desktop-release", "--target", "Sonic3AIR"
        ], cwd=root, check=True)
        binary = root / "build/desktop-release/bin/sonic3air_linux"
        environment = os.environ.copy()
        environment.update(SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy")
        subprocess.run(
            [str(binary), "-compile-scripts"],
            cwd=root / "Oxygen/sonic3air", env=environment, check=True)
    if not valid_scripts(output):
        fail("host script compilation did not produce a valid scripts.bin")
    print(f"LemonScript cache ready: {output}")


def main():
    parser = argparse.ArgumentParser(description="Prepare offline Wii U build inputs")
    parser.add_argument("--cafeglsl", type=Path, help="use an existing glslcompiler.rpl")
    parser.add_argument("--scripts-bin", type=Path, help="use an existing scripts.bin")
    parser.add_argument("--force", action="store_true", help="refresh CafeGLSL and scripts")
    parser.add_argument("--force-scripts", action="store_true", help="regenerate only scripts.bin")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    acquire_cafeglsl(root, args.cafeglsl, args.force)
    generate_scripts(root, args.scripts_bin, args.force or args.force_scripts)
    print("\nReady. Build the WUHB with: cmake --workflow --preset wiiu-release")


if __name__ == "__main__":
    main()
