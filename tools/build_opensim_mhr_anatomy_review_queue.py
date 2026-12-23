#!/usr/bin/env python3
"""Create a conservative human-review queue between OpenSim muscles and MHR anatomy."""
from __future__ import annotations
import argparse
import json
import re
from pathlib import Path


def lexical_key(value: str) -> str:
    """Normalize separators only; do not translate synonyms or infer anatomy."""
    return re.sub(r"[-\s]+", "_", value.strip().lower())


def laterality(name: str) -> str:
    suffix = name.lower().rsplit("_", 1)[-1]
    if suffix in {"l", "left"}:
        return "left"
    if suffix in {"r", "right"}:
        return "right"
    return "midline_or_unspecified"


def build_queue(registry: dict, attachments: dict, coarse: dict, bones: dict) -> dict:
    entries = registry.get("registry")
    if not isinstance(entries, list) or not entries:
        raise ValueError("OpenSim registry is empty or malformed")
    canonical_bones = {b["name"] for b in bones.get("bones", [])}
    if len(canonical_bones) != 126 or bones.get("expected_bone_count") != 126:
        raise ValueError("MHR canonical bone catalog must contain exactly 126 unique bones")

    attachment_names = {
        lexical_key(m.get("canonical_name", ""))
        for m in attachments.get("muscles", [])
        if m.get("canonical_name")
    }
    coarse_entries = coarse.get("muscles", [])
    coarse_ids = {lexical_key(m["id"]) for m in coarse_entries if m.get("id")}
    invalid_proxy_bones = sorted({
        bone for item in coarse_entries for bone in item.get("segment_bones", [])
        if bone not in canonical_bones
    })
    if invalid_proxy_bones:
        raise ValueError(f"Coarse proxy references non-canonical MHR bones: {invalid_proxy_bones}")

    queue = []
    exact_attachment_matches = []
    exact_coarse_matches = []
    for item in sorted(entries, key=lambda x: x["source_name"]):
        name = item["source_name"]
        key = lexical_key(name)
        attachment_match = key if key in attachment_names else None
        coarse_match = key if key in coarse_ids else None
        if attachment_match:
            exact_attachment_matches.append(name)
        if coarse_match:
            exact_coarse_matches.append(name)
        queue.append({
            "opensim_component_name": name,
            "laterality_from_explicit_name_suffix": laterality(name),
            "anatomical_group": None,
            "anatomical_group_status": "REQUIRES_SOURCE_REVIEW",
            "attachment_catalog_exact_match": attachment_match,
            "coarse_mhr_proxy_exact_match": coarse_match,
            "mhr_bone_mapping": None,
            "mhr_mapping_status": "NOT_ASSIGNED",
            "origin_site": None,
            "insertion_site": None,
            "path_geometry_status": "SOURCE_FRAME_UNTRANSFORMED",
            "review_status": "PENDING_ANATOMICAL_REVIEW",
        })

    names = [x["source_name"] for x in entries]
    if len(names) != len(set(names)):
        raise ValueError("OpenSim registry contains duplicate source names")
    return {
        "schema_version": 1,
        "status": "ANATOMICAL_REVIEW_QUEUE_ONLY",
        "source_registry_status": registry.get("status"),
        "mhr_rig": {
            "expected_bone_count": 126,
            "canonical_bone_count": len(canonical_bones),
            "native_skeleton_mutated": False,
            "bind_pose_mutated": False,
            "skin_weights_mutated": False,
        },
        "existing_catalogs": {
            "attachment_catalog_records": len(attachments.get("muscles", [])),
            "coarse_proxy_records": len(coarse_entries),
            "coarse_proxy_status": coarse.get("status"),
            "coarse_proxy_bone_references_valid": True,
        },
        "coverage": {
            "opensim_unique_muscles": len(queue),
            "explicit_left": sum(x["laterality_from_explicit_name_suffix"] == "left" for x in queue),
            "explicit_right": sum(x["laterality_from_explicit_name_suffix"] == "right" for x in queue),
            "midline_or_unspecified": sum(x["laterality_from_explicit_name_suffix"] == "midline_or_unspecified" for x in queue),
            "exact_attachment_catalog_name_matches": len(exact_attachment_matches),
            "exact_coarse_proxy_id_matches": len(exact_coarse_matches),
            "anatomical_groups_assigned": 0,
            "mhr_bone_mappings_assigned": 0,
            "calibrated_attachment_sites_created": 0,
        },
        "exact_matches": {
            "attachment_catalog": exact_attachment_matches,
            "coarse_proxy_ids": exact_coarse_matches,
        },
        "review_queue": queue,
        "safety": [
            "Laterality is extracted only from an explicit terminal _l/_r/_left/_right suffix.",
            "Separator normalization is used only for exact string comparison; no synonym expansion or fuzzy matching is performed.",
            "A coarse segment proxy is not an anatomical origin, insertion, enthesis, or surface attachment.",
            "No OpenSim-to-MHR coordinate conversion, bone mapping, surface projection, or runtime deformation is performed.",
            "MHR-126 canonical names, hierarchy, bind pose, mesh and native Skin Weights remain unchanged.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--registry", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--attachments", type=Path, default=Path("assets/muscle_attachment_registry_v1.json"))
    parser.add_argument("--coarse", type=Path, default=Path("assets/mhr_126_muscle_bindings.json"))
    parser.add_argument("--bones", type=Path, default=Path("assets/mhr_126_bone_catalog_ru.json"))
    args = parser.parse_args()
    data = build_queue(*(json.loads(p.read_text(encoding="utf-8")) for p in
                         (args.registry, args.attachments, args.coarse, args.bones)))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("PASS: review queue={}; exact attachment matches={}; exact coarse matches={}".format(
        data["coverage"]["opensim_unique_muscles"],
        data["coverage"]["exact_attachment_catalog_name_matches"],
        data["coverage"]["exact_coarse_proxy_id_matches"]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
