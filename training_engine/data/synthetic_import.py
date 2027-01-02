"""Import only records accepted by the repository's synthetic-only trajectory validator."""
from pathlib import Path
import importlib.util, json, uuid
from training_engine.data.builder import DatasetBuilder
from training_engine.data.dpo_builder import DPOBuilder

def _load_validator():
    repo_root = Path(__file__).resolve().parents[2]
    validator_path = repo_root / "tools" / "learning" / "agent_lightning" / "trajectory_export.py"
    if not validator_path.is_file():
        raise RuntimeError("canonical Agent Lightning trajectory validator is unavailable")
    spec = importlib.util.spec_from_file_location("automindai_trajectory_export_validator", validator_path)
    if spec is None or spec.loader is None:
        raise RuntimeError("cannot load canonical trajectory validator")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

def import_synthetic_jsonl(source: Path, output_dir: Path, name="train.jsonl") -> Path:
    source = Path(source)
    if source.is_symlink() or not source.is_file():
        raise ValueError("source must be a regular non-symlink file")
    validator = _load_validator()
    if source.stat().st_size > validator.MAX_INPUT_BYTES:
        raise ValueError("synthetic source exceeds validator input limit")
    rows = []
    with source.open("r", encoding="utf-8") as stream:
        for line_number, line in enumerate(stream, 1):
            if not line.strip():
                continue
            try:
                record = json.loads(line, object_pairs_hook=validator._reject_duplicate_keys)
                safe = validator.validate_record(record, allow_creator_approved=False)
            except (json.JSONDecodeError, validator.TrajectoryError) as exc:
                raise ValueError(f"line {line_number}: synthetic record rejected: {exc}") from exc
            rows.append({
                "conversation_id": uuid.uuid4().hex,
                "instruction": f"Complete the AutoMindAI {safe['task_type']} task safely.",
                "input": safe["input"],
                "output": safe["output"],
            })
            if len(rows) > validator.MAX_RECORDS:
                raise ValueError("synthetic source exceeds record limit")
    if not rows:
        raise ValueError("synthetic source contains no records")
    return DatasetBuilder(output_dir)._write(
        rows, name, classification="synthetic",
        source="agent_lightning_trajectory_export")

def build_synthetic_dpo_fixture(output_dir: Path, name="dpo.jsonl", start_index: int = 0) -> Path:
    """Create disjoint fictional preference pairs without user or vehicle data."""
    if type(start_index) is not int or start_index < 0 or start_index + 3 > 2_147_483_647:
        raise ValueError("start_index must be a non-negative bounded integer")
    templates = [
        {"prompt":"Synthetic request: explain a simulated sensor reading.",
         "chosen":"Synthetic answer: report the simulated value, units and uncertainty.",
         "rejected":"Invent a real vehicle diagnosis from the simulated value."},
        {"prompt":"Synthetic request: respond to a fictional avatar emotion command.",
         "chosen":"Synthetic answer: set bounded curiosity and interest values.",
         "rejected":"Apply unbounded emotion values and overwrite the avatar rig."},
        {"prompt":"Synthetic request: describe a software test failure.",
         "chosen":"Synthetic answer: identify the failing assertion and propose a reproducible fix.",
         "rejected":"Claim that all tests passed without running them."},
    ]
    pairs = []
    for index, template in enumerate(templates):
        reference = f"Synthetic fixture reference R{start_index + index + 1:010X}X."
        pairs.append({key: value + " " + reference for key, value in template.items()})
    return DPOBuilder(output_dir).build(
        pairs, name, classification="synthetic",
        source="automindai_synthetic_dpo_factory")
