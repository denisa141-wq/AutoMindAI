package com.automindai;

import android.os.Handler;
import android.os.Looper;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import android.speech.tts.Voice;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

/** Request-scoped Android TTS controller. All engine operations and callbacks are serialized on main. */
public final class VoiceOutput {
    private static final int MAX_PART_CHARS = 220;
    private static final float DEFAULT_SPEECH_RATE = 0.92f;

    public interface Listener {
        default void onSpeakingChanged(boolean speaking) {}
        default void onTextRange(String fragment) {}
        default void onUtteranceStarted(UtteranceStart utterance) {}
        /** Called only when Android TTS reports that audio playback actually starts. */
        default void onPlaybackStarted(long requestId) {}
        default void onOfflineVoiceChanged(boolean available, String description) {}
        default void onError(String message) {}
    }

    public static final class UtteranceStart {
        public final long requestId;
        public final String text;
        public final long estimatedDurationMs;

        UtteranceStart(long requestId, String text, long estimatedDurationMs) {
            this.requestId = requestId;
            this.text = text;
            this.estimatedDurationMs = estimatedDurationMs;
        }
    }

    private static final class RequestState {
        final long generation;
        final AtomicInteger remaining;
        final AtomicBoolean completed = new AtomicBoolean(false);
        final Set<String> utteranceIds = ConcurrentHashMap.newKeySet();
        final String fullText;

        RequestState(long generation, int count, String fullText) {
            this.generation = generation;
            this.remaining = new AtomicInteger(count);
            this.fullText = fullText;
        }
    }

    private final Handler main = new Handler(Looper.getMainLooper());
    private final AtomicLong generations = new AtomicLong(0);
    private final ConcurrentHashMap<String, String> partTexts = new ConcurrentHashMap<>();
    private final ConcurrentHashMap<String, RequestState> parts = new ConcurrentHashMap<>();
    private final Listener listener;
    private volatile TextToSpeech engine;
    private volatile boolean offlineVoiceReady;
    private volatile String offlineVoiceDescription = "Офлайн-голос не проверен";
    private volatile boolean closed;

    public VoiceOutput() { this(null); }

    public VoiceOutput(Listener listener) {
        this.listener = listener == null ? new Listener() {} : listener;
    }

    public boolean isOfflineVoiceReady() { return offlineVoiceReady; }

    public String offlineVoiceDescription() { return offlineVoiceDescription; }

    /** Install callbacks and require an installed, non-network Russian voice. */
    public void prepare(TextToSpeech tts) {
        if (tts == null) throw new IllegalArgumentException("TextToSpeech engine is required");
        runOnMain(() -> {
            if (closed) return;
            engine = tts;
            tts.setOnUtteranceProgressListener(new UtteranceProgressListener() {
                @Override public void onStart(String utteranceId) {
                    RequestState state = parts.get(utteranceId);
                    if (isCurrent(state)) dispatchCurrent(state, () -> {
                        listener.onPlaybackStarted(state.generation);
                        listener.onSpeakingChanged(true);
                    });
                }

                @Override public void onRangeStart(String utteranceId, int start, int end, int frame) {
                    RequestState state = parts.get(utteranceId);
                    String part = partTexts.get(utteranceId);
                    if (!isCurrent(state) || part == null || start < 0 || end > part.length() || start >= end) return;
                    String fragment = part.substring(start, end).trim();
                    if (!fragment.isEmpty()) dispatchCurrent(state, () -> listener.onTextRange(fragment));
                }

                @Override public void onDone(String utteranceId) { finishPart(utteranceId); }
                @Override public void onStop(String utteranceId, boolean interrupted) { finishPart(utteranceId); }
                @Override @SuppressWarnings("deprecation") public void onError(String utteranceId) {
                    failPart(utteranceId, "Ошибка синтеза речи");
                }
                @Override public void onError(String utteranceId, int errorCode) {
                    failPart(utteranceId, "Ошибка синтеза речи: " + errorCode);
                }
            });

            try {
                Set<Voice> voices = tts.getVoices();
                Voice best = null;
                if (voices != null) {
                    for (Voice voice : voices) {
                        if (voice == null || !"ru".equals(voice.getLocale().getLanguage())) continue;
                        if (voice.isNetworkConnectionRequired()) continue;
                        if (voice.getFeatures() != null
                                && voice.getFeatures().contains(TextToSpeech.Engine.KEY_FEATURE_NOT_INSTALLED)) continue;
                        if (best == null || voice.getQuality() > best.getQuality()) best = voice;
                    }
                }
                if (best == null) {
                    offlineVoiceReady = false;
                    offlineVoiceDescription = "Не найден установленный офлайн-голос русского языка. Установите русский голос в настройках Android → Синтез речи.";
                    listener.onOfflineVoiceChanged(false, offlineVoiceDescription);
                    return;
                }
                tts.setVoice(best);
                tts.setSpeechRate(DEFAULT_SPEECH_RATE);
                offlineVoiceReady = true;
                offlineVoiceDescription = "Офлайн-голос готов: " + best.getName();
                listener.onOfflineVoiceChanged(true, offlineVoiceDescription);
            } catch (RuntimeException error) {
                offlineVoiceReady = false;
                offlineVoiceDescription = "Не удалось настроить офлайн-голос: " + safeMessage(error);
                listener.onOfflineVoiceChanged(false, offlineVoiceDescription);
                listener.onError(offlineVoiceDescription);
            }
        });
    }

    /** Starts a new generation; all callbacks from previous generations become inert immediately. */
    public long speak(String text) {
        final long generation = generations.incrementAndGet();
        runOnMain(() -> startRequest(generation, text));
        return generation;
    }

    private void startRequest(long generation, String text) {
        if (closed || generation != generations.get()) return;
        TextToSpeech tts = engine;
        if (tts == null) {
            dispatchCurrent(generation, () -> listener.onError("Локальный Android TTS ещё не готов."));
            return;
        }
        if (!offlineVoiceReady) {
            String reason = offlineVoiceDescription;
            dispatchCurrent(generation, () -> listener.onError(reason));
            return;
        }
        // Invalidate and stop the previous queue before registering this request's chunks.
        try { tts.stop(); } catch (RuntimeException ignored) { /* Continue with a clean generation. */ }
        clearRequests();
        if (text == null || text.trim().isEmpty()) {
            dispatchCurrent(generation, () -> listener.onSpeakingChanged(false));
            return;
        }

        final int maxInput = Math.max(2, Math.min(MAX_PART_CHARS, TextToSpeech.getMaxSpeechInputLength()));
        final List<String> chunks;
        try { chunks = SpeechText.chunks(text, maxInput); }
        catch (RuntimeException error) {
            dispatchCurrent(generation, () -> listener.onError("Не удалось подготовить текст для TTS: " + safeMessage(error)));
            return;
        }
        if (chunks.isEmpty()) {
            dispatchCurrent(generation, () -> listener.onSpeakingChanged(false));
            return;
        }

        String fullText = String.join(" ", chunks);
        RequestState request = new RequestState(generation, chunks.size(), fullText);
        for (int i = 0; i < chunks.size(); i++) {
            String id = "automindai_tts_g" + generation + "_p" + i;
            request.utteranceIds.add(id);
            parts.put(id, request);
            partTexts.put(id, chunks.get(i));
        }
        dispatchCurrent(generation, () -> {
            listener.onUtteranceStarted(new UtteranceStart(generation, fullText, estimateDurationMs(fullText)));
        });

        for (int i = 0; i < chunks.size(); i++) {
            if (generation != generations.get() || closed) return;
            String id = "automindai_tts_g" + generation + "_p" + i;
            int result;
            try {
                result = tts.speak(chunks.get(i), i == 0 ? TextToSpeech.QUEUE_FLUSH : TextToSpeech.QUEUE_ADD, null, id);
            } catch (RuntimeException error) {
                result = TextToSpeech.ERROR;
            }
            if (result == TextToSpeech.ERROR) failPart(id, "Движок Android TTS отклонил фрагмент " + (i + 1));
        }
    }

    public void stop() {
        generations.incrementAndGet();
        runOnMain(() -> {
            TextToSpeech tts = engine;
            if (tts != null) {
                try { tts.stop(); } catch (RuntimeException ignored) { }
            }
            clearRequests();
            if (!closed) listener.onSpeakingChanged(false);
        });
    }

    /** Invalidates callbacks and detaches the listener; caller owns TextToSpeech.shutdown(). */
    public void close() {
        generations.incrementAndGet();
        runOnMain(() -> {
            closed = true;
            TextToSpeech tts = engine;
            if (tts != null) {
                try { tts.stop(); } catch (RuntimeException ignored) { }
                try { tts.setOnUtteranceProgressListener(null); } catch (RuntimeException ignored) { }
            }
            engine = null;
            offlineVoiceReady = false;
            offlineVoiceDescription = "Офлайн-голос не активен";
            clearRequests();
        });
    }

    private void finishPart(String id) { completePart(id, null); }
    private void failPart(String id, String message) { completePart(id, message); }

    private void completePart(String id, String error) {
        RequestState state = parts.remove(id);
        partTexts.remove(id);
        if (state == null || !isCurrent(state)) return;
        state.utteranceIds.remove(id);
        int left = state.remaining.decrementAndGet();
        if (error != null) dispatchCurrent(state, () -> listener.onError(error));
        if (left <= 0 && state.completed.compareAndSet(false, true)) {
            state.utteranceIds.forEach(partId -> { parts.remove(partId, state); partTexts.remove(partId); });
            dispatchCurrent(state, () -> listener.onSpeakingChanged(false));
        }
    }

    private boolean isCurrent(RequestState state) {
        return state != null && state.generation == generations.get() && !closed;
    }

    private void dispatchCurrent(RequestState state, Runnable callback) {
        dispatchCurrent(state.generation, callback);
    }

    private void dispatchCurrent(long generation, Runnable callback) {
        main.post(() -> {
            if (!closed && generations.get() == generation) callback.run();
        });
    }

    private void clearRequests() {
        parts.clear();
        partTexts.clear();
    }

    private void runOnMain(Runnable task) {
        if (Looper.myLooper() == Looper.getMainLooper()) task.run();
        else main.post(task);
    }

    private static long estimateDurationMs(String text) {
        int spoken = 0;
        long pauses = 0;
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (Character.isLetterOrDigit(c)) spoken++;
            if (c == '.' || c == '!' || c == '?' || c == '…') pauses += 180;
            else if (c == ',' || c == ';' || c == ':') pauses += 80;
        }
        return Math.max(400L, Math.min(60_000L, Math.round(spoken / 12.42 * 1000.0) + pauses));
    }

    private static String safeMessage(Throwable error) {
        String message = error.getMessage();
        return message == null || message.trim().isEmpty() ? error.getClass().getSimpleName() : message;
    }
}
