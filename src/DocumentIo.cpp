// DocumentIo: shared core and dispatcher (format detection, fonts, table look, load(),
// and the per-format writer writeFormat()). RTF, ODT, Markdown and the atomic save live
// in RtfIo.cpp, OdtIo.cpp, MarkdownIo.cpp and AtomicFile.cpp (split in 1.35.2).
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


QString extensionOf(const QString &path)
{
    return QFileInfo(path).suffix().toLower();
}

QString htmlEscaped(QStringView text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        if (ch == QLatin1Char('<')) {
            out += QStringLiteral("&lt;");
        } else if (ch == QLatin1Char('>')) {
            out += QStringLiteral("&gt;");
        } else if (ch == QLatin1Char('&')) {
            out += QStringLiteral("&amp;");
        } else if (ch == QLatin1Char('"')) {
            out += QStringLiteral("&quot;");
        } else {
            out += ch;
        }
    }
    return out;
}

QStringList headingFontFamilies()
{
    QStringList out{QGuiApplication::font().family(), QStringLiteral("Noto Sans"), QStringLiteral("DejaVu Sans"),
                    QStringLiteral("Helvetica Neue"), QStringLiteral("Arial"), QStringLiteral("sans-serif")};
    out.removeAll(QString());
    out.removeDuplicates();
    return out;
}

QStringList defaultFontFamilies()
{
    // TeX Gyre Heros first (a Helvetica clone, installed per user or bundled
    // with TeX Live), then the faces nearest to it.
    return {
        QStringLiteral("TeX Gyre Heros"),
        QStringLiteral("Helvetica Neue"),
        QStringLiteral("Helvetica"),
        QStringLiteral("Arial"),
        QStringLiteral("Liberation Sans"),
        QStringLiteral("Nimbus Sans"),
        QStringLiteral("sans-serif"),
    };
}

QFont defaultDocumentFont(qreal pointSize)
{
    QFont font;
    font.setFamilies(defaultFontFamilies());
    font.setStyleHint(QFont::SansSerif);
    font.setPointSizeF(pointSize);
    return font;
}

QStringList monospaceFontFamilies()
{
    // Courier first, then Courier-class monospace faces.
    return {
        QStringLiteral("Courier New"),
        QStringLiteral("Courier"),
        QStringLiteral("Courier Prime"),
        QStringLiteral("Nimbus Mono PS"),
        QStringLiteral("Liberation Mono"),
        QStringLiteral("Noto Sans Mono"),
        QStringLiteral("Menlo"),
        QStringLiteral("Monaco"),
        QStringLiteral("DejaVu Sans Mono"),
        QStringLiteral("monospace"),
    };
}

const QColor &tableBorderColor()
{
    static const QColor c(QStringLiteral("#b8b8b8"));
    return c;
}

void styleTable(QTextTable *table)
{
    if (!table) {
        return;
    }
    // One thin light-grey grid line between cells, like a word processor:
    // collapsed borders, a 1 px table edge and 1 px on every cell (with
    // collapsed borders Qt draws the inner grid from the cell formats only).
    // 1 layout px is 0.75 pt on paper; the ODT gets 0.5 pt.
    // One edit block so the (paginated) layout runs once, not once per cell:
    // a large table otherwise takes minutes to open.
    QTextCursor batch(table->document());
    batch.beginEditBlock();
    QTextTableFormat fmt = table->format();
    fmt.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    fmt.setBorderCollapse(true);
    fmt.setBorder(kTableBorderPx);
    fmt.setBorderBrush(tableBorderColor());
    fmt.setCellPadding(8);
    fmt.setCellSpacing(0);
    fmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    table->setFormat(fmt);
    for (int r = 0; r < table->rows(); ++r) {
        for (int c = 0; c < table->columns(); ++c) {
            QTextTableCell cell = table->cellAt(r, c);
            if (!cell.isValid() || cell.row() != r || cell.column() != c) {
                continue; // covered by a span
            }
            QTextTableCellFormat cf = cell.format().toTableCellFormat();
            if (qFuzzyCompare(cf.topBorder(), kTableBorderPx)
                && qFuzzyCompare(cf.leftBorder(), kTableBorderPx)
                && cf.topBorderBrush() == QBrush(tableBorderColor())) {
                continue;
            }
            cf.setBorder(kTableBorderPx);
            cf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
            cf.setBorderBrush(tableBorderColor());
            cell.setFormat(cf);
        }
    }
    batch.endEditBlock();
}

Format formatFromPath(const QString &path)
{
    const QString ext = extensionOf(path);
    if (ext == QLatin1String("odt")) {
        return Format::Odt;
    }
    if (ext == QLatin1String("txt") || ext == QLatin1String("text")) {
        return Format::Txt;
    }
    if (ext == QLatin1String("rtf")) {
        return Format::Rtf;
    }
    if (ext == QLatin1String("md") || ext == QLatin1String("markdown")) {
        return Format::Markdown;
    }
    return Format::Unknown;
}

QString formatName(Format format)
{
    switch (format) {
    case Format::Odt:
        return QStringLiteral("odt");
    case Format::Txt:
        return QStringLiteral("txt");
    case Format::Rtf:
        return QStringLiteral("rtf");
    case Format::Markdown:
        return QStringLiteral("md");
    case Format::Unknown:
        break;
    }
    return QStringLiteral("odt");
}

QByteArray writerFormat(Format format)
{
    switch (format) {
    case Format::Odt:
        return QByteArrayLiteral("odf");
    case Format::Txt:
        return QByteArrayLiteral("plaintext");
    case Format::Rtf:
    case Format::Markdown:
        return QByteArray(); // custom writer
    case Format::Unknown:
        break;
    }
    return QByteArrayLiteral("odf");
}

QString openFilter()
{
    return QStringLiteral(
        "OpenDocument Text (*.odt);;"
        "Plain Text (*.txt);;"
        "Rich Text Format (*.rtf);;"
        "Markdown (*.md *.markdown);;"
        "All Files (*)");
}

QString saveFilter()
{
    // ODT first — native default.
    return QStringLiteral(
        "OpenDocument Text (*.odt);;"
        "Plain Text (*.txt);;"
        "Rich Text Format (*.rtf);;"
        "Markdown (*.md)");
}

Format formatFromFilter(const QString &selectedFilter, const QString &pathHint)
{
    const QString f = selectedFilter.toLower();
    if (f.contains(QLatin1String("*.odt")) || f.contains(QLatin1String("opendocument"))) {
        return Format::Odt;
    }
    if (f.contains(QLatin1String("*.txt")) || f.contains(QLatin1String("plain"))) {
        return Format::Txt;
    }
    if (f.contains(QLatin1String("*.rtf")) || f.contains(QLatin1String("rich text"))) {
        return Format::Rtf;
    }
    if (f.contains(QLatin1String("*.md")) || f.contains(QLatin1String("markdown"))) {
        return Format::Markdown;
    }
    const Format fromPath = formatFromPath(pathHint);
    return fromPath == Format::Unknown ? Format::Odt : fromPath;
}

bool load(QTextDocument *doc, const QString &path, QString *error)
{
    if (!doc) {
        return false;
    }
    const Format fmt = formatFromPath(path);
    if (fmt == Format::Odt) {
        return loadOdt(doc, path, error);
    }


    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("Could not open %1.").arg(path);
        }
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();

    if (fmt == Format::Markdown) {
        loadMarkdownBytes(doc, bytes);
        return true;
    }

    if (fmt == Format::Rtf
        || QString::fromUtf8(bytes.left(5)).startsWith(QLatin1String("{\\rtf"))) {
        QHash<QString, QByteArray> pictures;
        const QString html = rtfToHtml(bytes, &pictures);
        for (auto it = pictures.cbegin(); it != pictures.cend(); ++it) {
            doc->addResource(QTextDocument::ImageResource, QUrl(it.key()), it.value());
        }
        doc->setHtml(html);
        restyleTables(doc->rootFrame());
        normaliseImportedBlocks(doc);
        Scripts::adoptHtmlMarkers(doc); // nested sub/superscripts (1.31.0)
        ParagraphStyles::syncListItemSpacing(doc); // list item spacing (1.31.1)
        Images::adoptEquations(doc, 0, -1, true);
        doc->clearUndoRedoStacks();
        doc->setModified(false);
        return true;
    }

    // TXT (and unknown): plain UTF-8
    doc->setPlainText(QString::fromUtf8(bytes));
    doc->clearUndoRedoStacks();
    doc->setModified(false);
    return true;
}


bool saveWithWriter(QTextDocument *doc, const QString &path, const QByteArray &fmt, QString *error)
{
    QTextDocumentWriter writer(path, fmt);
    if (!writer.write(doc)) {
        if (error) {
            *error = QStringLiteral("Failed to write %1.").arg(path);
        }
        return false;
    }
    return true;
}

// Writes `doc` in `format` to `path` (a fresh temp file), running zwriter's
// ODT patches. Every failure is reported.
bool writeFormat(QTextDocument *doc, const QString &path, Format format, QString *error)
{
    auto fail = [&](const QString &msg) {
        if (error) {
            *error = msg;
        }
        return false;
    };
    if (format == Format::Odt) {
        // Text typed with the document's default font carries no family of
        // its own; some Qt versions (6.4) then write the application default
        // ("Sans") into the ODT. Save a copy with the default families spelled
        // out so the file records the face actually shown.
        std::unique_ptr<QTextDocument> copy(doc->clone());
        spellOutDefaultFamilies(copy.get(), doc->defaultFont());
        scaleTabs(copy.get());
        Scripts::restoreStacks(doc, copy.get()); // clone() may drop custom properties
        // Qt's ODF package is built in memory, patched there, and written once.
        QByteArray odf;
        {
            QBuffer buffer(&odf);
            buffer.open(QIODevice::WriteOnly);
            QTextDocumentWriter writer(&buffer, QByteArrayLiteral("odf"));
            if (!writer.write(copy.get())) {
                return fail(QStringLiteral("Failed to write %1.").arg(path));
            }
        }
        ZipPackage::Package pkg;
        QString zipError;
        if (!pkg.readData(odf, &zipError, ZipPackage::Limit::Trusted)) {
            return fail(QStringLiteral("Could not finish the ODT (%1)").arg(zipError));
        }
        // The patches are part of the save: a failed patch fails it (the
        // target is untouched), never a silently degraded file.
        QString headingError;
        if (!patchOdtContent(copy.get(), pkg, &headingError, doc)) {
            return fail(QStringLiteral("Could not finish the ODT (%1)").arg(headingError));
        }
        QString pictureError;
        if (!restoreOriginalPictures(copy.get(), pkg, &pictureError)) {
            return fail(QStringLiteral("Could not finish the ODT (%1)").arg(pictureError));
        }
        if (!pkg.write(path, &zipError)) {
            return fail(QStringLiteral("Could not write the ODT (%1)").arg(zipError));
        }
        return true;
    }
    if (format == Format::Txt) {
        if (!Annotations::present(doc)) {
            return saveWithWriter(doc, path, QByteArrayLiteral("plaintext"), error);
        }
        // Comment anchors (zero-width marks) are not text: write a copy without them.
        std::unique_ptr<QTextDocument> copy(doc->clone());
        Annotations::removeMarksFromClone(doc, copy.get());
        return saveWithWriter(copy.get(), path, QByteArrayLiteral("plaintext"), error);
    }
    QByteArray data;
    if (format == Format::Markdown) {
        if (doc->property(kMarkdownBomProperty).toBool()) {
            data = QByteArrayLiteral("\xEF\xBB\xBF");
        }
        data += markdownText(doc).toUtf8();
    } else if (format == Format::Rtf) {
        // Basic RTF: paragraphs, character formatting, lists and tables.
        data = documentToRtf(doc).toLatin1(); // ASCII only: non-ASCII is escaped
    } else {
        return fail(QStringLiteral("Unsupported format."));
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return fail(QStringLiteral("Could not write %1.").arg(path));
    }
    if (file.write(data) != data.size() || !file.flush()) {
        return fail(QStringLiteral("Short write to %1.").arg(path));
    }
    file.close();
    if (file.error() != QFileDevice::NoError) {
        return fail(QStringLiteral("Could not write %1.").arg(path));
    }
    return true;
}


} // namespace DocumentIo
