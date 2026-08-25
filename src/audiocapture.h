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

#ifndef AUDIOCAPTURE_H
#define AUDIOCAPTURE_H

#include <QObject>
#include <QThread>
#include <QPointer>
#include <QVector>

#include "audiocaptureworker.h"

// Thin owner of an AudioCaptureWorker running on its own QThread, following
// the same split used by HIDConnection/HIDConnectionWorker. Not a singleton -
// MusicSyncController owns one instance directly for the lifetime of a sync
// session.
class AudioCapture : public QObject
{
    Q_OBJECT
public:
    explicit AudioCapture(QObject *parent = nullptr);
    ~AudioCapture() override;

    void start();
    void stop();

signals:
    void started(int sampleRate);
    void failed(const QString& message);
    void samplesReady(const QVector<float>& samples);

private:
    QThread m_thread;
    QPointer<AudioCaptureWorker> m_worker;
};

#endif // AUDIOCAPTURE_H
