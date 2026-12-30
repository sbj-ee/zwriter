#pragma once

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QUrl>

// Picture links in Markdown name files, and the text may come from someone
// else. Only ordinary files of a sensible size are read: /dev/zero never ends
// and a named pipe blocks for ever.
namespace LocalPictures {

constexpr qint64 kMaxBytes = 100ll << 20;

// The file `link` names, relative to the first of `folders` that has it, or an
// empty string. With `inside`, the file must be in that folder once symbolic
// links are followed.
inline QString resolve(const QUrl &link, const QStringList &folders, const QString &inside = QString())
{
    if (!link.isLocalFile() && !link.scheme().isEmpty()) {
        return {};
    }
    const QString path = link.isLocalFile() ? link.toLocalFile() : link.path(QUrl::FullyDecoded);
    if (path.isEmpty()) {
        return {};
    }
    const QStringList bases = QDir::isAbsolutePath(path) ? QStringList{QString()} : folders;
    for (const QString &base : bases) {
        const QFileInfo info(base.isEmpty() ? path : QDir(base).filePath(path));
        if (!info.isFile() || info.size() > kMaxBytes) {
            continue;
        }
        const QString file = info.canonicalFilePath();
        if (!inside.isEmpty()) {
            const QString root = QFileInfo(inside).canonicalFilePath();
            if (root.isEmpty() || !file.startsWith(root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/'))) {
                continue;
            }
        }
        return file;
    }
    return {};
}

} // namespace LocalPictures
