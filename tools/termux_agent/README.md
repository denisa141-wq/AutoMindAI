# Termux command worker (restricted)

This optional Android/Termux worker receives **named, allowlisted tasks** from GitHub Issues. It does not execute arbitrary shell commands or issue text.

## Tasks
- `status` — Git working-tree status.
- `sync` — fast-forward only from `origin/main`, and only when the working tree is clean.
- `inventory` — report Termux tool versions and free storage.
- `configure` — configure the portable CMake build in `build-termux`.
- `build` — build that configured tree, with at most two parallel jobs.
- `test` — run CTest.

Only issues authored by `denisa141-wq` with titles exactly beginning `[termux-agent] ` are considered. The worker posts a result comment and closes the issue. No secrets are written to the repository.

## One-time setup in Termux

After this change is merged to main:

```bash
cd ~/work/AutoMindAI
git pull --ff-only
mkdir -p ~/.config/automindai
chmod 700 ~/.config/automindai
read -s -p "GitHub fine-grained token (Issues: read/write): " TOKEN; echo
printf '%s' "$TOKEN" > ~/.config/automindai/github_token
unset TOKEN
chmod 600 ~/.config/automindai/github_token
python tools/termux_agent/worker.py
```

Create a fine-grained GitHub token restricted to this repository with **Issues: read and write** only. Do not paste it into ChatGPT or commit it. The worker polls once per minute. Keep Termux alive; Android battery optimization may stop background processes.

To issue a task, create a GitHub issue titled, for example, `[termux-agent] inventory`, `[termux-agent] configure`, or `[termux-agent] test`. The issue author must be the repository owner account.

## Security
The worker runs only fixed Python argument arrays; it never uses a shell, `eval`, or command text from issue bodies. It does not install packages, use sudo, edit tracked source files, flash ECUs, access vehicle interfaces, or merge pull requests. `sync` refuses to run with local modifications. Stop it with Ctrl+C.
