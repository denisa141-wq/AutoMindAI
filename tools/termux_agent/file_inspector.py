#!/usr/bin/env python3
"""Read-only, bounded inspection of Termux shared Downloads and archives."""
from __future__ import annotations

import io
import json
import pathlib
import stat
import tarfile
import tempfile
import zipfile

DOWNLOADS = pathlib.Path.home() / "storage" / "downloads"
MAX_LIST_ITEMS = 500
MAX_ARCHIVE_ENTRIES = 50000
MAX_ARCHIVE_BYTES = 20 * 1024 * 1024 * 1024
MAX_ENTRY_BYTES = 16 * 1024 * 1024
MAX_PREVIEW_BYTES = 16 * 1024
MAX_OUTPUT_BYTES = 250 * 1024 * 1024
# Backward-compatible name; the enforced limit is bytes, not characters.
MAX_OUTPUT_CHARS = MAX_OUTPUT_BYTES
ARCHIVE_SUFFIXES = (".zip", ".tar", ".tar.gz", ".tgz")
TRUNCATION_MARKER = b"\n... output truncated by safety limit"


class InspectionError(ValueError):
    pass


class _BoundedWriter:
    """Write UTF-8 incrementally, enforcing a byte limit without large buffers."""

    def __init__(self, stream, limit: int):
        self.stream = stream
        self.limit = limit
        self.written = 0
        self.truncated = False

    def write(self, text: str) -> None:
        if self.truncated or not text:
            return
        data = text.encode("utf-8")
        remaining = self.limit - self.written
        if len(data) <= remaining:
            self.stream.write(data)
            self.written += len(data)
            return
        marker = TRUNCATION_MARKER
        payload_room = max(0, remaining - len(marker))
        prefix = data[:payload_room].decode("utf-8", errors="ignore").encode("utf-8")
        if prefix:
            self.stream.write(prefix)
            self.written += len(prefix)
        if self.limit - self.written >= len(marker):
            self.stream.write(marker)
            self.written += len(marker)
        self.truncated = True

    def write_bytes(self, data: bytes) -> None:
        if self.truncated or not data:
            return
        remaining = self.limit - self.written
        if len(data) <= remaining:
            self.stream.write(data)
            self.written += len(data)
            return
        marker = TRUNCATION_MARKER
        payload_room = max(0, remaining - len(marker))
        prefix = data[:payload_room].decode("utf-8", errors="ignore").encode("utf-8")
        if prefix:
            self.stream.write(prefix)
            self.written += len(prefix)
        if self.limit - self.written >= len(marker):
            self.stream.write(marker)
            self.written += len(marker)
        self.truncated = True

    def line(self, text: str) -> None:
        self.write(text + "\n")


def _display_name(name: str) -> str:
    """Quote untrusted names so control characters cannot forge output lines."""
    rendered = json.dumps(name, ensure_ascii=True)
    return rendered if len(rendered) <= 512 else rendered[:509] + "..."


def _format_output(lines: list[str]) -> str:
    output = "\n".join(lines)
    encoded = output.encode("utf-8")
    if len(encoded) > MAX_OUTPUT_BYTES:
        prefix = encoded[:MAX_OUTPUT_BYTES - len(TRUNCATION_MARKER)].decode("utf-8", errors="ignore")
        return prefix + TRUNCATION_MARKER.decode("ascii")
    return output


def _safe_path(relative: str) -> pathlib.Path:
    if not relative or "\x00" in relative:
        raise InspectionError("Укажите относительный путь внутри Download.")
    candidate = pathlib.PurePosixPath(relative)
    if candidate.is_absolute() or any(part in ("", ".", "..") for part in candidate.parts):
        raise InspectionError("Абсолютные пути и переходы ../ запрещены.")
    root = DOWNLOADS.resolve(strict=True)
    target = root.joinpath(*candidate.parts)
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


def _write_preview(writer: _BoundedWriter, data: bytes) -> None:
    writer.write("\n--- PREVIEW (первые 16 KiB; декодирование UTF-8) ---\n")
    writer.write(data.decode("utf-8", errors="replace"))
    writer.write("\n")


def _zip_listing(path: pathlib.Path, preview: str | None, writer: _BoundedWriter) -> None:
    with zipfile.ZipFile(path) as archive:
        # zipfile supports ZIP64. Preview is emitted before the listing.
        if preview:
            try:
                info = archive.getinfo(preview)
            except KeyError as exc:
                raise InspectionError("Файл для предпросмотра не найден в ZIP.") from exc
            mode = (info.external_attr >> 16) & 0xFFFF
            file_type = stat.S_IFMT(mode)
            if info.is_dir() or file_type not in (0, stat.S_IFREG) or info.file_size > MAX_ENTRY_BYTES:
                raise InspectionError("Предпросмотр разрешён только для обычных файлов размером до 16 MiB.")
            with archive.open(info, "r") as stream:
                _write_preview(writer, stream.read(MAX_PREVIEW_BYTES))

        for index, info in enumerate(archive.infolist()):
            if index >= MAX_ARCHIVE_ENTRIES:
                writer.line(f"... достигнут лимит: показаны первые {MAX_ARCHIVE_ENTRIES} элементов")
                break
            if info.is_dir():
                writer.line(f"DIR\t{_display_name(info.filename)}")
            else:
                writer.line(f"FILE\t{info.file_size}\t{_display_name(info.filename)}")


def _tar_listing(path: pathlib.Path, preview: str | None, writer: _BoundedWriter) -> None:
    # Spool listing to disk so a requested preview can remain at the start
    # without retaining an archive-sized Python list in memory.
    preview_found = preview is None
    preview_data = None
    with tempfile.SpooledTemporaryFile(max_size=1024 * 1024, mode="w+b") as listing:
        listing_writer = _BoundedWriter(listing, MAX_OUTPUT_BYTES)
        with tarfile.open(path, mode="r|*") as archive:
            for index, member in enumerate(archive):
                if index >= MAX_ARCHIVE_ENTRIES:
                    listing_writer.line(f"... достигнут лимит: просмотрены первые {MAX_ARCHIVE_ENTRIES} элементов")
                    break
                if member.issym() or member.islnk() or member.isdev():
                    listing_writer.line(f"SKIPPED\t{_display_name(member.name)}\t(link/device)")
                    continue
                if member.isdir():
                    listing_writer.line(f"DIR\t{_display_name(member.name)}")
                elif member.isfile():
                    listing_writer.line(f"FILE\t{member.size}\t{_display_name(member.name)}")
                    if preview and member.name == preview:
                        if member.size > MAX_ENTRY_BYTES:
                            raise InspectionError("Предпросмотр ограничен файлами размером до 16 MiB.")
                        stream = archive.extractfile(member)
                        if stream is None:
                            raise InspectionError("Не удалось открыть элемент архива.")
                        preview_data = stream.read(MAX_PREVIEW_BYTES)
                        preview_found = True
                if listing_writer.truncated:
                    break
        if preview and not preview_found:
            raise InspectionError(
                f"Файл для предпросмотра не найден среди первых {MAX_ARCHIVE_ENTRIES} элементов TAR."
            )
        if preview_data is not None:
            _write_preview(writer, preview_data)
        listing.seek(0)
        while True:
            block = listing.read(64 * 1024)
            if not block:
                break
            # Keep up to four trailing bytes pending so a chunk boundary never
            # splits a UTF-8 code point. The final bounded write trims only at
            # a valid character boundary if the destination limit is reached.
            pending = locals().get("pending", b"") + block
            safe_end = max(0, len(pending) - 4)
            while safe_end > 0 and (pending[safe_end] & 0xC0) == 0x80:
                safe_end -= 1
            if safe_end:
                writer.write_bytes(pending[:safe_end])
                pending = pending[safe_end:]
            if writer.truncated:
                break
        else:
            pending = locals().get("pending", b"")
        if not writer.truncated and pending:
            writer.write_bytes(pending)


def _validate_archive_size(size: int) -> None:
    if size > MAX_ARCHIVE_BYTES:
        raise InspectionError("Архив больше допустимых 20 GiB.")


def inspect_archive_to_stream(relative: str, output_stream, preview: str | None = None) -> int:
    """Inspect an archive into a binary stream using bounded incremental writes."""
    path = _safe_path(relative)
    if not path.is_file() or not any(path.name.lower().endswith(s) for s in ARCHIVE_SUFFIXES):
        raise InspectionError("Поддерживаются только ZIP, TAR, TAR.GZ и TGZ файлы.")
    _validate_archive_size(path.stat().st_size)
    writer = _BoundedWriter(output_stream, MAX_OUTPUT_BYTES)
    if zipfile.is_zipfile(path):
        _zip_listing(path, preview, writer)
    elif tarfile.is_tarfile(path):
        _tar_listing(path, preview, writer)
    else:
        raise InspectionError("Формат архива не распознан или архив повреждён.")
    return writer.written


def inspect_archive(relative: str, preview: str | None = None) -> str:
    """Compatibility wrapper for callers/tests that need a string result."""
    output = io.BytesIO()
    inspect_archive_to_stream(relative, output, preview)
    return output.getvalue().decode("utf-8", errors="replace")
