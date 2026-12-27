/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "commandvalidator.h"

#include <QTest>

class TestCommandValidator : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rejectsEmptyAndWhitespace()
    {
        QVERIFY(!CommandValidator::validate(QString()).valid);
        QVERIFY(!CommandValidator::validate(QStringLiteral("   \t  ")).valid);
    }

    void rejectsOverlongCommand()
    {
        const QString tooLong = QStringLiteral("/usr/bin/true ") + QString(600, QLatin1Char('a'));
        const auto res = CommandValidator::validate(tooLong);
        QVERIFY(!res.valid);
        QVERIFY(res.error.contains(QStringLiteral("length")));
    }

    void rejectsShellMetacharacters_data()
    {
        QTest::addColumn<QString>("cmd");
        QTest::newRow("semicolon") << QStringLiteral("/usr/bin/true; id");
        QTest::newRow("and") << QStringLiteral("/usr/bin/true && id");
        QTest::newRow("or") << QStringLiteral("/usr/bin/true || id");
        QTest::newRow("pipe") << QStringLiteral("/usr/bin/true | cat");
        QTest::newRow("backtick") << QStringLiteral("/usr/bin/echo `id`");
        QTest::newRow("dollar") << QStringLiteral("/usr/bin/echo $(id)");
        QTest::newRow("redirect_out") << QStringLiteral("/usr/bin/echo hi > /tmp/x");
        QTest::newRow("redirect_in") << QStringLiteral("/usr/bin/cat < /etc/passwd");
        QTest::newRow("newline") << QStringLiteral("/usr/bin/true\nid");
        QTest::newRow("carriage_return") << QStringLiteral("/usr/bin/true\rid");
    }

    void rejectsShellMetacharacters()
    {
        QFETCH(QString, cmd);
        QVERIFY(!CommandValidator::validate(cmd).valid);
    }

    void rejectsDirectShellInterpreters_data()
    {
        QTest::addColumn<QString>("cmd");
        QTest::newRow("sh") << QStringLiteral("sh -c id");
        QTest::newRow("bash") << QStringLiteral("bash -c id");
        QTest::newRow("abs_bash") << QStringLiteral("/usr/bin/bash -c id");
    }

    void rejectsDirectShellInterpreters()
    {
        QFETCH(QString, cmd);
        const auto res = CommandValidator::validate(cmd);
        QVERIFY(!res.valid);
        QVERIFY(res.error.contains(QStringLiteral("shell")));
    }

    void rejectsMissingExecutable()
    {
        const auto res = CommandValidator::validate(QStringLiteral("/nonexistent/kde-gesture-missing-bin"));
        QVERIFY(!res.valid);
    }

    void acceptsValidAbsoluteExecutableAndArgs()
    {
        const auto res = CommandValidator::validate(QStringLiteral("/usr/bin/true --version"));
        QVERIFY2(res.valid, qPrintable(res.error));
        QCOMPARE(res.arguments, QStringList{QStringLiteral("--version")});
    }

    void acceptsExecutableResolvedFromPath()
    {
        const auto res = CommandValidator::validate(QStringLiteral("true"));
        QVERIFY2(res.valid, qPrintable(res.error));
        QVERIFY(!res.program.isEmpty());
        QVERIFY(res.arguments.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCommandValidator)
#include "test_command_validator.moc"
