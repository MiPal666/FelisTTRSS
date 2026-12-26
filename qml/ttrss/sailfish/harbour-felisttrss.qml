/*
 * This file is part of TTRss, a Tiny Tiny RSS Reader App
 * for MeeGo Harmattan and Sailfish OS.
 * Copyright (C) 2012–2016  Hauke Schade
 *
 * TTRss is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * TTRss is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with TTRss; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA or see
 * http://www.gnu.org/licenses/.
 */

import QtQuick 2.0
import Sailfish.Silica 1.0
import "pages"
import "../models/tinytinyrss.js" as TTRss
import "../models" 1.0

ApplicationWindow {
    id: rootWindow
    readonly property string appVersion: APP_VERSION
    initialPage: Component { MainPage { } }
    cover: Qt.resolvedUrl("cover/SimpleCover.qml")

    Timer {
        interval: 5000
        running: true
        repeat: false
        onTriggered: {
            QMLUtils.markStartupSuccessful()
            if (QMLUtils.browserRecoveryPerformed())
                notification.show(qsTr("Browser profile recovered. Website sign-in may be required."))
        }
    }

    function apiTransportMessage(code) {
        if (code === "API_TIMEOUT")
            return qsTr("Server did not respond in time. Try again.")
        if (code === "API_NETWORK_ERROR")
            return qsTr("Network or TLS error. Check your connection.")
        return code
    }

    Connections {
        target: QMLUtils
        onApiTransportFailed: notification.show(rootWindow.apiTransportMessage(code))
    }

    function getTTRSS() {
        return TTRss;
    }

    Constants {
        id: constant
    }

    Notification {
        id: notification
    }

    CategoryModel {
        id: categoryModel
    }

    FeedModel {
        id: feedModel
        categories: categoryModel
    }

    FeedItemModel {
        id: feedItemModel
        categories: categoryModel
    }
}
