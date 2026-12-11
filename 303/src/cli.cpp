#include "cli.h"
#include "backend.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>

namespace {

const char *kBundledSkill = R"SKILL(---
name: 303
description: Drive the Omarchy 303 acid bassline synthesizer from the command line to create, inspect, and export TB-303 patterns to WAV.
---

# 303 — Acid Bassline Synth CLI

`303` is a real-time analog-modeled TB-303 acid bassline synthesizer for Omarchy with RackLink auto-sync to `rack`.

## Headless Commands

- `303 presets [--json]` — List built-in acid bassline presets.
- `303 new <file.303> [--preset <name>] [--bpm <bpm>] [--json]` — Create a `.303` pattern file.
- `303 check <file.303> [--json]` — Validate a `.303` pattern file.
- `303 export <file.303|preset> <out.wav> [--bars <n>] [--json]` — Render stereo 44.1 kHz WAV audio.
- `303 open [file.303]` — Open the interactive acid bassline synthesizer.
)SKILL";

int writeJsonOrText(bool json, const QJsonObject &obj, const QString &text, bool ok = true) {
    QTextStream out(ok ? stdout : stderr);
    if (json) out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << "\n";
    else out << text << "\n";
    return ok ? 0 : 1;
}

} // namespace

bool Cli::isHeadlessCommand(int argc, char *argv[]) {
    if (argc < 2) return false;
    const QString cmd = QString::fromUtf8(argv[1]);
    return cmd == "new" || cmd == "check" || cmd == "export" || cmd == "presets" || cmd == "skill" ||
           cmd == "help" || cmd == "-h" || cmd == "--help" || cmd == "-v" || cmd == "--version";
}

void Cli::printHelp() {
    QTextStream out(stdout);
    out << "Usage: 303 [options] [pattern.303]\n"
        << "Analog-modeled acid bassline synthesizer for Omarchy.\n\n"
        << "GUI:\n"
        << "  open [pattern.303]                    Open the bassline synth window\n\n"
        << "Commands that need no display:\n"
        << "  new <pattern.303> [--preset <name>]   Create a pattern file\n"
        << "  check <pattern.303> [--json]          Validate and summarize a pattern file\n"
        << "  export <pattern|preset> <out.wav>     Render stereo 44.1 kHz WAV audio\n"
        << "  presets [--json]                      List built-in 303 presets\n"
        << "  skill [install]                       Print or install the agent skill\n";
}

int Cli::runHeadless(const QStringList &args) {
    if (args.size() < 2) return 1;
    const QString cmd = args[1];
    const bool json = args.contains("--json");

    if (cmd == "help" || cmd == "-h" || cmd == "--help") { printHelp(); return 0; }
    if (cmd == "-v" || cmd == "--version") { QTextStream(stdout) << "303 0.1.0\n"; return 0; }

    if (cmd == "skill") {
        if (args.size() >= 3 && args[2] == "install") {
            const QString path = QDir::homePath() + "/.gemini/config/skills/303/SKILL.md";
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
        for (const QString &n : names) arr.append(n);
        return writeJsonOrText(json, {{"ok", true}, {"presets", arr}}, names.join("\n"), true);
    }

    if (cmd == "new") {
        QString target;
        QString preset = "Acid Warehouse";
        double bpm = -1.0;
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") continue;
            if (args[i] == "--preset" && i + 1 < args.size()) preset = args[++i];
            else if (args[i] == "--bpm" && i + 1 < args.size()) bpm = args[++i].toDouble();
            else if (!args[i].startsWith('-') && target.isEmpty()) target = args[i];
        }
        if (target.isEmpty())
            return writeJsonOrText(json, {{"ok", false}, {"error", "Missing output .303 path"}}, "Error: missing path", false);
        if (!backend.loadPreset(preset))
            return writeJsonOrText(json, {{"ok", false}, {"error", "Unknown preset: " + preset}}, "Error: unknown preset", false);
        if (bpm > 0.0) backend.setBpm(bpm);
        QString err;
        if (!backend.saveFile(target, &err))
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        return writeJsonOrText(json, {{"ok", true}, {"path", target}, {"preset", backend.currentPreset()}, {"bpm", backend.bpm()}},
                               QString("Created %1 (%2 @ %3 BPM)").arg(target, backend.currentPreset()).arg(backend.bpm(), 0, 'f', 1), true);
    }

    if (cmd == "check") {
        QString target;
        for (int i = 2; i < args.size(); ++i)
            if (!args[i].startsWith('-') && target.isEmpty()) target = args[i];
        if (target.isEmpty())
            return writeJsonOrText(json, {{"ok", false}, {"error", "Missing .303 path"}}, "Error: missing path", false);
        QString err;
        if (!backend.loadFile(target, &err))
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        return writeJsonOrText(json, {{"ok", true}, {"name", backend.currentPreset()}, {"bpm", backend.bpm()},
                                      {"key", backend.keySignature()}, {"activeSteps", backend.activeStepsCount()}},
                               QString("%1: %2 BPM, %3, %4 steps").arg(backend.currentPreset()).arg(backend.bpm(), 0, 'f', 1)
                                   .arg(backend.keySignature()).arg(backend.activeStepsCount()), true);
    }

    if (cmd == "export") {
        QString source, output;
        int bars = 2;
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") continue;
            if (args[i] == "--bars" && i + 1 < args.size()) bars = args[++i].toInt();
            else if (!args[i].startsWith('-')) {
                if (source.isEmpty()) source = args[i];
                else if (output.isEmpty()) output = args[i];
            }
        }
        if (source.isEmpty() || output.isEmpty())
            return writeJsonOrText(json, {{"ok", false}, {"error", "Usage: 303 export <file|preset> <out.wav>"}},
                                   "Error: missing arguments", false);
        QString err;
        if (QFileInfo::exists(source)) {
            if (!backend.loadFile(source, &err))
                return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        } else if (!backend.loadPreset(source)) {
            return writeJsonOrText(json, {{"ok", false}, {"error", "Not a file or preset: " + source}},
                                   "Error: not a file or preset", false);
        }
        if (!backend.exportWav(output, bars, &err))
            return writeJsonOrText(json, {{"ok", false}, {"error", err}}, "Error: " + err, false);
        return writeJsonOrText(json, {{"ok", true}, {"output", output}, {"bars", bars}, {"bpm", backend.bpm()}},
                               QString("Exported %1 (%2 bars @ %3 BPM)").arg(output).arg(bars).arg(backend.bpm(), 0, 'f', 1), true);
    }

    return writeJsonOrText(json, {{"ok", false}, {"error", "Unknown command: " + cmd}}, "Error: unknown command", false);
}
