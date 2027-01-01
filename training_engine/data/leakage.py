"""Prompt-level dataset leakage checks shared by training and evaluation paths."""
from pathlib import Path
import json
import unicodedata


def normalize_prompt(value: str) -> str:
    """Normalize harmless Unicode/case/whitespace differences for leakage checks."""
    if not isinstance(value, str):
        raise ValueError("dataset prompts must be strings")
    return " ".join(unicodedata.normalize("NFKC", value).casefold().split())


def assert_no_prompt_overlap(
    training_file: Path,
    holdout_rows: list[dict],
    training_prompt_key: str,
    holdout_prompt_key: str = "input",
) -> dict[str, int]:
    """Reject any training example whose prompt also appears in the holdout set.

    SFT rows use input while DPO rows use prompt. The held-out evaluator always
    uses SFT input rows, so callers select the appropriate training key. Responses
    are deliberately ignored: learning a different answer to an evaluated prompt
    still leaks that prompt into training.
    """
    if not isinstance(training_prompt_key, str) or not training_prompt_key:
        raise ValueError("training_prompt_key must be a non-empty string")
    if not isinstance(holdout_prompt_key, str) or not holdout_prompt_key:
        raise ValueError("holdout_prompt_key must be a non-empty string")
    if not isinstance(holdout_rows, list) or not holdout_rows:
        raise ValueError("holdout rows must be a non-empty list")

    holdout_prompts: set[str] = set()
    for index, row in enumerate(holdout_rows, 1):
        if not isinstance(row, dict) or holdout_prompt_key not in row:
            raise ValueError(f"holdout row {index} is missing {holdout_prompt_key}")
        prompt = normalize_prompt(row[holdout_prompt_key])
        if prompt:
            holdout_prompts.add(prompt)

    training_prompts: set[str] = set()
    overlap: set[str] = set()
    with Path(training_file).open("r", encoding="utf-8") as stream:
        for line_number, line in enumerate(stream, 1):
            if not line.strip():
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValueError(f"training row {line_number} is invalid JSON") from exc
            if not isinstance(row, dict) or training_prompt_key not in row:
                raise ValueError(
                    f"training row {line_number} is missing {training_prompt_key}"
                )
            prompt = normalize_prompt(row[training_prompt_key])
            if prompt:
                training_prompts.add(prompt)
                if prompt in holdout_prompts:
                    overlap.add(prompt)

    if overlap:
        raise ValueError(
            f"training and holdout contain {len(overlap)} overlapping prompt(s)"
        )
    return {
        "training_prompts": len(training_prompts),
        "holdout_prompts": len(holdout_prompts),
        "overlapping_prompts": 0,
    }
