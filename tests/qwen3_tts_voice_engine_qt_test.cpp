#include "voice/qwen3_tts_voice_engine.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cassert>
#include <string>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir temporary;
    assert(temporary.isValid());

    const QString modelDirectory = temporary.path() + QStringLiteral("/model");
    assert(QDir().mkpath(modelDirectory + QStringLiteral("/speech_tokenizer")));
    QFile config(modelDirectory + QStringLiteral("/config.json"));
    assert(config.open(QIODevice::WriteOnly));
    config.write("{}");
    config.close();

    automind::voice::Qwen3TtsVoiceEngine engine(
        QString::fromLocal8Bit(AUTOMINDAI_TEST_PYTHON_EXECUTABLE),
        QString::fromLocal8Bit(AUTOMINDAI_TEST_FAKE_WORKER_PATH),
        modelDirectory,
        QStringLiteral("cpu"));
    assert(engine.is_available());

    automind::voice::VoiceRequest request{
        "Проверка резидентного Qwen worker.", "female",
        automind::voice::VoiceStyle::Calm, 1.0F};
    const auto first = engine.synthesize(request);
    assert(first.success);
    assert(first.audio.sample_rate == 24'000);
    assert(first.audio.channels == 1);
    assert(first.audio.samples.size() == 6);\n    assert(first.phoneme_timings.size() == 2);\n    assert(first.phoneme_timings[0].phoneme == "p");\n    assert(first.phoneme_timings[0].offset_ms == 0);\n    assert(first.phoneme_timings[1].offset_ms == 40);

    request.voice_id = "male";
    request.style = automind::voice::VoiceStyle::Technical;
    const auto second = engine.synthesize(request);
    assert(second.success);
    assert(second.audio.samples.size() == 6);

    QFile count(modelDirectory + QStringLiteral("/worker_start_count.txt"));
    assert(count.open(QIODevice::ReadOnly));
    assert(count.readAll() == "1");
    return 0;
}
