package com.automindai.avatar

/** Device-side LOD gate for the bundled MHR GLB avatar. */
object MhrAvatarModelPolicy {
    const val LOD3_ASSET = "avatar/mhr_mobile_lod3.glb"
    const val LOD6_ASSET = "avatar/mhr_mobile_lod6.glb"

    /**
     * LOD3 is intentionally admitted on an 8 GB-class phone even if Android
     * reports a little under 8 GiB (for example 7,648 MiB). LOD6 is the safe
     * fallback for constrained RAM, CPU, power saver or thermal conditions.
     */
    fun selectAsset(
        totalRamMb: Long,
        availableRamMb: Long,
        logicalCpuCores: Int,
        batterySaverEnabled: Boolean,
        thermalConstrained: Boolean
    ): String = if (
        totalRamMb >= 7_168L &&
        availableRamMb >= 3_072L &&
        logicalCpuCores >= 8 &&
        !batterySaverEnabled &&
        !thermalConstrained
    ) LOD3_ASSET else LOD6_ASSET
}
