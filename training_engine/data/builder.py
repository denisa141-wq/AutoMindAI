"""Atomic JSONL dataset creation and strict validation."""
from pathlib import Path
import hashlib, json, os, re, uuid
from training_engine.data.privacy import redact_basic_pii

class DatasetValidator:
    REQUIRED = {"instruction", "input", "output"}
    OPTIONAL = {"conversation_id"}
    MAX_LINE_BYTES = 1_048_576
    MAX_FIELD_CHARS = 200_000
    MAX_DATASET_BYTES = 256 * 1024 * 1024

    @staticmethod
    def _reject_constant(value):
        raise ValueError(f"non-finite JSON number is not allowed: {value}")

    @staticmethod
    def _reject_duplicate_keys(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f"duplicate JSON key: {key}")
            result[key] = value
        return result

    @classmethod
    def validate(cls, path: Path) -> dict:
        path = Path(path)
        if path.is_symlink() or not path.is_file():
            raise ValueError("dataset must be a regular non-symlink file")
        if path.stat().st_size > cls.MAX_DATASET_BYTES:
            raise ValueError("dataset exceeds 256 MiB")
        stats = {"lines": 0, "empty_outputs": 0}
        with path.open("r", encoding="utf-8") as stream:
            for line_number, line in enumerate(stream, 1):
                if len(line.encode("utf-8")) > cls.MAX_LINE_BYTES:
                    raise ValueError(f"line {line_number}: exceeds 1 MiB")
                try:
                    row = json.loads(line, parse_constant=cls._reject_constant, object_pairs_hook=cls._reject_duplicate_keys)
                except (json.JSONDecodeError, ValueError) as exc:
                    raise ValueError(f"line {line_number}: invalid JSON: {exc}") from exc
                if not isinstance(row, dict):
                    raise ValueError(f"line {line_number}: expected object")
                missing = cls.REQUIRED - row.keys()
                unknown = row.keys() - cls.REQUIRED - cls.OPTIONAL
                if missing or unknown:
                    raise ValueError(f"line {line_number}: missing={sorted(missing)}, unknown={sorted(unknown)}")
                if any(not isinstance(row[key], str) for key in cls.REQUIRED):
                    raise ValueError(f"line {line_number}: required fields must be strings")
                if not row["output"].strip():
                    raise ValueError(f"line {line_number}: empty output")
                if any(len(row[key]) > cls.MAX_FIELD_CHARS for key in cls.REQUIRED):
                    raise ValueError(f"line {line_number}: field exceeds character limit")
                if any(redact_basic_pii(row[key]) != row[key] for key in cls.REQUIRED):
                    raise ValueError(f"line {line_number}: possible PII or secret; redact before training")
                if "conversation_id" in row and (not isinstance(row["conversation_id"], str) or not re.fullmatch(r"[a-f0-9]{32}", row["conversation_id"])):
                    raise ValueError(f"line {line_number}: conversation_id must be an opaque generated UUID")
                stats["lines"] += 1
        if not stats["lines"]:
            raise ValueError("dataset is empty")
        return stats

class DatasetBuilder:
    def __init__(self, output_dir: Path):
        self.output_dir = Path(output_dir).resolve()
        self.output_dir.mkdir(parents=True, exist_ok=True)

    def _write(self, rows, name: str, classification="unverified", source="manual_builder") -> Path:
        if Path(name).name != name or not name.endswith(".jsonl"):
            raise ValueError("name must be a plain .jsonl filename")
        target = self.output_dir / name
        if target.is_symlink():
            raise ValueError("refusing to replace a symlink")
        temp = self.output_dir / f".{name}.{uuid.uuid4().hex}.tmp"
        count = 0
        try:
            with temp.open("x", encoding="utf-8") as stream:
                for row in rows:
                    stream.write(json.dumps(row, ensure_ascii=False, allow_nan=False) + "\n")
                    count += 1
                stream.flush(); os.fsync(stream.fileno())
            if not count:
                raise ValueError("dataset is empty")
            stats = DatasetValidator.validate(temp)
            digest = hashlib.sha256(temp.read_bytes()).hexdigest()
            sidecar = Path(str(target) + ".manifest.json")
            if sidecar.is_symlink():
                raise ValueError("refusing to replace a dataset manifest symlink")
            manifest = {"schema_version":1, "dataset_type":"sft",
                        "classification":classification, "source":source,
                        "dataset_sha256":digest, "record_count":stats["lines"]}
            os.replace(temp, target)
            sidecar_temp = sidecar.with_name(f".{sidecar.name}.{uuid.uuid4().hex}.tmp")
            try:
                with sidecar_temp.open("x", encoding="utf-8") as stream:
                    json.dump(manifest, stream, ensure_ascii=False, indent=2, allow_nan=False)
                    stream.flush(); os.fsync(stream.fileno())
                os.replace(sidecar_temp, sidecar)
            finally:
                sidecar_temp.unlink(missing_ok=True)
            return target
        finally:
            temp.unlink(missing_ok=True)

    def build_from_conversations(self, records: list[dict], name="train.jsonl") -> Path:
        def rows():
            groups = {}
            for index, item in enumerate(records, 1):
                if not isinstance(item, dict):
                    raise ValueError(f"record {index}: expected object")
                if item.get("consent") is not True or item.get("feedback") == "bad":
                    continue
                source_group = str(item.get("conversation_id") or item.get("id") or f"record-{index}")
                group_id = groups.setdefault(source_group, uuid.uuid4().hex)
                yield {
                    "conversation_id": group_id,
                    "instruction": redact_basic_pii(item.get("system_prompt", "")),
                    "input": redact_basic_pii(item.get("user_input", "")),
                    "output": redact_basic_pii(item.get("assistant_output", "")),
                }
        return self._write(rows(), name)

    def build_from_trajectories(self, trajectories: list[dict], name="train.jsonl") -> Path:
        def rows():
            for index, trajectory in enumerate(trajectories, 1):
                if not isinstance(trajectory, dict):
                    raise ValueError(f"trajectory {index}: expected object")
                if trajectory.get("consent") is not True:
                    continue
                turns = trajectory.get("turns", [])
                group_id = uuid.uuid4().hex
                if not isinstance(turns, list):
                    raise ValueError(f"trajectory {index}: turns must be a list")
                for turn in turns:
                    if not isinstance(turn, dict):
                        raise ValueError(f"trajectory {index}: turn must be an object")
                    yield {
                        "conversation_id": group_id,
                        "instruction": redact_basic_pii(turn.get("system_prompt", "")),
                        "input": redact_basic_pii(turn.get("user_input", "")),
                        "output": redact_basic_pii(turn.get("assistant_response", "")),
                    }
        return self._write(rows(), name)


def consented_data_allowed() -> bool:
    """Training on real, consented and rated conversations is an explicit opt-in."""
    return os.environ.get("AUTOMINDAI_ALLOW_CONSENTED_DATA", "").strip().lower() in {"1", "true", "yes"}


def validate_synthetic_manifest(dataset_path: Path, dataset_type="sft") -> dict:
    dataset_path = Path(dataset_path)
    sidecar = Path(str(dataset_path) + ".manifest.json")
    if sidecar.is_symlink() or not sidecar.is_file() or sidecar.stat().st_size > 65536:
        raise ValueError("synthetic dataset manifest is required and must be at most 64 KiB")
    try:
        manifest = json.loads(sidecar.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError("dataset manifest is unreadable") from exc
    if not isinstance(manifest, dict) or type(manifest.get("schema_version")) is not int or manifest.get("schema_version") != 1:
        raise ValueError("unsupported dataset manifest schema")
    consented = manifest.get("classification") == "consented" and consented_data_allowed()
    if manifest.get("classification") != "synthetic" and not consented:
        raise ValueError("only synthetic datasets are accepted by default")
    if dataset_type == "sft":
        stats = DatasetValidator.validate(dataset_path)["lines"]
        allowed_source = "agent_lightning_trajectory_export"
    elif dataset_type == "dpo":
        from training_engine.data.dpo_builder import DPOBuilder
        stats = DPOBuilder.validate(dataset_path)
        allowed_source = "automindai_synthetic_dpo_factory"
    else:
        raise ValueError("unsupported dataset type")
    digest = hashlib.sha256(dataset_path.read_bytes()).hexdigest()
    if (manifest.get("dataset_type") != dataset_type or manifest.get("dataset_sha256") != digest or
            type(manifest.get("record_count")) is not int or manifest.get("record_count") != stats):
        raise ValueError("dataset manifest does not match dataset content")
    if consented:
        allowed_source = "automindai_consented_conversations"
    if manifest.get("source") != allowed_source:
        raise ValueError("dataset provenance is not allowlisted")
    return manifest
