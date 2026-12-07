// ODT comments (1.28.1).
//   R  round trip of a range comment and a point comment
//   L  a file LibreOffice itself wrote (tests/data/comments-libreoffice.odt)
//   E  editing next to a comment leaves it valid and in the right place
//   D  deleting the anchored text drops the comment (no orphan annotation-end)
//   M  1.25.0 per-document margins and 1.27.0 named styles still survive
//   T  Markdown and plain text skip comments
// Run: QT_QPA_PLATFORM=offscreen ctest -R annotations --output-on-failure

#include "Annotations.hpp"
#include "DocumentIo.hpp"
#include "OdfXml.hpp"
#include "DocumentMeta.hpp"
#include "ParagraphStyles.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

#include <cstdio>

#ifndef ZW_SOURCE_DIR
#define ZW_SOURCE_DIR "."
#endif

namespace {
int g_failures = 0;
void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.isEmpty() ? "" : "  -- ",
                qPrintable(detail));
    if (!ok) {
        ++g_failures;
    }
}

QString member(const QString &odt, const QString &name)
{
    bool ok = false;
    return QString::fromUtf8(ZipPackage::readMember(odt, name, &ok));
}

int countName(const QString &xml, const char *name)
{
    return xml.count(QStringLiteral("style:name=\"%1\"").arg(QLatin1String(name)));
}

bool writeOdt(const QString &path, const QString &body, QString *err)
{
    ZipPackage::Package pkg;
    pkg.setMember(QStringLiteral("mimetype"), QByteArrayLiteral("application/vnd.oasis.opendocument.text"));
    const QString content = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
        "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
        "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" "
        "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
        "xmlns:loext=\"urn:org:documentfoundation:names:experimental:office:xmlns:loext:1.0\" "
        "office:version=\"1.2\">\n"
        "<office:body><office:text>%1</office:text></office:body></office:document-content>\n")
                                .arg(body);
    pkg.setMember(QStringLiteral("content.xml"), content.toUtf8());
    pkg.setMember(QStringLiteral("META-INF/manifest.xml"),
                  QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                    "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\">"
                                    "<manifest:file-entry manifest:full-path=\"/\" manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>"
                                    "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>"
                                    "</manifest:manifest>\n"));
    return pkg.write(path, err);
}

QString annotation(const char *name, const char *creator, const char *date, const char *text)
{
    return QStringLiteral("<office:annotation office:name=\"%1\" loext:resolved=\"false\">"
                          "<dc:creator>%2</dc:creator><dc:date>%3</dc:date>"
                          "<text:p>%4</text:p></office:annotation>")
        .arg(QLatin1String(name), QLatin1String(creator), QLatin1String(date), QLatin1String(text));
}

const QString kBody = QStringLiteral(
    "<text:p>The quick %1brown fox%2 jumps over the lazy dog.</text:p>"
    "<text:p>A second paragraph ends here.%3</text:p>")
                          .arg(annotation("__Annotation__range1", "Stephen B. Johnson", "2026-12-06T21:07:00",
                                          "A range comment on these two words."),
                               QStringLiteral("<office:annotation-end office:name=\"__Annotation__range1\"/>"),
                               annotation("__Annotation__point1", "Stephen B. Johnson", "2026-12-06T21:08:00",
                                          "A point comment after the period."));

QString visibleText(const QTextDocument &d)
{
    return Annotations::plainTextWithoutComments(&d);
}

QString xmlOf(const QString &path)
{
    return member(path, QStringLiteral("content.xml"));
}

bool hasComment(const QString &xml, const char *name, const char *snippet)
{
    return xml.contains(QStringLiteral("office:name=\"%1\"").arg(QLatin1String(name)))
        && xml.contains(QLatin1String(snippet));
}

bool wellFormed(const QString &xml, QString *err)
{
    OdfXml::Node root;
    return OdfXml::parse(xml.toUtf8(), &root, err);
}

int annotationStarts(const QString &xml)
{
    // office:annotation but not office:annotation-end
    int n = 0;
    int i = 0;
    const QString tag = QStringLiteral("<office:annotation");
    const QString end = QStringLiteral("<office:annotation-end");
    while (true) {
        i = xml.indexOf(tag, i);
        if (i < 0) {
            break;
        }
        if (!xml.mid(i, end.size()).startsWith(end)) {
            ++n;
        }
        i += tag.size();
    }
    return n;
}

int annotationEnds(const QString &xml)
{
    int n = 0, i = 0;
    const QString end = QStringLiteral("<office:annotation-end");
    while ((i = xml.indexOf(end, i)) >= 0) {
        ++n;
        i += end.size();
    }
    return n;
}

void testRoundTrip(const QString &dir)
{
    const QString src = dir + QStringLiteral("/in.odt");
    const QString out = dir + QStringLiteral("/out.odt");
    QString err;
    check(writeOdt(src, kBody, &err), "R wrote a fixture with a range and a point comment", err);

    QTextDocument d;
    check(DocumentIo::load(&d, src, &err), "R loaded", err);
    const QString text = visibleText(d);
    check(text.contains(QStringLiteral("The quick brown fox jumps over the lazy dog.")),
          "R the annotated words stay in the document", text);
    check(!text.contains(QStringLiteral("range comment")) && !text.contains(QStringLiteral("point comment"))
              && !text.contains(QStringLiteral("Stephen B. Johnson")),
          "R the comment body is not imported as document text", text);

    const QList<Annotations::Data> anns = Annotations::all(&d);
    check(anns.size() == 2, "R both comments are attached", QString::number(anns.size()));
    QString rangeName, pointName;
    for (const Annotations::Data &a : anns) {
        if (a.range) {
            rangeName = a.name;
            check(a.creator == QLatin1String("Stephen B. Johnson") && a.text.contains(QLatin1String("range comment")),
                  "R the range comment keeps its author and text", a.creator + QLatin1Char(' ') + a.text);
        } else {
            pointName = a.name;
            check(a.creator == QLatin1String("Stephen B. Johnson") && a.text.contains(QLatin1String("point comment")),
                  "R the point comment keeps its author and text", a.creator + QLatin1Char(' ') + a.text);
        }
    }

    check(DocumentIo::save(&d, out, DocumentIo::Format::Odt, &err), "R saved", err);
    const QString xml = xmlOf(out);
    QFile dump(QStringLiteral("/tmp/annot-roundtrip-content.xml"));
    if (dump.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        dump.write(xml.toUtf8());
    }
    check(wellFormed(xml, &err), "R saved content.xml is well-formed ODF", err);
    check(annotationStarts(xml) == 2 && annotationEnds(xml) == 1,
          "R saved file has two comments and one range end",
          QStringLiteral("starts=%1 ends=%2").arg(annotationStarts(xml)).arg(annotationEnds(xml)));
    check(hasComment(xml, "__Annotation__range1", "A range comment on these two words.")
              && xml.contains(QStringLiteral("brown fox"))
              && xml.contains(QStringLiteral("<office:annotation-end office:name=\"__Annotation__range1\"/>")),
          "R the range comment and its end sit around 'brown fox'");
    check(hasComment(xml, "__Annotation__point1", "A point comment after the period.")
              && !xml.contains(QStringLiteral("office:annotation-end office:name=\"__Annotation__point1\"")),
          "R the point comment is saved without an end mark");
    check(xml.contains(QStringLiteral("xmlns:dc=")) && xml.contains(QStringLiteral("dc:creator")),
          "R the package declares the dc namespace and writes dc:creator");

    QTextDocument again;
    check(DocumentIo::load(&again, out, &err), "R reopened the saved file", err);
    check(visibleText(again).contains(QStringLiteral("The quick brown fox jumps over the lazy dog.")),
          "R the text is still intact after a round trip", visibleText(again));
    check(Annotations::all(&again).size() == 2, "R both comments survive a second open",
          QString::number(Annotations::all(&again).size()));
}

void testLibreOffice()
{
    const QString fixture = QStringLiteral(ZW_SOURCE_DIR "/tests/data/comments-libreoffice.odt");
    check(QFileInfo::exists(fixture), "L the LibreOffice fixture is present", fixture);
    QTextDocument d;
    QString err;
    check(DocumentIo::load(&d, fixture, &err), "L loaded the LibreOffice file", err);
    const QString text = visibleText(d);
    check(text.contains(QStringLiteral("The quick brown fox jumps over the lazy dog."))
              && text.contains(QStringLiteral("A second paragraph with a point comment at the end.")),
          "L the document text is intact (1.28.0 dropped everything after the range comment)", text);
    check(!text.contains(QStringLiteral("A range comment on these two words."))
              && !text.contains(QStringLiteral("A point comment after the period.")),
          "L comment bodies are not in the document text", text);
    const QList<Annotations::Data> anns = Annotations::all(&d);
    check(anns.size() == 2, "L both LibreOffice comments are kept", QString::number(anns.size()));

    QTemporaryDir tmp;
    const QString out = tmp.path() + QStringLiteral("/from-lo.odt");
    check(DocumentIo::save(&d, out, DocumentIo::Format::Odt, &err), "L saved", err);
    const QString xml = xmlOf(out);
    check(wellFormed(xml, &err), "L saved content.xml is well-formed", err);
    check(xml.contains(QStringLiteral("A range comment on these two words."))
              && xml.contains(QStringLiteral("A point comment after the period."))
              && xml.contains(QStringLiteral("office:annotation-end"))
              && xml.contains(QStringLiteral("Stephen B. Johnson")),
          "L author, dates and both bodies are in the saved file");
}

void testEditAndDelete(const QString &dir)
{
    const QString src = dir + QStringLiteral("/edit-in.odt");
    QString err;
    check(writeOdt(src, kBody, &err), "E fixture", err);
    QTextDocument d;
    check(DocumentIo::load(&d, src, &err), "E loaded", err);

    // Insert a word just before the range.
    {
        const QString before = visibleText(d);
        const int at = before.indexOf(QStringLiteral("brown"));
        check(at >= 0, "E found the range");
        QTextCursor c(&d);
        c.setPosition(at);
        c.insertText(QStringLiteral("very "));
    }
    const QString edited = dir + QStringLiteral("/edited.odt");
    check(DocumentIo::save(&d, edited, DocumentIo::Format::Odt, &err), "E saved after an insert", err);
    const QString exml = xmlOf(edited);
    check(wellFormed(exml, &err), "E still well-formed", err);
    check(exml.contains(QStringLiteral("very ")) && hasComment(exml, "__Annotation__range1", "A range comment")
              && exml.contains(QStringLiteral("brown fox"))
              && annotationStarts(exml) == 2 && annotationEnds(exml) == 1,
          "E the comments stay put after typing next to the range");
    check(visibleText(d).contains(QStringLiteral("The quick very brown fox jumps over the lazy dog.")),
          "E the new word is in the document", visibleText(d));

    // Delete the anchored range "brown fox".
    {
        const QString now = visibleText(d);
        const int from = now.indexOf(QStringLiteral("brown fox"));
        check(from >= 0, "D found the anchored text", now);
        QTextCursor c(&d);
        c.setPosition(from);
        c.setPosition(from + int(QStringLiteral("brown fox").size()), QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
    const QString gone = dir + QStringLiteral("/deleted.odt");
    check(DocumentIo::save(&d, gone, DocumentIo::Format::Odt, &err), "D saved after deleting the range", err);
    const QString dxml = xmlOf(gone);
    check(wellFormed(dxml, &err), "D still well-formed", err);
    check(!dxml.contains(QStringLiteral("office:name=\"__Annotation__range1\""))
              && !dxml.contains(QStringLiteral("A range comment"))
              && annotationStarts(dxml) == 1 && annotationEnds(dxml) == 0,
          "D the range comment is dropped; no orphan annotation-end",
          QStringLiteral("starts=%1 ends=%2").arg(annotationStarts(dxml)).arg(annotationEnds(dxml)));
    check(hasComment(dxml, "__Annotation__point1", "A point comment after the period."),
          "D the point comment is still there");
}

bool saveWithPage(QTextDocument *d, const QString &path, const OdtPageStyle &ps, const DocumentMeta &meta, QString *err)
{
    return DocumentIo::save(d, path, DocumentIo::Format::Odt, err, [meta, ps](const QString &temp, QString *e) {
        QString metaErr;
        const bool good = OdtMeta::writeToOdt(temp, meta, &metaErr, ps);
        if (!good && e) {
            *e = metaErr;
        }
        return good;
    });
}

void testMarginsAndStyles(const QString &dir)
{
    const QString src = dir + QStringLiteral("/styled-in.odt");
    QString err;
    check(writeOdt(src, kBody, &err), "M fixture", err);
    QTextDocument d;
    check(DocumentIo::load(&d, src, &err), "M loaded", err);
    QTextCursor c(&d);
    c.movePosition(QTextCursor::Start);
    ParagraphStyles::apply(c, QStringLiteral("Title"));
    c.movePosition(QTextCursor::End);
    c.insertBlock();
    c.insertText(QStringLiteral("int main() { return 0; }"));
    ParagraphStyles::apply(c, ParagraphStyles::codeBlockName());

    DocumentMeta meta;
    meta.ensureDefaults();
    OdtPageStyle ps;
    ps.sheetMm = QSizeF(215.9, 279.4);
    ps.marginsMm = QMarginsF(31.0, 17.5, 22.0, 41.0);
    const QString path = dir + QStringLiteral("/styled.odt");
    check(saveWithPage(&d, path, ps, meta, &err), "M saved with margins, Title, a Code Block and comments", err);

    QSizeF size;
    bool landscape = false;
    QMarginsF got, fallback(25.4, 25.4, 25.4, 25.4);
    check(OdtMeta::readPageSizeFromOdt(path, &size, &landscape)
              && qAbs(size.width() - 215.9) < 0.05 && qAbs(size.height() - 279.4) < 0.05,
          "M page size is intact");
    check(OdtMeta::readPageMarginsFromOdt(path, &got, fallback)
              && qAbs(got.left() - 31.0) < 0.05 && qAbs(got.top() - 17.5) < 0.05
              && qAbs(got.right() - 22.0) < 0.05 && qAbs(got.bottom() - 41.0) < 0.05,
          "M margins are intact",
          QStringLiteral("%1 %2 %3 %4").arg(got.left()).arg(got.top()).arg(got.right()).arg(got.bottom()));
    const QString styles = member(path, QStringLiteral("styles.xml"));
    check(countName(styles, "Title") == 1 && countName(styles, "Preformatted_20_Text") == 1
              && countName(styles, "zwPage") == 1,
          "M Title, Preformatted Text and the page layout are each defined once");
    const QString xml = xmlOf(path);
    check(hasComment(xml, "__Annotation__range1", "A range comment")
              && hasComment(xml, "__Annotation__point1", "A point comment")
              && wellFormed(xml, &err),
          "M both comments are still in the file", err);
}

void testPlainExport(const QString &dir)
{
    const QString src = dir + QStringLiteral("/plain-in.odt");
    QString err;
    check(writeOdt(src, kBody, &err), "T fixture", err);
    QTextDocument d;
    check(DocumentIo::load(&d, src, &err), "T loaded", err);
    const QString md = dir + QStringLiteral("/out.md");
    const QString txt = dir + QStringLiteral("/out.txt");
    check(DocumentIo::save(&d, md, DocumentIo::Format::Markdown, &err), "T saved Markdown", err);
    check(DocumentIo::save(&d, txt, DocumentIo::Format::Txt, &err), "T saved plain text", err);
    auto read = [](const QString &p) {
        QFile f(p);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString mdText = read(md);
    const QString txtText = read(txt);
    for (const QString *s : {&mdText, &txtText}) {
        const char *label = (s == &mdText) ? "Markdown" : "plain text";
        check(s->contains(QStringLiteral("The quick brown fox jumps over the lazy dog."))
                  && s->contains(QStringLiteral("A second paragraph ends here.")),
              qPrintable(QStringLiteral("T %1 has the document text").arg(QLatin1String(label))), *s);
        check(!s->contains(QStringLiteral("range comment")) && !s->contains(QStringLiteral("point comment"))
                  && !s->contains(QStringLiteral("Stephen B. Johnson")) && !s->contains(QChar(Annotations::kPointMark)),
              qPrintable(QStringLiteral("T %1 skips comments and their markers").arg(QLatin1String(label))), *s);
    }
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    testRoundTrip(tmp.path());
    testLibreOffice();
    testEditAndDelete(tmp.path());
    testMarginsAndStyles(tmp.path());
    testPlainExport(tmp.path());
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "all passed", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
