/*
    SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <QQmlApplicationEngine>
#include <QTest>

class BackendTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void syncWaitsUntilMenuClosed();
};

void BackendTest::syncWaitsUntilMenuClosed()
{
    QQmlApplicationEngine engine;
    // The stand-in for the Plasmoid object, before the modules of the system.
    engine.addImportPath(QStringLiteral(ATB_PLASMOID_STUB));
    // backendscene.qml: the backend with stand-ins for the widget and its tasks model
    engine.load(QUrl::fromLocalFile(QStringLiteral(ATB_BACKEND_SCENE)));
    QCOMPARE(engine.rootObjects().size(), 1);
    QObject *scene = engine.rootObjects().constFirst();
    auto *backend = scene->property("backend").value<QObject *>();
    auto *widget = scene->property("widget").value<QObject *>();
    auto *tasks = scene->property("tasks").value<QObject *>();
    QVERIFY(backend && widget && tasks);
    auto *model = backend->property("model").value<QObject *>();
    auto *activeWindow = tasks->property("activeWindow").value<QObject *>();
    QVERIFY(model && activeWindow);
    const auto service = [model] {
        return model->property("serviceName").toString();
    };

    // The backend follows the active window.
    QMetaObject::invokeMethod(tasks, "activeWindowUpdated");
    QCOMPARE(service(), QStringLiteral("org.example.first"));

    // While a menu is open, it stays when another window becomes active.
    widget->setProperty("appMenuOpen", true);
    activeWindow->setProperty("appMenuServiceName", QStringLiteral("org.example.second"));
    QMetaObject::invokeMethod(tasks, "activeWindowUpdated");
    QCOMPARE(service(), QStringLiteral("org.example.first"));
    QVERIFY(backend->property("syncPending").toBool());

    // A menu closes before it triggers the chosen entry, which must still reach the first
    // application: its menu goes away only afterwards.
    widget->setProperty("appMenuOpen", false);
    QCOMPARE(service(), QStringLiteral("org.example.first"));
    QTRY_COMPARE(service(), QStringLiteral("org.example.second"));
    QVERIFY(!backend->property("syncPending").toBool());
}

QTEST_MAIN(BackendTest)

#include "backendtest.moc"
