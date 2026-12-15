#include "voice/canora_voice_engine.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QStandardPaths>

#include <cassert>
#include <cmath>

namespace {

bool write_file(const QString& path, const QByteArray& data = QByteArray("test")) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir temporary;
    assert(temporary.isValid());

    const QString root = temporary.path();
    const QString modelDir = root + QStringLiteral("/model");
    assert(QDir().mkpath(modelDir + QStringLiteral("/onnx")));
    assert(QDir().mkpath(modelDir + QStringLiteral("/voices")));
    assert(write_file(modelDir + QStringLiteral("/config.json"), QByteArray("{}")));
    assert(write_file(modelDir + QStringLiteral("/g2p_ru.py")));
    assert(write_file(modelDir + QStringLiteral("/voices/vera.bin")));
    assert(write_file(modelDir + QStringLiteral("/onnx/model.onnx")));

    const QString python = QString::fromLocal8Bit(AUTOMINDAI_TEST_PYTHON_EXECUTABLE);
    const QString worker = QString::fromLocal8Bit(AUTOMINDAI_TEST_FAKE_WORKER_PATH);
    automind::voice::CanoraVoiceEngine engine(
        python, worker, modelDir, modelDir + QStringLiteral("/onnx/model.onnx"));
    assert(engine.engine_id() == "canora");
    assert(engine.is_available());

    automind::voice::VoiceRequest request{
        "Тест синтеза речи.", "vera", automind::voice::VoiceStyle::Calm, 1.0F};
    const auto result = engine.synthesize(request);
    assert(result.success);
    assert(result.audio.sample_rate == 24'000);
    assert(result.audio.channels == 1);
    assert(result.audio.samples.size() == 2400);
    assert(result.phoneme_timings.size() == 1);
    assert(result.phoneme_timings.front().phoneme == "p");
    assert(result.phoneme_timings.front().offset_ms == 0);
    assert(result.phoneme_timings.front().duration_ms == 100);
    assert(std::abs(result.audio.samples.front() - (4096.0F / 32768.0F)) < 0.001F);

    request.voice_id = "unknown";
    assert(!engine.synthesize(request).success);
    request.voice_id = "vera";
    request.speed = 3.0F;
    assert(!engine.synthesize(request).success);

    return 0;
}
