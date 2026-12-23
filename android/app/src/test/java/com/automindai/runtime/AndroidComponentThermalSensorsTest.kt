package com.automindai.runtime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class AndroidComponentThermalSensorsTest {
    @Test
    fun parsesLinuxMillidegreeTemperature() {
        assertEquals(72.5, AndroidComponentThermalSensors.parseMilliCelsius("72500\n")!!, 0.001)
    }

    @Test
    fun rejectsMalformedAndImplausibleTemperatureValues() {
        assertNull(AndroidComponentThermalSensors.parseMilliCelsius("unknown"))
        assertNull(AndroidComponentThermalSensors.parseMilliCelsius("200000"))
        assertNull(AndroidComponentThermalSensors.parseMilliCelsius("-50000"))
    }
}
