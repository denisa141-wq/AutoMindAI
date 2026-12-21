#!/usr/bin/env python3
"""Read-only, bounded inspection of Termux shared Downloads and archives."""
from __future__ import annotations

import json
import stat
import pathlib
import tarfile
import zipfile

DOWNLOADS = pathlib.Path.home() / "storage" / "downloads"
MAX_LIST_ITEMS = 500
MAX_ARCHIVE_ENTRIES = 5000
MAX_ENTRY_BYTES = 16 * 1024 * 1024
MAX_PREVIEW_BYTES = 32 * 1024
MAX_OUTPUT_CHARS = 24 * 1024


def _display_name(name: str) -> str:
    """Quote untrusted names so control characters cannot forge output lines."""
    rendered = json.dumps(name, ensure_ascii=True)
    return rendered if len(rendered) <= 512 else rendered[:509] + "..."


def _format_output(lines: list[str]) -> str:
    output = "\n".join(lines)
    if len(output) > MAX_OUTPUT_CHARS:
        return output[:MAX_OUTPUT_CHARS] + "\n... output truncated by safety limit"
    return output
ARCHIVE_SUFFIXES = (".zip", ".tar", ".tar.gz", ".tgz")


class InspectionError(ValueError):
    pass


def _safe_path(relative: str) -> pathlib.Path:
    if not relative or "\x00" in relative:
        raise InspectionError("Укажите относительный путь внутри Download.")
    candidate = pathlib.PurePosixPath(relative)
    if candidate.is_absolute() or any(part in ("", ".", "..") for part in candidate.parts):
        raise InspectionError("Абсолютные пути и переходы ../ запрещены.")
    root = DOWNLOADS.resolve(strict=True)
    target = root.joinpath(*candidate.parts)
    # Reject symlinks in every component, including the final file.
    current = root
    for part in candidate.parts:
        current = current / part
        if current.is_symlink():
            raise InspectionError("Символические ссылки запрещены.")
    resolved = target.resolve(strict=True)
    if not resolved.is_relative_to(root):
        raise InspectionError("Путь выходит за пределы Download.")
    return resolved


def list_downloads(relative: str = "") -> str:
    root = DOWNLOADS.resolve(strict=True)
    directory = root if not relative else _safe_path(relative)
    if not directory.is_dir():
        raise InspectionError("Указанный путь не является папкой.")
    rows = []
    for index, item in enumerate(directory.iterdir()):
        if index >= MAX_LIST_ITEMS:
            rows.append(f"... ограничение: показаны первые {MAX_LIST_ITEMS} элементов")
            break
        if item.is_symlink():
            kind, size = "SYMLINK (не открывается)", "-"
        elif item.is_dir():
            kind, size = "DIR", "-"
        elif item.is_file():
            kind, size = "FILE", str(item.stat().st_size)
        else:
            kind, size = "OTHER", "-"
        rows.append(f"{kind}\t{size}\t{_display_name(item.name)}")
    return _format_output(rows) if rows else "(папка пуста)"


def _zip_listing(path: pathlib.Path, preview: str | None) -> str:
    lines = []
    with zipfile.ZipFile(path) as archive:
        for index, info in enumerate(archive.infolist()):
            if index >= MAX_ARCHIVE_ENTRIES:
                lines.append("... достигнут лимит элементов архива")
                break
            if info.is_dir():
                lines.append(f"DIR\t{_display_name(info.filename)}")
                continue
            lines.append(f"FILE\t{info.file_size}\t{_display_name(info.filename)}")
        if preview:
            info = archive.getinfo(preview)
            mode = (info.external_attr >> 16) & 0xFFFF
            file_type = stat.S_IFMT(mode)
            if info.is_dir() or file_type not in (0, stat.S_IFREG) or info.file_size > MAX_ENTRY_BYTES:
                raise InspectionError("Предпросмотр разрешён только для обычных файлов в пределах лимита.")
            with archive.open(info, "r") as stream:
                data = stream.read(MAX_PREVIEW_BYTES)
            lines.append("\n--- PREVIEW (первые 32 KiB; декодирование UTF-8) ---")
            lines.append(data.decode("utf-8", errors="replace"))
    return _format_output(lines)


def _tar_listing(path: pathlib.Path, preview: str | None) -> str:
    lines = []
    with tarfile.open(path, mode="r:*") as archive:
        for index, member in enumerate(archive):
            if index >= MAX_ARCHIVE_ENTRIES:
                lines.append("... достигнут лимит элементов архива")
                break
            if member.issym() or member.islnk() or member.isdev():
                lines.append(f"SKIPPED\t{_display_name(member.name)}\t(link/device)")
                continue
            if member.isdir():
                lines.append(f"DIR\t{_display_name(member.name)}")
            elif member.isfile():
                lines.append(f"FILE\t{member.size}\t{_display_name(member.name)}")
        if preview:
            member = archive.getmember(preview)
            if not member.isfile() or member.size > MAX_ENTRY_BYTES:
                raise InspectionError("Файл отсутствует, не является обычным файлом или превышает лимит.")
            stream = archive.extractfile(member)
            if stream is None:
                raise InspectionError("Не удалось открыть элемент архива.")
            data = stream.read(MAX_PREVIEW_BYTES)
            lines.append("\n--- PREVIEW (первые 32 KiB; декодирование UTF-8) ---")
            lines.append(data.decode("utf-8", errors="replace"))
    return _format_output(lines)


def _validate_archive_size(size: int) -> None:
    if size > MAX_ARCHIVE_BYTES:
        raise InspectionError("Архив больше допустимых 20 GiB.")


def inspect_archive(relative: str, preview: str | None = None) -> str:
    path = _safe_path(relative)
    if not path.is_file() or path.suffix.lower() not in (".zip", ".tar", ".gz", ".tgz"):
        raise InspectionError("Поддерживаются только ZIP, TAR, TAR.GZ и TGZ файлы.")
    lower = path.name.lower()
    if not any(lower.endswith(suffix) for suffix in ARCHIVE_SUFFIXES):
        raise InspectionError("Поддерживаются только ZIP, TAR, TAR.GZ и TGZ файлы.")
    if path.stat().st_size > 8 * 1024 * 1024 * 1024:
        raise InspectionError("Архив больше допустимых 8 GiB.")
    if zipfile.is_zipfile(path):
        return _zip_listing(path, preview)
    if tarfile.is_tarfile(path):
        return _tar_listing(path, preview)
    raise InspectionError("Формат архива не распознан или архив повреждён.")
