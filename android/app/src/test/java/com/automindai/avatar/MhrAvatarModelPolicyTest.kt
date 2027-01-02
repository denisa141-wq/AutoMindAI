package com.automindai.avatar

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class MhrAvatarModelPolicyTest {
    @Test
    fun eightGbClassPhoneUsesCompleteHigherDetailLod3() {
        assertEquals(
            MhrAvatarModelPolicy.LOD3_ASSET,
            MhrAvatarModelPolicy.selectAsset(
                totalRamMb = 7_648,
                availableRamMb = 3_266,
                logicalCpuCores = 8,
                batterySaverEnabled = false,
                thermalConstrained = false
            )
        )
    }

    @Test
    fun constrainedMemoryOrCpuUsesTheCompleteTwoDimensionalFallback() {
        assertNull(MhrAvatarModelPolicy.selectAsset(4_096, 1_800, 6, false, false))
        assertNull(MhrAvatarModelPolicy.selectAsset(7_168, 3_072, 4, false, false))
        assertNull(MhrAvatarModelPolicy.selectAsset(7_167, 3_072, 8, false, false))
        assertNull(MhrAvatarModelPolicy.selectAsset(7_168, 3_071, 8, false, false))
    }

    @Test
    fun batterySaverAndThermalPressureForceTheTwoDimensionalFallback() {
        assertNull(MhrAvatarModelPolicy.selectAsset(8_192, 4_096, 8, true, false))
        assertNull(MhrAvatarModelPolicy.selectAsset(8_192, 4_096, 8, false, true))
    }
}
