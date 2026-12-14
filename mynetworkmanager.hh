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

#ifndef MYNETWORKMANAGER_HH
#define MYNETWORKMANAGER_HH

#include <QtCore/QtGlobal>
#if (QT_VERSION >= QT_VERSION_CHECK(5, 0, 0))
    #include <QtQml/QQmlNetworkAccessManagerFactory>
#else
    #include <qdeclarativenetworkaccessmanagerfactory.h>
#endif

#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkAccessManager>
#include <QtCore/QMutex>
#include <QtCore/QDebug>

#if (QT_VERSION >= QT_VERSION_CHECK(5, 0, 0))
class MyNetworkManager : public QObject, public QQmlNetworkAccessManagerFactory
#else
class MyNetworkManager : public QObject, public QDeclarativeNetworkAccessManagerFactory
#endif
{
    Q_OBJECT

    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool gotSSLError READ gotSSLError NOTIFY gotSSLErrorChanged)

public: // QDeclarativeNetworkAccessManagerFactory
    QNetworkAccessManager *create(QObject *parent);
    QNetworkAccessManager *createApiManager(QObject *parent);
    static MyNetworkManager *instance();

    bool loading() const {
        QMutexLocker locker(&_mutex);
        return this->_numRequests > 0;
    }

    bool gotSSLError() const {
        return this->_gotSSLError;
    }

signals:
    void loadingChanged();
    void gotSSLErrorChanged();

private slots:
    void onSslErrors(QNetworkReply *reply, const QList<QSslError> &errors);
    void onReplyFinished(QNetworkReply *reply);
    void onStarted();

private:
    QNetworkAccessManager *createManager(QObject *parent, bool useCache);
    static QScopedPointer<MyNetworkManager> m_instance;
    int _numRequests = 0;
    bool _gotSSLError = false;
    mutable QMutex _mutex;

    void incNumRequests() {
        bool changed;
        {
            QMutexLocker locker(&_mutex);
            changed = (++_numRequests == 1);
        }
        if (changed)
            emit loadingChanged();
    }
    void decNumRequests() {
        bool changed = false;
        {
            QMutexLocker locker(&_mutex);
            if (_numRequests > 0)
                changed = (--_numRequests == 0);
        }
        if (changed)
            emit loadingChanged();
    }
};

class MyNetworkAccessManager : public QNetworkAccessManager {
    Q_OBJECT
public:
    MyNetworkAccessManager(QObject *parent = 0) : QNetworkAccessManager(parent) { }

signals:
    void started();

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *outgoingData = 0);

};

#endif // MYNETWORKMANAGER_HH
