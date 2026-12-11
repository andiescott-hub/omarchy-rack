#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
#include <cstdint>

#include "audiobus.h"
#include "backend.h"
#include "cli.h"
#include "filepicker.h"
#include "fxdsp.h"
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

    void hyprlandPollsNeverRebuildInstrumentDelegates() {
        QTemporaryDir dir;
        const QString response = dir.filePath("clients.json");
        const QString cmd = dir.filePath("hyprctl");
        auto writeFile = [](const QString &p, const QByteArray &data) {
            QFile f(p);
            return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
        };
        QVERIFY(writeFile(cmd, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(cmd, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFile(response, R"([{"address":"0x1","pid":4242,"workspace":{"id":3},"focusHistoryID":0,"fullscreen":0,"size":[700,500]}])"));

        Backend backend(nullptr, false, cmd);
        ConnectedInstrument inst;
        inst.busName = "mock:hypr";
        inst.appId = "303";
        inst.displayName = "303";
        inst.kind = "bass";
        inst.pid = 4242;
        backend.injectMockInstrument(inst);

        QSignalSpy instSpy(&backend, &Backend::instrumentsChanged);
        QSignalSpy metaSpy(&backend, &Backend::metaChanged);

        // Wait for initial Hyprland poll to populate tile badge & focus state.
        QTRY_VERIFY_WITH_TIMEOUT(metaSpy.count() >= 1, 2000);
        QCOMPARE(backend.instrumentTileBadge(0), QString("W3·HALF"));
        QVERIFY(backend.instrumentFocused(0));
        // Critical: Hyprland poll must NOT emit instrumentsChanged() (which would kill active fader drags!).
        QCOMPARE(instSpy.count(), 0);

        // Change focus/fullscreen in Hyprland response and confirm metaChanged fires while instrumentsChanged stays 0.
        const int prevMeta = metaSpy.count();
        QVERIFY(writeFile(response, R"([{"address":"0x1","pid":4242,"workspace":{"id":5},"focusHistoryID":2,"fullscreen":1,"size":[1490,920]}])"));
        QTRY_VERIFY_WITH_TIMEOUT(metaSpy.count() > prevMeta, 2000);
        QCOMPARE(backend.instrumentTileBadge(0), QString("W5·FULL"));
        QVERIFY(!backend.instrumentFocused(0));
        QVERIFY(backend.instrumentFullscreen(0));
        QCOMPARE(instSpy.count(), 0);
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

    void audioBusLockFreeRingSumsMultipleSlots() {
        const char *testShm = "/omarchy_rack_test_bus_unit";
        RackAudioBus::Host host;
        QVERIFY(host.open(testShm));
        const int slot0 = host.allocateSlot();
        const int slot1 = host.allocateSlot();
        QVERIFY(slot0 >= 0 && slot1 >= 0 && slot0 != slot1);

        RackAudioBus::Producer p0;
        RackAudioBus::Producer p1;
        QVERIFY(p0.attach(testShm));
        QVERIFY(p1.attach(testShm));
        QVERIFY(p0.isHubAlive());

        constexpr int kFrames = 128;
        QVector<float> t0(kFrames * 2, 0.25f), c0(kFrames * 2, 0.10f);
        QVector<float> t1(kFrames * 2, 0.35f), c1(kFrames * 2, 0.20f);
        p0.pushFrames(slot0, t0.constData(), c0.constData(), kFrames);
        p1.pushFrames(slot1, t1.constData(), c1.constData(), kFrames);

        QVector<float> outT(kFrames * 2, 0.0f), outC(kFrames * 2, 0.0f);
        host.consumeAndSum(outT.data(), outC.data(), kFrames);

        QVERIFY(std::abs(outT[0] - 0.60f) < 1e-4f);
        QVERIFY(std::abs(outC[0] - 0.30f) < 1e-4f);
        QVERIFY(std::abs(outT[kFrames * 2 - 1] - 0.60f) < 1e-4f);

        host.releaseSlot(slot1);
        host.close();
        QVERIFY(!p0.isHubAlive());
    }

    void tapeDelayAndChorusDspProduceCleanStereoWetAudio() {
        // Tempo sync math: at 120 BPM, 1/4 = 500 ms, 1/8D = 375 ms, 1/8 = 250 ms.
        QVERIFY(std::abs(TapeDelayDsp::divisionToMs(3, 120.0, 300.0f) - 250.0f) < 0.1f);
        QVERIFY(std::abs(TapeDelayDsp::divisionToMs(4, 120.0, 300.0f) - 375.0f) < 0.1f);
        QVERIFY(std::abs(TapeDelayDsp::divisionToMs(5, 120.0, 300.0f) - 500.0f) < 0.1f);
        QVERIFY(std::abs(TapeDelayDsp::divisionToMs(0, 120.0, 420.0f) - 420.0f) < 0.1f);

        TapeDelayDsp tape;
        tape.setBpm(120.0);
        TapeDelayParams tp;
        tp.syncDivision = 0;
        tp.timeMs = 60.0f; // 2646 samples
        tp.feedback = 1.12f; // test self-oscillation stability via tape saturation
        tp.spread = 0.85f;
        tp.drive = 0.6f;
        tape.setParams(tp);

        // Feed a short impulse burst then silence for ~0.5s.
        constexpr int kBlock = 512;
        QVector<float> in(kBlock * 2, 0.0f);
        QVector<float> out(kBlock * 2, 0.0f);
        for (int i = 0; i < 64; ++i) {
            in[i * 2] = 0.8f;
            in[i * 2 + 1] = 0.8f;
        }
        tape.process(in.constData(), out.data(), kBlock);

        std::fill(in.begin(), in.end(), 0.0f);
        float maxEcho = 0.0f;
        bool allFinite = true;
        for (int b = 0; b < 40; ++b) {
            const float peak = tape.process(in.constData(), out.data(), kBlock);
            maxEcho = std::max(maxEcho, peak);
            for (float s : out) {
                if (!std::isfinite(s) || std::abs(s) > 2.5f)
                    allFinite = false;
            }
        }
        QVERIFY2(maxEcho > 0.05f, "Tape delay should produce audible echo repeats");
        QVERIFY2(allFinite, "Tape delay must remain finite and bounded even at high feedback");

        // Chorus DSP: mono sine in -> stereo spread wet out across all 3 modes.
        for (int mode = 0; mode <= 2; ++mode) {
            AnalogChorusDsp chorus;
            ChorusParams cp;
            cp.mode = mode;
            cp.depth = 0.85f;
            cp.width = 1.0f;
            chorus.setParams(cp);

            QVector<float> cIn(2048 * 2, 0.0f);
            QVector<float> cOut(2048 * 2, 0.0f);
            for (int i = 0; i < 2048; ++i) {
                const float s = 0.5f * std::sin(2.0f * 3.14159265f * 220.0f * i / 44100.0f);
                cIn[i * 2] = s;
                cIn[i * 2 + 1] = s;
            }
            const float cPeak = chorus.process(cIn.constData(), cOut.data(), 2048);
            QVERIFY(cPeak > 0.1f);
            float stereoDiff = 0.0f;
            for (int i = 512; i < 2048; ++i)
                stereoDiff = std::max(stereoDiff, std::abs(cOut[i * 2] - cOut[i * 2 + 1]));
            QVERIFY2(stereoDiff > 0.01f, "Chorus should create stereo separation from mono input");
        }
    }

    void fxBusRoutingSoloAndSessionPersistence() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        picker.nextPath = dir.filePath("fx_bus.rack");

        Backend backend(&picker, false, QStringLiteral("/nonexistent"));
        ConnectedInstrument drum;
        drum.busName = "mock:drum";
        drum.appId = "808";
        drum.displayName = "808";
        drum.kind = "drums";
        backend.injectMockInstrument(drum);

        ConnectedInstrument bass;
        bass.busName = "mock:bass";
        bass.appId = "303";
        bass.displayName = "303";
        bass.kind = "bass";
        backend.injectMockInstrument(bass);

        // Sends & Direct routing.
        backend.setInstrumentSendTape(0, 0.45);
        backend.setInstrumentSendChorus(0, 0.25);
        backend.setInstrumentRouteMode(1, RackAudioBus::RouteTape);
        QCOMPARE(backend.instrumentRouteLabel(0), QString("MAIN"));
        QCOMPARE(backend.instrumentRouteLabel(1), QString("TAPE"));
        QVERIFY(std::abs(backend.instrumentSendTape(0) - 0.45) < 1e-4);
        QVERIFY(std::abs(backend.instrumentSendChorus(0) - 0.25) < 1e-4);

        // Soloing Tape Bus mutes dry instruments while Tape Bus stays audible and Chorus Bus is muted.
        QVERIFY(backend.isInstrumentAudible(0));
        QVERIFY(backend.isTapeBusAudible());
        QVERIFY(backend.isChorusBusAudible());
        backend.toggleTapeSolo();
        QVERIFY(!backend.isInstrumentAudible(0));
        QVERIFY(backend.isTapeBusAudible());
        QVERIFY(!backend.isChorusBusAudible());
        backend.toggleTapeSolo();
        QVERIFY(backend.isInstrumentAudible(0));
        QVERIFY(backend.isChorusBusAudible());

        // Tune FX bus params and test Undo/Redo + .rack v2 session round-trip.
        backend.setTapeSyncDivision(6); // 1/4D
        backend.setTapeFeedback(0.77);
        backend.setTapeWow(0.42);
        backend.setTapeSendToChorus(0.60);
        backend.setChorusMode(2); // I+II
        backend.setChorusDepth(0.84);
        QCOMPARE(backend.tapeSyncLabel(), QString("1/4D"));
        QCOMPARE(backend.chorusModeLabel(), QString("I+II"));

        backend.undo();
        QVERIFY(std::abs(backend.chorusDepth() - 0.58) < 1e-3);
        backend.redo();
        QVERIFY(std::abs(backend.chorusDepth() - 0.84) < 1e-3);

        backend.saveSessionAsDialog();
        QVERIFY(QFileInfo::exists(picker.nextPath));

        Backend loaded(&picker, false, QStringLiteral("/nonexistent"));
        loaded.openSessionDialog();
        QCOMPARE(loaded.tapeSyncDivision(), 6);
        QVERIFY(std::abs(loaded.tapeFeedback() - 0.77) < 1e-3);
        QVERIFY(std::abs(loaded.tapeWow() - 0.42) < 1e-3);
        QVERIFY(std::abs(loaded.tapeSendToChorus() - 0.60) < 1e-3);
        QCOMPARE(loaded.chorusMode(), 2);
        QVERIFY(std::abs(loaded.chorusDepth() - 0.84) < 1e-3);

        // Verify saved per-instrument route & send values are in session JSON.
        const QJsonObject json = backend.toSessionJson();
        QCOMPARE(json.value("version").toInt(), 2);
        const QJsonArray insts = json.value("instruments").toArray();
        QCOMPARE(insts.size(), 2);
        QCOMPARE(insts[1].toObject().value("routeMode").toInt(), int(RackAudioBus::RouteTape));
        QVERIFY(std::abs(insts[0].toObject().value("sendTape").toDouble() - 0.45) < 1e-3);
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
