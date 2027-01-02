package com.automindai

import java.util.Locale

/**
 * Conservative text-range to mouth-pose mapping for Android TTS callbacks.
 * Android reports spoken text ranges, not phoneme timestamps, so this selects
 * one representative viseme for each reported range and must not be described
 * as phoneme-accurate lip sync.
 */
object RussianTextVisemeMapper {
    private const val RUSSIAN_VOWELS = "аоыуэеиёюя"
    private const val LATIN_VOWELS = "aeiouy"

    @JvmStatic
    fun fromTextRange(value: String?): String {
        val letters = value.orEmpty().lowercase(Locale.ROOT).filter(Char::isLetter)
        if (letters.isEmpty()) return "rest"

        val vowel = letters.lastOrNull { it in RUSSIAN_VOWELS || it in LATIN_VOWELS }
        if (vowel != null) {
            return when (vowel) {
                'а', 'я', 'a' -> "aa"
                'о', 'o' -> "oh"
                'у', 'ю', 'u' -> "ou"
                'и', 'ы', 'i', 'y' -> "ih"
                'е', 'ё', 'э', 'e' -> "ee"
                else -> "rest"
            }
        }

        return when (letters.first()) {
            'б', 'п', 'м', 'b', 'p', 'm' -> "mbp"
            'ф', 'в', 'f', 'v' -> "fv"
            'л', 'l' -> "l"
            else -> "rest"
        }
    }
}
