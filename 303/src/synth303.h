#pragma once

#include <QString>
#include <QVector>
#include <array>
#include <cstdint>

struct Synth303Params {
    int waveform = 0;       // 0 = Sawtooth, 1 = Square
    float tuning = 0.5f;    // 0.0 .. 1.0 (-7 .. +7 semitones)
    float cutoff = 0.38f;   // 0.0 .. 1.0
    float resonance = 0.62f;// 0.0 .. 1.0
    float envMod = 0.65f;   // 0.0 .. 1.0
    float decay = 0.42f;    // 0.0 .. 1.0
    float accent = 0.72f;   // 0.0 .. 1.0
    float subOsc = 0.25f;   // 0.0 .. 1.0 (-1 octave sub blend)
    float drive = 0.30f;    // 0.0 .. 1.0 (overdrive/acid distortion)
    float volume = 0.82f;   // 0.0 .. 1.0
};

class Synth303 {
public:
    static constexpr int SampleRate = 44100;
    static constexpr int ScopeSize = 64;

    Synth303();

    void setParams(const Synth303Params &params) { m_params = params; }
    Synth303Params params() const { return m_params; }

    // Triggers a new note. If `slideFromPrevious` is true and a note is already
    // sounding, ties the gate without retriggering envelopes and glides pitch.
    void triggerNote(int midiNote, bool accent, bool slideFromPrevious, int gateSamples);
    void releaseGate();
    void reset();

    // Renders interleaved stereo float samples [-1.0, 1.0] into outStereo (2 * frames floats).
    // Returns peak amplitude for level metering.
    float renderFrames(float *outStereo, int frames);

    std::array<float, ScopeSize> scopeSnapshot() const { return m_scope; }

    static float midiToHz(float midiNote);
    static bool writeWavFile(const QString &path, const QVector<float> &stereoSamples, int sampleRate,
                             QString *errorOut = nullptr);

private:
    static float polyBlep(double t, double dt);
    float processDiodeLadder(float input, float cutoffHz, float reso);

    Synth303Params m_params;

    double m_phase = 0.0;
    double m_subPhase = 0.0;
    float m_currentMidi = 33.0f; // A1
    float m_targetMidi = 33.0f;
    bool m_sliding = false;

    bool m_gateOpen = false;
    int m_gateSamplesRemaining = 0;
    bool m_noteAccented = false;

    float m_ampEnv = 0.0f;
    float m_filterEnv = 0.0f;
    float m_accentSweep = 0.0f;

    // 4-pole diode ladder filter stage states + feedback high-pass.
    float m_s1 = 0.0f;
    float m_s2 = 0.0f;
    float m_s3 = 0.0f;
    float m_s4 = 0.0f;
    float m_fbHpState = 0.0f;

    // Post-filter tone / overdrive / DC-block states.
    float m_subLp = 0.0f;
    float m_dcPrevInL = 0.0f;
    float m_dcPrevOutL = 0.0f;
    float m_dcPrevInR = 0.0f;
    float m_dcPrevOutR = 0.0f;
    float m_widthDelay[48] = {};
    int m_widthIdx = 0;

    std::array<float, ScopeSize> m_scope{};
    int m_scopePos = 0;
    int m_scopeDecim = 0;
};
