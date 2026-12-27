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
#include <QMetaObject>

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
        {QStringLiteral("swipe-3-down"), QStringLiteral("Swipe3Down"), QStringLiteral("Three-finger swipe down"), true, QStringLiteral("KWinEffect"), QStringLiteral("ShowDesktop")},
        {QStringLiteral("swipe-4-left"), QStringLiteral("Swipe4Left"), QStringLiteral("Four-finger swipe left"), true, QStringLiteral("VirtualDesktop"), QStringLiteral("Next")},
        {QStringLiteral("swipe-4-right"), QStringLiteral("Swipe4Right"), QStringLiteral("Four-finger swipe right"), true, QStringLiteral("VirtualDesktop"), QStringLiteral("Previous")},
        {QStringLiteral("swipe-4-up"), QStringLiteral("Swipe4Up"), QStringLiteral("Four-finger swipe up"), true, QStringLiteral("SystemControl"), QStringLiteral("VolumeUp")},
        {QStringLiteral("swipe-4-down"), QStringLiteral("Swipe4Down"), QStringLiteral("Four-finger swipe down"), true, QStringLiteral("SystemControl"), QStringLiteral("VolumeDown")},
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
                                     << "swipeThreshold=" << m_swipeThresholdPercent << "%"
                                     << "pinchThreshold=" << m_pinchThresholdPercent << "%"
                                     << "swipe4VertThreshold=" << m_swipe4VerticalThresholdPercent << "%"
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
    m_swipeThresholdPercent = std::clamp(group.readEntry(QStringLiteral("SwipeThreshold"), 55), 30, 100);
    m_pinchThresholdPercent = std::clamp(group.readEntry(QStringLiteral("PinchThreshold"), 60), 30, 100);
    m_swipe4VerticalThresholdPercent = std::clamp(group.readEntry(QStringLiteral("Swipe4VerticalThreshold"), 50), 30, 100);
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

qreal GestureOverrideFilter::swipeMinDelta() const
{
    return kBaseSwipeDelta * (static_cast<qreal>(m_swipeThresholdPercent) / 100.0);
}

qreal GestureOverrideFilter::swipeMinDeltaFor(int fingers, SwipeAxis axis) const
{
    if (fingers == 4 && axis == SwipeAxis::Vertical) {
        return kBaseSwipeDelta * (static_cast<qreal>(m_swipe4VerticalThresholdPercent) / 100.0);
    }
    return swipeMinDelta();
}

qreal GestureOverrideFilter::swipeStepDelta() const
{
    return std::max<qreal>(22.0, swipeMinDelta() * 0.55);
}

qreal GestureOverrideFilter::systemStepDelta() const
{
    return std::max<qreal>(12.0, swipeMinDeltaFor(4, SwipeAxis::Vertical) * 0.45);
}

qreal GestureOverrideFilter::pinchMinScaleDelta() const
{
    return kBasePinchScaleDelta * (static_cast<qreal>(m_pinchThresholdPercent) / 100.0);
}

void GestureOverrideFilter::resetSwipeState()
{
    m_activeSwipeFingers = 0;
    m_swipeFired = false;
    m_tabBoxSession = false;
    m_systemControlSession = false;
    m_tabBoxStepAccum = 0.0;
    m_systemStepAccum = 0.0;
    m_swipeAxis = SwipeAxis::None;
    m_swipeDelta = QPointF();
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
        qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: Task Switcher shown (%1) for %2")
                                 .arg(forward ? QStringLiteral("Alt+Tab") : QStringLiteral("Alt+Shift+Tab"), label);
    } else {
        tabBox->nextPrev(forward);
        qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: Task Switcher step (%1) for %2")
                                 .arg(forward ? QStringLiteral("Alt+Tab") : QStringLiteral("Alt+Shift+Tab"), label);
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

    if (m_swipeAxis == SwipeAxis::None) {
        return true;
    }

    // Live interactive Task Switcher (Alt+Tab / Alt+Shift+Tab):
    // Keep stepping smoothly as the user slides 3 fingers left/right!
    if (m_tabBoxSession && m_swipeAxis == SwipeAxis::Horizontal) {
        m_tabBoxStepAccum += event->delta.x();
        const qreal step = swipeStepDelta();
        while (std::abs(m_tabBoxStepAccum) >= step) {
            const bool movingRight = m_tabBoxStepAccum > 0;
            const QString id = QStringLiteral("swipe-%1-%2").arg(m_activeSwipeFingers).arg(movingRight ? QStringLiteral("right") : QStringLiteral("left"));
            const auto it = m_rules.constFind(id);
            bool forward = movingRight;
            QString label = movingRight ? QStringLiteral("Three-finger swipe right") : QStringLiteral("Three-finger swipe left");
            if (it != m_rules.constEnd()) {
                forward = (it->actionValue != QLatin1String("PreviousWindow"));
                label = it->label;
            }
            beginOrStepTabBox(forward, label);
            m_tabBoxStepAccum += movingRight ? -step : step;
        }
        return true;
    }

    // Smooth continuous Volume / Brightness stepping while dragging 4 fingers up/down
    if (m_systemControlSession && m_swipeAxis == SwipeAxis::Vertical) {
        m_systemStepAccum += event->delta.y();
        const qreal step = systemStepDelta();
        while (std::abs(m_systemStepAccum) >= step) {
            const bool movingUp = m_systemStepAccum < 0;
            const QString id = QStringLiteral("swipe-%1-%2").arg(m_activeSwipeFingers).arg(movingUp ? QStringLiteral("up") : QStringLiteral("down"));
            const auto it = m_rules.constFind(id);
            if (it != m_rules.constEnd() && it->enabled && it->actionType == QLatin1String("SystemControl")) {
                executeSystemControl(it->actionValue, true);
            }
            m_systemStepAccum += movingUp ? step : -step;
        }
        return true;
    }

    // Trigger immediately on update once threshold is reached (snappy Windows 11 feel)
    if (!m_swipeFired) {
        const qreal travel = (m_swipeAxis == SwipeAxis::Horizontal)
            ? std::abs(m_swipeDelta.x())
            : std::abs(m_swipeDelta.y());
        if (travel >= swipeMinDeltaFor(m_activeSwipeFingers, m_swipeAxis)) {
            const QString id = resolveSwipeGestureId(m_activeSwipeFingers, m_swipeAxis, m_swipeDelta.x(), m_swipeDelta.y());
            if (!id.isEmpty()) {
                if (m_swipeAxis == SwipeAxis::Horizontal && isWindowSwitcherGesture(id) && !isOverviewActive()) {
                    const auto it = m_rules.constFind(id);
                    const bool forward = (it != m_rules.constEnd() && it->actionValue == QLatin1String("NextWindow"));
                    const QString label = (it != m_rules.constEnd()) ? it->label : id;
                    if (beginOrStepTabBox(forward, label)) {
                        qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected").arg(label);
                        m_swipeFired = true;
                        m_tabBoxStepAccum = 0.0;
                        return true;
                    }
                }
                if (m_swipeAxis == SwipeAxis::Vertical && isContinuousSystemGesture(id)) {
                    const auto it = m_rules.constFind(id);
                    if (it != m_rules.constEnd()) {
                        qInfo().noquote() << QStringLiteral("KDE-gesture-plugin: %1 detected").arg(it->label);
                        executeSystemControl(it->actionValue, true);
                        m_swipeFired = true;
                        m_systemControlSession = true;
                        m_systemStepAccum = 0.0;
                        return true;
                    }
                }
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

    if (m_tabBoxSession) {
        // Release fingers => accept highlighted window and close Task Switcher!
        acceptTabBox();
        resetSwipeState();
        return true;
    }

    if (!m_swipeFired && m_swipeAxis != SwipeAxis::None) {
        const qreal travel = (m_swipeAxis == SwipeAxis::Horizontal)
            ? std::abs(m_swipeDelta.x())
            : std::abs(m_swipeDelta.y());
        // Slightly forgiving release threshold for fast flicks
        if (travel >= swipeMinDeltaFor(m_activeSwipeFingers, m_swipeAxis) * 0.7) {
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
