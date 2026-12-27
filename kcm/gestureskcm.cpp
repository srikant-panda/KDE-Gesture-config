/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "gestureskcm.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KPluginFactory>
#include <kconfig_version.h>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QStandardPaths>
#include <QVariantMap>

K_PLUGIN_CLASS_WITH_JSON(GesturesKcm, "kcm_kde_gesture_plugin.json")

namespace
{
constexpr auto kConfigGroupName = "Effect-kde-gesture-plugin";
constexpr auto kEffectId = "kde-gesture-plugin";
constexpr int kSchemaVersion = 1;

const QStringList kSupportedActionTypes = {
    QStringLiteral("WindowManagement"),
    QStringLiteral("KWinEffect"),
    QStringLiteral("VirtualDesktop"),
    QStringLiteral("Shortcut"),
};

QList<GestureDefinition> buildDefinitions()
{
    return {
        {QStringLiteral("swipe-3-left"), QStringLiteral("Swipe3Left"), i18n("Three-finger swipe left"), i18n("3-finger Swipe"), QStringLiteral("WindowManagement"), QStringLiteral("PreviousWindow"), true},
        {QStringLiteral("swipe-3-right"), QStringLiteral("Swipe3Right"), i18n("Three-finger swipe right"), i18n("3-finger Swipe"), QStringLiteral("WindowManagement"), QStringLiteral("NextWindow"), true},
        {QStringLiteral("swipe-3-up"), QStringLiteral("Swipe3Up"), i18n("Three-finger swipe up"), i18n("3-finger Swipe"), QStringLiteral("KWinEffect"), QStringLiteral("Overview"), false},
        {QStringLiteral("swipe-3-down"), QStringLiteral("Swipe3Down"), i18n("Three-finger swipe down"), i18n("3-finger Swipe"), QStringLiteral("KWinEffect"), QStringLiteral("ShowDesktop"), false},
        {QStringLiteral("swipe-4-left"), QStringLiteral("Swipe4Left"), i18n("Four-finger swipe left"), i18n("4-finger Swipe"), QStringLiteral("VirtualDesktop"), QStringLiteral("Previous"), false},
        {QStringLiteral("swipe-4-right"), QStringLiteral("Swipe4Right"), i18n("Four-finger swipe right"), i18n("4-finger Swipe"), QStringLiteral("VirtualDesktop"), QStringLiteral("Next"), false},
        {QStringLiteral("pinch-4-in"), QStringLiteral("Pinch4In"), i18n("Four-finger pinch in"), i18n("4-finger Pinch"), QStringLiteral("WindowManagement"), QStringLiteral("Minimize"), false},
        {QStringLiteral("pinch-4-out"), QStringLiteral("Pinch4Out"), i18n("Four-finger pinch out"), i18n("4-finger Pinch"), QStringLiteral("WindowManagement"), QStringLiteral("Maximize"), false},
    };
}
} // namespace

GesturesKcm::GesturesKcm(QObject *parent, const KPluginMetaData &data)
    : KQuickConfigModule(parent, data)
    , m_config(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
    , m_definitions(buildDefinitions())
{
    setButtons(Apply | Default);
    m_cachedShortcuts = queryKWinShortcutNames();
    load();
}

bool GesturesKcm::pluginEnabled() const
{
    return m_pluginEnabled;
}

void GesturesKcm::setPluginEnabled(bool enabled)
{
    if (m_pluginEnabled == enabled) {
        return;
    }
    m_pluginEnabled = enabled;
    Q_EMIT pluginEnabledChanged();
    updateDirtyState();
}

QVariantList GesturesKcm::gestures() const
{
    QVariantList result;
    result.reserve(m_definitions.size());

    for (int i = 0; i < m_definitions.size(); ++i) {
        const GestureDefinition &def = m_definitions.at(i);
        const GestureState &state = m_states.at(i);

        QVariantMap item;
        item.insert(QStringLiteral("gestureId"), def.gestureId);
        item.insert(QStringLiteral("label"), def.label);
        item.insert(QStringLiteral("category"), def.category);
        item.insert(QStringLiteral("enabled"), state.enabled);
        item.insert(QStringLiteral("actionType"), state.actionType);
        item.insert(QStringLiteral("actionValue"), state.actionValue);
        item.insert(QStringLiteral("builtInConflictWarning"), def.builtInConflictWarning);
        result.append(item);
    }

    return result;
}

bool GesturesKcm::effectLoaded() const
{
    return m_effectLoaded;
}

QString GesturesKcm::configPath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kwinrc");
}

QStringList GesturesKcm::actionTypes() const
{
    return kSupportedActionTypes;
}

QStringList GesturesKcm::actionValuesForType(const QString &actionType) const
{
    if (actionType == QLatin1String("WindowManagement")) {
        return {
            QStringLiteral("PreviousWindow"),
            QStringLiteral("NextWindow"),
            QStringLiteral("Minimize"),
            QStringLiteral("Maximize"),
        };
    }
    if (actionType == QLatin1String("KWinEffect")) {
        return {
            QStringLiteral("Overview"),
            QStringLiteral("ShowDesktop"),
        };
    }
    if (actionType == QLatin1String("VirtualDesktop")) {
        return {
            QStringLiteral("Previous"),
            QStringLiteral("Next"),
        };
    }
    if (actionType == QLatin1String("Shortcut")) {
        return m_cachedShortcuts;
    }
    return {};
}

void GesturesKcm::updateGesture(int index, bool enabled, const QString &actionType, const QString &actionValue)
{
    if (index < 0 || index >= m_states.size()) {
        return;
    }

    const QString trimmedType = actionType.trimmed();
    const QString trimmedValue = actionValue.trimmed();

    GestureState &state = m_states[index];
    if (state.enabled == enabled && state.actionType == trimmedType && state.actionValue == trimmedValue) {
        return;
    }

    state.enabled = enabled;
    if (kSupportedActionTypes.contains(trimmedType)) {
        state.actionType = trimmedType;
    }
    state.actionValue = trimmedValue;

    // Intentionally do not emit gesturesChanged() here: emitting it would cause
    // Repeater to recreate delegates mid-edit (breaking focus and looping on
    // ComboBox editText bindings). Full model refreshes happen in load()/defaults().
    updateDirtyState();
}

void GesturesKcm::resetAllToDefaults()
{
    defaults();
}

void GesturesKcm::refreshEffectStatus()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("isEffectLoaded"));
    msg << QString::fromLatin1(kEffectId);

    const QDBusReply<bool> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 300);
    const bool loaded = reply.isValid() && reply.value();

    if (m_effectLoaded != loaded) {
        m_effectLoaded = loaded;
        Q_EMIT effectLoadedChanged();
    }
}

void GesturesKcm::rebuildStateFromDefaults()
{
    m_pluginEnabled = true;
    m_states.clear();
    m_states.reserve(m_definitions.size());

    for (const GestureDefinition &def : std::as_const(m_definitions)) {
        m_states.append({true, def.defaultActionType, def.defaultActionValue});
    }
}

void GesturesKcm::load()
{
    m_config->reparseConfiguration();
    const KConfigGroup group(m_config, QString::fromLatin1(kConfigGroupName));

    m_pluginEnabled = group.readEntry(QStringLiteral("Enabled"), true);
    m_states.clear();
    m_states.reserve(m_definitions.size());

    for (const GestureDefinition &def : std::as_const(m_definitions)) {
        const bool enabled = group.readEntry(def.configPrefix + QStringLiteral("Enabled"), true);
        QString actionType = group.readEntry(def.configPrefix + QStringLiteral("ActionType"), def.defaultActionType).trimmed();
        QString actionValue = group.readEntry(def.configPrefix + QStringLiteral("ActionValue"), def.defaultActionValue).trimmed();

        if (!kSupportedActionTypes.contains(actionType)) {
            actionType = def.defaultActionType;
            actionValue = def.defaultActionValue;
        } else if (actionValue.isEmpty()) {
            actionValue = def.defaultActionValue;
        }

        m_states.append({enabled, actionType, actionValue});
    }

    m_savedPluginEnabled = m_pluginEnabled;
    m_savedStates = m_states;

    Q_EMIT pluginEnabledChanged();
    Q_EMIT gesturesChanged();

    refreshEffectStatus();
    updateDirtyState();
}

void GesturesKcm::save()
{
    KConfigGroup group(m_config, QString::fromLatin1(kConfigGroupName));
    group.writeEntry(QStringLiteral("SchemaVersion"), kSchemaVersion);
    group.writeEntry(QStringLiteral("Enabled"), m_pluginEnabled);

    for (int i = 0; i < m_definitions.size(); ++i) {
        const GestureDefinition &def = m_definitions.at(i);
        const GestureState &state = m_states.at(i);

        group.writeEntry(def.configPrefix + QStringLiteral("Enabled"), state.enabled);
        group.writeEntry(def.configPrefix + QStringLiteral("ActionType"), state.actionType);
        group.writeEntry(def.configPrefix + QStringLiteral("ActionValue"), state.actionValue);
    }

#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    group.syncNow();
#else
    group.sync();
#endif

    m_savedPluginEnabled = m_pluginEnabled;
    m_savedStates = m_states;

    notifyEffectReconfigure();
    refreshEffectStatus();
    updateDirtyState();
}

void GesturesKcm::defaults()
{
    rebuildStateFromDefaults();
    Q_EMIT pluginEnabledChanged();
    Q_EMIT gesturesChanged();
    updateDirtyState();
}

void GesturesKcm::updateDirtyState()
{
    bool dirty = (m_pluginEnabled != m_savedPluginEnabled);
    bool isDefault = m_pluginEnabled;

    for (int i = 0; i < m_definitions.size(); ++i) {
        const GestureDefinition &def = m_definitions.at(i);
        const GestureState &cur = m_states.at(i);
        const GestureState &saved = m_savedStates.at(i);

        if (cur.enabled != saved.enabled || cur.actionType != saved.actionType || cur.actionValue != saved.actionValue) {
            dirty = true;
        }
        if (!cur.enabled || cur.actionType != def.defaultActionType || cur.actionValue != def.defaultActionValue) {
            isDefault = false;
        }
    }

    setNeedsSave(dirty);
    setRepresentsDefaults(isDefault);
}

QStringList GesturesKcm::queryKWinShortcutNames() const
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QStringLiteral("shortcutNames"));

    const QDBusReply<QStringList> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 300);
    if (reply.isValid()) {
        QStringList names = reply.value();
        names.sort(Qt::CaseInsensitive);
        return names;
    }

    // Fallback list if kglobalaccel D-Bus is temporarily unreachable
    return {
        QStringLiteral("Overview"),
        QStringLiteral("Show Desktop"),
        QStringLiteral("Switch to Next Desktop"),
        QStringLiteral("Switch to Previous Desktop"),
        QStringLiteral("Walk Through Windows"),
        QStringLiteral("Walk Through Windows (Reverse)"),
        QStringLiteral("Window Maximize"),
        QStringLiteral("Window Minimize"),
    };
}

void GesturesKcm::notifyEffectReconfigure()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("reconfigureEffect"));
    msg << QString::fromLatin1(kEffectId);

    QDBusConnection::sessionBus().asyncCall(msg);
}

#include "gestureskcm.moc"
