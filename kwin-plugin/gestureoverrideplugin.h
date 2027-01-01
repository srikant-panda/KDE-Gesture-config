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

class EffectTogglableState;
class LogicalOutput;
class VirtualDesktop;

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

    bool pointerAxis(PointerAxisEvent *event) override;

    bool swipeGestureBegin(PointerSwipeGestureBeginEvent *event) override;
    bool swipeGestureUpdate(PointerSwipeGestureUpdateEvent *event) override;
    bool swipeGestureEnd(PointerSwipeGestureEndEvent *event) override;
    bool swipeGestureCancelled(PointerSwipeGestureCancelEvent *event) override;

    bool pinchGestureBegin(PointerPinchGestureBeginEvent *event) override;
    bool pinchGestureUpdate(PointerPinchGestureUpdateEvent *event) override;
    bool pinchGestureEnd(PointerPinchGestureEndEvent *event) override;
    bool pinchGestureCancelled(PointerPinchGestureCancelEvent *event) override;

    void reloadConfig();
    void setCachedBrightness(int value);
    void setCachedBrightnessMax(int maxValue);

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
    bool isRealtimeOverviewGesture(const QString &gestureId, bool inOverview) const;
    bool isRealtimeDesktopGesture(const QString &gestureId, bool inOverview) const;
    EffectTogglableState *findOverviewState() const;
    qreal overviewDragDistance() const;
    qreal desktopDragDistance() const;
    bool desktopLeftIsNext(const QString &gestureId, bool inOverview) const;
    void updateOverviewSession(qreal deltaY);
    void finishOverviewSession(bool cancelled);
    void updateDesktopSession(qreal deltaX);
    void finishDesktopSession(bool cancelled);
    QString resolveSwipeGestureId(int fingers, SwipeAxis axis, qreal dx, qreal dy) const;
    QString resolvePinchGestureId(int fingers, qreal scale) const;
    static QString debounceGroupFor(const QString &gestureId);
    qreal swipeMinDelta() const;
    qreal taskSwitcherMinDelta() const;
    qreal swipeStepDelta() const;
    qreal systemPercentPerPixel() const;
    qreal pinchMinScaleDelta() const;
    void resetSwipeState();
    void resetPinchState();

    // Live interactive Task Switcher (Alt+Tab / Alt+Shift+Tab + 2D grid) helpers
    QObject *tabBoxObject() const;
    int detectTabBoxColumns(int count, QString &source) const;
    int estimateTabBoxColumns(int count) const;
    bool beginOrStepTabBox(bool forward, const QString &label);
    void stepTabBox2D(int dCol, int dRow, const QString &label);
    void acceptTabBox();
    void closeTabBox();

    // Fast continuous Volume / Brightness helpers
    void refreshBrightnessStateAsync();
    void refreshVolumeStateAsync();
    void applyContinuousSystemControl(qreal deltaY, bool flushPending);
    void applyBrightnessPercentDelta(bool flushPending);
    void applyVolumePercentDelta(bool flushPending);
    void flushPendingBrightness();
    void flushPendingVolume();
    void showVolumeOsd(int percent) const;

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
    int m_swipeThresholdPercent = 65;
    int m_taskSwitcherThresholdPercent = 65;
    int m_pinchThresholdPercent = 60;
    int m_debounceMs = 150;
    QString m_tabBoxLayoutName = QStringLiteral("thumbnail_grid");
    QHash<QString, GestureRule> m_rules;

    // Active swipe tracking
    int m_activeSwipeFingers = 0;
    bool m_swipeFired = false;
    bool m_tabBoxSession = false;
    bool m_systemControlSession = false;
    bool m_overviewSession = false;
    bool m_overviewOpening = true;
    qreal m_overviewFactor = 0.0;
    EffectTogglableState *m_overviewState = nullptr;
    bool m_desktopSession = false;
    bool m_desktopLeftNext = true;
    qreal m_desktopOffset = 0.0;
    VirtualDesktop *m_desktopStart = nullptr;
    LogicalOutput *m_desktopOutput = nullptr;
    qreal m_tabBoxStepAccumX = 0.0;
    qreal m_tabBoxStepAccumY = 0.0;
    qreal m_systemPercentAccum = 0.0;
    QString m_lastSystemGestureId;
    SwipeAxis m_swipeAxis = SwipeAxis::None;
    QPointF m_swipeDelta;
    QPointF m_lastSwipeDelta;

    // 2-finger scroll grace guard to prevent staggered 3/4-finger landings
    // from accidentally scrolling the window underneath first.
    bool m_fingerScrollActive = false;
    bool m_fingerScrollPassed = false;
    qint64 m_fingerScrollStartMs = 0;
    qreal m_fingerScrollAccum = 0.0;

    // Cached PowerDevil brightness state (updated asynchronously + via D-Bus signals)
    bool m_hasBrightnessValue = false;
    bool m_hasBrightnessMax = false;
    bool m_brightnessFetchInFlight = false;
    bool m_brightnessDirty = false;
    int m_cachedBrightness = 0;
    int m_cachedBrightnessMin = 0;
    int m_cachedBrightnessMax = 0;
    int m_lastSentBrightness = -1;
    qint64 m_lastBrightnessSendMs = 0;

    // Cached silent volume state (wpctl / pactl + Plasma osdService; no feedback sound)
    enum class VolumeBackend {
        None,
        Wpctl,
        Pactl,
    };
    VolumeBackend m_volumeBackend = VolumeBackend::None;
    QString m_volumeToolPath;
    bool m_hasVolumeValue = false;
    bool m_volumeFetchInFlight = false;
    bool m_volumeSetInFlight = false;
    bool m_volumeDirty = false;
    int m_cachedVolumePercent = 0;
    int m_lastSentVolumePercent = -1;
    qint64 m_lastVolumeSendMs = 0;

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

private Q_SLOTS:
    void onBrightnessChanged(int value);
    void onBrightnessMaxChanged(int maxValue);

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
