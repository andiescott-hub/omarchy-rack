#include "cli.h"
#include "backend.h"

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
name: 808
description: Drive the Omarchy 808 drum machine from the command line to create, inspect, and export TR-808 patterns to WAV.
---

# 808 — TR-808 Drum Machine CLI

`808` is an analog-modeled Roland TR-808 drum machine for Omarchy.

## Headless Commands

- `808 presets [--json]` — List built-in TR-808 patterns.
- `808 new <file.808> [--preset <name>] [--bpm <bpm>] [--json]` — Create a new `.808` pattern file.
- `808 check <file.808> [--json]` — Validate a `.808` pattern file and report tempo, swing, and step counts.
- `808 export <file.808|preset> <output.wav> [--bars <n>] [--json]` — Render a pattern or preset to a 44.1 kHz 16-bit stereo WAV file.
- `808 open [file.808]` — Open the interactive desktop drum machine.
)SKILL";

int writeJsonOrText(bool json, const QJsonObject &obj, const QString &text, bool ok = true) {
    QTextStream out(ok ? stdout : stderr);
    if (json) {
        out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
    } else {
        out << text << "\n";
    }
    return ok ? 0 : 1;
}

} // namespace

bool Cli::isHeadlessCommand(int argc, char *argv[]) {
    if (argc < 2)
        return false;
    const QString cmd = QString::fromUtf8(argv[1]);
    return cmd == "new" || cmd == "check" || cmd == "export" || cmd == "presets" || cmd == "skill" ||
           cmd == "help" || cmd == "-h" || cmd == "--help" || cmd == "-v" || cmd == "--version";
}

void Cli::printHelp() {
    QTextStream out(stdout);
    out << "Usage: 808 [options] [pattern.808]\n"
        << "Roland TR-808 rhythm composer replica for Omarchy.\n\n"
        << "GUI:\n"
        << "  open [pattern.808]                    Open the drum machine window\n\n"
        << "Commands that need no display:\n"
        << "  new <pattern.808> [--preset <name>]   Create a pattern file\n"
        << "  check <pattern.808> [--json]          Validate and summarize a pattern file\n"
        << "  export <pattern|preset> <out.wav>     Render stereo 44.1 kHz WAV audio\n"
        << "  presets [--json]                      List built-in 808 presets\n"
        << "  skill [install]                       Print or install the agent skill\n\n"
        << "Options:\n"
        << "  -h, --help                            Show this help\n"
        << "  -v, --version                         Show version\n"
        << "  --screenshot <file.png>               Render window to PNG and exit\n";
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
        QTextStream(stdout) << "808 0.1.0\n";
        return 0;
    }

    if (cmd == "skill") {
        if (args.size() >= 3 && args[2] == "install") {
            const QString path = QDir::homePath() + "/.gemini/config/skills/808/SKILL.md";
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

    Backend backend(nullptr, false);

    if (cmd == "presets") {
        const QStringList names = backend.presetNames();
        QJsonArray arr;
        for (const QString &n : names)
            arr.append(n);
        return writeJsonOrText(json, {{"ok", true}, {"presets", arr}}, names.join("\n"), true);
    }

    if (cmd == "new") {
        QString target;
        QString preset = "Planet Electro";
        double bpm = -1.0;
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") continue;
            if (args[i] == "--preset" && i + 1 < args.size()) {
                preset = args[++i];
            } else if (args[i] == "--bpm" && i + 1 < args.size()) {
                bpm = args[++i].toDouble();
            } else if (!args[i].startsWith('-') && target.isEmpty()) {
                target = args[i];
            }
        }
        if (target.isEmpty()) {
            return writeJsonOrText(json, {{"ok", false}, {"error", "Missing output .808 file path"}},
                                   "Error: missing output .808 file path", false);
        }
        if (!backend.loadPreset(preset)) {
            return writeJsonOrText(json, {{"ok", false}, {"error", "Unknown preset: " + preset}},
                                   "Error: unknown preset: " + preset, false);
        }
        if (bpm > 0.0)
            backend.setBpm(bpm);
        QString err;
        if (!backend.saveFile(target, &err)) {
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        }
        return writeJsonOrText(json,
                               {{"ok", true}, {"path", QFileInfo(target).absoluteFilePath()}, {"preset", preset}, {"bpm", backend.bpm()}},
                               "Created " + target, true);
    }

    if (cmd == "check") {
        QString source;
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] != "--json" && !args[i].startsWith('-')) {
                source = args[i];
                break;
            }
        }
        if (source.isEmpty()) {
            return writeJsonOrText(json, {{"ok", false}, {"error", "Missing pattern file path"}},
                                   "Error: missing pattern file path", false);
        }
        QString err;
        if (!backend.loadFile(source, &err)) {
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        }
        QJsonObject summary{
            {"ok", true},
            {"name", backend.currentPreset()},
            {"bpm", backend.bpm()},
            {"swing", backend.swing()},
            {"activeSteps", backend.activeStepsCount()}
        };
        return writeJsonOrText(
            json, summary,
            QString("OK: %1 (%2 BPM, %3 active steps)").arg(backend.currentPreset()).arg(backend.bpm()).arg(backend.activeStepsCount()),
            true);
    }

    if (cmd == "export") {
        QString source;
        QString output;
        int bars = 2;
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") continue;
            if (args[i] == "--bars" && i + 1 < args.size()) {
                bars = args[++i].toInt();
            } else if (!args[i].startsWith('-')) {
                if (source.isEmpty())
                    source = args[i];
                else if (output.isEmpty())
                    output = args[i];
            }
        }
        if (source.isEmpty() || output.isEmpty()) {
            return writeJsonOrText(json, {{"ok", false}, {"error", "Usage: 808 export <pattern.808|preset> <output.wav>"}},
                                   "Error: Usage: 808 export <pattern.808|preset> <output.wav>", false);
        }
        QString err;
        if (QFileInfo::exists(source)) {
            if (!backend.loadFile(source, &err)) {
                return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
            }
        } else if (!backend.loadPreset(source)) {
            return writeJsonOrText(json, {{"ok", false}, {"error", "Pattern file or preset not found: " + source}},
                                   "Error: pattern file or preset not found: " + source, false);
        }

        if (!backend.exportWav(output, bars, &err)) {
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        }
        return writeJsonOrText(json,
                               {{"ok", true}, {"output", QFileInfo(output).absoluteFilePath()}, {"bars", bars}, {"bpm", backend.bpm()}},
                               "Exported " + output, true);
    }

    return 1;
}
