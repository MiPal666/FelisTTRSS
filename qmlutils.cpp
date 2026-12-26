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
#include "lifecycletrace.hh"

#include <QtCore/QUrl>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkInterface>
#include <QtNetwork/QHostAddress>
#include <QtConcurrent/QtConcurrentRun>

#if defined(SHAREUI)
#include <MDataUri>
#include <maemo-meegotouch-interfaces/shareuiinterface.h>
#endif

QScopedPointer<QMLUtils> QMLUtils::m_instance(0);

QMLUtils::QMLUtils(QObject *parent) : QObject(parent), m_apiManager(nullptr) {
    // The blocking system resolver runs in a worker. Finish it before Qt's
    // process-wide DNS cache is destroyed, without dispatching pending POSTs.
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this]() {
        m_apiShuttingDown = true;
        m_apiDnsPending.clear();
        if (m_apiDnsWatcher && !m_apiDnsWatcher->isFinished()) {
            FelisTrace::event("api-dns-shutdown-wait");
            m_apiDnsWatcher->waitForFinished();
        }
    });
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

namespace {
// Compare addresses of active non-loopback interfaces in memory only.
// This is a coarse topology hint, NOT a default-route or Wi-Fi AP detector.
// Empty snapshots cannot establish a change (e.g. restricted enumeration).
QStringList apiNetworkSnapshot() {
    QStringList snapshot;
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) ||
            !(flags & QNetworkInterface::IsRunning) ||
            (flags & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress address = entry.ip();
            if (address.isNull() ||
                address.isInSubnet(QHostAddress(QStringLiteral("fe80::")), 10) ||
                address.isInSubnet(QHostAddress(QStringLiteral("169.254.0.0")), 16))
                continue;
            snapshot.append(iface.name() + QLatin1Char('=') + address.toString());
        }
    }
    snapshot.removeDuplicates();
    snapshot.sort();
    return snapshot;
}

bool apiConnectionFailure(QNetworkReply::NetworkError error, bool timedOut) {
    return timedOut || error == QNetworkReply::ConnectionRefusedError ||
        error == QNetworkReply::RemoteHostClosedError ||
        error == QNetworkReply::HostNotFoundError ||
        error == QNetworkReply::TimeoutError ||
        error == QNetworkReply::TemporaryNetworkFailureError ||
        error == QNetworkReply::NetworkSessionFailedError;
}
}

void QMLUtils::apiPost(const QString &address, const QString &json,
                       const QString &user, const QString &password,
                       QJSValue callback) {
    if (m_apiShuttingDown || !callback.isCallable())
        return;
    if (address.isEmpty() || apiUrl(address) != address ||
            user.contains(QLatin1Char(':'))) {
        QTimer::singleShot(0, this, [callback]() mutable {
            callback.call(QJSValueList() << QJSValue(0) << QJSValue(QString())
                          << QJSValue(QString()) << QJSValue(QStringLiteral("INVALID_API_URL")));
        });
        return;
    }

    const QStringList snapshot = apiNetworkSnapshot();
    const QString host = QUrl(address).host();
    const bool topologyChanged = !snapshot.isEmpty() && !m_apiNetworkSnapshot.isEmpty()
                                 && snapshot != m_apiNetworkSnapshot;
    const bool hostChanged = !m_apiLastHost.isEmpty() && host != m_apiLastHost;
    QHostAddress literal;
    if (m_apiDnsWatcher) {
        // Only one blocking resolver job at a time; each POST is still unsent.
        m_apiDnsPending.append(PendingApiPost{address, json, user, password, callback});
        return;
    }
    if (!literal.setAddress(host) && (topologyChanged || m_apiResetPending || hostChanged)) {
        m_apiDnsPending.append(PendingApiPost{address, json, user, password, callback});
        m_apiDnsWatcher = new QFutureWatcher<QHostInfo>(this);
        connect(m_apiDnsWatcher, &QFutureWatcher<QHostInfo>::finished, this,
                [this, host, snapshot]() { finishDnsRefresh(host, snapshot); });
        FelisTrace::event("api-dns-start", topologyChanged ? 1 : (m_apiResetPending ? 2 : 3),
                          snapshot.size());
        // Sailfish Qt 5.6 fromName() queries the system resolver directly and
        // puts successful results into the same global cache used by HTTP.
        // Capture only the hostname, never credentials or JS values in the worker.
        m_apiDnsWatcher->setFuture(QtConcurrent::run([host]() {
            return QHostInfo::fromName(host);
        }));
        return;
    }
    postApiRequest(address, json, user, password, callback, snapshot);
}

void QMLUtils::failApiDns(QJSValue callback) {
    const QString error = QStringLiteral("API_NETWORK_ERROR");
    emit apiTransportFailed(error);
    callback.call(QJSValueList() << QJSValue(0) << QJSValue(QString())
                  << QJSValue(QString()) << QJSValue(error));
}

void QMLUtils::finishDnsRefresh(const QString &host, const QStringList &snapshot) {
    QFutureWatcher<QHostInfo> *watcher = m_apiDnsWatcher;
    const QHostInfo result = watcher->result();
    m_apiDnsWatcher = nullptr;
    watcher->deleteLater();
    if (m_apiShuttingDown)
        return;
    const bool stable = apiNetworkSnapshot() == snapshot;
    const bool ok = result.error() == QHostInfo::NoError && !result.addresses().isEmpty() && stable;
    FelisTrace::event("api-dns-finished", int(result.error()), result.addresses().size(), int(stable));
    const auto pending = m_apiDnsPending;
    m_apiDnsPending.clear();
    if (!ok) {
        // A failed fromName() does NOT overwrite a stale cache entry.
        // Do not send any queued request until a later refresh succeeds.
        m_apiResetPending = true;
        for (const auto &request : pending)
            failApiDns(request.callback);
        return;
    }
    for (const auto &request : pending) {
        if (m_apiDnsWatcher) {
            // A callback or a different host already initiated another lookup.
            m_apiDnsPending.append(request);
        } else if (QUrl(request.address).host() == host && apiNetworkSnapshot() == snapshot) {
            postApiRequest(request.address, request.json, request.user, request.password,
                           request.callback, snapshot);
        } else {
            // A different host or another topology change needs its own check.
            apiPost(request.address, request.json, request.user, request.password, request.callback);
        }
    }
}

void QMLUtils::postApiRequest(const QString &address, const QString &json,
                              const QString &user, const QString &password,
                              QJSValue callback, const QStringList &snapshot) {
    if (m_apiShuttingDown)
        return;
    const bool topologyChanged = !snapshot.isEmpty() && !m_apiNetworkSnapshot.isEmpty()
                                 && snapshot != m_apiNetworkSnapshot;
    if (!snapshot.isEmpty())
        m_apiNetworkSnapshot = snapshot;
    m_apiLastHost = QUrl(address).host();
    if (!m_apiManager || topologyChanged || m_apiResetPending) {
        QNetworkAccessManager *old = m_apiManager;
        const int reason = !old ? 0 : (topologyChanged ? 1 : 2);
        m_apiManager = MyNetworkManager::instance()->createApiManager(this);
        m_apiActive.insert(m_apiManager, 0);
        ++m_apiManagerGeneration;
        m_apiResetPending = false;
        FelisTrace::event("api-manager-generation", m_apiManagerGeneration, reason,
                          old ? m_apiActive.value(old) : 0);
        // Keep old generations alive until their last reply completes.
        // Never replay or abort an existing request because a new route appears.
        if (old && m_apiActive.value(old) == 0) {
            m_apiActive.remove(old);
            old->deleteLater();
        }
    }
    QNetworkAccessManager *manager = m_apiManager;
    const int generation = m_apiManagerGeneration;
    const int requestId = ++m_apiRequestId;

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

    FelisTrace::event("api-start", requestId, generation, snapshot.size());
    ++m_apiActive[manager];
    QNetworkReply *reply = manager->post(request, json.toUtf8());
    QTimer::singleShot(30000, reply, [reply, requestId, generation]() {
        if (reply->isRunning()) {
            reply->setProperty("felisApiTimedOut", true);
            FelisTrace::event("api-timeout", requestId, generation);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, manager, reply, callback, requestId]() mutable {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool timedOut = reply->property("felisApiTimedOut").toBool() ||
                              reply->error() == QNetworkReply::TimeoutError;
        FelisTrace::event("api-finished", status, int(reply->error()), requestId);
        if (manager == m_apiManager && apiConnectionFailure(reply->error(), timedOut))
            m_apiResetPending = true;
        const QString contentType = reply->header(QNetworkRequest::ContentTypeHeader).toString();
        QString body;
        QString error;
        if (status >= 300 && status < 400)
            error = QStringLiteral("API_REDIRECT_BLOCKED");
        else if (timedOut)
            error = QStringLiteral("API_TIMEOUT");
        else if (reply->error() != QNetworkReply::NoError)
            error = QStringLiteral("API_NETWORK_ERROR");
        else
            body = QString::fromUtf8(reply->readAll());

        reply->deleteLater();
        const int remaining = --m_apiActive[manager];
        if (manager != m_apiManager && remaining == 0) {
            m_apiActive.remove(manager);
            manager->deleteLater();
        }
        if (m_apiShuttingDown)
            return;
        // Only fixed codes leave this layer; no URL or server data in banners.
        if (error == QStringLiteral("API_TIMEOUT") ||
            error == QStringLiteral("API_NETWORK_ERROR"))
            emit apiTransportFailed(error);
        callback.call(QJSValueList() << QJSValue(status) << QJSValue(contentType)
                      << QJSValue(body) << QJSValue(error));
    });
}

namespace {
QString dataRoot() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}
QString cacheRoot() {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
}
const QString guardName = QStringLiteral("/__FELISTTRSS_STARTUP_GUARD__");
const QString countName = QStringLiteral("/__FELISTTRSS_STARTUP_FAILURES__");
const QString markerName = QStringLiteral("/__PREFS_WRITTEN__");

bool safeRoot(const QString &path) {
    return !path.isEmpty() && QFileInfo(path).isDir() && !QFileInfo(path).isSymLink()
            && QFileInfo(path).canonicalFilePath() == QDir::cleanPath(path);
}

bool removeRegularFile(const QString &path) {
    const QFileInfo info(path);
    if (info.isSymLink() || (info.exists() && !info.isFile()))
        return false;
    return !info.exists() || QFile::remove(path);
}

bool writeSmallFile(const QString &path, const QByteArray &data) {
    if (QFileInfo(path).isSymLink())
        return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

int readFailureCount(const QString &path) {
    if (QFileInfo(path).isSymLink() || !QFileInfo(path).isFile())
        return 0;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    bool ok = false;
    int count = file.read(16).trimmed().toInt(&ok);
    return ok ? qBound(0, count, 3) : 0;
}

// Never recurse into symlinks. Only called for explicitly named old recovery
// profiles under this application's verified cache root.
bool removeProfileTree(const QString &path) {
    QFileInfo info(path);
    if (info.isSymLink())
        return QFile::remove(path);
    if (!info.isDir())
        return QFile::remove(path);
    QDir dir(path);
    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::Hidden |
                                          QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (!removeProfileTree(entry.absoluteFilePath()))
            return false;
    }
    return QDir().rmdir(path);
}

void pruneRecoveryProfiles(const QString &root) {
    if (!safeRoot(root))
        return;
    QDir dir(root);
    const QRegularExpression pattern(QStringLiteral("^\\.mozilla\\.recovery-[0-9]{8}-[0-9]{6}(?:-[0-9]{3})?$"));
    const auto entries = dir.entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot |
                                           QDir::NoSymLinks, QDir::Name | QDir::Reversed);
    bool kept = false;
    for (const QFileInfo &entry : entries) {
        if (!pattern.match(entry.fileName()).hasMatch())
            continue;
        const QString stamp = entry.fileName().mid(QStringLiteral(".mozilla.recovery-").size(), 15);
        const QDateTime when = QDateTime::fromString(stamp, QStringLiteral("yyyyMMdd-hhmmss"));
        // Keep at most one recent recovery profile, for at most seven days.
        if (!kept && when.isValid() && when <= QDateTime::currentDateTime() &&
                when.daysTo(QDateTime::currentDateTime()) < 7) {
            kept = true;
            continue;
        }
        if (!removeProfileTree(entry.absoluteFilePath()))
            qWarning("FelisTTRSS: old browser recovery profile cleanup failed");
    }
}
}

void QMLUtils::prepareWebEngineProfileRecovery() {
    const QString data = dataRoot(), cache = cacheRoot();
    if (!safeRoot(data) || cache.isEmpty() || QFileInfo(cache).isSymLink())
        return;
    if (!QDir().mkpath(cache) || !safeRoot(cache))
        return;

    // Remove private diagnostic files from historical debug installations.
    removeRegularFile(data + QStringLiteral("/felisttrss-debug.log"));
    removeRegularFile(data + QStringLiteral("/felisttrss-debug.log.1"));

    const QString guard = data + guardName, count = data + countName;
    const QString marker = data + markerName;
    const QString profile = cache + QStringLiteral("/.mozilla");
    const QFileInfo profileInfo(profile), markerInfo(marker);
    const bool previousFailure = QFileInfo(guard).isFile() && !QFileInfo(guard).isSymLink();
    const int failures = previousFailure ? qMin(3, readFailureCount(count) + 1) : 0;
    const bool missingProfile = !profileInfo.exists() && !profileInfo.isSymLink();
    const bool validMarker = markerInfo.isFile() && !markerInfo.isSymLink();

    if (validMarker && (missingProfile || failures >= 3)) {
        // A missing profile needs only a marker reset. For repeated failed
        // launches preserve the existing profile before resetting the marker.
        bool moved = missingProfile;
        QString backupName;
        if (!missingProfile && profileInfo.isDir() && !profileInfo.isSymLink()) {
            backupName = QStringLiteral(".mozilla.recovery-") +
                    QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss-zzz"));
            moved = QDir(cache).rename(QStringLiteral(".mozilla"), backupName);
        }
        if (moved) {
            if (removeRegularFile(marker)) {
                m_browserRecoveryPerformed = true;
                removeRegularFile(count);
            } else {
                // Restore the profile if we could not reset the marker.
                if (!backupName.isEmpty() && !QDir(cache).rename(backupName, QStringLiteral(".mozilla")))
                    qWarning("FelisTTRSS: browser recovery rollback failed");
                qWarning("FelisTTRSS: browser preference reset failed");
            }
        }
    }

    pruneRecoveryProfiles(cache);
    if (writeSmallFile(count, QByteArray::number(m_browserRecoveryPerformed ? 0 : failures)))
        m_startupGuardArmed = writeSmallFile(guard, QByteArray::number(QCoreApplication::applicationPid()));
}

void QMLUtils::markStartupSuccessful() {
    if (!m_startupGuardArmed)
        return;
    const QString data = dataRoot();
    if (!safeRoot(data))
        return;
    if (removeRegularFile(data + guardName)) {
        removeRegularFile(data + countName);
        m_startupGuardArmed = false;
    }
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
