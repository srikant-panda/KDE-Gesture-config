/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "gestureskcm.h"
#include "commandvalidator.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KPluginFactory>
#include <kconfig_version.h>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QProcess>
#include <QStandardPaths>
#include <QTime>
#include <QVariantMap>

#include <algorithm>

K_PLUGIN_CLASS_WITH_JSON(GesturesKcm, "kcm_kde_gesture_plugin.json")

namespace
{
constexpr auto kConfigGroupName = "Effect-kde-gesture-plugin";
constexpr auto kEffectId = "kde-gesture-plugin";
constexpr auto kSwipe4VerticalId = "swipe-4-vertical";
constexpr int kSchemaVersion = 2;

const QStringList kSupportedActionTypes = {
    QStringLiteral("WindowManagement"),
    QStringLiteral("KWinEffect"),
    QStringLiteral("VirtualDesktop"),
    QStringLiteral("SystemControl"),
    QStringLiteral("Shortcut"),
    QStringLiteral("Command"),
};

struct PairedActionOption
{
    QString label;
    QString upValue;
    QString downValue;
};

QList<PairedActionOption> pairedOptionsForType(const QString &actionType)
{
    if (actionType == QLatin1String("SystemControl")) {
        return {
            {QStringLiteral("Volume"), QStringLiteral("VolumeUp"), QStringLiteral("VolumeDown")},
            {QStringLiteral("Brightness"), QStringLiteral("BrightnessUp"), QStringLiteral("BrightnessDown")},
        };
    }
    if (actionType == QLatin1String("VirtualDesktop")) {
        return {
            {QStringLiteral("Next / Previous"), QStringLiteral("Next"), QStringLiteral("Previous")},
            {QStringLiteral("Previous / Next"), QStringLiteral("Previous"), QStringLiteral("Next")},
        };
    }
    if (actionType == QLatin1String("WindowManagement")) {
        return {
            {QStringLiteral("Maximize / Minimize"), QStringLiteral("Maximize"), QStringLiteral("Minimize")},
            {QStringLiteral("Minimize / Maximize"), QStringLiteral("Minimize"), QStringLiteral("Maximize")},
            {QStringLiteral("Next / Previous Window"), QStringLiteral("NextWindow"), QStringLiteral("PreviousWindow")},
            {QStringLiteral("Close"), QStringLiteral("Close"), QStringLiteral("Close")},
        };
    }
    if (actionType == QLatin1String("KWinEffect")) {
        return {
            {QStringLiteral("Overview / Show Desktop"), QStringLiteral("Overview"), QStringLiteral("ShowDesktop")},
            {QStringLiteral("Show Desktop / Overview"), QStringLiteral("ShowDesktop"), QStringLiteral("Overview")},
            {QStringLiteral("Overview"), QStringLiteral("Overview"), QStringLiteral("Overview")},
            {QStringLiteral("Show Desktop"), QStringLiteral("ShowDesktop"), QStringLiteral("ShowDesktop")},
        };
    }
    return {};
}

QString pairedLabelForState(const QString &actionType, const QString &upValue, const QString &downValue)
{
    const QList<PairedActionOption> options = pairedOptionsForType(actionType);
    for (const PairedActionOption &opt : options) {
        if (opt.upValue == upValue && opt.downValue == downValue) {
            return opt.label;
        }
    }
    for (const PairedActionOption &opt : options) {
        if (opt.upValue == upValue || opt.downValue == downValue) {
            return opt.label;
        }
    }
    if (!options.isEmpty()) {
        return options.first().label;
    }
    return upValue;
}

void unpackPairedValue(const QString &actionType, const QString &label, QString &upValue, QString &downValue)
{
    const QList<PairedActionOption> options = pairedOptionsForType(actionType);
    for (const PairedActionOption &opt : options) {
        if (opt.label == label) {
            upValue = opt.upValue;
            downValue = opt.downValue;
            return;
        }
    }
    upValue = label;
    downValue = label;
}

QList<GestureDefinition> buildDefinitions()
{
    return {
        {QStringLiteral("swipe-3-left"), QStringLiteral("Swipe3Left"), i18n("Three-finger swipe left"), i18n("3-finger Swipe"), QStringLiteral("WindowManagement"), QStringLiteral("PreviousWindow"), true},
        {QStringLiteral("swipe-3-right"), QStringLiteral("Swipe3Right"), i18n("Three-finger swipe right"), i18n("3-finger Swipe"), QStringLiteral("WindowManagement"), QStringLiteral("NextWindow"), true},
        {QStringLiteral("swipe-3-up"), QStringLiteral("Swipe3Up"), i18n("Three-finger swipe up"), i18n("3-finger Swipe"), QStringLiteral("KWinEffect"), QStringLiteral("Overview"), false},
        {QStringLiteral("swipe-3-down"), QStringLiteral("Swipe3Down"), i18n("Three-finger swipe down"), i18n("3-finger Swipe"), QStringLiteral("KWinEffect"), QStringLiteral("ShowDesktop"), false},
        {QStringLiteral("swipe-4-left"), QStringLiteral("Swipe4Left"), i18n("Four-finger swipe left"), i18n("4-finger Swipe"), QStringLiteral("VirtualDesktop"), QStringLiteral("Next"), false},
        {QStringLiteral("swipe-4-right"), QStringLiteral("Swipe4Right"), i18n("Four-finger swipe right"), i18n("4-finger Swipe"), QStringLiteral("VirtualDesktop"), QStringLiteral("Previous"), false},
        {QStringLiteral("swipe-4-up"), QStringLiteral("Swipe4Up"), i18n("Four-finger swipe up"), i18n("4-finger Swipe"), QStringLiteral("SystemControl"), QStringLiteral("VolumeUp"), false},
        {QStringLiteral("swipe-4-down"), QStringLiteral("Swipe4Down"), i18n("Four-finger swipe down"), i18n("4-finger Swipe"), QStringLiteral("SystemControl"), QStringLiteral("VolumeDown"), false},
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

GesturesKcm::~GesturesKcm()
{
    stopGestureMonitor();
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

int GesturesKcm::swipeThreshold() const
{
    return m_swipeThreshold;
}

void GesturesKcm::setSwipeThreshold(int percent)
{
    const int clamped = std::clamp(percent, 30, 100);
    if (m_swipeThreshold == clamped) {
        return;
    }
    m_swipeThreshold = clamped;
    Q_EMIT thresholdsChanged();
    updateDirtyState();
}

int GesturesKcm::pinchThreshold() const
{
    return m_pinchThreshold;
}

void GesturesKcm::setPinchThreshold(int percent)
{
    const int clamped = std::clamp(percent, 30, 100);
    if (m_pinchThreshold == clamped) {
        return;
    }
    m_pinchThreshold = clamped;
    Q_EMIT thresholdsChanged();
    updateDirtyState();
}

int GesturesKcm::swipe4VerticalThreshold() const
{
    return m_swipe4VerticalThreshold;
}

void GesturesKcm::setSwipe4VerticalThreshold(int percent)
{
    const int clamped = std::clamp(percent, 30, 100);
    if (m_swipe4VerticalThreshold == clamped) {
        return;
    }
    m_swipe4VerticalThreshold = clamped;
    Q_EMIT thresholdsChanged();
    updateDirtyState();
}

int GesturesKcm::debounceMs() const
{
    return m_debounceMs;
}

void GesturesKcm::setDebounceMs(int ms)
{
    const int clamped = std::clamp(ms, 50, 1000);
    if (m_debounceMs == clamped) {
        return;
    }
    m_debounceMs = clamped;
    Q_EMIT thresholdsChanged();
    updateDirtyState();
}

bool GesturesKcm::allowCustomCommands() const
{
    return m_allowCustomCommands;
}

void GesturesKcm::setAllowCustomCommands(bool allow)
{
    if (m_allowCustomCommands == allow) {
        return;
    }
    m_allowCustomCommands = allow;
    Q_EMIT allowCustomCommandsChanged();
    updateDirtyState();
}

QVariantList GesturesKcm::gestures() const
{
    QVariantList result;
    result.reserve(m_definitions.size());

    int swipe4UpIdx = -1;
    int swipe4DownIdx = -1;
    for (int i = 0; i < m_definitions.size(); ++i) {
        if (m_definitions.at(i).gestureId == QLatin1String("swipe-4-up")) {
            swipe4UpIdx = i;
        } else if (m_definitions.at(i).gestureId == QLatin1String("swipe-4-down")) {
            swipe4DownIdx = i;
        }
    }

    for (int i = 0; i < m_definitions.size(); ++i) {
        const GestureDefinition &def = m_definitions.at(i);
        const GestureState &state = m_states.at(i);

        // Merge four-finger vertical up & down into a single intuitive entry.
        if (i == swipe4DownIdx && swipe4UpIdx != -1) {
            continue;
        }
        if (i == swipe4UpIdx && swipe4DownIdx != -1) {
            const GestureState &downState = m_states.at(swipe4DownIdx);
            QVariantMap item;
            item.insert(QStringLiteral("gestureId"), QString::fromLatin1(kSwipe4VerticalId));
            item.insert(QStringLiteral("label"), i18n("Four-finger vertical swipe"));
            item.insert(QStringLiteral("category"), i18n("4-finger Swipe (Up / Down)"));
            item.insert(QStringLiteral("enabled"), state.enabled || downState.enabled);
            item.insert(QStringLiteral("actionType"), state.actionType);
            item.insert(QStringLiteral("actionValue"), pairedLabelForState(state.actionType, state.actionValue, downState.actionValue));
            item.insert(QStringLiteral("builtInConflictWarning"), false);
            item.insert(QStringLiteral("isPair"), true);
            result.append(item);
            continue;
        }

        QVariantMap item;
        item.insert(QStringLiteral("gestureId"), def.gestureId);
        item.insert(QStringLiteral("label"), def.label);
        item.insert(QStringLiteral("category"), def.category);
        item.insert(QStringLiteral("enabled"), state.enabled);
        item.insert(QStringLiteral("actionType"), state.actionType);
        item.insert(QStringLiteral("actionValue"), state.actionValue);
        item.insert(QStringLiteral("builtInConflictWarning"), def.builtInConflictWarning);
        item.insert(QStringLiteral("isPair"), false);
        result.append(item);
    }

    return result;
}

bool GesturesKcm::effectLoaded() const
{
    return m_effectLoaded || m_overridePluginLoaded;
}

bool GesturesKcm::overridePluginLoaded() const
{
    return m_overridePluginLoaded;
}

bool GesturesKcm::testMonitoring() const
{
    return m_testMonitoring;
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
            QStringLiteral("Close"),
        };
    }
    if (actionType == QLatin1String("SystemControl")) {
        return {
            QStringLiteral("VolumeUp"),
            QStringLiteral("VolumeDown"),
            QStringLiteral("VolumeMute"),
            QStringLiteral("BrightnessUp"),
            QStringLiteral("BrightnessDown"),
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

QStringList GesturesKcm::actionValuesForGesture(const QString &gestureId, const QString &actionType) const
{
    if (gestureId == QLatin1String(kSwipe4VerticalId)) {
        const QList<PairedActionOption> options = pairedOptionsForType(actionType);
        if (!options.isEmpty()) {
            QStringList labels;
            labels.reserve(options.size());
            for (const PairedActionOption &opt : options) {
                labels.append(opt.label);
            }
            return labels;
        }
    }
    return actionValuesForType(actionType);
}

QString GesturesKcm::validateCommand(const QString &command) const
{
    const CommandValidator::ValidationResult result = CommandValidator::validate(command);
    return result.valid ? QString() : result.error;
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

    // Intentionally do not emit gesturesChanged() here to avoid recreating
    // Repeater delegates mid-edit or looping on ComboBox editText bindings.
    updateDirtyState();
}

void GesturesKcm::updateGestureById(const QString &gestureId, bool enabled, const QString &actionType, const QString &actionValue)
{
    const QString trimmedType = actionType.trimmed();
    const QString trimmedValue = actionValue.trimmed();

    if (gestureId == QLatin1String(kSwipe4VerticalId)) {
        QString upValue;
        QString downValue;
        unpackPairedValue(trimmedType, trimmedValue, upValue, downValue);

        for (int i = 0; i < m_definitions.size(); ++i) {
            if (m_definitions.at(i).gestureId == QLatin1String("swipe-4-up")) {
                updateGesture(i, enabled, trimmedType, upValue);
            } else if (m_definitions.at(i).gestureId == QLatin1String("swipe-4-down")) {
                updateGesture(i, enabled, trimmedType, downValue);
            }
        }
        return;
    }

    for (int i = 0; i < m_definitions.size(); ++i) {
        if (m_definitions.at(i).gestureId == gestureId) {
            updateGesture(i, enabled, trimmedType, trimmedValue);
            return;
        }
    }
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

    QDBusMessage pluginMsg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Plugins"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    pluginMsg << QStringLiteral("org.kde.KWin.Plugins") << QStringLiteral("LoadedPlugins");
    const QDBusReply<QVariant> pluginReply = QDBusConnection::sessionBus().call(pluginMsg, QDBus::Block, 300);
    const bool overrideLoaded = pluginReply.isValid()
        && pluginReply.value().toStringList().contains(QStringLiteral("kde_gesture_override"));

    if (m_effectLoaded != loaded || m_overridePluginLoaded != overrideLoaded) {
        m_effectLoaded = loaded;
        m_overridePluginLoaded = overrideLoaded;
        Q_EMIT effectLoadedChanged();
    }
}

void GesturesKcm::startGestureMonitor()
{
    if (m_monitorProcess) {
        return;
    }

    const QString journalctl = QStandardPaths::findExecutable(QStringLiteral("journalctl"));
    if (journalctl.isEmpty()) {
        return;
    }

    m_monitorBuffer.clear();
    m_monitorProcess = new QProcess(this);
    m_monitorProcess->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_monitorProcess, &QProcess::readyReadStandardOutput, this, &GesturesKcm::handleMonitorOutput);
    connect(m_monitorProcess, &QProcess::finished, this, [this]() {
        if (m_testMonitoring) {
            m_testMonitoring = false;
            Q_EMIT testMonitoringChanged();
        }
    });

    m_monitorProcess->start(journalctl, {
        QStringLiteral("--user"),
        QStringLiteral("-u"),
        QStringLiteral("plasma-kwin_wayland"),
        QStringLiteral("-n"),
        QStringLiteral("0"),
        QStringLiteral("-f"),
        QStringLiteral("-o"),
        QStringLiteral("cat"),
    });

    if (m_monitorProcess->waitForStarted(500)) {
        m_testMonitoring = true;
        Q_EMIT testMonitoringChanged();
    } else {
        delete m_monitorProcess;
        m_monitorProcess = nullptr;
    }
}

void GesturesKcm::stopGestureMonitor()
{
    if (!m_monitorProcess) {
        return;
    }

    m_monitorProcess->disconnect(this);
    m_monitorProcess->terminate();
    if (!m_monitorProcess->waitForFinished(300)) {
        m_monitorProcess->kill();
        m_monitorProcess->waitForFinished(300);
    }
    delete m_monitorProcess;
    m_monitorProcess = nullptr;
    m_monitorBuffer.clear();

    if (m_testMonitoring) {
        m_testMonitoring = false;
        Q_EMIT testMonitoringChanged();
    }
}

void GesturesKcm::handleMonitorOutput()
{
    if (!m_monitorProcess) {
        return;
    }

    m_monitorBuffer.append(m_monitorProcess->readAllStandardOutput());
    while (true) {
        const qsizetype newlineIdx = m_monitorBuffer.indexOf('\n');
        if (newlineIdx == -1) {
            break;
        }
        const QString line = QString::fromUtf8(m_monitorBuffer.left(newlineIdx)).trimmed();
        m_monitorBuffer.remove(0, newlineIdx + 1);

        static const QString kPrefix = QStringLiteral("KDE-gesture-plugin: ");
        static const QString kSuffix = QStringLiteral(" detected");
        if (!line.startsWith(kPrefix) || !line.endsWith(kSuffix)) {
            continue;
        }

        const QString label = line.mid(kPrefix.size(), line.size() - kPrefix.size() - kSuffix.size());
        for (const GestureDefinition &def : std::as_const(m_definitions)) {
            if (def.label.compare(label, Qt::CaseInsensitive) == 0) {
                Q_EMIT testGestureDetected(def.gestureId, def.label, QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
                break;
            }
        }
    }
}

void GesturesKcm::rebuildStateFromDefaults()
{
    m_pluginEnabled = true;
    m_swipeThreshold = 55;
    m_pinchThreshold = 60;
    m_swipe4VerticalThreshold = 50;
    m_debounceMs = 150;
    m_allowCustomCommands = false;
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
    m_swipeThreshold = std::clamp(group.readEntry(QStringLiteral("SwipeThreshold"), 55), 30, 100);
    m_pinchThreshold = std::clamp(group.readEntry(QStringLiteral("PinchThreshold"), 60), 30, 100);
    m_swipe4VerticalThreshold = std::clamp(group.readEntry(QStringLiteral("Swipe4VerticalThreshold"), 50), 30, 100);
    m_debounceMs = std::clamp(group.readEntry(QStringLiteral("DebounceMs"), 150), 50, 1000);
    m_allowCustomCommands = group.readEntry(QStringLiteral("AllowCustomCommands"), false);

    m_states.clear();
    m_states.reserve(m_definitions.size());

    for (const GestureDefinition &def : std::as_const(m_definitions)) {
        const bool enabled = group.readEntry(def.configPrefix + QStringLiteral("Enabled"), true);
        QString actionType = group.readEntry(def.configPrefix + QStringLiteral("ActionType"), def.defaultActionType).trimmed();
        QString actionValue = group.readEntry(def.configPrefix + QStringLiteral("ActionValue"), def.defaultActionValue).trimmed();

        if (!kSupportedActionTypes.contains(actionType)) {
            actionType = def.defaultActionType;
            actionValue = def.defaultActionValue;
        } else if (actionValue.isEmpty() && actionType != QLatin1String("Command")) {
            actionValue = def.defaultActionValue;
        }

        m_states.append({enabled, actionType, actionValue});
    }

    m_savedPluginEnabled = m_pluginEnabled;
    m_savedSwipeThreshold = m_swipeThreshold;
    m_savedPinchThreshold = m_pinchThreshold;
    m_savedSwipe4VerticalThreshold = m_swipe4VerticalThreshold;
    m_savedDebounceMs = m_debounceMs;
    m_savedAllowCustomCommands = m_allowCustomCommands;
    m_savedStates = m_states;

    Q_EMIT pluginEnabledChanged();
    Q_EMIT thresholdsChanged();
    Q_EMIT allowCustomCommandsChanged();
    Q_EMIT gesturesChanged();

    refreshEffectStatus();
    updateDirtyState();
}

void GesturesKcm::save()
{
    KConfigGroup group(m_config, QString::fromLatin1(kConfigGroupName));
    // KConfigBase::Notify is required so KConfigWatcher inside the native KWin
    // override plugin (kde_gesture_override.so) receives live change signals.
    constexpr KConfigBase::WriteConfigFlags writeFlags = KConfigBase::Persistent | KConfigBase::Notify;
    group.writeEntry(QStringLiteral("SchemaVersion"), kSchemaVersion, writeFlags);
    group.writeEntry(QStringLiteral("Enabled"), m_pluginEnabled, writeFlags);
    group.writeEntry(QStringLiteral("SwipeThreshold"), m_swipeThreshold, writeFlags);
    group.writeEntry(QStringLiteral("PinchThreshold"), m_pinchThreshold, writeFlags);
    group.writeEntry(QStringLiteral("Swipe4VerticalThreshold"), m_swipe4VerticalThreshold, writeFlags);
    group.writeEntry(QStringLiteral("DebounceMs"), m_debounceMs, writeFlags);
    group.writeEntry(QStringLiteral("AllowCustomCommands"), m_allowCustomCommands, writeFlags);

    for (int i = 0; i < m_definitions.size(); ++i) {
        const GestureDefinition &def = m_definitions.at(i);
        const GestureState &state = m_states.at(i);

        group.writeEntry(def.configPrefix + QStringLiteral("Enabled"), state.enabled, writeFlags);
        group.writeEntry(def.configPrefix + QStringLiteral("ActionType"), state.actionType, writeFlags);
        group.writeEntry(def.configPrefix + QStringLiteral("ActionValue"), state.actionValue, writeFlags);
    }

#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    group.syncNow();
#else
    group.sync();
#endif

    m_savedPluginEnabled = m_pluginEnabled;
    m_savedSwipeThreshold = m_swipeThreshold;
    m_savedPinchThreshold = m_pinchThreshold;
    m_savedSwipe4VerticalThreshold = m_swipe4VerticalThreshold;
    m_savedDebounceMs = m_debounceMs;
    m_savedAllowCustomCommands = m_allowCustomCommands;
    m_savedStates = m_states;

    notifyEffectReconfigure();
    refreshEffectStatus();
    updateDirtyState();
}

void GesturesKcm::defaults()
{
    rebuildStateFromDefaults();
    Q_EMIT pluginEnabledChanged();
    Q_EMIT thresholdsChanged();
    Q_EMIT allowCustomCommandsChanged();
    Q_EMIT gesturesChanged();
    updateDirtyState();
}

void GesturesKcm::updateDirtyState()
{
    bool dirty = (m_pluginEnabled != m_savedPluginEnabled)
        || (m_swipeThreshold != m_savedSwipeThreshold)
        || (m_pinchThreshold != m_savedPinchThreshold)
        || (m_swipe4VerticalThreshold != m_savedSwipe4VerticalThreshold)
        || (m_debounceMs != m_savedDebounceMs)
        || (m_allowCustomCommands != m_savedAllowCustomCommands);

    bool isDefault = m_pluginEnabled
        && (m_swipeThreshold == 55)
        && (m_pinchThreshold == 60)
        && (m_swipe4VerticalThreshold == 50)
        && (m_debounceMs == 150)
        && !m_allowCustomCommands;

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
