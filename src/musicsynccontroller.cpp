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

#include "musicsynccontroller.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <QSettings>

#include "keyboardconfiguratorcontroller.h"
#include "hidconnection.h"

using namespace Qt::Literals::StringLiterals;

namespace {

constexpr int BandCount = 12;
constexpr int ColourDeltaThreshold = 4; // per-channel, out of 255

}

MusicSyncController::MusicSyncController(KeyboardConfiguratorController* keyboardController,
                                           QObject *parent)
    : QObject{parent}, m_keyboardController{keyboardController},
      m_enabled{false}, m_subMode{SubMode::Spectrum}, m_colourMode{ColourMode::Rainbow},
      m_baseColour{Qt::cyan}, m_sensitivity{50}, m_updateRateHz{15},
      m_riskAcknowledged{false}, m_audioLevel{0.0},
      m_streaming{false}, m_pulseHuePhase{0.0f}
{
    connect(&HIDConnection::getInstance(), &HIDConnection::lightStreamFailed,
            this, &MusicSyncController::onLightStreamFailed);

    connect(&m_tickTimer, &QTimer::timeout, this, &MusicSyncController::tick);

    connect(m_keyboardController, &KeyboardConfiguratorController::isCustomLightModeSelectedChanged,
            this, &MusicSyncController::refreshAvailability);

    // loadSettings() is NOT called here: this constructor runs before
    // QGuiApplication sets the organization/application name (see main.cpp),
    // so QSettings would resolve to the wrong file. It's called from
    // KeyboardConfiguratorController::init() instead.
}

MusicSyncController::~MusicSyncController()
{
    stopSync(true);
}

bool MusicSyncController::enabled() const { return m_enabled; }

bool MusicSyncController::canEnable() const
{
    return m_riskAcknowledged &&
           m_keyboardController->hasSelectedKeyboard() &&
           m_keyboardController->isCustomLightModeSelected();
}

MusicSyncController::SubMode MusicSyncController::subMode() const { return m_subMode; }
MusicSyncController::ColourMode MusicSyncController::colourMode() const { return m_colourMode; }
const QColor& MusicSyncController::baseColour() const { return m_baseColour; }
int MusicSyncController::sensitivity() const { return m_sensitivity; }
int MusicSyncController::updateRateHz() const { return m_updateRateHz; }
bool MusicSyncController::riskAcknowledged() const { return m_riskAcknowledged; }
qreal MusicSyncController::audioLevel() const { return m_audioLevel; }

void MusicSyncController::refreshAvailability()
{
    emit canEnableChanged();

    if (m_enabled && !canEnable())
    {
        stopSync(true);
        emit enabledChanged();
    }
}

void MusicSyncController::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
    {
        return;
    }

    if (enabled)
    {
        if (!canEnable())
        {
            return;
        }

        startSync();
    }
    else
    {
        stopSync(true);
    }

    m_enabled = enabled;
    emit enabledChanged();
}

void MusicSyncController::setSubMode(SubMode subMode)
{
    if (m_subMode == subMode) return;
    m_subMode = subMode;
    emit subModeChanged();
    saveSettings();
}

void MusicSyncController::setColourMode(ColourMode colourMode)
{
    if (m_colourMode == colourMode) return;
    m_colourMode = colourMode;
    emit colourModeChanged();
    saveSettings();
}

void MusicSyncController::setBaseColour(const QColor &colour)
{
    if (m_baseColour == colour) return;
    m_baseColour = colour;
    emit baseColourChanged();
    saveSettings();
}

void MusicSyncController::setSensitivity(int sensitivity)
{
    sensitivity = std::clamp(sensitivity, 0, 100);
    if (m_sensitivity == sensitivity) return;
    m_sensitivity = sensitivity;
    emit sensitivityChanged();
    saveSettings();
}

void MusicSyncController::setUpdateRateHz(int hz)
{
    hz = std::clamp(hz, 5, 30);
    if (m_updateRateHz == hz) return;
    m_updateRateHz = hz;
    emit updateRateHzChanged();
    saveSettings();

    if (m_tickTimer.isActive())
    {
        m_tickTimer.setInterval(1000 / m_updateRateHz);
    }
}

void MusicSyncController::setRiskAcknowledged(bool acknowledged)
{
    if (m_riskAcknowledged == acknowledged) return;
    m_riskAcknowledged = acknowledged;
    emit riskAcknowledgedChanged();
    emit canEnableChanged();
    saveSettings();
}

void MusicSyncController::loadSettings()
{
    QSettings settings;
    settings.beginGroup(u"music_sync"_s);

    m_subMode = static_cast<SubMode>(settings.value(u"sub_mode"_s,
        static_cast<int>(SubMode::Spectrum)).toInt());
    m_colourMode = static_cast<ColourMode>(settings.value(u"colour_mode"_s,
        static_cast<int>(ColourMode::Rainbow)).toInt());
    m_baseColour = settings.value(u"base_colour"_s, QColor(Qt::cyan)).value<QColor>();
    m_sensitivity = std::clamp(settings.value(u"sensitivity"_s, 50).toInt(), 0, 100);
    m_updateRateHz = std::clamp(settings.value(u"update_rate_hz"_s, 15).toInt(), 5, 30);
    m_riskAcknowledged = settings.value(u"risk_acknowledged"_s, false).toBool();

    settings.endGroup();

    // QML bindings may already exist by the time this runs.
    emit subModeChanged();
    emit colourModeChanged();
    emit baseColourChanged();
    emit sensitivityChanged();
    emit updateRateHzChanged();
    emit riskAcknowledgedChanged();
    emit canEnableChanged();
}

void MusicSyncController::saveSettings()
{
    QSettings settings;
    settings.beginGroup(u"music_sync"_s);

    settings.setValue(u"sub_mode"_s, static_cast<int>(m_subMode));
    settings.setValue(u"colour_mode"_s, static_cast<int>(m_colourMode));
    settings.setValue(u"base_colour"_s, m_baseColour);
    settings.setValue(u"sensitivity"_s, m_sensitivity);
    settings.setValue(u"update_rate_hz"_s, m_updateRateHz);
    settings.setValue(u"risk_acknowledged"_s, m_riskAcknowledged);

    settings.endGroup();
}

void MusicSyncController::startSync()
{
    m_lastSentColours.clear();
    m_pulseHuePhase = 0.0f;
    m_audioLevel = 0.0;

    m_capture = new AudioCapture(this);
    connect(m_capture, &AudioCapture::started, this, &MusicSyncController::onCaptureStarted);
    connect(m_capture, &AudioCapture::failed, this, &MusicSyncController::onCaptureFailed);
    connect(m_capture, &AudioCapture::samplesReady, this, &MusicSyncController::onSamplesReady);
    m_capture->start();

    emit HIDConnection::getInstance().beginLightStream(m_keyboardController->currentKeyboard().path);
    m_streaming = true;

    m_tickTimer.setInterval(1000 / m_updateRateHz);
    m_tickTimer.start();
}

void MusicSyncController::stopSync(bool disable)
{
    m_tickTimer.stop();

    if (m_streaming)
    {
        emit HIDConnection::getInstance().endLightStream();
        m_streaming = false;
    }

    if (m_capture)
    {
        m_capture->deleteLater();
        m_capture = nullptr;
    }

    m_analyzer.reset();
    m_lastSentColours.clear();

    if (disable)
    {
        m_enabled = false;
    }

    m_audioLevel = 0.0;
    emit audioLevelChanged();
}

void MusicSyncController::failAndStop(const QString &message)
{
    stopSync(true);
    emit enabledChanged();
    emit syncFailed(message);
}

void MusicSyncController::onCaptureStarted(int sampleRate)
{
    m_analyzer.reset(new AudioAnalyzer(sampleRate, BandCount));
}

void MusicSyncController::onCaptureFailed(const QString &message)
{
    failAndStop(message);
}

void MusicSyncController::onSamplesReady(const QVector<float> &samples)
{
    if (m_analyzer)
    {
        m_analyzer->addSamples(samples);
    }
}

void MusicSyncController::onLightStreamFailed(const QString &message)
{
    if (!m_enabled)
    {
        return;
    }

    failAndStop(message);
}

void MusicSyncController::tick()
{
    if (!m_analyzer || !m_keyboardController->hasSelectedKeyboard())
    {
        return;
    }

    const AudioAnalyzer::Result result = m_analyzer->process();

    float level = result.beatEnvelope;
    for (float b : result.bandEnergies)
    {
        level = std::max(level, b);
    }
    m_audioLevel = level;
    emit audioLevelChanged();

    const QHash<int, QColor> frame = computeFrame(result);

    if (!framesDiffer(frame, m_lastSentColours))
    {
        return;
    }

    m_lastSentColours = frame;

    const QList<QByteArray> buffers = KeyboardConfiguratorController::buildCustomLightBuffers(
        frame, m_keyboardController->currentKeyboard());

    emit HIDConnection::getInstance().sendLightStreamFrame(buffers);
}

QHash<int, QColor> MusicSyncController::computeFrame(const AudioAnalyzer::Result &result)
{
    QHash<int, QColor> frame;

    const Keyboard& keyboard = m_keyboardController->currentKeyboard();
    const int left = m_keyboardController->topLeftX();
    const int right = m_keyboardController->bottomRightX();
    const int span = std::max(1, right - left);

    const float gain = static_cast<float>(m_sensitivity) / 50.0f;

    if (m_subMode == SubMode::Pulse)
    {
        m_pulseHuePhase += 6.0f; // degrees per tick, only used for Rainbow colour mode
        if (m_pulseHuePhase >= 360.0f) m_pulseHuePhase -= 360.0f;

        const float energy = std::clamp(result.beatEnvelope * gain, 0.0f, 1.0f);
        const QColor colour = colourFor(m_pulseHuePhase / 360.0f, energy);

        // Hash keys are indexes into keyboard.keys (what
        // buildCustomLightBuffers expects), NOT Key::bufferIndex - the two
        // don't share a range (e.g. RK84N: 84 keys, bufferIndex up to 95).
        for (int i = 0; i < keyboard.keys.size(); i++)
        {
            frame.insert(i, colour);
        }

        return frame;
    }

    // Spectrum: map each key's horizontal position to a frequency band.
    for (int i = 0; i < keyboard.keys.size(); i++)
    {
        const Key& key = keyboard.keys.at(i);
        const int midX = (key.topX + key.bottomX) / 2;
        float position = static_cast<float>(midX - left) / static_cast<float>(span);
        position = std::clamp(position, 0.0f, 1.0f);

        const int bandIndex = std::min(BandCount - 1,
            static_cast<int>(position * BandCount));

        const float energy = std::clamp(result.bandEnergies.at(bandIndex) * gain, 0.0f, 1.0f);

        frame.insert(i, colourFor(position, energy));
    }

    return frame;
}

QColor MusicSyncController::colourFor(float position, float energy) const
{
    position = std::clamp(position, 0.0f, 1.0f);

    switch (m_colourMode)
    {
    case ColourMode::Rainbow:
        return QColor::fromHsvF(position, 1.0, static_cast<qreal>(energy));

    case ColourMode::Gradient:
    {
        const qreal baseHue = m_baseColour.hsvHueF() < 0 ? 0.0 : m_baseColour.hsvHueF();
        qreal hue = baseHue + static_cast<qreal>(position) * (150.0 / 360.0);
        hue -= std::floor(hue);
        return QColor::fromHsvF(hue, m_baseColour.hsvSaturationF(), static_cast<qreal>(energy));
    }

    case ColourMode::Single:
    default:
    {
        const qreal hue = m_baseColour.hsvHueF() < 0 ? 0.0 : m_baseColour.hsvHueF();
        return QColor::fromHsvF(hue, m_baseColour.hsvSaturationF(), static_cast<qreal>(energy));
    }
    }
}

bool MusicSyncController::framesDiffer(const QHash<int, QColor> &a, const QHash<int, QColor> &b)
{
    if (a.size() != b.size())
    {
        return true;
    }

    for (auto it = a.constBegin(); it != a.constEnd(); ++it)
    {
        const auto found = b.constFind(it.key());
        if (found == b.constEnd())
        {
            return true;
        }

        const QColor& colourA = it.value();
        const QColor& colourB = found.value();

        if (std::abs(colourA.red() - colourB.red()) > ColourDeltaThreshold ||
            std::abs(colourA.green() - colourB.green()) > ColourDeltaThreshold ||
            std::abs(colourA.blue() - colourB.blue()) > ColourDeltaThreshold)
        {
            return true;
        }
    }

    return false;
}
