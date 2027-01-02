package com.automindai.avatar

/** Hardware admission gate for the production-quality mobile MHR avatar. */
object MhrAvatarModelPolicy {
    const val LOD3_ASSET = "avatar/mhr_mobile_lod3.glb"

    /**
     * LOD3 is the lowest exported tier that preserves the sculpted facial
     * contours and attached eye assemblies. The bundled LOD6 is a body-only
     * geometry preview, so it must never be presented as a complete 3D face.
     * Constrained devices use the 2D portrait until a complete lower-cost rig
     * is produced and visually validated.
     */
    fun selectAsset(
        totalRamMb: Long,
        availableRamMb: Long,
        logicalCpuCores: Int,
        batterySaverEnabled: Boolean,
        thermalConstrained: Boolean
    ): String? = if (
        totalRamMb >= 7_168L &&
        availableRamMb >= 3_072L &&
        logicalCpuCores >= 8 &&
        !batterySaverEnabled &&
        !thermalConstrained
    ) LOD3_ASSET else null
}
