#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
#include <cstdint>

#include "backend.h"
#include "cli.h"
#include "filepicker.h"
#include "rackprotocol.h"
#include "theme.h"
#include "translator.h"

namespace {

void writeTestWav(const QString &path, float leftVal, float rightVal, int frames) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    const uint32_t dataBytes = static_cast<uint32_t>(frames * 2 * 2);
    const uint32_t riffSize = 36 + dataBytes;
    auto u16 = [&](uint16_t v) { char b[2] = {char(v & 0xFF), char(v >> 8)}; f.write(b, 2); };
    auto u32 = [&](uint32_t v) {
        char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
        f.write(b, 4);
    };
    f.write("RIFF", 4); u32(riffSize); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16); u16(1); u16(2); u32(44100); u32(44100 * 4); u16(4); u16(16);
    f.write("data", 4); u32(dataBytes);
    for (int i = 0; i < frames; ++i) {
        const int16_t l = static_cast<int16_t>(std::lrint(leftVal * 32767.0f));
        const int16_t r = static_cast<int16_t>(std::lrint(rightVal * 32767.0f));
        u16(static_cast<uint16_t>(l));
        u16(static_cast<uint16_t>(r));
    }
}

} // namespace

class FakeFilePicker : public FilePicker {
    Q_OBJECT
public:
    QString nextPath;
    void openFile(const QString &, const QString &, const QString &, const QString &, Callback cb) override {
        if (cb) cb(nextPath);
    }
    void saveFile(const QString &, const QString &, const QString &, const QString &, const QString &, Callback cb) override {
        if (cb) cb(nextPath);
    }
};

class RackTests : public QObject {
    Q_OBJECT

private slots:
    void clockMathAndSwingLock() {
        RackProtocol::ClockState clock;
        clock.playing = true;
        clock.bpm = 120.0; // 125,000 us per 16th note
        clock.swing = 0.2; // odd step delay = 0.65 * 0.2 = 0.13 steps
        clock.anchorMonoUs = 1000000;
        clock.anchorStep = 0.0;

        QCOMPARE(clock.activeStepAt(1000000), qint64(0));
        // 1.05 steps = 131,250 us — still inside swung step 0!
        QCOMPARE(clock.activeStepAt(1131250), qint64(0));
        // 1.15 steps = 143,750 us — crossed triggerPos(1) = 1.13!
        QCOMPARE(clock.activeStepAt(1143750), qint64(1));
        // 2.00 steps = 250,000 us — back on straight step 2!
        QCOMPARE(clock.activeStepAt(1250000), qint64(2));

        // Round-trip JSON serialization.
        RackProtocol::ClockState parsed;
        QVERIFY(RackProtocol::ClockState::fromJsonString(clock.toJsonString(), parsed));
        QCOMPARE(parsed.bpm, 120.0);
        QCOMPARE(parsed.swing, 0.2);
        QCOMPARE(parsed.playing, true);
    }

    void scaleQuantizationWorks() {
        // A minor: A(9), B(11), C(0), D(2), E(4), F(5), G(7).
        QVERIFY(RackProtocol::isInScale(57, 9, "minor")); // A3
        QVERIFY(!RackProtocol::isInScale(58, 9, "minor")); // A#3
        const int q = RackProtocol::quantizeToScale(58, 9, "minor");
        QVERIFY(RackProtocol::isInScale(q, 9, "minor"));
    }

    void instrumentRegistrationSoloMuteAndLabels() {
        Backend backend(nullptr, false, QStringLiteral("/nonexistent"));
        QCOMPARE(backend.instrumentCount(), 0);

        ConnectedInstrument d;
        d.busName = "mock:1";
        d.appId = "808";
        d.displayName = "808";
        d.kind = "drums";
        backend.injectMockInstrument(d);

        ConnectedInstrument b1;
        b1.busName = "mock:2";
        b1.appId = "303";
        b1.displayName = "303";
        b1.kind = "bass";
        backend.injectMockInstrument(b1);

        ConnectedInstrument b2;
        b2.busName = "mock:3";
        b2.appId = "303";
        b2.displayName = "303";
        b2.kind = "bass";
        backend.injectMockInstrument(b2);

        QCOMPARE(backend.instrumentCount(), 3);
        const QVariantList list = backend.instrumentsVariant();
        QCOMPARE(list[0].toMap().value("instanceLabel").toString(), QString("808"));
        QCOMPARE(list[1].toMap().value("instanceLabel").toString(), QString("303 #1"));
        QCOMPARE(list[2].toMap().value("instanceLabel").toString(), QString("303 #2"));

        // Cross-instrument solo silences non-solo channels.
        QVERIFY(backend.isInstrumentAudible(0));
        QVERIFY(backend.isInstrumentAudible(1));
        backend.toggleInstrumentSolo(1);
        QVERIFY(!backend.isInstrumentAudible(0));
        QVERIFY(backend.isInstrumentAudible(1));
        QVERIFY(!backend.isInstrumentAudible(2));

        // Mute overrides solo.
        backend.toggleInstrumentMute(1);
        QVERIFY(!backend.isInstrumentAudible(1));
    }

    void transportBpmUndoAndSessionSaveLoad() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        picker.nextPath = dir.filePath("jam.rack");

        Backend backend(&picker, false, QStringLiteral("/nonexistent"));
        backend.setBpm(132.0);
        backend.setSwing(0.18);
        backend.setRootNote(2); // D
        backend.setScale("dorian");
        QCOMPARE(backend.keySignature(), QString("D Dorian"));
        QVERIFY(backend.canUndo());

        backend.undo();
        QCOMPARE(backend.scale(), QString("minor"));
        backend.redo();
        QCOMPARE(backend.scale(), QString("dorian"));

        backend.saveSessionAsDialog();
        QVERIFY(QFileInfo::exists(picker.nextPath));
        QVERIFY(!backend.dirty());

        Backend loaded(&picker, false, QStringLiteral("/nonexistent"));
        loaded.openSessionDialog();
        QCOMPARE(loaded.bpm(), 132.0);
        QCOMPARE(loaded.swing(), 0.18);
        QCOMPARE(loaded.keySignature(), QString("D Dorian"));
    }

    void wavStemMixdownCombinesStems() {
        QTemporaryDir dir;
        const QString stem1 = dir.filePath("s1.wav");
        const QString stem2 = dir.filePath("s2.wav");
        const QString out = dir.filePath("mix.wav");
        writeTestWav(stem1, 0.25f, 0.25f, 512);
        writeTestWav(stem2, 0.25f, 0.15f, 512);

        QString err;
        QVERIFY2(Backend::mixWavFiles({stem1, stem2}, out, 1.0, &err), qPrintable(err));
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        QCOMPARE(bytes.mid(0, 4), QByteArray("RIFF"));
        QCOMPARE(bytes.mid(8, 4), QByteArray("WAVE"));
        QCOMPARE(bytes.size(), 44 + 512 * 4);
    }

    void cliNewAndCheckSession() {
        QTemporaryDir dir;
        const QString path = dir.filePath("cli.rack");
        QCOMPARE(Cli::runHeadless({"rack", "new", path, "--bpm", "126", "--key", "F#", "--scale", "phrygian", "--json"}), 0);
        QVERIFY(QFileInfo::exists(path));
        QCOMPARE(Cli::runHeadless({"rack", "check", path, "--json"}), 0);
    }

    void themeAndTranslatorBasics() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));

        QFile lang(dir.path() + "/language");
        QVERIFY(lang.open(QIODevice::WriteOnly));
        lang.write("da\n");
        lang.close();
        QFile da(dir.path() + "/da.json");
        QVERIFY(da.open(QIODevice::WriteOnly));
        da.write(R"({"Studio Hub": "Studiehub"})");
        da.close();

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("da"));
        QCOMPARE(translator.translate("Main", "Studio Hub"), QString("Studiehub"));
    }
};

QTEST_MAIN(RackTests)
#include "rack_tests.moc"
