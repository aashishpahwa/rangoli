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

#include "audioanalyzer.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double Pi = 3.14159265358979323846;

// In-place iterative radix-2 Cooley-Tukey FFT. real/imag.size() must be a
// power of two.
void fft(QVector<float>& real, QVector<float>& imag)
{
    const int n = real.size();

    for (int i = 1, j = 0; i < n; i++)
    {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
        {
            j ^= bit;
        }
        j ^= bit;

        if (i < j)
        {
            std::swap(real[i], real[j]);
            std::swap(imag[i], imag[j]);
        }
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const double angle = -2.0 * Pi / len;
        const float wReal = static_cast<float>(std::cos(angle));
        const float wImag = static_cast<float>(std::sin(angle));

        for (int i = 0; i < n; i += len)
        {
            float curReal = 1.0f;
            float curImag = 0.0f;

            for (int j = 0; j < len / 2; j++)
            {
                const float uReal = real[i + j];
                const float uImag = imag[i + j];
                const float vReal = real[i + j + len / 2] * curReal - imag[i + j + len / 2] * curImag;
                const float vImag = real[i + j + len / 2] * curImag + imag[i + j + len / 2] * curReal;

                real[i + j] = uReal + vReal;
                imag[i + j] = uImag + vImag;
                real[i + j + len / 2] = uReal - vReal;
                imag[i + j + len / 2] = uImag - vImag;

                const float nextReal = curReal * wReal - curImag * wImag;
                const float nextImag = curReal * wImag + curImag * wReal;
                curReal = nextReal;
                curImag = nextImag;
            }
        }
    }
}

}

AudioAnalyzer::AudioAnalyzer(int sampleRate, int bandCount)
    : m_sampleRate{sampleRate}, m_bandCount{bandCount},
      m_energyBaseline{0.0f}, m_beatEnvelope{0.0f}, m_beatRefractoryCounter{0}
{
    m_bandRunningPeak.fill(0.0f, m_bandCount);
    computeBandRanges();

    m_lastResult.bandEnergies.fill(0.0f, m_bandCount);
}

void AudioAnalyzer::computeBandRanges()
{
    m_bandBinStart.resize(m_bandCount);
    m_bandBinEnd.resize(m_bandCount);

    const float nyquist = static_cast<float>(m_sampleRate) / 2.0f;
    const float minFreq = 30.0f;
    const float maxFreq = std::min(16000.0f, nyquist);

    for (int i = 0; i < m_bandCount; i++)
    {
        const float lowFreq = minFreq * std::pow(maxFreq / minFreq, static_cast<float>(i) / m_bandCount);
        const float highFreq = minFreq * std::pow(maxFreq / minFreq, static_cast<float>(i + 1) / m_bandCount);

        int binStart = static_cast<int>(std::floor(lowFreq * WindowSize / m_sampleRate));
        int binEnd = static_cast<int>(std::ceil(highFreq * WindowSize / m_sampleRate));

        binStart = std::clamp(binStart, 1, WindowSize / 2 - 1);
        binEnd = std::clamp(binEnd, binStart + 1, WindowSize / 2);

        m_bandBinStart[i] = binStart;
        m_bandBinEnd[i] = binEnd;
    }
}

void AudioAnalyzer::addSamples(const QVector<float>& samples)
{
    m_buffer.append(samples);

    const int maxBuffered = WindowSize * 4;
    if (m_buffer.size() > maxBuffered)
    {
        m_buffer.remove(0, m_buffer.size() - maxBuffered);
    }
}

AudioAnalyzer::Result AudioAnalyzer::process()
{
    if (m_buffer.size() < WindowSize)
    {
        return m_lastResult;
    }

    const int start = m_buffer.size() - WindowSize;

    QVector<float> real(WindowSize);
    QVector<float> imag(WindowSize, 0.0f);

    float windowEnergy = 0.0f;

    for (int i = 0; i < WindowSize; i++)
    {
        // Hann window to reduce spectral leakage.
        const float w = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(Pi) * i / (WindowSize - 1)));
        const float sample = m_buffer[start + i] * w;
        real[i] = sample;
        windowEnergy += sample * sample;
    }

    fft(real, imag);

    Result result;
    result.bandEnergies.resize(m_bandCount);

    for (int b = 0; b < m_bandCount; b++)
    {
        float sum = 0.0f;
        const int binStart = m_bandBinStart[b];
        const int binEnd = m_bandBinEnd[b];

        for (int bin = binStart; bin < binEnd; bin++)
        {
            sum += std::sqrt(real[bin] * real[bin] + imag[bin] * imag[bin]);
        }

        const float magnitude = sum / static_cast<float>(binEnd - binStart);

        // Auto-leveling: track each band's recent peak and decay it slowly,
        // so quiet and loud tracks both land in a usable [0, 1] range
        // without a fixed, arbitrary scale.
        m_bandRunningPeak[b] = std::max(m_bandRunningPeak[b] * 0.995f, magnitude);
        const float peak = std::max(m_bandRunningPeak[b], 1e-6f);

        result.bandEnergies[b] = std::clamp(magnitude / peak, 0.0f, 1.0f);
    }

    // Beat detection: compare this window's overall energy against a slow
    // rolling baseline. A refractory period stops a single loud passage
    // from re-triggering every process() call.
    const float energy = windowEnergy / WindowSize;

    result.beatDetected = false;

    if (m_beatRefractoryCounter > 0)
    {
        m_beatRefractoryCounter--;
    }
    else if (m_energyBaseline > 1e-8f && energy > m_energyBaseline * 1.5f)
    {
        result.beatDetected = true;
        m_beatEnvelope = 1.0f;
        m_beatRefractoryCounter = 4; // ~4 process() calls of cooldown
    }

    m_energyBaseline = m_energyBaseline * 0.93f + energy * 0.07f;

    m_beatEnvelope *= 0.85f;
    result.beatEnvelope = m_beatEnvelope;

    m_lastResult = result;

    return result;
}
