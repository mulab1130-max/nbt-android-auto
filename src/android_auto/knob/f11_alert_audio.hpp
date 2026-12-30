#ifndef F11_ALERT_AUDIO_HPP
#define F11_ALERT_AUDIO_HPP

// BMW F11 NEXT6 R5 — Dual-engine alert synthesizer (48 kHz, 16-bit true stereo).
//   - kStyleGongClassic: warm BMW Gong (Warmup/Advisory luxury 3-chord, Warning heavy F4-F4, DPF modern L).
//   - kStyleBmwOem:      FM metallic strike + L/R micro-detune + stereo cabin early reflections
//                        (TJA D4->D5 ON / OFF-5 A4->D4 OFF, Overspeed SP-2 D5->F#5, Preview E4->G4).
// Pure header (C++98/C++0x compatible, -fno-exceptions -fno-rtti).

#include "f11_alert.hpp"
#include <math.h>
#include <stdint.h>
#include <vector>

namespace f11audio {

enum { SAMPLE_RATE = 48000 };

enum Style {
    kStyleGongClassic = 0,
    kStyleBmwOem      = 1
};

struct Note {
    double freqHz;
    int startMs;
    int durMs;
    double gain;
    double dec;
};

inline Note makeNote(double freqHz, int startMs, int durMs, double gain, double dec) {
    Note n;
    n.freqHz = freqHz;
    n.startMs = startMs;
    n.durMs = durMs;
    n.gain = gain;
    n.dec = dec;
    return n;
}

inline Style motifFor(int toneId, std::vector<Note>& notes) {
    notes.clear();
    switch (toneId) {
        case f11alert::kAlertWarmupDone:     // Luxury 3-chord strum (C4-E4-G4, classic BMW Gong)
        case f11alert::kAlertTurboCooldown:
        case f11alert::kAlertDpfSoon:
            notes.push_back(makeNote(261.63, 0,   580, 0.62, 3.8));
            notes.push_back(makeNote(329.63, 22,  560, 0.55, 4.0));
            notes.push_back(makeNote(392.00, 44,  540, 0.55, 4.2));
            return kStyleGongClassic;

        case f11alert::kAlertColdOverload:   // Heavy double-tap warning (F4 - F4, classic BMW Gong)
        case f11alert::kAlertLowVolt:
        case f11alert::kAlertOvertemp:
        case f11alert::kAlertDpfPark:
            notes.push_back(makeNote(349.23, 0,   320, 1.00, 4.5));
            notes.push_back(makeNote(349.23, 250, 480, 1.00, 4.5));
            return kStyleGongClassic;

        case f11alert::kAlertDpfStart:       // BMW modern resolving chord L ON (F+C -> G+C)
            notes.push_back(makeNote(349.23, 0,   180, 0.56, 6.0));
            notes.push_back(makeNote(523.25, 0,   620, 0.52, 3.8));
            notes.push_back(makeNote(392.00, 150, 480, 0.64, 4.2));
            return kStyleGongClassic;

        case f11alert::kAlertDpfEnd:         // BMW modern resolving chord L OFF (G+D -> E)
            notes.push_back(makeNote(392.00, 0,   180, 0.52, 6.8));
            notes.push_back(makeNote(587.33, 0,   160, 0.44, 7.5));
            notes.push_back(makeNote(329.63, 140, 400, 0.72, 4.8));
            return kStyleGongClassic;

        case f11alert::kAlertTjaOn:          // Acoustic D4 -> D5 octave spread (bmw_oem stereo)
            notes.push_back(makeNote(293.66, 0,   340, 0.84, 5.2));
            notes.push_back(makeNote(587.33, 55,  320, 0.62, 5.6));
            return kStyleBmwOem;

        case f11alert::kAlertTjaOff:         // OFF-5 smooth 5th drop A4 -> D4 (bmw_oem stereo)
            notes.push_back(makeNote(440.00, 0,   220, 0.80, 6.2));
            notes.push_back(makeNote(293.66, 105, 350, 0.92, 5.2));
            return kStyleBmwOem;

        case f11alert::kAlertOverspeed:      // SP-2 BMW OEM 2-stage D5 -> F#5 (bmw_oem stereo)
            notes.push_back(makeNote(587.33, 0,   190, 0.94, 6.5));
            notes.push_back(makeNote(739.99, 145, 310, 1.00, 5.0));
            return kStyleBmwOem;

        case f11alert::kAlertPreview:        // Settings volume preview E4 -> G4 (bmw_oem stereo)
            notes.push_back(makeNote(329.63, 0,   210, 0.86, 6.0));
            notes.push_back(makeNote(392.00, 115, 320, 0.96, 4.8));
            return kStyleBmwOem;

        default:
            return kStyleGongClassic;
    }
}

inline double softclip(double x, double ceil, double knee) {
    const double t = knee * ceil;
    const double r = ceil - t;
    const double a = x < 0.0 ? -x : x;
    if (a <= t) return x;
    const double u = (a - t) / r;
    double y;
    if (u >= 3.0) y = ceil;
    else {
        const double u2 = u * u;
        y = t + r * (u * (27.0 + u2) / (27.0 + 9.0 * u2));
    }
    return x < 0.0 ? -y : y;
}

// Synthesize interleaved stereo int16 PCM (L, R, L, R...).
// Returns number of stereo frames generated (0 when volPct <= 0 or unknown toneId).
inline size_t synthChimeStereo(int toneId, int volPct, std::vector<int16_t>& outPcm) {
    outPcm.clear();
    if (volPct <= 0) return 0;
    if (volPct > 100) volPct = 100;
    std::vector<Note> notes;
    const Style style = motifFor(toneId, notes);
    if (notes.empty()) return 0;

    int endMs = 0;
    for (size_t i = 0; i < notes.size(); ++i) {
        int e = notes[i].startMs + notes[i].durMs;
        if (e > endMs) endMs = e;
    }
    const int leadMs = 60;
    const int tailMs = 200;
    const size_t totalFrames = (size_t)(((long long)(leadMs + endMs + tailMs) * SAMPLE_RATE) / 1000LL);
    std::vector<double> rawL(totalFrames, 0.0);
    std::vector<double> rawR(totalFrames, 0.0);

    const double master = (style == kStyleBmwOem ? 30500.0 : 27500.0) * ((double)volPct / 100.0);
    const double pi  = 3.141592653589793;
    const double pi2 = 6.283185307179586;

    for (size_t ni = 0; ni < notes.size(); ++ni) {
        const Note& nt = notes[ni];
        const size_t f0 = (size_t)(((long long)(leadMs + nt.startMs) * SAMPLE_RATE) / 1000LL);
        const size_t fn = (size_t)(((long long)nt.durMs * SAMPLE_RATE) / 1000LL);
        const double durSec = (double)nt.durMs / 1000.0;

        for (size_t k = 0; k < fn && f0 + k < totalFrames; ++k) {
            const double t = (double)k / (double)SAMPLE_RATE;
            double sigL = 0.0;
            double sigR = 0.0;
            double env = 1.0;

            if (style == kStyleBmwOem) {
                const double atk = (t < 0.002) ? (t / 0.002) : 1.0;
                double rel = 1.0;
                if (t > durSec - 0.025) {
                    rel = (durSec - t) / 0.025;
                    if (rel < 0.0) rel = 0.0;
                }
                env = atk * (0.42 * exp(-t * 11.0) + 0.58 * exp(-t * nt.dec)) * rel;
                const double wL = pi2 * nt.freqHz * 1.0007 * t;
                const double wR = pi2 * nt.freqHz * 0.9993 * t;
                const double fmL = 1.15 * exp(-t * 28.0) * sin(2.0 * wL) +
                                   0.35 * exp(-t * 45.0) * sin(3.01 * wL);
                const double fmR = 1.15 * exp(-t * 28.0) * sin(2.0 * wR) +
                                   0.35 * exp(-t * 45.0) * sin(3.01 * wR);
                sigL = (sin(wL + fmL) + 0.18 * exp(-t * 14.0) * sin(2.0 * wL) +
                        0.05 * exp(-t * 32.0) * sin(4.02 * wL)) / 1.25;
                sigR = (sin(wR + fmR) + 0.18 * exp(-t * 14.0) * sin(2.0 * wR) +
                        0.05 * exp(-t * 32.0) * sin(4.02 * wR)) / 1.25;
            } else {
                const double atk = (t < 0.008) ? 0.5 * (1.0 - cos(pi * t / 0.008)) : 1.0;
                double rel = 1.0;
                if (t > durSec - 0.030) {
                    rel = (durSec - t) / 0.030;
                    if (rel < 0.0) rel = 0.0;
                }
                env = atk * exp(-t * nt.dec) * rel;
                const double w = pi2 * nt.freqHz * t;
                const double m = (sin(w) + 0.35 * sin(2.0 * w) * exp(-t * 6.0) +
                                  0.14 * sin(3.0 * w) * exp(-t * 10.0) +
                                  0.06 * sin(0.5 * w)) / 1.4;
                sigL = m;
                sigR = m;
            }

            rawL[f0 + k] += sigL * env * nt.gain * master;
            rawR[f0 + k] += sigR * env * nt.gain * master;
        }
    }

    outPcm.assign(totalFrames * 2u, 0);
    const size_t d1 = 912;   // 19 ms @ 48 kHz
    const size_t d2 = 1584;  // 33 ms @ 48 kHz
    const bool useEr = (style == kStyleBmwOem);

    for (size_t i = 0; i < totalFrames; ++i) {
        double l = rawL[i];
        double r = rawR[i];
        if (useEr) {
            if (i >= d1) { l += rawR[i - d1] * 0.11; r += rawL[i - d1] * 0.11; }
            if (i >= d2) { l += rawL[i - d2] * 0.06; r += rawR[i - d2] * 0.06; }
        }
        l = softclip(l, 31500.0, 0.82);
        r = softclip(r, 31500.0, 0.82);
        if (l > 32767.0) l = 32767.0;
        else if (l < -32768.0) l = -32768.0;
        if (r > 32767.0) r = 32767.0;
        else if (r < -32768.0) r = -32768.0;
        outPcm[i * 2u]      = (int16_t)l;
        outPcm[i * 2u + 1u] = (int16_t)r;
    }
    return totalFrames;
}

} // namespace f11audio

#endif // F11_ALERT_AUDIO_HPP
