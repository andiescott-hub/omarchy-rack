#include "fxdsp.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
}

// ============================================================================
// TapeDelayDsp
// ============================================================================

TapeDelayDsp::TapeDelayDsp()
    : m_bufL(MaxDelaySamples, 0.0f),
      m_bufR(MaxDelaySamples, 0.0f) {
    reset();
}

void TapeDelayDsp::reset() {
    std::fill(m_bufL.begin(), m_bufL.end(), 0.0f);
    std::fill(m_bufR.begin(), m_bufR.end(), 0.0f);
    m_writeIdx = 0;
    m_smoothedDelaySamples = divisionToMs(m_params.syncDivision, m_bpm, m_params.timeMs) * (SampleRate / 1000.0f);
    m_wowPhase = 0.0;
    m_flutterPhase = 0.0;
    m_lpL = m_lpR = 0.0f;
    m_hpL = m_hpR = 0.0f;
    m_dcInL = m_dcOutL = 0.0f;
    m_dcInR = m_dcOutR = 0.0f;
}

QStringList TapeDelayDsp::divisionLabels() {
    return {"Free", "1/16", "1/16D", "1/8", "1/8D", "1/4", "1/4D", "1/2"};
}

float TapeDelayDsp::divisionToMs(int division, double bpm, float freeMs) {
    const double clampedBpm = std::clamp(bpm, 40.0, 240.0);
    const double quarterMs = 60000.0 / clampedBpm;
    double ms = freeMs;
    switch (division) {
    case 1: ms = quarterMs * 0.25; break;  // 1/16
    case 2: ms = quarterMs * 0.375; break; // 1/16D
    case 3: ms = quarterMs * 0.50; break;  // 1/8
    case 4: ms = quarterMs * 0.75; break;  // 1/8D (classic dub dotted eighth!)
    case 5: ms = quarterMs * 1.00; break;  // 1/4
    case 6: ms = quarterMs * 1.50; break;  // 1/4D
    case 7: ms = quarterMs * 2.00; break;  // 1/2
    default: ms = std::clamp(freeMs, 35.0f, 1500.0f); break;
    }
    return static_cast<float>(std::clamp(ms, 30.0, 2400.0));
}

float TapeDelayDsp::readCubic(const QVector<float> &buf, float delaySamples) const {
    const float clamped = std::clamp(delaySamples, 2.0f, static_cast<float>(MaxDelaySamples - 4));
    float readPos = static_cast<float>(m_writeIdx) - clamped;
    while (readPos < 0.0f)
        readPos += static_cast<float>(MaxDelaySamples);

    const int i1 = static_cast<int>(readPos) % MaxDelaySamples;
    const float f = readPos - std::floor(readPos);
    const int i0 = (i1 - 1 + MaxDelaySamples) % MaxDelaySamples;
    const int i2 = (i1 + 1) % MaxDelaySamples;
    const int i3 = (i1 + 2) % MaxDelaySamples;

    const float y0 = buf[i0];
    const float y1 = buf[i1];
    const float y2 = buf[i2];
    const float y3 = buf[i3];

    // 4-point Hermite cubic interpolation preserves high frequencies during tape pitch wobble.
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + c0;
}

float TapeDelayDsp::process(const float *inStereo, float *outStereo, int frames) {
    if (!inStereo || !outStereo || frames <= 0)
        return 0.0f;

    const float targetMs = divisionToMs(m_params.syncDivision, m_bpm, m_params.timeMs);
    const float targetSamples = targetMs * (static_cast<float>(SampleRate) / 1000.0f);

    // Smooth tape capstan motor inertia (~65 ms slew) yields classic analog pitch glide on time changes.
    const float delaySlew = 1.0f - std::exp(-1.0f / (0.065f * SampleRate));

    const float feedback = std::clamp(m_params.feedback, 0.0f, 1.15f);
    const float wowAmt = std::clamp(m_params.wow, 0.0f, 1.0f);
    const float tone = std::clamp(m_params.tone, 0.0f, 1.0f);
    const float drive = std::clamp(m_params.drive, 0.0f, 1.0f);
    const float spread = std::clamp(m_params.spread, 0.0f, 1.0f);

    // Tone LP cutoff 650 Hz .. 10500 Hz inside feedback loop; HP ~115 Hz trims mud.
    const float lpHz = 650.0f * std::pow(16.0f, tone);
    const float lpAlpha = std::clamp(static_cast<float>(kTwoPi) * lpHz / (static_cast<float>(kTwoPi) * lpHz + SampleRate), 0.02f, 0.92f);
    const float hpAlpha = 0.016f;

    const double wowInc = 0.52 / SampleRate;
    const double flutterInc = 5.9 / SampleRate;

    const float satGain = 1.0f + drive * 3.4f;
    const float satNorm = 1.0f / std::tanh(satGain * 0.72f);

    float peak = 0.0f;

    for (int i = 0; i < frames; ++i) {
        m_smoothedDelaySamples += (targetSamples - m_smoothedDelaySamples) * delaySlew;

        m_wowPhase += wowInc;
        if (m_wowPhase >= 1.0) m_wowPhase -= 1.0;
        m_flutterPhase += flutterInc;
        if (m_flutterPhase >= 1.0) m_flutterPhase -= 1.0;

        // Dual LFO wow & flutter in samples (up to ~7 ms peak-to-peak wobble).
        const float modL = static_cast<float>(
            std::sin(kTwoPi * m_wowPhase) * 145.0 * wowAmt +
            std::sin(kTwoPi * m_flutterPhase) * 18.0 * wowAmt);
        const float modR = static_cast<float>(
            std::sin(kTwoPi * (m_wowPhase + 0.17)) * 145.0 * wowAmt +
            std::sin(kTwoPi * (m_flutterPhase + 0.31)) * 18.0 * wowAmt);

        // Slight stereo tape-head offset widens image naturally when spread > 0.
        const float headOffsetR = spread * 0.032f * m_smoothedDelaySamples;
        const float dL = std::max(128.0f, m_smoothedDelaySamples + modL);
        const float dR = std::max(128.0f, m_smoothedDelaySamples + headOffsetR + modR);

        const float tapL = readCubic(m_bufL, dL);
        const float tapR = readCubic(m_bufR, dR);

        // Warm analog feedback tone shaping (LP + gentle HP) + magnetic tape saturation.
        m_lpL += lpAlpha * (tapL - m_lpL);
        m_lpR += lpAlpha * (tapR - m_lpR);
        m_hpL += hpAlpha * (m_lpL - m_hpL);
        m_hpR += hpAlpha * (m_lpR - m_hpR);
        const float shapedL = m_lpL - m_hpL * 0.65f;
        const float shapedR = m_lpR - m_hpR * 0.65f;

        // Ping-pong cross-feedback controlled smoothly by `spread`.
        const float fbL = shapedL * (1.0f - spread * 0.72f) + shapedR * (spread * 0.72f);
        const float fbR = shapedR * (1.0f - spread * 0.72f) + shapedL * (spread * 0.72f);

        const float inL = inStereo[i * 2];
        const float inR = inStereo[i * 2 + 1];

        // Asymmetric magnetic tape saturation prevents feedback blowup even >100%.
        const float bias = 0.05f * drive;
        const float writeL = (std::tanh((inL + fbL * feedback) * satGain + bias) - std::tanh(bias)) * satNorm * 0.74f;
        const float writeR = (std::tanh((inR + fbR * feedback) * satGain - bias) + std::tanh(bias)) * satNorm * 0.74f;

        m_bufL[m_writeIdx] = std::clamp(writeL, -1.2f, 1.2f);
        m_bufR[m_writeIdx] = std::clamp(writeR, -1.2f, 1.2f);
        m_writeIdx = (m_writeIdx + 1) % MaxDelaySamples;

        // DC blocker on wet output.
        const float outL = tapL - m_dcInL + 0.996f * m_dcOutL;
        m_dcInL = tapL;
        m_dcOutL = outL;
        const float outR = tapR - m_dcInR + 0.996f * m_dcOutR;
        m_dcInR = tapR;
        m_dcOutR = outR;

        outStereo[i * 2] = std::clamp(outL, -1.0f, 1.0f);
        outStereo[i * 2 + 1] = std::clamp(outR, -1.0f, 1.0f);
        peak = std::max(peak, std::max(std::abs(outStereo[i * 2]), std::abs(outStereo[i * 2 + 1])));
    }

    return peak;
}

// ============================================================================
// AnalogChorusDsp
// ============================================================================

AnalogChorusDsp::AnalogChorusDsp()
    : m_bufL(MaxChorusSamples, 0.0f),
      m_bufR(MaxChorusSamples, 0.0f) {
    reset();
}

void AnalogChorusDsp::reset() {
    std::fill(m_bufL.begin(), m_bufL.end(), 0.0f);
    std::fill(m_bufR.begin(), m_bufR.end(), 0.0f);
    m_writeIdx = 0;
    m_lfoPhase1 = 0.0;
    m_lfoPhase2 = 0.25;
    m_lpL = m_lpR = 0.0f;
}

QStringList AnalogChorusDsp::modeLabels() {
    return {"I", "II", "I+II"};
}

float AnalogChorusDsp::readLinear(const QVector<float> &buf, float delaySamples) const {
    const float clamped = std::clamp(delaySamples, 1.0f, static_cast<float>(MaxChorusSamples - 2));
    float readPos = static_cast<float>(m_writeIdx) - clamped;
    while (readPos < 0.0f)
        readPos += static_cast<float>(MaxChorusSamples);
    const int i0 = static_cast<int>(readPos) % MaxChorusSamples;
    const int i1 = (i0 + 1) % MaxChorusSamples;
    const float f = readPos - std::floor(readPos);
    return buf[i0] + (buf[i1] - buf[i0]) * f;
}

float AnalogChorusDsp::process(const float *inStereo, float *outStereo, int frames) {
    if (!inStereo || !outStereo || frames <= 0)
        return 0.0f;

    const int mode = std::clamp(m_params.mode, 0, 2);
    const float rateParam = std::clamp(m_params.rate, 0.0f, 1.0f);
    const float depthParam = std::clamp(m_params.depth, 0.0f, 1.0f);
    const float width = std::clamp(m_params.width, 0.0f, 1.0f);
    const float tone = std::clamp(m_params.tone, 0.0f, 1.0f);

    // Juno-style BBD LFO rates scaled smoothly by the Rate knob.
    const float baseRate1 = (mode == 0) ? 0.45f : (mode == 1 ? 0.82f : 0.55f);
    const float rateScale = 0.28f * std::pow(14.0f, rateParam); // ~0.28x .. 3.9x
    const double inc1 = (baseRate1 * rateScale) / SampleRate;
    const double inc2 = (baseRate1 * rateScale * 1.63) / SampleRate;

    // Base BBD center delay ~9..14 ms + modulation excursion up to ~7 ms.
    const float baseDelay = (mode == 0) ? 380.0f : (mode == 1 ? 490.0f : 440.0f);
    const float modDepth = ((mode == 0) ? 140.0f : (mode == 1 ? 260.0f : 230.0f)) * depthParam;

    const float lpHz = 1400.0f * std::pow(10.0f, tone);
    const float lpAlpha = std::clamp(static_cast<float>(kTwoPi) * lpHz / (static_cast<float>(kTwoPi) * lpHz + SampleRate), 0.05f, 0.95f);

    float peak = 0.0f;

    for (int i = 0; i < frames; ++i) {
        const float inL = inStereo[i * 2];
        const float inR = inStereo[i * 2 + 1];

        m_bufL[m_writeIdx] = inL;
        m_bufR[m_writeIdx] = inR;

        m_lfoPhase1 += inc1;
        if (m_lfoPhase1 >= 1.0) m_lfoPhase1 -= 1.0;
        m_lfoPhase2 += inc2;
        if (m_lfoPhase2 >= 1.0) m_lfoPhase2 -= 1.0;

        // Smooth triangle-blended sine gives classic BBD linear pitch sweep character.
        const float s1L = static_cast<float>(std::sin(kTwoPi * m_lfoPhase1));
        const float s1R = static_cast<float>(std::sin(kTwoPi * (m_lfoPhase1 + 0.5))); // opposite phase
        const float s2L = static_cast<float>(std::sin(kTwoPi * (m_lfoPhase2 + 0.25)));
        const float s2R = static_cast<float>(std::sin(kTwoPi * (m_lfoPhase2 + 0.75)));

        float wetL = 0.0f;
        float wetR = 0.0f;

        if (mode < 2) {
            const float vL = readLinear(m_bufL, baseDelay + s1L * modDepth);
            const float vR = readLinear(m_bufR, baseDelay + s1R * modDepth);
            const float crossL = readLinear(m_bufR, baseDelay * 1.18f + s2L * modDepth * 0.65f);
            const float crossR = readLinear(m_bufL, baseDelay * 1.18f + s2R * modDepth * 0.65f);
            wetL = vL * 0.68f + crossL * 0.32f;
            wetR = vR * 0.68f + crossR * 0.32f;
        } else {
            // Mode I+II: rich 4-tap dual BBD ensemble!
            const float aL = readLinear(m_bufL, baseDelay + s1L * modDepth);
            const float bL = readLinear(m_bufR, baseDelay * 1.32f + s2L * modDepth * 0.85f);
            const float aR = readLinear(m_bufR, baseDelay + s1R * modDepth);
            const float bR = readLinear(m_bufL, baseDelay * 1.32f + s2R * modDepth * 0.85f);
            wetL = 0.56f * (aL + bL);
            wetR = 0.56f * (aR + bR);
        }

        // BBD analog anti-aliasing low-pass warmth.
        m_lpL += lpAlpha * (wetL - m_lpL);
        m_lpR += lpAlpha * (wetR - m_lpR);

        // Mid/Side stereo width control.
        const float mid = 0.5f * (m_lpL + m_lpR);
        const float side = 0.5f * (m_lpL - m_lpR) * (0.25f + width * 1.15f);
        const float outL = std::tanh((mid + side) * 1.05f);
        const float outR = std::tanh((mid - side) * 1.05f);

        m_writeIdx = (m_writeIdx + 1) % MaxChorusSamples;

        outStereo[i * 2] = std::clamp(outL, -1.0f, 1.0f);
        outStereo[i * 2 + 1] = std::clamp(outR, -1.0f, 1.0f);
        peak = std::max(peak, std::max(std::abs(outStereo[i * 2]), std::abs(outStereo[i * 2 + 1])));
    }

    return peak;
}
