// 808 — Roland TR-808 drum machine replica for Omarchy.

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
        app.setApplicationName("808");
        app.setApplicationVersion("0.1.0");
        return Cli::runHeadless(app.arguments());
    }

    for (int i = 1; i < argc; ++i) {
        if (QString::fromUtf8(argv[i]) == "--screenshot") {
            qputenv("QT_QPA_PLATFORM", "offscreen");
            break;
        }
    }

    // Use PulseAudio (pipewire-pulse) so streams advertise stereo FL/FR channels,
    // carry application.name="808", and can be routed across Headphones and USB-C sinks.
    if (qEnvironmentVariableIsEmpty("QT_AUDIO_BACKEND"))
        qputenv("QT_AUDIO_BACKEND", "pulseaudio");

    QGuiApplication app(argc, argv);
    app.setApplicationName("808");
    app.setApplicationVersion("0.1.0");

    // Matches the window to 808.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("808");
    app.setWindowIcon(QIcon::fromTheme("808"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    const QStringList args = app.arguments();
    QString screenshotPath;
    QString initialFile;
    int shotW = 0;
    int shotH = 0;
    bool demoLinked = false;
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "open")
            continue;
        if (args[i] == "--screenshot" && i + 1 < args.size()) {
            screenshotPath = args[++i];
            continue;
        }
        if (args[i] == "--width" && i + 1 < args.size()) {
            shotW = args[++i].toInt();
            continue;
        }
        if (args[i] == "--height" && i + 1 < args.size()) {
            shotH = args[++i].toInt();
            continue;
        }
        if (args[i] == "--linked-demo") {
            demoLinked = true;
            continue;
        }
        if (!args[i].startsWith('-') && initialFile.isEmpty())
            initialFile = args[i];
    }

    Theme theme(screenshotPath.isEmpty() ? QString() : QStringLiteral("/nonexistent"));
    Backend backend(nullptr, screenshotPath.isEmpty());
    if (!initialFile.isEmpty()) {
        if (QFileInfo::exists(initialFile))
            backend.loadFile(initialFile);
        else
            backend.loadPreset(initialFile);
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
        if (!window)
            return 1;
        if (shotW > 0)
            window->setWidth(shotW);
        if (shotH > 0)
            window->setHeight(shotH);
        QTimer::singleShot(140, &app, [window, screenshotPath, &app] {
            const QImage img = window->grabWindow();
            img.save(screenshotPath);
            window->setProperty("pendingConfirmAction", QStringLiteral("force_quit"));
            app.quit();
        });
    }

    return app.exec();
}
