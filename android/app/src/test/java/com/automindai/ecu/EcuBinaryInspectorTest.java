package com.automindai.ecu;

import static org.junit.Assert.*;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;

public class EcuBinaryInspectorTest {
    @Test public void findsBoschNumbersAndHexPatterns() {
        EcuBinaryInspector ids = new EcuBinaryInspector(
                "xx0281001234 1037123456 912810012345".getBytes(StandardCharsets.US_ASCII), "ecu.bin");
        assertEquals(Arrays.asList("0281001234"), ids.findIdentifiers("0281"));
        assertEquals(Arrays.asList("1037123456"), ids.findIdentifiers("1037"));
        assertEquals(1, new EcuBinaryInspector(new byte[]{0,2,(byte)0x81}, "hex.bin")
                .findHex("02:81", 0));
        assertEquals(-1, ids.findHex("zz", 0));
    }

    @Test public void comparesRangesIncludingUnmatchedTail() {
        EcuBinaryInspector a = new EcuBinaryInspector(new byte[]{1,2,3,4}, "a.bin");
        EcuBinaryInspector b = new EcuBinaryInspector(new byte[]{1,9,9,4,5}, "b.bin");
        EcuBinaryInspector.DiffResult diff = a.compare(b);
        assertEquals(2, diff.totalRanges);
        assertEquals(1, diff.ranges.get(0).first);
        assertEquals(2, diff.ranges.get(0).last);
        assertEquals(4, diff.ranges.get(1).first);
        assertEquals(4, diff.ranges.get(1).last);
    }

    @Test public void findsAlignedRepeatedBlocksAndIgnoresFill() {
        byte[] data = {1,2,3,4,0,0,0,0,1,2,3,4,0,0,0,0};
        EcuBinaryInspector.RepeatedBlocksResult result = new EcuBinaryInspector(data, "repeat.bin").repeatedBlocks(4);
        assertEquals(List.of(List.of(0,8)), result.groups);
    }

    @Test public void readsUnsignedLittleEndianAndBounds() {
        EcuBinaryInspector inspector = new EcuBinaryInspector(new byte[]{1,0,0,1,-1,-1,2,0}, "table.bin");
        int[][] table = inspector.readU16LittleEndian(0,2,2);
        assertArrayEquals(new int[]{65535,2}, table[1]);
        assertNull(inspector.readU16LittleEndian(2,2,2));
    }

    @Test public void clonesInputAndSanitizesName() {
        byte[] bytes = {1,2,3};
        EcuBinaryInspector inspector = new EcuBinaryInspector(bytes, "../unsafe\\name.bin");
        bytes[0] = 99;
        assertEquals(0, inspector.findHex("01", 0));
        assertEquals(".._unsafe_name.bin", inspector.sourceName());
        assertEquals(64, inspector.sha256().length());
    }

    @Test(expected = IllegalArgumentException.class)
    public void rejectsInvalidIdentifierPrefix() {
        new EcuBinaryInspector(new byte[]{1}, "x.bin").findIdentifiers("028");
    }

    @Test(expected = IllegalArgumentException.class)
    public void rejectsEmptyFile() { new EcuBinaryInspector(new byte[0], "empty.bin"); }
}
