#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

#include "audiobus.h"
#include "backend.h"
#include "cli.h"
#include "filepicker.h"
#include "synth303.h"
#include "theme.h"
#include "translator.h"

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

class ThreeOhThreeTests : public QObject {
    Q_OBJECT

private slots:
    void synthRendersSawSquareAccentAndSlideCleanly() {
        for (int wf = 0; wf <= 1; ++wf) {
            Synth303 s;
            Synth303Params p = s.params();
            p.waveform = wf;
            p.resonance = 0.92f;
            p.drive = 0.6f;
            s.setParams(p);

            s.triggerNote(33, true, false, 4000);
            QVector<float> buf(2048 * 2, 0.0f);
            const float peak = s.renderFrames(buf.data(), 2048);
            QVERIFY(peak > 0.05f);
            for (float v : buf)
                QVERIFY2(std::isfinite(v) && std::abs(v) <= 1.001f, "Output sample out of bounds or non-finite");

            // Slide up an octave without blowup or silence.
            s.triggerNote(45, false, true, 4000);
            const float slidePeak = s.renderFrames(buf.data(), 2048);
            QVERIFY(slidePeak > 0.05f);
        }
    }

    void playbackStepEditingUndoRedoAndGenerator() {
        Backend backend(nullptr, false);
        QVERIFY(!backend.playing());
        QVERIFY(backend.activeStepsCount() > 0);

        backend.primaryAction();
        QVERIFY(backend.playing());
        QCOMPARE(backend.currentStep(), 0);

        QByteArray pcm(6000 * 4, 0);
        backend.generateAudioBytes(pcm.data(), pcm.size());
        QCOMPARE(backend.currentStep(), 1);

        backend.primaryAction();
        QVERIFY(!backend.playing());

        backend.clearPattern();
        QCOMPARE(backend.activeStepsCount(), 0);
        backend.setStepNote(0, 33);
        QVERIFY(backend.stepActive(0));
        backend.toggleStepAccent(0);
        backend.toggleStepSlide(0);
        QVERIFY(backend.stepAccent(0));
        QVERIFY(backend.stepSlide(0));

        backend.undo();
        QVERIFY(!backend.stepSlide(0));
        backend.redo();
        QVERIFY(backend.stepSlide(0));

        // Per-step gate editing, undo/redo, JSON persistence, and acoustic duration verification.
        QVERIFY(std::abs(backend.stepGate(0) - 0.58) < 1e-3);
        backend.setStepGate(0, 0.15);
        QVERIFY(std::abs(backend.stepGate(0) - 0.15) < 1e-3);
        backend.undo();
        QVERIFY(std::abs(backend.stepGate(0) - 0.58) < 1e-3);
        backend.redo();
        QVERIFY(std::abs(backend.stepGate(0) - 0.15) < 1e-3);

        // Verify JSON serialization preserves per-step gate.
        const QJsonObject saved = backend.toJson();
        Backend reloaded(nullptr, false);
        QVERIFY(reloaded.fromJson(saved));
        QVERIFY(std::abs(reloaded.stepGate(0) - 0.15) < 1e-3);

        // Acoustic gate check: step with 12% gate produces much less tail energy than 95% gate.
        auto renderStepTailEnergy = [](double gateFrac) -> double {
            Backend b(nullptr, false);
            b.clearPattern();
            b.setBpm(120.0); // 1 step = 5512 frames
            b.setDecay(0.7);
            b.setStepNote(0, 33);
            b.setStepGate(0, gateFrac);
            const QVector<float> samples = b.renderOfflinePattern(1);
            double energy = 0.0;
            // Measure frames [2800 .. 5200] (second half of step 0): short gate has released, long gate sustains!
            for (int f = 2800; f < 5200 && f * 2 + 1 < samples.size(); ++f)
                energy += samples[f * 2] * samples[f * 2];
            return energy;
        };
        const double shortTail = renderStepTailEnergy(0.12);
        const double longTail = renderStepTailEnergy(0.95);
        QVERIFY2(longTail > shortTail * 4.0,
                 qPrintable(QString("Expected long gate tail (%1) >> short gate tail (%2)").arg(longTail).arg(shortTail)));

        // Drag-paint across multiple ON buttons in one gesture reverts in a single undo.
        backend.clearPattern();
        backend.beginGesture();
        for (int s = 0; s < 6; ++s)
            backend.setStepActive(s, true);
        backend.endGesture();
        QCOMPARE(backend.activeStepsCount(), 6);
        backend.undo();
        QCOMPARE(backend.activeStepsCount(), 0);

        backend.generateAcidPattern();
        QVERIFY(backend.activeStepsCount() >= 2);
        // Every generated step respects the active scale.
        for (int s = 0; s < 16; ++s) {
            if (backend.stepActive(s))
                QVERIFY(backend.isMidiInScale(backend.stepNote(s)));
        }
    }

    void rackExternalClockSyncAndAutoTransposeKey() {
        Backend backend(nullptr, false);
        backend.loadPreset("Acid Warehouse");
        QCOMPARE(backend.rootNote(), 9); // A
        const int origStep0Note = backend.stepNote(0);

        RackProtocol::ClockState clock;
        clock.playing = true;
        clock.bpm = 132.0;
        clock.swing = 0.12;
        clock.rootNote = 0; // C (up 3 semitones from A)
        clock.scale = QStringLiteral("minor");
        clock.activeBank = 0;
        clock.chainAB = false;
        clock.anchorMonoUs = RackProtocol::monotonicNowUs();

        backend.applyExternalClock(clock, true);
        QVERIFY(backend.rackLinked());
        QVERIFY(backend.playing());
        QCOMPARE(backend.bpm(), 132.0);
        QCOMPARE(backend.rootNote(), 0);
        QCOMPARE(backend.stepNote(0), origStep0Note + 3);
        QVERIFY(backend.isMidiInScale(backend.stepNote(0)));

        QTemporaryDir dir;
        const QString stem = dir.filePath("303_stem.wav");
        QString err;
        QVERIFY2(backend.renderSyncedWav(stem, 1, 132.0, 0.12, 0, false, 0.85, &err), qPrintable(err));
        QVERIFY(QFileInfo(stem).size() > 44);
    }

    void presetsAtomicSaveLoadAndWavExport() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        picker.nextPath = dir.filePath("line.303");

        Backend backend(&picker, false);
        QVERIFY(backend.loadPreset("Phuture Squelch"));
        backend.setCutoff(0.65);
        backend.saveProjectAsDialog();
        QVERIFY(QFileInfo::exists(picker.nextPath));
        QVERIFY(!backend.dirty());

        Backend loaded(&picker, false);
        loaded.newProject();
        loaded.openProjectDialog();
        QCOMPARE(loaded.currentPreset(), QString("Phuture Squelch"));
        QVERIFY(std::abs(loaded.cutoff() - 0.65) < 1e-3);

        const QString wavPath = dir.filePath("acid.wav");
        QString err;
        QVERIFY2(loaded.exportWav(wavPath, 1, &err), qPrintable(err));
        QFile wav(wavPath);
        QVERIFY(wav.open(QIODevice::ReadOnly));
        const QByteArray bytes = wav.readAll();
        QCOMPARE(bytes.mid(0, 4), QByteArray("RIFF"));
        QCOMPARE(bytes.mid(8, 4), QByteArray("WAVE"));
    }

    void cliHeadlessCommandsWork() {
        QTemporaryDir dir;
        const QString pat = dir.filePath("cli.303");
        const QString wav = dir.filePath("cli.wav");
        QCOMPARE(Cli::runHeadless({"303", "presets", "--json"}), 0);
        QCOMPARE(Cli::runHeadless({"303", "new", pat, "--preset", "Sub Pulse", "--bpm", "134", "--json"}), 0);
        QVERIFY(QFileInfo::exists(pat));
        QCOMPARE(Cli::runHeadless({"303", "check", pat, "--json"}), 0);
        QCOMPARE(Cli::runHeadless({"303", "export", pat, wav, "--bars", "1", "--json"}), 0);
        QVERIFY(QFileInfo::exists(wav));
    }

    void tuningCoversFullPlusMinusOneOctave() {
        auto measureHz = [](float tuningNorm) -> double {
            Synth303 s;
            Synth303Params p = s.params();
            p.waveform = 0; // saw
            p.tuning = tuningNorm;
            p.cutoff = 1.0f;
            p.resonance = 0.0f;
            p.envMod = 0.0f;
            p.subOsc = 0.0f;
            p.drive = 0.0f;
            p.volume = 0.9f;
            s.setParams(p);
            s.triggerNote(45, false, false, 20000); // A2 = 110 Hz at tuning 0.5
            QVector<float> buf(12000 * 2, 0.0f);
            s.renderFrames(buf.data(), 12000);
            // Count positive-going zero crossings in steady state [2000..10000].
            int crossings = 0;
            int first = -1, last = -1;
            for (int i = 2000; i < 10000; ++i) {
                if (buf[(i - 1) * 2] <= 0.0f && buf[i * 2] > 0.0f) {
                    if (first < 0) first = i;
                    last = i;
                    ++crossings;
                }
            }
            if (crossings < 2 || last <= first) return 0.0;
            return static_cast<double>(crossings - 1) * Synth303::SampleRate / static_cast<double>(last - first);
        };

        const double hzDown = measureHz(0.0f); // -12 st = 55 Hz
        const double hzMid = measureHz(0.5f);  //   0 st = 110 Hz
        const double hzUp = measureHz(1.0f);   // +12 st = 220 Hz
        QVERIFY2(std::abs(hzMid - 110.0) < 3.0, qPrintable(QString("Expected ~110 Hz, got %1").arg(hzMid)));
        QVERIFY2(std::abs(hzDown - 55.0) < 2.5, qPrintable(QString("Expected ~55 Hz (-1 oct), got %1").arg(hzDown)));
        QVERIFY2(std::abs(hzUp - 220.0) < 5.0, qPrintable(QString("Expected ~220 Hz (+1 oct), got %1").arg(hzUp)));
    }

    void fxBusSendAndDirectRouteTransferAudio() {
        const QByteArray testShm = "/omarchy_303_bus_test";
        qputenv("OMARCHY_RACK_AUDIO_BUS", testShm);

        RackAudioBus::Host host;
        QVERIFY(host.open(testShm.constData()));
        const int slot = host.allocateSlot();
        QVERIFY(slot >= 0);

        Backend backend(nullptr, false);
        backend.loadPreset("Acid Warehouse");
        backend.applyExternalBusRouting(slot, RackAudioBus::RouteTape, 0.0, 0.4, 1.0);
        backend.start();

        // Warm up gain ramp so dry drops to ~0 and tape/chorus reach targets.
        QByteArray pcm(2048 * 4, 0);
        backend.generateAudioBytes(pcm.data(), pcm.size());
        backend.generateAudioBytes(pcm.data(), pcm.size());

        // Dry output on RouteTape should now be essentially silent.
        const auto *samples = reinterpret_cast<const qint16 *>(pcm.constData());
        int dryMax = 0;
        for (int i = 0; i < 2048 * 2; ++i)
            dryMax = std::max(dryMax, std::abs(static_cast<int>(samples[i])));
        QVERIFY2(dryMax < 400, qPrintable(QString("Expected dry bypassed on RouteTape, got max=%1").arg(dryMax)));

        // Host must have received audible stereo signal on Tape (100% direct) & Chorus (40% send)!
        QVector<float> tapeIn(2048 * 2, 0.0f), chorIn(2048 * 2, 0.0f);
        host.consumeAndSum(tapeIn.data(), chorIn.data(), 2048);
        float tapePeak = 0.0f, chorPeak = 0.0f;
        for (int i = 0; i < 2048 * 2; ++i) {
            tapePeak = std::max(tapePeak, std::abs(tapeIn[i]));
            chorPeak = std::max(chorPeak, std::abs(chorIn[i]));
        }
        QVERIFY2(tapePeak > 0.05f, "Direct RouteTape should feed loud audio to Tape bus");
        QVERIFY2(chorPeak > 0.015f, "Parallel Chorus send should feed audio to Chorus bus");

        backend.applyExternalBusRouting(-1, RackAudioBus::RouteMain, 0.0, 0.0, 1.0);
        host.close();
        qunsetenv("OMARCHY_RACK_AUDIO_BUS");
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
        da.write(R"({"Acid Bassline": "Acid-baslinje"})");
        da.close();

        Translator tr(dir.path() + "/language", dir.path());
        QCOMPARE(tr.language(), QString("da"));
        QCOMPARE(tr.translate("Main", "Acid Bassline"), QString("Acid-baslinje"));
    }
};

QTEST_MAIN(ThreeOhThreeTests)
#include "303_tests.moc"
