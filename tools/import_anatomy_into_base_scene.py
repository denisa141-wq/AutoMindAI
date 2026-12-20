"""Non-destructive Visible Human STL import into the existing MHR-126 Blender scene."""
import bpy
from pathlib import Path
from collections import Counter

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = next((p for p in (SCRIPT_DIR, SCRIPT_DIR.parent) if (p / "source_stl").is_dir()), SCRIPT_DIR)
ASSET_ROOT = ROOT / "source_stl"
COLLECTIONS = {
    "Bone": "ANATOMY_REFERENCE_BONES_UNREGISTERED",
    "Muscle": "ANATOMY_MUSCLES_UNREGISTERED",
    "Cartilage": "ANATOMY_CARTILAGE_UNREGISTERED",
    "Ligament": "ANATOMY_LIGAMENTS_UNREGISTERED",
}
ALIASES = {
    "Muscle_QuadratisFemoris": "Muscle_QuadratusFemoris",
    "Muscle_Semitendonosus": "Muscle_Semitendinosus",
    "Muscle_BicepsFemorisLongHead": "Muscle_BicepsFemorisLong",
    "Muscle_BicepsFemorisShortHead": "Muscle_BicepsFemorisShort",
}

def get_collection(name):
    col = bpy.data.collections.get(name)
    if col is None:
        col = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(col)
    return col

def import_stl(path):
    bpy.ops.object.select_all(action="DESELECT")
    if hasattr(bpy.ops.wm, "stl_import"):
        result = bpy.ops.wm.stl_import(filepath=str(path))
    elif hasattr(bpy.ops.import_mesh, "stl"):
        result = bpy.ops.import_mesh.stl(filepath=str(path))
    else:
        raise RuntimeError("No supported STL importer in this Blender build")
    if "FINISHED" not in result:
        raise RuntimeError(f"STL import failed: {path.name}: {result}")
    objects = list(bpy.context.selected_objects)
    if not objects:
        raise RuntimeError(f"STL importer created no objects: {path}")
    return objects

arm = bpy.data.objects.get("body_world")
if arm is None or arm.type != "ARMATURE" or len(arm.data.bones) != 126:
    actual = len(arm.data.bones) if arm and arm.type == "ARMATURE" else "missing"
    raise RuntimeError(f"Expected existing body_world MHR-126 (126 bones); found {actual}")

source_files = []
for side in ("Left", "Right"):
    folder = ASSET_ROOT / side
    if not folder.is_dir():
        raise FileNotFoundError(f"Missing source folder: {folder}; scene unchanged")
    source_files.extend((side, p) for p in sorted(folder.glob("*.stl")))
if len(source_files) != 128:
    raise RuntimeError(f"Expected 128 STL files, found {len(source_files)}")

expected = {"Bone": 28, "Muscle": 76, "Cartilage": 16, "Ligament": 8}
source_counts = Counter(category for _, path in source_files
                        for category in COLLECTIONS if f"_{category}_" in path.stem)
if dict(source_counts) != expected:
    raise RuntimeError(f"Source category counts mismatch: {dict(source_counts)}")

existing = {(obj.get("anatomical_side"), obj.get("source_file"))
            for obj in bpy.data.objects if obj.get("anatomical_side") and obj.get("source_file")}
created = []
counts = Counter()
skipped = 0
try:
    for side, path in source_files:
        category = next((c for c in COLLECTIONS if f"_{c}_" in path.stem), None)
        if category is None:
            raise RuntimeError(f"Unclassified STL: {path.name}")
        source_key = (side, str(path.relative_to(ROOT)))
        if source_key in existing:
            skipped += 1
            continue
        col = get_collection(f"{COLLECTIONS[category]}_{side.upper()}")
        imported = import_stl(path)
        created.extend(imported)
        for obj in imported:
            prefix = f"VHF_{side}_"
            source_name = path.stem[len(prefix):] if path.stem.startswith(prefix) else path.stem
            canonical = ALIASES.get(source_name, source_name)
            obj.name = canonical
            if obj.type == "MESH":
                obj.data.name = canonical + "_Mesh"
            for old_col in list(obj.users_collection):
                old_col.objects.unlink(obj)
            col.objects.link(obj)
            obj["source_file"] = str(path.relative_to(ROOT))
            obj["source_object_name"] = path.stem
            obj["anatomical_side"] = side
            obj["registration_status"] = "UNREGISTERED_SOURCE_COORDINATES_PRESERVED"
            obj["rig_binding_status"] = "NOT_BOUND_TO_MHR126"
            if canonical != source_name:
                obj["canonical_name_normalized"] = True
            counts[(side, category)] += 1
except Exception:
    for obj in reversed(created):
        if obj.name in bpy.data.objects:
            bpy.data.objects.remove(obj, do_unlink=True)
    raise

HEAD_ANATOMY = {
    "FACE_LIPS_UPPER": ["upperLip", "lipUpper", "c_lip_upper", "c_mouthUpper", "c_mouth"],
    "FACE_LIPS_LOWER": ["lowerLip", "lipLower", "c_lip_lower", "c_jaw", "c_mouth"],
    "FACE_TONGUE": ["tongue", "c_tongue", "tongue_01", "c_jaw"],
    "FACE_EYE_LEFT": ["FACIAL_L_Eye", "eye_l", "c_eye_l"],
    "FACE_EYE_RIGHT": ["FACIAL_R_Eye", "eye_r", "c_eye_r"],
    "FACE_BROW_LEFT": ["brow_inner_l", "brow_l", "c_brow_l", "FACIAL_L_Brow"],
    "FACE_BROW_RIGHT": ["brow_inner_r", "brow_r", "c_brow_r", "FACIAL_R_Brow"],
    "FACE_NOSE": ["nose", "nose_01", "c_nose", "FACIAL_C_Nose"],
    "LARYNX_FRAME": ["larynx", "hyoid", "c_neck", "neck_01"],
    "LARYNX_THYROID_CARTILAGE": ["larynx", "hyoid", "c_neck", "neck_01"],
    "LARYNX_CRICOID_CARTILAGE": ["larynx", "hyoid", "c_neck", "neck_01"],
    "LARYNX_VOCAL_FOLDS": ["larynx", "c_neck", "neck_01"],
    "LARYNX_MUSCLES_INTRINSIC": ["larynx", "hyoid", "c_neck", "neck_01"],
    "LARYNX_MUSCLES_EXTRINSIC": ["hyoid", "c_neck", "neck_01"],
}
anchor_col = get_collection("ANATOMY_HEAD_FACE_LARYNX_ANCHORS")
for name, candidates in HEAD_ANATOMY.items():
    marker = bpy.data.objects.get(name)
    if marker is None:
        marker = bpy.data.objects.new(name, None)
    if marker not in anchor_col.objects[:]:
        anchor_col.objects.link(marker)
    marker.empty_display_type = "SPHERE"
    marker.empty_display_size = 0.012
    marker["anatomy_region"] = "head_face_oral_larynx"
    marker["geometry_status"] = "ATTACHMENT_ANCHOR_ONLY_SOURCE_MESH_NOT_PRESENT"
    marker["anatomical_structure"] = name
    target = next((bone for bone in candidates if bone in arm.data.bones), None)
    if target:
        marker.parent = arm
        marker.parent_type = "BONE"
        marker.parent_bone = target
        marker["target_bone"] = target
        marker["attachment_status"] = "PARENTED_TO_EXISTING_MHR_BONE"
    else:
        marker["target_bone"] = "UNRESOLVED"
        marker["attachment_status"] = "ANCHOR_CREATED_NO_MATCHING_BONE_FOUND"

scene = bpy.context.scene
scene["automindai_skeleton_base"] = "Existing MHR-126 + skull/mandible preserved"
scene["anatomy_import"] = "Visible Human STL references imported as unregistered separate meshes"
scene["registration_policy"] = "No coordinate transforms, welding, remeshing, parenting, or skinning without verified landmarks"
scene["anatomy_import_counts"] = str({f"{s}_{c}": n for (s, c), n in sorted(counts.items())})
print("MHR-126 validated; imported STL references:", dict(counts))
print("Skipped existing sources:", skipped)
print("All imported anatomy remains UNREGISTERED and NOT SKINNED.")
