"""DPO preference dataset builder and validator."""
from pathlib import Path
import hashlib, json, os, uuid
from training_engine.data.privacy import redact_basic_pii

class DPOBuilder:
    REQUIRED = {"prompt", "chosen", "rejected"}
    @staticmethod
    def _reject_duplicate_keys(pairs):
        result = {}
        for key, value in pairs:
            if key in result: raise ValueError(f"duplicate JSON key: {key}")
            result[key] = value
        return result

    @staticmethod
    def validate(path: Path) -> int:
        path = Path(path)
        if path.is_symlink() or not path.is_file() or path.stat().st_size > 256 * 1024 * 1024:
            raise ValueError("DPO dataset must be a regular file no larger than 256 MiB")
        count = 0
        with path.open("r", encoding="utf-8") as stream:
            for line_no, line in enumerate(stream, 1):
                if len(line.encode("utf-8")) > 1_048_576:
                    raise ValueError(f"line {line_no}: exceeds 1 MiB")
                try: row = json.loads(line, parse_constant=lambda x: (_ for _ in ()).throw(ValueError(x)), object_pairs_hook=DPOBuilder._reject_duplicate_keys)
                except (json.JSONDecodeError, ValueError) as exc:
                    raise ValueError(f"line {line_no}: invalid JSON: {exc}") from exc
                if not isinstance(row, dict) or set(row) != DPOBuilder.REQUIRED:
                    raise ValueError(f"line {line_no}: expected prompt/chosen/rejected object")
                if any(not isinstance(row[key], str) or not row[key].strip() for key in DPOBuilder.REQUIRED):
                    raise ValueError(f"line {line_no}: all DPO fields must be non-empty strings")
                if row["chosen"].strip() == row["rejected"].strip():
                    raise ValueError(f"line {line_no}: chosen and rejected responses must differ")
                if any(redact_basic_pii(row[key]) != row[key] for key in DPOBuilder.REQUIRED):
                    raise ValueError(f"line {line_no}: possible PII or secret; redact before training")
                count += 1
        if not count: raise ValueError("DPO dataset is empty")
        return count

    def __init__(self, output_dir: Path):
        self.output_dir = Path(output_dir).resolve(); self.output_dir.mkdir(parents=True, exist_ok=True)

    def build(self, pairs: list[dict], name="dpo.jsonl", classification="unverified", source="manual_dpo_builder") -> Path:
        if Path(name).name != name or not name.endswith(".jsonl"):
            raise ValueError("name must be a plain .jsonl filename")
        target = self.output_dir / name
        if target.is_symlink(): raise ValueError("refusing to replace a symlink")
        temp = self.output_dir / f".{name}.{uuid.uuid4().hex}.tmp"
        try:
            with temp.open("x", encoding="utf-8") as stream:
                for index, pair in enumerate(pairs, 1):
                    if not isinstance(pair, dict): raise ValueError(f"pair {index}: expected object")
                    row = {key: pair.get(key) for key in self.REQUIRED}
                    if any(not isinstance(value, str) or not value.strip() for value in row.values()):
                        raise ValueError(f"pair {index}: prompt/chosen/rejected required")
                    row = {key: redact_basic_pii(value) for key, value in row.items()}
                    if row["chosen"].strip() == row["rejected"].strip():
                        raise ValueError(f"pair {index}: chosen and rejected responses must differ")
                    stream.write(json.dumps(row, ensure_ascii=False, allow_nan=False) + "\n")
                stream.flush(); os.fsync(stream.fileno())
            count = self.validate(temp)
            digest = hashlib.sha256(temp.read_bytes()).hexdigest()
            sidecar = Path(str(target) + ".manifest.json")
            if sidecar.is_symlink(): raise ValueError("refusing to replace a dataset manifest symlink")
            manifest = {"schema_version":1, "dataset_type":"dpo", "classification":classification,
                        "source":source, "dataset_sha256":digest, "record_count":count}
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
