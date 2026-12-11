#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <ctime>

// RackLink — open session D-Bus protocol & monotonic clock math shared between
// `rack` (master hub) and all Omarchy modular instruments (`808`, `303`, ...).
namespace RackProtocol {

inline constexpr const char *kService = "org.omarchy.Rack";
inline constexpr const char *kHubPath = "/org/omarchy/Rack";
inline constexpr const char *kHubInterface = "org.omarchy.Rack.Hub";
inline constexpr const char *kInstrumentPath = "/org/omarchy/Rack/Instrument";
inline constexpr const char *kInstrumentInterface = "org.omarchy.Rack.Instrument";

inline qint64 monotonicNowUs() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<qint64>(ts.tv_sec) * 1000000LL + static_cast<qint64>(ts.tv_nsec / 1000LL);
}

inline QStringList noteNames() {
    return {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
}

inline QString noteName(int rootNote) {
    const QStringList names = noteNames();
    const int idx = ((rootNote % 12) + 12) % 12;
    return names[idx];
}

inline QStringList scaleNames() {
    return {"minor", "major", "dorian", "phrygian", "pentatonic", "chromatic"};
}

inline QString scaleDisplayName(const QString &scale) {
    if (scale == "major") return QStringLiteral("Major");
    if (scale == "dorian") return QStringLiteral("Dorian");
    if (scale == "phrygian") return QStringLiteral("Phrygian");
    if (scale == "pentatonic") return QStringLiteral("Pentatonic");
    if (scale == "chromatic") return QStringLiteral("Chromatic");
    return QStringLiteral("Minor");
}

inline QVector<int> scaleIntervals(const QString &scale) {
    if (scale == "major") return {0, 2, 4, 5, 7, 9, 11};
    if (scale == "dorian") return {0, 2, 3, 5, 7, 9, 10};
    if (scale == "phrygian") return {0, 1, 3, 5, 7, 8, 10};
    if (scale == "pentatonic") return {0, 3, 5, 7, 10};
    if (scale == "chromatic") return {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    return {0, 2, 3, 5, 7, 8, 10}; // natural minor
}

inline bool isInScale(int midiNote, int rootNote, const QString &scale) {
    const int deg = (((midiNote - rootNote) % 12) + 12) % 12;
    return scaleIntervals(scale).contains(deg);
}

inline int quantizeToScale(int midiNote, int rootNote, const QString &scale) {
    if (isInScale(midiNote, rootNote, scale))
        return midiNote;
    for (int offset = 1; offset <= 6; ++offset) {
        if (isInScale(midiNote - offset, rootNote, scale))
            return midiNote - offset;
        if (isInScale(midiNote + offset, rootNote, scale))
            return midiNote + offset;
    }
    return midiNote;
}

inline double triggerPosForStep(qint64 absStep, double swing) {
    const double s = std::clamp(swing, 0.0, 0.75);
    return (absStep % 2 == 0) ? static_cast<double>(absStep)
                              : (static_cast<double>(absStep) + 0.65 * s);
}

inline qint64 activeStepAtPos(double continuousPos, double swing) {
    if (continuousPos < 0.0)
        return -1;
    qint64 k = static_cast<qint64>(std::floor(continuousPos));
    if ((k & 1LL) != 0 && continuousPos < triggerPosForStep(k, swing))
        --k;
    return k;
}

struct ClockState {
    int epoch = 0;
    bool playing = false;
    double bpm = 124.0;
    double swing = 0.0;
    int rootNote = 9; // A
    QString scale = QStringLiteral("minor");
    int activeBank = 0;
    bool chainAB = false;
    double masterVolume = 0.85;
    qint64 anchorMonoUs = 0;
    double anchorStep = 0.0;

    double continuousStepAt(qint64 nowUs) const {
        if (!playing)
            return anchorStep;
        const double stepDurUs = (15.0 / std::clamp(bpm, 40.0, 240.0)) * 1e6;
        const double elapsedUs = static_cast<double>(nowUs - anchorMonoUs);
        return std::max(0.0, anchorStep + elapsedUs / stepDurUs);
    }

    qint64 activeStepAt(qint64 nowUs) const {
        if (!playing)
            return -1;
        return activeStepAtPos(continuousStepAt(nowUs), swing);
    }

    QJsonObject toJson() const {
        QJsonObject obj;
        obj["epoch"] = epoch;
        obj["playing"] = playing;
        obj["bpm"] = bpm;
        obj["swing"] = swing;
        obj["rootNote"] = rootNote;
        obj["scale"] = scale;
        obj["activeBank"] = activeBank;
        obj["chainAB"] = chainAB;
        obj["masterVolume"] = masterVolume;
        obj["anchorMonoUs"] = anchorMonoUs;
        obj["anchorStep"] = anchorStep;
        return obj;
    }

    QString toJsonString() const {
        return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
    }

    static bool fromJson(const QJsonObject &obj, ClockState &out) {
        if (!obj.contains("bpm") || !obj.contains("playing"))
            return false;
        out.epoch = obj.value("epoch").toInt(0);
        out.playing = obj.value("playing").toBool(false);
        out.bpm = std::clamp(obj.value("bpm").toDouble(124.0), 40.0, 240.0);
        out.swing = std::clamp(obj.value("swing").toDouble(0.0), 0.0, 0.75);
        out.rootNote = ((obj.value("rootNote").toInt(9) % 12) + 12) % 12;
        out.scale = obj.value("scale").toString(QStringLiteral("minor"));
        out.activeBank = std::clamp(obj.value("activeBank").toInt(0), 0, 1);
        out.chainAB = obj.value("chainAB").toBool(false);
        out.masterVolume = std::clamp(obj.value("masterVolume").toDouble(0.85), 0.0, 1.0);
        out.anchorMonoUs = static_cast<qint64>(obj.value("anchorMonoUs").toDouble(0.0));
        out.anchorStep = std::max(0.0, obj.value("anchorStep").toDouble(0.0));
        return true;
    }

    static bool fromJsonString(const QString &str, ClockState &out) {
        const QJsonDocument doc = QJsonDocument::fromJson(str.toUtf8());
        return doc.isObject() && fromJson(doc.object(), out);
    }
};

} // namespace RackProtocol
