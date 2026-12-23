#!/usr/bin/env python3
"""Build a deduplicated, source-traceable OpenSim muscle reference registry."""
from __future__ import annotations
import argparse
import hashlib
import json
import tempfile
import urllib.request
from collections import Counter
from pathlib import Path
from import_opensim_muscle_paths import extract

SOURCES = {
    "gait2354": {
        "url": "https://raw.githubusercontent.com/opensim-org/opensim-models/master/Models/Gait2354_Simbody/gait2354_simbody.osim",
        "filename": "gait2354_simbody.osim",
        "expected_count": 54,
        "expected_points": {"PathPoint": 150, "ConditionalPathPoint": 12, "MovingPathPoint": 4},
        "variant": "default",
    },
    "gait2392_millard2012": {
        "url": "https://raw.githubusercontent.com/opensim-org/opensim-models/master/Models/Gait2392_Simbody/gait2392_millard2012muscle.osim",
        "filename": "gait2392_millard2012muscle.osim",
        "expected_count": 92,
        "expected_points": {"PathPoint": 288, "ConditionalPathPoint": 26, "MovingPathPoint": 8},
        "variant": "Millard2012EquilibriumMuscle",
    },
    "gait2392_thelen2003": {
        "url": "https://raw.githubusercontent.com/opensim-org/opensim-models/master/Models/Gait2392_Simbody/gait2392_thelen2003muscle.osim",
        "filename": "gait2392_thelen2003muscle.osim",
        "expected_count": 92,
        "expected_points": {"PathPoint": 288, "ConditionalPathPoint": 26, "MovingPathPoint": 8},
        "variant": "Thelen2003Muscle",
    },
}


def download_and_extract(key: str, spec: dict, directory: Path) -> dict:
    request = urllib.request.Request(spec["url"], headers={"User-Agent": "AutoMindAI-muscle-registry"})
    with urllib.request.urlopen(request, timeout=60) as response:
        payload = response.read()
    if len(payload) < 100_000:
        raise RuntimeError(f"{key}: source download unexpectedly small ({len(payload)} bytes)")
    path = directory / spec["filename"]
    path.write_bytes(payload)
    report = extract(path)
    if report["muscle_count"] != spec["expected_count"]:
        raise RuntimeError(f"{key}: expected {spec['expected_count']} muscles, got {report['muscle_count']}")
    if report["path_point_type_counts"] != spec["expected_points"]:
        raise RuntimeError(f"{key}: unexpected path-point counts {report['path_point_type_counts']}")
    if report["source"]["source_length_units"] != "meters":
        raise RuntimeError(f"{key}: source units are not meters")
    if report["target"]["coordinate_conversion"] != "NOT_PERFORMED" or report["target"]["runtime_deformation_enabled"]:
        raise RuntimeError(f"{key}: unsafe conversion/runtime state")
    return {
        "source_key": key,
        "model_family": "Gait2354" if key == "gait2354" else "Gait2392",
        "variant": spec["variant"],
        "url": spec["url"],
        "download_bytes": len(payload),
        "sha256": hashlib.sha256(payload).hexdigest(),
        "report": report,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        loaded = {key: download_and_extract(key, spec, Path(tmp)) for key, spec in SOURCES.items()}

    millard = {m["id"] for m in loaded["gait2392_millard2012"]["report"]["muscles"]}
    thelen = {m["id"] for m in loaded["gait2392_thelen2003"]["report"]["muscles"]}
    if millard != thelen:
        raise RuntimeError(
            "Gait2392 variants have different muscle-name sets: "
            f"Millard-only={sorted(millard-thelen)}, Thelen-only={sorted(thelen-millard)}"
        )
    gait2354 = {m["id"] for m in loaded["gait2354"]["report"]["muscles"]}
    gait2392 = millard
    overlap = gait2354 & gait2392

    registry = {}
    for key, source in loaded.items():
        report = source["report"]
        for muscle in report["muscles"]:
            entry = registry.setdefault(muscle["id"], {
                "source_name": muscle["id"],
                "anatomical_alias": None,
                "anatomical_region": "UNCLASSIFIED_REQUIRES_REVIEW",
                "mhr_bone_mapping": "UNMAPPED_REQUIRES_ANATOMICAL_REVIEW",
                "source_models": {},
            })
            family = source["model_family"]
            family_entry = entry["source_models"].setdefault(family, {
                "variants": {},
            })
            family_entry["variants"][source["variant"]] = {
                "source_key": key,
                "opensim_component_type": muscle["opensim_component_type"],
                "path_points": muscle["path_points"],
                "wrap_object_refs": muscle["wrap_object_refs"],
                "source_sha256": source["sha256"],
                "coordinate_status": "SOURCE_FRAME_UNTRANSFORMED",
            }

    source_summaries = {}
    for key, source in loaded.items():
        report = source["report"]
        source_summaries[key] = {
            "model_family": source["model_family"],
            "variant": source["variant"],
            "official_source_url": source["url"],
            "sha256": source["sha256"],
            "download_bytes": source["download_bytes"],
            "muscle_count": report["muscle_count"],
            "path_point_type_counts": report["path_point_type_counts"],
            "status": "PASS",
        }

    output = {
        "schema_version": 1,
        "status": "REFERENCE_REGISTRY_ONLY",
        "registry_key": "exact OpenSim component name; no inferred aliases",
        "source_models": source_summaries,
        "comparison": {
            "gait2354_unique_names": len(gait2354),
            "gait2392_unique_names": len(gait2392),
            "exact_name_overlap": len(overlap),
            "gait2354_only": sorted(gait2354 - gait2392),
            "gait2392_only": sorted(gait2392 - gait2354),
            "gait2392_millard_thelen_name_sets_identical": True,
            "unique_registry_entries": len(registry),
            "source_muscle_occurrences": sum(
                source["report"]["muscle_count"] for source in loaded.values()
            ),
            "duplicate_source_occurrences_collapsed_by_exact_name": sum(
                source["report"]["muscle_count"] for source in loaded.values()
            ) - len(registry),
        },
        "registry": [registry[name] for name in sorted(registry)],
        "safety": [
            "Gait2392 Millard2012 and Thelen2003 are parameterization variants of the same named muscle set; they are not added as separate anatomical muscles.",
            "Only exact source component names are used for deduplication; no anatomical synonyms or region labels are inferred.",
            "Path points remain in their original OpenSim parent frames and meters.",
            "No OpenSim dynamics, coordinate conversion, MHR bone mapping, surface projection, or runtime deformation is performed.",
            "MHR-126 skeleton, bind pose, mesh and native Skin Weights are not modified.",
            "Review exact source-model credits and license terms before redistribution.",
        ],
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(output, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(
        "PASS: registry entries={unique}; Gait2354={a}; Gait2392={b}; exact overlap={overlap}".format(
            unique=len(registry), a=len(gait2354), b=len(gait2392), overlap=len(overlap)
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
