#!/usr/bin/env python3
"""Prepare an immutable, symlink-free GCC 11 chroot toolchain for DevAgent.

Run as root. The destination must not already exist. No network access is used.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import platform
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

SANDBOX_UID_DEFAULT = 62001
SANDBOX_GID_DEFAULT = 62001


def run(command: list[str], *, env: dict[str, str] | None = None,
        timeout: int = 60) -> str:
    result = subprocess.run(command, check=True, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, env=env, timeout=timeout)
    return result.stdout.strip()


def copy_tree_dereference(source: Path, destination: Path) -> None:
    shutil.copytree(source, destination, symlinks=False,
                    ignore_dangling_symlinks=True, dirs_exist_ok=True)


def copy_regular(source: Path, destination: Path) -> None:
    real = source.resolve(strict=True)
    if not real.is_file():
        raise RuntimeError(f"not a regular toolchain file: {source}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(real, destination)


def parse_ldd(binary: Path) -> set[Path]:
    output = run(["ldd", str(binary)])
    dependencies: set[Path] = set()
    for line in output.splitlines():
        fields = line.strip().split()
        if "=>" in fields:
            index = fields.index("=>")
            if index + 1 < len(fields) and fields[index + 1].startswith("/"):
                dependencies.add(Path(fields[index + 1]))
        elif fields and fields[0].startswith("/"):
            dependencies.add(Path(fields[0]))
    return dependencies


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def make_device(root: Path, name: str, major: int, minor: int) -> None:
    path = root / "dev" / name
    os.mknod(path, stat.S_IFCHR | 0o666, os.makedev(major, minor))
    os.chmod(path, 0o666)


def remove_runtime_dirs(root: Path) -> None:
    for name in ("workspace", "tmp", "dev", "root"):
        path = root / name
        if path.exists() or path.is_symlink():
            if path.is_dir() and not path.is_symlink():
                shutil.rmtree(path)
            else:
                path.unlink()


def verify_secure_directory_chain(path: Path) -> None:
    """Require every path component to be a private root-owned directory."""
    absolute = path.absolute()
    chain = list(reversed(absolute.parents)) + [absolute]
    for directory in chain:
        info = directory.lstat()
        if (stat.S_ISLNK(info.st_mode) or not stat.S_ISDIR(info.st_mode) or
                info.st_uid != 0 or info.st_mode & (stat.S_IWGRP | stat.S_IWOTH)):
            raise RuntimeError(
                f"toolchain destination parent chain must be root-owned and non-writable: {directory}"
            )


def verify_no_symlinks_or_special_files(root: Path) -> int:
    entries = 0
    for current, dirs, files in os.walk(root, followlinks=False):
        base = Path(current)
        for name in dirs + files:
            path = base / name
            info = path.lstat()
            entries += 1
            if stat.S_ISLNK(info.st_mode):
                raise RuntimeError(f"toolchain contains a symlink: {path}")
            if not (stat.S_ISDIR(info.st_mode) or stat.S_ISREG(info.st_mode)):
                raise RuntimeError(f"toolchain contains a special entry: {path}")
            if info.st_uid != 0 or info.st_mode & (stat.S_IWGRP | stat.S_IWOTH | stat.S_ISUID | stat.S_ISGID):
                raise RuntimeError(f"toolchain entry is not immutable/root-owned: {path}")
    return entries


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--sandbox-uid", type=int, default=SANDBOX_UID_DEFAULT)
    parser.add_argument("--sandbox-gid", type=int, default=SANDBOX_GID_DEFAULT)
    args = parser.parse_args()

    if os.geteuid() != 0:
        raise RuntimeError("run this preparation script as root")
    if platform.system() != "Linux" or platform.machine() != "x86_64":
        raise RuntimeError("this first toolchain profile supports Linux x86_64 only")
    if args.sandbox_uid <= 0 or args.sandbox_gid <= 0 or args.sandbox_uid > 65534 or args.sandbox_gid > 65534:
        raise RuntimeError("sandbox UID/GID must be non-root values in 1..65534")

    destination = args.destination.absolute()
    if destination.exists() or destination.is_symlink():
        raise RuntimeError(f"destination already exists; refusing to overwrite: {destination}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    verify_secure_directory_chain(destination.parent)

    gxx = Path(shutil.which("g++") or "").resolve(strict=True)
    gcc = Path(shutil.which("gcc") or "").resolve(strict=True)
    assembler = Path(shutil.which("as") or "").resolve(strict=True)
    linker = Path(shutil.which("ld") or "").resolve(strict=True)
    version = run([str(gxx), "-dumpfullversion"])
    major = version.split(".", 1)[0]
    machine = run([str(gxx), "-dumpmachine"])
    if major != "11" or machine != "x86_64-linux-gnu":
        raise RuntimeError(f"expected GCC 11 x86_64-linux-gnu, found {version} {machine}")

    cc1plus = Path(run([str(gxx), "-print-file-name=cc1plus"])).resolve(strict=True)
    collect2 = Path(run([str(gxx), "-print-file-name=collect2"])).resolve(strict=True)
    gcc_internal = cc1plus.parent
    gcc_internal_relative = gcc_internal.relative_to(Path("/usr/lib/gcc"))

    temporary = Path(tempfile.mkdtemp(prefix=f".{destination.name}.prepare-",
                                      dir=destination.parent))
    try:
        for relative in ("usr/bin", "usr/include", "usr/lib/gcc", "usr/lib/x86_64-linux-gnu",
                         "lib/x86_64-linux-gnu", "lib64", "etc"):
            (temporary / relative).mkdir(parents=True, exist_ok=True)

        copy_tree_dereference(Path("/usr/include"), temporary / "usr/include")
        copy_tree_dereference(gcc_internal, temporary / "usr/lib/gcc" / gcc_internal_relative)

        for source, name in ((gxx, "g++"), (gcc, "gcc"), (assembler, "as"), (linker, "ld")):
            copy_regular(source, temporary / "usr/bin" / name)

        binaries = [gxx, gcc, assembler, linker, cc1plus, collect2]
        dependencies: set[Path] = set()
        for binary in binaries:
            dependencies.update(parse_ldd(binary))

        # Preserve the dynamic loader at the exact PT_INTERP path used by ELF files.
        readelf_output = run(["readelf", "-l", str(gxx)])
        match = re.search(r"Requesting program interpreter:\s*([^\]]+)", readelf_output)
        if not match:
            raise RuntimeError("could not locate compiler ELF interpreter")
        interpreter_path = Path(match.group(1).strip())
        if not interpreter_path.is_absolute():
            raise RuntimeError("compiler ELF interpreter path is not absolute")
        dependencies.add(interpreter_path)

        for dependency in sorted(dependencies):
            real = dependency.resolve(strict=True)
            copy_regular(real, temporary / dependency.relative_to("/"))
            # The linker searches both /lib and /usr/lib on this Ubuntu profile.
            if dependency.parts[:2] in (("/", "lib"), ("/", "usr")):
                for base in (temporary / "lib/x86_64-linux-gnu",
                             temporary / "usr/lib/x86_64-linux-gnu"):
                    if dependency.name not in ("ld-linux-x86-64.so.2",):
                        copy_regular(real, base / dependency.name)

        # Startup objects and linker scripts referenced by the GCC driver.
        system_lib = Path("/usr/lib/x86_64-linux-gnu")
        linker_files = ("crt1.o", "Scrt1.o", "crti.o", "crtn.o", "libc.so", "libm.so",
                        "libpthread.so", "libdl.so", "librt.so", "libresolv.so", "libutil.so",
                        "libc_nonshared.a", "libpthread_nonshared.a")
        for name in linker_files:
            source = system_lib / name
            if source.exists():
                copy_regular(source, temporary / "usr/lib/x86_64-linux-gnu" / name)

        # The libc linker script needs these glibc runtime objects even when ldd does not.
        for name in ("libc.so.6", "libm.so.6", "libmvec.so.1", "libpthread.so.0", "libdl.so.2",
                     "librt.so.1", "libresolv.so.2", "libutil.so.1", "libgcc_s.so.1",
                     "libstdc++.so.6", "libatomic.so.1", "libgomp.so.1"):
            source = Path("/lib/x86_64-linux-gnu") / name
            if source.exists():
                real = source.resolve(strict=True)
                copy_regular(real, temporary / "lib/x86_64-linux-gnu" / name)
                copy_regular(real, temporary / "usr/lib/x86_64-linux-gnu" / name)

        (temporary / "etc/passwd").write_text(
            f"root:x:0:0:root:/root:/bin/false\nautomindai-sandbox:x:{args.sandbox_uid}:{args.sandbox_gid}:AutoMindAI Sandbox:/workspace:/bin/false\n",
            encoding="utf-8")
        (temporary / "etc/group").write_text(
            f"root:x:0:\nautomindai-sandbox:x:{args.sandbox_gid}:\n", encoding="utf-8")
        (temporary / "etc/hosts").write_text("127.0.0.1 localhost\n", encoding="utf-8")
        (temporary / "etc/resolv.conf").write_text("", encoding="utf-8")

        # Controlled smoke test; all runtime-only entries are removed before publication.
        (temporary / "workspace/.tmp").mkdir(parents=True)
        (temporary / "dev").mkdir()
        (temporary / "root").mkdir()
        (temporary / "tmp").symlink_to("/workspace/.tmp")
        make_device(temporary, "null", 1, 3)
        make_device(temporary, "zero", 1, 5)
        make_device(temporary, "urandom", 1, 9)
        (temporary / "workspace/probe.cpp").write_text(
            "int add(int a,int b){return a+b;}\nint main(){return add(2,3)==5?0:1;}\n",
            encoding="utf-8")
        test_env = os.environ.copy()
        test_env.update({
            "PATH": "/usr/bin:/bin",
            "HOME": "/workspace",
            "TMPDIR": "/tmp",
            "LD_LIBRARY_PATH": "/lib/x86_64-linux-gnu:/usr/lib/x86_64-linux-gnu:/usr/lib/gcc/x86_64-linux-gnu/11",
        })
        chroot_binary = shutil.which("chroot")
        if not chroot_binary:
            chroot_binary = next((candidate for candidate in
                                  ("/usr/sbin/chroot", "/usr/bin/chroot", "/bin/chroot")
                                  if Path(candidate).is_file() and os.access(candidate, os.X_OK)),
                                 None)
        if not chroot_binary:
            raise RuntimeError("the host chroot utility is required for the toolchain smoke test")
        subprocess.run([chroot_binary, str(temporary), "/usr/bin/g++", "-std=c++20", "-O0",
                        "/workspace/probe.cpp", "-o", "/workspace/probe"],
                       check=True, env=test_env, timeout=90)
        subprocess.run([chroot_binary, str(temporary), "/workspace/probe"],
                       check=True, env=test_env, timeout=15)
        remove_runtime_dirs(temporary)

        manifest = temporary / "toolchain-manifest.txt"
        manifest.write_text(
            "AUTOMINDAI_CHROOT_TOOLCHAIN_V1\n"
            "gcc_major=11\n"
            "architecture=x86_64\n"
            "symlinks=0\n"
            f"gcc_version={version}\n"
            f"sandbox_uid={args.sandbox_uid}\n"
            f"sandbox_gid={args.sandbox_gid}\n"
            f"sha256_gxx={sha256(temporary / 'usr/bin/g++')}\n"
            f"sha256_cc1plus={sha256(temporary / 'usr/lib/gcc' / gcc_internal_relative / 'cc1plus')}\n"
            f"sha256_ld={sha256(temporary / 'usr/bin/ld')}\n",
            encoding="utf-8")

        for current, dirs, files in os.walk(temporary):
            base = Path(current)
            os.chown(base, 0, 0)
            os.chmod(base, 0o755)
            for name in files:
                path = base / name
                os.chown(path, 0, 0)
                mode = stat.S_IMODE(path.stat().st_mode)
                os.chmod(path, (mode & ~0o222 & ~0o6000) | stat.S_IRUSR)
        os.chown(manifest, 0, 0)
        os.chmod(manifest, 0o444)
        count = verify_no_symlinks_or_special_files(temporary)
        size = sum(path.stat().st_size for path in temporary.rglob("*") if path.is_file())
        os.chmod(temporary, 0o755)
        temporary.rename(destination)
        print(f"CHROOT_TOOLCHAIN_READY={destination}")
        print(f"GCC_VERSION={version} ARCH={machine} FILES={count} SIZE_BYTES={size}")
        print(f"MANIFEST_SHA256={sha256(destination / 'toolchain-manifest.txt')}")
        return 0
    except Exception:
        shutil.rmtree(temporary, ignore_errors=True)
        raise


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        raise SystemExit(1)
