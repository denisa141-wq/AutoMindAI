#!/usr/bin/env python3
"""Тест запуска APK: python run_apk.py app.apk (check_apk.py должен лежать рядом)"""
import subprocess, sys, time, zipfile
from check_apk import parse_manifest


def adb(*args, must=True):
    r = subprocess.run(["adb", *args], capture_output=True, text=True, errors="replace")
    if must and r.returncode != 0:
        sys.exit(f"ОШИБКА adb {args[0]}: {(r.stderr or r.stdout).strip()}")
    return r.stdout


def main(apk):
    with zipfile.ZipFile(apk) as z:
        package = parse_manifest(z.read("AndroidManifest.xml"))[0]["package"]
    adb("get-state")
    print("Установка...")
    adb("install", "-r", apk)
    adb("shell", "am", "force-stop", package)
    adb("logcat", "-b", "crash", "-c", must=False)
    print("Запуск", package)
    adb("shell", "monkey", "-p", package, "-c", "android.intent.category.LAUNCHER", "1")
    time.sleep(10)
    log = adb("logcat", "-b", "crash", "-d", must=False)
    alive = adb("shell", "pidof", package, must=False).strip()
    if package in log or not alive:
        print(log[-3000:])
        sys.exit("ОШИБКА: приложение упало или не запустилось")
    print("Приложение запустилось и проработало 10 секунд")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Использование: python run_apk.py app.apk")
    try:
        main(sys.argv[1])
    except FileNotFoundError as e:
        sys.exit(f"Не найдено: {e.filename} (для adb установите Android Platform Tools)")
