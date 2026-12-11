#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

struct TapeDelayParams {
    int syncDivision = 4;   // 0=Free, 1=1/16, 2=1/16D, 3=1/8, 4=1/8D (default!), 5=1/4, 6=1/4D, 7=1/2
    float timeMs = 350.0f;  // 40..1200 ms when syncDivision == 0
    float feedback = 0.52f; // 0.0 .. 1.15 (>0.95 gently self-oscillates through tape saturation)
    float wow = 0.28f;      // 0.0 .. 1.0 (analog tape wow & flutter pitch drift)
    float tone = 0.58f;     // 0.0 .. 1.0 (dark dub tape .. crisp tape head)
    float drive = 0.35f;    // 0.0 .. 1.0 (magnetic tape saturation)
    float spread = 0.65f;   // 0.0 .. 1.0 (mono center .. stereo ping-pong tape heads)
    float sendToChorus = 0.20f; // 0.0 .. 1.0 (cascade Tape Delay echoes into Chorus bus)
    float returnLevel = 0.80f;  // 0.0 .. 1.0
    bool muted = false;
    bool solo = false;
};

struct ChorusParams {
    int mode = 1;           // 0 = Mode I (gentle), 1 = Mode II (lush Juno), 2 = I+II (wide dual BBD)
    float rate = 0.36f;     // 0.0 .. 1.0 (0.12 Hz .. 4.5 Hz)
    float depth = 0.58f;    // 0.0 .. 1.0
    float width = 0.85f;    // 0.0 .. 1.0 (stereo quadrature width)
    float tone = 0.72f;     // 0.0 .. 1.0 (BBD analog warmth low-pass)
    float returnLevel = 0.80f; // 0.0 .. 1.0
    bool muted = false;
    bool solo = false;
};

// Roland RE-201 Space Echo inspired stereo tape delay with smooth motor inertia,
// tempo sync divisions, dual-LFO wow/flutter, analog feedback tone shaping,
// magnetic tape saturation, and adjustable stereo ping-pong spread.
class TapeDelayDsp {
public:
    static constexpr int SampleRate = 44100;
    static constexpr int MaxDelaySamples = SampleRate * 3; // 3 seconds headroom

    TapeDelayDsp();

    void setParams(const TapeDelayParams &p) { m_params = p; }
    TapeDelayParams params() const { return m_params; }
    void setBpm(double bpm) { m_bpm = bpm; }
    void reset();

    static QStringList divisionLabels();
    static float divisionToMs(int division, double bpm, float freeMs);

    // Processes `frames` interleaved stereo input into `outStereo` (100% wet bus return).
    // Returns peak amplitude.
    float process(const float *inStereo, float *outStereo, int frames);

private:
    float readCubic(const QVector<float> &buf, float delaySamples) const;

    TapeDelayParams m_params;
    double m_bpm = 124.0;

    QVector<float> m_bufL;
    QVector<float> m_bufR;
    int m_writeIdx = 0;

    float m_smoothedDelaySamples = 15000.0f;
    double m_wowPhase = 0.0;
    double m_flutterPhase = 0.0;

    // Feedback filter states (LP tone + HP mud cut + DC block).
    float m_lpL = 0.0f, m_lpR = 0.0f;
    float m_hpL = 0.0f, m_hpR = 0.0f;
    float m_dcInL = 0.0f, m_dcOutL = 0.0f;
    float m_dcInR = 0.0f, m_dcOutR = 0.0f;
};

// Roland Juno-60 / Dimension-D inspired 4-tap quadrature stereo BBD analog chorus.
class AnalogChorusDsp {
public:
    static constexpr int SampleRate = 44100;
    static constexpr int MaxChorusSamples = 4096; // ~92 ms

    AnalogChorusDsp();

    void setParams(const ChorusParams &p) { m_params = p; }
    ChorusParams params() const { return m_params; }
    void reset();

    static QStringList modeLabels();

    // Processes `frames` interleaved stereo input into `outStereo` (100% wet stereo chorus bus).
    // Returns peak amplitude.
    float process(const float *inStereo, float *outStereo, int frames);

private:
    float readLinear(const QVector<float> &buf, float delaySamples) const;

    ChorusParams m_params;
    QVector<float> m_bufL;
    QVector<float> m_bufR;
    int m_writeIdx = 0;

    double m_lfoPhase1 = 0.0;
    double m_lfoPhase2 = 0.25;

    float m_lpL = 0.0f;
    float m_lpR = 0.0f;
};
