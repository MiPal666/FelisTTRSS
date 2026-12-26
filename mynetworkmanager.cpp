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

#include <QtNetwork/QNetworkDiskCache>
#include <QtNetwork/QSslConfiguration>
#include <QtNetwork/QSslSocket>
#include <QtCore/QDebug>

#if (QT_VERSION >= QT_VERSION_CHECK(5, 0, 0))
#include <QtCore/QStandardPaths>
#else
#include <QtGui/QDesktopServices>
#endif

#include "mynetworkmanager.hh"
#include "lifecycletrace.hh"

QScopedPointer<MyNetworkManager> MyNetworkManager::m_instance(0);

MyNetworkManager *MyNetworkManager::instance() {
    if (m_instance.isNull())
        m_instance.reset(new MyNetworkManager);

    return m_instance.data();
}

QNetworkAccessManager* MyNetworkManager::create(QObject *parent) {
    return createManager(parent, true);
}

QNetworkAccessManager* MyNetworkManager::createApiManager(QObject *parent) {
    return createManager(parent, false);
}

QNetworkAccessManager* MyNetworkManager::createManager(QObject *parent, bool useCache) {
    QNetworkAccessManager *nam = new MyNetworkAccessManager(parent);
#ifndef QT_NO_BEARERMANAGEMENT
    FelisTrace::event("network-manager", int(useCache), int(nam->networkAccessible()));
    connect(nam, &QNetworkAccessManager::networkAccessibleChanged, nam,
            [useCache](QNetworkAccessManager::NetworkAccessibility state) {
        FelisTrace::event("network-accessibility", int(useCache), int(state));
    });
#endif

    connect(nam, SIGNAL(sslErrors(QNetworkReply*,QList<QSslError>)), this, SLOT(onSslErrors(QNetworkReply*,QList<QSslError>)));
    connect(nam, SIGNAL(finished(QNetworkReply*)), this, SLOT(onReplyFinished(QNetworkReply*)));
    connect(nam, SIGNAL(started()), this, SLOT(onStarted()));

    if (!useCache)
        return nam;

    QNetworkDiskCache* diskCache = new QNetworkDiskCache(nam);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 0, 0))
    QString cachePath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
#else
    QString cachePath = QDesktopServices::storageLocation(QDesktopServices::CacheLocation);
#endif
    diskCache->setCacheDirectory(cachePath);
    diskCache->setMaximumCacheSize(5*1024*1024); // 5Mo
    nam->setCache(diskCache);

    return nam;
}

QNetworkReply *MyNetworkAccessManager::createRequest( QNetworkAccessManager::Operation op, const QNetworkRequest & req, QIODevice * outgoingData) {
    this->started();
    QNetworkRequest request(req);
    if (!request.attribute(QNetworkRequest::CacheLoadControlAttribute).isValid())
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    // Configure the request before Qt creates the network reply.
    if (request.url().scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0) {
        QSslConfiguration sslConfig = request.sslConfiguration();
        sslConfig.setProtocol(QSsl::TlsV1_2OrLater);
        sslConfig.setPeerVerifyMode(QSslSocket::VerifyPeer);
        request.setSslConfiguration(sslConfig);
    }

    QNetworkReply *reply = QNetworkAccessManager::createRequest(op, request, outgoingData);
    return reply;
}

void MyNetworkManager::onSslErrors(QNetworkReply *reply, const QList<QSslError> &errors) {
    bool alreadyGotSSLError = this->gotSSLError();
    this->_gotSSLError = true;
    if (alreadyGotSSLError != this->_gotSSLError) {
        emit this->gotSSLErrorChanged();
    }

    Q_UNUSED(reply);
    Q_UNUSED(errors);
    // Never override certificate validation. Qt rejects invalid TLS connections.
}

void MyNetworkManager::onStarted() {
    this->incNumRequests();
}

void MyNetworkManager::onReplyFinished(QNetworkReply *reply) {
    Q_UNUSED(reply);
    this->decNumRequests();
}

