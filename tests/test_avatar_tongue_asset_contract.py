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


def test_generator_preserves_blue_eyes_and_silver_hair_palette():
    source = (Path(__file__).resolve().parents[1] / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
    assert 'Silver-white hair' in source
    assert 'Blue iris with limbal ring' in source
    assert 'Iris blue albedo' in source
    assert 'base = np.array([0.62, 0.68, 0.78])' in source


def test_rig_manifest_requires_current_semantic_channels():
    import json
    root = Path(__file__).resolve().parents[1]
    manifest = json.loads((root / "assets/avatar_rig_manifest.json").read_text(encoding="utf-8"))
    assert manifest["schema_version"] == 2
    assert {"tongueOut", "tongueUp", "tongueDown", "tongueCurl"} <= set(manifest["required_morph_targets"])
    assert "Jaw" in manifest["required_joints"]
    assert {"pupilDilate", "gazeYaw", "gazePitch"} <= set(manifest["eye_controls"])
