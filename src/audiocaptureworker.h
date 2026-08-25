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

#ifndef AUDIOCAPTUREWORKER_H
#define AUDIOCAPTUREWORKER_H

#include <QObject>
#include <QTimer>
#include <QVector>

struct IMMDeviceEnumerator;
struct IAudioClient;
struct IAudioCaptureClient;

// Captures the system's default audio output via WASAPI loopback (Windows
// only) and emits mono float samples as they arrive. Runs on its own thread,
// owned by AudioCapture, following the same worker pattern as
// HIDConnectionWorker.
class AudioCaptureWorker : public QObject
{
    Q_OBJECT
public:
    explicit AudioCaptureWorker(QObject *parent = nullptr);
    ~AudioCaptureWorker() override;

signals:
    void started(int sampleRate);
    void failed(const QString& message);

    // Mono-mixed samples in [-1, 1], in the order captured.
    void samplesReady(const QVector<float>& samples);

public slots:
    void start();
    void stop();

private slots:
    void poll();

private:
    bool m_comInitialized;
    bool m_running;

    IMMDeviceEnumerator* m_enumerator;
    IAudioClient* m_audioClient;
    IAudioCaptureClient* m_captureClient;

    unsigned int m_channels;
    unsigned int m_sampleRate;
    bool m_formatIsFloat;

    QTimer m_pollTimer;

    void teardown();
};

#endif // AUDIOCAPTUREWORKER_H
