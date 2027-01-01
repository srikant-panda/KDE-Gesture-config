/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "gestureoverrideplugin.h"

#include <KConfigGroup>

#include <effect/effecthandler.h>
#include <effect/effecttogglablestate.h>
#include <core/inputdevice.h>
#include <core/output.h>
#include <input_event.h>
#include <virtualdesktops.h>
#include <workspace.h>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>
#include <QGuiApplication>
#include <QMetaObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWindow>

#include <algorithm>
#include <cmath>

namespace KWin
{

// Minimal forward declaration for the exported KWin::TabBox::TabBox methods
// in libkwin.so.6.8.4. Calling setMode/reset/nextPrev/show directly avoids
// slotWalkThroughWindows()'s KDEOneStepThroughWindows() fast path (which skips
// showing the visual Task Switcher when Alt is not physically held).
namespace TabBox
{
class TabBox
{
public:
    void setMode(TabBoxMode mode);
    void reset(bool partial_reset = false);
    void nextPrev(bool next = true);
    QList<Window *> currentClientList();
    Window *currentClient();
    void setCurrentClient(Window *newClient);
    void show();
    void accept(bool closeTabBox = true);
    void close(bool abort = false);
};
} // namespace TabBox

namespace
{
constexpr auto kConfigGroupName = "Effect-kde-gesture-plugin";
// Snappier base deltas than KWin's stock 200px / 0.2 so gestures feel instant
// on laptop touchpads at default sensitivity.
constexpr qreal kBaseSwipeDelta = 110.0;
constexpr qreal kBasePinchScaleDelta = 0.22;
constexpr qreal kAxisLockThreshold = 10.0;
constexpr qint64 kFingerScrollGraceMs = 45;
constexpr qreal kFingerScrollGraceDelta = 18.0;
constexpr qreal kRealtimeCommitProgress = 0.25;
constexpr qreal kRealtimeFlickMinProgress = 0.08;
constexpr qreal kRealtimeFlickVelocity = 3.0;
constexpr qint64 kBrightnessSendIntervalMs = 16;
constexpr qint64 kVolumeSendIntervalMs = 25;
constexpr auto kOsdService = "org.kde.plasmashell";
constexpr auto kOsdPath = "/org/kde/osdService";
constexpr auto kOsdIface = "org.kde.osdService";
constexpr auto kPowerService = "org.kde.Solid.PowerManagement";
constexpr auto kBrightnessPath = "/org/kde/Solid/PowerManagement/Actions/BrightnessControl";
constexpr auto kBrightnessIface = "org.kde.Solid.PowerManagement.Actions.BrightnessControl";

const QStringList kValidActionTypes = {
    QStringLiteral("WindowManagement"),
    QStringLiteral("KWinEffect"),
    QStringLiteral("VirtualDesktop"),
    QStringLiteral("SystemControl"),
    QStringLiteral("Shortcut"),
    QStringLiteral("Command"),
};

QList<GestureRule> defaultRules()
{
    // Natural direction for virtual desktops (Windows 11 / macOS):
    //   - Swipe right->left (swipe-4-left)  => Next desktop
    //   - Swipe left->right (swipe-4-right) => Previous desktop
    return {
        {QStringLiteral("swipe-3-left"), QStringLiteral("Swipe3Left"), QStringLiteral("Three-finger swipe left"), true, QStringLiteral("WindowManagement"), QStringLiteral("PreviousWindow")},
        {QStringLiteral("swipe-3-right"), QStringLiteral("Swipe3Right"), QStringLiteral("Three-finger swipe right"), true, QStringLiteral("WindowManagement"), QStringLiteral("NextWindow")},
        {QStringLiteral("swipe-3-up"), QStringLiteral("Swipe3Up"), QStringLiteral("Three-finger swipe up"), true, QStringLiteral("KWinEffect"), QStringLiteral("Overview")},
        {QStringLiteral("swipe-3-down"), QStringLiteral("Swipe3Down"), QStringLiteral("Three-finger swipe down"), true, QStringLiteral("WindowManagement"), QStringLiteral("Minimize")},
        {QStringLiteral("swipe-4-left"), QStringLiteral("Swipe4Left"), QStringLiteral("Four-finger swipe left"), true, QStringLiteral("VirtualDesktop"), QStringLiteral("Next")},
        {QStringLiteral("swipe-4-right"), QStringLiteral("Swipe4Right"), QStringLiteral("Four-finger swipe right"), true, QStringLiteral("VirtualDesktop"), QStringLiteral("Previous")},
        {QStringLiteral("swipe-4-up"), QStringLiteral("Swipe4Up"), QStringLiteral("Four-finger swipe up"), true, QStringLiteral("SystemControl"), QStringLiteral("BrightnessUp")},
        {QStringLiteral("swipe-4-down"), QStringLiteral("Swipe4Down"), QStringLiteral("Four-finger swipe down"), true, QStringLiteral("SystemControl"), QStringLiteral("BrightnessDown")},
        {QStringLiteral("pinch-4-in"), QStringLiteral("Pinch4In"), QStringLiteral("Four-finger pinch in"), true, QStringLiteral("WindowManagement"), QStringLiteral("Maximize")},
        {QStringLiteral("pinch-4-out"), QStringLiteral("Pinch4Out"), QStringLiteral("Four-finger pinch out"), true, QStringLiteral("WindowManagement"), QStringLiteral("Maximize")},
    };
}
} // namespace

GestureOverrideFilter::GestureOverrideFilter()
    // Run right BEFORE GlobalShortcut so enabled gestures consume events and
    // prevent KDE's built-in 3-finger horizontal desktop switch from firing too.
    : InputEventFilter(InputFilterOrder::TabBox)
    , m_config(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
    , m_watcher(KConfigWatcher::create(m_config))
{
    m_clock.start();
    const QString wpctl = QStandardPaths::findExecutable(QStringLiteral("wpctl"));
    if (!wpctl.isEmpty()) {
        m_volumeBackend = VolumeBackend::Wpctl;
        m_volumeToolPath = wpctl;
    } else {
        const QString pactl = QStandardPaths::findExecutable(QStringLiteral("pactl"));
        if (!pactl.isEmpty()) {
            m_volumeBackend = VolumeBackend::Pactl;
            m_volumeToolPath = pactl;
        }
    }
    reloadConfig();
    refreshBrightnessStateAsync();
    refreshVolumeStateAsync();

    QObject::connect(m_watcher.data(), &KConfigWatcher::configChanged, m_watcher.data(),
                     [this](const KConfigGroup &group, const QByteArrayList &) {
                         if (group.name() == QLatin1String(kConfigGroupName)) {
                             reloadConfig();
                             qInfo() << "KDE-gesture-plugin: Override filter reloaded configuration"
                                     << "(enabled=" << m_pluginEnabled
                                     << "swipeThreshold=" << m_swipeThresholdPercent << "%"
                                     << "taskSwitcherThreshold=" << m_taskSwitcherThresholdPercent << "%"
                                     << "pinchThreshold=" << m_pinchThresholdPercent << "%"
                                     << "debounce=" << m_debounceMs << "ms)";
                         }
                     });

    // Also reload if the user runs `qdbus6 org.kde.KWin /KWin reconfigure` after manual edits.
    if (KWin::workspace()) {
        QObject::connect(KWin::workspace(), &Workspace::configChanged, m_watcher.data(), [this]() {
            reloadConfig();
            qInfo() << "KDE-gesture-plugin: Override filter reloaded configuration (workspace reconfigure)";
        });
    }
}

GestureOverrideFilter::~GestureOverrideFilter() = default;

void GestureOverrideFilter::reloadConfig()
{
    m_config->reparseConfiguration();
    const KConfigGroup group(m_config, QString::fromLatin1(kConfigGroupName));

    m_pluginEnabled = group.readEntry(QStringLiteral("Enabled"), true);
    m_allowCustomCommands = group.readEntry(QStringLiteral("AllowCustomCommands"), false);
    m_swipeThresholdPercent = std::clamp(group.readEntry(QStringLiteral("SwipeThreshold"), 65), 30, 100);
    m_taskSwitcherThresholdPercent = std::clamp(group.readEntry(QStringLiteral("TaskSwitcherThreshold"), 65), 30, 100);
    m_pinchThresholdPercent = std::clamp(group.readEntry(QStringLiteral("PinchThreshold"), 60), 30, 100);
    m_debounceMs = std::clamp(group.readEntry(QStringLiteral("DebounceMs"), 150), 50, 1000);

    QHash<QString, GestureRule> next;
    for (GestureRule rule : defaultRules()) {
        rule.enabled = group.readEntry(rule.configPrefix + QStringLiteral("Enabled"), true);
        const QString type = group.readEntry(rule.configPrefix + QStringLiteral("ActionType"), rule.actionType).trimmed();
        const QString value = group.readEntry(rule.configPrefix + QStringLiteral("ActionValue"), rule.actionValue).trimmed();
        if (kValidActionTypes.contains(type)) {
            rule.actionType = type;
            if (!value.isEmpty() || type == QLatin1String("Command")) {
                rule.actionValue = value;
            }
        }
        next.insert(rule.gestureId, rule);
    }

    m_rules = std::move(next);

    const KConfigGroup tabBoxGroup(m_config, QStringLiteral("TabBox"));
    m_tabBoxLayoutName = tabBoxGroup.readEntry(QStringLiteral("LayoutName"), QStringLiteral("thumbnail_grid")).trimmed();
    if (m_tabBoxLayoutName.isEmpty()) {
        m_tabBoxLayoutName = QStringLiteral("thumbnail_grid");
    }
}

bool GestureOverrideFilter::hasEnabledSwipeForFingers(int fingers) const
{
    if (!m_pluginEnabled) {
        return false;
    }
    const QString prefix = QStringLiteral("swipe-%1-").arg(fingers);
    for (auto it = m_rules.constBegin(); it != m_rules.constEnd(); ++it) {
        if (it.key().startsWith(prefix) && it.value().enabled) {
            return true;
        }
    }
    return false;
}

bool GestureOverrideFilter::hasEnabledPinchForFingers(int fingers) const
{
    if (!m_pluginEnabled) {
        return false;
    }
    const QString prefix = QStringLiteral("pinch-%1-").arg(fingers);
    for (auto it = m_rules.constBegin(); it != m_rules.constEnd(); ++it) {
        if (it.key().startsWith(prefix) && it.value().enabled) {
            return true;
        }
    }
    return false;
}

bool GestureOverrideFilter::isWindowSwitcherGesture(const QString &gestureId) const
{
    const auto it = m_rules.constFind(gestureId);
    if (it == m_rules.constEnd() || !it->enabled) {
        return false;
    }
    return it->actionType == QLatin1String("WindowManagement")
        && (it->actionValue == QLatin1String("NextWindow") || it->actionValue == QLatin1String("PreviousWindow"));
}

bool GestureOverrideFilter::isContinuousSystemGesture(const QString &gestureId) const
{
    const auto it = m_rules.constFind(gestureId);
    if (it == m_rules.constEnd() || !it->enabled || it->actionType != QLatin1String("SystemControl")) {
        return false;
    }
    return it->actionValue == QLatin1String("VolumeUp")
        || it->actionValue == QLatin1String("VolumeDown")
        || it->actionValue == QLatin1String("BrightnessUp")
        || it->actionValue == QLatin1String("BrightnessDown");
}

bool GestureOverrideFilter::isRealtimeOverviewGesture(const QString &gestureId, bool inOverview) const
{
    const auto it = m_rules.constFind(gestureId);
    if (it == m_rules.constEnd() || !it->enabled) {
        return false;
    }
    if (!inOverview) {
        return it->actionType == QLatin1String("KWinEffect") && it->actionValue == QLatin1String("Overview");
    }
    if (it->actionType == QLatin1String("KWinEffect")) {
        return it->actionValue == QLatin1String("Overview") || it->actionValue == QLatin1String("ShowDesktop");
    }
    if (it->actionType == QLatin1String("WindowManagement")) {
        return it->actionValue == QLatin1String("Minimize")
            || it->actionValue == QLatin1String("Maximize")
            || it->actionValue == QLatin1String("Close");
    }
    return false;
}

bool GestureOverrideFilter::isRealtimeDesktopGesture(const QString &gestureId, bool inOverview) const
{
    const auto it = m_rules.constFind(gestureId);
    if (it == m_rules.constEnd() || !it->enabled) {
        return false;
    }
    if (inOverview && (gestureId == QLatin1String("swipe-3-left") || gestureId == QLatin1String("swipe-3-right")
                       || gestureId == QLatin1String("swipe-4-left") || gestureId == QLatin1String("swipe-4-right"))) {
        return true;
    }
    return it->actionType == QLatin1String("VirtualDesktop")
        && (it->actionValue == QLatin1String("Next") || it->actionValue == QLatin1String("Previous"));
}

EffectTogglableState *GestureOverrideFilter::findOverviewState() const
{
    if (!KWin::effects) {
        return nullptr;
    }
    Effect *overview = KWin::effects->findEffect(QStringLiteral("overview"));
    if (!overview) {
        return nullptr;
    }
    const auto states = overview->findChildren<EffectTogglableState *>();
    for (EffectTogglableState *st : states) {
        if (st && st->toggleAction() && st->toggleAction()->objectName() == QLatin1String("Overview")) {
            return st;
        }
    }
    return states.isEmpty() ? nullptr : states.first();
}

qreal GestureOverrideFilter::overviewDragDistance() const
{
    return std::max<qreal>(90.0, 220.0 * (static_cast<qreal>(m_swipeThresholdPercent) / 100.0));
}

qreal GestureOverrideFilter::desktopDragDistance() const
{
    return std::max<qreal>(110.0, 260.0 * (static_cast<qreal>(m_swipeThresholdPercent) / 100.0));
}

bool GestureOverrideFilter::desktopLeftIsNext(const QString &gestureId, bool inOverview) const
{
    if (inOverview || gestureId.startsWith(QLatin1String("swipe-4-"))) {
        const auto mirrorIt = m_rules.constFind(QStringLiteral("swipe-4-left"));
        if (mirrorIt != m_rules.constEnd() && mirrorIt->actionType == QLatin1String("VirtualDesktop")
            && (mirrorIt->actionValue == QLatin1String("Next") || mirrorIt->actionValue == QLatin1String("Previous"))) {
            return mirrorIt->actionValue == QLatin1String("Next");
        }
        return true;
    }
    const auto leftIt = m_rules.constFind(gestureId.startsWith(QLatin1String("swipe-3-"))
                                              ? QStringLiteral("swipe-3-left")
                                              : gestureId);
    if (leftIt != m_rules.constEnd() && leftIt->actionType == QLatin1String("VirtualDesktop")) {
        return leftIt->actionValue == QLatin1String("Next");
    }
    return true;
}

void GestureOverrideFilter::updateOverviewSession(qreal /*deltaY*/)
{
    if (!m_overviewState) {
        return;
    }
    const qreal dist = overviewDragDistance();
    if (m_overviewOpening) {
        m_overviewFactor = std::clamp(-m_swipeDelta.y() / dist, 0.0, 1.0);
        m_overviewState->setStatus(EffectTogglableState::Status::Activating);
    } else {
        m_overviewFactor = std::clamp(1.0 - (m_swipeDelta.y() / dist), 0.0, 1.0);
        m_overviewState->setStatus(EffectTogglableState::Status::Deactivating);
    }
    m_overviewState->setInProgress(true);
    m_overviewState->setPartialActivationFactor(m_overviewFactor);
}

void GestureOverrideFilter::finishOverviewSession(bool cancelled)
{
    EffectTogglableState *state = m_overviewState;
    m_overviewState = nullptr;
    m_overviewSession = false;
    if (!state) {
        return;
    }

    if (cancelled) {
        if (m_overviewOpening) {
            state->deactivate();
        } else {
            state->activate();
        }
        return;
    }

    if (m_overviewOpening) {
        const bool commit = (m_overviewFactor >= kRealtimeCommitProgress)
            || (m_lastSwipeDelta.y() <= -kRealtimeFlickVelocity && m_overviewFactor >= kRealtimeFlickMinProgress);
        if (commit) {
            if (isShowingDesktop() && KWin::workspace()) {
                KWin::workspace()->setShowingDesktop(false, true);
            }
            state->activate();
        } else {
            state->deactivate();
        }
    } else {
        const qreal closedAmount = 1.0 - m_overviewFactor;
        const bool commit = (closedAmount >= kRealtimeCommitProgress)
            || (m_lastSwipeDelta.y() >= kRealtimeFlickVelocity && closedAmount >= kRealtimeFlickMinProgress);
        if (commit) {
            state->deactivate();
        } else {
            state->activate();
        }
    }
}

void GestureOverrideFilter::updateDesktopSession(qreal /*deltaX*/)
{
    VirtualDesktopManager *vdm = VirtualDesktopManager::self();
    if (!vdm || !m_desktopStart) {
        return;
    }

    const qreal dist = desktopDragDistance();
    qreal rawOffset = (-m_swipeDelta.x() / dist) * (m_desktopLeftNext ? 1.0 : -1.0);

    const bool wrap = vdm->isNavigationWrappingAround();
    if (rawOffset > 0.0 && !wrap && !vdm->next(m_desktopStart, false)) {
        rawOffset = std::min<qreal>(rawOffset * 0.2, 0.20);
    } else if (rawOffset < 0.0 && !wrap && !vdm->previous(m_desktopStart, false)) {
        rawOffset = std::max<qreal>(rawOffset * 0.2, -0.20);
    }

    m_desktopOffset = std::clamp(rawOffset, -0.99, 0.99);
    Q_EMIT vdm->currentChanging(m_desktopStart, QPointF(m_desktopOffset, 0.0), m_desktopOutput);
}

void GestureOverrideFilter::finishDesktopSession(bool cancelled)
{
    VirtualDesktopManager *vdm = VirtualDesktopManager::self();
    VirtualDesktop *startDesktop = m_desktopStart;
    LogicalOutput *output = m_desktopOutput;
    const qreal finalOffset = m_desktopOffset;
    const bool leftNext = m_desktopLeftNext;
    m_desktopSession = false;
    m_desktopStart = nullptr;
    m_desktopOutput = nullptr;
    m_desktopOffset = 0.0;

    if (!vdm || !startDesktop) {
        return;
    }
    if (cancelled) {
        Q_EMIT vdm->currentChangingCancelled();
        return;
    }

    const qreal flickSign = (-m_lastSwipeDelta.x()) * (leftNext ? 1.0 : -1.0);
    const bool fastFlick = (std::abs(m_lastSwipeDelta.x()) >= kRealtimeFlickVelocity)
        && ((flickSign * finalOffset) > 0.0)
        && (std::abs(finalOffset) >= kRealtimeFlickMinProgress);
    const bool commit = (std::abs(finalOffset) >= kRealtimeCommitProgress) || fastFlick;

    if (!commit) {
        Q_EMIT vdm->currentChangingCancelled();
        return;
    }

    const bool wrap = vdm->isNavigationWrappingAround();
    VirtualDesktop *target = (finalOffset > 0.0)
        ? vdm->next(startDesktop, wrap)
        : vdm->previous(startDesktop, wrap);
    if (target && target != startDesktop) {
        vdm->setCurrent(target, output);
    } else {
        Q_EMIT vdm->currentChangingCancelled();
    }
}

qreal GestureOverrideFilter::swipeMinDelta() const
{
    return kBaseSwipeDelta * (static_cast<qreal>(m_swipeThresholdPercent) / 100.0);
}

qreal GestureOverrideFilter::taskSwitcherMinDelta() const
{
    return kBaseSwipeDelta * (static_cast<qreal>(m_taskSwitcherThresholdPercent) / 100.0);
}

qreal GestureOverrideFilter::swipeStepDelta() const
{
    return std::max<qreal>(14.0, taskSwitcherMinDelta() * 0.55);
}

qreal GestureOverrideFilter::systemPercentPerPixel() const
{
    // Fixed proportional rate matching the former 0% sensitivity setting (~333 px for 0-100%).
    return 0.30;
}

qreal GestureOverrideFilter::pinchMinScaleDelta() const
{
    return kBasePinchScaleDelta * (static_cast<qreal>(m_pinchThresholdPercent) / 100.0);
}

void GestureOverrideFilter::setCachedBrightness(int value)
{
    // Ignore echoed signals during an active drag so in-flight calls do not snap back.
    if (m_systemControlSession) {
        return;
    }
    m_cachedBrightness = value;
    m_hasBrightnessValue = true;
}

void GestureOverrideFilter::setCachedBrightnessMax(int maxValue)
{
    if (maxValue > 0) {
        m_cachedBrightnessMax = maxValue;
        m_hasBrightnessMax = true;
    }
}

void GestureOverrideFilter::refreshBrightnessStateAsync()
{
    if (m_brightnessFetchInFlight) {
        return;
    }
    m_brightnessFetchInFlight = true;

    auto bus = QDBusConnection::sessionBus();
    QDBusMessage getVal = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPowerService),
        QString::fromLatin1(kBrightnessPath),
        QString::fromLatin1(kBrightnessIface),
        QStringLiteral("brightness"));
    auto *valWatcher = new QDBusPendingCallWatcher(bus.asyncCall(getVal), m_watcher.data());
    QObject::connect(valWatcher, &QDBusPendingCallWatcher::finished, m_watcher.data(), [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<int> reply = *w;
        if (reply.isValid() && !m_systemControlSession) {
            m_cachedBrightness = reply.value();
            m_hasBrightnessValue = true;
        }
        w->deleteLater();
        m_brightnessFetchInFlight = false;
    });

    QDBusMessage getMax = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPowerService),
        QString::fromLatin1(kBrightnessPath),
        QString::fromLatin1(kBrightnessIface),
        QStringLiteral("brightnessMax"));
    auto *maxWatcher = new QDBusPendingCallWatcher(bus.asyncCall(getMax), m_watcher.data());
    QObject::connect(maxWatcher, &QDBusPendingCallWatcher::finished, m_watcher.data(), [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<int> reply = *w;
        if (reply.isValid() && reply.value() > 0) {
            m_cachedBrightnessMax = reply.value();
            m_hasBrightnessMax = true;
        }
        w->deleteLater();
    });
}

void GestureOverrideFilter::flushPendingBrightness()
{
    if (!m_brightnessDirty || !m_hasBrightnessValue || !m_hasBrightnessMax || m_cachedBrightnessMax <= m_cachedBrightnessMin) {
        return;
    }
    const int target = std::clamp(m_cachedBrightness, m_cachedBrightnessMin, m_cachedBrightnessMax);
    m_brightnessDirty = false;
    if (target == m_lastSentBrightness) {
        return;
    }
    m_lastSentBrightness = target;
    m_lastBrightnessSendMs = m_clock.elapsed();

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPowerService),
        QString::fromLatin1(kBrightnessPath),
        QString::fromLatin1(kBrightnessIface),
        QStringLiteral("setBrightness"));
    msg << target;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void GestureOverrideFilter::applyBrightnessPercentDelta(bool flushPending)
{
    if (m_hasBrightnessValue && m_hasBrightnessMax && m_cachedBrightnessMax > m_cachedBrightnessMin) {
        const qreal range = static_cast<qreal>(m_cachedBrightnessMax - m_cachedBrightnessMin);
        const int rawDelta = static_cast<int>(std::llround((m_systemPercentAccum / 100.0) * range));
        if (rawDelta != 0) {
            const int next = std::clamp(m_cachedBrightness + rawDelta, m_cachedBrightnessMin, m_cachedBrightnessMax);
            m_systemPercentAccum -= (static_cast<qreal>(rawDelta) / range) * 100.0;
            if (next != m_cachedBrightness) {
                m_cachedBrightness = next;
                m_brightnessDirty = true;
            }
        }
        const qint64 now = m_clock.elapsed();
        if (m_brightnessDirty && (flushPending || (now - m_lastBrightnessSendMs) >= kBrightnessSendIntervalMs)) {
            flushPendingBrightness();
        }
        return;
    }

    // Fallback if PowerDevil D-Bus brightness state is not cached yet:
    // use 5% shortcut steps so it still feels fast.
    int steps = 0;
    while (std::abs(m_systemPercentAccum) >= 5.0 && steps < 6) {
        const bool up = m_systemPercentAccum > 0;
        executeSystemControl(up ? QStringLiteral("BrightnessUp") : QStringLiteral("BrightnessDown"), false);
        m_systemPercentAccum += up ? -5.0 : 5.0;
        ++steps;
    }
    if (steps == 0 && std::abs(m_systemPercentAccum) >= 1.0) {
        const bool up = m_systemPercentAccum > 0;
        executeSystemControl(up ? QStringLiteral("BrightnessUp") : QStringLiteral("BrightnessDown"), true);
        m_systemPercentAccum += up ? -1.0 : 1.0;
    }
}

void GestureOverrideFilter::refreshVolumeStateAsync()
{
    if (m_volumeBackend == VolumeBackend::None || m_volumeFetchInFlight || m_volumeSetInFlight) {
        return;
    }
    m_volumeFetchInFlight = true;

    auto *proc = new QProcess(m_watcher.data());
    QStringList args;
    if (m_volumeBackend == VolumeBackend::Wpctl) {
        args = {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@")};
    } else {
        args = {QStringLiteral("get-sink-volume"), QStringLiteral("@DEFAULT_SINK@")};
    }

    QObject::connect(proc, &QProcess::finished, m_watcher.data(),
                     [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                         m_volumeFetchInFlight = false;
                         if (exitStatus == QProcess::NormalExit && exitCode == 0 && !m_systemControlSession) {
                             const QString out = QString::fromUtf8(proc->readAllStandardOutput());
                             int parsed = -1;
                             if (m_volumeBackend == VolumeBackend::Wpctl) {
                                 static const QRegularExpression re(QStringLiteral("Volume:\\s*([0-9]+(?:\\.[0-9]+)?)"));
                                 const auto m = re.match(out);
                                 if (m.hasMatch()) {
                                     parsed = static_cast<int>(std::llround(m.captured(1).toDouble() * 100.0));
                                 }
                             } else {
                                 static const QRegularExpression re(QStringLiteral("([0-9]+)%"));
                                 const auto m = re.match(out);
                                 if (m.hasMatch()) {
                                     parsed = m.captured(1).toInt();
                                 }
                             }
                             if (parsed >= 0) {
                                 m_cachedVolumePercent = std::clamp(parsed, 0, 100);
                                 m_hasVolumeValue = true;
                             }
                         }
                         proc->deleteLater();
                     });
    QObject::connect(proc, &QProcess::errorOccurred, m_watcher.data(),
                     [this, proc](QProcess::ProcessError) {
                         m_volumeFetchInFlight = false;
                         proc->deleteLater();
                     });

    proc->start(m_volumeToolPath, args);
}

void GestureOverrideFilter::showVolumeOsd(int percent) const
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kOsdService),
        QString::fromLatin1(kOsdPath),
        QString::fromLatin1(kOsdIface),
        QStringLiteral("volumeChanged"));
    msg << std::clamp(percent, 0, 100);
    QDBusConnection::sessionBus().asyncCall(msg);
}

void GestureOverrideFilter::flushPendingVolume()
{
    if (m_volumeBackend == VolumeBackend::None || !m_volumeDirty || !m_hasVolumeValue || m_volumeSetInFlight) {
        return;
    }
    const int target = std::clamp(m_cachedVolumePercent, 0, 100);
    m_volumeDirty = false;
    if (target == m_lastSentVolumePercent) {
        return;
    }
    m_lastSentVolumePercent = target;
    m_lastVolumeSendMs = m_clock.elapsed();
    m_volumeSetInFlight = true;

    // Show Plasma's native visual OSD immediately with zero feedback sound.
    showVolumeOsd(target);

    auto *proc = new QProcess(m_watcher.data());
    QStringList args;
    if (m_volumeBackend == VolumeBackend::Wpctl) {
        args = {QStringLiteral("set-volume"), QStringLiteral("-l"), QStringLiteral("1.0"),
                QStringLiteral("@DEFAULT_AUDIO_SINK@"), QStringLiteral("%1%").arg(target)};
    } else {
        args = {QStringLiteral("set-sink-volume"), QStringLiteral("@DEFAULT_SINK@"),
                QStringLiteral("%1%").arg(target)};
    }

    QObject::connect(proc, &QProcess::finished, m_watcher.data(),
                     [this, proc](int, QProcess::ExitStatus) {
                         m_volumeSetInFlight = false;
                         proc->deleteLater();
                         if (m_volumeDirty) {
                             flushPendingVolume();
                         }
                     });
    QObject::connect(proc, &QProcess::errorOccurred, m_watcher.data(),
                     [this, proc](QProcess::ProcessError) {
                         m_volumeSetInFlight = false;
                         proc->deleteLater();
                     });

    proc->start(m_volumeToolPath, args);
}

void GestureOverrideFilter::applyVolumePercentDelta(bool flushPending)
{
    // Silent volume control for gestures: adjust PipeWire/PulseAudio directly via
    // wpctl/pactl and display Plasma's visual OSD without triggering kmix's
    // volume-change feedback sound. Hardware volume keys keep their sound intact.
    if (m_volumeBackend != VolumeBackend::None && m_hasVolumeValue) {
        const int wholeDelta = static_cast<int>(std::trunc(m_systemPercentAccum));
        if (wholeDelta != 0) {
            const int next = std::clamp(m_cachedVolumePercent + wholeDelta, 0, 100);
            m_systemPercentAccum -= static_cast<qreal>(wholeDelta);
            if (next != m_cachedVolumePercent) {
                m_cachedVolumePercent = next;
                m_volumeDirty = true;
            }
        }
        const qint64 now = m_clock.elapsed();
        if (m_volumeDirty && (flushPending || (now - m_lastVolumeSendMs) >= kVolumeSendIntervalMs)) {
            flushPendingVolume();
        }
        return;
    }

    // Fallback if neither wpctl nor pactl is available (or initial read hasn't completed).
    int bigSteps = 0;
    while (std::abs(m_systemPercentAccum) >= 5.0 && bigSteps < 6) {
        const bool up = m_systemPercentAccum > 0;
        executeSystemControl(up ? QStringLiteral("VolumeUp") : QStringLiteral("VolumeDown"), false);
        m_systemPercentAccum += up ? -5.0 : 5.0;
        ++bigSteps;
    }
    int smallSteps = 0;
    while (std::abs(m_systemPercentAccum) >= 1.0 && smallSteps < 4) {
        const bool up = m_systemPercentAccum > 0;
        executeSystemControl(up ? QStringLiteral("VolumeUp") : QStringLiteral("VolumeDown"), true);
        m_systemPercentAccum += up ? -1.0 : 1.0;
        ++smallSteps;
    }
}

void GestureOverrideFilter::applyContinuousSystemControl(qreal deltaY, bool flushPending)
{
    if (deltaY == 0.0) {
        if (flushPending) {
            flushPendingBrightness();
        }
        return;
    }

    const qreal percentDelta = -deltaY * systemPercentPerPixel();
    const bool movingUp = deltaY < 0.0;
    const QString id = QStringLiteral("swipe-%1-%2").arg(m_activeSwipeFingers).arg(movingUp ? QStringLiteral("up") : QStringLiteral("down"));
    const auto it = m_rules.constFind(id);
    if (it == m_rules.constEnd() || !it->enabled || it->actionType != QLatin1String("SystemControl")) {
        if (flushPending) {
            flushPendingBrightness();
        }
        return;
    }

    const QString &value = it->actionValue;
    const bool isBrightness = (value == QLatin1String("BrightnessUp") || value == QLatin1String("BrightnessDown"));
    const bool isVolume = (value == QLatin1String("VolumeUp") || value == QLatin1String("VolumeDown"));
    if (!isBrightness && !isVolume) {
        return;
    }

    const bool inverted = isBrightness
        ? ((movingUp && value == QLatin1String("BrightnessDown")) || (!movingUp && value == QLatin1String("BrightnessUp")))
        : ((movingUp && value == QLatin1String("VolumeDown")) || (!movingUp && value == QLatin1String("VolumeUp")));

    m_systemPercentAccum += inverted ? -percentDelta : percentDelta;

    if (m_lastSystemGestureId != id && std::abs(m_systemPercentAccum) >= 1.0) {
        m_lastSystemGestureId = id;
        qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected").arg(it->label);
    }

    if (isBrightness) {
        applyBrightnessPercentDelta(flushPending);
    } else {
        applyVolumePercentDelta(flushPending);
    }
}

void GestureOverrideFilter::resetSwipeState()
{
    m_activeSwipeFingers = 0;
    m_swipeFired = false;
    m_tabBoxSession = false;
    m_systemControlSession = false;
    m_overviewSession = false;
    m_overviewState = nullptr;
    m_overviewFactor = 0.0;
    m_desktopSession = false;
    m_desktopStart = nullptr;
    m_desktopOutput = nullptr;
    m_desktopOffset = 0.0;
    m_tabBoxStepAccumX = 0.0;
    m_tabBoxStepAccumY = 0.0;
    m_systemPercentAccum = 0.0;
    m_lastSystemGestureId.clear();
    m_brightnessDirty = false;
    m_lastSentBrightness = -1;
    m_lastSentVolumePercent = -1;
    m_swipeAxis = SwipeAxis::None;
    m_swipeDelta = QPointF();
    m_lastSwipeDelta = QPointF();
}

void GestureOverrideFilter::resetPinchState()
{
    m_activePinchFingers = 0;
    m_pinchFired = false;
    m_pinchScale = 1.0;
}

QString GestureOverrideFilter::resolveSwipeGestureId(int fingers, SwipeAxis axis, qreal dx, qreal dy) const
{
    if (axis == SwipeAxis::Horizontal) {
        return QStringLiteral("swipe-%1-%2").arg(fingers).arg(dx < 0 ? QStringLiteral("left") : QStringLiteral("right"));
    }
    if (axis == SwipeAxis::Vertical) {
        return QStringLiteral("swipe-%1-%2").arg(fingers).arg(dy < 0 ? QStringLiteral("up") : QStringLiteral("down"));
    }
    return {};
}

QString GestureOverrideFilter::resolvePinchGestureId(int fingers, qreal scale) const
{
    if (scale < 1.0) {
        return QStringLiteral("pinch-%1-in").arg(fingers);
    }
    if (scale > 1.0) {
        return QStringLiteral("pinch-%1-out").arg(fingers);
    }
    return {};
}

QString GestureOverrideFilter::debounceGroupFor(const QString &gestureId)
{
    if (gestureId == QLatin1String("swipe-3-left") || gestureId == QLatin1String("swipe-3-right")) {
        return QStringLiteral("swipe-3-h");
    }
    if (gestureId == QLatin1String("swipe-3-up") || gestureId == QLatin1String("swipe-3-down")) {
        return QStringLiteral("swipe-3-v");
    }
    if (gestureId == QLatin1String("swipe-4-left") || gestureId == QLatin1String("swipe-4-right")) {
        return QStringLiteral("swipe-4-h");
    }
    if (gestureId == QLatin1String("swipe-4-up") || gestureId == QLatin1String("swipe-4-down")) {
        return QStringLiteral("swipe-4-v");
    }
    if (gestureId == QLatin1String("pinch-4-in") || gestureId == QLatin1String("pinch-4-out")) {
        return QStringLiteral("pinch-4");
    }
    return gestureId;
}

QObject *GestureOverrideFilter::tabBoxObject() const
{
#if KWIN_BUILD_TABBOX
    if (!KWin::workspace() || !KWin::workspace()->tabbox()) {
        return nullptr;
    }
    return reinterpret_cast<QObject *>(KWin::workspace()->tabbox());
#else
    return nullptr;
#endif
}

int GestureOverrideFilter::detectTabBoxColumns(int count, QString &source) const
{
    if (count <= 1) {
        source = QStringLiteral("single");
        return 1;
    }

    // 1. Inspect the live visible Task Switcher QML window directly (public Qt API only).
    //    This handles any screen size, fractional scale, font size, theme margin, or layout.
    auto checkObj = [&](QObject *obj) -> int {
        if (!obj) {
            return 0;
        }
        const QVariant colsVar = obj->property("gridColumns");
        const QVariant rowsVar = obj->property("gridRows");
        if (colsVar.isValid() && rowsVar.isValid()) {
            const int cols = colsVar.toInt();
            const int rows = rowsVar.toInt();
            if (cols > 0 && rows > 0 && cols <= count && cols * rows >= count) {
                source = QStringLiteral("live-gridColumns");
                return cols;
            }
        }
        const QVariant cellWVar = obj->property("cellWidth");
        const QVariant widthVar = obj->property("width");
        const QVariant countVar = obj->property("count");
        if (cellWVar.isValid() && widthVar.isValid() && countVar.isValid()) {
            const qreal cellW = cellWVar.toDouble();
            const qreal viewW = widthVar.toDouble();
            const int viewCount = countVar.toInt();
            if (cellW > 0.0 && viewW > 0.0 && viewCount == count) {
                source = QStringLiteral("live-GridView");
                return std::max(1, std::min(count, static_cast<int>(std::floor((viewW + 1.0) / cellW))));
            }
        }
        const QVariant orientVar = obj->property("orientation");
        if (orientVar.isValid() && countVar.isValid() && countVar.toInt() == count && !cellWVar.isValid()) {
            source = QStringLiteral("live-ListView");
            return (orientVar.toInt() == Qt::Horizontal) ? count : 1;
        }
        return 0;
    };

    const QWindowList windows = QGuiApplication::allWindows();
    for (QWindow *win : windows) {
        if (!win || !win->isVisible()) {
            continue;
        }
        if (int cols = checkObj(win->property("mainItem").value<QObject *>()); cols > 0) {
            return cols;
        }
        const QList<QObject *> children = win->findChildren<QObject *>();
        for (QObject *child : children) {
            if (int cols = checkObj(child); cols > 0) {
                return cols;
            }
        }
    }

    source = QStringLiteral("estimate");
    return estimateTabBoxColumns(count);
}

int GestureOverrideFilter::estimateTabBoxColumns(int count) const
{
    if (count <= 1) {
        return 1;
    }
    if (m_tabBoxLayoutName == QLatin1String("compact") || m_tabBoxLayoutName == QLatin1String("sidebar")) {
        return 1;
    }
    if (m_tabBoxLayoutName == QLatin1String("coverswitch") || m_tabBoxLayoutName == QLatin1String("flipswitch")) {
        return count;
    }

    int screenW = 1920;
    int screenH = 1080;
    if (KWin::workspace() && KWin::workspace()->activeOutput()) {
        const auto geom = KWin::workspace()->activeOutput()->geometry();
        if (geom.width() > 0 && geom.height() > 0) {
            screenW = geom.width();
            screenH = geom.height();
        }
    }

    // Plasma/Kirigami default gridUnit is ~18px at standard 96dpi; fallback uses it
    // only when the live QML Task Switcher window cannot be inspected yet.
    const qreal gridUnit = 18.0;
    const qreal maxWidth = screenW * 0.9;
    const qreal maxHeight = screenH * 0.7;
    const qreal hoverMargins = 12.0;

    if (m_tabBoxLayoutName == QLatin1String("big_icons")) {
        const qreal iconCell = (gridUnit * 6.0) + hoverMargins;
        return std::max(1, std::min(count, static_cast<int>(std::floor(maxWidth / iconCell))));
    }

    // Mirror Plasma 6's thumbnail_grid greedy balanced column algorithm.
    const qreal screenFactor = static_cast<qreal>(screenW) / static_cast<qreal>(screenH);
    const qreal thumbnailWidth = gridUnit * 16.0;
    const qreal thumbnailHeight = thumbnailWidth / screenFactor;
    const qreal cellWidth = hoverMargins + thumbnailWidth;
    const qreal cellHeight = hoverMargins + (gridUnit * 2.0) + thumbnailHeight;

    const int maxColsByWidth = std::max(1, static_cast<int>(std::floor(maxWidth / cellWidth)));
    const int startC = std::min(count, maxColsByWidth);
    const int startResidue = count % startC;
    if (startResidue == 0 || startC <= 1) {
        return startC;
    }

    auto recurse = [&](auto &&self, int prevC, int prevBestC, int prevDiff) -> int {
        const int c = prevC - 1;
        if (c <= 0 || prevC * prevC <= count + prevDiff
            || maxHeight < std::ceil(static_cast<qreal>(count) / c) * cellHeight) {
            return prevBestC;
        }
        const int residue = count % c;
        if (residue == 0) {
            return c;
        }
        const int diff = c - residue;
        if (diff < prevDiff) {
            return self(self, c, c, diff);
        }
        return self(self, c, prevBestC, diff);
    };

    return std::max(1, recurse(recurse, startC, startC, startC - startResidue));
}

void GestureOverrideFilter::stepTabBox2D(int dCol, int dRow, const QString &label)
{
#if KWIN_BUILD_TABBOX
    if (!KWin::workspace() || !KWin::workspace()->tabbox()) {
        return;
    }

    TabBox::TabBox *tabBox = KWin::workspace()->tabbox();
    const QList<Window *> clients = tabBox->currentClientList();
    const int count = static_cast<int>(clients.size());
    if (count <= 1) {
        return;
    }

    Window *current = tabBox->currentClient();
    const int idx = current ? static_cast<int>(clients.indexOf(current)) : -1;
    if (idx < 0) {
        tabBox->nextPrev(dCol > 0 || dRow > 0);
        return;
    }

    QString colSource;
    const int cols = detectTabBoxColumns(count, colSource);
    const int rows = (count + cols - 1) / cols;
    const int row = idx / cols;
    const int col = idx % cols;

    // On 1-column vertical lists (compact/sidebar), map left/right to up/down too.
    if (cols == 1 && dRow == 0 && dCol != 0) {
        dRow = dCol;
        dCol = 0;
    }

    int nextIdx = idx;
    if (dCol > 0) {
        if (col + 1 < cols && idx + 1 < count) {
            nextIdx = idx + 1;
        }
    } else if (dCol < 0) {
        if (col > 0) {
            nextIdx = idx - 1;
        }
    } else if (dRow != 0) {
        const int targetRow = row + (dRow > 0 ? 1 : -1);
        if (targetRow >= 0 && targetRow < rows) {
            const int start = targetRow * cols;
            const int end = std::min(count, start + cols);
            const bool centeredRow = (m_tabBoxLayoutName == QLatin1String("centered_thumbnail_grid"));
            const int curItems = std::min(cols, count - row * cols);
            const qreal curOffset = centeredRow ? (cols - curItems) * 0.5 : 0.0;
            const qreal targetOffset = centeredRow ? (cols - (end - start)) * 0.5 : 0.0;
            const qreal curCenter = curOffset + col + 0.5;

            int bestIdx = start;
            qreal bestDist = std::abs((targetOffset + 0.5) - curCenter);
            for (int i = start + 1; i < end; ++i) {
                const qreal dist = std::abs((targetOffset + (i - start) + 0.5) - curCenter);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestIdx = i;
                }
            }
            nextIdx = bestIdx;
        }
    }

    if (nextIdx == idx) {
        return; // Stop cleanly at the grid edge instead of wrapping.
    }

    tabBox->setCurrentClient(clients.at(nextIdx));
    qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: Task Switcher 2D step (%1 -> %2, grid %3x%4, src=%5, layout=%6) for %7")
                             .arg(idx)
                             .arg(nextIdx)
                             .arg(cols)
                             .arg(rows)
                             .arg(colSource, m_tabBoxLayoutName, label);
#else
    Q_UNUSED(dCol)
    Q_UNUSED(dRow)
    Q_UNUSED(label)
#endif
}

bool GestureOverrideFilter::beginOrStepTabBox(bool forward, const QString &label)
{
#if KWIN_BUILD_TABBOX
    if (!KWin::workspace() || !KWin::workspace()->tabbox()) {
        return false;
    }

    TabBox::TabBox *tabBox = KWin::workspace()->tabbox();
    if (!m_tabBoxSession) {
        tabBox->setMode(TabBoxWindowsMode);
        tabBox->reset(false);
        tabBox->nextPrev(forward);
        // Call show() ONLY once when opening the session: calling show() again
        // while m_displayRefCount > 0 sets m_isShown = false in KWin 6.8.4 and
        // permanently leaks m_displayRefCount (hiding even physical Alt+Tab).
        tabBox->show();
        m_tabBoxSession = true;
        qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: Task Switcher shown (%1, layout=%2) for %3")
                                 .arg(forward ? QStringLiteral("Alt+Tab") : QStringLiteral("Alt+Shift+Tab"),
                                      m_tabBoxLayoutName, label);
    } else {
        stepTabBox2D(forward ? 1 : -1, 0, label);
    }
    return true;
#else
    Q_UNUSED(forward)
    Q_UNUSED(label)
    return false;
#endif
}

void GestureOverrideFilter::acceptTabBox()
{
#if KWIN_BUILD_TABBOX
    if (!KWin::workspace() || !KWin::workspace()->tabbox()) {
        return;
    }
    KWin::workspace()->tabbox()->accept(true);
#endif
}

void GestureOverrideFilter::closeTabBox()
{
#if KWIN_BUILD_TABBOX
    if (KWin::workspace() && KWin::workspace()->tabbox()) {
        KWin::workspace()->tabbox()->close(true);
        return;
    }
#endif
    if (KWin::effects) {
        KWin::effects->closeTabBox();
    }
}

bool GestureOverrideFilter::pointerAxis(PointerAxisEvent *event)
{
    if (!event || !m_pluginEnabled) {
        return false;
    }
    // Never delay mouse wheels or non-finger scroll devices.
    if (event->source != PointerAxisSource::Finger) {
        return false;
    }
    // Never leak accidental 2-finger scroll while a 3/4-finger gesture is active.
    if (m_activeSwipeFingers >= 3 || m_activePinchFingers >= 3) {
        return true;
    }

    const bool isStop = (event->delta == 0.0 && event->deltaV120 == 0);
    if (isStop) {
        const bool suppressStop = m_fingerScrollActive && !m_fingerScrollPassed;
        m_fingerScrollActive = false;
        m_fingerScrollPassed = false;
        m_fingerScrollAccum = 0.0;
        return suppressStop;
    }

    const qint64 now = m_clock.elapsed();
    if (!m_fingerScrollActive || ((now - m_fingerScrollStartMs) > 250 && !m_fingerScrollPassed)) {
        m_fingerScrollActive = true;
        m_fingerScrollPassed = false;
        m_fingerScrollStartMs = now;
        m_fingerScrollAccum = 0.0;
    }

    if (!m_fingerScrollPassed) {
        m_fingerScrollAccum += std::abs(event->delta);
        if ((now - m_fingerScrollStartMs) < kFingerScrollGraceMs && m_fingerScrollAccum < kFingerScrollGraceDelta) {
            return true; // Hold back tiny initial scroll burst in case a 3rd/4th finger is landing.
        }
        m_fingerScrollPassed = true;
    }

    return false;
}

bool GestureOverrideFilter::swipeGestureBegin(PointerSwipeGestureBeginEvent *event)
{
    if (!event || event->fingerCount < 3 || !hasEnabledSwipeForFingers(event->fingerCount)) {
        return false;
    }

    // Abort any pending 2-finger scroll grace burst so it never leaks to the app.
    m_fingerScrollActive = false;
    m_fingerScrollPassed = false;
    m_fingerScrollAccum = 0.0;

    resetSwipeState();
    m_activeSwipeFingers = event->fingerCount;
    if (event->fingerCount == 4
        && (isContinuousSystemGesture(QStringLiteral("swipe-4-up"))
            || isContinuousSystemGesture(QStringLiteral("swipe-4-down")))) {
        refreshBrightnessStateAsync();
        refreshVolumeStateAsync();
    }
    return true; // Consume so KDE's built-in gesture handler does NOT also fire
}

bool GestureOverrideFilter::swipeGestureUpdate(PointerSwipeGestureUpdateEvent *event)
{
    if (m_activeSwipeFingers == 0) {
        return false;
    }
    if (!event) {
        return true;
    }

    m_swipeDelta += event->delta;
    m_lastSwipeDelta = event->delta;

    if (m_swipeAxis == SwipeAxis::None && std::hypot(m_swipeDelta.x(), m_swipeDelta.y()) >= kAxisLockThreshold) {
        m_swipeAxis = (std::abs(m_swipeDelta.x()) >= std::abs(m_swipeDelta.y()))
            ? SwipeAxis::Horizontal
            : SwipeAxis::Vertical;
    }

    if (m_swipeAxis == SwipeAxis::None) {
        return true;
    }

    // Live 1:1 Overview zoom tracking (GNOME / Windows 11 style).
    if (m_overviewSession) {
        updateOverviewSession(event->delta.y());
        return true;
    }

    // Live 1:1 Virtual Desktop sliding (normal desktop and inside Overview).
    if (m_desktopSession) {
        updateDesktopSession(event->delta.x());
        return true;
    }

    // Live dynamic 2D Task Switcher navigation:
    // Move left/right across columns and up/down across rows matching window positions
    // in the Task Switcher UI (stops cleanly at grid edges).
    if (m_tabBoxSession) {
        m_tabBoxStepAccumX += event->delta.x();
        m_tabBoxStepAccumY += event->delta.y();
        const qreal step = swipeStepDelta();

        while (std::abs(m_tabBoxStepAccumX) >= step || std::abs(m_tabBoxStepAccumY) >= step) {
            if (std::abs(m_tabBoxStepAccumX) >= std::abs(m_tabBoxStepAccumY)) {
                const bool movingRight = m_tabBoxStepAccumX > 0;
                stepTabBox2D(movingRight ? 1 : -1, 0,
                             movingRight ? QStringLiteral("Task Switcher right") : QStringLiteral("Task Switcher left"));
                m_tabBoxStepAccumX += movingRight ? -step : step;
                // Damp orthogonal drift so slight diagonals stay on the intended axis.
                m_tabBoxStepAccumY *= 0.35;
            } else {
                const bool movingDown = m_tabBoxStepAccumY > 0;
                stepTabBox2D(0, movingDown ? 1 : -1,
                             movingDown ? QStringLiteral("Task Switcher down") : QStringLiteral("Task Switcher up"));
                m_tabBoxStepAccumY += movingDown ? -step : step;
                m_tabBoxStepAccumX *= 0.35;
            }
        }
        return true;
    }

    // Smooth, fast proportional Volume / Brightness control while dragging 4 fingers up/down
    if (m_systemControlSession && m_swipeAxis == SwipeAxis::Vertical) {
        applyContinuousSystemControl(event->delta.y(), false);
        return true;
    }

    // Trigger immediately on update once axis locks for continuous Volume / Brightness
    // (carries the entire initial finger travel so it responds instantly with no deadzone).
    if (!m_swipeFired && m_swipeAxis == SwipeAxis::Vertical) {
        const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta.x(), m_swipeDelta.y());
        if (!id.isEmpty() && isContinuousSystemGesture(id)) {
            m_swipeFired = true;
            m_systemControlSession = true;
            m_systemPercentAccum = 0.0;
            m_lastSystemGestureId.clear();
            applyContinuousSystemControl(m_swipeDelta.y(), false);
            return true;
        }

        // Start 1:1 live Overview zoom immediately on vertical axis lock.
        const bool inOverview = isOverviewActive();
        if (!id.isEmpty() && isRealtimeOverviewGesture(id, inOverview)) {
            if (EffectTogglableState *ovState = findOverviewState()) {
                m_swipeFired = true;
                m_overviewSession = true;
                m_overviewState = ovState;
                m_overviewOpening = !inOverview;
                const auto it = m_rules.constFind(id);
                if (it != m_rules.constEnd()) {
                    qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected (1:1 Overview)").arg(it->label);
                }
                updateOverviewSession(m_swipeDelta.y());
                return true;
            }
        }
    }

    // Start 1:1 live Virtual Desktop slide immediately on horizontal axis lock.
    if (!m_swipeFired && m_swipeAxis == SwipeAxis::Horizontal) {
        const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta.x(), m_swipeDelta.y());
        const bool inOverview = isOverviewActive();
        if (!id.isEmpty() && isRealtimeDesktopGesture(id, inOverview)) {
            VirtualDesktopManager *vdm = VirtualDesktopManager::self();
            LogicalOutput *out = KWin::workspace() ? KWin::workspace()->activeOutput() : nullptr;
            VirtualDesktop *cur = vdm ? vdm->currentDesktop(out) : nullptr;
            if (vdm && cur) {
                m_swipeFired = true;
                m_desktopSession = true;
                m_desktopStart = cur;
                m_desktopOutput = out;
                m_desktopLeftNext = desktopLeftIsNext(id, inOverview);
                const auto it = m_rules.constFind(id);
                if (it != m_rules.constEnd()) {
                    qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected (1:1 Desktop)").arg(it->label);
                }
                updateDesktopSession(m_swipeDelta.x());
                return true;
            }
        }
    }

    // Trigger immediately on update once threshold is reached (snappy Windows 11 feel)
    if (!m_swipeFired) {
        const qreal travel = (m_swipeAxis == SwipeAxis::Horizontal)
            ? std::abs(m_swipeDelta.x())
            : std::abs(m_swipeDelta.y());
        const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta.x(), m_swipeDelta.y());
        const bool isTaskSwitcher = (!id.isEmpty() && m_swipeAxis == SwipeAxis::Horizontal
                                     && isWindowSwitcherGesture(id) && !isOverviewActive());
        const qreal minTravel = isTaskSwitcher ? taskSwitcherMinDelta() : swipeMinDelta();
        if (!id.isEmpty() && travel >= minTravel) {
            if (isTaskSwitcher) {
                const auto it = m_rules.constFind(id);
                const bool forward = (it != m_rules.constEnd() && it->actionValue == QLatin1String("NextWindow"));
                const QString label = (it != m_rules.constEnd()) ? it->label : id;
                if (beginOrStepTabBox(forward, label)) {
                    qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected").arg(label);
                    m_swipeFired = true;
                    m_tabBoxStepAccumX = 0.0;
                    m_tabBoxStepAccumY = 0.0;
                    return true;
                }
            }
            m_swipeFired = true;
            dispatchGesture(id);
        }
    }

    return true;
}

bool GestureOverrideFilter::swipeGestureEnd(PointerSwipeGestureEndEvent *)
{
    if (m_activeSwipeFingers == 0) {
        return false;
    }

    if (m_tabBoxSession) {
        // Release fingers => accept highlighted window and close Task Switcher!
        acceptTabBox();
        resetSwipeState();
        return true;
    }

    if (m_overviewSession) {
        finishOverviewSession(false);
        resetSwipeState();
        return true;
    }

    if (m_desktopSession) {
        finishDesktopSession(false);
        resetSwipeState();
        return true;
    }

    if (m_systemControlSession) {
        flushPendingBrightness();
        flushPendingVolume();
        resetSwipeState();
        return true;
    }

    if (!m_swipeFired && m_swipeAxis != SwipeAxis::None) {
        const qreal travel = (m_swipeAxis == SwipeAxis::Horizontal)
            ? std::abs(m_swipeDelta.x())
            : std::abs(m_swipeDelta.y());
        // Slightly forgiving release threshold for fast flicks
        if (travel >= swipeMinDelta() * 0.7) {
            const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta.x(), m_swipeDelta.y());
            if (!id.isEmpty()) {
                dispatchGesture(id);
            }
        }
    }

    resetSwipeState();
    return true;
}

bool GestureOverrideFilter::swipeGestureCancelled(PointerSwipeGestureCancelEvent *)
{
    if (m_activeSwipeFingers == 0) {
        return false;
    }

    if (m_overviewSession) {
        finishOverviewSession(true);
        resetSwipeState();
        return true;
    }

    if (m_desktopSession) {
        finishDesktopSession(true);
        resetSwipeState();
        return true;
    }

    if (m_tabBoxSession) {
        closeTabBox();
    }

    resetSwipeState();
    return true;
}

bool GestureOverrideFilter::pinchGestureBegin(PointerPinchGestureBeginEvent *event)
{
    if (!event || event->fingerCount < 3 || !hasEnabledPinchForFingers(event->fingerCount)) {
        return false;
    }

    resetPinchState();
    m_activePinchFingers = event->fingerCount;
    return true;
}

bool GestureOverrideFilter::pinchGestureUpdate(PointerPinchGestureUpdateEvent *event)
{
    if (m_activePinchFingers == 0) {
        return false;
    }
    if (!event) {
        return true;
    }

    m_pinchScale = event->scale;

    if (!m_pinchFired && std::abs(m_pinchScale - 1.0) >= pinchMinScaleDelta()) {
        const QString id = resolvePinchGestureId(m_activePinchFingers, m_pinchScale);
        if (!id.isEmpty()) {
            m_pinchFired = true;
            dispatchGesture(id);
        }
    }

    return true;
}

bool GestureOverrideFilter::pinchGestureEnd(PointerPinchGestureEndEvent *)
{
    if (m_activePinchFingers == 0) {
        return false;
    }

    if (!m_pinchFired && std::abs(m_pinchScale - 1.0) >= pinchMinScaleDelta() * 0.7) {
        const QString id = resolvePinchGestureId(m_activePinchFingers, m_pinchScale);
        if (!id.isEmpty()) {
            dispatchGesture(id);
        }
    }

    resetPinchState();
    return true;
}

bool GestureOverrideFilter::pinchGestureCancelled(PointerPinchGestureCancelEvent *)
{
    if (m_activePinchFingers == 0) {
        return false;
    }

    resetPinchState();
    return true;
}

bool GestureOverrideFilter::isOverviewActive() const
{
    return KWin::effects && (KWin::effects->isEffectActive(QStringLiteral("overview"))
                             || KWin::effects->isEffectActive(QStringLiteral("windowview")));
}

bool GestureOverrideFilter::isShowingDesktop() const
{
    return KWin::workspace() && KWin::workspace()->showingDesktop();
}

void GestureOverrideFilter::dispatchGesture(const QString &gestureId)
{
    if (!m_pluginEnabled) {
        return;
    }

    const auto it = m_rules.constFind(gestureId);
    if (it == m_rules.constEnd() || !it->enabled) {
        return;
    }

    const QString groupKey = debounceGroupFor(gestureId);
    const qint64 now = m_clock.elapsed();
    const qint64 last = m_lastFiredMs.value(groupKey, -m_debounceMs - 1);
    if (now - last < m_debounceMs) {
        return;
    }
    m_lastFiredMs.insert(groupKey, now);

    // Emit the same log format used by the QML effect so KCM "Test Gestures" stays live.
    qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected").arg(it->label);
    executeRule(*it);
}

void GestureOverrideFilter::executeRule(const GestureRule &rule)
{
    const bool inOverview = isOverviewActive();
    const bool showingDesktop = isShowingDesktop();

    qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: Executing %1 (%2) for %3 [overview=%4, showDesktop=%5]")
                             .arg(rule.actionType, rule.actionValue, rule.label,
                                  inOverview ? QStringLiteral("true") : QStringLiteral("false"),
                                  showingDesktop ? QStringLiteral("true") : QStringLiteral("false"));

    // Inside Overview, both 3-finger and 4-finger horizontal swipes switch virtual
    // desktops using the same direction configured for 4-finger horizontal swipe
    // (default natural direction: left -> Next, right -> Previous).
    if (inOverview && (rule.gestureId == QLatin1String("swipe-3-left") || rule.gestureId == QLatin1String("swipe-3-right"))) {
        const bool isLeft = (rule.gestureId == QLatin1String("swipe-3-left"));
        const QString mirrorId = isLeft ? QStringLiteral("swipe-4-left") : QStringLiteral("swipe-4-right");
        QString desktopAction = isLeft ? QStringLiteral("Next") : QStringLiteral("Previous");
        const auto mirrorIt = m_rules.constFind(mirrorId);
        if (mirrorIt != m_rules.constEnd() && mirrorIt->actionType == QLatin1String("VirtualDesktop")
            && (mirrorIt->actionValue == QLatin1String("Next") || mirrorIt->actionValue == QLatin1String("Previous"))) {
            desktopAction = mirrorIt->actionValue;
        }
        invokeKWinShortcut(desktopAction == QLatin1String("Next")
                               ? QStringLiteral("Switch to Next Desktop")
                               : QStringLiteral("Switch to Previous Desktop"));
        return;
    }

    if (rule.actionType == QLatin1String("KWinEffect")) {
        if (rule.actionValue == QLatin1String("Overview")) {
            if (!inOverview) {
                if (showingDesktop && KWin::workspace()) {
                    KWin::workspace()->setShowingDesktop(false, true);
                }
                invokeKWinShortcut(QStringLiteral("Overview"));
            }
            return;
        }
        if (rule.actionValue == QLatin1String("ShowDesktop")) {
            if (inOverview) {
                invokeKWinShortcut(QStringLiteral("Overview"));
            } else if (KWin::workspace()) {
                KWin::workspace()->setShowingDesktop(!showingDesktop, true);
            } else {
                invokeKWinShortcut(QStringLiteral("Show Desktop"));
            }
            return;
        }
        toggleKWinEffect(rule.actionValue);
        return;
    }

    if (rule.actionType == QLatin1String("WindowManagement")) {
        if (rule.actionValue == QLatin1String("PreviousWindow")) {
            invokeKWinShortcut(QStringLiteral("Walk Through Windows (Reverse)"));
        } else if (rule.actionValue == QLatin1String("NextWindow")) {
            invokeKWinShortcut(QStringLiteral("Walk Through Windows"));
        } else if (rule.actionValue == QLatin1String("Minimize")) {
            if (inOverview) {
                invokeKWinShortcut(QStringLiteral("Overview"));
            } else if (KWin::workspace()) {
                KWin::workspace()->slotWindowMinimize();
            }
        } else if (rule.actionValue == QLatin1String("Maximize")) {
            if (inOverview) {
                invokeKWinShortcut(QStringLiteral("Overview"));
            } else if (showingDesktop && KWin::workspace()) {
                KWin::workspace()->setShowingDesktop(false, true);
            } else if (KWin::workspace()) {
                KWin::workspace()->slotWindowMaximize();
            }
        } else if (rule.actionValue == QLatin1String("Close")) {
            if (inOverview) {
                invokeKWinShortcut(QStringLiteral("Overview"));
            } else if (KWin::workspace()) {
                KWin::workspace()->slotWindowClose();
            }
        } else {
            qWarning() << "KDE-gesture-plugin: Unsupported WindowManagement value:" << rule.actionValue;
        }
        return;
    }

    if (rule.actionType == QLatin1String("SystemControl")) {
        if (!executeSystemControl(rule.actionValue, false)) {
            qWarning() << "KDE-gesture-plugin: Unsupported SystemControl value:" << rule.actionValue;
        }
        return;
    }

    if (rule.actionType == QLatin1String("VirtualDesktop")) {
        if (rule.actionValue == QLatin1String("Previous")) {
            invokeKWinShortcut(QStringLiteral("Switch to Previous Desktop"));
        } else if (rule.actionValue == QLatin1String("Next")) {
            invokeKWinShortcut(QStringLiteral("Switch to Next Desktop"));
        } else {
            qWarning() << "KDE-gesture-plugin: Unsupported VirtualDesktop value:" << rule.actionValue;
        }
        return;
    }

    if (rule.actionType == QLatin1String("Shortcut")) {
        invokeKWinShortcut(rule.actionValue);
        return;
    }

    if (rule.actionType == QLatin1String("Command")) {
        if (!m_allowCustomCommands) {
            qWarning() << "KDE-gesture-plugin: Custom command disabled (AllowCustomCommands=false)";
            return;
        }
        invokeCustomCommand(rule.gestureId);
        return;
    }

    qWarning() << "KDE-gesture-plugin: Unsupported actionType:" << rule.actionType;
}

bool GestureOverrideFilter::executeSystemControl(const QString &value, bool fineStep) const
{
    if (value == QLatin1String("VolumeUp")) {
        invokeComponentShortcut(QStringLiteral("kmix"), fineStep ? QStringLiteral("increase_volume_small") : QStringLiteral("increase_volume"));
        return true;
    }
    if (value == QLatin1String("VolumeDown")) {
        invokeComponentShortcut(QStringLiteral("kmix"), fineStep ? QStringLiteral("decrease_volume_small") : QStringLiteral("decrease_volume"));
        return true;
    }
    if (value == QLatin1String("VolumeMute")) {
        invokeComponentShortcut(QStringLiteral("kmix"), QStringLiteral("mute"));
        return true;
    }
    if (value == QLatin1String("BrightnessUp")) {
        invokeComponentShortcut(QStringLiteral("org_kde_powerdevil"), fineStep ? QStringLiteral("Increase Screen Brightness Small") : QStringLiteral("Increase Screen Brightness"));
        return true;
    }
    if (value == QLatin1String("BrightnessDown")) {
        invokeComponentShortcut(QStringLiteral("org_kde_powerdevil"), fineStep ? QStringLiteral("Decrease Screen Brightness Small") : QStringLiteral("Decrease Screen Brightness"));
        return true;
    }
    return false;
}

void GestureOverrideFilter::invokeComponentShortcut(const QString &component, const QString &shortcutName) const
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/") + component,
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QStringLiteral("invokeShortcut"));
    msg << shortcutName;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void GestureOverrideFilter::invokeKWinShortcut(const QString &shortcutName) const
{
    invokeComponentShortcut(QStringLiteral("kwin"), shortcutName);
}

void GestureOverrideFilter::toggleKWinEffect(const QString &effectId) const
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("toggleEffect"));
    msg << effectId;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void GestureOverrideFilter::invokeCustomCommand(const QString &gestureId) const
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.gestureplugin.CommandRunner"),
        QStringLiteral("/CommandRunner"),
        QStringLiteral("org.kde.gestureplugin.CommandRunner"),
        QStringLiteral("ExecuteGestureCommand"));
    msg << gestureId;
    QDBusConnection::sessionBus().asyncCall(msg);
}

GestureOverridePlugin::GestureOverridePlugin()
    : Plugin()
    , m_filter(std::make_unique<GestureOverrideFilter>())
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(QString::fromLatin1(kPowerService),
                QString::fromLatin1(kBrightnessPath),
                QString::fromLatin1(kBrightnessIface),
                QStringLiteral("brightnessChanged"),
                this,
                SLOT(onBrightnessChanged(int)));
    bus.connect(QString::fromLatin1(kPowerService),
                QString::fromLatin1(kBrightnessPath),
                QString::fromLatin1(kBrightnessIface),
                QStringLiteral("brightnessMaxChanged"),
                this,
                SLOT(onBrightnessMaxChanged(int)));

    if (KWin::input()) {
        KWin::input()->installInputEventFilter(m_filter.get());
        qInfo() << "KDE-gesture-plugin: Native KWin gesture override plugin loaded (blocking conflicting built-in gestures)";
    } else {
        qWarning() << "KDE-gesture-plugin: KWin::input() was null during plugin initialization";
    }
}

GestureOverridePlugin::~GestureOverridePlugin()
{
    m_filter.reset();
    qInfo() << "KDE-gesture-plugin: Native KWin gesture override plugin unloaded";
}

void GestureOverridePlugin::onBrightnessChanged(int value)
{
    if (m_filter) {
        m_filter->setCachedBrightness(value);
    }
}

void GestureOverridePlugin::onBrightnessMaxChanged(int maxValue)
{
    if (m_filter) {
        m_filter->setCachedBrightnessMax(maxValue);
    }
}

std::unique_ptr<Plugin> GestureOverridePluginFactory::create() const
{
    return std::make_unique<GestureOverridePlugin>();
}

} // namespace KWin
