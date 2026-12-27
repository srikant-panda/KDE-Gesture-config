/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "commandvalidator.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDebug>
#include <QHash>
#include <QProcess>

namespace
{
constexpr auto kServiceName = "org.kde.gestureplugin.CommandRunner";
constexpr auto kObjectPath = "/CommandRunner";
constexpr auto kConfigGroupName = "Effect-kde-gesture-plugin";

const QHash<QString, QString> kGesturePrefixes = {
    {QStringLiteral("swipe-3-left"), QStringLiteral("Swipe3Left")},
    {QStringLiteral("swipe-3-right"), QStringLiteral("Swipe3Right")},
    {QStringLiteral("swipe-3-up"), QStringLiteral("Swipe3Up")},
    {QStringLiteral("swipe-3-down"), QStringLiteral("Swipe3Down")},
    {QStringLiteral("swipe-4-left"), QStringLiteral("Swipe4Left")},
    {QStringLiteral("swipe-4-right"), QStringLiteral("Swipe4Right")},
    {QStringLiteral("pinch-4-in"), QStringLiteral("Pinch4In")},
    {QStringLiteral("pinch-4-out"), QStringLiteral("Pinch4Out")},
};
} // namespace

class CommandRunnerService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.gestureplugin.CommandRunner")

public:
    explicit CommandRunnerService(QObject *parent = nullptr)
        : QObject(parent)
        , m_config(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
    {
    }

public Q_SLOTS:
    // Accepts ONLY a known gestureId — never an arbitrary command string.
    // Re-reads ~/.config/kwinrc directly and executes only the user-confirmed
    // entry saved for that gesture when AllowCustomCommands=true.
    bool ExecuteGestureCommand(const QString &gestureId)
    {
        const auto it = kGesturePrefixes.constFind(gestureId);
        if (it == kGesturePrefixes.constEnd()) {
            qWarning() << "KDE-gesture-command-runner: Rejected unknown gestureId:" << gestureId;
            return false;
        }

        m_config->reparseConfiguration();
        const KConfigGroup group(m_config, QString::fromLatin1(kConfigGroupName));

        if (!group.readEntry(QStringLiteral("Enabled"), true)) {
            qInfo() << "KDE-gesture-command-runner: Ignored; plugin disabled in kwinrc";
            return false;
        }

        if (!group.readEntry(QStringLiteral("AllowCustomCommands"), false)) {
            qWarning() << "KDE-gesture-command-runner: Refused; AllowCustomCommands is false";
            return false;
        }

        const QString prefix = it.value();
        if (!group.readEntry(prefix + QStringLiteral("Enabled"), true)) {
            qInfo() << "KDE-gesture-command-runner: Ignored; gesture disabled:" << gestureId;
            return false;
        }

        const QString actionType = group.readEntry(prefix + QStringLiteral("ActionType"), QString()).trimmed();
        if (actionType != QLatin1String("Command")) {
            qWarning() << "KDE-gesture-command-runner: Refused; gesture" << gestureId
                       << "is not configured as Command (found:" << actionType << ")";
            return false;
        }

        const QString rawCommand = group.readEntry(prefix + QStringLiteral("ActionValue"), QString());
        const CommandValidator::ValidationResult check = CommandValidator::validate(rawCommand);
        if (!check.valid) {
            qWarning() << "KDE-gesture-command-runner: Rejected command for" << gestureId << "-" << check.error;
            return false;
        }

        const bool started = QProcess::startDetached(check.program, check.arguments);
        if (!started) {
            qWarning() << "KDE-gesture-command-runner: Failed to start:" << check.program;
            return false;
        }

        qInfo() << "KDE-gesture-command-runner: Started validated command for" << gestureId << ":" << check.program;
        return true;
    }

private:
    KSharedConfig::Ptr m_config;
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kde-gesture-command-runner"));

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCritical() << "KDE-gesture-command-runner: Cannot connect to D-Bus session bus";
        return 1;
    }

    CommandRunnerService service;
    if (!bus.registerObject(QString::fromLatin1(kObjectPath), &service, QDBusConnection::ExportAllSlots)) {
        qCritical() << "KDE-gesture-command-runner: Failed to register D-Bus object:" << bus.lastError().message();
        return 1;
    }

    if (!bus.registerService(QString::fromLatin1(kServiceName))) {
        qCritical() << "KDE-gesture-command-runner: Failed to register D-Bus service:" << bus.lastError().message();
        return 1;
    }

    return app.exec();
}

#include "main.moc"
