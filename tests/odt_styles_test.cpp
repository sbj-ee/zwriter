// ODT named styles (1.30.0, ctest, headless): paragraph margins, indents, line
// spacing and fonts come from the named styles of styles.xml, through
// style:parent-style-name (cycles included) down to the default style, and
// automatic styles in content.xml override them.
//   L  tests/data/lo-named-styles.odt, written by LibreOffice itself (made from
//      tests/data/lo-named-styles-source.fodt with
//      `soffice --headless --convert-to odt:writer8`): Heading 1 / 2, Text body,
//      Quotations, an automatic style on Text body, Standard, default style
//   C  a chain written by hand: default style, parents, automatic override, % sizes
//   Y  a style that is its own ancestor does not hang the import
//   U  cm / mm / in / pt / pc lengths, the fo:margin shorthand, % and exact line height
//   N  a paragraph without a style, and a file without styles.xml
// Run: QT_QPA_PLATFORM=offscreen ctest --output-on-failure
#include "DocumentIo.hpp"
#include "ZipPackage.hpp"
#include "ParagraphStyles.hpp"

#include <QApplication>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextFragment>
#include <QtMath>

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

bool near(qreal a, qreal b, qreal tol = 0.06)
{
    return qAbs(a - b) <= tol;
}

// Qt's HTML import keeps margins and indents in whole pixels.
bool px(qreal a, qreal b)
{
    return qAbs(a - b) <= 0.51;
}

QString num(qreal v)
{
    return QString::number(v, 'f', 2);
}

QList<QTextBlock> blocks(const QTextDocument &d)
{
    QList<QTextBlock> out;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        out.append(b);
    }
    return out;
}

// Format of the first text run of a block.
QTextCharFormat run(const QTextBlock &b)
{
    return b.begin().atEnd() ? QTextCharFormat() : b.begin().fragment().charFormat();
}

QString family(const QTextBlock &b)
{
    const QStringList f = run(b).fontFamilies().toStringList();
    return f.isEmpty() ? QString() : f.first();
}

qreal points(const QTextBlock &b)
{
    return run(b).fontPointSize();
}

bool bold(const QTextBlock &b)
{
    return run(b).fontWeight() >= QFont::DemiBold;
}

const char *kNs =
    " xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
    " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
    " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
    " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" office:version=\"1.3\"";

// An ODT with the given styles.xml body (office:styles content), content.xml
// automatic styles and body. An empty `styles` writes no styles.xml.
bool writeOdt(const QString &path, const QString &styles, const QString &autos, const QString &body,
              QString *err)
{
    ZipPackage::Package pkg;
    pkg.setMember(QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text");
    QString manifest = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" "
        "manifest:version=\"1.3\"><manifest:file-entry manifest:full-path=\"/\" "
        "manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>"
        "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>");
    if (!styles.isEmpty()) {
        manifest += QStringLiteral("<manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>");
        pkg.setMember(QStringLiteral("styles.xml"),
                      (QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-styles")
                       + QLatin1String(kNs) + QStringLiteral(">") + styles + QStringLiteral("</office:document-styles>"))
                          .toUtf8());
    }
    manifest += QStringLiteral("</manifest:manifest>");
    pkg.setMember(QStringLiteral("META-INF/manifest.xml"), manifest.toUtf8());
    pkg.setMember(QStringLiteral("content.xml"),
                  (QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-content")
                   + QLatin1String(kNs) + QStringLiteral("><office:automatic-styles>") + autos
                   + QStringLiteral("</office:automatic-styles><office:body><office:text>") + body
                   + QStringLiteral("</office:text></office:body></office:document-content>"))
                      .toUtf8());
    return pkg.write(path, err);
}

bool load(QTextDocument *d, const QString &path)
{
    QString err;
    const bool ok = DocumentIo::load(d, path, &err);
    if (!ok) {
        std::printf("      load error: %s\n", qPrintable(err));
    }
    return ok;
}

// ---- L: a real LibreOffice file -------------------------------------------
void testLibreOfficeFile()
{
    QTextDocument d;
    const QString path = QStringLiteral(ZW_SOURCE_DIR "/tests/data/lo-named-styles.odt");
    check(load(&d, path), "L the LibreOffice-made ODT loads");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 6, "L six paragraphs", QString::number(bs.size()));
    if (bs.size() != 6) {
        return;
    }
    // The file's styles: Text body 0 / 0.0972 in, 115 %; Heading 2 0.139 / 0.0835 in,
    // 115 % of the default 12 pt, bold; Heading 1 130 %; Quotations 1 in / 0.5 in,
    // 0.1665 in first-line, italic; P1 (parent Text body) 0.1965 in below;
    // default style Liberation Serif 12 pt.
    const auto fmt = [&](int i) { return bs.at(i).blockFormat(); };
    check(near(points(bs.at(5)), 12.0, 0.01) && family(bs.at(5)) == QLatin1String("Liberation Serif")
              && px(fmt(5).topMargin(), 0) && px(fmt(5).bottomMargin(), 0),
          "L Standard: the default style's font, no spacing",
          QStringLiteral("%1 %2pt").arg(family(bs.at(5)), num(points(bs.at(5)))));

    check(px(fmt(2).bottomMargin(), 0.0972 * 96) && px(fmt(2).topMargin(), 0)
              && fmt(2).lineHeightType() == QTextBlockFormat::ProportionalHeight && near(fmt(2).lineHeight(), 115, 0.5),
          "L Text body: margin-bottom 0.0972 in, line spacing 115 %",
          QStringLiteral("bottom %1 line %2/%3").arg(num(fmt(2).bottomMargin())).arg(fmt(2).lineHeightType()).arg(fmt(2).lineHeight()));
    check(family(bs.at(2)) == QLatin1String("Liberation Serif") && near(points(bs.at(2)), 12.0, 0.01),
          "L Text body inherits the default style's font through Standard", family(bs.at(2)));

    check(px(fmt(3).bottomMargin(), 0.1965 * 96) && fmt(3).lineHeightType() == QTextBlockFormat::ProportionalHeight
              && near(fmt(3).lineHeight(), 115, 0.5),
          "L the automatic style overrides the margin and inherits the line spacing from Text body",
          QStringLiteral("bottom %1 line %2").arg(num(fmt(3).bottomMargin())).arg(fmt(3).lineHeight()));

    check(px(fmt(4).leftMargin(), 96) && px(fmt(4).rightMargin(), 48) && px(fmt(4).textIndent(), 16)
              && px(fmt(4).bottomMargin(), 0.1965 * 96) && run(bs.at(4)).fontItalic(),
          "L Quotations: 1 in / 0.5 in indents, first-line 0.1665 in, italic",
          QStringLiteral("L%1 R%2 I%3").arg(num(fmt(4).leftMargin()), num(fmt(4).rightMargin()), num(fmt(4).textIndent())));

    check(px(fmt(1).topMargin(), 0.139 * 96) && px(fmt(1).bottomMargin(), 0.0835 * 96) && bold(bs.at(1))
              && near(points(bs.at(1)), 13.8, 0.05),
          "L Heading 2: its spacing, bold, 115 % of 12 pt",
          QStringLiteral("top %1 bottom %2 %3pt").arg(num(fmt(1).topMargin()), num(fmt(1).bottomMargin()), num(points(bs.at(1)))));
    check(bold(bs.at(0)) && near(points(bs.at(0)), 15.6, 0.05) && fmt(0).headingLevel() == 1,
          "L Heading 1: bold, 130 % of 12 pt, still a heading",
          QStringLiteral("%1pt level %2").arg(num(points(bs.at(0)))).arg(fmt(0).headingLevel()));
}

// ---- C: a chain by hand -----------------------------------------------------
void testChain(const QString &dir)
{
    const QString styles = QStringLiteral(
        "<office:styles>"
        "<style:default-style style:family=\"paragraph\"><style:text-properties style:font-name=\"Test Serif\" fo:font-size=\"11pt\"/></style:default-style>"
        "<style:default-style style:family=\"table\"><style:text-properties style:font-name=\"Wrong Table Face\" fo:font-size=\"30pt\"/></style:default-style>"
        "<style:style style:name=\"Standard\" style:family=\"paragraph\"/>"
        "<style:style style:name=\"A\" style:family=\"paragraph\" style:parent-style-name=\"Standard\">"
        "<style:paragraph-properties fo:margin-left=\"2cm\" fo:margin-top=\"1cm\" fo:text-align=\"center\"/>"
        "<style:text-properties fo:font-size=\"150%\" fo:font-style=\"italic\" fo:font-weight=\"bold\"/></style:style>"
        "<style:style style:name=\"B\" style:family=\"paragraph\" style:parent-style-name=\"A\">"
        "<style:paragraph-properties fo:margin-top=\"10pt\" fo:margin-bottom=\"0.1in\"/>"
        "<style:text-properties style:font-name=\"Test Sans\" fo:font-weight=\"normal\" fo:font-style=\"normal\"/></style:style>"
        "<style:style style:name=\"C\" style:family=\"paragraph\" style:parent-style-name=\"B\">"
        "<style:text-properties fo:font-size=\"200%\"/></style:style>"
        "</office:styles>"
        "<office:automatic-styles><style:style style:name=\"P1\" style:family=\"paragraph\"><style:paragraph-properties fo:margin-left=\"1cm\"/></style:style></office:automatic-styles>");
    const QString autos = QStringLiteral(
        "<style:style style:name=\"P1\" style:family=\"paragraph\" style:parent-style-name=\"B\">"
        "<style:paragraph-properties fo:margin-left=\"1cm\"/></style:style>"
        "<style:style style:name=\"P2\" style:family=\"paragraph\" style:parent-style-name=\"Missing_20_Parent\">"
        "<style:paragraph-properties fo:margin-top=\"5pt\"/></style:style>");
    const QString body = QStringLiteral(
        "<text:p text:style-name=\"A\">Named A</text:p>"
        "<text:p text:style-name=\"B\">Named B</text:p>"
        "<text:p text:style-name=\"C\">Named C</text:p>"
        "<text:p text:style-name=\"P1\">Automatic over B</text:p>"
        "<text:p text:style-name=\"P2\">Parent that nobody defines</text:p>");
    const QString path = dir + QStringLiteral("/chain.odt");
    QString err;
    check(writeOdt(path, styles, autos, body, &err), "C fixture", err);
    QTextDocument d;
    check(load(&d, path), "C loads");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 5, "C five paragraphs", QString::number(bs.size()));
    if (bs.size() != 5) {
        return;
    }
    const auto f = [&](int i) { return bs.at(i).blockFormat(); };
    // The default style is the paragraph one (the table default is not used).
    check(near(points(bs.at(0)), 16.5) && family(bs.at(0)) == QLatin1String("Test Serif") && bold(bs.at(0))
              && run(bs.at(0)).fontItalic(),
          "C A: 150 % of the default style's 11 pt, its face, bold italic",
          QStringLiteral("%1 %2pt").arg(family(bs.at(0)), num(points(bs.at(0)))));
    check(px(f(0).leftMargin(), 2 / 2.54 * 96) && px(f(0).topMargin(), 1 / 2.54 * 96)
              && f(0).alignment() == Qt::AlignHCenter,
          "C A: margins in cm and centered", QStringLiteral("L%1 T%2").arg(num(f(0).leftMargin()), num(f(0).topMargin())));
    check(px(f(1).leftMargin(), 2 / 2.54 * 96) && px(f(1).topMargin(), 10 * 96 / 72.0) && px(f(1).bottomMargin(), 9.6)
              && f(1).alignment() == Qt::AlignHCenter,
          "C B: its own top (pt) and bottom (in), the left margin and alignment from A",
          QStringLiteral("L%1 T%2 B%3").arg(num(f(1).leftMargin()), num(f(1).topMargin()), num(f(1).bottomMargin())));
    check(family(bs.at(1)) == QLatin1String("Test Sans") && !bold(bs.at(1)) && !run(bs.at(1)).fontItalic()
              && near(points(bs.at(1)), 16.5),
          "C B: its face, normal weight and style override A's, the size comes from A",
          QStringLiteral("%1 %2pt bold=%3").arg(family(bs.at(1)), num(points(bs.at(1)))).arg(bold(bs.at(1))));
    check(near(points(bs.at(2)), 33.0) && family(bs.at(2)) == QLatin1String("Test Sans"),
          "C C: 200 % of the size inherited through B and A (not of 12 pt)", num(points(bs.at(2))));
    check(px(f(3).leftMargin(), 1 / 2.54 * 96) && px(f(3).topMargin(), 10 * 96 / 72.0) && px(f(3).bottomMargin(), 9.6),
          "C the automatic style wins over B, the rest comes from B",
          QStringLiteral("L%1 T%2").arg(num(f(3).leftMargin()), num(f(3).topMargin())));
    check(px(f(4).topMargin(), 5 * 96 / 72.0) && near(points(bs.at(4)), 11.0) && family(bs.at(4)) == QLatin1String("Test Serif"),
          "C an undefined parent ends the chain at the default style", num(points(bs.at(4))));
}

// ---- Y: cycles ------------------------------------------------------------
void testCycle(const QString &dir)
{
    const QString styles = QStringLiteral(
        "<office:styles>"
        "<style:style style:name=\"X\" style:family=\"paragraph\" style:parent-style-name=\"Y\">"
        "<style:paragraph-properties fo:margin-left=\"1in\"/></style:style>"
        "<style:style style:name=\"Y\" style:family=\"paragraph\" style:parent-style-name=\"X\">"
        "<style:paragraph-properties fo:margin-right=\"0.5in\"/><style:text-properties fo:font-size=\"14pt\"/></style:style>"
        "<style:style style:name=\"Self\" style:family=\"paragraph\" style:parent-style-name=\"Self\">"
        "<style:paragraph-properties fo:margin-top=\"12pt\"/></style:style>"
        "</office:styles>");
    const QString body = QStringLiteral(
        "<text:p text:style-name=\"X\">In a cycle</text:p>"
        "<text:p text:style-name=\"Y\">In the same cycle</text:p>"
        "<text:p text:style-name=\"Self\">Its own parent</text:p>");
    const QString path = dir + QStringLiteral("/cycle.odt");
    QString err;
    check(writeOdt(path, styles, QString(), body, &err), "Y fixture", err);
    QTextDocument d;
    check(load(&d, path), "Y a style cycle does not hang or fail the import");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 3 && px(bs.at(0).blockFormat().leftMargin(), 96) && px(bs.at(0).blockFormat().rightMargin(), 48)
              && near(points(bs.at(0)), 14.0),
          "Y each style of the cycle is read once", bs.isEmpty() ? QString() : num(bs.at(0).blockFormat().leftMargin()));
    check(bs.size() == 3 && px(bs.at(2).blockFormat().topMargin(), 16.0),
          "Y a style that is its own parent keeps its own values");
}

// ---- U: units -------------------------------------------------------------
void testUnits(const QString &dir)
{
    const auto style = [](const char *name, const QString &props, const QString &text = QString()) {
        return QStringLiteral("<style:style style:name=\"%1\" style:family=\"paragraph\"><style:paragraph-properties %2/>%3</style:style>")
            .arg(QLatin1String(name), props, text);
    };
    const QString styles = QStringLiteral("<office:styles>")
        + style("Cm", QStringLiteral("fo:margin-left=\"2.54cm\""))
        + style("Mm", QStringLiteral("fo:margin-left=\"25.4mm\""))
        + style("In", QStringLiteral("fo:margin-left=\"1in\""))
        + style("Pt", QStringLiteral("fo:margin-left=\"72pt\""))
        + style("Pc", QStringLiteral("fo:margin-left=\"6pc\""))
        + style("Neg", QStringLiteral("fo:text-indent=\"-0.5in\" fo:margin-left=\"1in\""))
        + style("Short", QStringLiteral("fo:margin=\"0.5in\" fo:margin-bottom=\"1in\""))
        + style("Pct", QStringLiteral("fo:line-height=\"150%\""))
        + style("Exact", QStringLiteral("fo:line-height=\"0.5in\""))
        + style("Body", QStringLiteral("fo:line-height=\"115%\" fo:margin-bottom=\"0.2in\""))
        + style("Sizes", QString(), QStringLiteral("<style:text-properties fo:font-size=\"0.5in\"/>"))
        + QStringLiteral("</office:styles>");
    const QString autos = QStringLiteral(
        "<style:style style:name=\"P1\" style:family=\"paragraph\" style:parent-style-name=\"Body\">"
        "<style:paragraph-properties fo:line-height=\"100%\"/></style:style>");
    QString body;
    for (const char *n : {"Cm", "Mm", "In", "Pt", "Pc", "Neg", "Short", "Pct", "Exact", "Body", "P1", "Sizes"}) {
        body += QStringLiteral("<text:p text:style-name=\"%1\">%1</text:p>").arg(QLatin1String(n));
    }
    const QString path = dir + QStringLiteral("/units.odt");
    QString err;
    check(writeOdt(path, styles, autos, body, &err), "U fixture", err);
    QTextDocument d;
    check(load(&d, path), "U loads");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 12, "U twelve paragraphs", QString::number(bs.size()));
    if (bs.size() != 12) {
        return;
    }
    const auto f = [&](int i) { return bs.at(i).blockFormat(); };
    check(px(f(0).leftMargin(), 96) && px(f(1).leftMargin(), 96) && px(f(2).leftMargin(), 96)
              && px(f(3).leftMargin(), 96) && px(f(4).leftMargin(), 96),
          "U cm, mm, in, pt and pc margins all read as 1 in (96 px)",
          QStringLiteral("%1 %2 %3 %4 %5").arg(num(f(0).leftMargin()), num(f(1).leftMargin()), num(f(2).leftMargin()),
                                              num(f(3).leftMargin()), num(f(4).leftMargin())));
    check(px(f(5).textIndent(), -48) && px(f(5).leftMargin(), 96), "U a negative first-line indent",
          num(f(5).textIndent()));
    check(px(f(6).leftMargin(), 48) && px(f(6).rightMargin(), 48) && px(f(6).topMargin(), 48)
              && px(f(6).bottomMargin(), 96),
          "U fo:margin sets all four sides, a side given on its own wins",
          QStringLiteral("%1 %2 %3 %4").arg(num(f(6).leftMargin()), num(f(6).rightMargin()), num(f(6).topMargin()), num(f(6).bottomMargin())));
    check(f(7).lineHeightType() == QTextBlockFormat::ProportionalHeight && near(f(7).lineHeight(), 150, 0.5),
          "U line spacing in %", QString::number(f(7).lineHeight()));
    check(f(8).lineHeightType() == QTextBlockFormat::MinimumHeight && near(f(8).lineHeight(), 48, 0.5),
          "U a line height given as a length (Qt keeps it as a minimum)", QStringLiteral("%1/%2").arg(f(8).lineHeightType()).arg(f(8).lineHeight()));
    check(f(9).lineHeightType() == QTextBlockFormat::ProportionalHeight && near(f(9).lineHeight(), 115, 0.5),
          "U the named style's 115 %");
    check(f(10).lineHeightType() != QTextBlockFormat::ProportionalHeight && px(f(10).bottomMargin(), 0.2 * 96),
          "U an automatic 100 % overrides the named 115 %, the margin is still inherited",
          QStringLiteral("%1/%2").arg(f(10).lineHeightType()).arg(f(10).lineHeight()));
    check(near(points(bs.at(11)), 36.0), "U a font size in in", num(points(bs.at(11))));
}

// ---- N: no style, no styles.xml ------------------------------------------------
void testNoStyle(const QString &dir)
{
    const QString styles = QStringLiteral(
        "<office:styles>"
        "<style:default-style style:family=\"paragraph\"><style:text-properties style:font-name=\"Test Serif\" fo:font-size=\"13pt\"/></style:default-style>"
        "<style:style style:name=\"Standard\" style:family=\"paragraph\"><style:paragraph-properties fo:margin-bottom=\"0.1in\"/></style:style>"
        "</office:styles>");
    QString err;
    const QString path = dir + QStringLiteral("/nostyle.odt");
    check(writeOdt(path, styles, QString(), QStringLiteral("<text:p>No style at all</text:p><text:p text:style-name=\"Gone\">Unknown style</text:p>"), &err),
          "N fixture", err);
    QTextDocument d;
    check(load(&d, path), "N loads");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 2 && near(points(bs.at(0)), 13.0) && family(bs.at(0)) == QLatin1String("Test Serif")
              && px(bs.at(0).blockFormat().bottomMargin(), 9.6),
          "N a paragraph with no style starts from Standard and the default style",
          bs.isEmpty() ? QString() : num(points(bs.at(0))));
    check(bs.size() == 2 && near(points(bs.at(1)), 13.0), "N so does one naming a style nobody defines");

    const QString bare = dir + QStringLiteral("/bare.odt");
    check(writeOdt(bare, QString(), QString(), QStringLiteral("<text:p>No styles.xml</text:p>"), &err), "N fixture without styles.xml", err);
    QTextDocument b;
    check(load(&b, bare) && b.toPlainText().trimmed() == QLatin1String("No styles.xml"),
          "N a file without styles.xml still loads");
}

// B: a real LibreOffice file whose paragraph default-style names Liberation
// Serif. Its Preformatted Text must still be a zwriter Code Block in the
// monospace face (the default style must not turn code into a serif face).
void testCodeBlock()
{
    const QString path = QStringLiteral(ZW_SOURCE_DIR "/tests/data/lo-code-block.odt");
    QTextDocument d;
    check(load(&d, path), "B the LibreOffice-made code-block ODT loads");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 3, "B three paragraphs", QString::number(bs.size()));
    if (bs.size() != 3) {
        return;
    }
    check(ParagraphStyles::isCodeBlock(bs.at(1).blockFormat()), "B the Preformatted Text paragraph is a Code Block");
    const QString mono = DocumentIo::monospaceFontFamilies().first();
    check(family(bs.at(1)) == mono, "B ... in the monospace face, not the default style's serif", family(bs.at(1)));
    check(!ParagraphStyles::isCodeBlock(bs.at(0).blockFormat()) && family(bs.at(0)) == QLatin1String("Liberation Serif"),
          "B prose takes the default style's font", family(bs.at(0)));
}

// D: hand-built, Preformatted Text reached through two automatic styles
// (P2 -> P1 -> Preformatted_20_Text), with a paragraph default-style naming a
// serif face. Both derived paragraphs are Code Blocks in the monospace face.
void testCodeBlockChain(const QString &dir)
{
    const QString styles = QStringLiteral(
        "<office:styles>"
        "<style:default-style style:family=\"paragraph\"><style:text-properties style:font-name=\"Test Serif\" fo:font-size=\"12pt\"/></style:default-style>"
        "<style:style style:name=\"Standard\" style:family=\"paragraph\"/>"
        "<style:style style:name=\"Preformatted_20_Text\" style:family=\"paragraph\" style:parent-style-name=\"Standard\">"
        "<style:text-properties style:font-name=\"Liberation Mono\" fo:font-size=\"10pt\"/></style:style>"
        "</office:styles>");
    const QString autos = QStringLiteral(
        "<style:style style:name=\"P1\" style:family=\"paragraph\" style:parent-style-name=\"Preformatted_20_Text\"/>"
        "<style:style style:name=\"P2\" style:family=\"paragraph\" style:parent-style-name=\"P1\"/>");
    const QString body = QStringLiteral(
        "<text:p text:style-name=\"Standard\">Prose</text:p>"
        "<text:p text:style-name=\"Preformatted_20_Text\">direct</text:p>"
        "<text:p text:style-name=\"P1\">one level</text:p>"
        "<text:p text:style-name=\"P2\">two levels</text:p>");
    const QString path = dir + QStringLiteral("/codechain.odt");
    QString err;
    check(writeOdt(path, styles, autos, body, &err), "D fixture", err);
    QTextDocument d;
    check(load(&d, path), "D loads");
    const QList<QTextBlock> bs = blocks(d);
    check(bs.size() == 4, "D four paragraphs", QString::number(bs.size()));
    if (bs.size() != 4) {
        return;
    }
    const QString mono = DocumentIo::monospaceFontFamilies().first();
    check(!ParagraphStyles::isCodeBlock(bs.at(0).blockFormat()), "D prose is not a Code Block");
    const char *labels[] = {"D direct Preformatted Text", "D one level down", "D two levels down"};
    for (int i = 1; i <= 3; ++i) {
        check(ParagraphStyles::isCodeBlock(bs.at(i).blockFormat()),
              qPrintable(QStringLiteral("%1 is a Code Block").arg(QLatin1String(labels[i - 1]))));
        check(family(bs.at(i)) == mono, qPrintable(QStringLiteral("%1 is in the monospace face").arg(QLatin1String(labels[i - 1]))),
              family(bs.at(i)));
    }
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        std::printf("FAIL  temp dir\n");
        return 1;
    }
    testLibreOfficeFile();
    testChain(tmp.path());
    testCycle(tmp.path());
    testUnits(tmp.path());
    testNoStyle(tmp.path());
    testCodeBlock();
    testCodeBlockChain(tmp.path());
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "OK", g_failures, g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
