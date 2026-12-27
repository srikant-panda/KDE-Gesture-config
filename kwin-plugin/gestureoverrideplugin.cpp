/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "gestureoverrideplugin.h"

#include <KConfigGroup>

#include <effect/effecthandler.h>
#include <input_event.h>
#include <workspace.h>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDebug>

#include <algorithm>
#include <cmath>

namespace KWin
{

namespace
{
constexpr auto kConfigGroupName = "Effect-kde-gesture-plugin";
constexpr qreal kKWinBaseSwipeDelta = 200.0;
constexpr qreal kKWinBasePinchScaleDelta = 0.2;
constexpr qreal kAxisLockThreshold = 12.0;

const QStringList kValidActionTypes = {
    QStringLiteral("WindowManagement"),
    QStringLiteral("KWinEffect"),
    QStringLiteral("VirtualDesktop"),
    QStringLiteral("Shortcut"),
    QStringLiteral("Command"),
};

QList<GestureRule> defaultRules()
{
    return {
        {QStringLiteral("swipe-3-left"), QStringLiteral("Swipe3Left"), QStringLiteral("Three-finger swipe left"), true, QStringLiteral("WindowManagement"), QStringLiteral("PreviousWindow")},
        {QStringLiteral("swipe-3-right"), QStringLiteral("Swipe3Right"), QStringLiteral("Three-finger swipe right"), true, QStringLiteral("WindowManagement"), QStringLiteral("NextWindow")},
        {QStringLiteral("swipe-3-up"), QStringLiteral("Swipe3Up"), QStringLiteral("Three-finger swipe up"), true, QStringLiteral("KWinEffect"), QStringLiteral("Overview")},
        {QStringLiteral("swipe-3-down"), QStringLiteral("Swipe3Down"), QStringLiteral("Three-finger swipe down"), true, QStringLiteral("KWinEffect"), QStringLiteral("ShowDesktop")},
        {QStringLiteral("swipe-4-left"), QStringLiteral("Swipe4Left"), QStringLiteral("Four-finger swipe left"), true, QStringLiteral("VirtualDesktop"), QStringLiteral("Previous")},
        {QStringLiteral("swipe-4-right"), QStringLiteral("Swipe4Right"), QStringLiteral("Four-finger swipe right"), true, QStringLiteral("VirtualDesktop"), QStringLiteral("Next")},
        {QStringLiteral("pinch-4-in"), QStringLiteral("Pinch4In"), QStringLiteral("Four-finger pinch in"), true, QStringLiteral("WindowManagement"), QStringLiteral("Minimize")},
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
    reloadConfig();

    QObject::connect(m_watcher.data(), &KConfigWatcher::configChanged, m_watcher.data(),
                     [this](const KConfigGroup &group, const QByteArrayList &) {
                         if (group.name() == QLatin1String(kConfigGroupName)) {
                             reloadConfig();
                             qInfo() << "KDE-gesture-plugin: Override filter reloaded configuration"
                                     << "(enabled=" << m_pluginEnabled
                                     << "swipe=" << m_swipeThresholdPercent << "%"
                                     << "pinch=" << m_pinchThresholdPercent << "%"
                                     << "debounce=" << m_debounceMs << "ms)";
                         }
                     });
}

GestureOverrideFilter::~GestureOverrideFilter() = default;

void GestureOverrideFilter::reloadConfig()
{
    m_config->reparseConfiguration();
    const KConfigGroup group(m_config, QString::fromLatin1(kConfigGroupName));

    m_pluginEnabled = group.readEntry(QStringLiteral("Enabled"), true);
    m_allowCustomCommands = group.readEntry(QStringLiteral("AllowCustomCommands"), false);
    m_swipeThresholdPercent = std::clamp(group.readEntry(QStringLiteral("SwipeThreshold"), 100), 30, 100);
    m_pinchThresholdPercent = std::clamp(group.readEntry(QStringLiteral("PinchThreshold"), 100), 30, 100);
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

qreal GestureOverrideFilter::swipeMinDelta() const
{
    return kKWinBaseSwipeDelta * (static_cast<qreal>(m_swipeThresholdPercent) / 100.0);
}

qreal GestureOverrideFilter::pinchMinScaleDelta() const
{
    return kKWinBasePinchScaleDelta * (static_cast<qreal>(m_pinchThresholdPercent) / 100.0);
}

void GestureOverrideFilter::resetSwipeState()
{
    m_activeSwipeFingers = 0;
    m_swipeFired = false;
    m_swipeAxis = SwipeAxis::None;
    m_swipeDelta = QPointF();
}

void GestureOverrideFilter::resetPinchState()
{
    m_activePinchFingers = 0;
    m_pinchFired = false;
    m_pinchScale = 1.0;
}

QString GestureOverrideFilter::resolveSwipeGestureId(int fingers, SwipeAxis axis, const QPointF &delta) const
{
    if (axis == SwipeAxis::Horizontal) {
        return QStringLiteral("swipe-%1-%2").arg(fingers).arg(delta.x() < 0 ? QStringLiteral("left") : QStringLiteral("right"));
    }
    if (axis == SwipeAxis::Vertical) {
        return QStringLiteral("swipe-%1-%2").arg(fingers).arg(delta.y() < 0 ? QStringLiteral("up") : QStringLiteral("down"));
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

bool GestureOverrideFilter::swipeGestureBegin(PointerSwipeGestureBeginEvent *event)
{
    if (!event || event->fingerCount < 3 || !hasEnabledSwipeForFingers(event->fingerCount)) {
        return false;
    }

    resetSwipeState();
    m_activeSwipeFingers = event->fingerCount;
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

    if (m_swipeAxis == SwipeAxis::None && std::hypot(m_swipeDelta.x(), m_swipeDelta.y()) >= kAxisLockThreshold) {
        m_swipeAxis = (std::abs(m_swipeDelta.x()) >= std::abs(m_swipeDelta.y()))
            ? SwipeAxis::Horizontal
            : SwipeAxis::Vertical;
    }

    if (m_swipeThresholdPercent < 100 && !m_swipeFired && m_swipeAxis != SwipeAxis::None) {
        const qreal travel = (m_swipeAxis == SwipeAxis::Horizontal)
            ? std::abs(m_swipeDelta.x())
            : std::abs(m_swipeDelta.y());
        if (travel >= swipeMinDelta()) {
            const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta);
            if (!id.isEmpty()) {
                m_swipeFired = true;
                dispatchGesture(id);
            }
        }
    }

    return true;
}

bool GestureOverrideFilter::swipeGestureEnd(PointerSwipeGestureEndEvent *)
{
    if (m_activeSwipeFingers == 0) {
        return false;
    }

    if (!m_swipeFired && m_swipeAxis != SwipeAxis::None) {
        const qreal travel = (m_swipeAxis == SwipeAxis::Horizontal)
            ? std::abs(m_swipeDelta.x())
            : std::abs(m_swipeDelta.y());
        if (travel >= swipeMinDelta()) {
            const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta);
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

    if (m_pinchThresholdPercent < 100 && !m_pinchFired) {
        if (std::abs(m_pinchScale - 1.0) >= pinchMinScaleDelta()) {
            const QString id = resolvePinchGestureId(m_activePinchFingers, m_pinchScale);
            if (!id.isEmpty()) {
                m_pinchFired = true;
                dispatchGesture(id);
            }
        }
    }

    return true;
}

bool GestureOverrideFilter::pinchGestureEnd(PointerPinchGestureEndEvent *)
{
    if (m_activePinchFingers == 0) {
        return false;
    }

    if (!m_pinchFired && std::abs(m_pinchScale - 1.0) >= pinchMinScaleDelta()) {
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

    const qint64 now = m_clock.elapsed();
    const qint64 last = m_lastFiredMs.value(gestureId, -m_debounceMs - 1);
    if (now - last < m_debounceMs) {
        return;
    }
    m_lastFiredMs.insert(gestureId, now);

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

    if (rule.actionType == QLatin1String("KWinEffect")) {
        if (rule.actionValue == QLatin1String("Overview")) {
            // Windows 11 behavior: swipe up opens Overview if closed; stays open if already open.
            if (!inOverview) {
                if (showingDesktop && KWin::workspace()) {
                    KWin::workspace()->setShowingDesktop(false, true);
                }
                invokeKWinShortcut(QStringLiteral("Overview"));
            }
            return;
        }
        if (rule.actionValue == QLatin1String("ShowDesktop")) {
            // Windows 11 behavior:
            //   - From Overview: close Overview and return to normal desktop!
            //   - From Show Desktop: restore windows back to normal!
            //   - From normal desktop: show desktop!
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
        } else {
            qWarning() << "KDE-gesture-plugin: Unsupported WindowManagement value:" << rule.actionValue;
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

void GestureOverrideFilter::invokeKWinShortcut(const QString &shortcutName) const
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QStringLiteral("invokeShortcut"));
    msg << shortcutName;
    QDBusConnection::sessionBus().asyncCall(msg);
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

std::unique_ptr<Plugin> GestureOverridePluginFactory::create() const
{
    return std::make_unique<GestureOverridePlugin>();
}

} // namespace KWin
