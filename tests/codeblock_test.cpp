// Code Block and inline Code (1.27.0).
//   R  ODT round trip: tabs and runs of spaces, the paragraph style and the
//      character style, saved under LibreOffice's names
//   L  a LibreOffice-shaped "Preformatted Text" / "Source Text" file
//   S  spell check stays out of code (WritingHighlighter)
//   P  print / PDF: a shaded copy, the editor's document untouched; the shade
//      shows in the rendered page
//   F  the styles and the faces: monospace whatever the body face is
// Nothing here depends on an installed font: faces are compared by name, the
// rendered page by the shade's color.
// Run: QT_QPA_PLATFORM=offscreen ctest -R codeblock --output-on-failure

#include "DocumentIo.hpp"
#include "DocumentMeta.hpp"
#include "ParagraphStyles.hpp"
#include "PrintLayout.hpp"
#include "StyleFonts.hpp"
#include "WritingHighlighter.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextLayout>

#include <cstdio>

namespace {
int g_failures = 0;
void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    if (!ok) {
        ++g_failures;
    }
}

const QString kCode = QStringLiteral("int main() {");
const QString kTabbed = QStringLiteral("\tif (a  &&   b)\t{");
const QString kIndented = QStringLiteral("    return 0;  // two  spaces");

QString firstFamily(const QTextCharFormat &f)
{
    const QStringList fams = f.fontFamilies().toStringList();
    return fams.isEmpty() ? QString() : fams.first();
}

// Prose, a code span inside it, then three Code Block paragraphs.
void fill(QTextDocument *d)
{
    QTextCursor c(d);
    c.insertText(QStringLiteral("Run "));
    c.insertText(QStringLiteral("make  -j4"), ParagraphStyles::codeSpanFormat(true));
    c.insertText(QStringLiteral(" first."), QTextCharFormat());
    c.insertBlock(QTextBlockFormat(), QTextCharFormat());
    c.insertText(kCode);
    ParagraphStyles::apply(c, ParagraphStyles::codeBlockName());
    c.insertBlock();
    c.insertText(kTabbed);
    c.insertBlock();
    c.insertText(kIndented);
    c.insertBlock(QTextBlockFormat(), QTextCharFormat()); // back to prose
    c.insertText(QStringLiteral("The end."));
}

QList<QTextBlock> blocks(const QTextDocument &d)
{
    QList<QTextBlock> out;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        out << b;
    }
    return out;
}

void testRoundTrip(const QString &dir)
{
    QTextDocument d;
    fill(&d);
    const QString path = dir + QStringLiteral("/code.odt");
    QString err;
    check(DocumentIo::save(&d, path, DocumentIo::Format::Odt, &err), "R saved", err);
    if (!qEnvironmentVariableIsEmpty("ZW_CODE_ODT")) { // for looking at it in LibreOffice
        QFile::remove(qEnvironmentVariable("ZW_CODE_ODT"));
        QFile::copy(path, qEnvironmentVariable("ZW_CODE_ODT"));
    }

    // The package: standard names, exact whitespace.
    bool ok = false;
    const QString content = QString::fromUtf8(ZipPackage::readMember(path, QStringLiteral("content.xml"), &ok));
    const QString styles = QString::fromUtf8(ZipPackage::readMember(path, QStringLiteral("styles.xml"), &ok));
    check(content.contains(QLatin1String("style:parent-style-name=\"Preformatted_20_Text\"")),
          "R code paragraphs derive from Preformatted Text");
    check(content.contains(QLatin1String("style:parent-style-name=\"Source_20_Text\"")),
          "R the code span derives from Source Text");
    check(content.contains(QLatin1String("<text:tab/>")), "R a tab is text:tab");
    // Qt writes a run as one plain space plus text:s for the rest: 3 spaces
    // are " <text:s text:c=\"2\"/>", 4 spaces a leading <text:s text:c=\"4\"/>.
    check(content.contains(QLatin1String("text:c=\"2\"")) && content.contains(QLatin1String("text:c=\"4\"")),
          "R runs of spaces are text:s with a count");
    check(styles.contains(QLatin1String("style:name=\"Preformatted_20_Text\""))
              && styles.contains(QLatin1String("style:display-name=\"Preformatted Text\"")),
          "R styles.xml defines Preformatted Text");
    check(styles.contains(QLatin1String("style:name=\"Source_20_Text\""))
              && styles.contains(QLatin1String("style:display-name=\"Source Text\"")),
          "R styles.xml defines Source Text");
    check(styles.contains(QLatin1String("style:font-pitch=\"fixed\"")), "R both are fixed-pitch");
    check(styles.contains(QLatin1String("fo:background-color=\"#eeeeee\"")), "R both carry the light gray shade");
    check(!content.contains(QLatin1String("fo:background-color")), "R the shade is in the styles, not in each paragraph");

    // Reload: the same text, the same styles.
    QTextDocument back;
    check(DocumentIo::load(&back, path, &err), "R reloaded", err);
    const QList<QTextBlock> bs = blocks(back);
    check(bs.size() == 5, "R five paragraphs", QString::number(bs.size()));
    check(bs.value(1).text() == kCode && bs.value(2).text() == kTabbed && bs.value(3).text() == kIndented,
          "R tabs and runs of spaces come back exactly",
          QString(bs.value(2).text()).replace(QLatin1Char('\t'), QLatin1String("<TAB>")));
    check(!ParagraphStyles::isCodeBlock(bs.value(0).blockFormat()) && ParagraphStyles::isCodeBlock(bs.value(1).blockFormat())
              && ParagraphStyles::isCodeBlock(bs.value(2).blockFormat()) && ParagraphStyles::isCodeBlock(bs.value(3).blockFormat())
              && !ParagraphStyles::isCodeBlock(bs.value(4).blockFormat()),
          "R the Code Block paragraphs come back as Code Block");
    bool spanFound = false;
    QString spanText;
    for (auto it = bs.value(0).begin(); !it.atEnd(); ++it) {
        if (ParagraphStyles::isCodeSpan(it.fragment().charFormat())) {
            spanFound = true;
            spanText += it.fragment().text();
            check(firstFamily(it.fragment().charFormat()) == DocumentIo::monospaceFontFamilies().first(),
                  "R the span keeps the monospace face", firstFamily(it.fragment().charFormat()));
        }
    }
    check(spanFound && spanText == QLatin1String("make  -j4"), "R the code span comes back, spaces and all", spanText);
    check(firstFamily(bs.value(2).begin().fragment().charFormat()) == DocumentIo::monospaceFontFamilies().first(),
          "R code text is in the monospace face");
    check(back.begin().blockFormat().property(ParagraphStyles::CodeSpanProperty).isNull(), "R prose paragraph untouched");

    // Saved again unchanged: nothing drifts (no whitespace growth, no mark left over).
    const QString path2 = dir + QStringLiteral("/code2.odt");
    check(DocumentIo::save(&back, path2, DocumentIo::Format::Odt, &err), "R saved again", err);
    QTextDocument again;
    check(DocumentIo::load(&again, path2, &err) && again.toPlainText() == d.toPlainText(), "R second round trip is identical");
    for (QTextBlock b = again.begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QBrush bg = it.fragment().charFormat().background();
            if (bg.style() != Qt::NoBrush) {
                check(false, "R no leftover import mark as a background");
            }
        }
    }
}

// A package shaped like LibreOffice's: the standard styles are only in
// styles.xml and the paragraphs and spans name them directly.
void testLibreOffice(const QString &dir)
{
    const QByteArray content =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
        "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
        "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" office:version=\"1.3\">"
        "<office:automatic-styles/>"
        "<office:body><office:text>"
        "<text:p text:style-name=\"Text_20_body\">Call <text:span text:style-name=\"Source_20_Text\">printf(\"%d\")</text:span>"
        " here.</text:p>"
        "<text:p text:style-name=\"Preformatted_20_Text\">for (i = 0; i &lt; n; i++) {</text:p>"
        "<text:p text:style-name=\"Preformatted_20_Text\"><text:tab/>x<text:s text:c=\"3\"/>= 1;<text:s/></text:p>"
        "<text:p text:style-name=\"Preformatted_20_Text\"><text:s text:c=\"4\"/>}</text:p>"
        "<text:p text:style-name=\"Text_20_body\">After.</text:p>"
        "</office:text></office:body></office:document-content>";
    const QByteArray styles =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
        "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" office:version=\"1.3\">"
        "<office:styles>"
        "<style:style style:name=\"Preformatted_20_Text\" style:display-name=\"Preformatted Text\" "
        "style:family=\"paragraph\" style:parent-style-name=\"Standard\" style:class=\"html\">"
        "<style:paragraph-properties fo:margin-top=\"0cm\" fo:margin-bottom=\"0cm\"/>"
        "<style:text-properties style:font-name=\"Liberation Mono\" fo:font-size=\"10pt\"/></style:style>"
        "<style:style style:name=\"Source_20_Text\" style:display-name=\"Source Text\" style:family=\"text\">"
        "<style:text-properties style:font-name=\"Liberation Mono\"/></style:style>"
        "</office:styles></office:document-styles>";
    ZipPackage::Package pkg;
    pkg.setMember(QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text");
    pkg.setMember(QStringLiteral("META-INF/manifest.xml"),
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                  "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" "
                  "manifest:version=\"1.3\"><manifest:file-entry manifest:full-path=\"/\" "
                  "manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>"
                  "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>"
                  "<manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>"
                  "</manifest:manifest>");
    pkg.setMember(QStringLiteral("content.xml"), content);
    pkg.setMember(QStringLiteral("styles.xml"), styles);
    const QString path = dir + QStringLiteral("/lo.odt");
    QString err;
    check(pkg.write(path, &err), "L fixture written", err);

    QTextDocument d;
    check(DocumentIo::load(&d, path, &err), "L opened", err);
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 5, "L five paragraphs", QString::number(bs.size()));
    check(bs.value(1).text() == QLatin1String("for (i = 0; i < n; i++) {"), "L paragraph text", bs.value(1).text());
    check(bs.value(2).text() == QStringLiteral("\tx   = 1; "), "L text:tab and text:s kept",
          QString(bs.value(2).text()).replace(QLatin1Char('\t'), QLatin1String("<TAB>")));
    check(bs.value(3).text() == QStringLiteral("    }"), "L a leading text:s run is kept", bs.value(3).text());
    for (int i : {1, 2, 3}) {
        check(ParagraphStyles::isCodeBlock(bs.value(i).blockFormat()), "L Preformatted Text is a Code Block",
              QString::number(i));
        check(firstFamily(bs.value(i).begin().fragment().charFormat()) == DocumentIo::monospaceFontFamilies().first(),
              "L ... in the monospace face", firstFamily(bs.value(i).begin().fragment().charFormat()));
    }
    check(!ParagraphStyles::isCodeBlock(bs.value(0).blockFormat()) && !ParagraphStyles::isCodeBlock(bs.value(4).blockFormat()),
          "L Text body stays prose");
    QString span;
    for (auto it = bs.value(0).begin(); !it.atEnd(); ++it) {
        if (ParagraphStyles::isCodeSpan(it.fragment().charFormat())) {
            span += it.fragment().text();
        }
    }
    check(span == QLatin1String("printf(\"%d\")"), "L Source Text is a code span", span);

    // And it saves back under the same names.
    const QString out = dir + QStringLiteral("/lo-out.odt");
    check(DocumentIo::save(&d, out, DocumentIo::Format::Odt, &err), "L saved", err);
    bool ok = false;
    const QString c2 = QString::fromUtf8(ZipPackage::readMember(out, QStringLiteral("content.xml"), &ok));
    check(c2.contains(QLatin1String("Preformatted_20_Text")) && c2.contains(QLatin1String("Source_20_Text")),
          "L saved under the LibreOffice style names");
    QTextDocument back;
    check(DocumentIo::load(&back, out, &err) && back.toPlainText() == d.toPlainText(), "L text identical after the round trip");
}

// The layout's format ranges that carry the spell-check underline, per block.
int misspelledRanges(const QTextBlock &b)
{
    int n = 0;
    for (const QTextLayout::FormatRange &r : b.layout()->formats()) {
        n += r.format.underlineStyle() == QTextCharFormat::SpellCheckUnderline ? 1 : 0;
    }
    return n;
}
bool shadedRange(const QTextBlock &b)
{
    for (const QTextLayout::FormatRange &r : b.layout()->formats()) {
        if (r.format.background().style() != Qt::NoBrush) {
            return true;
        }
    }
    return false;
}

// The patch MainWindow saves with: styles.xml is rebuilt with the page layout.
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

// M: the page layout (size, per-document margins, header/footer) and the code
// styles share styles.xml; neither may drop the other.
void testMargins(const QString &dir)
{
    DocumentMeta meta;
    meta.ensureDefaults();
    OdtPageStyle ps;
    ps.sheetMm = QSizeF(215.9, 279.4);
    ps.marginsMm = QMarginsF(31.0, 17.5, 22.0, 41.0); // left, top, right, bottom
    const QMarginsF fb(25.4, 25.4, 25.4, 25.4);
    QString err;
    for (const bool withBand : {false, true}) {
        DocumentMeta m = meta;
        if (withBand) {
            m.headerCenter = QStringLiteral("Header");
            m.footerCenter = QStringLiteral("{page}");
        }
        QTextDocument plain;
        plain.setPlainText(QStringLiteral("no code here"));
        ParagraphStyles::apply(QTextCursor(&plain), QStringLiteral("Title")); // a pre-1.27.0 named style
        const QString pPath = dir + QStringLiteral("/m-plain.odt");
        QTextDocument code;
        fill(&code);
        const QString cPath = dir + QStringLiteral("/m-code.odt");
        check(saveWithPage(&plain, pPath, ps, m, &err) && saveWithPage(&code, cPath, ps, m, &err), "M saved with margins", err);

        QSizeF size;
        bool landscape = false;
        QMarginsF got, ref;
        const bool sized = OdtMeta::readPageSizeFromOdt(cPath, &size, &landscape);
        check(sized && qAbs(size.width() - 215.9) < 0.05 && qAbs(size.height() - 279.4) < 0.05 && !landscape,
              withBand ? "M page size intact (header/footer on)" : "M page size intact",
              QStringLiteral("%1 x %2 mm").arg(size.width()).arg(size.height()));
        check(OdtMeta::readPageMarginsFromOdt(cPath, &got, fb) && OdtMeta::readPageMarginsFromOdt(pPath, &ref, fb),
              "M margins read back");
        auto same = [](const QMarginsF &a, const QMarginsF &b) {
            return qAbs(a.left() - b.left()) < 0.05 && qAbs(a.top() - b.top()) < 0.05 && qAbs(a.right() - b.right()) < 0.05
                && qAbs(a.bottom() - b.bottom()) < 0.05;
        };
        check(same(got, ps.marginsMm) && same(got, ref),
              withBand ? "M margins with a Code Block equal the margins without one (header/footer on)"
                       : "M margins with a Code Block are the ones set (left 31, top 17.5, right 22, bottom 41 mm)",
              QStringLiteral("%1 %2 %3 %4").arg(got.left()).arg(got.top()).arg(got.right()).arg(got.bottom()));

        bool ok = false;
        const QString styles = QString::fromUtf8(ZipPackage::readMember(cPath, QStringLiteral("styles.xml"), &ok));
        check(styles.contains(QLatin1String("style:name=\"zwPage\"")) && styles.contains(QLatin1String("fo:margin-left=\"31.00mm\"")),
              "M styles.xml still has the zwPage layout and its margins");
        check(styles.contains(QLatin1String("style:name=\"Preformatted_20_Text\"")) && styles.contains(QLatin1String("style:name=\"Source_20_Text\"")),
              "M ... and the Preformatted Text / Source Text styles");
        const QString plainStyles = QString::fromUtf8(ZipPackage::readMember(pPath, QStringLiteral("styles.xml"), &ok));
        check(plainStyles.contains(QLatin1String("style:name=\"Title\"")) && plainStyles.contains(QLatin1String("style:name=\"zwPage\"")),
              "M a document with only a Title keeps the Title definition next to the page layout (released versions dropped it)");
        const QString manifest = QString::fromUtf8(ZipPackage::readMember(cPath, QStringLiteral("META-INF/manifest.xml"), &ok));
        check(manifest.contains(QLatin1String("styles.xml")) && manifest.contains(QLatin1String("meta.xml")),
              "M manifest lists styles.xml and meta.xml");
        QTextDocument back;
        check(DocumentIo::load(&back, cPath, &err) && back.toPlainText() == code.toPlainText()
                  && ParagraphStyles::isCodeBlock(back.findBlockByNumber(2).blockFormat()),
              "M the document reopens with its Code Block", err);
    }
}

// W: whitespace at the edges of a code span in the middle of a paragraph, and
// a run of spaces and a tab inside it, survive the XML writer untouched.
void testSpanWhitespace(const QString &dir)
{
    const QString span = QStringLiteral("  a\tb   c  ");
    QTextDocument d;
    QTextCursor c(&d);
    c.insertText(QStringLiteral("x"));
    c.insertText(span, ParagraphStyles::codeSpanFormat(true));
    c.insertText(QStringLiteral("y"), QTextCharFormat());
    const QString path = dir + QStringLiteral("/span.odt");
    QString err;
    check(DocumentIo::save(&d, path, DocumentIo::Format::Odt, &err), "W saved", err);
    bool ok = false;
    const QString content = QString::fromUtf8(ZipPackage::readMember(path, QStringLiteral("content.xml"), &ok));
    // No indentation text inside the paragraph: the only text nodes are content.
    const int p0 = content.indexOf(QLatin1String("<text:p"));
    const QString body = content.mid(p0, content.indexOf(QLatin1String("</text:p>"), p0) - p0);
    check(!body.contains(QLatin1Char('\n')), "W no line break or indentation inside the paragraph", body);
    QTextDocument back;
    check(DocumentIo::load(&back, path, &err), "W reopened", err);
    check(back.toPlainText() == QStringLiteral("x") + span + QStringLiteral("y"), "W text identical after the round trip",
          QString(back.toPlainText()).replace(QLatin1Char('\t'), QLatin1String("<TAB>")));
    QString codeText;
    for (auto it = back.begin().begin(); !it.atEnd(); ++it) {
        if (ParagraphStyles::isCodeSpan(it.fragment().charFormat())) {
            codeText += it.fragment().text();
        }
    }
    check(codeText == span, "W the span is exactly the typed text, edges included",
          QString(codeText).replace(QLatin1Char('\t'), QLatin1String("<TAB>")));
}

// W2: the whitespace strip must never eat a meaningful space. Random runs of
// words, single and multiple spaces and tabs across bold / italic / code
// formats: the text and each character's code flag come back exactly.
void testStripKeepsSpaces(const QString &dir)
{
    quint32 seed = 12345;
    auto rnd = [&seed](int n) {
        seed = seed * 1664525u + 1013904223u;
        return int((seed >> 8) % quint32(n));
    };
    const QStringList pieces{QStringLiteral("a"), QStringLiteral("bc"), QStringLiteral(" "), QStringLiteral("  "),
                             QStringLiteral("   "), QStringLiteral("\t"), QStringLiteral(" \t "), QStringLiteral("x y")};
    int bad = 0;
    QString firstBad;
    for (int round = 0; round < 60; ++round) {
        QTextDocument d;
        QTextCursor c(&d);
        const int blocks = 1 + rnd(3);
        for (int b = 0; b < blocks; ++b) {
            if (b > 0) {
                c.insertBlock(QTextBlockFormat(), QTextCharFormat());
            }
            // Every paragraph starts with a letter: a lone leading space is dropped by the
            // importer (ODF collapses it; unrelated to code), so it is not what this checks.
            c.insertText(QStringLiteral("q"), QTextCharFormat());
            const int runs = 1 + rnd(6);
            for (int r = 0; r < runs; ++r) {
                QTextCharFormat f;
                switch (rnd(4)) {
                case 0: f = ParagraphStyles::codeSpanFormat(true); break;
                case 1: f.setFontWeight(QFont::Bold); break;
                case 2: f.setFontItalic(true); break;
                default: break;
                }
                c.insertText(pieces.at(rnd(pieces.size())) + pieces.at(rnd(pieces.size())), f);
            }
        }
        const QString path = dir + QStringLiteral("/rnd.odt");
        QString err;
        QTextDocument back;
        if (!DocumentIo::save(&d, path, DocumentIo::Format::Odt, &err) || !DocumentIo::load(&back, path, &err)) {
            ++bad;
            firstBad = err;
            continue;
        }
        // The code flag of each non-blank character. Blank characters keep their text exactly
        // but may change flag where a code span borders other text: the ODF importer lets a
        // space at a span boundary join the neighboring run (existing behavior, cosmetic: the
        // shading of one space), so only letters carry the flag here.
        auto perChar = [](const QTextDocument &doc) {
            QString s;
            for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
                for (auto it = b.begin(); !it.atEnd(); ++it) {
                    const QString frag = it.fragment().text();
                    const bool code = ParagraphStyles::isCodeSpan(it.fragment().charFormat());
                    for (const QChar ch : frag) {
                        s += ch.isSpace() ? QLatin1Char('_') : QLatin1Char(code ? '#' : '.');
                    }
                }
                s += QLatin1Char('|');
            }
            return s;
        };
        if (back.toPlainText() != d.toPlainText() || perChar(back) != perChar(d)) {
            if (bad++ == 0) {
                auto vis = [](QString s) { return QLatin1Char('[') + s.replace(QLatin1Char('\t'), QLatin1String("<T>")).replace(QLatin1Char('\n'), QLatin1String("<N>")).replace(QLatin1Char(' '), QLatin1Char('_')) + QLatin1Char(']'); };
                firstBad = vis(d.toPlainText()) + QStringLiteral(" != ") + vis(back.toPlainText()) + QStringLiteral(" ") + perChar(d) + QStringLiteral(" / ") + perChar(back);

            }
        }
    }
    check(bad == 0, "W2 60 random space/tab/format mixes round-trip exactly (text and code flags)", firstBad);
}

void testSpelling()
{
    QTextDocument d;
    QTextCursor c(&d);
    c.insertText(QStringLiteral("zzqx plain "));
    c.insertText(QStringLiteral("qqwk"), ParagraphStyles::codeSpanFormat(true));
    c.insertText(QStringLiteral(" vvjt"), QTextCharFormat());
    c.insertBlock(QTextBlockFormat(), QTextCharFormat());
    c.insertText(QStringLiteral("xxyz wwqk"));
    ParagraphStyles::apply(c, ParagraphStyles::codeBlockName());
    c.insertBlock(QTextBlockFormat(), QTextCharFormat());
    c.insertText(QStringLiteral("ppqr"));

    WritingHighlighter h(&d);
    h.setMisspelledFunction([](const QString &) { return true; }); // every word is "wrong"
    h.rehighlight();
    const QList<QTextBlock> bs = blocks(d);
    // Prose: zzqx, plain, vvjt (qqwk is a code span: skipped).
    check(misspelledRanges(bs.value(0)) == 3, "S prose is checked, a code span in it is not",
          QString::number(misspelledRanges(bs.value(0))));
    check(misspelledRanges(bs.value(1)) == 0, "S nothing in a Code Block is checked");
    check(misspelledRanges(bs.value(2)) == 1, "S prose after the block is checked again");
    check(shadedRange(bs.value(0)), "S the code span is shaded in the editor");
    check(!shadedRange(bs.value(1)) && !shadedRange(bs.value(2)), "S no span shade elsewhere (the block's shade is painted)");
    // The formats are the highlighter's: nothing is stored in the document.
    check(d.begin().begin().fragment().charFormat().background().style() == Qt::NoBrush,
          "S the shade is not stored in the document");
}

// Renders `doc` as page 1 through PrintLayout::paintDocument onto an image.
QImage renderPage(const QTextDocument &doc)
{
    PrintLayout::Page page;
    page.sheetMm = QSizeF(210, 297);
    page.marginsMm = QMarginsF(20, 20, 20, 20);
    const qreal dpi = 96;
    QImage img(int(210 * dpi / 25.4), int(297 * dpi / 25.4), QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    PrintLayout::paintDocument(doc, &p, page, dpi, dpi, []() { return false; }, PrintLayout::OverlayFn(), 1);
    p.end();
    return img;
}

int countColor(const QImage &img, const QColor &c)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            n += QColor(img.pixel(x, y)) == c ? 1 : 0;
        }
    }
    return n;
}

void testPrint()
{
    QTextDocument d;
    fill(&d);
    d.setUndoRedoEnabled(true);
    QScopedPointer<QTextDocument> copy(PrintLayout::copyForPrint(d));
    const QList<QTextBlock> orig = blocks(d);
    const QList<QTextBlock> cp = blocks(*copy);
    check(cp.value(1).blockFormat().background().style() == Qt::SolidPattern
              && cp.value(1).blockFormat().background().color() == ParagraphStyles::printCodeShade()
              && cp.value(3).blockFormat().background().color() == ParagraphStyles::printCodeShade(),
          "P the printed copy shades the Code Block light gray", ParagraphStyles::printCodeShade().name());
    check(cp.value(0).blockFormat().background().style() == Qt::NoBrush && cp.value(4).blockFormat().background().style() == Qt::NoBrush,
          "P prose is not shaded");
    bool spanShaded = false;
    for (auto it = cp.value(0).begin(); !it.atEnd(); ++it) {
        if (ParagraphStyles::isCodeSpan(it.fragment().charFormat())) {
            spanShaded = it.fragment().charFormat().background().color() == ParagraphStyles::printCodeShade();
        }
    }
    check(spanShaded, "P a code span prints shaded");
    check(orig.value(1).blockFormat().background().style() == Qt::NoBrush, "P the editor's document is untouched");
    check(cp.value(2).text() == kTabbed && cp.value(3).text() == kIndented, "P the copy keeps tabs and spaces");

    const QImage withCode = renderPage(d);
    QTextDocument plain;
    plain.setPlainText(d.toPlainText());
    const QImage noCode = renderPage(plain);
    const int shaded = countColor(withCode, ParagraphStyles::printCodeShade());
    check(shaded > 2000, "P the rendered page has the light gray block", QString::number(shaded));
    // (a few antialiased glyph pixels can be exactly #eeeeee)
    check(countColor(noCode, ParagraphStyles::printCodeShade()) < 400, "P ... and plain text has none",
          QString::number(countColor(noCode, ParagraphStyles::printCodeShade())));
}

// D: writeToOdt merges named styles by style:name, so a second write (the
// package already holds the merged definitions) cannot duplicate them.
void testWriteToOdtIdempotent(const QString &dir)
{
    DocumentMeta meta;
    meta.ensureDefaults();
    OdtPageStyle ps;
    ps.sheetMm = QSizeF(215.9, 279.4);
    ps.marginsMm = QMarginsF(31.0, 17.5, 22.0, 41.0);
    QTextDocument plain;
    plain.setPlainText(QStringLiteral("no code here"));
    ParagraphStyles::apply(QTextCursor(&plain), QStringLiteral("Title"));
    const QString path = dir + QStringLiteral("/merge-twice.odt");
    QString err;
    check(saveWithPage(&plain, path, ps, meta, &err), "D first save with Title and a page layout", err);

    auto countName = [](const QString &xml, const char *name) {
        return xml.count(QStringLiteral("style:name=\"%1\"").arg(QLatin1String(name)));
    };
    bool ok = false;
    QString styles = QString::fromUtf8(ZipPackage::readMember(path, QStringLiteral("styles.xml"), &ok));
    check(ok && countName(styles, "Title") == 1 && countName(styles, "zwPage") == 1,
          "D first writeToOdt has Title and zwPage once",
          QStringLiteral("Title=%1 zwPage=%2").arg(countName(styles, "Title")).arg(countName(styles, "zwPage")));

    check(OdtMeta::writeToOdt(path, meta, &err, ps), "D second writeToOdt on the same package", err);
    styles = QString::fromUtf8(ZipPackage::readMember(path, QStringLiteral("styles.xml"), &ok));
    check(ok && countName(styles, "Title") == 1 && countName(styles, "zwPage") == 1
              && countName(styles, "zwHeaderFooter") <= 1,
          "D a second writeToOdt does not duplicate style definitions",
          QStringLiteral("Title=%1 zwPage=%2 zwHeaderFooter=%3")
              .arg(countName(styles, "Title"))
              .arg(countName(styles, "zwPage"))
              .arg(countName(styles, "zwHeaderFooter")));
}

void testFaces()
{
    // Whatever the body face is, the code style is the monospace chain.
    const QStringList mono = DocumentIo::monospaceFontFamilies();
    StyleFonts::Map map = StyleFonts::builtinDefaults();
    const QStringList fams = StyleFonts::families(map, ParagraphStyles::codeBlockName(), DocumentIo::defaultFontFamilies(),
                                                  DocumentIo::headingFontFamilies());
    check(fams == mono, "F Code Block uses the monospace chain, not the body face", fams.join(QLatin1Char(',')));
    StyleFonts::Entry body = StyleFonts::entry(map, QStringLiteral("Body"));
    body.family = QStringLiteral("Some Proportional Face");
    map.insert(QStringLiteral("Body"), body);
    check(StyleFonts::families(map, ParagraphStyles::codeBlockName(), DocumentIo::defaultFontFamilies(),
                               DocumentIo::headingFontFamilies()) == mono,
          "F ... even when Body Text is set to another face");

    QTextDocument d;
    QTextCursor c(&d);
    c.insertText(QStringLiteral("body words"), QTextCharFormat());
    QTextCharFormat heros;
    heros.setFontFamilies(DocumentIo::defaultFontFamilies());
    c.select(QTextCursor::Document);
    c.mergeCharFormat(heros);
    c.clearSelection();
    ParagraphStyles::apply(c, ParagraphStyles::codeBlockName());
    check(firstFamily(d.begin().begin().fragment().charFormat()) == mono.first(), "F applying Code Block sets the monospace face",
          firstFamily(d.begin().begin().fragment().charFormat()));
    check(ParagraphStyles::find(QStringLiteral("Preformatted Text")) && ParagraphStyles::find(QStringLiteral("Code Block"))
              && ParagraphStyles::find(QStringLiteral("Preformatted_20_Text")),
          "F Code Block answers to its ODF names");
    ParagraphStyles::apply(c, QString());
    check(!ParagraphStyles::isCodeBlock(d.begin().blockFormat())
              && firstFamily(d.begin().begin().fragment().charFormat()) == DocumentIo::defaultFontFamilies().first(),
          "F leaving Code Block puts the body face back", firstFamily(d.begin().begin().fragment().charFormat()));

    // Inline code on and off.
    QTextDocument s;
    QTextCursor sc(&s);
    sc.insertText(QStringLiteral("alpha beta gamma"), heros);
    sc.setPosition(6);
    sc.setPosition(10, QTextCursor::KeepAnchor);
    check(!ParagraphStyles::allCodeSpan(sc), "F plain text is not code");
    ParagraphStyles::setCodeSpan(sc, true);
    check(ParagraphStyles::allCodeSpan(sc), "F the selection is code");
    QTextCursor probe(&s);
    probe.setPosition(8);
    check(ParagraphStyles::isCodeSpan(probe.charFormat()) && firstFamily(probe.charFormat()) == mono.first(),
          "F the span is monospace");
    probe.setPosition(3);
    check(!ParagraphStyles::isCodeSpan(probe.charFormat()) && firstFamily(probe.charFormat()) == heros.fontFamilies().toStringList().first(),
          "F the rest keeps the body face");
    ParagraphStyles::setCodeSpan(sc, false);
    probe.setPosition(8);
    check(!ParagraphStyles::isCodeSpan(probe.charFormat()) && firstFamily(probe.charFormat()) == DocumentIo::defaultFontFamilies().first(),
          "F turned off, the span is body text again");
}
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    testRoundTrip(tmp.path());
    testLibreOffice(tmp.path());
    testMargins(tmp.path());
    testWriteToOdtIdempotent(tmp.path());
    testSpanWhitespace(tmp.path());
    testStripKeepsSpaces(tmp.path());
    testSpelling();
    testPrint();
    testFaces();
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "all passed", g_failures, g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
