package com.automindai.ecu;

import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;

public final class EcuBinaryInspectorSelfTest {
    private static void ok(boolean value, String message) { if (!value) throw new AssertionError(message); }
    private static void eq(Object expected, Object actual, String message) {
        if (!expected.equals(actual)) throw new AssertionError(message + ": expected=" + expected + ", actual=" + actual);
    }

    public static void main(String[] args) {
        byte[] source = "xx0281001234 1037123456 912810012345".getBytes(StandardCharsets.US_ASCII);
        EcuBinaryInspector inspector = new EcuBinaryInspector(source, "ecu.bin");
        eq(List.of("0281001234"), inspector.findIdentifiers("0281"), "Bosch HW identifier");
        eq(List.of("1037123456"), inspector.findIdentifiers("1037"), "Bosch SW identifier");
        eq(1, new EcuBinaryInspector(new byte[]{0, 2, (byte) 0x81}, "search.bin").findHex("02:81", 0), "hex search with separator");
        eq(-1, inspector.findHex("GG", 0), "invalid hex rejected");
        ok(inspector.sha256().matches("[0-9a-f]{64}"), "SHA-256 format");
        ok(inspector.hexDump(0).startsWith("000000:"), "hex dump offset");

        byte[] a = {1,2,3,4}; byte[] b = {1,9,9,4,5};
        EcuBinaryInspector.DiffResult diff = new EcuBinaryInspector(a,"a.bin").compare(new EcuBinaryInspector(b,"b.bin"));
        eq(2, diff.ranges.size(), "diff run count");
        eq(1, diff.ranges.get(0).first, "first diff start");
        eq(2, diff.ranges.get(0).last, "first diff end");
        eq(4, diff.ranges.get(1).first, "tail diff start");
        eq(4, diff.ranges.get(1).last, "tail diff end");

        byte[] repeated = {1,2,3,4,0,0,0,0,1,2,3,4,0,0,0,0};
        EcuBinaryInspector.RepeatedBlocksResult repeats = new EcuBinaryInspector(repeated,"repeat.bin").repeatedBlocks(4);
        eq(List.of(List.of(0,8)), repeats.groups, "repeated aligned blocks; constant fill ignored");
        byte[] capped = new byte[200_002];
        for (int i = 0; i < capped.length; i++) capped[i] = (byte) (i & 0x7F);
        EcuBinaryInspector.RepeatedBlocksResult cappedResult = new EcuBinaryInspector(capped,"cap.bin").repeatedBlocks(2);
        ok(cappedResult.truncated && cappedResult.blocksScanned == EcuBinaryInspector.MAX_REPEAT_BLOCKS_SCANNED,
                "repeat scan must obey its work limit");
        int[][] table = new EcuBinaryInspector(new byte[]{1,0,0,1,-1,-1,2,0},"table.bin")
                .readU16LittleEndian(0,2,2);
        ok(Arrays.equals(new int[]{65535,2}, table[1]), "unsigned U16LE values");
        ok(new EcuBinaryInspector(new byte[]{1,0},"tiny.bin").readU16LittleEndian(1,2,2)==null, "table bounds");

        List<EcuBinaryInspector.AsciiString> strings = new EcuBinaryInspector("xx Bosch ECU id yy".getBytes(StandardCharsets.US_ASCII),"strings.bin").findAsciiStrings(4);
        eq("xx Bosch ECU id yy", strings.get(0).value, "ASCII string extraction");

        byte[] mutable = {1,2,3}; EcuBinaryInspector immutable = new EcuBinaryInspector(mutable,"../unsafe\\name.bin");
        mutable[0]=99; eq(0, immutable.findHex("01",0), "input copied defensively");
        eq(".._unsafe_name.bin", immutable.sourceName(), "source name sanitized");
        boolean rejected=false; try { new EcuBinaryInspector(new byte[EcuBinaryInspector.MAX_BYTES+1],"oversize"); }
        catch(IllegalArgumentException expected){ rejected=true; }
        ok(rejected,"oversize file rejected");
        boolean prefixRejected=false; try{inspector.findIdentifiers("028");}catch(IllegalArgumentException expected){prefixRejected=true;}
        ok(prefixRejected,"identifier prefix validation");
        System.out.println("EcuBinaryInspectorSelfTest: PASS (15 checks)");
    }
}
