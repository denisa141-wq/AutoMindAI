#!/usr/bin/env python3
"""Проверка Android-приложений: python check_apk.py app.apk [ещё.apk ...]"""
import hashlib, re, shutil, struct, subprocess, sys, zipfile, zlib

# номера атрибутов Android (надёжнее имён, которые могут быть удалены)
ATTR = {0x01010003: "name", 0x0101000F: "debuggable", 0x0101020C: "minSdkVersion",
        0x01010270: "targetSdkVersion", 0x0101021C: "versionName"}


def parse_manifest(data):
    u16 = lambda p: struct.unpack_from("<H", data, p)[0]
    u32 = lambda p: struct.unpack_from("<I", data, p)[0]
    if u16(0) != 3:
        raise ValueError("манифест не в двоичном формате Android")
    strings, ids, info, perms = [], [], {}, set()
    pos = 8
    while pos + 8 <= len(data):
        kind, head, size = u16(pos), u16(pos + 2), u32(pos + 4)
        if size < 8 or pos + size > len(data):
            raise ValueError("повреждён манифест")
        if kind == 1:  # таблица строк
            utf8, start = u32(pos + 16) & 0x100, pos + u32(pos + 20)
            for i in range(u32(pos + 8)):
                p = start + u32(pos + head + i * 4)
                if utf8:
                    p += 2 if data[p] & 0x80 else 1
                    n = data[p]
                    p += 1
                    if n & 0x80:
                        n = (n & 0x7F) << 8 | data[p]
                        p += 1
                    strings.append(data[p:p + n].decode("utf-8", "replace"))
                else:
                    n = u16(p)
                    p += 2
                    if n & 0x8000:
                        n = (n & 0x7FFF) << 16 | u16(p)
                        p += 2
                    strings.append(data[p:p + n * 2].decode("utf-16le", "replace"))
        elif kind == 0x180:
            ids = [u32(p) for p in range(pos + head, pos + size, 4)]
        elif kind == 0x102:  # начало элемента
            ext = pos + head
            tag = strings[u32(ext + 4)]
            first, step = ext + u16(ext + 8), u16(ext + 10)
            for i in range(u16(ext + 12)):
                a = first + i * step
                n = u32(a + 4)
                key = ATTR.get(ids[n]) if n < len(ids) else None
                key = key or strings[n]
                dtype, value = data[a + 15], u32(a + 16)
                if dtype == 3:
                    value = strings[value]
                elif dtype == 0x12:
                    value = value != 0
                elif dtype == 1:
                    value = f"ресурс 0x{value:08x}"
                if tag.startswith("uses-permission") and key == "name":
                    perms.add(str(value))
                elif tag in ("manifest", "uses-sdk", "application"):
                    info[key] = value
        pos += size
    return info, sorted(perms)


def signed_v2(raw):
    end = raw.rfind(b"PK\x05\x06")
    if end < 0 or end + 22 > len(raw):
        return False
    cd = struct.unpack_from("<I", raw, end + 16)[0]
    return raw[max(cd - 16, 0):cd] == b"APK Sig Block 42"


def verify_signature(path):
    """True/False по ответу apksigner, None если его нет."""
    tool = shutil.which("apksigner")
    if not tool:
        return None
    r = subprocess.run([tool, "verify", "--print-certs", path],
                       capture_output=True, text=True, errors="replace")
    print((r.stdout + r.stderr).strip())
    return r.returncode == 0


def check(path):
    errors, warnings, info, perms = [], [], {}, []
    with open(path, "rb") as f:
        raw = f.read()
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        if len(names) != len(set(names)):
            errors.append("в архиве есть повторяющиеся имена файлов")
        broken = z.testzip()
        if broken:
            errors.append(f"повреждён файл: {broken}")
        elif "AndroidManifest.xml" not in names:
            errors.append("нет AndroidManifest.xml")
        else:
            try:
                info, perms = parse_manifest(z.read("AndroidManifest.xml"))
            except (ValueError, IndexError, struct.error) as e:
                errors.append(f"манифест не разобран: {e}")
        dex = [n for n in names if re.fullmatch(r"classes\d*\.dex", n)]
        for name in [] if broken else dex:
            d = z.read(name)
            if d[:4] != b"dex\n" or len(d) < 112:
                errors.append(f"{name}: это не DEX")
            elif int.from_bytes(d[8:12], "little") != zlib.adler32(d[12:]):
                errors.append(f"{name}: неверная контрольная сумма")
            elif d[12:32] != hashlib.sha1(d[32:]).digest():
                errors.append(f"{name}: неверный SHA-1")

    abis = sorted({n.split("/")[1] for n in names if re.fullmatch(r"lib/[^/]+/[^/]+\.so", n)})
    if abis and "arm64-v8a" not in abis:
        warnings.append("нет библиотек arm64-v8a")
    v1 = any(re.fullmatch(r"META-INF/[^/]+\.(RSA|DSA|EC)", n) for n in names)
    v2 = signed_v2(raw)
    verified = verify_signature(path)
    if verified is False:
        errors.append("apksigner: подпись не прошла проверку")
    elif verified is None:
        if not (v1 or v2):
            errors.append("не найдены признаки подписи")
        warnings.append("apksigner не найден, подпись НЕ проверена")
    if info.get("debuggable") is True:
        warnings.append("включена отладка (debuggable)")

    print("Пакет:", info.get("package", "?"), "| версия:", info.get("versionName", "?"))
    print("Android SDK: мин.", info.get("minSdkVersion", "?"), "| целевой", info.get("targetSdkVersion", "?"))
    print(f"Размер: {len(raw) / 1048576:.1f} МБ, DEX: {len(dex)}")
    print("Процессоры:", ", ".join(abis) or "нет нативных библиотек")
    print("Признаки подписи:", " и ".join(n for n, ok in (("v1", v1), ("блок v2+", v2)) if ok) or "нет")
    print("Разрешения:", *perms or ["нет"], sep="\n  ")
    print("SHA-256:", hashlib.sha256(raw).hexdigest())
    for w in warnings:
        print("ВНИМАНИЕ:", w)
    for e in errors:
        print("ОШИБКА:", e)
    return not errors


def main(paths):
    if not paths:
        sys.exit("Использование: python check_apk.py app.apk")
    failed = 0
    for path in paths:
        print(f"\n=== {path} ===", flush=True)
        try:
            ok = check(path)
        except Exception as e:  # испорченный архив может вызвать разные ошибки
            print(f"ОШИБКА: файл не читается: {e}")
            ok = False
        print("ПРОВЕРКА ПРОЙДЕНА" if ok else "ЕСТЬ ОШИБКИ")
        failed += not ok
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main(sys.argv[1:])
