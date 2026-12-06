// In-process ODT package (1.18.0): the zip layer, the XML tree and a full
// save -> reopen of headings, tables and JPEG pictures, with no zip/unzip CLI.
// Run headless (QT_QPA_PLATFORM=offscreen).
#include "DocumentIo.hpp"
#include "OdfXml.hpp"
#include "ZipPackage.hpp"

#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>

#include <cstdio>

namespace {
int g_failures = 0;
void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s\n", ok ? "PASS" : "FAIL", what,
                detail.isEmpty() ? "" : qPrintable(QStringLiteral(" (") + detail + QLatin1Char(')')));
    if (!ok) {
        ++g_failures;
    }
}
// Walks a zip's local headers from the start, the way a strict reader
// (LibreOffice 24.2) does: each entry must carry its sizes and CRC in the
// local header (no data descriptor, general-purpose bit 3 clear), so the next
// header follows the data directly, up to the central directory.
bool plainLocalHeaders(const QByteArray &zip, QStringList *names, QString *why)
{
    auto u16 = [&](qsizetype at) { return quint16(uchar(zip[at])) | quint16(uchar(zip[at + 1])) << 8; };
    auto u32 = [&](qsizetype at) { return quint32(u16(at)) | quint32(u16(at + 2)) << 16; };
    qsizetype at = 0;
    while (at + 30 <= zip.size() && u32(at) == 0x04034b50u) {
        const quint16 flags = u16(at + 6);
        const quint32 compressed = u32(at + 18);
        const quint32 size = u32(at + 22);
        const quint16 nameLen = u16(at + 26);
        const quint16 extraLen = u16(at + 28);
        const QString name = QString::fromUtf8(zip.mid(at + 30, nameLen));
        if (flags & 0x0008) {
            *why = name + QStringLiteral(": data descriptor (bit 3 set)");
            return false;
        }
        if (size > 0 && compressed == 0) {
            *why = name + QStringLiteral(": no compressed size in the local header");
            return false;
        }
        *names << name;
        at += 30 + nameLen + extraLen + compressed;
    }
    if (at + 4 > zip.size() || u32(at) != 0x02014b50u) {
        *why = QStringLiteral("local headers don't lead to the central directory (offset %1)").arg(at);
        return false;
    }
    return true;
}

QByteArray jpegBytes()
{
    QImage img(64, 48, QImage::Format_RGB32);
    img.fill(QColor(200, 80, 40));
    QByteArray b;
    QBuffer buf(&b);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "JPG", 85);
    return b;
}
QTextTable *firstTable(QTextDocument *doc)
{
    for (QTextFrame *f : doc->rootFrame()->childFrames()) {
        if (auto *t = qobject_cast<QTextTable *>(f)) {
            return t;
        }
    }
    return nullptr;
}
} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString dir = tmp.path();
    QString err;

    // Zip layer: mimetype first and stored; members round-trip; bad data fails.
    {
        ZipPackage::Package p;
        p.setMember(QStringLiteral("content.xml"), "<a/>");
        p.setMember(QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text");
        bool ok = false;
        const QByteArray z = p.toData(&ok, &err);
        check(ok && z.startsWith("PK\x03\x04"), "package builds", err);
        check(z.mid(30, 8) == "mimetype" && z.mid(38, 39) == "application/vnd.oasis.opendocument.text",
              "mimetype is the first member, stored");
        ZipPackage::Package q;
        check(q.readData(z, &err) && q.member(QStringLiteral("content.xml")) == "<a/>", "member round-trips", err);
        ZipPackage::Package bad;
        check(!bad.readData("not a zip"), "garbage is rejected");
        ZipPackage::Testing::setFailWrites(true);
        check(!p.write(dir + QStringLiteral("/x.zip")), "injected write failure");
        ZipPackage::Testing::setFailWrites(false);
    }

    // XML tree: qualified names, attributes and text survive parse/serialize.
    {
        OdfXml::Node root;
        const QByteArray xml = "<office:document-content xmlns:office=\"urn:o\" xmlns:text=\"urn:t\">"
                               "<text:h text:outline-level=\"2\">A &amp; B</text:h><!--c--></office:document-content>";
        check(OdfXml::parse(xml, &root, &err), "parse", err);
        OdfXml::Node again;
        check(OdfXml::parse(OdfXml::serialize(root), &again, &err), "reparse serialized", err);
        const QByteArray out = OdfXml::serialize(again);
        check(out.contains("xmlns:text=\"urn:t\"") && out.contains("<text:h text:outline-level=\"2\">A &amp; B</text:h>"),
              "names, namespaces and text kept", QString::fromUtf8(out));
        check(!OdfXml::parse("<a><b></a>", &root), "malformed XML is rejected");
    }

    // Full document round trip.
    const QString odt = dir + QStringLiteral("/round.odt");
    const QByteArray jpg = jpegBytes();
    {
        QTextDocument doc;
        doc.setHtml(QStringLiteral("<h1>Chapter One</h1><p>Intro text.</p><h2>Section 1.1</h2><p>Body.</p>"));
        QTextCursor c(&doc);
        c.movePosition(QTextCursor::End);
        QTextTableFormat tf;
        tf.setHeaderRowCount(1);
        tf.setColumnWidthConstraints({QTextLength(QTextLength::PercentageLength, 30),
                                      QTextLength(QTextLength::PercentageLength, 70)});
        QTextTable *t = c.insertTable(3, 2, tf);
        const char *cells[] = {"Name", "Value", "alpha", "1", "beta", "2"};
        for (int i = 0; i < 6; ++i) {
            t->cellAt(i / 2, i % 2).firstCursorPosition().insertText(QString::fromLatin1(cells[i]));
        }
        c.movePosition(QTextCursor::End);
        doc.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("photo.jpg")), jpg);
        QTextImageFormat img;
        img.setName(QStringLiteral("photo.jpg"));
        c.insertBlock();
        c.insertImage(img);
        check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "save ODT", err);
    }
    QStringList pictures;
    {
        bool ok = false;
        const QStringList names = ZipPackage::memberNames(odt, &ok);
        check(ok && !names.isEmpty() && names.first() == QStringLiteral("mimetype"), "saved package lists, mimetype first");
        for (const QString &n : names) {
            if (n.startsWith(QStringLiteral("Pictures/"))) {
                pictures << n;
            }
        }
        check(pictures.size() == 1, "one picture in the package",
              pictures.join(QLatin1Char(',')));
        const QByteArray stored = pictures.isEmpty() ? QByteArray() : ZipPackage::readMember(odt, pictures.first());
        check(stored == jpg, "JPEG bytes kept exactly");
        const QByteArray manifest = ZipPackage::readMember(odt, QStringLiteral("META-INF/manifest.xml"));
        check(!pictures.isEmpty() && manifest.contains(("manifest:full-path=\"" + pictures.first() + "\"").toUtf8())
                  && manifest.contains("image/jpeg"),
              "manifest lists the JPEG");
        OdfXml::Node root;
        check(OdfXml::parse(ZipPackage::readMember(odt, QStringLiteral("content.xml")), &root, &err),
              "content.xml well formed", err);
        check(OdfXml::parse(manifest, &root, &err), "manifest well formed", err);
    }
    {
        QTextDocument back;
        check(DocumentIo::load(&back, odt, &err), "reopen ODT", err);
        QStringList heads;
        for (QTextBlock b = back.begin(); b.isValid(); b = b.next()) {
            if (b.blockFormat().headingLevel() > 0) {
                heads << QStringLiteral("%1:%2").arg(b.blockFormat().headingLevel()).arg(b.text());
            }
        }
        check(heads == QStringList{QStringLiteral("1:Chapter One"), QStringLiteral("2:Section 1.1")},
              "headings and levels kept", heads.join(QLatin1Char('|')));
        QTextTable *t = firstTable(&back);
        check(t && t->rows() == 3 && t->columns() == 2, "table shape kept");
        if (t) {
            check(t->cellAt(0, 0).firstCursorPosition().block().text() == QStringLiteral("Name")
                      && t->cellAt(2, 1).firstCursorPosition().block().text() == QStringLiteral("2"),
                  "table cells kept");
            check(t->format().headerRowCount() == 1, "header row kept");
            const auto w = t->format().columnWidthConstraints();
            check(w.size() == 2 && w[0].rawValue() < w[1].rawValue(), "column widths kept");
        }
        bool sawImage = false;
        for (QTextBlock b = back.begin(); b.isValid(); b = b.next()) {
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                if (it.fragment().charFormat().isImageFormat()) {
                    const QString name = it.fragment().charFormat().toImageFormat().name();
                    const QByteArray data = back.resource(QTextDocument::ImageResource, QUrl(name)).toByteArray();
                    sawImage = data == jpg;
                }
            }
        }
        check(sawImage, "picture reopens with its JPEG bytes");
        // Save again: still JPEG, still one picture.
        const QString odt2 = dir + QStringLiteral("/round2.odt");
        check(DocumentIo::save(&back, odt2, DocumentIo::Format::Odt, &err), "re-save", err);
        int jpgs = 0;
        for (const QString &n : ZipPackage::memberNames(odt2)) {
            jpgs += n.startsWith(QStringLiteral("Pictures/")) && ZipPackage::readMember(odt2, n) == jpg;
        }
        check(jpgs == 1, "re-save keeps the JPEG bytes");
    }

    // 1.24.1: a package strict readers accept (LibreOffice 24.2 refused
    // every ODT from 1.18.0 to 1.24.0: miniz's add_mem wrote zero sizes and
    // a data descriptor for each entry).
    {
        QTemporaryDir tmp;
        QTextDocument doc;
        QTextCursor(&doc).insertText(QStringLiteral("Plain local headers."));
        const QString odt = tmp.filePath(QStringLiteral("plain.odt"));
        QString err;
        check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "plain headers: save", err);
        QFile f(odt);
        const QByteArray zip = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        QStringList names;
        QString why;
        check(plainLocalHeaders(zip, &names, &why), "every entry has its sizes in the local header, no descriptor",
              why);
        check(!names.isEmpty() && names.first() == QStringLiteral("mimetype")
                  && zip.mid(30 + 8, 39) == QByteArrayLiteral("application/vnd.oasis.opendocument.text")
                  && (quint16(uchar(zip[8])) | quint16(uchar(zip[9])) << 8) == 0,
              "mimetype comes first, stored, readable at offset 38", names.join(QLatin1Char(',')));
        check(names.contains(QStringLiteral("content.xml")) && names.contains(QStringLiteral("META-INF/manifest.xml")),
              "the walk finds content.xml and the manifest", names.join(QLatin1Char(',')));
    }

    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "OK", g_failures, g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
