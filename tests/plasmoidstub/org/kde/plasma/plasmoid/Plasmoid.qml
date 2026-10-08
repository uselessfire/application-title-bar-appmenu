/*
 * SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

pragma Singleton

import QtQuick

// Stands in for the attached Plasmoid object of libplasma, which only exists in an applet:
// just what AppMenuBackend.qml reads.
QtObject {
    property QtObject containment: QtObject {
        property int status: 0
    }
    property QtObject configuration: QtObject {
        property bool appMenuSearchEnabled: false
    }
    property int location: 0
}
