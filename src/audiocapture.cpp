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

#include "audiocapture.h"

AudioCapture::AudioCapture(QObject *parent)
    : QObject{parent}, m_worker{new AudioCaptureWorker()}
{
    m_worker->moveToThread(&m_thread);

    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    connect(m_worker, &AudioCaptureWorker::started, this, [this](int sampleRate){
        emit started(sampleRate);
    });

    connect(m_worker, &AudioCaptureWorker::failed, this, [this](const QString& message){
        emit failed(message);
    });

    connect(m_worker, &AudioCaptureWorker::samplesReady,
            this, [this](const QVector<float>& samples){
        emit samplesReady(samples);
    });

    m_thread.start();
}

AudioCapture::~AudioCapture()
{
    if (m_worker)
    {
        QMetaObject::invokeMethod(m_worker, &AudioCaptureWorker::stop, Qt::BlockingQueuedConnection);
    }

    m_thread.quit();
    m_thread.wait();
}

void AudioCapture::start()
{
    QMetaObject::invokeMethod(m_worker, &AudioCaptureWorker::start, Qt::QueuedConnection);
}

void AudioCapture::stop()
{
    QMetaObject::invokeMethod(m_worker, &AudioCaptureWorker::stop, Qt::QueuedConnection);
}
