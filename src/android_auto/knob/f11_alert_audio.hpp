#ifndef F11_ALERT_AUDIO_HPP
#define F11_ALERT_AUDIO_HPP

// BMW F11 NEXT6 R5 — Soft harmonic chime PCM synthesizer (48 kHz, 16-bit stereo).
// Pure header (C++98/C++0x compatible) so host unit tests verify motifs, clipping, and volume scaling.

#include "f11_alert.hpp"
#include <math.h>
#include <stdint.h>
#include <vector>

namespace f11audio {

enum { SAMPLE_RATE = 48000 };

struct Note {
    double freqHz;
    int startMs;
    int durMs;
    double gain;
};

inline void motifFor(int toneId, std::vector<Note>& notes) {
    notes.clear();
    Note n;
    switch (toneId) {
        case f11alert::kAlertWarmupDone:     // Warm rising 2-note chime (C5 -> G5)
        case f11alert::kAlertDpfStart:
            n.freqHz = 523.25; n.startMs = 0;   n.durMs = 170; n.gain = 0.85; notes.push_back(n);
            n.freqHz = 783.99; n.startMs = 150; n.durMs = 280; n.gain = 1.00; notes.push_back(n);
            break;
        case f11alert::kAlertTjaOn:          // Crisp ascending (E5 -> A5)
            n.freqHz = 659.25; n.startMs = 0;   n.durMs = 140; n.gain = 0.85; notes.push_back(n);
            n.freqHz = 880.00; n.startMs = 120; n.durMs = 220; n.gain = 1.00; notes.push_back(n);
            break;
        case f11alert::kAlertTjaOff:         // Gentle descending (A5 -> E5)
            n.freqHz = 880.00; n.startMs = 0;   n.durMs = 140; n.gain = 0.80; notes.push_back(n);
            n.freqHz = 659.25; n.startMs = 120; n.durMs = 240; n.gain = 0.90; notes.push_back(n);
            break;
        case f11alert::kAlertDpfEnd:         // Warm resolving descending (G5 -> C5)
            n.freqHz = 783.99; n.startMs = 0;   n.durMs = 160; n.gain = 0.85; notes.push_back(n);
            n.freqHz = 523.25; n.startMs = 145; n.durMs = 300; n.gain = 1.00; notes.push_back(n);
            break;
        case f11alert::kAlertColdOverload:   // Urgent warning double-chime (A5 - A5)
        case f11alert::kAlertLowVolt:
        case f11alert::kAlertOvertemp:
        case f11alert::kAlertDpfPark:
            n.freqHz = 880.00; n.startMs = 0;   n.durMs = 180; n.gain = 1.00; notes.push_back(n);
            n.freqHz = 880.00; n.startMs = 220; n.durMs = 260; n.gain = 1.00; notes.push_back(n);
            break;
        case f11alert::kAlertOverspeed:      // Quick attention alert (G5 -> C6)
            n.freqHz = 783.99; n.startMs = 0;   n.durMs = 120; n.gain = 0.95; notes.push_back(n);
            n.freqHz = 1046.5; n.startMs = 130; n.durMs = 180; n.gain = 1.00; notes.push_back(n);
            break;
        case f11alert::kAlertTurboCooldown:  // Gentle single advisory chime (F5)
        case f11alert::kAlertDpfSoon:
            n.freqHz = 698.46; n.startMs = 0;   n.durMs = 320; n.gain = 0.85; notes.push_back(n);
            break;
        case f11alert::kAlertPreview:        // Settings volume preview (E5 -> G5)
            n.freqHz = 659.25; n.startMs = 0;   n.durMs = 130; n.gain = 0.80; notes.push_back(n);
            n.freqHz = 783.99; n.startMs = 110; n.durMs = 210; n.gain = 0.90; notes.push_back(n);
            break;
        default:
            break;
    }
}

// Synthesize interleaved stereo int16 PCM (L, R, L, R...) with 15 ms cosine attack/release.
// Returns number of stereo frames generated (0 when volPct <= 0 or unknown toneId).
inline size_t synthChimeStereo(int toneId, int volPct, std::vector<int16_t>& outPcm) {
    outPcm.clear();
    if (volPct <= 0) return 0;
    if (volPct > 100) volPct = 100;
    std::vector<Note> notes;
    motifFor(toneId, notes);
    if (notes.empty()) return 0;

    int endMs = 0;
    for (size_t i = 0; i < notes.size(); ++i) {
        int e = notes[i].startMs + notes[i].durMs;
        if (e > endMs) endMs = e;
    }
    const int leadMs = 80;
    const int tailMs = 180;
    const size_t totalFrames = (size_t)(((long long)(leadMs + endMs + tailMs) * SAMPLE_RATE) / 1000LL);
    outPcm.assign(totalFrames * 2u, 0);

    const double master = 13500.0 * ((double)volPct / 100.0);
    const double pi2 = 6.283185307179586;
    const double atkSec = 0.015;
    const double relSec = 0.060;

    for (size_t ni = 0; ni < notes.size(); ++ni) {
        const Note& nt = notes[ni];
        const size_t f0 = (size_t)(((long long)(leadMs + nt.startMs) * SAMPLE_RATE) / 1000LL);
        const size_t fn = (size_t)(((long long)nt.durMs * SAMPLE_RATE) / 1000LL);
        const double durSec = (double)nt.durMs / 1000.0;
        for (size_t k = 0; k < fn && f0 + k < totalFrames; ++k) {
            const double t = (double)k / (double)SAMPLE_RATE;
            double env = 1.0;
            if (t < atkSec) env = 0.5 * (1.0 - cos(3.141592653589793 * t / atkSec));
            else if (t > durSec - relSec) {
                double rem = durSec - t;
                if (rem < 0.0) rem = 0.0;
                env = 0.5 * (1.0 - cos(3.141592653589793 * rem / relSec));
            }
            const double w = pi2 * nt.freqHz * t;
            const double sig = (sin(w) + 0.28 * sin(2.0 * w) + 0.08 * sin(3.0 * w)) / 1.36;
            double sample = (double)outPcm[(f0 + k) * 2u] + sig * env * nt.gain * master;
            if (sample > 32767.0) sample = 32767.0;
            if (sample < -32768.0) sample = -32768.0;
            int16_t s = (int16_t)sample;
            outPcm[(f0 + k) * 2u] = s;
            outPcm[(f0 + k) * 2u + 1u] = s;
        }
    }
    return totalFrames;
}

} // namespace f11audio

#endif // F11_ALERT_AUDIO_HPP
