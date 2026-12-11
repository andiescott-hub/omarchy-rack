#include "synth.h"

#include <QDataStream>
#include <QSaveFile>
#include <QtEndian>
#include <algorithm>
#include <cmath>

namespace {

constexpr double TwoPi = 6.28318530717958647692;

// The 12 classic TR-808 voices with their faceplate colors, parameter labels, and stereo pans.
const std::array<VoiceMetadata, Synth808::VoiceCount> kMetadata = {{
    {"BD", "Bass Drum",     "#E53935", "#FFFFFF", "Tune", "Decay", "Tone",   "1", 0.90f, 0.42f, 0.62f, 0.55f,  0.00f},
    {"SD", "Snare Drum",    "#FB8C00", "#111111", "Tune", "Decay", "Snappy", "2", 0.82f, 0.50f, 0.48f, 0.65f,  0.00f},
    {"LT", "Low Tom",       "#FDD835", "#111111", "Tune", "Decay", "Tone",   "3", 0.76f, 0.45f, 0.52f, 0.50f, -0.25f},
    {"MT", "Mid Tom",       "#FDD835", "#111111", "Tune", "Decay", "Tone",   "4", 0.76f, 0.50f, 0.50f, 0.50f,  0.05f},
    {"HT", "High Tom",      "#FDD835", "#111111", "Tune", "Decay", "Tone",   "5", 0.76f, 0.55f, 0.48f, 0.50f,  0.25f},
    {"RS", "Rim Shot",      "#F5F5F5", "#111111", "Tune", "Decay", "Claves", "6", 0.72f, 0.50f, 0.45f, 0.25f, -0.15f},
    {"CP", "Hand Clap",     "#E53935", "#FFFFFF", "Tune", "Decay", "Tone",   "7", 0.80f, 0.50f, 0.58f, 0.55f,  0.12f},
    {"CB", "Cowbell",       "#FB8C00", "#111111", "Tune", "Decay", "Tone",   "8", 0.70f, 0.50f, 0.45f, 0.50f, -0.18f},
    {"MA", "Maracas",       "#FDD835", "#111111", "Tune", "Decay", "Tone",   "9", 0.65f, 0.50f, 0.40f, 0.55f,  0.22f},
    {"CY", "Cymbal",        "#E53935", "#FFFFFF", "Tune", "Decay", "Tone",   "0", 0.68f, 0.50f, 0.60f, 0.55f, -0.20f},
    {"OH", "Open Hi-Hat",   "#FB8C00", "#111111", "Tune", "Decay", "Tone",   "-", 0.72f, 0.50f, 0.55f, 0.60f,  0.18f},
    {"CH", "Closed Hi-Hat", "#FDD835", "#111111", "Tune", "Decay", "Tone",   "=", 0.78f, 0.50f, 0.38f, 0.65f,  0.18f},
}};

// TR-808 six-oscillator metallic bank base frequencies in Hz.
constexpr double kMetalFreqs[6] = {205.3, 304.4, 369.6, 522.7, 540.0, 800.0};

// Chamberlin state-variable filter step.
inline void svfStep(float input, float cutoffNorm, float q, float &lp, float &bp, float &hp) {
    const float f = std::clamp(cutoffNorm, 0.005f, 0.92f);
    hp = input - lp - q * bp;
    bp += f * hp;
    lp += f * bp;
}

// Asymmetric discrete BJT/FET transistor overdrive stage.
inline float processTransistorChannel(float in, float drive, float &subState, float &lpState,
                                      float &dcPrevIn, float &dcPrevOut) {
    const float d = std::clamp(drive, 0.0f, 1.0f);
    if (d <= 0.001f)
        return std::tanh(in);

    // Split sub-bass (~110 Hz) so midrange transients hit the transistor harder while low end stays tight.
    subState += 0.015f * (in - subState);
    const float highs = in - subState;
    const float pre = subState * (1.0f + 1.8f * d) + highs * (1.0f + 4.2f * d);

    // Asymmetric transistor transfer curve (collector saturation on +, sharper knee on -).
    const float gain = 1.0f + d * (2.6f + 4.8f * d);
    const float bias = 0.16f * d;
    const float u = pre * gain + bias;

    float clipped = 0.0f;
    if (u >= 0.0f) {
        clipped = u / (1.0f + 0.9f * u);
    } else {
        const float nu = -u;
        clipped = -(nu + 0.55f * nu * nu) / (1.0f + 0.8f * nu + 0.75f * nu * nu);
    }

    const float biasOut = bias / (1.0f + 0.9f * bias);
    const float stage1 = clipped - biasOut;

    // Second transistor stage + sub-harmonic reinforcement.
    const float stage2 = std::tanh(stage1 * (1.2f + 1.6f * d) + subState * (0.45f * d));

    // DC blocker (15 Hz high-pass) removes asymmetric bias shift.
    const float dcOut = stage2 - dcPrevIn + 0.9978f * dcPrevOut;
    dcPrevIn = stage2;
    dcPrevOut = dcOut;

    // Gentle analog post-filter tames harsh upper-frequency aliasing fizz at high drive.
    const float lpAlpha = 0.88f - 0.28f * d;
    lpState += lpAlpha * (dcOut - lpState);

    const float makeup = 1.0f + 0.22f * d;
    const float wet = lpState * makeup;
    const float dry = std::tanh(in);
    return (1.0f - 0.88f * d) * dry + (0.88f * d) * wet;
}

} // namespace

Synth808::Synth808() {
    for (int i = 0; i < VoiceCount; ++i) {
        const auto &m = kMetadata[i];
        m_params[i].level = m.defaultLevel;
        m_params[i].tune = m.defaultTune;
        m_params[i].decay = m.defaultDecay;
        m_params[i].tone = m.defaultTone;
        m_params[i].muted = false;
        m_params[i].solo = false;
    }
}

const VoiceMetadata &Synth808::metadata(int voice) {
    return kMetadata[std::clamp(voice, 0, VoiceCount - 1)];
}

void Synth808::setVoiceParams(int voice, const VoiceParams &params) {
    if (voice < 0 || voice >= VoiceCount)
        return;
    m_params[voice] = params;
}

VoiceParams Synth808::voiceParams(int voice) const {
    if (voice < 0 || voice >= VoiceCount)
        return {};
    return m_params[voice];
}

void Synth808::trigger(int voice, float accentAmount) {
    if (voice < 0 || voice >= VoiceCount)
        return;

    // Closed Hi-Hat chokes Open Hi-Hat on the real TR-808.
    if (voice == CH) {
        m_voices[OH].active = false;
    }

    ActiveVoice &v = m_voices[voice];
    v.active = true;
    v.ageSeconds = 0.0;
    v.phase1 = 0.0;
    v.phase2 = 0.0;
    v.accent = std::clamp(accentAmount, 0.0f, 1.0f);
    // Unaccented hits sit with headroom so accented steps surge with >2.5x amplitude (+8 dB).
    v.velocity = 0.56f + 0.96f * v.accent;
    v.lp1 = 0.0f;
    v.bp1 = 0.0f;
    v.lp2 = 0.0f;
    v.bp2 = 0.0f;
    v.hpPrev = 0.0f;
}

void Synth808::reset() {
    for (auto &v : m_voices)
        v = ActiveVoice{};
    m_driveSubL = 0.0f;
    m_driveSubR = 0.0f;
    m_driveLpL = 0.0f;
    m_driveLpR = 0.0f;
    m_dcPrevInL = 0.0f;
    m_dcPrevOutL = 0.0f;
    m_dcPrevInR = 0.0f;
    m_dcPrevOutR = 0.0f;
    m_rngState = 0x80808081u;
}

float Synth808::nextNoise() {
    // Fast xorshift32 white noise in [-1.0, 1.0].
    uint32_t x = m_rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_rngState = x;
    return static_cast<float>(static_cast<int32_t>(x)) / 2147483648.0f;
}

float Synth808::renderSingleVoice(int voiceIndex, ActiveVoice &v, const VoiceParams &p, float dt) {
    const float t = static_cast<float>(v.ageSeconds);
    const float tune = std::clamp(p.tune, 0.0f, 1.0f);
    const float decay = std::clamp(p.decay, 0.0f, 1.0f);
    const float tone = std::clamp(p.tone, 0.0f, 1.0f);
    const float pitchScale = 0.72f + 0.58f * tune;
    float out = 0.0f;

    switch (voiceIndex) {
    case BD: {
        // TR-808 Bass Drum: bridged-T sine with two-stage pitch envelope and transient click.
        const float baseFreq = 40.0f + 38.0f * tune;
        const float decayTime = 0.14f + 1.55f * (decay * decay);
        if (t > decayTime * 4.5f) {
            v.active = false;
            return 0.0f;
        }
        const float pitchEnv = 1.0f + (2.8f + 1.4f * v.accent) * std::exp(-t / 0.0055f)
                             + (0.45f + 0.65f * v.accent) * std::exp(-t / 0.042f);
        const float freq = baseFreq * pitchEnv;
        v.phase1 += TwoPi * freq * dt;
        const float body = static_cast<float>(std::sin(v.phase1));
        const float click = (0.25f + 0.65f * tone + 0.55f * v.accent) * std::exp(-t / 0.0024f)
                          * static_cast<float>(std::sin(v.phase1 * 3.5));
        const float ampEnv = std::exp(-t / decayTime);
        const float raw = (body * ampEnv + click) * (1.15f + 0.35f * tone + 0.55f * v.accent);
        out = std::tanh(raw);
        break;
    }
    case SD: {
        // TR-808 Snare Drum: dual bridged-T resonators (180 Hz & 330 Hz) + filtered noise wires ("Snappy").
        const float noiseDecay = 0.065f + 0.28f * decay;
        const float bodyDecay = 0.055f + 0.08f * decay;
        if (t > std::max(noiseDecay, bodyDecay) * 5.0f) {
            v.active = false;
            return 0.0f;
        }
        const float pEnv = 1.0f + (0.55f + 0.45f * v.accent) * std::exp(-t / 0.012f);
        v.phase1 += TwoPi * (178.0f * pitchScale * pEnv) * dt;
        v.phase2 += TwoPi * (332.0f * pitchScale * pEnv) * dt;
        const float bodyMix = (1.0f - 0.4f * tone) * static_cast<float>(std::sin(v.phase1))
                            + (0.45f + 0.45f * tone) * static_cast<float>(std::sin(v.phase2));
        const float body = bodyMix * std::exp(-t / bodyDecay);

        float hp = 0.0f;
        svfStep(nextNoise(), 0.26f + 0.16f * tune + 0.08f * v.accent, 0.55f, v.lp1, v.bp1, hp);
        const float wires = (0.55f * v.bp1 + 0.45f * hp) * std::exp(-t / noiseDecay)
                          * (0.2f + 1.35f * tone + 0.65f * v.accent);
        out = std::tanh((body * 0.85f + wires) * (1.1f + 0.4f * v.accent));
        break;
    }
    case LT:
    case MT:
    case HT: {
        // TR-808 Low / Mid / High Tom / Conga.
        const float baseCenter = (voiceIndex == LT) ? 98.0f : (voiceIndex == MT ? 148.0f : 220.0f);
        const float decayTime = (voiceIndex == LT ? 0.14f : (voiceIndex == MT ? 0.11f : 0.09f)) * (0.5f + 1.4f * decay);
        if (t > decayTime * 4.5f) {
            v.active = false;
            return 0.0f;
        }
        const float sweepTime = (voiceIndex == LT) ? 0.052f : (voiceIndex == MT ? 0.042f : 0.034f);
        const float freq = baseCenter * pitchScale
                         * (1.0f + (0.48f + 0.25f * tone + 0.45f * v.accent) * std::exp(-t / sweepTime));
        v.phase1 += TwoPi * freq * dt;
        const float body = static_cast<float>(std::sin(v.phase1)) * std::exp(-t / decayTime);
        const float impact = nextNoise() * std::exp(-t / 0.0045f) * (0.18f * tone + 0.32f * v.accent);
        out = std::tanh((body + impact) * (1.15f + 0.4f * v.accent));
        break;
    }
    case RS: {
        // TR-808 Rim Shot / Claves (Tone morphs toward pure Claves resonant ping).
        const float decayTime = 0.018f + 0.045f * decay;
        if (t > decayTime * 5.0f) {
            v.active = false;
            return 0.0f;
        }
        v.phase1 += TwoPi * (465.0f * pitchScale) * dt;
        v.phase2 += TwoPi * ((1720.0f + 680.0f * tone) * pitchScale) * dt;
        const float rim = std::clamp(static_cast<float>((std::sin(v.phase1) * 0.9 + std::sin(v.phase2) * 1.1)
                                                        * (1.0f + 0.6f * v.accent)), -1.0f, 1.0f)
                        * std::exp(-t / (0.012f + 0.02f * decay));
        const float clave = static_cast<float>(std::sin(v.phase2)) * std::exp(-t / decayTime);
        out = (1.0f - tone) * rim + tone * clave;
        break;
    }
    case CP: {
        // TR-808 Hand Clap: 3 staggered 10.5ms micro-slaps + reverberant tail on bandpass noise.
        const float tailDecay = 0.09f + 0.38f * decay;
        if (t > 0.035f + tailDecay * 4.8f) {
            v.active = false;
            return 0.0f;
        }
        float env = 0.0f;
        if (t < 0.0105f) {
            env = std::exp(-t / 0.0042f);
        } else if (t < 0.021f) {
            env = std::exp(-(t - 0.0105f) / 0.0042f);
        } else if (t < 0.0315f) {
            env = std::exp(-(t - 0.021f) / 0.0042f);
        } else {
            const float rt = t - 0.0315f;
            env = 0.85f * std::exp(-rt / 0.012f) + (0.52f + 0.25f * v.accent) * std::exp(-rt / tailDecay);
        }
        float hp = 0.0f;
        svfStep(nextNoise(), (0.14f + 0.10f * tune) * (0.85f + 0.35f * tone + 0.25f * v.accent), 0.38f, v.lp1, v.bp1, hp);
        out = std::tanh(v.bp1 * env * (2.1f + 0.8f * v.accent));
        break;
    }
    case CB: {
        // TR-808 Cowbell: 540 Hz and 800 Hz square waves through resonant bandpass filter.
        const float slowDecay = 0.075f + 0.32f * decay;
        if (t > slowDecay * 4.8f) {
            v.active = false;
            return 0.0f;
        }
        v.phase1 += TwoPi * (540.0f * pitchScale) * dt;
        v.phase2 += TwoPi * (800.0f * pitchScale) * dt;
        const float sq1 = std::sin(v.phase1) >= 0.0 ? 1.0f : -1.0f;
        const float sq2 = std::sin(v.phase2) >= 0.0 ? 1.0f : -1.0f;
        float hp = 0.0f;
        svfStep((sq1 + sq2) * 0.5f, 0.13f + 0.08f * tone + 0.06f * v.accent, 0.32f, v.lp1, v.bp1, hp);
        const float env = (0.65f + 0.45f * v.accent) * std::exp(-t / 0.016f) + 0.45f * std::exp(-t / slowDecay);
        out = std::tanh(v.bp1 * env * 2.1f);
        break;
    }
    case MA: {
        // TR-808 Maracas: crisp attack-decay high-pass noise shaker.
        const float decayTime = 0.018f + 0.055f * decay;
        if (t > 0.006f + decayTime * 4.5f) {
            v.active = false;
            return 0.0f;
        }
        const float env = (t < 0.005f) ? (t / 0.005f) : std::exp(-(t - 0.005f) / decayTime);
        float hp = 0.0f;
        svfStep(nextNoise(), 0.52f + 0.25f * tone, 0.7f, v.lp1, v.bp1, hp);
        out = hp * env * (0.9f + 0.45f * v.accent);
        break;
    }
    case CY:
    case OH:
    case CH: {
        // TR-808 6-oscillator metallic bank for Cymbal, Open Hi-Hat, and Closed Hi-Hat.
        float decayTime = 0.042f;
        if (voiceIndex == CY)
            decayTime = 0.28f + 1.45f * (decay * decay);
        else if (voiceIndex == OH)
            decayTime = 0.12f + 0.52f * decay;
        else
            decayTime = 0.022f + 0.065f * decay;

        if (t > decayTime * 4.8f) {
            v.active = false;
            return 0.0f;
        }

        float metalSum = 0.0f;
        for (int m = 0; m < 6; ++m) {
            v.metalPhases[m] += TwoPi * (kMetalFreqs[m] * pitchScale) * dt;
            metalSum += (std::sin(v.metalPhases[m]) >= 0.0) ? 1.0f : -1.0f;
        }
        metalSum = (metalSum / 6.0f) * 0.75f + nextNoise() * 0.25f;

        float hp1 = 0.0f;
        float hp2 = 0.0f;
        const float cutoff = (voiceIndex == CY) ? (0.38f + 0.22f * tone) : (0.58f + 0.22f * tone);
        svfStep(metalSum, cutoff, 0.55f, v.lp1, v.bp1, hp1);
        svfStep(hp1, std::min(0.88f, cutoff + 0.18f), 0.65f, v.lp2, v.bp2, hp2);

        float env = std::exp(-t / decayTime);
        if (voiceIndex == CY) {
            const float punch = (0.45f + 0.35f * v.accent) * std::exp(-t / 0.028f);
            env = 0.65f * env + punch;
        }
        out = std::tanh((0.4f * v.bp1 + 0.75f * hp2) * env * (1.55f + 0.55f * v.accent));
        break;
    }
    default:
        v.active = false;
        return 0.0f;
    }

    v.ageSeconds += dt;
    return out * p.level * v.velocity;
}

float Synth808::renderFrames(float *outStereo, int frames) {
    const float dt = 1.0f / static_cast<float>(SampleRate);
    bool anySolo = false;
    for (int i = 0; i < VoiceCount; ++i) {
        if (m_params[i].solo) {
            anySolo = true;
            break;
        }
    }

    float peak = 0.0f;
    for (int f = 0; f < frames; ++f) {
        float left = 0.0f;
        float right = 0.0f;

        for (int i = 0; i < VoiceCount; ++i) {
            ActiveVoice &v = m_voices[i];
            if (!v.active)
                continue;
            const VoiceParams &p = m_params[i];
            const float sample = renderSingleVoice(i, v, p, dt);
            if (p.muted || (anySolo && !p.solo))
                continue;

            const float pan = kMetadata[i].pan;
            const float lGain = std::clamp(1.0f - std::max(0.0f, pan), 0.0f, 1.0f);
            const float rGain = std::clamp(1.0f + std::min(0.0f, pan), 0.0f, 1.0f);
            left += sample * lGain;
            right += sample * rGain;
        }

        // Master transistor overdrive stage + master output volume.
        left = processTransistorChannel(left * 0.9f, m_masterDrive, m_driveSubL, m_driveLpL, m_dcPrevInL, m_dcPrevOutL);
        right = processTransistorChannel(right * 0.9f, m_masterDrive, m_driveSubR, m_driveLpR, m_dcPrevInR, m_dcPrevOutR);
        left = std::tanh(left * m_masterVolume);
        right = std::tanh(right * m_masterVolume);

        outStereo[f * 2] = left;
        outStereo[f * 2 + 1] = right;
        peak = std::max({peak, std::abs(left), std::abs(right)});
    }
    return peak;
}

bool Synth808::writeWavFile(const QString &path, const QVector<float> &stereoSamples, int sampleRate,
                            QString *errorOut) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }

    const quint32 numSamples = static_cast<quint32>(stereoSamples.size());
    const quint16 numChannels = 2;
    const quint16 bitsPerSample = 16;
    const quint32 byteRate = static_cast<quint32>(sampleRate) * numChannels * (bitsPerSample / 8);
    const quint16 blockAlign = numChannels * (bitsPerSample / 8);
    const quint32 dataChunkSize = numSamples * sizeof(qint16);
    const quint32 riffChunkSize = 36 + dataChunkSize;

    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);

    out.writeRawData("RIFF", 4);
    out << riffChunkSize;
    out.writeRawData("WAVE", 4);

    out.writeRawData("fmt ", 4);
    out << quint32(16); // PCM chunk size
    out << quint16(1);  // AudioFormat = 1 (PCM)
    out << numChannels;
    out << quint32(sampleRate);
    out << byteRate;
    out << blockAlign;
    out << bitsPerSample;

    out.writeRawData("data", 4);
    out << dataChunkSize;

    for (float s : stereoSamples) {
        const float clamped = std::clamp(s, -1.0f, 1.0f);
        const qint16 pcm = static_cast<qint16>(std::lrint(clamped * 32767.0f));
        out << pcm;
    }

    if (!file.commit()) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }
    return true;
}
