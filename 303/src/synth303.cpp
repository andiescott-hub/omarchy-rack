#include "synth303.h"

#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr double kPi = 3.14159265358979323846;
}

Synth303::Synth303() {
    reset();
}

void Synth303::reset() {
    m_phase = 0.0;
    m_subPhase = 0.0;
    m_currentMidi = 33.0f;
    m_targetMidi = 33.0f;
    m_sliding = false;
    m_gateOpen = false;
    m_gateSamplesRemaining = 0;
    m_noteAccented = false;
    m_ampEnv = 0.0f;
    m_filterEnv = 0.0f;
    m_accentSweep = 0.0f;
    m_s1 = m_s2 = m_s3 = m_s4 = 0.0f;
    m_fbHpState = 0.0f;
    m_subLp = 0.0f;
    m_dcPrevInL = m_dcPrevOutL = 0.0f;
    m_dcPrevInR = m_dcPrevOutR = 0.0f;
    std::memset(m_widthDelay, 0, sizeof(m_widthDelay));
    m_widthIdx = 0;
    m_scope.fill(0.0f);
    m_scopePos = 0;
    m_scopeDecim = 0;
}

float Synth303::midiToHz(float midiNote) {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

float Synth303::polyBlep(double t, double dt) {
    if (dt <= 0.0)
        return 0.0f;
    if (t < dt) {
        const double x = t / dt;
        return static_cast<float>(x + x - x * x - 1.0);
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return static_cast<float>(x * x + x + x + 1.0);
    }
    return 0.0f;
}

void Synth303::triggerNote(int midiNote, bool accent, bool slideFromPrevious, int gateSamples) {
    const float clampedNote = static_cast<float>(std::clamp(midiNote, 18, 84));
    m_targetMidi = clampedNote;
    m_gateSamplesRemaining = std::max(256, gateSamples);

    if (slideFromPrevious && (m_gateOpen || m_ampEnv > 0.05f)) {
        // Classic TB-303 slide: glide pitch exponentially without retriggering envelopes.
        m_sliding = true;
        m_gateOpen = true;
        if (accent) {
            m_noteAccented = true;
            m_accentSweep = std::min(1.35f, m_accentSweep + 0.45f * m_params.accent);
        }
    } else {
        m_currentMidi = clampedNote;
        m_sliding = false;
        m_gateOpen = true;
        m_noteAccented = accent;
        m_filterEnv = 1.0f;
        if (accent) {
            // TB-303 gimmick accent capacitor builds punch across consecutive accents.
            m_accentSweep = std::min(1.45f, m_accentSweep * 0.45f + 0.85f * m_params.accent);
        } else {
            m_accentSweep *= 0.25f;
        }
    }
}

void Synth303::releaseGate() {
    m_gateOpen = false;
    m_gateSamplesRemaining = 0;
}

float Synth303::processDiodeLadder(float input, float cutoffHz, float reso) {
    // 2x oversampled 4-pole diode ladder approximation with soft tanh saturation
    // and high-pass feedback resonance shaping for authentic acid squelch.
    const float sr2 = static_cast<float>(SampleRate * 2);
    const float fc = std::clamp(cutoffHz, 35.0f, 14500.0f);
    const float g = std::tan(static_cast<float>(kPi) * fc / sr2);
    const float G = g / (1.0f + g);

    // Feedback resonance curve tuned for liquid self-oscillation near max without blowup.
    const float k = std::clamp(reso, 0.0f, 1.0f) * 3.85f;
    float out = 0.0f;

    for (int os = 0; os < 2; ++os) {
        // High-pass filter in feedback path retains warm bass even at extreme resonance.
        const float fbRaw = m_s4;
        m_fbHpState += 0.015f * (fbRaw - m_fbHpState);
        const float fb = fbRaw - m_fbHpState * 0.55f;

        // Nonlinear input drive + resonant feedback.
        const float u = std::tanh((input - k * fb) * 1.15f);

        // 4 cascaded nonlinear diode-like 1-pole stages.
        const float v1 = (u - m_s1) * G;
        const float y1 = v1 + m_s1;
        m_s1 = y1 + v1;

        const float v2 = (std::tanh(y1 * 1.05f) - m_s2) * G;
        const float y2 = v2 + m_s2;
        m_s2 = y2 + v2;

        const float v3 = (y2 - m_s3) * G;
        const float y3 = v3 + m_s3;
        m_s3 = y3 + v3;

        const float v4 = (y3 - m_s4) * G;
        const float y4 = v4 + m_s4;
        m_s4 = y4 + v4;

        // Bass compensation so raising resonance doesn't thin out the sub register.
        out = y4 * (1.0f + k * 0.24f);
    }
    return out;
}

float Synth303::renderFrames(float *outStereo, int frames) {
    if (!outStereo || frames <= 0)
        return 0.0f;

    const float sr = static_cast<float>(SampleRate);
    const float tuneSemis = (m_params.tuning - 0.5f) * 24.0f; // -12 .. +12 semitones (±1 octave)
    const float glideCoeff = 1.0f - std::exp(-1.0f / (0.058f * sr)); // ~58 ms RC slide

    // Cutoff base 55 Hz .. 5200 Hz logarithmically.
    const float baseCutoffHz = 55.0f * std::pow(95.0f, std::clamp(m_params.cutoff, 0.0f, 1.0f));
    // Decay time: normal notes 70ms .. 1400ms; accented notes snap faster like real TB-303!
    const float normalDecaySec = 0.070f * std::pow(20.0f, std::clamp(m_params.decay, 0.0f, 1.0f));
    const float accentDecaySec = 0.085f + 0.14f * std::clamp(m_params.decay, 0.0f, 1.0f);
    const float envDecayCoeff = std::exp(-1.0f / ((m_noteAccented ? accentDecaySec : normalDecaySec) * sr));
    const float accentSweepDecay = std::exp(-1.0f / (0.19f * sr));

    const float ampAttackCoeff = 1.0f - std::exp(-1.0f / (0.0022f * sr));
    const float ampReleaseCoeff = std::exp(-1.0f / (0.022f * sr));

    const float envModAmount = std::clamp(m_params.envMod, 0.0f, 1.0f);
    const float reso = std::clamp(m_params.resonance, 0.0f, 1.0f);
    const float subMix = std::clamp(m_params.subOsc, 0.0f, 1.0f);
    const float drive = std::clamp(m_params.drive, 0.0f, 1.0f);
    const float volume = std::clamp(m_params.volume, 0.0f, 1.0f);

    float peak = 0.0f;

    for (int i = 0; i < frames; ++i) {
        if (m_gateOpen) {
            if (m_gateSamplesRemaining > 0) {
                --m_gateSamplesRemaining;
                if (m_gateSamplesRemaining == 0)
                    m_gateOpen = false;
            }
        }

        // Exponential pitch glide when sliding.
        if (m_sliding) {
            m_currentMidi += (m_targetMidi - m_currentMidi) * glideCoeff;
            if (std::abs(m_targetMidi - m_currentMidi) < 0.002f) {
                m_currentMidi = m_targetMidi;
                m_sliding = false;
            }
        }

        const float freq = midiToHz(m_currentMidi + tuneSemis);
        const double dt = std::clamp(static_cast<double>(freq) / SampleRate, 1e-5, 0.45);
        m_phase += dt;
        if (m_phase >= 1.0)
            m_phase -= 1.0;

        // Main VCO: PolyBLEP Sawtooth or authentic slightly asymmetric TB-303 Square.
        float osc = 0.0f;
        if (m_params.waveform == 0) {
            // Sawtooth
            osc = static_cast<float>(2.0 * m_phase - 1.0) - polyBlep(m_phase, dt);
        } else {
            // TB-303 square has a woody ~44% duty cycle pulse character.
            const double pw = 0.44;
            osc = (m_phase < pw) ? 1.0f : -1.0f;
            osc += polyBlep(m_phase, dt);
            double shifted = m_phase - pw;
            if (shifted < 0.0) shifted += 1.0;
            osc -= polyBlep(shifted, dt);
            osc *= 0.85f;
        }

        // Optional -1 octave sub-oscillator for heavy club bottom end.
        const double subDt = dt * 0.5;
        m_subPhase += subDt;
        if (m_subPhase >= 1.0)
            m_subPhase -= 1.0;
        const float subWave = static_cast<float>(std::sin(2.0 * kPi * m_subPhase));
        const float oscMixed = osc * (1.0f - subMix * 0.25f) + subWave * (subMix * 0.72f);

        // Envelopes.
        if (m_gateOpen)
            m_ampEnv += (1.0f - m_ampEnv) * ampAttackCoeff;
        else
            m_ampEnv *= ampReleaseCoeff;

        m_filterEnv *= envDecayCoeff;
        m_accentSweep *= accentSweepDecay;

        // Cutoff modulation in octaves (classic wide acid sweep on accented hits!).
        const float modOctaves = (0.4f + envModAmount * 4.6f) * m_filterEnv +
                                 m_accentSweep * (1.2f + envModAmount * 2.2f);
        const float modCutoff = std::clamp(baseCutoffHz * std::pow(2.0f, modOctaves), 45.0f, 13800.0f);

        float filtered = processDiodeLadder(oscMixed * 0.75f, modCutoff, reso);

        // VCA with accent punch.
        const float accentGain = 1.0f + (m_noteAccented ? 0.42f * m_params.accent : 0.0f);
        float sig = filtered * m_ampEnv * accentGain;

        // Overdrive / acid distortion stage with warm low-end preservation.
        if (drive > 0.005f) {
            m_subLp += 0.022f * (sig - m_subLp);
            const float highs = sig - m_subLp;
            const float preGain = 1.0f + drive * 7.5f;
            // Subtle asymmetric bias adds crunchy even harmonics like a pedal/diode clipper.
            const float clipped = std::tanh((highs * preGain) + 0.08f * drive) - std::tanh(0.08f * drive);
            const float warmSub = std::tanh(m_subLp * (1.0f + drive * 1.8f));
            sig = warmSub * 0.85f + clipped * (0.78f / std::sqrt(1.0f + drive * 2.2f));
        } else {
            sig = std::tanh(sig * 1.05f);
        }

        // Subtle high-frequency stereo width while keeping bass strictly mono-centered.
        m_subLp += 0.0f; // already tracks low end when driven
        const float lowMono = m_subLp;
        const float hiPart = sig - lowMono;
        const float delayedHi = m_widthDelay[m_widthIdx];
        m_widthDelay[m_widthIdx] = hiPart;
        m_widthIdx = (m_widthIdx + 1) % 48;

        const float width = 0.14f;
        float outL = (sig + delayedHi * width) * volume * 0.88f;
        float outR = (sig - delayedHi * width) * volume * 0.88f;

        // DC blocker.
        const float dcL = outL - m_dcPrevInL + 0.9965f * m_dcPrevOutL;
        m_dcPrevInL = outL;
        m_dcPrevOutL = dcL;
        const float dcR = outR - m_dcPrevInR + 0.9965f * m_dcPrevOutR;
        m_dcPrevInR = outR;
        m_dcPrevOutR = dcR;

        outL = std::clamp(dcL, -1.0f, 1.0f);
        outR = std::clamp(dcR, -1.0f, 1.0f);

        outStereo[i * 2] = outL;
        outStereo[i * 2 + 1] = outR;

        peak = std::max(peak, std::max(std::abs(outL), std::abs(outR)));

        // Capture downsampled waveform for UI scope visualizer.
        if (++m_scopeDecim >= 8) {
            m_scopeDecim = 0;
            m_scope[m_scopePos] = 0.5f * (outL + outR);
            m_scopePos = (m_scopePos + 1) % ScopeSize;
        }
    }

    return peak;
}

bool Synth303::writeWavFile(const QString &path, const QVector<float> &stereoSamples, int sampleRate,
                            QString *errorOut) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }

    const uint32_t dataBytes = static_cast<uint32_t>(stereoSamples.size() * sizeof(int16_t));
    const uint32_t riffSize = 36u + dataBytes;
    const uint16_t audioFormat = 1;
    const uint16_t numChannels = 2;
    const uint32_t sr = static_cast<uint32_t>(sampleRate);
    const uint16_t bitsPerSample = 16;
    const uint16_t blockAlign = numChannels * (bitsPerSample / 8);
    const uint32_t byteRate = sr * blockAlign;

    auto writeU16 = [&](uint16_t v) {
        char b[2] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF)};
        file.write(b, 2);
    };
    auto writeU32 = [&](uint32_t v) {
        char b[4] = {
            static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF),
            static_cast<char>((v >> 16) & 0xFF), static_cast<char>((v >> 24) & 0xFF)
        };
        file.write(b, 4);
    };

    file.write("RIFF", 4);
    writeU32(riffSize);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    writeU32(16);
    writeU16(audioFormat);
    writeU16(numChannels);
    writeU32(sr);
    writeU32(byteRate);
    writeU16(blockAlign);
    writeU16(bitsPerSample);
    file.write("data", 4);
    writeU32(dataBytes);

    QVector<int16_t> pcm(stereoSamples.size());
    for (int i = 0; i < stereoSamples.size(); ++i) {
        const float clamped = std::clamp(stereoSamples[i], -1.0f, 1.0f);
        pcm[i] = static_cast<int16_t>(std::lrint(clamped * 32767.0f));
    }
    file.write(reinterpret_cast<const char *>(pcm.constData()), dataBytes);

    if (!file.commit()) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }
    return true;
}
