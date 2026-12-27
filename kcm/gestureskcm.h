/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <KQuickConfigModule>
#include <KSharedConfig>

#include <QStringList>
#include <QVariantList>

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
    Q_PROPERTY(QVariantList gestures READ gestures NOTIFY gesturesChanged)
    Q_PROPERTY(bool effectLoaded READ effectLoaded NOTIFY effectLoadedChanged)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
    Q_PROPERTY(QStringList actionTypes READ actionTypes CONSTANT)

public:
    explicit GesturesKcm(QObject *parent, const KPluginMetaData &data);
    ~GesturesKcm() override = default;

    bool pluginEnabled() const;
    void setPluginEnabled(bool enabled);

    QVariantList gestures() const;
    bool effectLoaded() const;
    QString configPath() const;
    QStringList actionTypes() const;

    Q_INVOKABLE void updateGesture(int index, bool enabled, const QString &actionType, const QString &actionValue);
    Q_INVOKABLE QStringList actionValuesForType(const QString &actionType) const;
    Q_INVOKABLE void resetAllToDefaults();
    Q_INVOKABLE void refreshEffectStatus();

public Q_SLOTS:
    void load() override;
    void save() override;
    void defaults() override;

Q_SIGNALS:
    void pluginEnabledChanged();
    void gesturesChanged();
    void effectLoadedChanged();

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

    KSharedConfig::Ptr m_config;
    QList<GestureDefinition> m_definitions;
    QList<GestureState> m_savedStates;
    QList<GestureState> m_states;
    bool m_savedPluginEnabled = true;
    bool m_pluginEnabled = true;
    bool m_effectLoaded = false;
    QStringList m_cachedShortcuts;
};
