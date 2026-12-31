"""Build-time packaging only. No changes to scanner or application privileges."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile

ROOT = Path(os.environ["GITHUB_WORKSPACE"])
SOURCE = ROOT / "source"
TEMP = Path(os.environ["RUNNER_TEMP"])
ARCH = os.environ["PACKAGE_ARCH"]
WINDOWS = os.environ["RUNNER_OS"] == "Windows"
PLATFORM = "windows" if WINDOWS else "linux"


def run(command, **kwargs):
    return subprocess.run(command, check=True, **kwargs)


def verify_binary(path):
    with path.open("rb") as f:
        if WINDOWS:
            assert f.read(2) == b"MZ", "Not a PE executable"
            f.seek(0x3C)
            pe = struct.unpack("<I", f.read(4))[0]
            f.seek(pe)
            assert f.read(4) == b"PE\0\0", "Invalid PE signature"
            assert struct.unpack("<H", f.read(2))[0] == 0x8664, "Not AMD64"
            f.seek(pe + 24)
            assert struct.unpack("<H", f.read(2))[0] == 0x20B, "Not PE32+"
            f.seek(pe + 24 + 68)
            assert struct.unpack("<H", f.read(2))[0] == 2, "Not GUI subsystem"
        else:
            ident = f.read(16)
            assert ident[:6] == b"\x7fELF\x02\x01", "Not ELF64 little endian"
            f.seek(18)
            machine = struct.unpack("<H", f.read(2))[0]
            assert machine == (183 if ARCH == "aarch64" else 62), "Wrong ELF architecture"


def check_arguments(exe, prefix=()):
    # BloodCell rejects *all* command-line arguments before opening the GUI.
    # Do not add --version, screenshot, or other runtime flags.
    result = subprocess.run([*prefix, str(exe), "--ci-invalid-argument"], timeout=30)
    if result.returncode != 64:
        raise RuntimeError(f"Expected rejection code 64; got {result.returncode}")


def smoke_linux(exe):
    # Check the extracted binary actually resolves its bundled renderer, not the build host's copy.
    env = os.environ.copy()
    env.pop("LD_LIBRARY_PATH", None)
    linked = run(["ldd", str(exe)], capture_output=True, text=True, env=env).stdout
    print(linked)
    if "not found" in linked or str(exe.parent / "lib/libwgpu_native.so") not in linked:
        raise RuntimeError("Missing libraries or renderer not loaded from the package")
    check_arguments(exe)
    if ARCH == "x86_64":
        check_arguments(exe, ("qemu-x86_64", "-cpu", "qemu64"))
    # Start without arguments in an isolated virtual display. No scan is requested.
    # Check that a visible window exists; kill only our own process when done.
    run(["xvfb-run", "-a", sys.executable, str(Path(__file__).resolve()),
         "--window-probe", str(exe)], timeout=55)


def window_probe(exe):
    env = os.environ.copy()
    env.pop("WAYLAND_DISPLAY", None)
    env.pop("LD_LIBRARY_PATH", None)
    # XDG runtime dir is needed by Mesa; keep it scoped to this test.
    with tempfile.TemporaryDirectory(prefix="bloodcell-runtime-") as runtime:
        env["XDG_RUNTIME_DIR"] = runtime
        env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        p = subprocess.Popen([str(exe)], env=env)
        try:
            end = time.monotonic() + 35
            while time.monotonic() < end:
                if p.poll() is not None:
                    raise RuntimeError(f"BloodCell exited before showing a window: {p.returncode}")
                result = subprocess.run(
                    ["xdotool", "search", "--onlyvisible", "--pid", str(p.pid)],
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                )
                if result.returncode == 0:
                    return
                # Some window hosts omit _NET_WM_PID; the fresh display has only this app.
                result = subprocess.run(
                    ["xdotool", "search", "--onlyvisible", "--name", "^BloodCell$"],
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                )
                if result.returncode == 0:
                    return
                time.sleep(0.5)
            raise RuntimeError("No visible BloodCell window in 35 seconds")
        finally:
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()


def main():
    if ARCH not in {"x86_64", "x86_64-v3", "aarch64"} or (WINDOWS and ARCH == "aarch64"):
        raise RuntimeError("Unexpected packaging target")
    manifest = (SOURCE / "package.blood").read_text(encoding="utf-8")
    match = re.search(r'^\s*version:\s*"([0-9]+\.[0-9]+\.[0-9]+(?:-[a-zA-Z0-9.-]+)?)"\s*$', manifest, re.M)
    if not match:
        raise RuntimeError("Cannot determine source version from package.blood")
    version = match.group(1)
    commit = run(["git", "-C", str(SOURCE), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    name = f"BloodCell.{version}.{PLATFORM}-{ARCH}"
    archive = ROOT / (name + (".zip" if WINDOWS else ".tar.gz"))
    binary = "BloodCell.exe" if WINDOWS else "BloodCell"
    with tempfile.TemporaryDirectory(prefix="bloodcell-package-") as work:
        work = Path(work)
        dist = work / "BloodCell"
        dist.mkdir()
        exe = dist / binary
        shutil.copy2(TEMP / binary, exe)
        for doc in ["LICENSE", "LICENSE-Blood", "THIRD-PARTY-NOTICES.md", "SECURITY.md"]:
            shutil.copy2(SOURCE / doc, dist / doc)
        if not WINDOWS:
            (dist / "lib").mkdir()
            shutil.copy2(TEMP / "wgpu-native/lib/libwgpu_native.so", dist / "lib/libwgpu_native.so")
            for license_file in (ROOT / "packaging/.github/licenses/wgpu-native").iterdir():
                shutil.copy2(license_file, dist / license_file.name)
            (dist / "assets").mkdir()
            shutil.copy2(SOURCE / "assets/BloodCell.svg", dist / "assets/BloodCell.svg")
            run(["patchelf", "--set-rpath", "$ORIGIN/lib", str(exe)])
        verify_binary(exe)
        if not WINDOWS:
            verify_binary(dist / "lib/libwgpu_native.so")
        cpu = os.environ.get("PACKAGE_CPU") or "Blood default"
        info = (
            f"BloodCell {version}\nSource commit: {commit}\n"
            f"Target: {PLATFORM}-{ARCH}\nCPU: {cpu}\n"
            f"Blood: {os.environ['BLOOD_VERSION']}\n"
            "Run without arguments. No installation or administrative access is required.\n"
            "Compatibility with every physical CPU and operating system is not yet certified.\n"
        )
        if not WINDOWS:
            info += (
                f"wgpu-native: {os.environ['WGPU_VERSION']}\n"
                "Linux build baseline: Ubuntu 24.04; system graphics drivers and libraries are required.\n"
                "Runtime packages on Ubuntu: libwayland-client0 libxcb1 libxcb-randr0 libxkbcommon0 "
                "libfreetype6 libharfbuzz0b libfontconfig1 libdbus-1-3 libvulkan1 mesa-vulkan-drivers.\n"
                "wgpu-native source: https://github.com/gfx-rs/wgpu-native/tree/v29.0.1.1\n"
                "wgpu-native license texts are included; see upstream Cargo.lock for dependencies.\n"
            )
        (dist / "BUILD-INFO.txt").write_text(info, encoding="utf-8")
        if WINDOWS:
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
                for p in sorted(dist.rglob("*")):
                    if p.is_file():
                        z.write(p, p.relative_to(work).as_posix())
        else:
            with tarfile.open(archive, "w:gz") as t:
                t.add(dist, arcname="BloodCell")
        unpacked = work / "unpacked"
        unpacked.mkdir()
        if WINDOWS:
            with zipfile.ZipFile(archive) as z:
                assert z.testzip() is None
                z.extractall(unpacked)
        else:
            with tarfile.open(archive) as t:
                t.extractall(unpacked, filter="data")
        extracted = unpacked / "BloodCell" / binary
        verify_binary(extracted)
        if WINDOWS:
            check_arguments(extracted)
        else:
            smoke_linux(extracted)
    with archive.open("rb") as f:
        digest = hashlib.file_digest(f, "sha256").hexdigest()
    print(f"{archive.name}: {digest}")
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
        f.write(f"BloodCell {version} ({PLATFORM} {ARCH})\n\n"
                f"Source commit: {commit}\n\nArchive SHA-256: `{digest}`\n")
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
        f.write(f"archive={archive}\n")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--window-probe":
        window_probe(Path(sys.argv[2]))
    elif len(sys.argv) == 1:
        main()
    else:
        raise SystemExit("Unexpected arguments")
