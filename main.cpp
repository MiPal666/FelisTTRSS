/*
 * This file is part of TTRss, a Tiny Tiny RSS Reader App
 * for MeeGo Harmattan and Sailfish OS.
 * Copyright (C) 2012–2016 Hauke Schade
 *
 * FelisTTRSS Sailfish-only maintenance and modifications
 * Copyright (C) 2026 Michal Kasík / Feliscatus
 *
 * FelisTTRSS is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <QtCore/QLocale>
#include <QtCore/QLockFile>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QFile>
#include <QtCore/QStandardPaths>
#include <QtCore/QDebug>
#include <QtCore/QScopedPointer>
#include <QtCore/QTranslator>
#include <QtGui/QGuiApplication>
#include <QtQuick/QQuickView>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <sailfishapp.h>
#include <sys/stat.h>

#include "settings.hh"
#include "qmlutils.hh"
#include "mynetworkmanager.hh"

Q_DECL_EXPORT int main(int argc, char *argv[])
{
    // Ensure newly created application files are private from the outset.
    umask(0077);
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));

    // RPM writes this file directly from its final version/release metadata.
    // It remains accurate even if an incremental build reuses object files.
    QString version = QStringLiteral(APP_VERSION);
    QFile packagedVersion(QStringLiteral("/usr/share/harbour-felisttrss/version"));
    if (packagedVersion.open(QIODevice::ReadOnly)) {
        const QString value = QString::fromUtf8(packagedVersion.read(256)).trimmed();
        if (!value.isEmpty())
            version = value;
    }
    app->setApplicationVersion(version);
    app->setApplicationName(QStringLiteral("felisttrss"));
    app->setOrganizationName(QStringLiteral("cz.feliscatus"));
    app->setOrganizationDomain(QStringLiteral("feliscatus.cz"));

    // Do not touch the Gecko profile while another instance may own it.
    const QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dataPath.isEmpty() || QFileInfo(dataPath).isSymLink() || !QDir().mkpath(dataPath)) {
        qWarning("FelisTTRSS: cannot prepare private application directory");
        return 1;
    }
    QLockFile profileLock(dataPath + QStringLiteral("/felisttrss-profile.lock"));
    profileLock.setStaleLockTime(0);
    if (!profileLock.tryLock(0)) {
        qWarning("FelisTTRSS: another application instance owns the profile");
        return 1;
    }
    QMLUtils::instance()->prepareWebEngineProfileRecovery();
    QObject::connect(app.data(), &QCoreApplication::aboutToQuit,
                     QMLUtils::instance(), &QMLUtils::markStartupSuccessful);

    const QString locale = QLocale::system().name();
    QTranslator translator;
    if (translator.load("qml-translation." + locale, ":/i18n"))
        app->installTranslator(&translator);

    QQuickView *viewer = SailfishApp::createView();
    viewer->engine()->setNetworkAccessManagerFactory(MyNetworkManager::instance());
    viewer->rootContext()->setContextProperty("network", MyNetworkManager::instance());
    viewer->rootContext()->setContextProperty("APP_VERSION", app->applicationVersion());
    viewer->rootContext()->setContextProperty("QMLUtils", QMLUtils::instance());
    viewer->rootContext()->setContextProperty("settings", Settings::instance());

    viewer->setSource(SailfishApp::pathTo("qml/sailfish/harbour-felisttrss.qml"));
    viewer->show();

    return app->exec();
}
