/*
    SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QAction>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardItemModel>
#include <QTest>

#include <memory>

namespace
{
enum Role {
    MenuRole = Qt::UserRole + 1,
    ActionRole,
};

// The first level of a menu bar, with the roles of AppMenuModel.
std::unique_ptr<QStandardItemModel> makeModel(const QList<QAction *> &actions)
{
    auto model = std::make_unique<QStandardItemModel>();
    model->setItemRoleNames({{MenuRole, QByteArrayLiteral("activeMenu")}, {ActionRole, QByteArrayLiteral("activeActions")}});
    for (QAction *action : actions) {
        auto *item = new QStandardItem;
        item->setData(action->text(), MenuRole);
        item->setData(QVariant::fromValue<QObject *>(action), ActionRole);
        model->appendRow(item);
    }
    return model;
}

QQuickItem *button(QQuickItem *bar, int index)
{
    QVariant found;
    QMetaObject::invokeMethod(bar, "buttonAt", Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, index));
    return found.value<QQuickItem *>();
}
}

class MenuBarTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void entriesFollowLayoutDirection();
    void clickGoesThroughWidget();

private:
    void load();

    QAction m_file{QStringLiteral("&File")};
    QAction m_edit{QStringLiteral("&Edit")};
    std::unique_ptr<QStandardItemModel> m_model;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
    QQuickItem *m_bar = nullptr;
};

void MenuBarTest::initTestCase()
{
    // The strings of the menu bar are not translated here anyway.
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("menubartest"));
}

void MenuBarTest::init()
{
    m_model = makeModel({&m_file, &m_edit});
}

void MenuBarTest::cleanup()
{
    m_engine.reset();
    m_window = nullptr;
    m_bar = nullptr;
    QGuiApplication::setLayoutDirection(Qt::LeftToRight);
}

void MenuBarTest::load()
{
    m_engine = std::make_unique<QQmlApplicationEngine>();
    KLocalization::setupLocalizedContext(m_engine.get());
    // menubarscene.qml: the menu bar element with a stand-in for the widget
    m_engine->load(QUrl::fromLocalFile(QStringLiteral(ATB_MENU_BAR_SCENE)));
    QCOMPARE(m_engine->rootObjects().size(), 1);
    m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
    QVERIFY(m_window);
    m_window->setProperty("menuModel", QVariant::fromValue<QObject *>(m_model.get()));
    m_bar = m_window->property("bar").value<QQuickItem *>();
    QVERIFY(m_bar);
    QVERIFY(QTest::qWaitForWindowExposed(m_window));
    QTRY_VERIFY(button(m_bar, 1));
}

void MenuBarTest::entriesFollowLayoutDirection()
{
    load();
    if (QTest::currentTestFailed()) {
        return;
    }
    QTRY_VERIFY(button(m_bar, 0)->mapToScene(QPointF()).x() < button(m_bar, 1)->mapToScene(QPointF()).x());

    // In a right-to-left language the first entry is on the right, like in the stock
    // Global Menu, which is where the controller expects it for the arrow keys.
    QGuiApplication::setLayoutDirection(Qt::RightToLeft);
    QTRY_VERIFY(button(m_bar, 0)->mapToScene(QPointF()).x() > button(m_bar, 1)->mapToScene(QPointF()).x());
    // Only the order changes: the row stays where the element starts, next to the element
    // before it, not at the other end of the room the element may keep for the title.
    auto *row = m_bar->property("buttonGrid").value<QQuickItem *>();
    QVERIFY(row);
    QVERIFY(row->width() < m_bar->width());
    QCOMPARE(row->mapToItem(m_bar, QPointF()).x(), 0.0);
}

void MenuBarTest::clickGoesThroughWidget()
{
    load();
    if (QTest::currentTestFailed()) {
        return;
    }
    // The widget opens the menu, once the menu bar is revealed.
    QQuickItem *edit = button(m_bar, 1);
    const QPointF center = edit->mapToScene(QPointF(edit->width() / 2, edit->height() / 2));
    QTest::mouseClick(m_window, Qt::LeftButton, {}, center.toPoint());
    QCOMPARE(m_window->property("activations").toInt(), 1);
    QCOMPARE(m_window->property("activatedIndex").toInt(), 1);
}

QTEST_MAIN(MenuBarTest)

#include "menubartest.moc"
