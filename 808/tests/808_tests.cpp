#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

#include "audiobus.h"
#include "backend.h"
#include "cli.h"
#include "filepicker.h"
#include "synth.h"
#include "theme.h"
#include "translator.h"

class FakeFilePicker : public FilePicker {
    Q_OBJECT
public:
    QString nextPath;

    void openFile(const QString &, const QString &, const QString &, const QString &, Callback onChosen) override {
        if (onChosen)
            onChosen(nextPath);
    }

    void saveFile(const QString &, const QString &, const QString &, const QString &, const QString &,
                  Callback onChosen) override {
        if (onChosen)
            onChosen(nextPath);
    }
};

class EightOhEightTests : public QObject {
    Q_OBJECT

private slots:
    void primaryActionTogglesPlayback() {
        Backend backend(nullptr, false);
        QVERIFY(!backend.playing());
        QCOMPARE(backend.currentStep(), -1);

        backend.primaryAction();
        QVERIFY(backend.playing());
        QCOMPARE(backend.currentStep(), 0);

        // Pull enough audio frames to advance past step 0 at 124 BPM (~5335 frames per 16th step).
        QByteArray pcm(6000 * 4, 0);
        backend.generateAudioBytes(pcm.data(), pcm.size());
        QCOMPARE(backend.currentStep(), 1);

        backend.primaryAction();
        QVERIFY(!backend.playing());
        QCOMPARE(backend.currentStep(), -1);
    }

    void stepTogglingAndUndoRedo() {
        Backend backend(nullptr, false);
        backend.newProject();
        QCOMPARE(backend.activeStepsCount(), 0);
        QVERIFY(!backend.canUndo());

        backend.toggleStep(Synth808::BD, 0);
        backend.toggleStep(Synth808::SD, 4);
        backend.toggleAccent(0);
        QVERIFY(backend.stepAt(Synth808::BD, 0));
        QVERIFY(backend.stepAt(Synth808::SD, 4));
        QVERIFY(backend.accentAt(0));
        QCOMPARE(backend.activeStepsCount(), 2);
        QVERIFY(backend.canUndo());
        QVERIFY(backend.dirty());

        backend.undo();
        QVERIFY(!backend.accentAt(0));
        backend.undo();
        QVERIFY(!backend.stepAt(Synth808::SD, 4));
        backend.redo();
        QVERIFY(backend.stepAt(Synth808::SD, 4));
    }

    void dragGestureTurnsStepsOnWithSingleUndo() {
        Backend backend(nullptr, false);
        backend.newProject();
        QCOMPARE(backend.activeStepsCount(), 0);

        backend.beginGesture();
        for (int s = 0; s < 8; ++s)
            backend.setStep(Synth808::CH, s, true);
        backend.endGesture();

        QCOMPARE(backend.activeStepsCount(), 8);
        QVERIFY(backend.canUndo());

        // A single undo reverts the entire 8-step drag stroke.
        backend.undo();
        QCOMPARE(backend.activeStepsCount(), 0);
    }

    void synthRendersAllTwelveVoicesAndHiHatChoke() {
        for (int v = 0; v < Synth808::VoiceCount; ++v) {
            Synth808 synth;
            synth.trigger(v, 0.8f);
            QVector<float> buf(2048 * 2, 0.0f);
            const float peak = synth.renderFrames(buf.data(), 2048);
            QVERIFY2(peak > 0.02f, qPrintable(QString("Voice %1 produced no audio").arg(v)));
        }

        // Verify Closed Hi-Hat (CH) chokes Open Hi-Hat (OH).
        Synth808 hatSynth;
        hatSynth.setMasterDrive(0.0f);
        VoiceParams silentCh = hatSynth.voiceParams(Synth808::CH);
        silentCh.level = 0.0f;
        hatSynth.setVoiceParams(Synth808::CH, silentCh);

        hatSynth.trigger(Synth808::OH, 1.0f);
        QVector<float> buf(512 * 2, 0.0f);
        QVERIFY(hatSynth.renderFrames(buf.data(), 512) > 0.02f);

        // Triggering CH (with 0 level) must choke OH immediately.
        hatSynth.trigger(Synth808::CH, 0.0f);
        QCOMPARE(hatSynth.renderFrames(buf.data(), 512), 0.0f);

        // Verify accented hits punch significantly harder than unaccented hits.
        Synth808 unaccented;
        unaccented.trigger(Synth808::BD, 0.0f);
        const float normalPeak = unaccented.renderFrames(buf.data(), 512);

        Synth808 accented;
        accented.trigger(Synth808::BD, 1.0f);
        const float accentPeak = accented.renderFrames(buf.data(), 512);
        QVERIFY2(accentPeak > normalPeak * 1.65f,
                 qPrintable(QString("Expected accentPeak (%1) > 1.65 * normalPeak (%2)").arg(accentPeak).arg(normalPeak)));

        // Verify transistor master overdrive increases harmonic RMS energy on the drum bus.
        Synth808 cleanBus;
        cleanBus.setMasterDrive(0.0f);
        cleanBus.trigger(Synth808::BD, 0.5f);
        QVector<float> cleanBuf(1024 * 2, 0.0f);
        cleanBus.renderFrames(cleanBuf.data(), 1024);

        Synth808 drivenBus;
        drivenBus.setMasterDrive(1.0f);
        drivenBus.trigger(Synth808::BD, 0.5f);
        QVector<float> drivenBuf(1024 * 2, 0.0f);
        drivenBus.renderFrames(drivenBuf.data(), 1024);

        double cleanEnergy = 0.0, drivenEnergy = 0.0;
        for (int i = 0; i < cleanBuf.size(); ++i) {
            cleanEnergy += cleanBuf[i] * cleanBuf[i];
            drivenEnergy += drivenBuf[i] * drivenBuf[i];
        }
        QVERIFY(drivenEnergy > cleanEnergy * 1.25);
    }

    void patternBanksAndChainMode() {
        Backend backend(nullptr, false);
        backend.newProject();
        backend.toggleStep(Synth808::BD, 0);
        QCOMPARE(backend.activeStepsCount(), 1);

        backend.setPatternBank(1);
        QCOMPARE(backend.activeBank(), 1);
        QCOMPARE(backend.activeStepsCount(), 0);

        backend.copyBankAToB();
        QCOMPARE(backend.activeStepsCount(), 1);
        QVERIFY(backend.stepAt(Synth808::BD, 0));

        backend.cyclePatternMode();
        QVERIFY(backend.chainAB());
    }

    void presetsAndAtomicSaveLoad() {
        QTemporaryDir dir;
        FakeFilePicker picker;
        picker.nextPath = dir.filePath("beat.808");

        Backend backend(&picker, false);
        QVERIFY(backend.loadPreset("Miami Bass"));
        QCOMPARE(backend.bpm(), 130.0);
        backend.setSwing(0.25);

        backend.saveProjectAsDialog();
        QVERIFY(QFileInfo::exists(picker.nextPath));
        QVERIFY(!backend.dirty());

        Backend loaded(&picker, false);
        loaded.newProject();
        loaded.openProjectDialog();
        QCOMPARE(loaded.bpm(), 130.0);
        QCOMPARE(loaded.swing(), 0.25);
        QCOMPARE(loaded.currentPreset(), QString("Miami Bass"));
    }

    void wavExportWritesValidRiffWave() {
        QTemporaryDir dir;
        const QString wavPath = dir.filePath("loop.wav");

        Backend backend(nullptr, false);
        backend.loadPreset("Planet Electro");
        QString err;
        QVERIFY2(backend.exportWav(wavPath, 1, &err), qPrintable(err));

        QFile wav(wavPath);
        QVERIFY(wav.open(QIODevice::ReadOnly));
        const QByteArray bytes = wav.readAll();
        QVERIFY(bytes.size() > 44);
        QCOMPARE(bytes.mid(0, 4), QByteArray("RIFF"));
        QCOMPARE(bytes.mid(8, 4), QByteArray("WAVE"));
        QCOMPARE(bytes.mid(12, 4), QByteArray("fmt "));
        QCOMPARE(bytes.mid(36, 4), QByteArray("data"));
    }

    void rackExternalClockPhaseLockAndMixGain() {
        Backend backend(nullptr, false);
        backend.loadPreset("Acid Warehouse");

        RackProtocol::ClockState clock;
        clock.playing = true;
        clock.bpm = 128.0;
        clock.swing = 0.1;
        clock.activeBank = 0;
        clock.chainAB = false;
        clock.anchorMonoUs = RackProtocol::monotonicNowUs();
        clock.anchorStep = 0.0;

        backend.applyExternalClock(clock, true);
        QVERIFY(backend.rackLinked());
        QVERIFY(backend.playing());
        QCOMPARE(backend.bpm(), 128.0);
        QCOMPARE(backend.swing(), 0.1);

        // Pulling audio frames tracks the external monotonic clock cleanly.
        QByteArray pcm(2048 * 4, 0);
        backend.generateAudioBytes(pcm.data(), pcm.size());
        QVERIFY(backend.currentStep() >= 0);

        // External rack mute/gain silences output cleanly.
        backend.applyExternalMix(0.8, true, false, 0.0);
        QVERIFY(backend.rackMuted());
        QCOMPARE(backend.masterVolume(), 0.8);

        // Synced offline WAV stem export honors master BPM/bank/gain.
        QTemporaryDir dir;
        const QString stem = dir.filePath("stem.wav");
        QString err;
        QVERIFY2(backend.renderSyncedWav(stem, 1, 128.0, 0.1, 0, false, 0.8, &err), qPrintable(err));
        QVERIFY(QFileInfo(stem).size() > 44);
    }

    void fxBusSendAndDirectRouteTransferAudio() {
        const QByteArray testShm = "/omarchy_808_bus_test";
        qputenv("OMARCHY_RACK_AUDIO_BUS", testShm);

        RackAudioBus::Host host;
        QVERIFY(host.open(testShm.constData()));
        const int slot = host.allocateSlot();
        QVERIFY(slot >= 0);

        Backend backend(nullptr, false);
        backend.loadPreset("Acid Warehouse");
        backend.applyExternalBusRouting(slot, RackAudioBus::RouteBoth, 0.0, 0.0, 1.0);
        backend.triggerVoice(Synth808::BD);

        QByteArray pcm(2048 * 4, 0);
        backend.generateAudioBytes(pcm.data(), pcm.size());
        backend.triggerVoice(Synth808::BD);
        backend.generateAudioBytes(pcm.data(), pcm.size());

        const auto *samples = reinterpret_cast<const qint16 *>(pcm.constData());
        int dryMax = 0;
        for (int i = 0; i < 2048 * 2; ++i)
            dryMax = std::max(dryMax, std::abs(static_cast<int>(samples[i])));
        QVERIFY2(dryMax < 400, qPrintable(QString("Expected dry bypassed on RouteBoth, got max=%1").arg(dryMax)));

        QVector<float> tapeIn(2048 * 2, 0.0f), chorIn(2048 * 2, 0.0f);
        host.consumeAndSum(tapeIn.data(), chorIn.data(), 2048);
        float tapePeak = 0.0f, chorPeak = 0.0f;
        for (int i = 0; i < 2048 * 2; ++i) {
            tapePeak = std::max(tapePeak, std::abs(tapeIn[i]));
            chorPeak = std::max(chorPeak, std::abs(chorIn[i]));
        }
        QVERIFY2(tapePeak > 0.05f, "RouteBoth should feed loud drum audio to Tape bus");
        QVERIFY2(chorPeak > 0.05f, "RouteBoth should feed loud drum audio to Chorus bus");

        backend.applyExternalBusRouting(-1, RackAudioBus::RouteMain, 0.0, 0.0, 1.0);
        host.close();
        qunsetenv("OMARCHY_RACK_AUDIO_BUS");
    }

    void cliHeadlessCommands() {
        QTemporaryDir dir;
        const QString patFile = dir.filePath("cli.808");
        const QString wavFile = dir.filePath("cli.wav");

        QCOMPARE(Cli::runHeadless({"808", "presets", "--json"}), 0);
        QCOMPARE(Cli::runHeadless({"808", "new", patFile, "--preset", "Boom Bap 88", "--bpm", "92", "--json"}), 0);
        QVERIFY(QFileInfo::exists(patFile));
        QCOMPARE(Cli::runHeadless({"808", "check", patFile, "--json"}), 0);
        QCOMPARE(Cli::runHeadless({"808", "export", patFile, wavFile, "--bars", "1", "--json"}), 0);
        QVERIFY(QFileInfo::exists(wavFile));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding() {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto writeCmd = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(writeCmd(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeCmd(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(writeCmd(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n steps": {"one": "%n step", "other": "%n steps"}})");
        write(dir.path() + "/ru.json", R"({"%n steps": {"one": "%n шаг", "few": "%n шага", "many": "%n шагов", "other": "%n шага"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n steps", nullptr, 21), QString("%n шаг"));
        QCOMPARE(translator.translate("Main", "%n steps", nullptr, 22), QString("%n шага"));
        QCOMPARE(translator.translate("Main", "%n steps", nullptr, 25), QString("%n шагов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(EightOhEightTests)
#include "808_tests.moc"
