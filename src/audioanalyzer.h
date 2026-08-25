/*
 * Copyright (C) 2023 Debayan Sutradhar (rnayabed) (debayansutradhar3@gmail.com)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#ifndef AUDIOANALYZER_H
#define AUDIOANALYZER_H

#include <QVector>

// Turns a stream of mono PCM samples into the two things music-sync lighting
// needs: per-band spectrum energy (for the Spectrum sub-mode) and a decaying
// beat envelope (for the Pulse sub-mode). Pure computation - not a QObject,
// not time-aware; the caller (MusicSyncController) decides how often to call
// process() and owns any rate limiting.
class AudioAnalyzer
{
public:
    struct Result
    {
        // bandCount values, auto-normalized to roughly [0, 1] against each
        // band's own recent peak.
        QVector<float> bandEnergies;

        // [0, 1], spikes to 1 on a detected beat and decays afterwards.
        float beatEnvelope = 0.0f;

        // True only on the process() call where a new beat was detected.
        bool beatDetected = false;
    };

    explicit AudioAnalyzer(int sampleRate, int bandCount = 12);

    // Accumulates newly captured mono samples for the next process() call.
    void addSamples(const QVector<float>& samples);

    // Analyzes the most recently accumulated window of samples (if at least
    // one full window has arrived since construction) and returns the
    // latest result. Cheap to call at any rate - returns the last computed
    // result unchanged if no new window is available yet.
    Result process();

private:
    static constexpr int WindowSize = 1024; // must stay a power of two

    int m_sampleRate;
    int m_bandCount;

    QVector<float> m_buffer;

    QVector<int> m_bandBinStart; // per-band FFT bin range, computed once
    QVector<int> m_bandBinEnd;

    QVector<float> m_bandRunningPeak;

    float m_energyBaseline;
    float m_beatEnvelope;
    int m_beatRefractoryCounter;

    Result m_lastResult;

    void computeBandRanges();
};

#endif // AUDIOANALYZER_H
