//! Reusable AutoMindAI avatar primitives and Bevy MHR preview runner.
pub mod mhr_expression;
pub mod preview_app;

// Bevy's GameActivity entry point is compiled only for Android. It is isolated
// in this cdylib; the existing AutoMindAI Kotlin MainActivity remains intact.
#[cfg(target_os = "android")]
#[bevy::prelude::bevy_main]
pub fn main() {
    preview_app::run();
}

pub use mhr_expression::{
    MHR_FACE_EXPRESSION_COUNT, MHR_FACE_EXPRESSION_TARGET_END, MHR_FACE_EXPRESSION_TARGET_OFFSET,
    MhrExpressionCoefficients, apply_mhr_expression_coefficients, write_mhr_coefficients,
};
