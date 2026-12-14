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

#include "settings.hh"

#include <QtCore/QDebug>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>
#include <Secrets/storesecretrequest.h>
#include <Secrets/storedsecretrequest.h>
#include <Secrets/deletesecretrequest.h>
#include "qmlutils.hh"

using namespace Sailfish::Secrets;

QScopedPointer<Settings> Settings::m_instance(0);

Settings *Settings::instance() {
    if (m_instance.isNull())
        m_instance.reset(new Settings);

    return m_instance.data();
}



void Settings::requestBrowserDataClear() {
    setBrowserClearDataOnNextStart(true);
}

void Settings::setBrowserClearDataOnNextStart(bool clearData) {
    if (_browserClearDataOnNextStart != clearData) {
        _browserClearDataOnNextStart = clearData;
        m_settings->setValue("browserClearDataOnNextStart", _browserClearDataOnNextStart);
        m_settings->sync();
        emit browserClearDataOnNextStartChanged();
    }
}

void Settings::setBrowserTextZoomPercent(int percent) {
    // Keep the web text zoom on a few predictable, touch-friendly steps.
    if (percent != 100 && percent != 125 && percent != 150 && percent != 175)
        percent = 100;

    if (_browserTextZoomPercent != percent) {
        _browserTextZoomPercent = percent;
        m_settings->setValue("browserTextZoomPercent", _browserTextZoomPercent);
        m_settings->sync();
        emit browserTextZoomPercentChanged();
    }
}

// Login credentials live in one owner-only device-lock secret. The configuration
// contains only opaque secret identifiers. Pending/retired IDs make interrupted
// writes recoverable without deleting the currently active secret.
bool Settings::restrictConfig() {
    const QFileInfo file(m_settings->fileName());
    const QString dir = file.absolutePath();
    if (QFileInfo(dir).isSymLink() || file.isSymLink() ||
            !QDir().mkpath(dir) ||
            !QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return false;
    return !file.exists() || QFile::setPermissions(file.absoluteFilePath(),
                                                  QFile::ReadOwner | QFile::WriteOwner);
}

bool Settings::syncCredentialConfig() {
    if (m_credentialConfigFailed)
        return false;
    if (!restrictConfig()) {
        m_credentialConfigFailed = true;
        return false;
    }
    m_settings->sync();
    if (m_settings->status() != QSettings::NoError || !restrictConfig()) {
        m_credentialConfigFailed = true;
        return false;
    }
    return true;
}

void Settings::credentialState(bool ready, bool busy, const QString &error) {
    m_credentialsReady = ready;
    m_credentialsBusy = busy;
    m_credentialError = m_credentialConfigFailed
            ? tr("Configuration error. Restart the app.") : error;
    emit credentialStateChanged();
}

Secret::Identifier Settings::credentialIdentifier(const QString &id) {
    #ifdef FELISTTRSS_SECRETS_TEST
    return Secret::Identifier(QStringLiteral("FelisTTRSS-test/account-") + id, QString(),
#else
    return Secret::Identifier(QStringLiteral("FelisTTRSS/account-") + id, QString(),
#endif
                              QStringLiteral("org.sailfishos.secrets.plugin.storage.sqlite"));
}

static bool validCredentialId(const QString &id) {
    return !id.isEmpty() && !QUuid(id).isNull() &&
            QUuid(id).toString() == id;
}

QByteArray Settings::credentialPayload(const QString &server, const QString &user,
                                      const QString &password, const QString &httpUser,
                                      const QString &httpPassword) const {
    QJsonObject obj;
    obj.insert("format", 1);
    obj.insert("server", server);
    obj.insert("user", user);
    obj.insert("password", password);
    obj.insert("httpUser", httpUser);
    obj.insert("httpPassword", httpPassword);
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

bool Settings::applyCredential(const QByteArray &payload) {
    QJsonParseError error;
    const auto obj = QJsonDocument::fromJson(payload, &error).object();
    if (error.error != QJsonParseError::NoError || obj.value("format").toInt() != 1)
        return false;
    for (const auto &key : {"server", "user", "password", "httpUser", "httpPassword"}) {
        if (!obj.value(QLatin1String(key)).isString())
            return false;
    }
    _servername = obj.value("server").toString();
    _username = obj.value("user").toString();
    _password = obj.value("password").toString();
    _httpauthuser = obj.value("httpUser").toString();
    _httpauthpasswd = obj.value("httpPassword").toString();
    emit servernameChanged();
    emit usernameChanged();
    emit passwordChanged();
    emit httpauthUsernameChanged();
    emit httpauthPasswordChanged();
    return true;
}

void Settings::readCredential(const QString &id, std::function<void(bool, const QByteArray &)> done) {
    auto *r = new StoredSecretRequest(this);
    r->setManager(&m_secretManager);
    r->setIdentifier(credentialIdentifier(id));
    r->setUserInteractionMode(SecretManager::SystemInteraction);
    connect(r, &Request::statusChanged, this, [r, done]() {
        if (r->status() != Request::Finished)
            return;
        const bool ok = r->result().code() == Result::Succeeded;
        const QByteArray data = ok ? r->secret().data() : QByteArray();
        r->deleteLater();
        done(ok, data);
    });
    r->startRequest();
}

void Settings::deleteCredential(const QString &id, std::function<void(bool)> done) {
    auto *r = new DeleteSecretRequest(this);
    r->setManager(&m_secretManager);
    r->setIdentifier(credentialIdentifier(id));
    r->setUserInteractionMode(SecretManager::SystemInteraction);
    connect(r, &Request::statusChanged, this, [r, done]() {
        if (r->status() != Request::Finished)
            return;
        const bool ok = r->result().code() == Result::Succeeded ||
                r->result().errorCode() == Result::InvalidSecretError;
        r->deleteLater();
        done(ok);
    });
    r->startRequest();
}

void Settings::cleanupCredential(const QString &key, std::function<void(bool)> done) {
    const QString id = m_settings->value(key).toString();
    if (id.isEmpty()) {
        done(true);
        return;
    }
    if (!validCredentialId(id) || id == m_settings->value("activeCredentialId").toString()) {
        done(false);
        return;
    }
    deleteCredential(id, [this, key, done](bool ok) {
        if (!ok) {
            done(false);
            return;
        }
        m_settings->remove(key);
        done(syncCredentialConfig());
    });
}

void Settings::loadCredentials() {
    if (m_credentialsBusy)
        return;
    if (m_credentialConfigFailed) {
        credentialState(false, false, tr("Configuration error. Restart the app."));
        return;
    }
    credentialState(false, true);
    if (!syncCredentialConfig()) {
        credentialState(false, false, tr("Cannot protect application configuration."));
        return;
    }
    cleanupCredential("pendingCredentialId", [this](bool ok) {
        if (!ok) {
            credentialState(false, false, tr("Secure storage cleanup failed. Retry."));
            return;
        }
        cleanupCredential("retiredCredentialId", [this](bool clean) {
            if (!clean) {
                credentialState(false, false, tr("Secure storage cleanup failed. Retry."));
                return;
            }
            loadActiveCredential();
        });
    });
}

void Settings::loadActiveCredential() {
    const QString id = m_settings->value("activeCredentialId").toString();
    if (!id.isEmpty()) {
        if (!validCredentialId(id)) {
            credentialState(false, false, tr("Invalid secure storage reference."));
            return;
        }
        readCredential(id, [this](bool ok, const QByteArray &payload) {
            if (!ok || !applyCredential(payload)) {
                credentialState(false, false, tr("Cannot read secure login. Retry."));
                return;
            }
            // An old configuration must never override a verified active secret.
            for (const auto &key : {"servername", "username", "password", "httpauthusername", "httpauthpassword"})
                m_settings->remove(QLatin1String(key));
            if (!syncCredentialConfig()) {
                credentialState(false, false, tr("Cannot remove old login data."));
                return;
            }
            credentialState(true, false);
        });
        return;
    }

    // Legacy migration: do not expose login data or attempt network access
    // until the new secret is stored, read back and configuration is committed.
    const QString server = m_settings->value("servername", "https://").toString();
    const QString user = m_settings->value("username").toString();
    const QString password = m_settings->value("password").toString();
    const QString httpUser = m_settings->value("httpauthusername").toString();
    const QString httpPassword = m_settings->value("httpauthpassword").toString();
    const QByteArray payload = credentialPayload(server, user, password, httpUser, httpPassword);
    if (user.isEmpty() && password.isEmpty() && httpUser.isEmpty() && httpPassword.isEmpty()) {
        // No account yet. Remove even empty legacy fields and a server-only
        // value from persistent settings; retain the address only for this run.
        for (const auto &key : {"servername", "username", "password", "httpauthusername", "httpauthpassword"})
            m_settings->remove(QLatin1String(key));
        if (!syncCredentialConfig() || !applyCredential(payload)) {
            credentialState(false, false, tr("Cannot remove old login data."));
            return;
        }
        credentialState(true, false);
        return;
    }
    storeCredential(payload);
}

void Settings::saveCredentials(const QString &server, const QString &user,
                               const QString &password, const QString &httpUser,
                               const QString &httpPassword) {
    if (m_credentialsBusy || !m_credentialsReady)
        return;
    if (QMLUtils::instance()->apiUrl(server).isEmpty() || user.isEmpty() || password.isEmpty() ||
            (httpUser.isEmpty() != httpPassword.isEmpty()) || httpUser.contains(QLatin1Char(':'))) {
        credentialState(true, false, tr("Invalid login details."));
        return;
    }
    if (server == _servername && user == _username && password == _password &&
            httpUser == _httpauthuser && httpPassword == _httpauthpasswd)
        return;
    credentialState(false, true);
    storeCredential(credentialPayload(server, user, password, httpUser, httpPassword));
}

void Settings::storeCredential(const QByteArray &payload) {
    const QString oldId = m_settings->value("activeCredentialId").toString();
    const QString id = QUuid::createUuid().toString();
    m_settings->setValue("pendingCredentialId", id);
    if (!syncCredentialConfig()) {
        credentialState(false, false, tr("Cannot prepare secure login storage. Restart the app."));
        return;
    }
    auto *r = new StoreSecretRequest(this);
    r->setManager(&m_secretManager);
    Secret secret(credentialIdentifier(id));
    secret.setType(Secret::TypeBlob);
    secret.setData(payload);
    r->setSecretStorageType(StoreSecretRequest::StandaloneDeviceLockSecret);
    r->setDeviceLockUnlockSemantic(SecretManager::DeviceLockKeepUnlocked);
    r->setAccessControlMode(SecretManager::OwnerOnlyMode);
    r->setEncryptionPluginName(QStringLiteral("org.sailfishos.secrets.plugin.encryption.openssl"));
    r->setUserInteractionMode(SecretManager::SystemInteraction);
    r->setSecret(secret);
    connect(r, &Request::statusChanged, this, [this, r, id, oldId, payload]() {
        if (r->status() != Request::Finished)
            return;
        const bool ok = r->result().code() == Result::Succeeded;
        r->deleteLater();
        if (!ok) {
            credentialState(false, false, tr("Cannot store secure login. Retry."));
            return;
        }
        readCredential(id, [this, id, oldId, payload](bool verified, const QByteArray &stored) {
            if (!verified || stored != payload) {
                credentialState(false, false, tr("Secure login verification failed. Retry."));
                return;
            }
            // QSettings atomic sync publishes the new ID and removes the old
            // plaintext in one transaction. Never delete the old secret first.
            m_settings->setValue("activeCredentialId", id);
            m_settings->remove("pendingCredentialId");
            if (!oldId.isEmpty())
                m_settings->setValue("retiredCredentialId", oldId);
            for (const auto &key : {"servername", "username", "password", "httpauthusername", "httpauthpassword"})
                m_settings->remove(QLatin1String(key));
            if (!syncCredentialConfig()) {
                // In-memory QSettings may now differ from disk. Do not retry
                // cleanup in this process or delete either secret.
                m_credentialConfigFailed = true;
                credentialState(false, false, tr("Cannot commit secure login. Restart the app."));
                return;
            }
            cleanupCredential("retiredCredentialId", [this, payload](bool clean) {
                if (!clean || !applyCredential(payload)) {
                    credentialState(false, false, tr("Secure login cleanup failed. Retry."));
                    return;
                }
                credentialState(true, false);
            });
        });
    });
    r->startRequest();
}

// Startup
void Settings::setAutologin(bool autologin) {
    if (_autologin != autologin) {
        _autologin = autologin;
        m_settings->setValue("autologin", _autologin);
        emit autologinChanged();
    }
}

void Settings::setUseAutologin(bool useAutologin) {
    if (_useAutologin != useAutologin) {
        _useAutologin = useAutologin;
        m_settings->setValue("useAutologin", _useAutologin);
        emit useAutologinChanged();
    }
}

void Settings::setUseAllFeedsOnStartup(bool useAllFeedsOnStartup) {
    if (_useAllFeedsOnStartup != useAllFeedsOnStartup) {
        _useAllFeedsOnStartup = useAllFeedsOnStartup;
        m_settings->setValue("useAllFeedsOnStartup", _useAllFeedsOnStartup);
        emit useAllFeedsOnStartupChanged();
    }
}

void Settings::setStartpage(int index) {
    if (_startpage != index) {
        _startpage = index;
        m_settings->setValue("startpage", _startpage);
        emit startpageChanged();
    }
}

// Feeds
void Settings::setDisplayIcons(bool displayIcons) {
    if (_displayIcons != displayIcons) {
        _displayIcons = displayIcons;
        m_settings->setValue("displayIcons", _displayIcons);
        emit displayIconsChanged();
    }
}

void Settings::setWhiteBackgroundOnIcons(bool whiteBackgroundOnIcons) {
    if (_whiteBackgroundOnIcons != whiteBackgroundOnIcons) {
        _whiteBackgroundOnIcons = whiteBackgroundOnIcons;
        m_settings->setValue("whiteBackgroundOnIcons", _whiteBackgroundOnIcons);
        emit whiteBackgroundOnIconsChanged();
    }
}

// Item List
void Settings::setFeeditemsOrder(int feeditemsOrder) {
    if (_feeditemsOrder != feeditemsOrder) {
        _feeditemsOrder = feeditemsOrder;
        m_settings->setValue("feeditemsOrder", _feeditemsOrder);
        emit feeditemsOrderChanged();
    }
}

void Settings::setLengthOfTitle(int lengthOfTitle) {
    if (_lengthOfTitle != lengthOfTitle) {
        _lengthOfTitle = lengthOfTitle;
        m_settings->setValue("lengthOfTitle", _lengthOfTitle);
        emit lengthOfTitleChanged();
    }
}

void Settings::setShowExcerpt(bool showExcerpt) {
    if (_showExcerpt != showExcerpt) {
        _showExcerpt = showExcerpt;
        m_settings->setValue("showExcerpt", _showExcerpt);
        emit showExcerptChanged();
    }
}

void Settings::setLengthOfExcerpt(int lengthOfExcerpt) {
    if (_lengthOfExcerpt != lengthOfExcerpt) {
        _lengthOfExcerpt = lengthOfExcerpt;
        m_settings->setValue("lengthOfExcerpt", _lengthOfExcerpt);
        emit lengthOfExcerptChanged();
    }
}

void Settings::setDisplayLabels(bool displayLabels) {
    if (_displayLabels != displayLabels) {
        _displayLabels = displayLabels;
        m_settings->setValue("displayLabels", _displayLabels);
        emit displayLabelsChanged();
    }
}

void Settings::setShowNote(bool showNote) {
    if (_showNote != showNote) {
        _showNote = showNote;
        m_settings->setValue("showNote", _showNote);
        emit showNoteChanged();
    }
}

void Settings::setLengthOfNote(int lengthOfNote) {
    if (_lengthOfNote != lengthOfNote) {
        _lengthOfNote = lengthOfNote;
        m_settings->setValue("lengthOfNote", _lengthOfNote);
        emit lengthOfNoteChanged();
    }
}

// Items
void Settings::setAutoMarkRead(bool autoMarkRead) {
    if (_autoMarkRead != autoMarkRead) {
        _autoMarkRead = autoMarkRead;
        m_settings->setValue("autoMarkRead", _autoMarkRead);
        emit autoMarkReadChanged();
    }
}

void Settings::setDisplayImages(bool displayImages) {
    if (_displayImages != displayImages) {
        _displayImages = displayImages;
        m_settings->setValue("displayImages", _displayImages);
        emit displayImagesChanged();
    }
}

void Settings::setStripInvisibleImg(bool stripInvisibleImg) {
    if (_stripInvisibleImg != stripInvisibleImg) {
        _stripInvisibleImg = stripInvisibleImg;
        m_settings->setValue("stripInvisibleImg", _stripInvisibleImg);
        emit stripInvisibleImgChanged();
    }
}

void Settings::setWebviewFontSize(int webviewFontSize) {
    if (_webviewFontSize != webviewFontSize) {
        _webviewFontSize = webviewFontSize;
        m_settings->setValue("webviewFontSize", _webviewFontSize);
        emit webviewFontSizeChanged();
    }
}

// Harmattan
void Settings::setWhiteTheme(bool whiteTheme) {
    if (_whiteTheme != whiteTheme) {
        _whiteTheme = whiteTheme;
        m_settings->setValue("whiteTheme", _whiteTheme);
        emit whiteThemeChanged();
    }
}

// Other
void Settings::setShowAll(bool showAll) {
    if (_showAll != showAll) {
        _showAll = showAll;
        m_settings->setValue("showAll", _showAll);
        emit showAllChanged();
    }
}

QString Settings::settingFile() const {
  QString config = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
  QString file = config + QDir::separator() +
                 QCoreApplication::organizationName() + QDir::separator() +
                 QCoreApplication::applicationName()  + QDir::separator() +
                 QCoreApplication::applicationName() + ".conf";
  return file;
}

Settings::Settings(QObject *parent) :
    QObject(parent),
    m_settings(new QSettings(settingFile(), QSettings::NativeFormat)) {

    // Restrict legacy storage before reading or rewriting it.
    if (restrictConfig()) {
        m_settings->remove("ignoreSSLErrors");
        m_settings->remove("minSSLVersion");
        syncCredentialConfig();
    } else {
        m_credentialConfigFailed = true;
    }

    // Startup
    _autologin = m_settings->value("autologin", false).toBool();
    _useAutologin = m_settings->value("useAutologin", true).toBool();
    _useAllFeedsOnStartup = m_settings->value("useAllFeedsOnStartup", false).toBool();
    _startpage = m_settings->value("startpage", _useAllFeedsOnStartup ? 1 : 0).toInt();

    // Feeds
    _displayIcons = m_settings->value("displayIcons", true).toBool();
    _whiteBackgroundOnIcons = m_settings->value("whiteBackgroundOnIcons", true).toBool();

    // Item List
    _feeditemsOrder = m_settings->value("feeditemsOrder", 0).toInt();
    _lengthOfTitle = m_settings->value("lengthOfTitle", 2).toInt();
    _showExcerpt = m_settings->value("showExcerpt", true).toBool();
    _lengthOfExcerpt = m_settings->value("lengthOfExcerpt", 2).toInt();
    _displayLabels = m_settings->value("displayLabels", true).toBool();
    _showNote = m_settings->value("showNote", true).toBool();
    _lengthOfNote = m_settings->value("lengthOfNote", 2).toInt();

    // Items
    _autoMarkRead = m_settings->value("autoMarkRead", true).toBool();
    _displayImages = m_settings->value("displayImages", true).toBool();
    _stripInvisibleImg = m_settings->value("stripInvisibleImg", false).toBool();
#if defined(Q_OS_UBUNTU_TOUCH)
    _webviewFontSize = m_settings->value("webviewFontSize", 2).toInt();
#else
    _webviewFontSize = m_settings->value("webviewFontSize", 22).toInt();
#endif

    // Harmattan
    _whiteTheme = m_settings->value("whiteTheme", true).toBool();

    // Browser
    _browserClearDataOnNextStart = m_settings->value("browserClearDataOnNextStart", false).toBool();
    _browserTextZoomPercent = m_settings->value("browserTextZoomPercent", 100).toInt();
    if (_browserTextZoomPercent != 100 && _browserTextZoomPercent != 125 &&
            _browserTextZoomPercent != 150 && _browserTextZoomPercent != 175)
        _browserTextZoomPercent = 100;

    // Other
    _showAll = m_settings->value("showAll", false).toBool();
    _servername = QStringLiteral("https://");
}
