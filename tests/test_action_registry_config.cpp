/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTest>
#include <QUrl>
#include <QVariantMap>

class TestActionRegistryConfig : public QObject
{
    Q_OBJECT

private:
    static QString sourcePath(const QString &relative)
    {
        return QStringLiteral(SOURCE_DIR) + QLatin1Char('/') + relative;
    }

    std::unique_ptr<QObject> createRegistry(QQmlEngine &engine)
    {
        const QUrl url = QUrl::fromLocalFile(sourcePath(QStringLiteral("effect/contents/ui/ActionRegistry.qml")));
        QQmlComponent component(&engine, url);
        if (!component.isReady()) {
            qWarning() << component.errorString();
            return nullptr;
        }
        return std::unique_ptr<QObject>(component.create());
    }

private Q_SLOTS:
    void kcfgSchemaContainsAllExpectedEntries()
    {
        QFile file(sourcePath(QStringLiteral("effect/contents/config/main.xml")));
        QVERIFY(file.open(QIODevice::ReadOnly));

        QString xml = QString::fromUtf8(file.readAll());
        QVERIFY(xml.contains(QStringLiteral("name=\"SchemaVersion\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"Enabled\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"SwipeThreshold\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"PinchThreshold\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"Swipe4VerticalThreshold\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"DebounceMs\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"AllowCustomCommands\"")));
        QVERIFY(xml.contains(QStringLiteral("name=\"CustomMappings\"")));

        const QStringList prefixes = {
            QStringLiteral("Swipe3Left"),
            QStringLiteral("Swipe3Right"),
            QStringLiteral("Swipe3Up"),
            QStringLiteral("Swipe3Down"),
            QStringLiteral("Swipe4Left"),
            QStringLiteral("Swipe4Right"),
            QStringLiteral("Swipe4Up"),
            QStringLiteral("Swipe4Down"),
            QStringLiteral("Pinch4In"),
            QStringLiteral("Pinch4Out"),
        };

        for (const QString &prefix : prefixes) {
            QVERIFY2(xml.contains(QStringLiteral("name=\"%1Enabled\"").arg(prefix)), qPrintable(prefix));
            QVERIFY2(xml.contains(QStringLiteral("name=\"%1ActionType\"").arg(prefix)), qPrintable(prefix));
            QVERIFY2(xml.contains(QStringLiteral("name=\"%1ActionValue\"").arg(prefix)), qPrintable(prefix));
        }
    }

    void missingConfigFallsBackToDefaults()
    {
        QQmlEngine engine;
        auto registry = createRegistry(engine);
        QVERIFY(registry != nullptr);

        QCOMPARE(registry->property("pluginEnabled").toBool(), true);
        QCOMPARE(registry->property("allowCustomCommands").toBool(), false);
        QCOMPARE(registry->property("mappingCount").toInt(), 10);
        QCOMPARE(registry->property("enabledCount").toInt(), 10);
        QCOMPARE(registry->property("swipeThreshold").toDouble(), 0.55);
        QCOMPARE(registry->property("pinchThreshold").toDouble(), 0.60);
        QCOMPARE(registry->property("swipe4VerticalThreshold").toDouble(), 0.50);
        QCOMPARE(registry->property("debounceMs").toInt(), 150);

        QVariant action;
        QMetaObject::invokeMethod(registry.get(), "getAction", Q_RETURN_ARG(QVariant, action), Q_ARG(QVariant, QStringLiteral("swipe-3-up")));
        const QVariantMap map = action.toMap();
        QCOMPARE(map.value(QStringLiteral("actionType")).toString(), QStringLiteral("KWinEffect"));
        QCOMPARE(map.value(QStringLiteral("actionValue")).toString(), QStringLiteral("Overview"));
        QCOMPARE(map.value(QStringLiteral("enabled")).toBool(), true);
    }

    void validatesTypesAndClampsThresholds()
    {
        QQmlEngine engine;
        auto registry = createRegistry(engine);
        QVERIFY(registry != nullptr);

        QVariantMap cfg;
        cfg.insert(QStringLiteral("SchemaVersion"), 2);
        cfg.insert(QStringLiteral("Enabled"), true);
        cfg.insert(QStringLiteral("AllowCustomCommands"), true);
        cfg.insert(QStringLiteral("SwipeThreshold"), 5);      // clamped to 30%
        cfg.insert(QStringLiteral("PinchThreshold"), 200);   // clamped to 100%
        cfg.insert(QStringLiteral("Swipe4VerticalThreshold"), 5); // clamped to 30%
        cfg.insert(QStringLiteral("DebounceMs"), 10);        // clamped to 50
        cfg.insert(QStringLiteral("Pinch4InEnabled"), false);
        cfg.insert(QStringLiteral("Swipe3UpActionType"), QStringLiteral("InvalidType"));
        cfg.insert(QStringLiteral("Swipe4LeftActionType"), QStringLiteral("Shortcut"));
        cfg.insert(QStringLiteral("Swipe4LeftActionValue"), QStringLiteral("Grid View"));
        cfg.insert(QStringLiteral("CustomMappings"), QStringLiteral("{malformed-json"));

        registry->setProperty("config", cfg);
        QMetaObject::invokeMethod(registry.get(), "reloadFromConfig");

        QCOMPARE(registry->property("enabledCount").toInt(), 9);
        QCOMPARE(registry->property("allowCustomCommands").toBool(), true);
        QCOMPARE(registry->property("swipeThreshold").toDouble(), 0.30);
        QCOMPARE(registry->property("pinchThreshold").toDouble(), 1.00);
        QCOMPARE(registry->property("swipe4VerticalThreshold").toDouble(), 0.30);
        QCOMPARE(registry->property("debounceMs").toInt(), 50);

        // Invalid actionType falls back to default KWinEffect / Overview
        QVariant upAction;
        QMetaObject::invokeMethod(registry.get(), "getAction", Q_RETURN_ARG(QVariant, upAction), Q_ARG(QVariant, QStringLiteral("swipe-3-up")));
        QCOMPARE(upAction.toMap().value(QStringLiteral("actionType")).toString(), QStringLiteral("KWinEffect"));
        QCOMPARE(upAction.toMap().value(QStringLiteral("actionValue")).toString(), QStringLiteral("Overview"));

        // Valid Shortcut override preserved
        QVariant left4Action;
        QMetaObject::invokeMethod(registry.get(), "getAction", Q_RETURN_ARG(QVariant, left4Action), Q_ARG(QVariant, QStringLiteral("swipe-4-left")));
        QCOMPARE(left4Action.toMap().value(QStringLiteral("actionType")).toString(), QStringLiteral("Shortcut"));
        QCOMPARE(left4Action.toMap().value(QStringLiteral("actionValue")).toString(), QStringLiteral("Grid View"));
    }

    void globalDisableReturnsNullAction()
    {
        QQmlEngine engine;
        auto registry = createRegistry(engine);
        QVERIFY(registry != nullptr);

        QVariantMap cfg;
        cfg.insert(QStringLiteral("Enabled"), false);
        registry->setProperty("config", cfg);
        QMetaObject::invokeMethod(registry.get(), "reloadFromConfig");

        QCOMPARE(registry->property("pluginEnabled").toBool(), false);
        QVariant action;
        QMetaObject::invokeMethod(registry.get(), "getAction", Q_RETURN_ARG(QVariant, action), Q_ARG(QVariant, QStringLiteral("swipe-3-right")));
        QVERIFY(!action.isValid() || action.isNull());
    }

    void appliesValidCustomMappingsJson()
    {
        QQmlEngine engine;
        auto registry = createRegistry(engine);
        QVERIFY(registry != nullptr);

        QVariantMap cfg;
        cfg.insert(QStringLiteral("CustomMappings"),
                   QStringLiteral("[{\"gestureId\":\"pinch-4-out\",\"enabled\":true,\"actionType\":\"Command\",\"actionValue\":\"/usr/bin/true\"}]"));
        registry->setProperty("config", cfg);
        QMetaObject::invokeMethod(registry.get(), "reloadFromConfig");

        QVariant action;
        QMetaObject::invokeMethod(registry.get(), "getAction", Q_RETURN_ARG(QVariant, action), Q_ARG(QVariant, QStringLiteral("pinch-4-out")));
        QCOMPARE(action.toMap().value(QStringLiteral("actionType")).toString(), QStringLiteral("Command"));
        QCOMPARE(action.toMap().value(QStringLiteral("actionValue")).toString(), QStringLiteral("/usr/bin/true"));
    }
};

QTEST_GUILESS_MAIN(TestActionRegistryConfig)
#include "test_action_registry_config.moc"
