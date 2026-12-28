// DocumentIo, part: atomic save. save() builds the file next to the target, checks it,
// flushes it to disk and renames it over the target, keeping a .bak.
// Moved verbatim from DocumentIo.cpp (1.35.2); no behaviour change.
#include "DocumentIo.hpp"
#include "Annotations.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"
#include "ParagraphStyles.hpp"
#include "Scripts.hpp"
#include "StyleFonts.hpp"
#include "Alignment.hpp"
#include "OdfXml.hpp"
#include "ZipPackage.hpp"
#include <algorithm>

#include <QStringView>

#include <QDir>
#include <cctype>
#include <QImage>
#include <QBuffer>
#include <QFile>
#include <QMap>
#include <QHash>
#include <QIODevice>
#include <QFileInfo>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QGuiApplication>
#include <QStringDecoder>
#include <QVariant>

#include <memory>
#include <atomic>
#include <QList>
#include <QTextBlock>
#include <QStringList>
#include <QBrush>
#include <QColor>
#include <QTextTableFormat>
#include <QTextTable>
#include <QTextFrame>
#include <QXmlStreamReader>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <cstdio>
#include <sys/stat.h>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <QSet>
#include <QTextList>
#include <QTextFragment>
#include <QUrl>
#include <cmath>
#include <functional>
#include <QtGlobal>

#include "DocumentIoInternal.hpp"

namespace DocumentIo {

// A cheap sanity check of the finished temp file before it replaces anything.
bool verifyWritten(const QString &path, Format format, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("Could not read back the saved file.");
        }
        return false;
    }
    if (format == Format::Odt) {
        // A zip package whose first member is the stored "mimetype".
        const QByteArray head = f.read(4);
        if (head != QByteArrayLiteral("PK\x03\x04")) {
            if (error) {
                *error = QStringLiteral("The saved ODT is not a valid package.");
            }
            return false;
        }
    } else if (format == Format::Rtf && !f.read(5).startsWith("{\\rtf")) {
        if (error) {
            *error = QStringLiteral("The saved RTF is not valid.");
        }
        return false;
    }
    return true;
}

std::atomic<int> g_syncs{0};
std::atomic<bool> g_failSyncs{false};

// Flushes a file's data (or a folder's entries) to the disk itself, so that
// after a power cut the renamed file has its contents, not zero bytes
// (1.24.1). On macOS fsync() only reaches the drive's cache: F_FULLFSYNC
// goes further, falling back to fsync() where the file system lacks it.
bool syncToDisk(const QString &path, bool directory)
{
    if (g_failSyncs) {
        return false;
    }
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC | (directory ? O_DIRECTORY : 0));
    if (fd < 0) {
        return false;
    }
    int r = -1;
#ifdef F_FULLFSYNC
    r = ::fcntl(fd, F_FULLFSYNC);
#endif
    if (r == -1) {
        do {
            r = ::fsync(fd);
        } while (r == -1 && errno == EINTR);
    }
    ::close(fd);
    if (r == 0) {
        ++g_syncs;
    }
    return r == 0;
}


namespace Testing {
int diskSyncs()
{
    return g_syncs;
}
void setFailDiskSyncs(bool fail)
{
    g_failSyncs = fail;
}
} // namespace Testing

QString backupPath(const QString &path)
{
    return path + QStringLiteral(".bak");
}


bool save(QTextDocument *doc, const QString &path, Format format, QString *error)
{
    return save(doc, path, format, error, SavePatch());
}

bool save(QTextDocument *doc, const QString &path, Format format, QString *error, const SavePatch &patch)
{
    return save(doc, path, format, error, patch, true);
}

bool save(QTextDocument *doc, const QString &path, Format format, QString *error, const SavePatch &patch,
          bool keepBackup)
{
    auto fail = [&](const QString &msg) {
        if (error) {
            *error = msg;
        }
        return false;
    };
    if (!doc) {
        return fail(QStringLiteral("No document."));
    }
    if (format == Format::Unknown) {
        format = Format::Odt;
    }
    const QFileInfo target(path);
    // Saving through a symlink replaces the file it points to, not the link.
    const QString finalPath = target.isSymLink() ? target.symLinkTarget() : target.absoluteFilePath();
    const QFileInfo info(finalPath);
    if (info.exists() && !info.isFile()) {
        return fail(QStringLiteral("%1 is not a file.").arg(path));
    }

    // A unique temp file in the same directory, so the final rename is atomic
    // (same file system). QTemporaryFile only reserves the name; the writers
    // below truncate it.
    QString tempPath;
    {
        QTemporaryFile reserve(info.absolutePath() + QStringLiteral("/.") + info.fileName()
                               + QStringLiteral(".XXXXXX.tmp"));
        reserve.setAutoRemove(false);
        if (!reserve.open()) {
            return fail(QStringLiteral("Could not write %1: cannot create a file in %2.")
                            .arg(path, QDir::toNativeSeparators(info.absolutePath())));
        }
        tempPath = reserve.fileName();
    }
    struct TempGuard {
        QString path;
        ~TempGuard()
        {
            if (!path.isEmpty()) {
                QFile::remove(path);
            }
        }
    } guard{tempPath};

    QString stepError;
    if (!writeFormat(doc, tempPath, format, &stepError)) {
        return fail(stepError.isEmpty() ? QStringLiteral("Could not write %1.").arg(path) : stepError);
    }
    if (patch && !patch(tempPath, &stepError)) {
        return fail(stepError.isEmpty() ? QStringLiteral("Could not finish %1.").arg(path) : stepError);
    }
    if (!verifyWritten(tempPath, format, &stepError)) {
        return fail(stepError);
    }

    if (!info.exists()) {
        // QTemporaryFile creates 0600; a new document gets the usual mode
        // (0666 less the umask), as QFile would have given it.
        const mode_t mask = ::umask(0);
        ::umask(mask);
        ::chmod(QFile::encodeName(tempPath).constData(), 0666 & ~mask);
    }
    // The new file's bytes reach the disk before the rename can make it the
    // document: otherwise a power cut can leave the rename without the data.
    if (!syncToDisk(tempPath, false)) {
        return fail(QStringLiteral("Could not save %1: the saved data could not be flushed to the disk.").arg(path));
    }
    if (info.exists() && keepBackup) {
        // Keep the replaced file's permissions, and a backup of it.
        QFile::setPermissions(tempPath, QFile::permissions(finalPath));
        const QString bak = backupPath(finalPath);
        const QString bakTemp = tempPath + QStringLiteral(".bak");
        QFile::remove(bakTemp);
        if (!QFile::copy(finalPath, bakTemp)) {
            QFile::remove(bakTemp);
            return fail(QStringLiteral("Could not save %1: the backup %2 could not be written.")
                            .arg(path, QFileInfo(bak).fileName()));
        }
        if (!syncToDisk(bakTemp, false)
            || std::rename(QFile::encodeName(bakTemp).constData(), QFile::encodeName(bak).constData()) != 0) {
            QFile::remove(bakTemp);
            return fail(QStringLiteral("Could not save %1: the backup %2 could not be written.")
                            .arg(path, QFileInfo(bak).fileName()));
        }
    }
    // POSIX rename() replaces the target atomically: readers see the old file
    // or the new one, never a partial one.
    if (std::rename(QFile::encodeName(tempPath).constData(), QFile::encodeName(finalPath).constData()) != 0) {
        return fail(QStringLiteral("Could not replace %1 with the saved file.").arg(path));
    }
    guard.path.clear();
    // And the folder, so the rename itself is on the disk. The file is saved
    // whatever happens here (best effort: some file systems refuse a sync of
    // a folder).
    syncToDisk(info.absolutePath(), true);
    return true;
}


} // namespace DocumentIo
