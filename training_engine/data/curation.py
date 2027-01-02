"""Turn consented, user-rated conversation records into SFT and DPO datasets."""
import argparse, json
from pathlib import Path
from training_engine.data.builder import DatasetBuilder
from training_engine.data.dpo_builder import DPOBuilder
from training_engine.data.privacy import redact_basic_pii

SOURCE = "automindai_consented_conversations"


def _records(root: Path):
    for path in sorted(Path(root).glob("*.json")):
        if path.is_symlink() or not path.is_file() or path.stat().st_size > 1_048_576:
            continue
        item = json.loads(path.read_text(encoding="utf-8"))
        if isinstance(item, dict) and item.get("consent") is True:
            yield path.name.startswith("dpo_"), item


def build_from_experience(experience: Path, datasets: Path) -> dict:
    """SFT takes only answers rated 'good'; DPO takes user corrections."""
    sft, pairs = [], []
    for is_edit, item in _records(experience):
        if is_edit:
            if item["chosen"].strip() != item["rejected"].strip():
                pairs.append({key: item[key] for key in ("prompt", "chosen", "rejected")})
        elif item.get("feedback") == "good":
            sft.append({"conversation_id": item["id"],
                        "instruction": redact_basic_pii(item.get("system_prompt", "")),
                        "input": redact_basic_pii(item["user_input"]),
                        "output": redact_basic_pii(item["assistant_output"])})
    if sft:
        DatasetBuilder(datasets)._write(sft, "feedback_sft.jsonl", "consented", SOURCE)
    if pairs:
        DPOBuilder(datasets).build(pairs, "feedback_dpo.jsonl", "consented", SOURCE)
    return {"sft_records": len(sft), "dpo_records": len(pairs)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--experience", type=Path, required=True)
    parser.add_argument("--datasets", type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(build_from_experience(args.experience, args.datasets)))
