"""Run inside the UE 5.6 Editor Python environment.

Imports LOD0 once, then adds LOD1-6 to the same SkeletalMesh asset.
The source FBXs are not modified and the rig is not rebuilt.
"""
import unreal
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
FBX_DIR = (
    REPO_ROOT / "Unreal" / "AutoMindAICompanion"
    / "Content" / "Characters" / "MHR"
)
DEST = "/Game/AutoMindAI/Characters/MHR"
BASE_NAME = "SK_MHR_Body"


def require_file(path):
    if not path.is_file():
        raise RuntimeError(
            "Missing MHR source file: " + str(path)
            + ". See Unreal/AutoMindAICompanion/Content/Characters/MHR/README.md."
        )


for lod_index in range(7):
    require_file(FBX_DIR / f"lod{lod_index}.fbx")

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
base_path = DEST + "/" + BASE_NAME
if unreal.EditorAssetLibrary.does_asset_exist(base_path):
    skeletal_mesh = unreal.load_asset(base_path)
    if not isinstance(skeletal_mesh, unreal.SkeletalMesh):
        raise RuntimeError("Destination exists but is not a SkeletalMesh: " + base_path)
    unreal.log_warning(
        "Existing SkeletalMesh will be used. Confirm it is the intended MHR LOD0 "
        "before adding LODs."
    )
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
    task.options = options
    asset_tools.import_asset_tasks([task])
    skeletal_mesh = unreal.load_asset(base_path)
    if not skeletal_mesh:
        raise RuntimeError("LOD0 import failed: " + base_path)

lod_subsystem = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
if not lod_subsystem:
    raise RuntimeError("SkeletalMeshEditorSubsystem is unavailable in this UE build.")

for lod_index in range(1, 7):
    source = str(FBX_DIR / f"lod{lod_index}.fbx")
    try:
        imported = lod_subsystem.import_lod(skeletal_mesh, lod_index, source, True)
    except TypeError as error:
        raise RuntimeError(
            "UE 5.6 import_lod Python signature differs from this script. "
            "No success is assumed; inspect the installed API. " + str(error)
        ) from error
    if imported is False:
        raise RuntimeError(
            f"Failed to import LOD{lod_index} into the shared SkeletalMesh."
        )
    unreal.log(f"Imported MHR LOD{lod_index} into {base_path}")

unreal.EditorAssetLibrary.save_loaded_asset(skeletal_mesh)
unreal.log(
    "LOD import calls completed. Verify Skeleton Tree, 7 LODs, morph targets, "
    "reference pose and deformation previews before production use."
)
