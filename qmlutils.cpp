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

#include "qmlutils.hh"
#include "mynetworkmanager.hh"

#include <QtCore/QUrl>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>

#if defined(SHAREUI)
#include <MDataUri>
#include <maemo-meegotouch-interfaces/shareuiinterface.h>
#endif

QScopedPointer<QMLUtils> QMLUtils::m_instance(0);

QMLUtils::QMLUtils(QObject *parent) : QObject(parent), m_apiManager(nullptr) {
}

QMLUtils *QMLUtils::instance() {
    if (m_instance.isNull())
        m_instance.reset(new QMLUtils);

    return m_instance.data();
}

QString QMLUtils::apiUrl(const QString &server) const {
    QString input = server.trimmed();
    if (input.isEmpty())
        return QString();
    // Require explicit HTTPS; never silently upgrade an explicitly insecure URL.
    QUrl url(input, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QStringLiteral("https") ||
            url.host().isEmpty() || url.authority().contains(QLatin1Char('@')) ||
            url.hasQuery() || url.hasFragment())
        return QString();

    QString path = url.path(QUrl::FullyEncoded);
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    if (!path.endsWith(QStringLiteral("/api/")))
        path += QStringLiteral("api/");
    url.setPath(path, QUrl::StrictMode);
    return url.toString(QUrl::FullyEncoded);
}

void QMLUtils::apiPost(const QString &address, const QString &json,
                       const QString &user, const QString &password,
                       QJSValue callback) {
    if (!callback.isCallable())
        return;
    if (address.isEmpty() || apiUrl(address) != address ||
            user.contains(QLatin1Char(':'))) {
        QTimer::singleShot(0, this, [callback]() mutable {
            callback.call(QJSValueList() << QJSValue(0) << QJSValue(QString())
                          << QJSValue(QString()) << QJSValue(QStringLiteral("INVALID_API_URL")));
        });
        return;
    }

    if (!m_apiManager)
        m_apiManager = MyNetworkManager::instance()->createApiManager(this);

    QNetworkRequest request{QUrl(address)};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
#if QT_VERSION >= QT_VERSION_CHECK(5, 9, 0)
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
#else
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, false);
#endif
    if (!user.isEmpty())
        request.setRawHeader("Authorization", "Basic " + (user + QLatin1Char(':') + password).toUtf8().toBase64());

    QNetworkReply *reply = m_apiManager->post(request, json.toUtf8());
    QTimer::singleShot(30000, reply, [reply]() {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() mutable {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString contentType = reply->header(QNetworkRequest::ContentTypeHeader).toString();
        QString body;
        QString error;
        if (status >= 300 && status < 400)
            error = QStringLiteral("API_REDIRECT_BLOCKED");
        else if (reply->error() != QNetworkReply::NoError)
            error = QStringLiteral("API_NETWORK_ERROR");
        else
            body = QString::fromUtf8(reply->readAll());

        reply->deleteLater();
        callback.call(QJSValueList() << QJSValue(status) << QJSValue(contentType)
                      << QJSValue(body) << QJSValue(error));
    });
}

void QMLUtils::share(const QString &link, const QString &title) {
#if defined(SHAREUI)
    MDataUri uri;
    uri.setMimeType("text/x-url");

    uri.setTextData(link);

    if (!title.isEmpty())
        uri.setAttribute("title", title);

    if (!uri.isValid()) {
        qCritical("QMLUtils::shareLink(): Invalid URI");
        return;
    }

    ShareUiInterface shareIf("com.nokia.ShareUi");

    if (!shareIf.isValid()) {
        qCritical("QMLUtils::shareLink(): Invalid Share UI interface");
        return;
    }

    shareIf.share(QStringList() << uri.toString());
#else
    qWarning("QMLUtils::shareLink(): This function only available on Harmattan with ShareUI enabled");
    Q_UNUSED(title)
    Q_UNUSED(link)
#endif
}
