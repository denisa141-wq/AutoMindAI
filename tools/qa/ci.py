#!/usr/bin/env python3
"""Локальный CI для C++: python ci.py (следить) | python ci.py --once (один раз)."""
import argparse, os, shutil, subprocess, sys, time

EXT = (".cpp", ".cc", ".cxx", ".c", ".h", ".hpp", ".cmake")
SKIP = {"build", ".git", ".vs", ".idea", "node_modules"}


def snapshot(root):
    files = {}
    for folder, dirs, names in os.walk(root):
        dirs[:] = [d for d in dirs if d not in SKIP]
        for name in names:
            if name.lower().endswith(EXT) or name == "CMakeLists.txt":
                path = os.path.join(folder, name)
                try:
                    st = os.stat(path)
                    files[path] = (st.st_mtime_ns, st.st_size)
                except OSError:  # файл удалён во время обхода
                    pass
    return files


def check(config):
    steps = [
        ("Настройка", ["cmake", "-S", ".", "-B", "build", f"-DCMAKE_BUILD_TYPE={config}"]),
        ("Сборка", ["cmake", "--build", "build", "--config", config, "--parallel"]),
        ("Тесты", ["ctest", "--test-dir", "build", "-C", config, "--output-on-failure"]),
    ]
    start = time.time()
    with open("ci.log", "w", encoding="utf-8") as log:
        for title, cmd in steps:
            print(f"{title}...", end=" ", flush=True)
            res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 text=True, errors="replace")
            log.write(f"$ {' '.join(cmd)}\n{res.stdout}\n")
            if res.returncode != 0:
                print("ОШИБКА\n" + "\n".join(res.stdout.splitlines()[-40:]))
                print("Полный вывод: ci.log")
                return False
            print("тестов нет!" if "No tests were found" in res.stdout else "ок")
    print(f"ВСЁ В ПОРЯДКЕ ({time.time() - start:.1f} с)")
    return True


def main():
    parser = argparse.ArgumentParser(description="Локальный CI для C++")
    parser.add_argument("--once", action="store_true", help="проверить один раз")
    parser.add_argument("--config", default="Release", choices=["Release", "Debug"])
    args = parser.parse_args()

    for tool in ("cmake", "ctest"):
        if not shutil.which(tool):
            sys.exit(f"Не найдена программа {tool}: установите CMake")
    if not os.path.isfile("CMakeLists.txt"):
        sys.exit("Нет CMakeLists.txt: запустите из корня проекта")

    if args.once:
        sys.exit(0 if check(args.config) else 1)

    last = None
    while True:
        now = snapshot(".")
        if now != last:
            time.sleep(1)  # ждём, пока все файлы сохранятся
            if now != snapshot("."):
                continue
            last = now
            print(f"\n--- {time.strftime('%H:%M:%S')} ---")
            check(args.config)
        time.sleep(1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nОстановлено")
