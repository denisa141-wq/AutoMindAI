# Termux command worker (restricted)

This optional Android/Termux worker receives **named, allowlisted tasks** from GitHub Issues. It never executes arbitrary shell text or issue bodies.

## Allowed tasks

- `status` — Git working-tree status.
- `sync` — fast-forward only from `origin/main`, and only when the working tree is clean.
- `inventory` — report Termux tool versions and free storage.
- `diagnose` — read-only repository/build diagnostics, recent commits, whitespace checks, and test discovery (`ctest -N`); does not execute tests.
- `diffcheck` — check staged and unstaged diffs for whitespace errors without modifying files.
- `configure` — configure the CMake build in `build-termux`.
- `build` — build with at most two parallel jobs.
- `test` — run CTest.
- `files` — list entries in shared `~/storage/downloads` (optional JSON body: `{"path":"subfolder"}`).
- `archive` — inspect a ZIP/ZIP64, TAR, TAR.GZ or TGZ without extracting it (JSON body: `{"path":"backup.zip"}`). Optional text preview: `{"path":"backup.zip","preview":"docs/readme.txt"}`. The full report is stored locally on the phone, up to 250 MiB; the first 40,000 bytes are posted to GitHub.
- `report` — read a local archive report in chunks (JSON body: `{"id":424,"offset":40000,"limit":40000}`). `id` is the original archive Issue number; `offset` is a byte offset; `limit` is at most 40,000 bytes. Only the requested chunk is sent in the Issue comment.

Only issues authored by `denisa141-wq` with titles beginning `[termux-agent] ` are considered. Only the exact allowlisted task name after that prefix is accepted. Issue bodies are never interpreted as commands.

## One-time setup

After this change is merged to `main`:

```bash
cd ~/work/AutoMindAI
git pull --ff-only
mkdir -p ~/.config/automindai
chmod 700 ~/.config/automindai
read -s -p "GitHub fine-grained token (Issues: read/write): " TOKEN; echo
printf '%s' "$TOKEN" > ~/.config/automindai/github_token
unset TOKEN
chmod 600 ~/.config/automindai/github_token
```

Create a fine-grained token restricted to this repository with **Issues: read and write** only. Never paste the token into ChatGPT or commit it. The worker reads it from the private file above.

## Start automatically when Termux opens

The worker has an OS-level file lock. Multiple launch attempts are safe: only one process obtains the lock; additional copies exit.

Install this startup block once:

```bash
touch ~/.bashrc
if ! grep -q 'AutoMindAI: start the GitHub task worker' ~/.bashrc; then
cat >> ~/.bashrc <<'EOF'

# AutoMindAI: start the GitHub task worker
if [ -x "$PREFIX/bin/python" ] && [ -f "$HOME/work/AutoMindAI/tools/termux_agent/worker.py" ]; then
    nohup "$PREFIX/bin/python" "$HOME/work/AutoMindAI/tools/termux_agent/worker.py" \
      >> "$HOME/.config/automindai/worker.log" 2>&1 </dev/null &
fi
EOF
fi
```

Close and reopen a Termux session. The worker should start in the background. Check it with:

```bash
pgrep -af 'termux_agent/worker.py'
tail -n 40 ~/.config/automindai/worker.log
```

## Optional: start after phone reboot

Install the separate **Termux:Boot** Android add-on from the same trusted source as Termux. Open Termux:Boot once after installation, then create its startup script:

```bash
mkdir -p ~/.termux/boot
cat > ~/.termux/boot/start-automindai <<'EOF'
#!/data/data/com.termux/files/usr/bin/sh
termux-wake-lock
nohup "$PREFIX/bin/python" "$HOME/work/AutoMindAI/tools/termux_agent/worker.py" \
  >> "$HOME/.config/automindai/worker.log" 2>&1 </dev/null &
EOF
chmod 700 ~/.termux/boot/start-automindai
```

The boot add-on and Android battery policy affect whether background execution survives. This is not a guarantee against Android force-stop or aggressive vendor power management. Review Termux battery settings and test after reboot.

## Read-only Downloads and archive inspection

Termux must have shared-storage access enabled (`termux-setup-storage`). The inspector reads only `~/storage/downloads`; paths must be relative, parent traversal and symlinks are rejected. It never extracts, modifies, deletes, or uploads files. For example, create an issue titled `[termux-agent] files` with body `{}` to list Downloads, or `[termux-agent] archive` with body `{"path":"large-backup.zip"}` to list archive entries. To preview one text member, add `"preview":"folder/readme.txt"`.

Safety limits: at most 500 listed filesystem entries, 50,000 archive members per inspection, 16 MiB per previewed member, 20 GiB archive file size, 16 KiB of text preview, 250 MiB per archive report, and 500 MiB total report storage; new reports are refused when the quota is full, and old reports are never automatically deleted. The inspector writes report lines incrementally to a local temporary file and enforces the 250 MiB limit in UTF-8 bytes while writing; it does not first assemble the full report as a Python string or duplicate it with a full-size bytes object. ZIP64 metadata is supported by Python zipfile; TAR/TAR.GZ members are scanned sequentially without extracting to disk. A TAR.GZ preview may require decompressing data up to the selected member, and only the first 50,000 members are searched. ZIP central-directory metadata is still loaded by the standard library, so archives with extremely large entry counts can require substantial memory. ZIP and TAR-family archives are inspected without extraction; no archive is uploaded to GitHub. Text is decoded as UTF-8 with replacement for invalid bytes. The archive inspector streams up to 250 MiB of UTF-8 report output directly to the local report file. The worker stores the full report under `~/.config/automindai/reports/` with private directory/file permissions and posts only the first 40,000 bytes. Retrieve later sections with `[termux-agent] report` using the exact `Следующий offset` returned by each chunk. UTF-8 characters are kept intact at chunk boundaries. Each GitHub comment remains below the platform comment limit. Reports remain on the phone; only the requested chunk is sent to GitHub. Encrypted ZIP members and unsupported formats may fail closed. These limits reduce risk but do not make untrusted archives risk-free.

## Tasks and result handling

Create an issue such as `[termux-agent] inventory`, `[termux-agent] status`, `[termux-agent] diagnose`, `[termux-agent] diffcheck`, `[termux-agent] test`, `[termux-agent] files`, or `[termux-agent] archive`. The issue must be authored by the repository owner account. The worker polls every 10 seconds (`POLL_SECONDS = 10` in `tools/termux_agent/worker.py`).

The worker takes an exclusive OS file lock, persists a task claim before execution, and writes state atomically. If the process is interrupted after claiming a task, it does **not** repeat a potentially destructive build or sync; it reports the interruption for manual review. A unique marker in its result comment prevents duplicate comments if the network fails after GitHub accepted a comment. An issue is closed only after the result comment is confirmed. Corrupt state causes a safe stop rather than silently resetting task history.

View logs with `tail -f ~/.config/automindai/worker.log`. To stop the worker, use `pkill -f '[t]ools/termux_agent/worker.py'`.

## Security boundaries

- No shell execution, `eval`, or execution of issue-body text.
- No package installation, privileged commands, tracked source edits, ECU operations, vehicle-interface access, or automatic PR merges.
- `diagnose` and `diffcheck` are read-only; `diagnose` lists tests but does not execute them.
- `files` and `archive` only read shared Downloads; they never extract, modify, delete, or upload files.
- `sync` refuses a dirty working tree and only fast-forwards `origin/main`.
- Build parallelism is capped at two jobs.
- Keep the token private; do not include it in logs, issue bodies, or repository files.

