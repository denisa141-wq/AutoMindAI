use bevy::prelude::*;

/// MHR v1 face expression coefficients map coefficient i to GLB morph
/// target shape_(45 + i). This is the mapping in
/// assets/mhr_face_expression_catalog_v1.json; the first 45 GLB targets are
/// identity shapes and are not controlled by the 72 expression coefficients.
pub const MHR_FACE_EXPRESSION_COUNT: usize = 72;
pub const MHR_FACE_EXPRESSION_TARGET_OFFSET: usize = 45;
pub const MHR_FACE_EXPRESSION_TARGET_END: usize =
    MHR_FACE_EXPRESSION_TARGET_OFFSET + MHR_FACE_EXPRESSION_COUNT;

/// The 72 signed Meta MHR face-expression coefficients, in catalog order.
/// Values are clamped to the source contract's [-1, 1] range before writing.
#[derive(Resource, Clone, Debug)]
pub struct MhrExpressionCoefficients(pub [f32; MHR_FACE_EXPRESSION_COUNT]);

impl Default for MhrExpressionCoefficients {
    fn default() -> Self {
        Self([0.0; MHR_FACE_EXPRESSION_COUNT])
    }
}

/// Apply all 72 source MHR coefficients to their matching generic GLB morph
/// targets. Returns the number of coefficients written. Missing targets are
/// left untouched and will be reported by the caller.
pub fn write_mhr_coefficients(
    coefficients: &[f32; MHR_FACE_EXPRESSION_COUNT],
    morph_weights: &mut [f32],
) -> usize {
    let mut written = 0;
    for (coefficient_index, value) in coefficients.iter().copied().enumerate() {
        let target_index = MHR_FACE_EXPRESSION_TARGET_OFFSET + coefficient_index;
        let Some(target_weight) = morph_weights.get_mut(target_index) else {
            continue;
        };
        *target_weight = if value.is_finite() {
            value.clamp(-1.0, 1.0)
        } else {
            0.0
        };
        written += 1;
    }
    written
}

/// Bevy system that applies the current MHR coefficient packet to loaded
/// morph-weight components. The packet can later be updated by the avatar
/// relay/face-tracking adapter without coupling that transport to Bevy types.
pub fn apply_mhr_expression_coefficients(
    expression: Res<MhrExpressionCoefficients>,
    mut morphs: Query<&mut MorphWeights>,
) {
    for mut weights in &mut morphs {
        let written = write_mhr_coefficients(&expression.0, weights.weights_mut());
        if written != MHR_FACE_EXPRESSION_COUNT {
            warn!(
                "MHR morph target contract mismatch: wrote {written}/{} expression channels",
                MHR_FACE_EXPRESSION_COUNT
            );
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn coefficient_index_maps_to_shape_45_plus_index() {
        for coefficient_index in 0..MHR_FACE_EXPRESSION_COUNT {
            let target_index = MHR_FACE_EXPRESSION_TARGET_OFFSET + coefficient_index;
            assert_eq!(target_index, 45 + coefficient_index);
            assert!(target_index < MHR_FACE_EXPRESSION_TARGET_END);
        }
        assert_eq!(MHR_FACE_EXPRESSION_TARGET_END, 117);
    }

    #[test]
    fn signed_weights_are_clamped_and_non_finite_values_are_neutral() {
        let mut coefficients = [0.0; MHR_FACE_EXPRESSION_COUNT];
        coefficients[0] = -1.5;
        coefficients[1] = 0.35;
        coefficients[2] = 1.5;
        coefficients[3] = f32::NAN;

        let mut weights = vec![0.0; 117];
        assert_eq!(write_mhr_coefficients(&coefficients, &mut weights), 72);
        assert_eq!(weights[45], -1.0);
        assert_eq!(weights[46], 0.35);
        assert_eq!(weights[47], 1.0);
        assert_eq!(weights[48], 0.0);
        assert_eq!(weights[69], 0.0);
    }

    #[test]
    fn short_morph_array_does_not_panic_or_write_out_of_bounds() {
        let mut coefficients = [0.5; MHR_FACE_EXPRESSION_COUNT];
        coefficients[24] = 0.75;
        let mut weights = vec![0.0; 69];
        assert_eq!(write_mhr_coefficients(&coefficients, &mut weights), 24);
        assert!(weights[..45].iter().all(|weight| *weight == 0.0));
        assert!(weights[45..].iter().all(|weight| *weight == 0.5));
    }
}
