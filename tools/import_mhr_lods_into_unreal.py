"""Run inside the UE 5.6-5.9 Editor Python environment.

Imports native MHR LOD0 once, then adds LOD1-6 to the same SkeletalMesh.
This script does not rebuild or retarget the native 126-bone rig. Source FBXs and source skin weights are not modified.
"""
import json
import os
import unreal
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
MHR_DIR = (
    REPO_ROOT / "Unreal" / "AutoMindAICompanion"
    / "Content" / "Characters" / "MHR"
)
# Official source FBXs are stored in Git LFS under SourceFBX/ (not directly
# in the MHR content directory). Keep this path aligned with the repository layout.
FBX_DIR = MHR_DIR / "SourceFBX"
MANIFEST_PATH = REPO_ROOT / "assets" / "avatar_rig_manifest.json"
DEST = "/Game/AutoMindAI/Characters/MHR"
BASE_NAME = "SK_MHR_Body"
EXPECTED_LOD_COUNT = 7
EXPECTED_MORPH_TARGET_COUNT = 117
EXPECTED_MORPH_TARGET_NAMES = [f"shape_{index}" for index in range(117)]
EXPECTED_MHR_FACE_EXPRESSION_SHAPES = [f"shape_{index}" for index in range(45, 117)]


def require_file(path):
    if not path.is_file():
        raise RuntimeError(
            "Missing MHR source file: " + str(path)
            + ". Expected the seven Git-LFS FBXs under "
            "Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/. "
            "See Unreal/AutoMindAICompanion/Content/Characters/MHR/README.md."
        )


def get_expected_bones():
    if not MANIFEST_PATH.is_file():
        raise RuntimeError("Canonical rig manifest is missing: " + str(MANIFEST_PATH))
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    names = manifest.get("required_joints", [])
    if len(names) != 126 or len(set(names)) != 126:
        raise RuntimeError(
            "The canonical manifest must contain exactly 126 unique required_joints."
        )
    return set(names)


def validate_skeletal_mesh(mesh, expected_bones, stage):
    if not mesh or not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(stage + ": target is not a valid SkeletalMesh.")

    skeleton = mesh.get_editor_property("skeleton")
    if not skeleton:
        raise RuntimeError(stage + ": SkeletalMesh has no Skeleton asset.")

    reference_pose = skeleton.get_reference_pose()
    actual_bones = {str(name) for name in reference_pose.get_bone_names()}
    if len(actual_bones) != 126 or actual_bones != expected_bones:
        missing = sorted(expected_bones - actual_bones)
        unexpected = sorted(actual_bones - expected_bones)
        raise RuntimeError(
            stage + ": canonical MHR skeleton mismatch; "
            + f"actual_count={len(actual_bones)}, "
            + f"missing={missing[:12]}, unexpected={unexpected[:12]}"
        )

    morph_targets = mesh.get_editor_property("morph_targets")
    morph_count = len(morph_targets)
    if morph_count != EXPECTED_MORPH_TARGET_COUNT:
        raise RuntimeError(
            stage + ": expected "
            + f"{EXPECTED_MORPH_TARGET_COUNT} imported morph targets, got {morph_count}."
        )
    morph_names = [str(morph.get_name()) for morph in morph_targets]
    morph_name_set = set(morph_names)
    expected_morph_name_set = set(EXPECTED_MORPH_TARGET_NAMES)
    if len(morph_name_set) != EXPECTED_MORPH_TARGET_COUNT or morph_name_set != expected_morph_name_set:
        missing = sorted(expected_morph_name_set - morph_name_set)
        unexpected = sorted(morph_name_set - expected_morph_name_set)
        raise RuntimeError(
            stage + ": MHR morph target names do not match the official 0..116 catalog; "
            + f"missing={missing[:12]}, unexpected={unexpected[:12]}"
        )
    return morph_count


for lod_index in range(EXPECTED_LOD_COUNT):
    require_file(FBX_DIR / f"lod{lod_index}.fbx")

expected_bones = get_expected_bones()
asset_path = DEST + "/" + BASE_NAME

if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
    skeletal_mesh = unreal.load_asset(asset_path)
    validate_skeletal_mesh(
        skeletal_mesh, expected_bones, "Existing destination preflight"
    )
    unreal.log("Validated existing destination as canonical MHR-126 with 117 morph targets.")
else:
    task = unreal.AssetImportTask()
    task.filename = str(FBX_DIR / "lod0.fbx")
    task.destination_path = DEST
    task.destination_name = BASE_NAME
    task.automated = True
    task.replace_existing = False
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = True
    options.import_materials = False
    options.import_textures = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    options.import_animations = False
    options.create_physics_asset = False
    options.skeletal_mesh_import_data.import_morph_targets = True
    task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    skeletal_mesh = unreal.load_asset(asset_path)
    validate_skeletal_mesh(skeletal_mesh, expected_bones, "LOD0 import")

# UE 5.6-5.9 API signature is import_lod(base_mesh, lod_index, source_filename).
# It returns the imported LOD index, or INDEX_NONE (-1) on failure.
for lod_index in range(1, EXPECTED_LOD_COUNT):
    source = str(FBX_DIR / f"lod{lod_index}.fbx")
    imported_index = unreal.SkeletalMeshEditorSubsystem.import_lod(
        skeletal_mesh, lod_index, source
    )
    if imported_index != lod_index:
        raise RuntimeError(
            f"UE failed to import LOD{lod_index}; API returned {imported_index}."
        )
    unreal.log(f"Imported MHR LOD{lod_index} into {asset_path}")

lod_count = unreal.SkeletalMeshEditorSubsystem.get_lod_count(skeletal_mesh)
if lod_count != EXPECTED_LOD_COUNT:
    raise RuntimeError(
        f"Expected {EXPECTED_LOD_COUNT} LODs on one SkeletalMesh, got {lod_count}."
    )

vertices_per_lod = {}
for lod_index in range(EXPECTED_LOD_COUNT):
    vertex_count = unreal.SkeletalMeshEditorSubsystem.get_num_verts(
        skeletal_mesh, lod_index
    )
    if vertex_count <= 0:
        raise RuntimeError(f"LOD{lod_index} has no imported vertices.")
    vertices_per_lod[str(lod_index)] = vertex_count

morph_count = validate_skeletal_mesh(
    skeletal_mesh, expected_bones, "Final post-import validation"
)
if not unreal.EditorAssetLibrary.save_loaded_asset(skeletal_mesh):
    raise RuntimeError("Unreal Editor failed to save the imported MHR SkeletalMesh.")

report_version = os.environ.get("AUTOMINDAI_MHR_REPORT_VERSION", "5.6").strip()
version_parts = report_version.split(".")
if (
    len(version_parts) != 2
    or version_parts[0] != "5"
    or not version_parts[1].isdigit()
    or int(version_parts[1]) > 9
):
    raise RuntimeError(
        "AUTOMINDAI_MHR_REPORT_VERSION must be a supported UE 5.0-5.9 version."
    )
report_minor = int(version_parts[1])

report = {
    "status": "PASS",
    "engine_version": report_version,
    "asset": asset_path,
    "bone_count": len(expected_bones),
    "lod_count": lod_count,
    "vertices_per_lod": vertices_per_lod,
    "morph_target_count": morph_count,
    "mhr_face_expression_shape_keys": EXPECTED_MHR_FACE_EXPRESSION_SHAPES,
    "mhr_face_expression_coefficient_count": len(EXPECTED_MHR_FACE_EXPRESSION_SHAPES),
    "source_assets_modified": False,
    "legacy_skin_weights_transferred": False,
    "notes": [
        f"UE {report_version} Editor import API executed for all seven native MHR LODs.",
        "Review bind pose, Skin Weights, Physics Asset, IK, retargeting and visual deformation in the Editor.",
        "This automated import report does not replace visual deformation acceptance."
    ],
}
report_path = MHR_DIR / f"ue5{report_minor}_mhr_import_report.json"
report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
unreal.log(f"UE {report_version} MHR import validation passed: " + str(report_path))
