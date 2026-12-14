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
import "../items"

Page {
    id: dialog

    property bool doAutoLogin: true
    property bool autoLoginAttempted: false

    SilicaFlickable {
        contentHeight: contentcontainer.height
        contentWidth: parent.width
        anchors.fill: parent

        PullDownMenu {
            MenuLabel {
                text: "FelisTTRSS " + rootWindow.appVersion
            }
            MenuItem {
                text: qsTr("About")
                onClicked: {
                    pageStack.push(Qt.resolvedUrl("AboutPage.qml"));
                }
            }
            SettingsItem {}
            MenuItem {
                text: qsTr("No Account Yet?")
                onClicked: {
                    Qt.openUrlExternally("https://tt-rss.org/");
                }
            }
        }

        Column {
            id: contentcontainer
            anchors {
                leftMargin: Theme.paddingLarge
                rightMargin: Theme.paddingLarge
            }
            spacing: Theme.paddingLarge

            PageHeader {
                width: dialog.width
                title: qsTr("FelisTTRSS")
            }

            Image {
                width: 256
                height: 256
                anchors.horizontalCenter: parent.horizontalCenter
                source: "file:///usr/share/icons/hicolor/256x256/apps/harbour-felisttrss.png"
            }

            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Change Login Details")
                width: Math.floor(parent.width / 2)
                onClicked: {
                    pageStack.push(Qt.resolvedUrl("ApiSettings.qml"));
                }
                enabled: !network.loading && settings.credentialsReady
            }

            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                font.pixelSize: Theme.fontSizeMedium
                text: qsTr("%1 @ %2").arg(settings.username).arg(settings.servername)
                visible: settings.username.length > 0 && settings.servername.length > 0
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                font.pixelSize: Theme.fontSizeSmall
                text: qsTr("with httpauth (%1)").arg(settings.httpauthusername)
                visible: settings.httpauthusername.length > 0
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                width: parent.width
                wrapMode: Text.Wrap
                text: settings.credentialError
                visible: text.length > 0
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Retry secure storage")
                visible: !settings.credentialsReady && !settings.credentialsBusy && settings.credentialRetryAllowed
                onClicked: settings.loadCredentials()
            }

            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Login")
                width: Math.floor(parent.width / 2)
                onClicked: startLogin()
                enabled: !network.loading && settings.credentialsReady &&
                         settings.username.length > 0 &&
                         settings.password.length > 0 &&
                         QMLUtils.apiUrl(settings.servername).length > 0
            }
        }
    }
    BusyIndicator {
        id: busyindicator1
        visible: network.loading || settings.credentialsBusy
        running: visible
        anchors {
            horizontalCenter: parent.horizontalCenter
            verticalCenter: parent.verticalCenter
        }
        size: BusyIndicatorSize.Large
    }

    function startLogin() {
        if (!settings.credentialsReady || network.loading) return
        if (QMLUtils.apiUrl(settings.servername).length === 0) {
            loginDone(false, "INVALID_API_URL")
            return
        }
        var ttrss = rootWindow.getTTRSS()
        ttrss.initState(settings.showAll)
        ttrss.setLoginDetails(settings.username, settings.password, settings.servername)

        if (settings.httpauthusername != '' && settings.httpauthpassword != '') {
            ttrss.setHttpAuthInfo(settings.httpauthusername, settings.httpauthpassword)

        }
        ttrss.login(loginDone)
    }

    function loginDone(successful, errorMessage) {
        if(!successful) {
            // login failed....don't autlogin
            settings.autologin = false

            // translate the error message
            if (errorMessage == 'API_DISABLED' || errorMessage == 'Error: API_DISABLED') {
                errorMessage = qsTr('The API is disabled. You have to enable it in the webinterface.')
            }
            else if (errorMessage == 'LOGIN_ERROR' || errorMessage == 'Error: LOGIN_ERROR') {
                errorMessage = qsTr('The supplied login credentials did not work.')
            }

            else if (errorMessage === "INVALID_API_URL") {
                errorMessage = qsTr("Enter a valid HTTPS server address.")
            }
            else if (errorMessage === "API_REDIRECT_BLOCKED") {
                errorMessage = qsTr("API redirect blocked. Enter the final HTTPS server address.")
            }
            else if (errorMessage === "API_NETWORK_ERROR") {
                errorMessage = qsTr("Network or TLS error.")
            }
            // Let the user know
            notification.show(errorMessage)

            return;
        }

        // Login succeeded, auto login next Time
        settings.autologin = true
        var ttrss = rootWindow.getTTRSS()

        // get the category preference
        ttrss.getPreference(ttrss.constants['prefKeys']['categories'], catPrefDone)
    }

    function catPrefDone(successful, errorMessage) {
        if(!successful) {
            // Let the user know
            notification.show(errorMessage)
            return;
        }

        // get the config
        rootWindow.getTTRSS().getConfig(configDone)
    }

    function buildPages(index) {
        var ttrss = rootWindow.getTTRSS()
        var pages = []

        // add root categories page if enabled
        var hasCategoriesEnabled = ttrss.getPref(ttrss.constants['prefKeys']['categories'])
        if (hasCategoriesEnabled === true || hasCategoriesEnabled === undefined) {
            pages.push(Qt.resolvedUrl("Categories.qml"))
        }

        switch (index) {
        default:
        case 0:
            // categories is already added
            break
        case 1:
            // all feeds
            pages.push({page: Qt.resolvedUrl("Feeds.qml"), properties: categoryModel.getAllFeedsCategory()})
            break
        case 2:
            // Read later / starred articles
            var starredparams = {
                feed: {
                    feedId:     ttrss.constants['feeds']['starred'],
                    categoryId: ttrss.constants['categories']['SPECIAL'],
                    title:      constant.starredArticles,
                    unreadcount: 0,
                    isCat:       false,
                    icon:        ttrss.getIconUrl(ttrss.constants['feeds']['starred']),
                    lastUpdated: ''
                }
            }
            pages.push({page: Qt.resolvedUrl("FeedItems.qml"), properties: starredparams })
            break
        case 3:
            // Labels
            pages.push({page: Qt.resolvedUrl("Feeds.qml"), properties: categoryModel.getLabelsCategory()})
            break
        }

        return pages.length === 0 ? buildPages(1) : pages;
    }

    function configDone(successful, errorMessage) {
        if(!successful) {
            // Let the user know
            notification.show(errorMessage)
            return;
        }

        categoryModel.update()
        // Now show the categories View

        var ttrss = rootWindow.getTTRSS()

        var pages = buildPages(settings.startpage)
        pageStack.replace(pages)
    }

    function maybeAutoLogin() {
        if (!settings.credentialsReady || autoLoginAttempted) return
        autoLoginAttempted = true
        if (settings.autologin && settings.useAutologin && doAutoLogin)
            startLogin()
    }

    Connections {
        target: settings
        onCredentialStateChanged: dialog.maybeAutoLogin()
    }
    Component.onCompleted: {
        if (!settings.credentialsReady)
            settings.loadCredentials()
        maybeAutoLogin()
    }
}
