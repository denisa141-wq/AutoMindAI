package com.automindai.ai;

import java.nio.file.Files;
import java.nio.file.Path;

/** Host-only JNI boundary smoke test; this does not load a real GGUF model. */
public final class EmbeddedLlamaRuntime {
    private native String nativeVersion();
    private native boolean nativeLoadModel(String path, int threads, int contextSize);
    private native String nativeGenerate(String prompt, int maxTokens);
    private native void nativeUnloadModel();

    public static void main(String[] args) throws Exception {
        if (args.length != 1) throw new IllegalArgumentException("Usage: EmbeddedLlamaRuntime <absolute-library-path>");
        System.load(Path.of(args[0]).toAbsolutePath().toString());
        EmbeddedLlamaRuntime runtime = new EmbeddedLlamaRuntime();

        String version = runtime.nativeVersion();
        require(version != null && !version.isBlank(), "nativeVersion returned no data");
        require(runtime.nativeGenerate("hello", 1) == null, "generation without a loaded model was accepted");
        require(runtime.nativeGenerate("", 1) == null, "empty prompt was accepted");
        require(runtime.nativeGenerate("hello", 0) == null, "invalid token limit was accepted");
        require(!runtime.nativeLoadModel("", 2, 1024), "empty model path was accepted");
        require(!runtime.nativeLoadModel("/does/not/exist.gguf", 2, 1024), "missing model was accepted");
        require(!runtime.nativeLoadModel("/does/not/exist.gguf", 0, 1024), "invalid thread count was accepted");

        Path invalid = Files.createTempFile("automindai-invalid", ".gguf");
        try {
            Files.writeString(invalid, "not-a-gguf");
            require(!runtime.nativeLoadModel(invalid.toString(), 2, 1024), "invalid GGUF header was accepted");
        } finally {
            Files.deleteIfExists(invalid);
        }

        runtime.nativeUnloadModel();
        runtime.nativeUnloadModel();
        System.out.println("JNI defensive smoke PASS: version, unloaded-generation rejection, invalid argument/path/header rejection, idempotent unload");
    }

    private static void require(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }
}
