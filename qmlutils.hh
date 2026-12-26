/*
 * This file is part of TTRss, a Tiny Tiny RSS Reader App
 * for MeeGo Harmattan and Sailfish OS.
 * Copyright (C) 2012–2015  Hauke Schade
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

#ifndef QMLUTILS_HH
#define QMLUTILS_HH

#include <QtCore/QObject>
#include <QtCore/QVariant>
#include <QtCore/QScopedPointer>
#include <QtCore/QHash>
#include <QtCore/QStringList>
#include <QtCore/QList>
#include <QtCore/QFutureWatcher>
#include <QtNetwork/QHostInfo>
#include <QtQml/QJSValue>

class QNetworkAccessManager;

class QMLUtils : public QObject
{
    Q_OBJECT
public:
    static QMLUtils *instance();

    Q_INVOKABLE QString apiUrl(const QString &server) const;
    Q_INVOKABLE void apiPost(const QString &url, const QString &json,
                             const QString &user, const QString &password,
                             QJSValue callback);

    void prepareWebEngineProfileRecovery();
    Q_INVOKABLE void markStartupSuccessful();
    Q_INVOKABLE bool browserRecoveryPerformed() const { return m_browserRecoveryPerformed; }

    // Share a link using Harmattan Share UI
    Q_INVOKABLE void share(const QString &link, const QString &title = QString());

signals:
    void apiTransportFailed(const QString &code);

private:
    static QScopedPointer<QMLUtils> m_instance;
    QNetworkAccessManager *m_apiManager;
    QHash<QNetworkAccessManager *, int> m_apiActive;
    QStringList m_apiNetworkSnapshot;
    bool m_apiResetPending = false;
    bool m_apiShuttingDown = false;
    struct PendingApiPost {
        QString address, json, user, password;
        QJSValue callback;
    };
    QList<PendingApiPost> m_apiDnsPending;
    QFutureWatcher<QHostInfo> *m_apiDnsWatcher = nullptr;
    QString m_apiLastHost;
    void postApiRequest(const QString &address, const QString &json,
                        const QString &user, const QString &password,
                        QJSValue callback, const QStringList &snapshot);
    void finishDnsRefresh(const QString &host, const QStringList &snapshot);
    void failApiDns(QJSValue callback);
    int m_apiManagerGeneration = 0;
    int m_apiRequestId = 0;
    bool m_browserRecoveryPerformed = false;
    bool m_startupGuardArmed = false;

    explicit QMLUtils(QObject *parent = 0);
    Q_DISABLE_COPY(QMLUtils)
};

#endif // QMLUTILS_HH
