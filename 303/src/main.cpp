// 303 — Analog acid bassline synthesizer for Omarchy.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    if (Cli::isHeadlessCommand(argc, argv)) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication app(argc, argv);
        app.setApplicationName("303");
        app.setApplicationVersion("0.1.0");
        return Cli::runHeadless(app.arguments());
    }

    bool screenshotMode = false;
    for (int i = 1; i < argc; ++i) {
        if (QString::fromUtf8(argv[i]) == "--screenshot") {
            qputenv("QT_QPA_PLATFORM", "offscreen");
            screenshotMode = true;
            break;
        }
    }

    if (qEnvironmentVariableIsEmpty("QT_AUDIO_BACKEND"))
        qputenv("QT_AUDIO_BACKEND", "pulseaudio");

    QGuiApplication app(argc, argv);
    app.setApplicationName("303");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("303");
    app.setWindowIcon(QIcon::fromTheme("303"));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    const QStringList args = app.arguments();
    QString screenshotPath;
    QString initialFile;
    int shotW = 0;
    int shotH = 0;
    bool demoLinked = false;
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "open") continue;
        if (args[i] == "--screenshot" && i + 1 < args.size()) { screenshotPath = args[++i]; continue; }
        if (args[i] == "--width" && i + 1 < args.size()) { shotW = args[++i].toInt(); continue; }
        if (args[i] == "--height" && i + 1 < args.size()) { shotH = args[++i].toInt(); continue; }
        if (args[i] == "--linked-demo") { demoLinked = true; continue; }
        if (!args[i].startsWith('-') && initialFile.isEmpty()) initialFile = args[i];
    }

    Theme theme(screenshotMode ? QStringLiteral("/nonexistent") : QString());
    Backend backend(nullptr, !screenshotMode);
    if (!initialFile.isEmpty()) {
        if (QFileInfo::exists(initialFile)) backend.loadFile(initialFile);
        else backend.loadPreset(initialFile);
    }
    if (demoLinked) {
        RackProtocol::ClockState demoClock;
        demoClock.playing = true;
        demoClock.bpm = 128.0;
        demoClock.swing = 0.08;
        demoClock.rootNote = 9;
        demoClock.scale = QStringLiteral("minor");
        demoClock.anchorMonoUs = RackProtocol::monotonicNowUs();
        backend.applyExternalClock(demoClock, true);
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!screenshotPath.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        if (!window) return 1;
        if (shotW > 0) window->setWidth(shotW);
        if (shotH > 0) window->setHeight(shotH);
        QTimer::singleShot(140, &app, [window, screenshotPath, &app] {
            const QImage img = window->grabWindow();
            img.save(screenshotPath);
            window->setProperty("pendingConfirmAction", QStringLiteral("force_quit"));
            app.quit();
        });
    }

    return app.exec();
}
