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

#ifndef MUSICSYNCCONTROLLER_H
#define MUSICSYNCCONTROLLER_H

#include <QObject>
#include <QQmlEngine>
#include <QColor>
#include <QHash>
#include <QPointer>
#include <QScopedPointer>
#include <QTimer>

#include "audiocapture.h"
#include "audioanalyzer.h"

class KeyboardConfiguratorController;

// Drives per-key keyboard colours from live system audio, on top of the
// keyboard's existing Custom light mode: KeyboardConfiguratorController::
// buildCustomLightBuffers() (the same packet format "Save to keyboard" uses)
// gets called repeatedly instead of once, and pushed via HIDConnection's
// persistent-handle streaming path instead of the one-shot save path.
//
// Requires the keyboard to already be in Custom light mode (selected and
// saved via the normal UI) - this class only ever overrides Custom mode's
// per-key colours, it doesn't select hardware modes itself.
class MusicSyncController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by KeyboardConfiguratorController - access via its musicSync property")

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool canEnable READ canEnable NOTIFY canEnableChanged)
    Q_PROPERTY(MusicSyncController::SubMode subMode READ subMode WRITE setSubMode NOTIFY subModeChanged)
    Q_PROPERTY(MusicSyncController::ColourMode colourMode READ colourMode WRITE setColourMode NOTIFY colourModeChanged)
    Q_PROPERTY(QColor baseColour READ baseColour WRITE setBaseColour NOTIFY baseColourChanged)
    Q_PROPERTY(int sensitivity READ sensitivity WRITE setSensitivity NOTIFY sensitivityChanged)
    Q_PROPERTY(int updateRateHz READ updateRateHz WRITE setUpdateRateHz NOTIFY updateRateHzChanged)
    Q_PROPERTY(bool riskAcknowledged READ riskAcknowledged WRITE setRiskAcknowledged NOTIFY riskAcknowledgedChanged)
    Q_PROPERTY(qreal audioLevel READ audioLevel NOTIFY audioLevelChanged)

public:
    enum class SubMode { Spectrum, Pulse };
    Q_ENUM(SubMode)

    enum class ColourMode { Single, Rainbow, Gradient };
    Q_ENUM(ColourMode)

    explicit MusicSyncController(KeyboardConfiguratorController* keyboardController,
                                  QObject *parent = nullptr);
    ~MusicSyncController() override;

    bool enabled() const;
    bool canEnable() const;
    SubMode subMode() const;
    ColourMode colourMode() const;
    const QColor& baseColour() const;
    int sensitivity() const;
    int updateRateHz() const;
    bool riskAcknowledged() const;
    qreal audioLevel() const;

    // Re-evaluates canEnable() (e.g. call when the selected keyboard or its
    // light mode changes) and auto-disables if it's no longer satisfied.
    Q_INVOKABLE void refreshAvailability();

    // Note: "enabled" is intentionally never persisted - every app launch
    // starts with music sync off, so it's never silently streaming to the
    // keyboard again without the user actively turning it back on.
    void loadSettings();

signals:
    void enabledChanged();
    void canEnableChanged();
    void subModeChanged();
    void colourModeChanged();
    void baseColourChanged();
    void sensitivityChanged();
    void updateRateHzChanged();
    void riskAcknowledgedChanged();
    void audioLevelChanged();

    // User-facing error, e.g. capture or streaming failed mid-session.
    // enabled will already be false by the time this fires.
    void syncFailed(const QString& message);

public slots:
    void setEnabled(bool enabled);
    void setSubMode(SubMode subMode);
    void setColourMode(ColourMode colourMode);
    void setBaseColour(const QColor& colour);
    void setSensitivity(int sensitivity);
    void setUpdateRateHz(int hz);
    void setRiskAcknowledged(bool acknowledged);

private slots:
    void onCaptureStarted(int sampleRate);
    void onCaptureFailed(const QString& message);
    void onSamplesReady(const QVector<float>& samples);
    void onLightStreamFailed(const QString& message);
    void tick();

private:
    KeyboardConfiguratorController* m_keyboardController; // not owned

    bool m_enabled;
    SubMode m_subMode;
    ColourMode m_colourMode;
    QColor m_baseColour;
    int m_sensitivity;
    int m_updateRateHz;
    bool m_riskAcknowledged;
    qreal m_audioLevel;

    QPointer<AudioCapture> m_capture;
    QScopedPointer<AudioAnalyzer> m_analyzer;
    QTimer m_tickTimer;
    bool m_streaming;
    float m_pulseHuePhase;

    QHash<int, QColor> m_lastSentColours;

    void saveSettings();

    void startSync();
    void stopSync(bool disable);
    void failAndStop(const QString& message);

    QHash<int, QColor> computeFrame(const AudioAnalyzer::Result& result);
    QColor colourFor(float position, float energy) const;

    static bool framesDiffer(const QHash<int, QColor>& a, const QHash<int, QColor>& b);
};

#endif // MUSICSYNCCONTROLLER_H
