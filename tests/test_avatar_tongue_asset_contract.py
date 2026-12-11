from pathlib import Path


def test_generator_exports_skinned_tongue_with_articulation_channels():
    source = (Path(__file__).resolve().parents[1] / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    assert 'tongue = uv_sphere("Tongue_Morphs"' in source
    assert 'skin_to(tongue, "Jaw")' in source
    for channel in ("tongueOut", "tongueUp", "tongueDown", "tongueCurl", "tongueLeft", "tongueRight"):
        assert f'"{channel}"' in source
    assert 'bone("Jaw"' in source
    assert 'jaw = uv_sphere("Jaw_Morphs"' in source
    assert 'mouth = uv_sphere("MouthInterior"' in source
    assert "export_morph=True" in source
    assert "image.update()" in source
    assert "def _write_png_from_array(" in source
    assert "filepath.write_bytes(png)" in source
    assert '_png_chunk(b"IDAT", zlib.compress(raw, level=9))' in source
    assert "b" + '"\\x89PNG' in source
    assert "bpy.data.images.load" in source
    assert 'name="pupilDilate"' in source
    assert "obj.visible_shadow = False" in source
    assert '("cheekPuff" + ("Left" if side == "L" else "Right")' in source


def test_generator_exports_separate_dental_arches_and_gums():
    source = (Path(__file__).resolve().parents[1] / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    for marker in ('"Teeth_Upper"', '"Teeth_Lower"', '"Gum_Upper"', '"Gum_Lower"'):
        assert marker in source
    assert 'skin_to(lower_teeth, "Jaw")' in source
    assert 'skin_to(lower_gum, "Jaw")' in source


def test_generator_uses_canonical_silver_palette_and_surface_fitted_brows():
    root = Path(__file__).resolve().parents[1]
    source = (root / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    qml = (root / "qml/Avatar3D.qml").read_text(encoding="utf-8")
    import json
    profile = json.loads((root / "assets/avatar_identity_profile.json").read_text(encoding="utf-8"))
    assert 'Natural silver hair #C2C7CF' in source
    assert 'Grey-blue iris #8FAFC4' in source
    assert 'Iris grey-blue albedo' in source
    assert 'base = np.array([0.76, 0.79, 0.84])' in source
    assert 'Cool ash-taupe eyebrows #777985' in source
    assert 'def create_eyebrow_groom(side, center_x, count=360):' in source
    assert 'closest_point_on_mesh' in source
    assert 'f"AM_{side}_Eyebrow_Groom"' in source
    assert 'readonly property color hairColor: "#C2C7CF"' in qml
    assert 'readonly property color irisColor: "#8FAFC4"' in qml
    assert 'readonly property color eyebrowColor: "#777985"' in qml
    assert profile["shared_identity"]["hair"]["hex_srgb"] == "#C2C7CF"
    assert profile["shared_identity"]["eyes"]["color_hex_srgb"] == "#8FAFC4"
    assert profile["shared_identity"]["eyebrows"]["color_hex_srgb"] == "#777985"



def test_generator_uses_sculpted_head_and_layered_strand_hair():
    root = Path(__file__).resolve().parents[1]
    source = (root / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    assert "narrower temples and jaw, gently fuller cheekbones" in source
    assert 'cap = uv_sphere("HairCap", (0, 0.055, 2.30), (0.455, 0.390, 0.340), HAIR)' in source
    assert 'uv_sphere("FrontFringe", (0, -0.365, 2.275), (0.205, 0.070, 0.055), HAIR)' in source
    assert 'capsule("FrontLock02", (-0.025, -0.414, 2.245), (0.025, -0.414, 2.115), 0.026, HAIR)' in source
    assert "for i in range(36):" in source
    assert "for i in range(30):" in source
    assert "for i in range(42):" in source


def test_generator_sculpts_facial_landmarks_and_reduces_protruding_eye_geometry():
    source = (Path(__file__).resolve().parents[1] / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    assert 'Subsurface Weight"].default_value = 0.12' in source
    assert 'bump.inputs["Strength"].default_value = 0.035' in source
    assert 'EyeWhite." + side, (x, -0.340, 2.035)' in source
    assert 'BrownIris." + side, (x, -0.385, 2.035)' in source
    assert 'Gloss_Cornea." + side, (x, -0.382, 2.035)' in source
    assert "width_factor = 0.72 + 0.28" in source
    assert "Shape the tip into a soft triangular/alar transition" in source
    assert "Subtle cupid's-bow peaks and tapered mouth corners" in source
    assert "The lower vermilion is fuller at its center" in source



def test_generator_avoids_floating_brow_capsules_and_oversized_face_primitives():
    source = (Path(__file__).resolve().parents[1] / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    assert 'Eyebrows are supplied by the projected strand groom below' in source
    assert 'brow = capsule("Brow."' not in source
    assert '(0.055, 0.006, 0.034)' in source
    assert '(0.088, 0.014, 0.036)' in source
    assert 'open_mouth.data[index].co.z -= 0.024' in source
    assert 'open_mouth.data[index].co.z += 0.018' in source
    assert '(0.098, 0.018, 0.019)' in source
    assert '(0.092, 0.018, 0.020)' in source



def test_lower_dental_arch_retracts_during_tongue_protrusion():
    source = (Path(__file__).resolve().parents[1] / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    assert 'lower_teeth_tongue_out = lower_teeth.shape_key_add(name="tongueOut")' in source
    assert 'vertex.co += Vector((0.0, 0.032, -0.014))' in source
    assert "retract the lower dental arch slightly behind it" in source


def test_rig_manifest_requires_current_semantic_channels():
    import json
    root = Path(__file__).resolve().parents[1]
    manifest = json.loads((root / "assets/avatar_rig_manifest.json").read_text(encoding="utf-8"))
    assert manifest["schema_version"] == 3
    assert {"tongueOut", "tongueUp", "tongueDown", "tongueCurl"} <= set(manifest["required_morph_targets"])
    assert "Jaw" in manifest["required_joints"]
    assert {"pupilDilate", "gazeYaw", "gazePitch"} <= set(manifest["eye_controls"])
