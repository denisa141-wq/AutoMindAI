use bevy::asset::{AssetEvent, AssetPlugin};
use bevy::prelude::*;
use std::path::PathBuf;

use crate::mhr_expression::{MhrExpressionCoefficients, apply_mhr_expression_coefficients};

const LOW_DETAIL_AVATAR: &str = "avatar/mhr_mobile_lod6.glb";
const HIGH_DETAIL_AVATAR: &str = "avatar/mhr_mobile_lod3.glb";

// The checked-in GLB keeps the source MHR target order. This index is
// shape_69 in both mobile exports; its jaw-open mapping is documented in
// MhrAvatar3DView.java. It is intentionally a test driver, not lip-sync.
const MHR_JAW_OPEN_COEFFICIENT_INDEX: usize = 24;

#[derive(Resource)]
struct AvatarConfig {
    asset_path: &'static str,
}

#[derive(Component)]
struct AvatarRoot;

pub fn run() {
    let high_detail = std::env::args().any(|arg| arg == "--lod3");
    let asset_root = if cfg!(target_os = "android") {
        // Android's AssetManager exposes app/src/main/assets under the APK's assets root.
        PathBuf::from("assets")
    } else {
        PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../android/app/src/main/assets")
    };
    let asset_path = if high_detail {
        HIGH_DETAIL_AVATAR
    } else {
        LOW_DETAIL_AVATAR
    };

    info!("AutoMindAI Bevy MHR preview");
    info!("Avatar asset: {asset_path}");
    info!("Controls: hold SPACE to test jaw morph; LEFT/RIGHT to rotate.");

    App::new()
        .insert_resource(ClearColor(Color::srgb(0.035, 0.045, 0.065)))
        .init_resource::<MhrExpressionCoefficients>()
        .insert_resource(GlobalAmbientLight {
            color: Color::WHITE,
            brightness: 180.0,
            ..default()
        })
        .insert_resource(AvatarConfig { asset_path })
        // Reuse the exact GLB shipped by the Android app. This prevents
        // a second copy from drifting away from the canonical mobile asset.
        .add_plugins(DefaultPlugins.set(AssetPlugin {
            file_path: asset_root.to_string_lossy().into_owned(),
            ..default()
        }))
        .add_systems(Startup, setup_scene)
        .add_systems(
            Update,
            (
                animate_jaw_for_preview,
                apply_mhr_expression_coefficients,
                rotate_avatar,
                log_loaded_morph_targets,
            )
                .chain(),
        )
        .run();
}

fn setup_scene(mut commands: Commands, asset_server: Res<AssetServer>, config: Res<AvatarConfig>) {
    commands.spawn((
        Name::new("AutoMindAI MHR avatar"),
        AvatarRoot,
        Transform::default(),
        Visibility::default(),
        WorldAssetRoot(asset_server.load(GltfAssetLabel::Scene(0).from_asset(config.asset_path))),
    ));

    commands.spawn((
        Camera3d::default(),
        Transform::from_xyz(0.0, 0.95, 3.8).looking_at(Vec3::new(0.0, 0.86, 0.0), Vec3::Y),
    ));

    commands.spawn((
        DirectionalLight {
            illuminance: 12_000.0,
            shadow_maps_enabled: true,
            ..default()
        },
        Transform::from_rotation(Quat::from_euler(EulerRot::XYZ, -0.55, -0.35, 0.0)),
    ));
}

fn animate_jaw_for_preview(
    keys: Res<ButtonInput<KeyCode>>,
    time: Res<Time>,
    mut expression: ResMut<MhrExpressionCoefficients>,
) {
    // MHR coefficient 24 is jawDrop. The source catalog defines the
    // target mapping as shape_(45 + coefficient_index), i.e. shape_69.
    // SPACE drives only this one channel as a smoke-test input.
    let phase = time.elapsed_secs() * 12.0;
    expression.0[MHR_JAW_OPEN_COEFFICIENT_INDEX] = if keys.pressed(KeyCode::Space) {
        0.05 + 0.20 * phase.sin().abs()
    } else {
        0.0
    };
}

fn rotate_avatar(
    keys: Res<ButtonInput<KeyCode>>,
    time: Res<Time>,
    mut roots: Query<&mut Transform, With<AvatarRoot>>,
) {
    let direction = match (
        keys.pressed(KeyCode::ArrowLeft),
        keys.pressed(KeyCode::ArrowRight),
    ) {
        (true, false) => -1.0,
        (false, true) => 1.0,
        _ => 0.0,
    };

    if direction == 0.0 {
        return;
    }

    for mut transform in &mut roots {
        transform.rotate_y(direction * time.delta_secs() * 1.2);
    }
}

fn log_loaded_morph_targets(
    mut events: MessageReader<AssetEvent<Mesh>>,
    meshes: Res<Assets<Mesh>>,
    asset_server: Res<AssetServer>,
) {
    for event in events.read() {
        let AssetEvent::Added { id } = event else {
            continue;
        };
        let Some(mesh) = meshes.get(*id) else {
            continue;
        };
        let Some(names) = mesh.morph_target_names() else {
            continue;
        };

        if let Some(path) = asset_server.get_path(*id) {
            info!(
                "Loaded MHR mesh {path:?}: {} morph targets; jaw coefficient {} -> morph target {} = {:?}",
                names.len(),
                MHR_JAW_OPEN_COEFFICIENT_INDEX,
                45 + MHR_JAW_OPEN_COEFFICIENT_INDEX,
                names.get(45 + MHR_JAW_OPEN_COEFFICIENT_INDEX),
            );
        }
    }
}
