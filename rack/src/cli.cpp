#include "cli.h"
#include "backend.h"
#include "rackprotocol.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>

namespace {

const char *kBundledSkill = R"SKILL(---
name: rack
description: Orchestrate Omarchy modular instruments (808, 303, and RackLink instruments) with master clock sync, Hyprland tile integration, and `.rack` sessions.
---

# rack — Omarchy Modular Studio Orchestrator

`rack` is the top-layer master clock, live mixer, and session hub for Omarchy's modular musical instruments. Any instrument implementing the `org.omarchy.Rack` D-Bus protocol (such as `808` and `303`) auto-connects on launch and phase-locks to `rack`'s monotonic clock.

## Headless Commands

- `rack new <session.rack> [--bpm <bpm>] [--key <note>] [--scale <scale>] [--json]` — Create a new `.rack` session file.
- `rack check <session.rack> [--json]` — Validate a `.rack` session file and print its tempo, key, scale, and instruments.
- `rack status [--json]` — Check whether a live `rack` hub is running on session D-Bus.
- `rack open [session.rack]` — Open the interactive rack console.
)SKILL";

int writeJsonOrText(bool json, const QJsonObject &obj, const QString &text, bool ok = true) {
    QTextStream out(ok ? stdout : stderr);
    if (json)
        out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
    else
        out << text << "\n";
    return ok ? 0 : 1;
}

} // namespace

bool Cli::isHeadlessCommand(int argc, char *argv[]) {
    if (argc < 2)
        return false;
    const QString cmd = QString::fromUtf8(argv[1]);
    return cmd == "new" || cmd == "check" || cmd == "status" || cmd == "skill" ||
           cmd == "help" || cmd == "-h" || cmd == "--help" || cmd == "-v" || cmd == "--version";
}

void Cli::printHelp() {
    QTextStream out(stdout);
    out << "Usage: rack [options] [session.rack]\n"
        << "Modular studio orchestrator & master clock for Omarchy instruments.\n\n"
        << "GUI:\n"
        << "  open [session.rack]                           Open the rack window\n\n"
        << "Commands that need no display:\n"
        << "  new <session.rack> [--bpm N] [--key A]        Create a .rack session file\n"
        << "  check <session.rack> [--json]                 Validate a .rack session file\n"
        << "  status [--json]                               Check live D-Bus hub status\n"
        << "  skill [install]                               Print or install the agent skill\n\n"
        << "Options:\n"
        << "  -h, --help                                    Show this help\n"
        << "  -v, --version                                 Show version\n"
        << "  --screenshot <file.png> [--width W --height H --demo]\n";
}

int Cli::runHeadless(const QStringList &args) {
    if (args.size() < 2)
        return 1;

    const QString cmd = args[1];
    const bool json = args.contains("--json");

    if (cmd == "help" || cmd == "-h" || cmd == "--help") {
        printHelp();
        return 0;
    }
    if (cmd == "-v" || cmd == "--version") {
        QTextStream(stdout) << "rack 0.1.0\n";
        return 0;
    }

    if (cmd == "skill") {
        if (args.size() >= 3 && args[2] == "install") {
            const QString path = QDir::homePath() + "/.gemini/config/skills/rack/SKILL.md";
            QDir().mkpath(QFileInfo(path).absolutePath());
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(kBundledSkill) < 0 || !file.commit()) {
                QTextStream(stderr) << "Error: could not write " << path << "\n";
                return 1;
            }
            QTextStream(stdout) << "Installed skill to " << path << "\n";
            return 0;
        }
        QTextStream(stdout) << kBundledSkill;
        return 0;
    }

    if (cmd == "status") {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bool running = false;
        if (bus.isConnected()) {
            QDBusInterface iface(QString::fromLatin1(RackProtocol::kService),
                                 QString::fromLatin1(RackProtocol::kHubPath),
                                 QString::fromLatin1(RackProtocol::kHubInterface), bus);
            running = iface.isValid();
        }
        return writeJsonOrText(json, {{"ok", true}, {"running", running},
                                      {"service", QString::fromLatin1(RackProtocol::kService)}},
                               running ? QStringLiteral("rack hub is active on session D-Bus")
                                       : QStringLiteral("rack hub is not running"),
                               true);
    }

    Backend backend(nullptr, false, QStringLiteral("/nonexistent"));

    if (cmd == "new") {
        QString target;
        double bpm = 124.0;
        QString keyName = "A";
        QString scale = "minor";
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") continue;
            if (args[i] == "--bpm" && i + 1 < args.size()) {
                bpm = args[++i].toDouble();
            } else if (args[i] == "--key" && i + 1 < args.size()) {
                keyName = args[++i].toUpper();
            } else if (args[i] == "--scale" && i + 1 < args.size()) {
                scale = args[++i].toLower();
            } else if (!args[i].startsWith('-') && target.isEmpty()) {
                target = args[i];
            }
        }
        if (target.isEmpty())
            return writeJsonOrText(json, {{"ok", false}, {"error", "Missing output .rack path"}},
                                   "Error: missing output .rack path", false);

        backend.setBpm(bpm);
        const int noteIdx = RackProtocol::noteNames().indexOf(keyName);
        if (noteIdx >= 0)
            backend.setRootNote(noteIdx);
        backend.setScale(scale);

        QString err;
        if (!backend.saveSessionFile(target, &err))
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);

        return writeJsonOrText(json, {{"ok", true}, {"path", target}, {"bpm", backend.bpm()},
                                      {"key", backend.keySignature()}},
                               QString("Created %1 (%2 BPM, %3)")
                                   .arg(target)
                                   .arg(backend.bpm(), 0, 'f', 1)
                                   .arg(backend.keySignature()),
                               true);
    }

    if (cmd == "check") {
        QString target;
        for (int i = 2; i < args.size(); ++i) {
            if (!args[i].startsWith('-') && target.isEmpty())
                target = args[i];
        }
        if (target.isEmpty())
            return writeJsonOrText(json, {{"ok", false}, {"error", "Missing session .rack path"}},
                                   "Error: missing session .rack path", false);

        QString err;
        if (!backend.loadSessionFile(target, &err))
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);

        return writeJsonOrText(json, {{"ok", true}, {"path", target}, {"name", backend.sessionName()},
                                      {"bpm", backend.bpm()}, {"swing", backend.swing()},
                                      {"key", backend.keySignature()}},
                               QString("%1: %2 BPM, swing %3%, %4")
                                   .arg(backend.sessionName())
                                   .arg(backend.bpm(), 0, 'f', 1)
                                   .arg(backend.swing() * 100.0, 0, 'f', 0)
                                   .arg(backend.keySignature()),
                               true);
    }

    return writeJsonOrText(json, {{"ok", false}, {"error", "Unknown command: " + cmd}},
                           "Error: unknown command " + cmd, false);
}
