/*
 * SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

import QtQuick
import "../package/contents/ui" as Widget

// The backend of the application menu, with stand-ins for the widget and its tasks model.
Item {
    id: scene

    property alias backend: backend
    property alias widget: stub
    property alias tasks: tasks

    QtObject {
        id: tasks

        property bool hasActiveWindow: true
        property QtObject activeWindow: QtObject {
            property string appMenuServiceName: "org.example.first"
            property string appMenuObjectPath: "/MenuBar/1"
        }

        signal activeWindowUpdated
    }

    QtObject {
        id: stub

        // Set by the test: whether one of the menus is open
        property bool appMenuOpen: false
        property var appMenuBar: null
        property int appMenuPendingIndex: -1

        function appMenuActivate(index) {
        }
    }

    Widget.AppMenuBackend {
        id: backend

        widget: stub
        tasksModel: tasks
    }
}
