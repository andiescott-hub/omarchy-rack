#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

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
