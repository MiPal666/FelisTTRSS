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
#include <QtCore/QEvent>
#include <QtCore/QTimer>
#include <QtGui/QWindow>
#include <QtGui/QPlatformSurfaceEvent>
#include "lifecycletrace.hh"
#include <QtGui/QGuiApplication>
#include <QtQuick/QQuickView>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <sailfishapp.h>
#include <sys/stat.h>

#include "settings.hh"
#include "qmlutils.hh"
#include "mynetworkmanager.hh"

namespace {
class WindowTrace : public QObject {
public:
    explicit WindowTrace(QObject *parent = nullptr) : QObject(parent) {}
    QWindow *mainWindow = nullptr;
    bool mainCloseSeen = false;
    bool mainCloseSurfaceDestroyed = false;
    bool explicitQuitRequested = false;

    void onLastWindowClosed() {
        // A minimized/hidden window is not a request to exit. Require an
        // actual main-window close followed by destruction of its surface.
        if (explicitQuitRequested || !mainWindow || mainWindow->isVisible()
                || !mainCloseSeen || !mainCloseSurfaceDestroyed)
            return;
        explicitQuitRequested = true;
        FelisTrace::event("explicit-quit-after-main-close");
        // Qt 5.6 posts an automatic Quit event which QWindow::setVisible(true)
        // may remove if Silica re-shows its cover during shutdown.
        // Explicit quit exits the loop without relying on that posted event.
        QCoreApplication::quit();
    }
protected:
    bool eventFilter(QObject *object, QEvent *event) override {
        QWindow *window = qobject_cast<QWindow *>(object);
        if (!window)
            return false;
        const int role = window == mainWindow ? 1 : 0;
        switch (event->type()) {
        case QEvent::Show:
            if (role == 1) {
                mainCloseSeen = false;
                mainCloseSurfaceDestroyed = false;
            }
            FelisTrace::event("window-show", role, int(window->visibility()), int(window->isExposed()));
            break;
        case QEvent::Hide:
            FelisTrace::event("window-hide", role, int(window->visibility()), int(window->isExposed()));
            break;
        case QEvent::Close:
            if (role == 1)
                mainCloseSeen = true;
            FelisTrace::event("window-close-event", role, int(window->visibility()), int(window->isExposed()));
            break;
        case QEvent::PlatformSurface:
            if (role == 1 && mainCloseSeen && !window->isVisible()
                    && static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()
                       == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
                mainCloseSurfaceDestroyed = true;
            FelisTrace::event("window-surface", role,
                int(static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()));
            break;
        default:
            break;
        }
        return false; // never consume or alter the window event
    }
};
}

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
    FelisTrace::event("process-start");
    QLockFile profileLock(dataPath + QStringLiteral("/felisttrss-profile.lock"));
    profileLock.setStaleLockTime(0);
    if (!profileLock.tryLock(0)) {
        FelisTrace::event("profile-lock-denied");
        qWarning("FelisTTRSS: another application instance owns the profile");
        return 1;
    }
    FelisTrace::event("profile-lock-acquired");
    QMLUtils::instance()->prepareWebEngineProfileRecovery();
    FelisTrace::event("profile-recovery-returned");
    WindowTrace trace;
    app->installEventFilter(&trace);
    QObject::connect(app.data(), &QGuiApplication::applicationStateChanged,
                     app.data(), [](Qt::ApplicationState state) {
        FelisTrace::event("app-state", int(state));
    });
    QObject::connect(app.data(), &QGuiApplication::focusWindowChanged,
                     app.data(), [](QWindow *window) {
        FelisTrace::event("focus-window", window ? 1 : 0);
    });
    QObject::connect(app.data(), &QCoreApplication::aboutToQuit,
                     app.data(), []() { FelisTrace::event("about-to-quit"); });
    QObject::connect(app.data(), &QGuiApplication::lastWindowClosed,
                     &trace, [&trace]() {
        FelisTrace::event("last-window-closed");
        trace.onLastWindowClosed();
    });
    QObject::connect(app.data(), &QCoreApplication::aboutToQuit,
                     QMLUtils::instance(), &QMLUtils::markStartupSuccessful);

    const QString locale = QLocale::system().name();
    QTranslator translator;
    if (translator.load("qml-translation." + locale, ":/i18n"))
        app->installTranslator(&translator);

    QQuickView *viewer = SailfishApp::createView();
    trace.mainWindow = viewer;
    FelisTrace::event("main-view-created");
    QObject::connect(viewer, &QWindow::visibilityChanged, viewer,
                     [viewer](QWindow::Visibility visibility) {
        FelisTrace::event("main-visibility", int(visibility), int(viewer->isExposed()));
    });
    QObject::connect(viewer, &QWindow::activeChanged, viewer, [viewer]() {
        FelisTrace::event("main-active", int(viewer->isActive()));
    });
    QObject::connect(viewer, &QQuickView::statusChanged, viewer,
                     [](QQuickView::Status status) {
        FelisTrace::event("qml-status", int(status));
    });
    viewer->engine()->setNetworkAccessManagerFactory(MyNetworkManager::instance());
    viewer->rootContext()->setContextProperty("network", MyNetworkManager::instance());
    viewer->rootContext()->setContextProperty("APP_VERSION", app->applicationVersion());
    viewer->rootContext()->setContextProperty("QMLUtils", QMLUtils::instance());
    viewer->rootContext()->setContextProperty("settings", Settings::instance());

    FelisTrace::event("set-source-begin");
    viewer->setSource(SailfishApp::pathTo("qml/sailfish/harbour-felisttrss.qml"));
    FelisTrace::event("set-source-end", int(viewer->status()));
    viewer->show();
    FelisTrace::event("show-returned", int(viewer->isVisible()), int(viewer->isExposed()));
    QTimer::singleShot(0, viewer, [viewer]() {
        FelisTrace::event("event-loop-ready", int(viewer->isVisible()), int(viewer->isExposed()));
    });
    const int result = app->exec();
    FelisTrace::event("event-loop-returned", result);
    app->removeEventFilter(&trace);
    return result;
}
