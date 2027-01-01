use serde_json::Value;
use std::fs;
use std::path::PathBuf;

fn repo_root() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..")
}

fn read_glb_json(relative_path: &str) -> Value {
    let path = repo_root().join(relative_path);
    let bytes = fs::read(&path).unwrap_or_else(|error| {
        panic!("cannot read {}: {error}", path.display());
    });

    assert!(bytes.len() >= 20, "GLB is shorter than its header");
    assert_eq!(&bytes[0..4], b"glTF", "unexpected GLB magic");
    assert_eq!(u32::from_le_bytes(bytes[4..8].try_into().unwrap()), 2);
    assert_eq!(
        u32::from_le_bytes(bytes[8..12].try_into().unwrap()) as usize,
        bytes.len(),
        "GLB header length does not match the file length"
    );

    let json_len = u32::from_le_bytes(bytes[12..16].try_into().unwrap()) as usize;
    assert_eq!(&bytes[16..20], b"JSON", "first GLB chunk is not JSON");
    serde_json::from_slice(&bytes[20..20 + json_len]).expect("invalid GLB JSON chunk")
}

fn assert_mhr_contract(relative_path: &str) {
    let gltf = read_glb_json(relative_path);

    let joints = gltf["skins"][0]["joints"]
        .as_array()
        .expect("MHR skin joints missing");
    assert_eq!(joints.len(), 126, "MHR rig bone count changed");

    // LOD3 inserts a separate eye-assembly mesh before the MHR body mesh.
    // Locate the body by its native 117 morph targets rather than assuming
    // that the body is always meshes[0].
    let meshes = gltf["meshes"].as_array().expect("MHR meshes missing");
    let body_meshes: Vec<_> = meshes
        .iter()
        .filter(|mesh| {
            let target_count = mesh["primitives"][0]["targets"].as_array().map(Vec::len);
            let target_name_count = mesh["extras"]["targetNames"].as_array().map(Vec::len);
            target_count == Some(117) && target_name_count == Some(117)
        })
        .collect();
    assert_eq!(
        body_meshes.len(),
        1,
        "expected one MHR body mesh with 117 morph targets"
    );
    let body_mesh = body_meshes[0];
    let primitive = &body_mesh["primitives"][0];
    let targets = primitive["targets"]
        .as_array()
        .expect("MHR morph targets missing");
    assert_eq!(targets.len(), 117, "MHR morph target count changed");

    let attributes = primitive["attributes"]
        .as_object()
        .expect("MHR primitive attributes missing");
    for required in ["POSITION", "NORMAL", "JOINTS_0", "WEIGHTS_0"] {
        assert!(
            attributes.contains_key(required),
            "MHR primitive lost required skinning attribute {required}"
        );
    }

    let material_index = primitive["material"]
        .as_u64()
        .expect("MHR material index missing") as usize;
    let material = &gltf["materials"][material_index];
    assert_eq!(
        material["name"].as_str(),
        Some("AutoMindAI_MHR_Preview_NeutralSkin")
    );
    assert_eq!(
        material["pbrMetallicRoughness"]["metallicFactor"].as_f64(),
        Some(0.0)
    );

    let names = body_mesh["extras"]["targetNames"]
        .as_array()
        .expect("MHR morph target names missing");
    assert_eq!(names.len(), 117);
    for coefficient_index in 0..72 {
        let target_index = 45 + coefficient_index;
        assert_eq!(
            names[target_index].as_str().unwrap(),
            format!("shape_{target_index}"),
            "MHR coefficient {coefficient_index} no longer maps to shape_{target_index}"
        );
    }
    assert_eq!(names[69].as_str(), Some("shape_69"));

    // The audited mobile GLBs deliberately contain the rig and morph targets,
    // but no authored skeletal/facial animation clips.
    assert_eq!(
        gltf["animations"].as_array().map(Vec::len).unwrap_or(0),
        0,
        "unexpected animation clips: re-audit before changing runtime behavior"
    );
}

#[test]
fn official_mhr_catalog_matches_the_glb_target_order() {
    let path = repo_root().join("assets/mhr_face_expression_catalog_v1.json");
    let catalog: Value = serde_json::from_slice(
        &fs::read(&path).unwrap_or_else(|error| panic!("cannot read {}: {error}", path.display())),
    )
    .expect("invalid MHR face expression catalog");

    assert_eq!(catalog["coefficient_count"].as_u64(), Some(72));
    assert_eq!(catalog["coefficient_range"], serde_json::json!([-1, 1]));
    let channels = catalog["channels"]
        .as_array()
        .expect("MHR catalog channels missing");
    assert_eq!(channels.len(), 72);

    for (index, channel) in channels.iter().enumerate() {
        let target_index = 45 + index;
        assert_eq!(channel["coefficient_index"].as_u64(), Some(index as u64));
        assert_eq!(
            channel["shape_key_index"].as_u64(),
            Some(target_index as u64)
        );
        assert_eq!(
            channel["shape_key"].as_str(),
            Some(format!("shape_{target_index}").as_str())
        );
        assert!(
            channel["semantic_name"]
                .as_str()
                .is_some_and(|name| !name.is_empty()),
            "missing semantic MHR channel name at index {index}"
        );
    }
}

#[test]
fn low_detail_avatar_preserves_mhr_rig_and_morphs() {
    assert_mhr_contract("android/app/src/main/assets/avatar/mhr_mobile_lod6.glb");
}

#[test]
fn high_detail_avatar_preserves_mhr_rig_and_morphs() {
    assert_mhr_contract("android/app/src/main/assets/avatar/mhr_mobile_lod3.glb");
}
