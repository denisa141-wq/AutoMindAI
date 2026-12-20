"""Conservative PII/secret minimization for training data; consent is still required."""
import re

_PATTERNS = (
    (re.compile(r"(?i)\\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\\.[A-Z]{2,}\\b"), "[EMAIL]"),
    (re.compile(r"(?<!\\w)(?:\\+?\\d[\\d ()-]{7,}\\d)(?!\\w)"), "[PHONE]"),
    (re.compile(r"(?i)\\b[A-HJ-NPR-Z0-9]{17}\\b"), "[VIN]"),
    (re.compile(r"(?i)\\b(api[_-]?key|access[_-]?token|password|passwd|secret)\\s*[:=]\\s*[^\\s,;]+"), r"\\1=[REDACTED]"),
)

def redact_basic_pii(text: str) -> str:
    if not isinstance(text, str):
        raise TypeError("text must be str")
    for pattern, replacement in _PATTERNS:
        text = pattern.sub(replacement, text)
    return text
