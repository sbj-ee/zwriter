// Shared by the DocumentIo*.cpp / *Io.cpp / AtomicFile.cpp translation units
// (not a public header). The public API is DocumentIo.hpp.
#pragma once

#include "DocumentIo.hpp"
#include "ZipPackage.hpp"

#include <QByteArray>
#include <QFont>
#include <QHash>
#include <QString>
#include <QStringView>

class QTextDocument;
class QTextFrame;

namespace DocumentIo {

// DocumentIo.cpp: shared helpers and the per-format writer.
QString htmlEscaped(QStringView text);
bool writeFormat(QTextDocument *doc, const QString &path, Format format, QString *error);

// RtfIo.cpp
QString rtfToHtml(const QByteArray &rtf, QHash<QString, QByteArray> *pictures = nullptr);
QString documentToRtf(const QTextDocument *doc);

// OdtIo.cpp
bool loadOdt(QTextDocument *doc, const QString &path, QString *error);
void restyleTables(QTextFrame *frame);
void normaliseImportedBlocks(QTextDocument *doc);
bool patchOdtContent(QTextDocument *doc, ZipPackage::Package &pkg, QString *error,
                     const QTextDocument *source = nullptr);
void scaleTabs(QTextDocument *doc);
void spellOutDefaultFamilies(QTextDocument *doc, const QFont &defaultFont);
bool restoreOriginalPictures(QTextDocument *doc, ZipPackage::Package &pkg, QString *error);

// MarkdownIo.cpp
void loadMarkdownBytes(QTextDocument *doc, const QByteArray &bytes);
// Kept on the QTextDocument between load() and save() of a Markdown file (bool).
inline constexpr const char *kMarkdownBomProperty = "zwriter_markdownBom";

} // namespace DocumentIo
