#!/usr/bin/env python3
"""Проверка PE-файлов (.exe/.dll): python check_pe.py файл1 [файл2 ...]"""
import hashlib, struct, sys

MACHINES = {0x14C: "x86 (32 бита)", 0x8664: "x64", 0xAA64: "ARM64"}


def check(path):
    with open(path, "rb") as f:
        data = f.read()

    def num(fmt, pos):
        return struct.unpack_from("<" + fmt, data, pos)[0]

    if data[:2] != b"MZ":
        raise ValueError("нет сигнатуры MZ, это не PE")
    pe = num("I", 0x3C)
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("нет сигнатуры PE")

    machine, count = num("H", pe + 4), num("H", pe + 6)
    opt_size, flags = num("H", pe + 20), num("H", pe + 22)
    opt = pe + 24
    magic = num("H", opt)
    if magic not in (0x10B, 0x20B):
        raise ValueError("неизвестный формат заголовка")
    plus = magic == 0x20B
    subsystem, dll_flags = num("H", opt + 68), num("H", opt + 70)

    sections, unsafe = [], []
    for i in range(count):
        s = opt + opt_size + i * 40
        vsize, vaddr, rsize, raw = struct.unpack_from("<IIII", data, s + 8)
        if raw + rsize > len(data):
            raise ValueError("файл обрезан")
        if num("I", s + 36) & 0xA0000000 == 0xA0000000:  # запись + запуск
            unsafe.append(data[s:s + 8].rstrip(b"\0").decode("ascii", "replace"))
        sections.append((vaddr, max(vsize, rsize), raw))

    def offset(rva):
        for vaddr, size, raw in sections:
            if vaddr <= rva < vaddr + size:
                return raw + rva - vaddr
        raise ValueError("повреждены адреса внутри файла")

    dlls = []
    dirs = opt + (112 if plus else 96)
    total = num("I", dirs - 4)
    signed = total > 4 and num("I", dirs + 36) > 0
    if total > 1 and num("I", dirs + 8):
        pos = offset(num("I", dirs + 8))
        while num("I", pos + 12):
            start = offset(num("I", pos + 12))
            dlls.append(data[start:data.index(b"\0", start)].decode("ascii", "replace"))
            pos += 20

    print("Тип:", "DLL" if flags & 0x2000 else "EXE")
    print("Разрядность:", MACHINES.get(machine, hex(machine)))
    print("Вид:", {2: "оконная программа", 3: "консольная"}.get(subsystem, subsystem))
    print("ASLR:", "да" if dll_flags & 0x40 else "нет")
    print("DEP:", "да" if dll_flags & 0x100 else "нет")
    print("Библиотеки:", ", ".join(dlls) or "нет")
    print("Подпись:", "есть (не проверялась)" if signed else "нет")
    print("Секции с записью и запуском:", ", ".join(unsafe) or "нет")
    print("SHA-256:", hashlib.sha256(data).hexdigest())


def main(paths):
    if not paths:
        sys.exit("Использование: python check_pe.py файл.exe")
    failed = 0
    for path in paths:
        print(f"\n=== {path} ===", flush=True)
        try:
            check(path)
        except (OSError, ValueError, struct.error) as e:
            print(f"ОШИБКА: {e}")
            failed += 1
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main(sys.argv[1:])
