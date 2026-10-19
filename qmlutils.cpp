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

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTextStream>

#if defined(SHAREUI)
#include <MDataUri>
#include <maemo-meegotouch-interfaces/shareuiinterface.h>
#endif

QScopedPointer<QMLUtils> QMLUtils::m_instance(0);

namespace {

const qint64 MAX_DIAGNOSTIC_LOG_SIZE = 1024 * 1024;
const int FAILED_STARTS_BEFORE_RECOVERY = 3;

QString appDataPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString startupGuardPath()
{
    return appDataPath() + QDir::separator() + QStringLiteral("__FELISTTRSS_STARTUP_GUARD__");
}

QString startupFailureCountPath()
{
    return appDataPath() + QDir::separator() + QStringLiteral("__FELISTTRSS_STARTUP_FAILURES__");
}

QString diagnosticLogPath()
{
    return appDataPath() + QDir::separator() + QStringLiteral("felisttrss-debug.log");
}

QString webEnginePrefsMarkerPath()
{
    return appDataPath() + QDir::separator() + QStringLiteral("__PREFS_WRITTEN__");
}

QString webEngineProfilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
            + QDir::separator() + QStringLiteral(".mozilla");
}

void rotateDiagnosticLogIfNeeded()
{
    const QString path = diagnosticLogPath();
    QFileInfo info(path);
    if (!info.exists() || info.size() < MAX_DIAGNOSTIC_LOG_SIZE)
        return;

    const QString oldPath = path + QStringLiteral(".1");
    QFile::remove(oldPath);
    QFile::rename(path, oldPath);
}

void appendDiagnosticLine(const QString &message)
{
    QDir().mkpath(appDataPath());
    rotateDiagnosticLogIfNeeded();

    QFile file(diagnosticLogPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;

    QTextStream stream(&file);
    stream << QDateTime::currentDateTime().toString(Qt::ISODate)
           << " pid=" << QCoreApplication::applicationPid()
           << " " << message << "\n";
}

int readStartupFailureCount()
{
    QFile file(startupFailureCountPath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;

    bool ok = false;
    const int value = QString::fromUtf8(file.readAll()).trimmed().toInt(&ok);
    return ok ? value : 0;
}

void writeStartupFailureCount(int count)
{
    QFile file(startupFailureCountPath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        file.write(QByteArray::number(count));
        file.write("\n");
    }
}

QString profileTopLevelSummary(const QString &profilePath)
{
    QDir dir(profilePath);
    if (!dir.exists())
        return QStringLiteral("<missing>");

    QStringList entries = dir.entryList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                                        QDir::Name);
    const int originalCount = entries.count();
    if (entries.count() > 20)
        entries = entries.mid(0, 20);

    QString result = entries.join(QStringLiteral(","));
    if (originalCount > entries.count())
        result += QStringLiteral(",...(%1 total)").arg(originalCount);
    return result;
}

bool moveProfileAside(const QString &profilePath, QString *backupPath)
{
    QFileInfo info(profilePath);
    if (!info.exists())
        return true;

    const QString suffix = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss"));
    const QString backupName = QStringLiteral(".mozilla.recovery-") + suffix;
    QDir parent(info.absolutePath());

    if (!parent.rename(info.fileName(), backupName))
        return false;

    if (backupPath)
        *backupPath = info.absolutePath() + QDir::separator() + backupName;
    return true;
}

}

QMLUtils::QMLUtils(QObject *parent) : QObject(parent) {
}

QMLUtils *QMLUtils::instance() {
    if (m_instance.isNull())
        m_instance.reset(new QMLUtils);

    return m_instance.data();
}

void QMLUtils::logDiagnostic(const QString &message)
{
    appendDiagnosticLine(message);
}

void QMLUtils::prepareWebEngineProfileRecovery()
{
    const QString dataPath = appDataPath();
    QDir().mkpath(dataPath);

    const QString guardPath = startupGuardPath();
    const QString prefsPath = webEnginePrefsMarkerPath();
    const QString profilePath = webEngineProfilePath();

    const bool previousStartupFailed = QFile::exists(guardPath);
    const bool prefsExists = QFile::exists(prefsPath);
    const bool profileExists = QDir(profilePath).exists();
    const bool prefsWithoutProfile = prefsExists && !profileExists;

    int failedStarts = previousStartupFailed ? readStartupFailureCount() + 1 : 0;
    writeStartupFailureCount(failedStarts);

    appendDiagnosticLine(QStringLiteral("===== FelisTTRSS start version=%1 Qt=%2 =====")
                         .arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion())));
    appendDiagnosticLine(QStringLiteral("paths appData=%1 cache=%2 profile=%3")
                         .arg(dataPath,
                              QStandardPaths::writableLocation(QStandardPaths::CacheLocation),
                              profilePath));
    appendDiagnosticLine(QStringLiteral("startup-state previousFailed=%1 failedStarts=%2 prefsMarker=%3 profile=%4")
                         .arg(previousStartupFailed ? 1 : 0)
                         .arg(failedStarts)
                         .arg(prefsExists ? 1 : 0)
                         .arg(profileExists ? 1 : 0));
    appendDiagnosticLine(QStringLiteral("profile-top-level=%1").arg(profileTopLevelSummary(profilePath)));

    bool shouldRecover = false;
    QString reason;
    if (prefsWithoutProfile) {
        shouldRecover = true;
        reason = QStringLiteral("prefs-marker-without-profile");
    } else if (previousStartupFailed && failedStarts >= FAILED_STARTS_BEFORE_RECOVERY) {
        shouldRecover = true;
        reason = QStringLiteral("three-consecutive-incomplete-startups");
    }

    if (shouldRecover) {
        appendDiagnosticLine(QStringLiteral("recovery requested reason=%1").arg(reason));

        QString backupPath;
        const bool moved = moveProfileAside(profilePath, &backupPath);
        if (moved) {
            if (!backupPath.isEmpty())
                appendDiagnosticLine(QStringLiteral("profile moved aside to %1").arg(backupPath));

            if (QFile::exists(prefsPath)) {
                if (QFile::remove(prefsPath))
                    appendDiagnosticLine(QStringLiteral("removed WebEngine prefs marker"));
                else
                    appendDiagnosticLine(QStringLiteral("ERROR could not remove WebEngine prefs marker %1").arg(prefsPath));
            }
            QFile::remove(startupFailureCountPath());
            failedStarts = 0;
        } else {
            appendDiagnosticLine(QStringLiteral("ERROR could not move WebEngine profile aside; leaving profile and prefs untouched"));
        }
    }

    QFile guard(guardPath);
    if (guard.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream stream(&guard);
        stream << QDateTime::currentDateTime().toString(Qt::ISODate)
               << " pid=" << QCoreApplication::applicationPid() << "\n";
        appendDiagnosticLine(QStringLiteral("startup guard armed"));
    } else {
        appendDiagnosticLine(QStringLiteral("ERROR could not create startup guard %1").arg(guardPath));
        qWarning() << "FelisTTRSS: could not create startup guard" << guardPath;
    }
}

void QMLUtils::markStartupSuccessful()
{
    const QString guardPath = startupGuardPath();
    if (QFile::exists(guardPath) && !QFile::remove(guardPath)) {
        appendDiagnosticLine(QStringLiteral("ERROR could not clear startup guard %1").arg(guardPath));
        qWarning() << "FelisTTRSS: could not clear startup guard" << guardPath;
        return;
    }

    QFile::remove(startupFailureCountPath());
    appendDiagnosticLine(QStringLiteral("startup healthy; guard and failure counter cleared"));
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
