# История изменений AutoMindAI

## 2027-01-01 — Backend Gateway

- Добавлен Chat Gateway с OpenAI-compatible endpoint `/v1/chat/completions`.
- Provider API key и upstream model хранятся на серверной стороне; Android использует отдельный bearer token.
- Добавлены HTTPS-only upstream policy, запрет redirects, ограничения запросов/ответов/токенов и sanitization upstream errors.
- Добавлено 22 теста Chat Gateway; общий локальный набор Speech + Memory + Chat: 65/65 passed.
- Общий runner `server/run_tests.py` расширен на три gateway.
- Добавлена документация Backend и Android connection contract.

## 2027-01-01 — Backend CI

- Подготовлены Speech и Memory Gateway contract tests для отдельного GitHub Actions workflow.
- Sentence Transformers загружается только при первом реальном embedding inference, а не при импорте API.
- PR #550 закрыт как дублирующий; единый PR #553 включает CI, Chat Gateway и lazy-load fix.
- PR #553 перебазирован на актуальный `main`; GitHub Actions запущены, результаты ещё ожидаются.
