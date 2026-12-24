package com.automindai.ecu;

import java.nio.charset.StandardCharsets;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;

/** Immutable, strictly read-only inspection of a bounded ECU binary image. */
public final class EcuBinaryInspector {
    public static final int MAX_BYTES = 16 * 1024 * 1024;
    public static final int MAX_SEARCH_PATTERN_BYTES = 256;
    public static final int MAX_DIFF_RANGES = 10_000;
    public static final int MAX_REPEAT_GROUPS = 1_000;
    public static final int MAX_REPEAT_BLOCKS_SCANNED = 100_000;
    public static final int MAX_ASCII_STRINGS = 2_000;

    public static final class DiffRange {
        public final int first;
        public final int last;
        DiffRange(int first, int last) { this.first = first; this.last = last; }
    }

    public static final class DiffResult {
        public final List<DiffRange> ranges;
        public final int totalRanges;
        public final boolean truncated;
        DiffResult(List<DiffRange> ranges, int totalRanges, boolean truncated) {
            this.ranges = List.copyOf(ranges);
            this.totalRanges = totalRanges;
            this.truncated = truncated;
        }
    }

    public static final class RepeatedBlocksResult {
        public final List<List<Integer>> groups;
        public final int blocksScanned;
        public final boolean truncated;
        RepeatedBlocksResult(List<List<Integer>> groups, int blocksScanned, boolean truncated) {
            this.groups = List.copyOf(groups);
            this.blocksScanned = blocksScanned;
            this.truncated = truncated;
        }
    }

    public static final class AsciiString {
        public final int offset;
        public final String value;
        AsciiString(int offset, String value) { this.offset = offset; this.value = value; }
    }

    private static final class ByteKey {
        private final byte[] value;
        private final int hash;
        ByteKey(byte[] source, int offset, int length) {
            value = Arrays.copyOfRange(source, offset, offset + length);
            hash = Arrays.hashCode(value);
        }
        @Override public int hashCode() { return hash; }
        @Override public boolean equals(Object other) {
            return other instanceof ByteKey && Arrays.equals(value, ((ByteKey) other).value);
        }
    }

    private final byte[] data;
    private final String sourceName;
    private final String sha256;

    public EcuBinaryInspector(byte[] input, String sourceName) {
        Objects.requireNonNull(input, "input");
        if (input.length == 0) throw new IllegalArgumentException("BIN file is empty");
        if (input.length > MAX_BYTES) throw new IllegalArgumentException("BIN exceeds 16 MiB inspection limit");
        this.data = input.clone();
        this.sourceName = sanitizeName(sourceName);
        this.sha256 = digest(this.data);
    }

    /** Reads at most 16 MiB from a caller-owned stream; this method does not close the stream. */
    public static EcuBinaryInspector read(InputStream input, String sourceName) throws IOException {
        Objects.requireNonNull(input, "input");
        ByteArrayOutputStream output = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        while (true) {
            int count = input.read(buffer);
            if (count < 0) break;
            if (output.size() + (long) count > MAX_BYTES) {
                throw new IOException("BIN exceeds 16 MiB inspection limit");
            }
            output.write(buffer, 0, count);
        }
        return new EcuBinaryInspector(output.toByteArray(), sourceName);
    }

    public int size() { return data.length; }
    public String sourceName() { return sourceName; }
    public String sha256() { return sha256; }

    /** Returns the first byte offset for a hex pattern, or -1 for invalid/not found. */
    public int findHex(String hex, int fromOffset) {
        byte[] pattern = parseHex(hex);
        if (pattern == null || pattern.length == 0 || pattern.length > MAX_SEARCH_PATTERN_BYTES) return -1;
        int start = Math.max(0, fromOffset);
        for (int i = start; i <= data.length - pattern.length; i++) {
            int j = 0;
            while (j < pattern.length && data[i + j] == pattern[j]) j++;
            if (j == pattern.length) return i;
        }
        return -1;
    }

    /** A bounded 16-row hex/ASCII preview. Each row contains eight bytes. */
    public String hexDump(int offset) {
        if (offset < 0 || offset >= data.length) return "Адрес вне файла";
        StringBuilder out = new StringBuilder();
        for (int row = 0; row < 16 && offset + (long) row * 8 < data.length; row++) {
            int start = offset + row * 8;
            StringBuilder hex = new StringBuilder();
            StringBuilder ascii = new StringBuilder();
            for (int i = start; i < Math.min(start + 8, data.length); i++) {
                int value = data[i] & 0xFF;
                if (hex.length() > 0) hex.append(' ');
                hex.append(String.format(java.util.Locale.ROOT, "%02X", value));
                ascii.append(value >= 32 && value <= 126 ? (char) value : '.');
            }
            if (row > 0) out.append('\n');
            out.append(String.format(java.util.Locale.ROOT, "%06X: %-23s %s", start, hex, ascii));
        }
        return out.toString();
    }

    /** Finds Bosch-style 10-digit ASCII identifiers; prefix must be exactly four digits. */
    public List<String> findIdentifiers(String prefix) {
        if (prefix == null || !prefix.matches("[0-9]{4}")) throw new IllegalArgumentException("prefix must be four digits");
        String ascii = new String(data, StandardCharsets.ISO_8859_1);
        List<String> found = new ArrayList<>();
        int cursor = 0;
        while (found.size() < 8) {
            int at = ascii.indexOf(prefix, cursor);
            if (at < 0) break;
            int end = at + 10;
            boolean left = at == 0 || !isDigit(ascii.charAt(at - 1));
            boolean right = end >= ascii.length() || !isDigit(ascii.charAt(end));
            if (left && right && end <= ascii.length()) {
                String value = ascii.substring(at, end);
                if (value.substring(4).matches("[0-9]{6}") && !found.contains(value)) found.add(value);
            }
            cursor = at + 1;
        }
        return List.copyOf(found);
    }

    /** Printable ASCII strings with a bounded result count. */
    public List<AsciiString> findAsciiStrings(int minimumLength) {
        if (minimumLength < 2 || minimumLength > 128) throw new IllegalArgumentException("minimumLength must be 2..128");
        List<AsciiString> result = new ArrayList<>();
        int i = 0;
        while (i < data.length && result.size() < MAX_ASCII_STRINGS) {
            while (i < data.length && !isPrintable(data[i] & 0xFF)) i++;
            int start = i;
            while (i < data.length && isPrintable(data[i] & 0xFF)) i++;
            if (i - start >= minimumLength) {
                result.add(new AsciiString(start, new String(data, start, i - start, StandardCharsets.US_ASCII)));
            }
        }
        return List.copyOf(result);
    }

    /** Groups identical aligned blocks; constant-fill blocks (00/FF/etc.) are ignored. */
    public RepeatedBlocksResult repeatedBlocks(int blockSize) {
        if (blockSize < 2 || blockSize > 4096) throw new IllegalArgumentException("blockSize must be 2..4096");
        Map<ByteKey, List<Integer>> groups = new LinkedHashMap<>();
        int scanned = 0;
        int offset = 0;
        for (; offset <= data.length - blockSize && scanned < MAX_REPEAT_BLOCKS_SCANNED; offset += blockSize, scanned++) {
            int first = data[offset];
            boolean uniform = true;
            for (int j = 1; j < blockSize; j++) if (data[offset + j] != first) { uniform = false; break; }
            if (uniform) continue;
            groups.computeIfAbsent(new ByteKey(data, offset, blockSize), ignored -> new ArrayList<>()).add(offset);
        }
        List<List<Integer>> result = new ArrayList<>();
        boolean groupLimitReached = false;
        for (List<Integer> offsets : groups.values()) {
            if (offsets.size() <= 1) continue;
            if (result.size() == MAX_REPEAT_GROUPS) { groupLimitReached = true; break; }
            result.add(List.copyOf(offsets));
        }
        boolean truncated = offset <= data.length - blockSize || groupLimitReached;
        return new RepeatedBlocksResult(result, scanned, truncated);
    }

    /** Unsigned 16-bit little-endian preview. This is raw data, not a calibrated ECU map. */
    public int[][] readU16LittleEndian(int offset, int columns, int rows) {
        if (columns < 1 || columns > 32 || rows < 1 || rows > 32) return null;
        long byteCount = (long) columns * rows * 2L;
        if (offset < 0 || byteCount > data.length || offset > data.length - byteCount) return null;
        int[][] result = new int[rows][columns];
        for (int row = 0; row < rows; row++) {
            for (int col = 0; col < columns; col++) {
                int index = offset + (row * columns + col) * 2;
                result[row][col] = (data[index] & 0xFF) | ((data[index + 1] & 0xFF) << 8);
            }
        }
        return result;
    }

    /** Read-only byte comparison. The final range includes an unmatched tail. */
    public DiffResult compare(EcuBinaryInspector other) {
        Objects.requireNonNull(other, "other");
        List<DiffRange> ranges = new ArrayList<>();
        int common = Math.min(data.length, other.data.length);
        int i = 0;
        int total = 0;
        while (i < common) {
            if (data[i] == other.data[i]) { i++; continue; }
            int first = i;
            while (i < common && data[i] != other.data[i]) i++;
            total++;
            if (ranges.size() < MAX_DIFF_RANGES) ranges.add(new DiffRange(first, i - 1));
        }
        if (data.length != other.data.length) {
            total++;
            if (ranges.size() < MAX_DIFF_RANGES) ranges.add(new DiffRange(common, Math.max(data.length, other.data.length) - 1));
        }
        return new DiffResult(ranges, total, total > ranges.size());
    }

    private static byte[] parseHex(String text) {
        if (text == null) return null;
        String clean = text.replaceAll("[\\s:_-]", "");
        if (clean.isEmpty() || (clean.length() & 1) != 0 || !clean.matches("[0-9a-fA-F]+")) return null;
        if (clean.length() / 2 > MAX_SEARCH_PATTERN_BYTES) return null;
        byte[] result = new byte[clean.length() / 2];
        for (int i = 0; i < result.length; i++) result[i] = (byte) Integer.parseInt(clean.substring(i * 2, i * 2 + 2), 16);
        return result;
    }

    private static boolean isDigit(char c) { return c >= '0' && c <= '9'; }
    private static boolean isPrintable(int value) { return value >= 32 && value <= 126; }

    private static String sanitizeName(String name) {
        if (name == null || name.trim().isEmpty()) return "(без имени)";
        String clean = name.replaceAll("[\\p{Cntrl}/\\\\]", "_").trim();
        if (clean.length() <= 128) return clean;
        int end = 128;
        if (Character.isHighSurrogate(clean.charAt(end - 1)) && Character.isLowSurrogate(clean.charAt(end))) end--;
        return clean.substring(0, end);
    }

    private static String digest(byte[] bytes) {
        try {
            byte[] hash = MessageDigest.getInstance("SHA-256").digest(bytes);
            StringBuilder result = new StringBuilder(hash.length * 2);
            for (byte value : hash) result.append(String.format(java.util.Locale.ROOT, "%02x", value & 0xFF));
            return result.toString();
        } catch (NoSuchAlgorithmException impossible) {
            throw new IllegalStateException("SHA-256 is unavailable", impossible);
        }
    }
}
