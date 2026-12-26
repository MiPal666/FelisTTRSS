// FelisTTRSS opt-in lifecycle trace; GPL-2.0-or-later.
// Fixed event names and integer fields only; never pass user or network text.
#ifndef FELIS_LIFECYCLE_TRACE_HH
#define FELIS_LIFECYCLE_TRACE_HH
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QUuid>
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

namespace FelisTrace {
inline void event(const char *name, int a = -1, int b = -1, int c = -1)
{
    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QFileInfo dir(root);
    if (root.isEmpty() || !dir.isDir() || dir.isSymLink()
            || dir.canonicalFilePath() != QDir::cleanPath(root))
        return;
    const QFileInfo enabled(root + QStringLiteral("/lifecycle-trace.enabled"));
    if (!enabled.isFile() || enabled.isSymLink() || enabled.ownerId() != ::geteuid())
        return;
    static const QByteArray run = QUuid::createUuid().toString().toLatin1();
    const QByteArray line = QDateTime::currentDateTimeUtc()
        .toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'")).toLatin1()
        + " run=" + run + " pid=" + QByteArray::number(QCoreApplication::applicationPid())
        + " " + name + " " + QByteArray::number(a) + " "
        + QByteArray::number(b) + " " + QByteArray::number(c) + "\n";
    const QByteArray path = QFile::encodeName(root + QStringLiteral("/felisttrss-lifecycle.log"));
    const int fd = ::open(path.constData(), O_WRONLY | O_CREAT | O_APPEND |
                          O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (fd < 0)
        return;
    struct stat st;
    // Do not block GUI/network threads on another writer.
    if (::flock(fd, LOCK_EX | LOCK_NB) == 0 && ::fstat(fd, &st) == 0
            && S_ISREG(st.st_mode) && st.st_uid == ::geteuid() && st.st_nlink == 1
            && ::fchmod(fd, 0600) == 0) {
        const off_t limit = 1024 * 1024;
        if (st.st_size <= limit - line.size() || ::ftruncate(fd, 0) == 0) {
            // At the limit start a fresh log. No unbounded backups.
            int pos = 0;
            while (pos < line.size()) {
                const ssize_t n = ::write(fd, line.constData() + pos, line.size() - pos);
                if (n < 0 && errno == EINTR)
                    continue;
                if (n <= 0)
                    break;
                pos += int(n);
            }
        }
    }
    ::close(fd);
}
}
#endif
