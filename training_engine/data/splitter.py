"""Deterministic group-aware JSONL split; records from one conversation never leak across splits."""
from pathlib import Path
import hashlib, json, math, os, random, uuid
from training_engine.data.builder import validate_synthetic_manifest
from training_engine.data.leakage import normalize_prompt

def split_jsonl(source: Path, output_dir: Path, train=0.8, validation=0.1, test=0.1, seed=42):
    ratios = (train, validation, test)
    if any(not isinstance(value, (int, float)) or not math.isfinite(value) or value <= 0 for value in ratios):
        raise ValueError("split ratios must be finite positive numbers")
    if abs(sum(ratios) - 1.0) > 1e-9: raise ValueError("split ratios must sum to 1")
    source_manifest = validate_synthetic_manifest(source, "sft")
    # Keep both conversation groups and duplicate prompts together. A prompt
    # repeated in a different conversation must not land in another split.
    groups = {}
    parents = {}
    component_sizes = {}
    prompt_owner = {}

    def find(group):
        # Iterative path compression avoids Python recursion limits even when
        # input order would otherwise create a long parent chain.
        if group not in parents:
            parents[group] = group
            component_sizes[group] = 1
        root = group
        while parents[root] != root:
            root = parents[root]
        while parents[group] != group:
            parent = parents[group]
            parents[group] = root
            group = parent
        return root

    def union(left, right):
        left_root, right_root = find(left), find(right)
        if left_root == right_root:
            return
        # Union by size keeps the forest height logarithmic. Lexical tie-break
        # makes split output deterministic for the same input and seed.
        if (component_sizes[left_root] < component_sizes[right_root]
                or (component_sizes[left_root] == component_sizes[right_root]
                    and left_root > right_root)):
            left_root, right_root = right_root, left_root
        parents[right_root] = left_root
        component_sizes[left_root] += component_sizes.pop(right_root)

    with Path(source).open("r", encoding="utf-8") as stream:
        for line in stream:
            row = json.loads(line)
            group = row.get("conversation_id") or uuid.uuid4().hex
            find(group)
            groups.setdefault(group, []).append(row)
            prompt = normalize_prompt(row["input"])
            if prompt:
                owner = prompt_owner.setdefault(prompt, group)
                union(group, owner)

    grouped_rows = {}
    for group, rows in groups.items():
        grouped_rows.setdefault(find(group), []).extend(rows)
    keys = sorted(grouped_rows); random.Random(seed).shuffle(keys)
    if len(keys) < 3: raise ValueError("at least three distinct conversation groups are required")
    n_train = max(1, round(len(keys) * train))
    n_validation = max(1, round(len(keys) * validation))
    if n_train + n_validation >= len(keys):
        n_train, n_validation = len(keys) - 2, 1
    assignments = {"train":keys[:n_train], "validation":keys[n_train:n_train+n_validation], "test":keys[n_train+n_validation:]}
    target = Path(output_dir); target.mkdir(parents=True, exist_ok=True)
    stats = {}
    for name, group_ids in assignments.items():
        path = target / f"{name}.jsonl"
        temp = target / f".{name}.{uuid.uuid4().hex}.tmp"
        with temp.open("x", encoding="utf-8") as stream:
            for group_id in group_ids:
                for row in grouped_rows[group_id]: stream.write(json.dumps(row, ensure_ascii=False, allow_nan=False) + "\n")
        temp.replace(path)
        count = sum(len(grouped_rows[group_id]) for group_id in group_ids)
        sidecar = Path(str(path) + ".manifest.json")
        sidecar_temp = target / f".{sidecar.name}.{uuid.uuid4().hex}.tmp"
        manifest = {"schema_version":1, "dataset_type":"sft", "classification":source_manifest["classification"],
                    "source":source_manifest["source"],
                    "dataset_sha256":hashlib.sha256(path.read_bytes()).hexdigest(),
                    "record_count":count}
        with sidecar_temp.open("x", encoding="utf-8") as stream:
            json.dump(manifest, stream, ensure_ascii=False, indent=2, allow_nan=False)
            stream.flush(); os.fsync(stream.fileno())
        sidecar_temp.replace(sidecar)
        stats[name] = count
    return stats
