/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <KQuickConfigModule>
#include <KSharedConfig>

#include <QStringList>
#include <QVariantList>

class QProcess;

struct GestureDefinition
{
    QString gestureId;
    QString configPrefix;
    QString label;
    QString category;
    QString defaultActionType;
    QString defaultActionValue;
    bool builtInConflictWarning;
};

class GesturesKcm : public KQuickConfigModule
{
    Q_OBJECT

    Q_PROPERTY(bool pluginEnabled READ pluginEnabled WRITE setPluginEnabled NOTIFY pluginEnabledChanged)
    Q_PROPERTY(int swipeThreshold READ swipeThreshold WRITE setSwipeThreshold NOTIFY thresholdsChanged)
    Q_PROPERTY(int pinchThreshold READ pinchThreshold WRITE setPinchThreshold NOTIFY thresholdsChanged)
    Q_PROPERTY(int swipe4VerticalThreshold READ swipe4VerticalThreshold WRITE setSwipe4VerticalThreshold NOTIFY thresholdsChanged)
    Q_PROPERTY(int debounceMs READ debounceMs WRITE setDebounceMs NOTIFY thresholdsChanged)
    Q_PROPERTY(bool allowCustomCommands READ allowCustomCommands WRITE setAllowCustomCommands NOTIFY allowCustomCommandsChanged)
    Q_PROPERTY(QVariantList gestures READ gestures NOTIFY gesturesChanged)
    Q_PROPERTY(bool effectLoaded READ effectLoaded NOTIFY effectLoadedChanged)
    Q_PROPERTY(bool overridePluginLoaded READ overridePluginLoaded NOTIFY effectLoadedChanged)
    Q_PROPERTY(bool testMonitoring READ testMonitoring NOTIFY testMonitoringChanged)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
    Q_PROPERTY(QStringList actionTypes READ actionTypes CONSTANT)

public:
    explicit GesturesKcm(QObject *parent, const KPluginMetaData &data);
    ~GesturesKcm() override;

    bool pluginEnabled() const;
    void setPluginEnabled(bool enabled);

    int swipeThreshold() const;
    void setSwipeThreshold(int percent);

    int pinchThreshold() const;
    void setPinchThreshold(int percent);

    int swipe4VerticalThreshold() const;
    void setSwipe4VerticalThreshold(int percent);

    int debounceMs() const;
    void setDebounceMs(int ms);

    bool allowCustomCommands() const;
    void setAllowCustomCommands(bool allow);

    QVariantList gestures() const;
    bool effectLoaded() const;
    bool overridePluginLoaded() const;
    bool testMonitoring() const;
    QString configPath() const;
    QStringList actionTypes() const;

    Q_INVOKABLE void updateGesture(int index, bool enabled, const QString &actionType, const QString &actionValue);
    Q_INVOKABLE void updateGestureById(const QString &gestureId, bool enabled, const QString &actionType, const QString &actionValue);
    Q_INVOKABLE QStringList actionValuesForType(const QString &actionType) const;
    Q_INVOKABLE QStringList actionValuesForGesture(const QString &gestureId, const QString &actionType) const;
    Q_INVOKABLE QString validateCommand(const QString &command) const;
    Q_INVOKABLE void resetAllToDefaults();
    Q_INVOKABLE void refreshEffectStatus();
    Q_INVOKABLE void startGestureMonitor();
    Q_INVOKABLE void stopGestureMonitor();

public Q_SLOTS:
    void load() override;
    void save() override;
    void defaults() override;

Q_SIGNALS:
    void pluginEnabledChanged();
    void thresholdsChanged();
    void allowCustomCommandsChanged();
    void gesturesChanged();
    void effectLoadedChanged();
    void testMonitoringChanged();
    void testGestureDetected(const QString &gestureId, const QString &label, const QString &timestamp);

private:
    struct GestureState
    {
        bool enabled = true;
        QString actionType;
        QString actionValue;
    };

    void rebuildStateFromDefaults();
    void updateDirtyState();
    QStringList queryKWinShortcutNames() const;
    void notifyEffectReconfigure();
    void handleMonitorOutput();

    KSharedConfig::Ptr m_config;
    QList<GestureDefinition> m_definitions;
    QList<GestureState> m_savedStates;
    QList<GestureState> m_states;

    bool m_savedPluginEnabled = true;
    bool m_pluginEnabled = true;
    int m_savedSwipeThreshold = 100;
    int m_swipeThreshold = 100;
    int m_savedPinchThreshold = 60;
    int m_pinchThreshold = 60;
    int m_savedSwipe4VerticalThreshold = 50;
    int m_swipe4VerticalThreshold = 50;
    int m_savedDebounceMs = 150;
    int m_debounceMs = 150;
    bool m_savedAllowCustomCommands = false;
    bool m_allowCustomCommands = false;

    bool m_effectLoaded = false;
    bool m_overridePluginLoaded = false;
    bool m_testMonitoring = false;
    QStringList m_cachedShortcuts;
    QProcess *m_monitorProcess = nullptr;
    QByteArray m_monitorBuffer;
};
