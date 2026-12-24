package com.automindai;

import java.util.ArrayList;
import java.util.List;
import java.util.regex.Pattern;

/** Normalizes assistant replies for Android TTS without changing the displayed reply. */
public final class SpeechText {
    private static final String CODE_PLACEHOLDER = "Фрагмент кода на экране.";
    private static final Pattern FENCED_CODE = Pattern.compile("(?s)```[^\\r\\n]*\\r?\\n.*?```|```.*?```");
    private static final Pattern INLINE_CODE = Pattern.compile("`([^`]*)`");
    private static final Pattern IMAGE = Pattern.compile("!\\[([^]]*)]\\([^)]*\\)");
    private static final Pattern LINK = Pattern.compile("\\[([^]]+)]\\((?:[^()]|\\([^)]*\\))*\\)");
    private static final Pattern HTML = Pattern.compile("<[^>]{1,256}>");
    private static final Pattern URL = Pattern.compile("(?i)((?:https?://|www\\.)[^\\s]*?)([.,!?;:]?)(?=\\s|$)");
    private static final Pattern MARKDOWN_PREFIX = Pattern.compile("(?m)^\\s{0,3}(?:#{1,6}\\s+|>\\s?|[-*+]\\s+|\\d+[.)]\\s+)");
    private static final Pattern WHITESPACE = Pattern.compile("\\s+");

    private SpeechText() {}

    /**
     * Removes presentation-only Markdown, keeps readable link labels and splits
     * on sentence/word boundaries. The limit is measured in UTF-16 code units,
     * matching Android TextToSpeech input limits.
     */
    public static List<String> chunks(String text, int limit) {
        if (limit < 2) throw new IllegalArgumentException("limit must be at least 2");
        String normalized = normalize(text);
        List<String> result = new ArrayList<>();
        if (normalized.isEmpty()) return result;

        int start = 0;
        while (start < normalized.length()) {
            while (start < normalized.length() && Character.isWhitespace(normalized.charAt(start))) start++;
            if (start >= normalized.length()) break;
            int remaining = normalized.length() - start;
            if (remaining <= limit) {
                result.add(normalized.substring(start).trim());
                break;
            }

            int hardEnd = safeBoundary(normalized, start + limit);
            int cut = preferredBoundary(normalized, start, hardEnd);
            if (cut <= start) cut = hardEnd;
            String part = normalized.substring(start, cut).trim();
            if (!part.isEmpty()) result.add(part);
            start = cut;
        }
        return result;
    }

    static String normalize(String text) {
        if (text == null || text.isEmpty()) return "";
        String value = FENCED_CODE.matcher(text).replaceAll(" " + CODE_PLACEHOLDER + " ");
        value = IMAGE.matcher(value).replaceAll("$1");
        value = LINK.matcher(value).replaceAll("$1");
        value = INLINE_CODE.matcher(value).replaceAll("$1");
        value = HTML.matcher(value).replaceAll(" ");
        value = URL.matcher(value).replaceAll("ссылка$2");
        value = MARKDOWN_PREFIX.matcher(value).replaceAll("");
        // Markdown emphasis/strike markers are formatting, not spoken content.
        value = value.replaceAll("(?<!\\w)(?:\\*\\*|__|~~)(?=\\S)|(?<=\\S)(?:\\*\\*|__|~~)(?!\\w)", "");
        value = value.replaceAll("[*_~`]+", " ");
        value = value.replace('—', ',');
        value = WHITESPACE.matcher(value).replaceAll(" ").trim();
        return value;
    }

    private static int preferredBoundary(String value, int start, int hardEnd) {
        // Prefer a complete sentence, then a clause, then a whitespace boundary.
        for (int i = hardEnd - 1; i >= start; i--) {
            char c = value.charAt(i);
            if (c == '.' || c == '!' || c == '?' || c == '…') return i + 1;
        }
        for (int i = hardEnd - 1; i >= start; i--) {
            char c = value.charAt(i);
            if (c == ';' || c == ':' || c == ',') return i + 1;
        }
        for (int i = hardEnd - 1; i > start; i--) {
            if (Character.isWhitespace(value.charAt(i))) return i;
        }
        return hardEnd;
    }

    /** Never split a UTF-16 surrogate pair. */
    private static int safeBoundary(String value, int boundary) {
        int end = Math.min(boundary, value.length());
        if (end > 0 && end < value.length()
                && Character.isHighSurrogate(value.charAt(end - 1))
                && Character.isLowSurrogate(value.charAt(end))) {
            end--;
        }
        return end;
    }
}
