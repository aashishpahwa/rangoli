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

#include "audiocaptureworker.h"

#include <QDebug>

#include <windows.h>
#include <objbase.h>

#include <mmdeviceapi.h>
#include <audioclient.h>

namespace {

template <typename T>
void safeRelease(T*& ptr)
{
    if (ptr)
    {
        ptr->Release();
        ptr = nullptr;
    }
}

}

AudioCaptureWorker::AudioCaptureWorker(QObject *parent)
    : QObject{parent}, m_comInitialized{false}, m_running{false},
      m_enumerator{nullptr}, m_audioClient{nullptr}, m_captureClient{nullptr},
      m_channels{0}, m_sampleRate{0}, m_formatIsFloat{false},
      m_pollTimer{this} // parented so moveToThread() carries it to the worker thread too
{
    m_pollTimer.setInterval(10);
    connect(&m_pollTimer, &QTimer::timeout, this, &AudioCaptureWorker::poll);
}

AudioCaptureWorker::~AudioCaptureWorker()
{
    teardown();
}

void AudioCaptureWorker::start()
{
    if (m_running)
    {
        return;
    }

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    // RPC_E_CHANGED_MODE means COM is already initialized on this thread with
    // a different concurrency model - fine to proceed, we just don't own the
    // (un)initialization in that case.
    m_comInitialized = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
    {
        emit failed(tr("Failed to initialize audio subsystem."));
        return;
    }

    // Use __uuidof() (MSVC intrinsic reading the DECLSPEC_UUID embedded in
    // the MIDL-generated type) rather than the extern CLSID_.../IID_...
    // symbols - this SDK doesn't ship an import lib providing those.
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                           __uuidof(IMMDeviceEnumerator),
                           reinterpret_cast<void**>(&m_enumerator));
    if (FAILED(hr))
    {
        emit failed(tr("Failed to enumerate audio devices."));
        teardown();
        return;
    }

    IMMDevice* device = nullptr;
    hr = m_enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    if (FAILED(hr) || !device)
    {
        emit failed(tr("No default system audio output device found."));
        teardown();
        return;
    }

    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                           reinterpret_cast<void**>(&m_audioClient));
    device->Release();

    if (FAILED(hr))
    {
        emit failed(tr("Failed to activate audio client for loopback capture."));
        teardown();
        return;
    }

    WAVEFORMATEX* mixFormat = nullptr;
    hr = m_audioClient->GetMixFormat(&mixFormat);
    if (FAILED(hr) || !mixFormat)
    {
        emit failed(tr("Failed to read the system audio format."));
        teardown();
        return;
    }

    m_channels = mixFormat->nChannels;
    m_sampleRate = mixFormat->nSamplesPerSec;

    // The shared-mode audio engine's mix format is float32 on essentially
    // all modern Windows installs. WAVE_FORMAT_EXTENSIBLE + matching the
    // well-known KSDATAFORMAT_SUBTYPE_IEEE_FLOAT GUID's first field is a
    // pragmatic fallback check rather than a full IsEqualGUID comparison.
    m_formatIsFloat = mixFormat->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
        (mixFormat->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
         mixFormat->cbSize >= 22 &&
         reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mixFormat)->SubFormat.Data1 == 3);

    if (m_channels == 0 || m_sampleRate == 0)
    {
        emit failed(tr("System audio device reported an invalid format."));
        CoTaskMemFree(mixFormat);
        teardown();
        return;
    }

    constexpr REFERENCE_TIME bufferDuration = 200 * 10000; // 200ms, in 100ns units

    hr = m_audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                    AUDCLNT_STREAMFLAGS_LOOPBACK,
                                    bufferDuration, 0, mixFormat, nullptr);

    CoTaskMemFree(mixFormat);
    mixFormat = nullptr;

    if (FAILED(hr))
    {
        emit failed(tr("Failed to initialize loopback capture. "
                       "Another exclusive-mode application may be using audio."));
        teardown();
        return;
    }

    hr = m_audioClient->GetService(__uuidof(IAudioCaptureClient),
                                    reinterpret_cast<void**>(&m_captureClient));
    if (FAILED(hr))
    {
        emit failed(tr("Failed to get the audio capture service."));
        teardown();
        return;
    }

    hr = m_audioClient->Start();
    if (FAILED(hr))
    {
        emit failed(tr("Failed to start audio capture."));
        teardown();
        return;
    }

    m_running = true;

    qInfo() << "Audio capture started, sample rate" << m_sampleRate
             << "channels" << m_channels << "float format" << m_formatIsFloat;

    emit started(static_cast<int>(m_sampleRate));

    m_pollTimer.start();
}

void AudioCaptureWorker::poll()
{
    if (!m_running || !m_captureClient)
    {
        return;
    }

    UINT32 packetLength = 0;
    HRESULT hr = m_captureClient->GetNextPacketSize(&packetLength);

    if (FAILED(hr))
    {
        emit failed(tr("Lost connection to the audio device."));
        stop();
        return;
    }

    while (packetLength != 0)
    {
        BYTE* data = nullptr;
        UINT32 numFramesAvailable = 0;
        DWORD flags = 0;

        hr = m_captureClient->GetBuffer(&data, &numFramesAvailable, &flags, nullptr, nullptr);
        if (FAILED(hr))
        {
            break;
        }

        const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;

        QVector<float> mono;

        if (silent || !data)
        {
            mono.fill(0.0f, static_cast<int>(numFramesAvailable));
        }
        else if (m_formatIsFloat)
        {
            mono.reserve(static_cast<int>(numFramesAvailable));
            const float* samples = reinterpret_cast<const float*>(data);

            for (UINT32 i = 0; i < numFramesAvailable; i++)
            {
                float sum = 0.0f;
                for (unsigned int c = 0; c < m_channels; c++)
                {
                    sum += samples[i * m_channels + c];
                }
                mono.append(sum / static_cast<float>(m_channels));
            }
        }
        else
        {
            // Defensive fallback - shared-mode loopback is float in practice,
            // but avoid misreading the buffer if it ever isn't.
            mono.reserve(static_cast<int>(numFramesAvailable));
            const qint16* samples = reinterpret_cast<const qint16*>(data);

            for (UINT32 i = 0; i < numFramesAvailable; i++)
            {
                int sum = 0;
                for (unsigned int c = 0; c < m_channels; c++)
                {
                    sum += samples[i * m_channels + c];
                }
                mono.append((static_cast<float>(sum) / static_cast<float>(m_channels)) / 32768.0f);
            }
        }

        m_captureClient->ReleaseBuffer(numFramesAvailable);

        if (!mono.isEmpty())
        {
            emit samplesReady(mono);
        }

        hr = m_captureClient->GetNextPacketSize(&packetLength);
        if (FAILED(hr))
        {
            break;
        }
    }
}

void AudioCaptureWorker::stop()
{
    if (!m_running)
    {
        return;
    }

    m_pollTimer.stop();
    m_running = false;

    if (m_audioClient)
    {
        m_audioClient->Stop();
    }

    teardown();
}

void AudioCaptureWorker::teardown()
{
    safeRelease(m_captureClient);
    safeRelease(m_audioClient);
    safeRelease(m_enumerator);

    if (m_comInitialized)
    {
        CoUninitialize();
        m_comInitialized = false;
    }
}
