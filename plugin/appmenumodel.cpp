/*
    SPDX-FileCopyrightText: 2016 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2016 Chinmoy Ranjan Pradhan <chinmoyrp65@gmail.com>
    SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "appmenumodel.h"
#include "appmenudebug.h"

#include <dbusmenuimporter.h>

#include <KLocalizedString>

#include <QAction>
#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QWidgetAction>

#include <algorithm>

using AtbDBusMenu::DBusMenuImporter;

namespace
{
constexpr auto SearchObjectName = "appmenu-search";
constexpr auto DBusMenuIdProperty = "_dbusmenu_id";
// Submenus loaded ahead, see onMenuUpdated(): when that was, in ms of monotonicMs(), whether
// the load ended empty, and whether it was repeated for that already.
constexpr auto LoadedAheadProperty = "_atb_loaded_ahead";
constexpr auto LoadAgainProperty = "_atb_load_again";
constexpr auto LoadedAgainProperty = "_atb_loaded_again";
// The search strings are the ones of the stock Global Menu applet, so its
// translations, which are installed with plasma-workspace, apply here too.
constexpr auto StockAppletDomain = "plasma_applet_org.kde.plasma.appmenu";
// How often a menu that did not load is asked for again, in ms: the top level menu of an
// unchanged address, and a submenu loaded ahead.
constexpr qint64 MissingMenuRetryInterval = 2000;
// Deeper menus are left out of the search and of rowForAction(); a guard against cycles.
constexpr int MaxMenuDepth = 16;

// Whether @p menu or one of its submenus shows @p action.
bool menuShows(const QMenu *menu, const QAction *action, int depth = 0)
{
    if (!menu || depth > MaxMenuDepth) {
        return false;
    }
    const auto actions = menu->actions();
    return std::any_of(actions.cbegin(), actions.cend(), [action, depth](QAction *entry) {
        return entry == action || menuShows(entry->menu(), action, depth + 1);
    });
}

// The entries of @p menu that the search may offer: the shown ones, down through the shown
// and enabled submenus. Unlike findChildren(), this leaves out the actions the importer no
// longer uses, section titles, and the entries of hidden or disabled submenus.
void collectSearchable(const QMenu *menu, QList<QAction *> &entries, int depth = 0)
{
    if (!menu || depth > MaxMenuDepth) {
        return;
    }
    const auto actions = menu->actions();
    for (QAction *action : actions) {
        if (action->isSeparator() || !action->isVisible() || qobject_cast<QWidgetAction *>(action)) {
            continue;
        }
        if (QMenu *submenu = action->menu()) {
            if (action->isEnabled()) {
                collectSearchable(submenu, entries, depth + 1);
            }
            continue;
        }
        entries.append(action);
    }
}

// A monotonic clock in ms.
qint64 monotonicMs()
{
    QElapsedTimer clock;
    clock.start();
    return clock.msecsSinceReference();
}

// Whether the top level submenu @p submenu is to be loaded ahead now.
bool loadAheadDue(const QMenu *submenu)
{
    const QVariant loadedAt = submenu->property(LoadedAheadProperty);
    if (!loadedAt.isValid()) {
        return true;
    }
    if (!submenu->property(LoadAgainProperty).toBool()) {
        return false;
    }
    // A load that ended empty is repeated with the next update right away once, then at
    // most every interval: an application may answer the load with such an update.
    return !submenu->property(LoadedAgainProperty).toBool() || monotonicMs() - loadedAt.toLongLong() >= MissingMenuRetryInterval;
}
}

AtbAppMenuModel::AtbAppMenuModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_serviceWatcher(new QDBusServiceWatcher(this))
{
    m_serviceWatcher->setConnection(QDBusConnection::sessionBus());
    m_serviceWatcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this, &AtbAppMenuModel::onServiceUnregistered);
}

AtbAppMenuModel::~AtbAppMenuModel()
{
    destroySearch();
    destroyImporter();
}

int AtbAppMenuModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

int AtbAppMenuModel::count() const
{
    return rowCount();
}

QVariant AtbAppMenuModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    QAction *action = m_rows.at(index.row());
    if (!action) {
        return {};
    }

    switch (role) {
    case MenuRole:
        return action->text();
    case ActionRole:
        return QVariant::fromValue(action);
    }
    return {};
}

QHash<int, QByteArray> AtbAppMenuModel::roleNames() const
{
    return {
        {MenuRole, QByteArrayLiteral("activeMenu")},
        {ActionRole, QByteArrayLiteral("activeActions")},
    };
}

QString AtbAppMenuModel::serviceName() const
{
    return m_serviceName;
}

QString AtbAppMenuModel::menuObjectPath() const
{
    return m_menuObjectPath;
}

bool AtbAppMenuModel::menuAvailable() const
{
    return m_menuAvailable;
}

void AtbAppMenuModel::setMenuAvailable(bool available)
{
    if (m_menuAvailable != available) {
        m_menuAvailable = available;
        Q_EMIT menuAvailableChanged();
    }
}

bool AtbAppMenuModel::searchEnabled() const
{
    return m_searchEnabled;
}

void AtbAppMenuModel::setSearchEnabled(bool enabled)
{
    if (m_searchEnabled == enabled) {
        return;
    }
    m_searchEnabled = enabled;
    if (enabled) {
        createSearch();
    } else {
        destroySearch();
    }
    scheduleReset();
    Q_EMIT searchEnabledChanged();
}

QAction *AtbAppMenuModel::actionAt(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return nullptr;
    }
    return m_rows.at(row);
}

int AtbAppMenuModel::rowForAction(QAction *action) const
{
    if (!action) {
        return -1;
    }
    // Through the menus as they are shown, not the QObject tree: while an entry is open,
    // its actions are in the proxy menu of the controller, and a submenu the application
    // rebuilt may still be the parent of actions that moved to the new one.
    for (int row = 0; row < m_rows.size(); ++row) {
        QAction *entry = m_rows.at(row);
        if (entry && (entry == action || menuShows(entry->menu(), action))) {
            return row;
        }
    }
    return -1;
}

bool AtbAppMenuModel::isApplicationMenu(const QMenu *menu) const
{
    // Only the menus of the application have an id, not the one of the search entry.
    return m_importer && menu && menu->menuAction()->property(DBusMenuIdProperty).isValid();
}

void AtbAppMenuModel::refreshMenu(QMenu *menu)
{
    if (isApplicationMenu(menu)) {
        m_importer->updateMenu(menu);
    }
}

void AtbAppMenuModel::menuClosed(QMenu *menu)
{
    if (!isApplicationMenu(menu)) {
        return;
    }
    // The importer connects to the menus it adds entries to, which a proxy menu is while it
    // shows one of its menus. Without this, the application could get the event twice.
    // This relies on the importer connecting only there, and on the controller connecting
    // first: when it calls this from aboutToHide, the slot of the importer is not called
    // any more once it is disconnected. controllerSendsClosedEvents checks both ways.
    disconnect(menu, &QMenu::aboutToHide, m_importer.get(), nullptr);
    m_importer->menuClosed(menu);
}

void AtbAppMenuModel::setMenu(const QString &serviceName, const QString &menuObjectPath)
{
    // The widget calls this whenever anything about the active window changes, e.g. its
    // title, so an unchanged address must not cause any D-Bus traffic. Unless the menu is
    // missing: the application may have answered before its menu was ready. Not while the
    // first answer is still on its way, the window changes several times when it becomes
    // active.
    if (m_serviceName == serviceName && m_menuObjectPath == menuObjectPath) {
        if (m_importer && m_menuAnswered && !m_menuAvailable
            && (!m_missingMenuRetry.isValid() || m_missingMenuRetry.hasExpired(MissingMenuRetryInterval))) {
            qCDebug(ATB_APPMENU) << "Asking again for the missing menu of" << serviceName << menuObjectPath;
            m_missingMenuRetry.start();
            QMetaObject::invokeMethod(
                m_importer.get(),
                [importer = m_importer.get()] {
                    importer->updateMenu();
                },
                Qt::QueuedConnection);
        }
        return;
    }

    qCDebug(ATB_APPMENU) << "Menu address changed to" << serviceName << menuObjectPath;
    m_missingMenuRetry.invalidate();
    destroyImporter();
    m_serviceName = serviceName;
    m_menuObjectPath = menuObjectPath;

    if (serviceName.isEmpty() || menuObjectPath.isEmpty()) {
        m_serviceWatcher->setWatchedServices({});
    } else {
        m_serviceWatcher->setWatchedServices({serviceName});
        m_importer = std::make_unique<DBusMenuImporter>(serviceName, menuObjectPath);
        connect(m_importer.get(), &DBusMenuImporter::menuUpdated, this, &AtbAppMenuModel::onMenuUpdated);
        connect(m_importer.get(), &DBusMenuImporter::actionActivationRequested, this, &AtbAppMenuModel::onActionActivationRequested);
        // Ask the application to prepare the root menu (AboutToShow), like QMenuBar would.
        QMetaObject::invokeMethod(
            m_importer.get(),
            [importer = m_importer.get()] {
                importer->updateMenu();
            },
            Qt::QueuedConnection);
    }

    Q_EMIT menuChanged();
    scheduleReset();
}

void AtbAppMenuModel::destroyImporter()
{
    if (!m_importer && !m_menu && m_rows.isEmpty()) {
        return;
    }
    Q_EMIT menuAboutToBeDestroyed();
    removeSearchResults();
    if (m_searchField) {
        m_searchField->clear();
    }
    m_menu = nullptr;
    m_importer.reset();
    m_menuAnswered = false;
    setMenuAvailable(false);
    scheduleReset();
}

void AtbAppMenuModel::onServiceUnregistered(const QString &serviceName)
{
    if (serviceName != m_serviceName) {
        return;
    }
    qCDebug(ATB_APPMENU) << "Menu service" << serviceName << "is gone";
    // The application is gone: drop its menu instead of keeping stale actions around.
    // Forget the address as well, so a later setMenu() with it creates a new importer.
    destroyImporter();
    m_serviceName.clear();
    m_menuObjectPath.clear();
    m_serviceWatcher->setWatchedServices({});
    Q_EMIT menuChanged();
}

void AtbAppMenuModel::onMenuUpdated(QMenu *menu)
{
    if (!m_importer || menu != m_importer->menu()) {
        // Updates of submenus do not change the top level entries. A submenu that is still
        // empty once loaded ahead, e.g. after a failed call, is loaded again with a later
        // update of the top level entries.
        if (m_importer && menu && menu->property(LoadedAheadProperty).isValid() && menu->isEmpty()) {
            menu->setProperty(LoadAgainProperty, true);
        }
        return;
    }

    m_menuAnswered = true;
    m_menu = menu;
    const auto actions = m_menu->actions();
    if (actions.isEmpty()) {
        // Some applications pretend to have a menu but do not export any entries.
        setMenuAvailable(false);
        scheduleReset();
        return;
    }

    for (QAction *action : actions) {
        connect(action, &QAction::changed, this, &AtbAppMenuModel::onActionChanged, Qt::UniqueConnection);
        connect(action, &QObject::destroyed, this, &AtbAppMenuModel::scheduleReset, Qt::UniqueConnection);
        // Load the first level of submenus ahead, which are the ones we pop up: a click
        // opens a menu that has its entries already. Once per submenu, not on every update
        // of the top level entries: the application tells about later changes itself, and
        // opening a menu asks it again. Loading tells the application that the menu is
        // about to be shown, without it ever being closed. Only the submenus of the importer,
        // children of the top level menu: not the proxy menu of the controller, which takes
        // their place while an entry is open, and was asked for when it opened.
        QMenu *submenu = action->menu();
        if (submenu && submenu->parent() == m_menu.data() && loadAheadDue(submenu)) {
            if (submenu->property(LoadAgainProperty).toBool()) {
                submenu->setProperty(LoadedAgainProperty, true);
            }
            submenu->setProperty(LoadAgainProperty, false);
            submenu->setProperty(LoadedAheadProperty, monotonicMs());
            m_importer->updateMenu(submenu);
        }
    }

    setMenuAvailable(true);
    scheduleReset();
}

void AtbAppMenuModel::onActionChanged()
{
    auto *action = qobject_cast<QAction *>(sender());
    const int row = int(m_rows.indexOf(action));
    if (row >= 0) {
        Q_EMIT dataChanged(index(row), index(row));
    }
}

void AtbAppMenuModel::onActionActivationRequested(QAction *action)
{
    const int row = rowForAction(action);
    if (row >= 0) {
        Q_EMIT requestActivateIndex(row);
    }
}

void AtbAppMenuModel::scheduleReset()
{
    if (m_resetPending) {
        return;
    }
    m_resetPending = true;
    QMetaObject::invokeMethod(this, &AtbAppMenuModel::resetModel, Qt::QueuedConnection);
}

void AtbAppMenuModel::resetModel()
{
    m_resetPending = false;

    beginResetModel();
    m_rows.clear();
    if (m_menuAvailable && m_menu) {
        const auto actions = m_menu->actions();
        for (QAction *action : actions) {
            m_rows.append(action);
        }
        if (m_searchAction) {
            m_rows.append(m_searchAction.data());
        }
    }
    endResetModel();
    qCDebug(ATB_APPMENU) << "Model reset with" << m_rows.size() << "entries";

    if (m_searchField) {
        updateSearchResults();
    }

    if (m_lastCount != m_rows.size()) {
        m_lastCount = int(m_rows.size());
        Q_EMIT countChanged();
    }
}

// Search entry, only offered on Wayland (like the Global Menu applet, see the QML side).

void AtbAppMenuModel::createSearch()
{
    if (m_searchAction) {
        return;
    }

    m_searchMenu = std::make_unique<QMenu>();

    auto *searchWidgetAction = new QWidgetAction(m_searchMenu.get());
    auto *searchField = new QLineEdit;
    searchField->setClearButtonEnabled(true);
    searchField->setPlaceholderText(i18nd(StockAppletDomain, "Search…"));
    searchField->setMinimumWidth(200);
    searchField->setContentsMargins(4, 4, 4, 4);
    connect(searchField, &QLineEdit::textChanged, this, &AtbAppMenuModel::updateSearchResults);
    // Return, see eventFilter()
    searchField->installEventFilter(this);
    searchWidgetAction->setDefaultWidget(searchField);
    m_searchField = searchField;

    m_searchMenu->addAction(searchWidgetAction);
    m_searchMenu->addSeparator();

    m_searchAction = new QAction(this);
    m_searchAction->setText(i18nd(StockAppletDomain, "Search"));
    m_searchAction->setObjectName(QString::fromLatin1(SearchObjectName));
    m_searchAction->setMenu(m_searchMenu.get());
}

void AtbAppMenuModel::destroySearch()
{
    removeSearchResults();
    // The field sends events while it is destroyed, when it is not a QLineEdit any more.
    if (m_searchField) {
        m_searchField->removeEventFilter(this);
    }
    delete m_searchAction.data();
    m_searchMenu.reset();
}

bool AtbAppMenuModel::eventFilter(QObject *watched, QEvent *event)
{
    // The type first: comparing with the QPointer casts to QLineEdit.
    if (event->type() != QEvent::KeyPress || watched != m_searchField) {
        return QAbstractListModel::eventFilter(watched, event);
    }
    const int key = static_cast<QKeyEvent *>(event)->key();
    QMenu *menu = searchResultsMenu();
    if ((key != Qt::Key_Return && key != Qt::Key_Enter) || !menu) {
        return false;
    }
    // The field does not take Return, so the menu gets it and triggers its active entry:
    // the result under the pointer, else the first result. Without results the active
    // entry is the field itself, and the menu would just close.
    const auto isResult = [this](QAction *action) {
        return action && std::any_of(m_searchResults.cbegin(), m_searchResults.cend(), [action](const QPointer<QAction> &result) {
                   return result == action;
               });
    };
    if (isResult(menu->activeAction())) {
        return false;
    }
    for (const auto &result : std::as_const(m_searchResults)) {
        if (result && result->isEnabled()) {
            menu->setActiveAction(result);
            return false;
        }
    }
    return true;
}

QMenu *AtbAppMenuModel::searchResultsMenu() const
{
    // While the search entry is open, its entries are in the menu that shows it.
    return m_searchAction ? m_searchAction->menu() : nullptr;
}

void AtbAppMenuModel::removeSearchResults()
{
    if (QMenu *menu = searchResultsMenu()) {
        for (const auto &result : std::as_const(m_searchResults)) {
            if (result) {
                menu->removeAction(result);
            }
        }
    }
    m_searchResults.clear();
}

void AtbAppMenuModel::updateSearchResults()
{
    removeSearchResults();
    QMenu *resultsMenu = searchResultsMenu();
    if (!resultsMenu || !m_searchField || !m_menu || !m_menuAvailable) {
        return;
    }
    const QString filter = m_searchField->text();
    if (filter.isEmpty()) {
        return;
    }
    QList<QAction *> entries;
    collectSearchable(m_menu, entries);
    for (QAction *action : std::as_const(entries)) {
        // "Save &All" must match "save all", and "S&ave" must match "sav".
        if (KLocalizedString::removeAcceleratorMarker(action->text()).contains(filter, Qt::CaseInsensitive)) {
            resultsMenu->addAction(action);
            m_searchResults.append(action);
        }
    }
}

#include "moc_appmenumodel.cpp"
