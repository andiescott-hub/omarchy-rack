// rack — modular studio orchestrator & master clock for Omarchy instruments.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTimer>
#include <QUrl>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

#include "backend.h"
#include "cli.h"
#include "theme.h"
#include "translator.h"

namespace {
int g_sigPipe[2] = {-1, -1};
void handleTermSignal(int) {
    if (g_sigPipe[0] >= 0) {
        const char b = 1;
        const ssize_t ignored = ::write(g_sigPipe[0], &b, 1);
        (void)ignored;
    }
}
} // namespace

int main(int argc, char *argv[]) {
    if (Cli::isHeadlessCommand(argc, argv)) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication app(argc, argv);
        app.setApplicationName("rack");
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

    QGuiApplication app(argc, argv);
    app.setApplicationName("rack");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("rack");
    app.setWindowIcon(QIcon::fromTheme("rack"));

    QSocketNotifier *sigNotifier = nullptr;
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_sigPipe) == 0) {
        std::signal(SIGTERM, handleTermSignal);
        std::signal(SIGINT, handleTermSignal);
        sigNotifier = new QSocketNotifier(g_sigPipe[1], QSocketNotifier::Read, &app);
        QObject::connect(sigNotifier, &QSocketNotifier::activated, &app, [&app](int) {
            char b = 0;
            const ssize_t ignored = ::read(g_sigPipe[1], &b, 1);
            (void)ignored;
            app.quit();
        });
    }

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    const QStringList args = app.arguments();
    QString screenshotPath;
    QString initialFile;
    int shotW = 0;
    int shotH = 0;
    bool demoMode = false;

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
        if (args[i] == "--demo") {
            demoMode = true;
            continue;
        }
        if (!args[i].startsWith('-') && initialFile.isEmpty())
            initialFile = args[i];
    }

    Theme theme(screenshotMode ? QStringLiteral("/nonexistent") : QString());
    Backend backend(nullptr, !screenshotMode,
                    screenshotMode ? QStringLiteral("/nonexistent") : QString());

    if (!initialFile.isEmpty() && QFileInfo::exists(initialFile))
        backend.loadSessionFile(initialFile);

    if (demoMode) {
        ConnectedInstrument drums;
        drums.busName = "mock:808";
        drums.appId = "808";
        drums.displayName = "808";
        drums.kind = "drums";
        drums.accentColor = "#FB8C00";
        drums.pid = 8080;
        drums.preset = "Acid Warehouse";
        drums.volume = 0.88;
        drums.peakLevel = 0.72;
        drums.tileWidth = 740;
        drums.tileHeight = 520;
        drums.workspaceId = 3;
        drums.sendTape = 0.28;
        drums.sendChorus = 0.0;
        drums.windowFocused = true;
        backend.injectMockInstrument(drums);

        ConnectedInstrument bass;
        bass.busName = "mock:303";
        bass.appId = "303";
        bass.displayName = "303";
        bass.kind = "bass";
        bass.accentColor = "#00E5FF";
        bass.pid = 3030;
        bass.preset = "Phuture Squelch";
        bass.volume = 0.82;
        bass.peakLevel = 0.58;
        bass.tileWidth = 740;
        bass.tileHeight = 520;
        bass.workspaceId = 3;
        bass.sendTape = 0.55;
        bass.sendChorus = 0.42;
        backend.injectMockInstrument(bass);

        backend.setDemoBusPeaks(0.64, 0.48);
        backend.setBpm(128.0);
        backend.setSwing(0.10);
        backend.setRootNote(9);
        backend.setScale("minor");
        backend.start();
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
        QTimer::singleShot(160, &app, [window, screenshotPath, &app] {
            const QImage img = window->grabWindow();
            img.save(screenshotPath);
            window->setProperty("pendingConfirmAction", QStringLiteral("force_quit"));
            app.quit();
        });
    }

    return app.exec();
}
