#!/usr/bin/env python3
"""Restricted, crash-safe GitHub issue queue worker for AutoMindAI on Termux."""
try:
    import fcntl
except ImportError:  # Keep the module importable for Windows CI; Termux uses fcntl.
    fcntl = None
    import msvcrt
import json
import os
import pathlib
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

OWNER = "denisa141-wq"
REPO = "AutoMindAI"
API = f"https://api.github.com/repos/{OWNER}/{REPO}"
ROOT = pathlib.Path.home() / "work" / "AutoMindAI"
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
CONFIG = pathlib.Path.home() / ".config" / "automindai"
TOKEN_FILE = CONFIG / "github_token"
STATE_FILE = CONFIG / "seen_issues.json"
LOCK_FILE = CONFIG / "worker.lock"
POLL_SECONDS = 10
MAX_REPORT_OUTPUT_CHARS = 49_000  # GitHub comment-safe output cap.
ARCHIVE_REPORT_MAX_BYTES = 250 * 1024 * 1024
ARCHIVE_REPORT_TOTAL_BYTES = 500 * 1024 * 1024
ARCHIVE_REPORT_CHUNK_BYTES = 40_000
REPORT_DIR = CONFIG / "reports"
ALLOWED = {"status", "sync", "inventory", "diagnose", "diffcheck", "configure", "build", "test", "files", "archive", "report"}
MARKER_PREFIX = "<!-- automindai-termux-worker:issue:"

def format_http_error(exc):
    """Return actionable GitHub API diagnostics without exposing credentials."""
    method = getattr(exc, "method", None) or "HTTP"
    url = exc.geturl() if hasattr(exc, "geturl") else ""
    headers = getattr(exc, "headers", None)
    request_id = headers.get("X-GitHub-Request-Id") if headers else None
    try:
        raw = exc.read()
    except Exception:
        raw = b""
    message = ""
    if raw:
        try:
            payload = json.loads(raw.decode("utf-8", errors="replace"))
            message = str(payload.get("message", "")) if isinstance(payload, dict) else ""
            errors = payload.get("errors") if isinstance(payload, dict) else None
            if errors:
                message += f"; errors={errors}"
        except (ValueError, AttributeError):
            message = raw.decode("utf-8", errors="replace")[:1000]
    detail = f"HTTP {exc.code} {method} {url}"
    if message:
        detail += f": {message}"
    if request_id:
        detail += f" [request_id={request_id}]"
    if exc.code == 403:
        detail += (
            "; проверьте Fine-grained PAT: доступ к репозиторию AutoMindAI "
            "и Repository permissions → Issues: Read and write"
        )
    elif exc.code == 404:
        detail += "; проверьте доступ токена к выбранному репозиторию и номер Issue"
    return detail

def request(path, token, method="GET", data=None):
    body = None if data is None else json.dumps(data).encode("utf-8")
    req = urllib.request.Request(API + path, data=body, method=method)
    req.add_header("Accept", "application/vnd.github+json")
    req.add_header("X-GitHub-Api-Version", "2022-11-28")
    req.add_header("Authorization", "Bearer " + token)
    if body is not None:
        req.add_header("Content-Type", "application/json")
    with urllib.request.urlopen(req, timeout=30) as response:
        raw = response.read()
        return json.loads(raw) if raw else {}

def run(args, timeout=1800):
    try:
        proc = subprocess.run(
            args, cwd=ROOT, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, timeout=timeout, check=False
        )
        return proc.returncode, (proc.stdout or "")[-MAX_REPORT_OUTPUT_CHARS:]
    except subprocess.TimeoutExpired as exc:
        output = exc.stdout or ""
        if isinstance(output, bytes):
            output = output.decode("utf-8", errors="replace")
        return 124, (str(output) + "\nКоманда завершилась по тайм-ауту.")[-MAX_REPORT_OUTPUT_CHARS:]

def _read_utf8_chunk(stream, offset, limit):
    """Read at most limit bytes without splitting UTF-8 code points."""
    stream.seek(offset)
    data = stream.read(limit + 4)
    if not data:
        return offset, b"", offset
    skipped = 0
    while skipped < 3 and skipped < len(data) and (data[skipped] & 0xC0) == 0x80:
        skipped += 1
    data = data[skipped:]
    if len(data) > limit:
        end = limit
        while end > 0 and (data[end] & 0xC0) == 0x80:
            end -= 1
        if end > 0:
            lead = data[end - 1]
            width = 1 if lead < 0x80 else 2 if lead < 0xE0 else 3 if lead < 0xF0 else 4
            if end - (end - 1) < width and end - 1 + width > limit:
                end -= 1
        data = data[:end]
    else:
        data = data[:limit]
    next_offset = offset + skipped + len(data)
    return offset + skipped, data, next_offset

def execute(task, issue_body="", issue_number=None):
    if task in {"files", "archive", "report"}:
        # Issue body is data only: strict JSON with a tiny allowlisted schema.
        from tools.termux_agent import file_inspector
        if len(issue_body.encode("utf-8")) > 4096:
            return 2, "Параметры задачи превышают 4 KiB."
        try:
            options = json.loads(issue_body or "{}")
        except json.JSONDecodeError:
            return 2, 'Передайте параметры в JSON, например {"path":"Reports"}'
        allowed_fields = {"path", "preview"} if task in {"files", "archive"} else {"id", "offset", "limit"}
        if not isinstance(options, dict) or set(options) - allowed_fields:
            return 2, "Недопустимые поля параметров задачи."
        try:
            if task == "report":
                report_id = options.get("id")
                offset = options.get("offset", 0)
                limit = options.get("limit", ARCHIVE_REPORT_CHUNK_BYTES)
                if not isinstance(report_id, int) or report_id < 1:
                    return 2, '"id" должен быть номером исходной задачи archive.'
                if not isinstance(offset, int) or offset < 0:
                    return 2, '"offset" должен быть неотрицательным числом байтов.'
                if not isinstance(limit, int) or not 1 <= limit <= ARCHIVE_REPORT_CHUNK_BYTES:
                    return 2, f'"limit" должен быть от 1 до {ARCHIVE_REPORT_CHUNK_BYTES} байт.'
                report_path = REPORT_DIR / f"archive_issue_{report_id}.txt"
                if not report_path.is_file():
                    return 2, "Локальный отчёт не найден на этом устройстве."
                with report_path.open("rb") as stream:
                    start, chunk, next_offset = _read_utf8_chunk(stream, offset, limit)
                total = report_path.stat().st_size
                return 0, (f"Локальный отчёт #{report_id}; байтов {start}–{next_offset} из {total}.\n"
                           f"Следующий offset: {next_offset}\n\n" +
                           chunk.decode("utf-8"))
            relative = options.get("path", "")
            preview = options.get("preview")
            if not isinstance(relative, str) or (preview is not None and not isinstance(preview, str)):
                return 2, '"path" и "preview" должны быть строками.'
            if task == "files":
                if preview is not None:
                    return 2, '"preview" доступен только для задачи archive.'
                return 0, file_inspector.list_downloads(relative)
            if not relative:
                return 2, 'Для archive укажите "path" относительно Download.'
            return 0, file_inspector.inspect_archive(relative, preview)
        except Exception as exc:
            return 2, f"{type(exc).__name__}: {exc}"

    if task == "status":
        return run(["git", "status", "--short", "--branch"])
    if task == "sync":
        code, output = run(["git", "status", "--porcelain"])
        if code or output.strip():
            return 2, "Отказ: рабочее дерево не чистое. Сначала сохраните локальные изменения.\n" + output
        return run(["git", "pull", "--ff-only", "origin", "main"], 600)
    if task == "diagnose":
        commands = (
            ["git", "status", "--short", "--branch"],
            ["git", "log", "-5", "--oneline", "--decorate"],
            ["git", "diff", "--check"],
            ["git", "diff", "--cached", "--check"],
            ["cmake", "--version"],
            ["ctest", "--test-dir", "build-termux", "-N"],
        )
        lines, failed = [], False
        for command in commands:
            lines.append("$ " + " ".join(command))
            try:
                code, output = run(command, 60)
                lines.append(output or "(no output)")
                if code != 0 and command[:3] != ["ctest", "--test-dir", "build-termux"]:
                    failed = True
            except OSError as exc:
                lines.append(f"{type(exc).__name__}: {exc}")
                failed = True
        if not (ROOT / "build-termux" / "CTestTestfile.cmake").is_file():
            lines.append("NOTE: build-termux is not configured; test inventory is unavailable.")
        lines.append("READ-ONLY: no files modified; no tests executed.")
        return (1 if failed else 0), "\n".join(lines)
    if task == "diffcheck":
        commands = (
            ["git", "diff", "--check"],
            ["git", "diff", "--cached", "--check"],
        )
        lines, failed = [], False
        for command in commands:
            lines.append("$ " + " ".join(command))
            code, output = run(command, 60)
            lines.append(output or ("OK: no whitespace errors." if code == 0 else "FAILED"))
            failed = failed or code != 0
        return (1 if failed else 0), "\n".join(lines)
    if task == "inventory":
        commands = (
            ["uname", "-a"], ["git", "--version"], ["cmake", "--version"],
            ["clang++", "--version"], ["python", "--version"],
            ["df", "-h", str(ROOT)],
        )
        lines, failed = [], False
        for command in commands:
            lines.append("$ " + " ".join(command))
            try:
                code, output = run(command, 30)
                lines.append(output)
                failed = failed or code != 0
            except OSError as exc:
                lines.append(f"{type(exc).__name__}: {exc}")
                failed = True
        return (1 if failed else 0), "\n".join(lines)
    if task == "configure":
        return run(["cmake", "-S", ".", "-B", "build-termux",
                    "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Release"], 1200)
    if task == "build":
        if not (ROOT / "build-termux" / "CMakeCache.txt").is_file():
            return 2, "Сначала выполните задачу configure."
        return run(["cmake", "--build", "build-termux", "--parallel", "2"], 3600)
    if task == "test":
        if not (ROOT / "build-termux" / "CTestTestfile.cmake").is_file():
            return 2, "Сначала выполните configure и build."
        return run(["ctest", "--test-dir", "build-termux", "--output-on-failure"], 3600)
    return 2, "Задача не разрешена."

def load_state():
    if not STATE_FILE.exists():
        return {}
    try:
        state = json.loads(STATE_FILE.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise SystemExit(f"Файл состояния повреждён; остановка без перезаписи: {exc}")
    if isinstance(state, list):
        # Migrate the previous worker's list of completed issue numbers.
        migrated = {}
        for number in state:
            if str(number).isdigit():
                migrated[str(number)] = {"phase": "done", "task": "legacy"}
        save_state(migrated)
        return migrated
    if not isinstance(state, dict):
        raise SystemExit("Неверный формат файла состояния; остановка без перезаписи.")
    return state

def save_state(state):
    CONFIG.mkdir(parents=True, exist_ok=True)
    temporary = STATE_FILE.with_suffix(".tmp")
    with temporary.open("w", encoding="utf-8") as handle:
        json.dump(state, handle, ensure_ascii=False, sort_keys=True)
        handle.flush()
        os.fsync(handle.fileno())
    os.chmod(temporary, 0o600)
    os.replace(temporary, STATE_FILE)

def issue_marker(number):
    return f"{MARKER_PREFIX}{number} -->"

def find_existing_report(number, token):
    page = 1
    marker = issue_marker(number)
    while True:
        query = urllib.parse.urlencode({"per_page": 100, "page": page})
        comments = request(f"/issues/{number}/comments?{query}", token)
        for comment in comments:
            author = (comment.get("user") or {}).get("login", "").lower()
            if author == OWNER and marker in comment.get("body", ""):
                return comment.get("id")
        if len(comments) < 100:
            return None
        page += 1

def list_open_issues(token):
    page = 1
    while True:
        query = urllib.parse.urlencode({"state": "open", "per_page": 100, "page": page})
        issues = request(f"/issues?{query}", token)
        for issue in issues:
            yield issue
        if len(issues) < 100:
            return
        page += 1

def process_issue(issue, token, state):
    number = issue.get("number")
    key = str(number)
    if not isinstance(number, int) or issue.get("pull_request"):
        return
    title = issue.get("title", "")
    if not title.startswith("[termux-agent] "):
        return
    if (issue.get("user") or {}).get("login", "").lower() != OWNER:
        return

    entry = state.get(key)
    if entry is None:
        task = title[len("[termux-agent] "):].strip().lower()
        entry = {"phase": "claimed", "task": task}
        state[key] = entry
        save_state(state)
        if task not in ALLOWED:
            code, output = 2, f"Отклонено: разрешены только {', '.join(sorted(ALLOWED))}."
        else:
            print(f"Running issue #{number}: {task}", flush=True)
            try:
                code, output = execute(task, issue.get("body") or "", number)
                if task == "archive" and code == 0:
                    report_bytes = output.encode("utf-8")
                    if len(report_bytes) > ARCHIVE_REPORT_MAX_BYTES:
                        code, output = 2, "Отчёт превышает локальный предел 250 MiB; сузьте каталог или запрос."
                    else:
                        REPORT_DIR.mkdir(parents=True, exist_ok=True)
                        os.chmod(REPORT_DIR.parent, 0o700)
                        os.chmod(REPORT_DIR, 0o700)
                        report_path = REPORT_DIR / f"archive_issue_{number}.txt"
                        used_bytes = sum(p.stat().st_size for p in REPORT_DIR.glob("archive_issue_*.txt") if p.is_file())
                        old_bytes = report_path.stat().st_size if report_path.exists() else 0
                        if used_bytes - old_bytes + len(report_bytes) > ARCHIVE_REPORT_TOTAL_BYTES:
                            code, output = 2, "Отчёт не сохранён: общий лимит локальных отчётов 500 MiB исчерпан. Старые отчёты автоматически не удаляются."
                            entry.update({"phase": "result_ready", "code": int(code), "output": output})
                            save_state(state)
                            raise RuntimeError("archive report storage quota exceeded")
                        temporary = report_path.with_suffix(".tmp")
                        with temporary.open("wb") as handle:
                            handle.write(report_bytes)
                            handle.flush()
                            os.fsync(handle.fileno())
                        os.chmod(temporary, 0o600)
                        os.replace(temporary, report_path)
                        with report_path.open("rb") as handle:
                            _, first_bytes, first_next_offset = _read_utf8_chunk(handle, 0, ARCHIVE_REPORT_CHUNK_BYTES)
                        first = first_bytes.decode("utf-8")
                        output = (f"Отчёт сохранён локально: {report_path.name}\n"
                                  f"Размер: {len(report_bytes)} байт (лимит 250 MiB).\n"
                                  f"Следующая порция: Issue [termux-agent] report с JSON "
                                  f'{{"id":{number},"offset":{first_next_offset},"limit":40000}}. Offset — в байтах.\n\n{first}')
            except Exception as exc:
                code, output = 1, f"{type(exc).__name__}: {exc}"
        entry.update({"phase": "result_ready", "code": int(code), "output": str(output)[-MAX_REPORT_OUTPUT_CHARS:]})
        save_state(state)
    elif entry.get("phase") == "claimed":
        entry.update({
            "phase": "result_ready", "code": 125,
            "output": "Worker остановился во время выполнения или до сохранения результата. "
                      "Автоматический повтор запрещён; проверьте устройство и создайте новую задачу."
        })
        save_state(state)

    if entry.get("phase") == "result_ready":
        existing_id = find_existing_report(number, token)
        if existing_id is None:
            code = entry.get("code", 1)
            prefix = "SUCCESS" if code == 0 else "FAILED"
            marker = issue_marker(number)
            report = (f"{marker}\nTermux worker: {prefix} — {entry.get('task', 'unknown')}\n\n"
                      f"```text\n{entry.get('output', '')[-MAX_REPORT_OUTPUT_CHARS:]}\n```")
            comment = request(f"/issues/{number}/comments", token, "POST", {"body": report})
            existing_id = comment.get("id")
        entry.update({"phase": "commented", "comment_id": existing_id})
        save_state(state)

    if entry.get("phase") == "commented":
        request(f"/issues/{number}", token, "PATCH", {"state": "closed"})
        entry["phase"] = "done"
        save_state(state)

def acquire_process_lock(handle):
    if fcntl is not None:
        fcntl.flock(handle.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
    else:
        handle.seek(0)
        handle.write("\\0")
        handle.flush()
        handle.seek(0)
        msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)

def main():
    if not (ROOT / ".git").exists():
        raise SystemExit(f"Git-репозиторий не найден: {ROOT}")
    if not TOKEN_FILE.is_file():
        raise SystemExit(f"Файл GitHub token не найден: {TOKEN_FILE}")
    token = TOKEN_FILE.read_text(encoding="utf-8").strip()
    if not token:
        raise SystemExit("GitHub token file is empty.")
    CONFIG.mkdir(parents=True, exist_ok=True)
    os.chmod(CONFIG, 0o700)

    with LOCK_FILE.open("a+", encoding="utf-8") as lock_handle:
        try:
            acquire_process_lock(lock_handle)
        except (BlockingIOError, OSError):
            print("AutoMindAI worker already running; exiting.", flush=True)
            return
        state = load_state()
        print("AutoMindAI Termux worker started; allowlisted tasks:",
              ", ".join(sorted(ALLOWED)), flush=True)
        while True:
            try:
                for issue in list_open_issues(token):
                    try:
                        process_issue(issue, token, state)
                    except urllib.error.HTTPError as exc:
                        print(f"Issue processing HTTP error: {format_http_error(exc)}", flush=True)
                    except Exception as exc:
                        print(f"Issue processing error: {type(exc).__name__}: {exc}", flush=True)
            except urllib.error.HTTPError as exc:
                print(f"GitHub HTTP error: {format_http_error(exc)}", flush=True)
            except Exception as exc:
                print(f"Worker error: {type(exc).__name__}: {exc}", flush=True)
            time.sleep(POLL_SECONDS)

if __name__ == "__main__":
    main()
