#!/usr/bin/env python3
"""Restricted GitHub issue-queue worker for AutoMindAI on Termux.
Only executes the fixed task names below; never evaluates shell text from GitHub.
"""
import json, os, pathlib, subprocess, time, urllib.request, urllib.error

OWNER = "denisa141-wq"
REPO = "AutoMindAI"
API = f"https://api.github.com/repos/{OWNER}/{REPO}"
ROOT = pathlib.Path.home() / "work" / "AutoMindAI"
TOKEN_FILE = pathlib.Path.home() / ".config" / "automindai" / "github_token"
STATE_FILE = pathlib.Path.home() / ".config" / "automindai" / "seen_issues.json"
POLL_SECONDS = 60
ALLOWED = {"status", "sync", "inventory", "configure", "build", "test"}

def request(path, token, method="GET", data=None):
    body = None if data is None else json.dumps(data).encode()
    req = urllib.request.Request(API + path, data=body, method=method)
    req.add_header("Accept", "application/vnd.github+json")
    req.add_header("X-GitHub-Api-Version", "2022-11-28")
    req.add_header("Authorization", "Bearer " + token)
    if body is not None: req.add_header("Content-Type", "application/json")
    with urllib.request.urlopen(req, timeout=30) as res:
        raw = res.read()
        return json.loads(raw) if raw else {}

def run(args, timeout=1800):
    p = subprocess.run(args, cwd=ROOT, text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=timeout)
    out = p.stdout[-12000:]
    return p.returncode, out

def execute(task):
    if task == "status":
        return run(["git", "status", "--short", "--branch"])
    if task == "sync":
        code, out = run(["git", "status", "--porcelain"])
        if code or out.strip():
            return 2, "Отказ: рабочее дерево не чистое. Сначала сохраните локальные изменения.\n" + out
        return run(["git", "pull", "--ff-only", "origin", "main"], 600)
    if task == "inventory":
        lines = []
        for cmd in (["uname", "-a"], ["git", "--version"], ["cmake", "--version"],
                    ["clang++", "--version"], ["python", "--version"], ["df", "-h", str(ROOT)]):
            lines.append("$ " + " ".join(cmd))
            try:
                c, o = run(cmd, 30); lines.append(o)
            except Exception as e: lines.append(str(e))
        return 0, "\n".join(lines)
    if task == "configure":
        return run(["cmake", "-S", ".", "-B", "build-termux",
                    "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Release"], 1200)
    if task == "build":
        if not (ROOT / "build-termux" / "CMakeCache.txt").exists():
            return 2, "Сначала выполните задачу configure."
        return run(["cmake", "--build", "build-termux", "--parallel", "2"], 3600)
    if task == "test":
        if not (ROOT / "build-termux" / "CTestTestfile.cmake").exists():
            return 2, "Сначала выполните configure и build."
        return run(["ctest", "--test-dir", "build-termux", "--output-on-failure"], 3600)
    return 2, "Задача не разрешена."

def main():
    if not ROOT.is_dir(): raise SystemExit(f"Папка проекта не найдена: {ROOT}")
    token = TOKEN_FILE.read_text().strip()
    if not token: raise SystemExit("GitHub token file is empty.")
    STATE_FILE.parent.mkdir(parents=True, exist_ok=True)
    try: seen = set(json.loads(STATE_FILE.read_text()))
    except Exception: seen = set()
    print("AutoMindAI Termux worker started; allowlisted tasks:", ", ".join(sorted(ALLOWED)))
    while True:
        try:
            issues = request("/issues?state=open&per_page=100", token)
            for issue in issues:
                title = issue.get("title", "")
                number = issue.get("number")
                if issue.get("pull_request") or not title.startswith("[termux-agent] "): continue
                if str(number) in seen: continue
                if (issue.get("user") or {}).get("login", "").lower() != OWNER:
                    continue
                task = title[len("[termux-agent] "):].strip().lower()
                if task not in ALLOWED:
                    result = f"Отклонено: разрешены только {', '.join(sorted(ALLOWED))}."
                    code = 2
                else:
                    print(f"Running issue #{number}: {task}", flush=True)
                    try: code, result = execute(task)
                    except Exception as e: code, result = 1, f"{type(e).__name__}: {e}"
                prefix = "SUCCESS" if code == 0 else "FAILED"
                report = f"Termux worker: {prefix} — {task}\n\n\x60\x60\x60text\n{result[-10000:]}\n\x60\x60\x60"
                request(f"/issues/{number}/comments", token, "POST", {"body": report})
                request(f"/issues/{number}", token, "PATCH", {"state": "closed"})
                seen.add(str(number))
                STATE_FILE.write_text(json.dumps(sorted(seen)))
        except urllib.error.HTTPError as e:
            print(f"GitHub HTTP error: {e.code}", flush=True)
        except Exception as e:
            print(f"Worker error: {type(e).__name__}: {e}", flush=True)
        time.sleep(POLL_SECONDS)

if __name__ == "__main__":
    main()
