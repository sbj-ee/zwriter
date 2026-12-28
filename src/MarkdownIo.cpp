// DocumentIo, part: Markdown. Byte-faithful plain-text load/save of .md files.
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

// Kept on the QTextDocument between load() and save() of a Markdown file.
constexpr const char *kMarkdownEolProperty = "zwriter_markdownEol"; // "\n" or "\r\n"
constexpr const char *kMarkdownLossyProperty = "zwriter_markdownLossy"; // bool

void loadMarkdownBytes(QTextDocument *doc, const QByteArray &bytes)
{
    QByteArray body = bytes;
    const bool bom = body.startsWith("\xEF\xBB\xBF");
    if (bom) {
        body.remove(0, 3);
    }
    QStringDecoder decode(QStringDecoder::Utf8);
    QString text = decode(body);
    const bool invalidUtf8 = decode.hasError();
    // One line-ending style per file, taken from its first line break.
    const qsizetype firstLf = text.indexOf(QLatin1Char('\n'));
    const bool crlf = firstLf > 0 && text.at(firstLf - 1) == QLatin1Char('\r');
    // Lone CRs, or LF and CRLF mixed, come back in the file's one style;
    // invalid UTF-8 comes back as U+FFFD.
    const qsizetype crlfCount = text.count(QStringLiteral("\r\n"));
    const bool mixed = (crlf && crlfCount != text.count(QLatin1Char('\n')))
        || text.count(QLatin1Char('\r')) != crlfCount || (!crlf && crlfCount > 0);
    const bool lossy = invalidUtf8 || mixed;
    if (crlf) {
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    }
    doc->setPlainText(text);
    doc->setProperty(kMarkdownLossyProperty, lossy);
    doc->setProperty(kMarkdownEolProperty, crlf ? QStringLiteral("\r\n") : QStringLiteral("\n"));
    doc->setProperty(kMarkdownBomProperty, bom);
    doc->clearUndoRedoStacks();
    doc->setModified(false);
}



void resetMarkdownFileFormat(QTextDocument *doc)
{
    if (doc) {
        doc->setProperty(kMarkdownEolProperty, QStringLiteral("\n"));
        doc->setProperty(kMarkdownBomProperty, false);
        doc->setProperty(kMarkdownLossyProperty, false);
    }
}

bool markdownLoadWasLossy(const QTextDocument *doc)
{
    return doc && doc->property(kMarkdownLossyProperty).toBool();
}

QString markdownText(const QTextDocument *doc)
{
    if (!doc) {
        return QString();
    }
    QString eol = doc->property(kMarkdownEolProperty).toString();
    if (eol.isEmpty()) {
        eol = QStringLiteral("\n");
    }
    // toRawText(), not toPlainText(): the latter turns no-break spaces into
    // ordinary spaces, which would change the file.
    QString text = doc->toRawText();
    Annotations::removeMarks(doc, &text); // comment anchors are not text
    text.remove(QChar(0xFDD0)); // frame markers / objects (only from rich
    text.remove(QChar(0xFDD1)); // documents saved as Markdown)
    text.remove(QChar::ObjectReplacementCharacter);
    text.replace(QChar::ParagraphSeparator, eol);
    text.replace(QChar::LineSeparator, eol);
    return text;
}


} // namespace DocumentIo
