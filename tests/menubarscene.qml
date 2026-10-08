/*
 * SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

import QtQuick
import "../package/contents/ui" as Widget

// The menu bar element of the widget, with a stand-in for the widget it reads from.
Window {
    id: scene

    // Set by the test: a model with the roles of AppMenuModel
    property var menuModel
    // How often the menu bar asked the widget to open an entry, and the last one
    property int activations: 0
    property int activatedIndex: -1
    property alias bar: bar

    width: 400
    height: 40
    visible: true

    QtObject {
        id: stub

        property var appMenuBar: null
        readonly property bool appMenuRevealOnHover: false
        readonly property real appMenuProgress: 1
        readonly property bool appMenuHasMenuStable: true
        readonly property real appMenuTitleWidth: 0
        readonly property real elementHeight: 40
        readonly property int widgetAlignment: Qt.AlignVCenter
        readonly property QtObject tasksModel: QtObject {
            readonly property bool hasActiveWindow: true
        }
        readonly property bool vertical: false
        readonly property var appMenuModel: scene.menuModel
        readonly property int appMenuCurrentIndex: -1
        readonly property bool appMenuOpen: false
        readonly property bool appMenuAltPressed: false
        readonly property var appMenuController: null

        function appMenuActivate(index) {
            scene.activations++;
            scene.activatedIndex = index;
        }
    }

    Widget.AppMenuBar {
        id: bar

        widget: stub
        width: 300
        height: 40
    }
}
