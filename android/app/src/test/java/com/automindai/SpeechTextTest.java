package com.automindai;

import static org.junit.Assert.*;
import java.util.Arrays;
import org.junit.Test;

public class SpeechTextTest {
    @Test public void removesMarkdownAndReplacesFencedCode() {
        assertEquals(Arrays.asList("Привет мир Фрагмент кода на экране."),
                SpeechText.chunks("**Привет** мир\n```x = 1```", 100));
    }

    @Test public void preservesLinkLabelsAndImageAltText() {
        assertEquals(Arrays.asList("Проверка ссылки и подписи."),
                SpeechText.chunks("Проверка [ссылки](https://example.com) и **подписи**.", 100));
        assertEquals(Arrays.asList("Изображение: схема"),
                SpeechText.chunks("Изображение: ![схема](https://example.com/a.png)", 100));
    }

    @Test public void splitsBySentenceThenWordWithoutLosingText() {
        assertEquals(Arrays.asList("Раз два.", "Три"), SpeechText.chunks("Раз два. Три", 10));
        assertEquals(Arrays.asList("abc", "def"), SpeechText.chunks("abc def", 5));
        assertEquals(Arrays.asList("abcde", "fg"), SpeechText.chunks("abcdefg", 5));
        assertTrue(SpeechText.chunks("  ", 5).isEmpty());
    }

    @Test public void doesNotSplitSurrogatePairsOrExceedLimit() {
        String input = "А😀Б " + "слово ".repeat(100);
        for (String part : SpeechText.chunks(input, 17)) {
            assertTrue(part.length() <= 17);
            for (int i = 0; i < part.length(); i++) {
                char c = part.charAt(i);
                assertFalse(Character.isHighSurrogate(c) &&
                        (i + 1 >= part.length() || !Character.isLowSurrogate(part.charAt(i + 1))));
                assertFalse(Character.isLowSurrogate(c) &&
                        (i == 0 || !Character.isHighSurrogate(part.charAt(i - 1))));
            }
        }
    }

    @Test(expected = IllegalArgumentException.class)
    public void rejectsImpossibleLimit() { SpeechText.chunks("текст", 1); }
}
