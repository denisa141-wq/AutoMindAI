package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Test

class RussianTextVisemeMapperTest {
    @Test
    fun russianVowelsSelectRepresentativeMouthPoses() {
        assertEquals("aa", RussianTextVisemeMapper.fromTextRange("мама"))
        assertEquals("oh", RussianTextVisemeMapper.fromTextRange("много"))
        assertEquals("ou", RussianTextVisemeMapper.fromTextRange("тут"))
        assertEquals("ih", RussianTextVisemeMapper.fromTextRange("мир"))
        assertEquals("ee", RussianTextVisemeMapper.fromTextRange("привет"))
    }

    @Test
    fun closedAndLabiodentalConsonantsHaveDedicatedPosesWhenNoVowelIsPresent() {
        assertEquals("mbp", RussianTextVisemeMapper.fromTextRange("м"))
        assertEquals("mbp", RussianTextVisemeMapper.fromTextRange("p"))
        assertEquals("fv", RussianTextVisemeMapper.fromTextRange("в"))
        assertEquals("l", RussianTextVisemeMapper.fromTextRange("л"))
    }

    @Test
    fun punctuationAndEmptyRangesReturnRestPose() {
        assertEquals("rest", RussianTextVisemeMapper.fromTextRange("…?!"))
        assertEquals("rest", RussianTextVisemeMapper.fromTextRange("  "))
        assertEquals("rest", RussianTextVisemeMapper.fromTextRange(null))
    }
}
