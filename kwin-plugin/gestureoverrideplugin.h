/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <KConfigWatcher>
#include <KSharedConfig>

#include <input.h>
#include <plugin.h>

#include <QElapsedTimer>
#include <QHash>
#include <QPointF>
#include <QString>

#include <memory>

class QObject;

namespace KWin
{

struct GestureRule
{
    QString gestureId;
    QString configPrefix;
    QString label;
    bool enabled = true;
    QString actionType;
    QString actionValue;
};

class GestureOverrideFilter : public InputEventFilter
{
public:
    explicit GestureOverrideFilter();
    ~GestureOverrideFilter() override;

    bool swipeGestureBegin(PointerSwipeGestureBeginEvent *event) override;
    bool swipeGestureUpdate(PointerSwipeGestureUpdateEvent *event) override;
    bool swipeGestureEnd(PointerSwipeGestureEndEvent *event) override;
    bool swipeGestureCancelled(PointerSwipeGestureCancelEvent *event) override;

    bool pinchGestureBegin(PointerPinchGestureBeginEvent *event) override;
    bool pinchGestureUpdate(PointerPinchGestureUpdateEvent *event) override;
    bool pinchGestureEnd(PointerPinchGestureEndEvent *event) override;
    bool pinchGestureCancelled(PointerPinchGestureCancelEvent *event) override;

    void reloadConfig();

private:
    enum class SwipeAxis {
        None,
        Horizontal,
        Vertical,
    };

    bool hasEnabledSwipeForFingers(int fingers) const;
    bool hasEnabledPinchForFingers(int fingers) const;
    bool isWindowSwitcherGesture(const QString &gestureId) const;
    bool isContinuousSystemGesture(const QString &gestureId) const;
    QString resolveSwipeGestureId(int fingers, SwipeAxis axis, qreal dx, qreal dy) const;
    QString resolvePinchGestureId(int fingers, qreal scale) const;
    qreal swipeMinDelta() const;
    qreal swipeMinDeltaFor(int fingers, SwipeAxis axis) const;
    qreal swipeStepDelta() const;
    qreal systemStepDelta() const;
    qreal pinchMinScaleDelta() const;
    void resetSwipeState();
    void resetPinchState();

    // Live interactive Task Switcher (Alt+Tab / Alt+Shift+Tab) helpers
    QObject *tabBoxObject() const;
    bool beginOrStepTabBox(bool forward, const QString &label);
    void acceptTabBox();
    void closeTabBox();

    void dispatchGesture(const QString &gestureId);
    void executeRule(const GestureRule &rule);
    bool executeSystemControl(const QString &value, bool fineStep) const;
    bool isOverviewActive() const;
    bool isShowingDesktop() const;
    void invokeComponentShortcut(const QString &component, const QString &shortcutName) const;
    void invokeKWinShortcut(const QString &shortcutName) const;
    void toggleKWinEffect(const QString &effectId) const;
    void invokeCustomCommand(const QString &gestureId) const;

    KSharedConfig::Ptr m_config;
    KConfigWatcher::Ptr m_watcher;

    bool m_pluginEnabled = true;
    bool m_allowCustomCommands = false;
    int m_swipeThresholdPercent = 55;
    int m_pinchThresholdPercent = 60;
    int m_swipe4VerticalThresholdPercent = 50;
    int m_debounceMs = 150;
    QHash<QString, GestureRule> m_rules;

    // Active swipe tracking
    int m_activeSwipeFingers = 0;
    bool m_swipeFired = false;
    bool m_tabBoxSession = false;
    bool m_systemControlSession = false;
    qreal m_tabBoxStepAccum = 0.0;
    qreal m_systemStepAccum = 0.0;
    SwipeAxis m_swipeAxis = SwipeAxis::None;
    QPointF m_swipeDelta;

    // Active pinch tracking
    int m_activePinchFingers = 0;
    bool m_pinchFired = false;
    qreal m_pinchScale = 1.0;

    // Debounce tracking
    QElapsedTimer m_clock;
    QHash<QString, qint64> m_lastFiredMs;
};

class GestureOverridePlugin : public Plugin
{
    Q_OBJECT

public:
    explicit GestureOverridePlugin();
    ~GestureOverridePlugin() override;

private:
    std::unique_ptr<GestureOverrideFilter> m_filter;
};

class GestureOverridePluginFactory : public PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)

public:
    std::unique_ptr<Plugin> create() const override;
};

} // namespace KWin
