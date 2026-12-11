#pragma once

#include <QString>
#include <QVector>
#include <array>
#include <cstdint>

struct VoiceParams {
    float level = 0.8f;   // 0.0 .. 1.0
    float tune = 0.5f;    // 0.0 .. 1.0
    float decay = 0.5f;   // 0.0 .. 1.0
    float tone = 0.5f;    // 0.0 .. 1.0 (Snappy on SD)
    bool muted = false;
    bool solo = false;
};

struct VoiceMetadata {
    const char *code;
    const char *name;
    const char *badgeColor;
    const char *textColor;
    const char *knob2Label;
    const char *knob3Label;
    const char *knob4Label;
    const char *shortcutKey;
    float defaultLevel;
    float defaultTune;
    float defaultDecay;
    float defaultTone;
    float pan; // -1.0 left .. +1.0 right
};

class Synth808 {
public:
    static constexpr int VoiceCount = 12;
    static constexpr int SampleRate = 44100;

    enum VoiceId {
        BD = 0, // Bass Drum
        SD = 1, // Snare Drum
        LT = 2, // Low Tom
        MT = 3, // Mid Tom
        HT = 4, // High Tom
        RS = 5, // Rim Shot / Claves
        CP = 6, // Hand Clap
        CB = 7, // Cowbell
        MA = 8, // Maracas
        CY = 9, // Cymbal
        OH = 10, // Open Hi-Hat
        CH = 11  // Closed Hi-Hat
    };

    Synth808();

    static const VoiceMetadata &metadata(int voice);

    void setVoiceParams(int voice, const VoiceParams &params);
    VoiceParams voiceParams(int voice) const;

    void setMasterVolume(float volume) { m_masterVolume = volume; }
    float masterVolume() const { return m_masterVolume; }

    void setMasterDrive(float drive) { m_masterDrive = drive; }
    float masterDrive() const { return m_masterDrive; }

    void trigger(int voice, float accentAmount = 0.0f);
    void reset();

    // Renders interleaved stereo float samples [-1.0, 1.0] into outStereo (2 * frames floats).
    // Returns peak amplitude for level metering.
    float renderFrames(float *outStereo, int frames);

    // Writes interleaved stereo float samples to a 16-bit PCM RIFF WAVE file atomically.
    static bool writeWavFile(const QString &path, const QVector<float> &stereoSamples, int sampleRate,
                             QString *errorOut = nullptr);

private:
    struct ActiveVoice {
        bool active = false;
        double ageSeconds = 0.0;
        double phase1 = 0.0;
        double phase2 = 0.0;
        double metalPhases[6] = {0, 0, 0, 0, 0, 0};
        float velocity = 1.0f;
        float accent = 0.0f;
        // Filter states (state-variable / biquad)
        float lp1 = 0.0f;
        float bp1 = 0.0f;
        float lp2 = 0.0f;
        float bp2 = 0.0f;
        float hpPrev = 0.0f;
    };

    float nextNoise();
    float renderSingleVoice(int voiceIndex, ActiveVoice &v, const VoiceParams &p, float dt);

    std::array<VoiceParams, VoiceCount> m_params;
    std::array<ActiveVoice, VoiceCount> m_voices;
    float m_masterVolume = 0.85f;
    float m_masterDrive = 0.20f;
    float m_driveSubL = 0.0f;
    float m_driveSubR = 0.0f;
    float m_driveLpL = 0.0f;
    float m_driveLpR = 0.0f;
    float m_dcPrevInL = 0.0f;
    float m_dcPrevOutL = 0.0f;
    float m_dcPrevInR = 0.0f;
    float m_dcPrevOutR = 0.0f;
    uint32_t m_rngState = 0x80808081u;
};
