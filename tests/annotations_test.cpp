// ODT comments (1.28.1).
//   R  round trip of a range comment and a point comment
//   L  a file LibreOffice itself wrote (tests/data/comments-libreoffice.odt)
//   E  editing next to a comment leaves it valid and in the right place
//   D  deleting the anchored text drops the comment (no orphan annotation-end)
//   M  1.25.0 per-document margins and 1.27.0 named styles still survive
//   P  text and paragraphs typed after a point comment do not join it
//   T  Markdown and plain text skip comments
//   X  multi-paragraph ranges, Enter inside a range, pasted anchored text
//   B  soft line breaks and tabs before an anchor; text:c is capped
//   U  EPUB, the joined book and the print copy carry no comment marks
//   C  Clear Formatting keeps comments; a typed zero-width space stays text
// Run: QT_QPA_PLATFORM=offscreen ctest -R annotations --output-on-failure

#include "Annotations.hpp"
#include "BookExport.hpp"
#include "BookManifest.hpp"
#include "DocumentIo.hpp"
#include "OdfXml.hpp"
#include "DocumentMeta.hpp"
#include "ParagraphStyles.hpp"
#include "PrintLayout.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QPageLayout>
#include <QPageSize>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextFragment>

#include <cstdio>
#include <memory>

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
    QMarginsF got(-1, -1, -1, -1);
    const QMarginsF fallback(25.4, 25.4, 25.4, 25.4);
    const bool sized = OdtMeta::readPageSizeFromOdt(path, &size, &landscape);
    check(sized && qAbs(size.width() - 215.9) < 0.05 && qAbs(size.height() - 279.4) < 0.05,
          "M page size is intact", QStringLiteral("%1 x %2 mm").arg(size.width()).arg(size.height()));
    // Evaluate first: arguments of check() are not evaluated left to right.
    const bool gotMargins = OdtMeta::readPageMarginsFromOdt(path, &got, fallback);
    const QString marginText = QStringLiteral("%1 %2 %3 %4").arg(got.left()).arg(got.top()).arg(got.right()).arg(got.bottom());
    check(gotMargins && qAbs(got.left() - 31.0) < 0.05 && qAbs(got.top() - 17.5) < 0.05
              && qAbs(got.right() - 22.0) < 0.05 && qAbs(got.bottom() - 41.0) < 0.05,
          "M margins read back are 31 / 17.5 / 22 / 41 mm (left, top, right, bottom)", marginText);
    const QString styles = member(path, QStringLiteral("styles.xml"));
    // The raw fo:margin-* values in the page layout, not only the reader's view.
    check(styles.contains(QLatin1String("fo:margin-left=\"31.00mm\"")) && styles.contains(QLatin1String("fo:margin-top=\"17.50mm\""))
              && styles.contains(QLatin1String("fo:margin-right=\"22.00mm\""))
              && styles.contains(QLatin1String("fo:margin-bottom=\"41.00mm\"")),
          "M styles.xml carries fo:margin-left/top/right/bottom 31 / 17.5 / 22 / 41 mm");
    check(countName(styles, "Title") == 1 && countName(styles, "Preformatted_20_Text") == 1
              && countName(styles, "zwPage") == 1,
          "M Title, Preformatted Text and the page layout are each defined once");
    const QString xml = xmlOf(path);
    check(hasComment(xml, "__Annotation__range1", "A range comment")
              && hasComment(xml, "__Annotation__point1", "A point comment")
              && wellFormed(xml, &err),
          "M both comments are still in the file", err);
}

// Text and paragraphs typed right after a point comment must not become part
// of it (they inherit the mark's character format).
void testAfterPoint(const QString &dir)
{
    const QString src = dir + QStringLiteral("/after-in.odt");
    QString err;
    check(writeOdt(src, kBody, &err), "P fixture", err);
    QTextDocument d;
    check(DocumentIo::load(&d, src, &err), "P loaded", err);
    QTextCursor c(&d);
    c.movePosition(QTextCursor::End);
    c.insertText(QStringLiteral(" Typed after the comment."));
    c.insertBlock();
    c.insertText(QStringLiteral("A brand new paragraph."));
    const QString out = dir + QStringLiteral("/after-out.odt");
    check(DocumentIo::save(&d, out, DocumentIo::Format::Odt, &err), "P saved", err);
    const QString xml = xmlOf(out);
    check(wellFormed(xml, &err), "P well-formed", err);
    check(annotationStarts(xml) == 2 && annotationEnds(xml) == 1,
          "P still exactly two comments and one range end",
          QStringLiteral("starts=%1 ends=%2").arg(annotationStarts(xml)).arg(annotationEnds(xml)));
    // The point comment stays directly after "here." and before the typed text.
    const int ann = xml.indexOf(QStringLiteral("office:name=\"__Annotation__point1\""));
    const int typed = xml.indexOf(QStringLiteral("Typed after the comment."));
    const int endAnn = xml.indexOf(QStringLiteral("</office:annotation>"), ann);
    check(ann > 0 && typed > endAnn && endAnn > 0, "P the typed text follows the point comment");
    check(visibleText(d).contains(QStringLiteral("A second paragraph ends here. Typed after the comment.\nA brand new paragraph.")),
          "P the typed text is in the document", visibleText(d));
    QTextDocument again;
    check(DocumentIo::load(&again, out, &err), "P reopened", err);
    const QList<Annotations::Data> anns = Annotations::all(&again);
    check(anns.size() == 2, "P two comments after reopening", QString::number(anns.size()));
    // And the in-memory list never counts the typed characters as an anchor.
    int pointCount = 0;
    for (const Annotations::Data &a : Annotations::all(&d)) {
        pointCount += a.range ? 0 : 1;
    }
    check(pointCount == 1, "P the point comment is still one point", QString::number(pointCount));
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

QString anchoredText(const QTextDocument &d, const QString &name)
{
    QStringList parts;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        QString part;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            const QTextCharFormat cf = f.charFormat();
            if (cf.boolProperty(Annotations::PointProperty)) {
                continue;
            }
            if (cf.property(Annotations::NamesProperty).toStringList().contains(name)) {
                part += f.text();
            }
        }
        parts << part;
    }
    while (!parts.isEmpty() && parts.first().isEmpty()) {
        parts.removeFirst();
    }
    while (!parts.isEmpty() && parts.last().isEmpty()) {
        parts.removeLast();
    }
    return parts.join(QLatin1Char('/'));
}

// The text between a comment's start and its end in the saved XML, paragraph
// breaks shown as "/", markup and Qt's indentation removed.
QString betweenText(const QString &xml, const QString &name)
{
    const int at = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(name));
    const int close = at < 0 ? -1 : xml.indexOf(QStringLiteral("</office:annotation>"), at);
    const int end = xml.indexOf(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(name));
    if (close < 0 || end < close) {
        return QStringLiteral("<none>");
    }
    QString mid = xml.mid(close + int(QStringLiteral("</office:annotation>").size()), end - close - 20);
    mid.remove(QRegularExpression(QStringLiteral("<office:annotation .*?</office:annotation>")));
    mid.replace(QStringLiteral("</text:p>"), QStringLiteral("/"));
    mid.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    mid.remove(QRegularExpression(QStringLiteral("\\n\\s*")));
    return mid;
}

bool startPrecedesEnd(const QString &xml, const QString &name)
{
    const int start = xml.indexOf(QStringLiteral("<office:annotation office:name=\"%1\"").arg(name));
    const int end = xml.indexOf(QStringLiteral("<office:annotation-end office:name=\"%1\"/>").arg(name));
    return start >= 0 && end > start;
}

int countOf(const QString &xml, const QString &needle)
{
    return xml.count(needle);
}

QString saveTo(QTextDocument *d, const QString &path, QString *err)
{
    return DocumentIo::save(d, path, DocumentIo::Format::Odt, err) ? xmlOf(path) : QString();
}

QString range1Ann()
{
    return annotation("r1", "Stephen B. Johnson", "2026-12-06T21:07:00", "A multi-paragraph comment.");
}

void testMultiParagraph(const QString &dir)
{
    QString err;
    const QString endMark = QStringLiteral("<office:annotation-end office:name=\"r1\"/>");
    for (const bool emptyMiddle : {false, true}) {
        const QString tag = emptyMiddle ? QStringLiteral("X empty paragraph in the middle: ") : QStringLiteral("X ");
        const QString body = QStringLiteral("<text:p>AAA %1BBB</text:p>%2<text:p>CCC</text:p><text:p>DDD%3 EEE</text:p>")
                                 .arg(range1Ann(), emptyMiddle ? QStringLiteral("<text:p/>") : QString(), endMark);
        const QString src = dir + QStringLiteral("/multi.odt");
        check(writeOdt(src, body, &err), qPrintable(tag + QStringLiteral("fixture")), err);
        QTextDocument d;
        check(DocumentIo::load(&d, src, &err), qPrintable(tag + QStringLiteral("loaded")), err);
        const QString want = emptyMiddle ? QStringLiteral("BBB///CCC/DDD") : QStringLiteral("BBB/CCC/DDD");
        QString got = anchoredText(d, QStringLiteral("r1"));
        check(got.replace(QStringLiteral("//"), QStringLiteral("/")).replace(QStringLiteral("//"), QStringLiteral("/"))
                  == QStringLiteral("BBB/CCC/DDD"),
              qPrintable(tag + QStringLiteral("the comment spans BBB through DDD")), got);
        const QString out = dir + QStringLiteral("/multi-out.odt");
        const QString xml = saveTo(&d, out, &err);
        check(wellFormed(xml, &err), qPrintable(tag + QStringLiteral("saved well-formed")), err);
        check(annotationStarts(xml) == 1 && annotationEnds(xml) == 1,
              qPrintable(tag + QStringLiteral("exactly one start and one end")),
              QStringLiteral("starts=%1 ends=%2").arg(annotationStarts(xml)).arg(annotationEnds(xml)));
        QString mid = betweenText(xml, QStringLiteral("r1"));
        mid.replace(QStringLiteral("//"), QStringLiteral("/"));
        check(mid == QStringLiteral("BBB/CCC/DDD"), qPrintable(tag + QStringLiteral("start before BBB, end after DDD")), mid);
        QTextDocument again;
        check(DocumentIo::load(&again, out, &err), qPrintable(tag + QStringLiteral("reopened")), err);
        QString back = anchoredText(again, QStringLiteral("r1"));
        back.replace(QStringLiteral("//"), QStringLiteral("/"));
        check(Annotations::all(&again).size() == 1 && back == QStringLiteral("BBB/CCC/DDD"),
              qPrintable(tag + QStringLiteral("reload gives one comment over the full range")), back);
    }
}

void testEnterAndPaste(const QString &dir)
{
    QString err;
    const QString src = dir + QStringLiteral("/ep-in.odt");
    check(writeOdt(src, kBody, &err), "X fixture", err);

    {   // Enter inside a commented word
        QTextDocument d;
        check(DocumentIo::load(&d, src, &err), "X Enter: loaded", err);
        const int at = visibleText(d).indexOf(QStringLiteral("brown"));
        QTextCursor c(&d);
        c.setPosition(at + 3);
        c.insertBlock();
        const QString xml = saveTo(&d, dir + QStringLiteral("/enter.odt"), &err);
        check(wellFormed(xml, &err), "X Enter: saved well-formed", err);
        check(annotationStarts(xml) == 2 && annotationEnds(xml) == 1,
              "X Enter inside a commented word: still one range (one start, one end) and one point",
              QStringLiteral("starts=%1 ends=%2").arg(annotationStarts(xml)).arg(annotationEnds(xml)));
        check(betweenText(xml, QStringLiteral("__Annotation__range1")) == QStringLiteral("bro/wn fox"),
              "X Enter: the range runs 'bro' / 'wn fox'", betweenText(xml, QStringLiteral("__Annotation__range1")));
        QTextDocument again;
        check(DocumentIo::load(&again, dir + QStringLiteral("/enter.odt"), &err), "X Enter: reopened", err);
        check(Annotations::all(&again).size() == 2
                  && anchoredText(again, QStringLiteral("__Annotation__range1")) == QStringLiteral("bro/wn fox"),
              "X Enter: reload gives the same two comments", anchoredText(again, QStringLiteral("__Annotation__range1")));
    }
    for (const bool atStart : {false, true}) {   // paste of anchored text
        QTextDocument d;
        check(DocumentIo::load(&d, src, &err), "X paste: loaded", err);
        const int at = visibleText(d).indexOf(QStringLiteral("brown fox"));
        QTextCursor sel(&d);
        sel.setPosition(at);
        sel.setPosition(at + 9, QTextCursor::KeepAnchor);
        const QTextDocumentFragment frag = sel.selection();
        QTextCursor c(&d);
        if (atStart) {
            c.setPosition(0);
        } else {
            c.movePosition(QTextCursor::End);
        }
        c.insertFragment(frag);
        const QString tag = atStart ? QStringLiteral("X paste before: ") : QStringLiteral("X paste after: ");
        const QString xml = saveTo(&d, dir + QStringLiteral("/paste.odt"), &err);
        check(wellFormed(xml, &err), qPrintable(tag + QStringLiteral("saved well-formed")), err);
        check(countOf(xml, QStringLiteral("office:name=\"__Annotation__range1\"")) == 2
                  && annotationStarts(xml) == 2 && annotationEnds(xml) == 1,
              qPrintable(tag + QStringLiteral("office:name stays unique (one start, one end)")),
              QStringLiteral("names=%1 starts=%2 ends=%3")
                  .arg(countOf(xml, QStringLiteral("office:name=\"__Annotation__range1\"")))
                  .arg(annotationStarts(xml))
                  .arg(annotationEnds(xml)));
        check(betweenText(xml, QStringLiteral("__Annotation__range1")) == QStringLiteral("brown fox"),
              qPrintable(tag + QStringLiteral("the comment covers one 'brown fox' only (the first in the document)")),
              betweenText(xml, QStringLiteral("__Annotation__range1")));
        QTextDocument again;
        check(DocumentIo::load(&again, dir + QStringLiteral("/paste.odt"), &err), qPrintable(tag + QStringLiteral("reopened")), err);
        check(Annotations::all(&again).size() == 2, qPrintable(tag + QStringLiteral("reload: two comments")),
              QString::number(Annotations::all(&again).size()));
    }
}

QString sofficePath()
{
    return QStandardPaths::findExecutable(QStringLiteral("soffice"), {QStringLiteral("/usr/bin"), QStringLiteral("/usr/local/bin"),
                                                                     QStringLiteral("/opt/libreoffice/program")});
}

void testBreaksAndCaps(const QString &dir)
{
    QString err;
    const QString lb = QStringLiteral("<text:p>alpha<text:line-break/>beta gamma %1delta<office:annotation-end office:name=\"r1\"/> eps</text:p>")
                           .arg(range1Ann());
    const QString src = dir + QStringLiteral("/lb.odt");
    check(writeOdt(src, lb, &err), "B fixture", err);
    QTextDocument d;
    check(DocumentIo::load(&d, src, &err), "B loaded", err);
    check(visibleText(d) == QStringLiteral("alpha\nbeta gamma delta eps"), "B soft break is one character", visibleText(d));
    check(anchoredText(d, QStringLiteral("r1")) == QStringLiteral("delta"), "B load: the comment is on 'delta'",
          anchoredText(d, QStringLiteral("r1")));
    const QString out = dir + QStringLiteral("/lb-out.odt");
    const QString xml = saveTo(&d, out, &err);
    check(xml.contains(QStringLiteral("<text:line-break/>")), "B saved with a text:line-break");
    check(betweenText(xml, QStringLiteral("r1")) == QStringLiteral("delta"),
          "B save: the comment is on 'delta' after a soft break (not ' delt')", betweenText(xml, QStringLiteral("r1")));
    QTextDocument again;
    check(DocumentIo::load(&again, out, &err), "B reopened", err);
    check(anchoredText(again, QStringLiteral("r1")) == QStringLiteral("delta"), "B reload: still 'delta'",
          anchoredText(again, QStringLiteral("r1")));

    const QString soffice = sofficePath();
    if (soffice.isEmpty()) {
        std::printf("SKIP  B LibreOffice is not installed; the saved XML was checked directly\n");
    } else {
        QProcess lo;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.remove(QStringLiteral("LD_LIBRARY_PATH"));
        lo.setProcessEnvironment(env);
        lo.setWorkingDirectory(dir);
        lo.start(soffice, {QStringLiteral("--headless"), QStringLiteral("-env:UserInstallation=file://") + dir + QStringLiteral("/lo-profile"),
                           QStringLiteral("--convert-to"), QStringLiteral("fodt"), QStringLiteral("--outdir"), dir + QStringLiteral("/lo"), out});
        const bool finished = lo.waitForFinished(120000);
        QFile f(dir + QStringLiteral("/lo/lb-out.fodt"));
        const QString fodt = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        if (!finished || fodt.isEmpty()) {
            std::printf("SKIP  B LibreOffice did not convert the file (%s)\n", finished ? "no output" : "timeout");
        } else {
            QString mid;
            const QRegularExpression re(QStringLiteral("</office:annotation>(.*?)<office:annotation-end"),
                                        QRegularExpression::DotMatchesEverythingOption);
            const QRegularExpressionMatch m = re.match(fodt);
            if (m.hasMatch()) {
                mid = m.captured(1);
                mid.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
            }
            check(mid == QStringLiteral("delta"), "B LibreOffice reads the comment on 'delta'", mid);
        }
    }

    // A tab / soft break typed before the range moves the anchor, not the comment.
    for (const QString &ins : {QString(QChar(QChar::LineSeparator)), QStringLiteral("\t"), QStringLiteral("a\tb\u2028")}) {
        QTextDocument e;
        check(DocumentIo::load(&e, dir + QStringLiteral("/ep-in.odt"), &err), "B edit: loaded", err);
        QTextCursor c(&e);
        c.setPosition(0);
        c.insertText(ins);
        const QString exml = saveTo(&e, dir + QStringLiteral("/lb-edit.odt"), &err);
        check(betweenText(exml, QStringLiteral("__Annotation__range1")) == QStringLiteral("brown fox"),
              "B text/tab/soft break typed before the range keeps the anchor on 'brown fox'",
              betweenText(exml, QStringLiteral("__Annotation__range1")));
    }

    // text:c far beyond anything real is capped as the importer caps it (load).
    const QString big = QStringLiteral("<text:p>x<text:s text:c=\"2147483647\"/>%1Z<office:annotation-end office:name=\"r1\"/> y</text:p>")
                            .arg(range1Ann());
    check(writeOdt(dir + QStringLiteral("/big.odt"), big, &err), "B big text:c fixture", err);
    QTextDocument bd;
    check(DocumentIo::load(&bd, dir + QStringLiteral("/big.odt"), &err), "B big text:c loaded", err);
    check(anchoredText(bd, QStringLiteral("r1")) == QStringLiteral("Z"), "B load: a huge text:c does not overflow the anchor",
          anchoredText(bd, QStringLiteral("r1")));
    const QString bxml = saveTo(&bd, dir + QStringLiteral("/big-out.odt"), &err);
    check(startPrecedesEnd(bxml, QStringLiteral("r1")) && betweenText(bxml, QStringLiteral("r1")) == QStringLiteral("Z"),
          "B save after one huge text:c: start precedes end, mid is Z", betweenText(bxml, QStringLiteral("r1")));

    // Repro: 20,000 typed spaces then a range comment on the next letter.
    // Qt writes that run as text:c="19999" (or similar); a 10,000 cap on save
    // would put annotation-end before the start.
    {
        const QString fixture = dir + QStringLiteral("/ep-in.odt");
        if (!QFileInfo::exists(fixture)) {
            check(writeOdt(fixture, kBody, &err), "B 20k spaces: fixture", err);
        }
        QTextDocument d;
        check(DocumentIo::load(&d, fixture, &err), "B 20k spaces: loaded a comment fixture", err);
        QTextCursor c(&d);
        c.setPosition(0);
        c.insertText(QString(20000, QLatin1Char(' ')));
        const QString xml = saveTo(&d, dir + QStringLiteral("/spaces20k.odt"), &err);
        check(xml.contains(QRegularExpression(QStringLiteral("text:c=\"[1-9][0-9]{4,}"))),
              "B 20k spaces: Qt wrote a text:c of at least 10,000", xml.mid(xml.indexOf(QLatin1String("text:c=")), 24));
        check(startPrecedesEnd(xml, QStringLiteral("__Annotation__range1")),
              "B 20k typed spaces then a range: start precedes end");
        check(betweenText(xml, QStringLiteral("__Annotation__range1")) == QStringLiteral("brown fox"),
              "B 20k typed spaces then a range: mid is still 'brown fox'",
              betweenText(xml, QStringLiteral("__Annotation__range1")));
    }

    // Repro: two text:c="2147483647" runs (each capped to 10,000 on load) then
    // a range on the next letter; save must count the 20,000 loaded spaces in full.
    {
        const QString two = QStringLiteral("<text:p>x<text:s text:c=\"2147483647\"/><text:s text:c=\"2147483647\"/>%1Z"
                                           "<office:annotation-end office:name=\"r1\"/> y</text:p>")
                                .arg(range1Ann());
        check(writeOdt(dir + QStringLiteral("/two-huge.odt"), two, &err), "B two huge text:c fixture", err);
        QTextDocument d;
        check(DocumentIo::load(&d, dir + QStringLiteral("/two-huge.odt"), &err), "B two huge text:c loaded", err);
        check(anchoredText(d, QStringLiteral("r1")) == QStringLiteral("Z"),
              "B load: two huge text:c runs cap and the comment is on Z", anchoredText(d, QStringLiteral("r1")));
        const QString xml = saveTo(&d, dir + QStringLiteral("/two-huge-out.odt"), &err);
        check(startPrecedesEnd(xml, QStringLiteral("r1")),
              "B two huge text:c runs then save: start precedes end");
        check(betweenText(xml, QStringLiteral("r1")) == QStringLiteral("Z"),
              "B two huge text:c runs then save: mid is Z", betweenText(xml, QStringLiteral("r1")));
    }

}

void testExportsAndClear(const QString &dir)
{
    QString err;
    const QChar zw(0x200B);
    // Clear Formatting keeps the comments (the range and the point mark).
    {
        QTextDocument d;
        check(DocumentIo::load(&d, dir + QStringLiteral("/ep-in.odt"), &err), "C loaded", err);
        QTextCursor all(&d);
        all.select(QTextCursor::Document);
        QTextCharFormat plain;
        plain.setFontItalic(false);
        plain.setFontWeight(QFont::Normal);
        Annotations::setCharFormatKeepingComments(&all, plain);
        check(Annotations::all(&d).size() == 2 && anchoredText(d, QStringLiteral("__Annotation__range1")) == QStringLiteral("brown fox"),
              "C Clear Formatting leaves both comments on their text");
        const QString xml = saveTo(&d, dir + QStringLiteral("/clear.odt"), &err);
        check(annotationStarts(xml) == 2 && annotationEnds(xml) == 1 && !xml.contains(zw),
              "C ... and nothing stray (no zero-width space) is saved",
              QStringLiteral("starts=%1 ends=%2").arg(annotationStarts(xml)).arg(annotationEnds(xml)));
    }
    // A zero-width space the user typed is text; only the comment mark goes.
    {
        QTextDocument d;
        check(DocumentIo::load(&d, dir + QStringLiteral("/ep-in.odt"), &err), "C zwsp loaded", err);
        const int at = visibleText(d).indexOf(QStringLiteral("lazy"));
        QTextCursor c(&d);
        c.setPosition(at + 2);
        c.insertText(QString(zw), QTextCharFormat());
        const QString xml = saveTo(&d, dir + QStringLiteral("/zw.odt"), &err);
        check(xml.count(zw) == 1 && annotationStarts(xml) == 2, "C a typed zero-width space is saved; the comment mark is not",
              QString::number(xml.count(zw)));
        QTextDocument again;
        check(DocumentIo::load(&again, dir + QStringLiteral("/zw.odt"), &err), "C zwsp reopened", err);
        check(visibleText(again).count(zw) == 1 && Annotations::all(&again).size() == 2,
              "C ... and it is still there after reopening (the comment mark is added back)", QString::number(visibleText(again).count(zw)));
    }
    // Print copy, the joined book and EPUB carry no comment marks.
    {
        QTextDocument d;
        check(DocumentIo::load(&d, dir + QStringLiteral("/ep-in.odt"), &err), "U loaded", err);
        const int at = visibleText(d).indexOf(QStringLiteral("lazy"));
        QTextCursor c(&d);
        c.setPosition(at + 2);
        c.insertText(QString(zw), QTextCharFormat()); // the user's own, kept
        check(d.toPlainText().count(zw) == 2, "U the document has a comment mark and a typed zero-width space",
              QString::number(d.toPlainText().count(zw)));
        std::unique_ptr<QTextDocument> pc(PrintLayout::copyForPrint(d));
        check(pc->toPlainText().count(zw) == 1 && !pc->toPlainText().contains(QStringLiteral("comment")),
              "U print copy: the comment mark is gone, the typed zero-width space stays",
              QString::number(pc->toPlainText().count(zw)));
        check(d.toPlainText().count(zw) == 2, "U ... and the editor's document is untouched");
    }
    {
        const QString bdir = dir + QStringLiteral("/book");
        QDir().mkpath(bdir);
        QString e2;
        check(writeOdt(bdir + QStringLiteral("/01 Comments.odt"), kBody, &e2), "U book chapter written", e2);
        BookManifest book = BookManifest::fromFolder(bdir);
        book.setTitle(QStringLiteral("Comments"));
        check(book.count() == 1, "U one chapter");
        const QPageLayout layout(QPageSize(QPageSize::A5), QPageLayout::Portrait, QMarginsF(15, 15, 15, 20), QPageLayout::Millimeter);
        PrintLayout::Page page;
        page.sheetMm = PrintLayout::sheetSizeMm(layout);
        page.marginsMm = layout.margins(QPageLayout::Millimeter);
        BookExport::Options opt;
        BookExport::Result r = BookExport::build(book, opt, page, QFont(QStringLiteral("Sans Serif"), 12));
        const QString joined = r.doc ? r.doc->toPlainText() : QString();
        check(r.chapters == 1 && joined.contains(QStringLiteral("brown fox")) && !joined.contains(zw)
                  && !joined.contains(QStringLiteral("range comment")),
              "U joined book (print/PDF): no comment text and no comment mark", QString::number(joined.count(zw)));
        const QString epub = dir + QStringLiteral("/comments.epub");
        check(BookExport::writeEpub(book, opt, epub, &e2), "U EPUB written", e2);
        const QString ch = member(epub, QStringLiteral("OEBPS/ch01.xhtml"));
        check(ch.contains(QStringLiteral("brown fox")) && !ch.contains(zw) && !ch.contains(QStringLiteral("range comment"))
                  && !ch.contains(QStringLiteral("Stephen B. Johnson")),
              "U EPUB chapter: comments skipped and no zero-width mark", QString::number(ch.count(zw)));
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
    testAfterPoint(tmp.path());
    testPlainExport(tmp.path());
    testMultiParagraph(tmp.path());
    testEnterAndPaste(tmp.path());
    testBreaksAndCaps(tmp.path());
    testExportsAndClear(tmp.path());
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "all passed", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
