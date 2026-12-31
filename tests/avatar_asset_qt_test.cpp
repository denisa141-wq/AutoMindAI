#include <QCoreApplication>
#include <QImage>
#include <QDebug>
#include <QSize>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    if (argc < 2) {
        qCritical() << "Expected path to the speaking avatar sprite.";
        return 4;
    }
    const QImage sprite(QString::fromLocal8Bit(argv[1]));
    if (sprite.isNull()) {
        qCritical() << "Speaking avatar sprite cannot be decoded by Qt image plugins.";
        return 1;
    }
    if (sprite.size() != QSize(320, 73)) {
        qCritical() << "Unexpected speaking sprite dimensions:" << sprite.size();
        return 2;
    }

    const QImage frame0 = sprite.copy(0, 0, 80, 73);
    for (int frameIndex = 1; frameIndex < 4; ++frameIndex) {
        const QImage frame = sprite.copy(frameIndex * 80, 0, 80, 73);
        if (frame == frame0) {
            qCritical() << "Speaking sprite frame" << frameIndex
                        << "duplicates the neutral frame.";
            return 3;
        }
    }

    qInfo() << "Speaking avatar sprite decoded:" << sprite.size()
            << "with four distinct frames.";
    return 0;
}
