"""Conservative PII/secret minimization for training data; consent is still required."""
import re

_DATE = re.compile(r"(?:19|20)\d\d-(?:0[1-9]|1[0-2])-(?:0[1-9]|[12]\d|3[01])(?: \d{1,2})?")

_PATTERNS = (
    (re.compile(r"(?<![A-Za-z0-9])(?:gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|hf_[A-Za-z0-9]{20,}|sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16})"), "[TOKEN]"),
    (re.compile(r"(?i)\b(пароль|токен|секрет)\s*[:=]\s*[^\s,;]+"), r"\1=[REDACTED]"),
    (re.compile(r"(?i)\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}\b"), "[EMAIL]"),
    (re.compile(r"(?<!\w)(?:\+?\d[\d ()-]{7,}\d)(?!\w)"), lambda m: m.group(0) if _DATE.fullmatch(m.group(0)) else "[PHONE]"),
    (re.compile(r"(?i)\b[A-HJ-NPR-Z0-9]{17}\b"), "[VIN]"),
    (re.compile(r"(?i)\b(api[_-]?key|access[_-]?token|password|passwd|secret)\s*[:=]\s*[^\s,;]+"), r"\1=[REDACTED]"),
)

def redact_basic_pii(text: str) -> str:
    if not isinstance(text, str):
        raise TypeError("text must be str")
    for pattern, replacement in _PATTERNS:
        text = pattern.sub(replacement, text)
    return text
