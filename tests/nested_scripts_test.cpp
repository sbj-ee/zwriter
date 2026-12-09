// Nested subscripts and superscripts (1.31.0): a subscript inside a
// superscript and the other way round, the diode equation's exponent
// e^(v_D/ηV_T).
//   M  the model: the stack, the keys' rule, the ODF position values
//   D  the display format and a render that does not clip at 100 / 162 / 200 %
//   O  ODT: saved as flat combined positions ("14% 34%"), read back, single
//      levels unchanged, LibreOffice's own file, nested spans, LibreOffice
//      reading zwriter's file
//   R  RTF: \up / \dn for other readers, {\*\zwscript} for zwriter
//   E  EPUB (<sup><sub>), the whole-book layout that PDF export paints, a PDF
//   H  the HTML import marker leaves hyperlinks and link styling alone
//   C  copy and paste inside zwriter, undo
// Run: QT_QPA_PLATFORM=offscreen ctest -R nested_scripts --output-on-failure
#include "BookExport.hpp"
#include "BookManifest.hpp"
#include "DocumentIo.hpp"
#include "LibreOfficeConvert.hpp"
#include "PageWidgets.hpp"
#include "PrintLayout.hpp"
#include "Scripts.hpp"
#include "WritingHighlighter.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMimeData>
#include <QPageLayout>
#include <QPageSize>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <cstdio>

namespace {
int g_failures = 0;
void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "ok  " : "FAIL", qPrintable(what), detail.isEmpty() ? "" : " — ",
                qPrintable(detail));
    if (!ok) {
        ++g_failures;
    }
}

using Part = std::pair<QString, QString>; // text, stack

void put(QTextCursor &c, const QString &text, const QString &stack, QTextCharFormat base = QTextCharFormat())
{
    Scripts::setStack(&base, stack);
    c.insertText(text, base);
}

// "e[]v[^]D[^_]...": the text in runs of one stack each.
QString runsOf(const QTextDocument &d)
{
    QString out;
    QString lastStack = QStringLiteral("?");
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        if (b != d.begin()) {
            out += QStringLiteral("¶");
            lastStack = QStringLiteral("?");
        }
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            const QString s = Scripts::stackOf(f.charFormat());
            if (s != lastStack) {
                if (lastStack != QLatin1String("?")) {
                    out += QStringLiteral("[%1]").arg(lastStack);
                }
                lastStack = s;
            }
            out += f.text();
        }
        if (lastStack != QLatin1String("?")) {
            out += QStringLiteral("[%1]").arg(lastStack);
        }
    }
    return out;
}

// i_D = I_0(e^(v_D/ηV_T) − 1), the diode equation, in Courier 12 pt.
void diode(QTextDocument *d)
{
    QFont f(QStringLiteral("Courier"), 12);
    d->setDefaultFont(f);
    QTextCursor c(d);
    put(c, QStringLiteral("i"), QString());
    put(c, QStringLiteral("D"), QStringLiteral("_"));
    put(c, QStringLiteral(" = I"), QString());
    put(c, QStringLiteral("0"), QStringLiteral("_"));
    put(c, QStringLiteral("(e"), QString());
    put(c, QStringLiteral("v"), QStringLiteral("^"));
    put(c, QStringLiteral("D"), QStringLiteral("^_"));
    put(c, QStringLiteral("/ηV"), QStringLiteral("^"));
    put(c, QStringLiteral("T"), QStringLiteral("^_"));
    put(c, QStringLiteral(" − 1)"), QString());
}
const QString kDiodeRuns = QStringLiteral("i[]D[_] = I[]0[_](e[]v[^]D[^_]/ηV[^]T[^_] − 1)[]");

QString member(const QString &zip, const QString &name)
{
    QProcess p;
    p.start(QStringLiteral("unzip"), {QStringLiteral("-p"), zip, name});
    p.waitForFinished(10000);
    return QString::fromUtf8(p.readAllStandardOutput());
}

PrintLayout::Page pageOf(const QPageLayout &l)
{
    PrintLayout::Page p;
    p.sheetMm = PrintLayout::sheetSizeMm(l);
    p.marginsMm = l.margins(QPageLayout::Millimeter);
    return p;
}

// ------------------------------------------------------------ M: the model
void modelTests()
{
    using namespace Scripts;
    QTextCharFormat cf;
    check(stackOf(cf).isEmpty(), "M normal text has no stack");
    setStack(&cf, QStringLiteral("^"));
    check(stackOf(cf) == QLatin1String("^") && cf.verticalAlignment() == QTextCharFormat::AlignSuperScript
              && !cf.hasProperty(StackProperty),
          "M one level is only Qt's vertical alignment (nothing new is stored)");
    setStack(&cf, QStringLiteral("^_"));
    check(stackOf(cf) == QLatin1String("^_") && cf.verticalAlignment() == QTextCharFormat::AlignSuperScript,
          "M two levels keep the outer one in the alignment");
    setStack(&cf, QStringLiteral("_^"));
    check(stackOf(cf) == QLatin1String("_^") && cf.verticalAlignment() == QTextCharFormat::AlignSubScript,
          "M a superscript in a subscript");
    setStack(&cf, QString());
    check(stackOf(cf).isEmpty() && !cf.hasProperty(StackProperty), "M back to normal clears the stack");
    // A stale stack (the alignment was changed by other code) is ignored.
    QTextCharFormat stale;
    setStack(&stale, QStringLiteral("^_"));
    stale.setVerticalAlignment(QTextCharFormat::AlignSubScript);
    check(stackOf(stale) == QLatin1String("_"), "M a stale stack is ignored (the alignment wins)", stackOf(stale));
    stale.setVerticalAlignment(QTextCharFormat::AlignNormal);
    check(stackOf(stale).isEmpty(), "M ... and normal text has none");
    check(isValidStack(QStringLiteral("^_^")) && !isValidStack(QStringLiteral("^_^_")) && !isValidStack(QStringLiteral("^x")),
          "M at most three levels, only ^ and _");

    // The keys: Ctrl+. is kSuper, Ctrl+, is kSub.
    check(toggled(QString(), kSuper) == QLatin1String("^"), "M Ctrl+. on normal text: superscript");
    check(toggled(QString(), kSub) == QLatin1String("_"), "M Ctrl+, on normal text: subscript");
    check(toggled(QStringLiteral("^"), kSuper).isEmpty(), "M Ctrl+. on a superscript: normal (as before)");
    check(toggled(QStringLiteral("^"), kSub) == QLatin1String("^_"), "M Ctrl+, on a superscript: nests a subscript");
    check(toggled(QStringLiteral("_"), kSuper) == QLatin1String("_^"), "M Ctrl+. on a subscript: nests a superscript");
    check(toggled(QStringLiteral("^_"), kSub) == QLatin1String("^"), "M the same key again pops that level");
    check(toggled(QStringLiteral("^_"), kSuper) == QLatin1String("^_^"), "M the other key goes one level deeper");
    check(toggled(QStringLiteral("^_^"), kSub) == QLatin1String("^_^"), "M three levels is the limit (the key does nothing)");
    check(toggled(QStringLiteral("^_^"), kSuper) == QLatin1String("^_"), "M ... and the same key pops the innermost");
    // Over a selection.
    check(opFor(QString(), kSub) == Op::Apply && opFor(QStringLiteral("^"), kSub) == Op::Nest
              && opFor(QStringLiteral("^_"), kSub) == Op::Remove,
          "M a selection follows the run at the cursor");
    check(applyOp(Op::Apply, QStringLiteral("^"), kSub) == QLatin1String("_"), "M Apply sets just that level");
    check(applyOp(Op::Nest, QString(), kSub) == QLatin1String("_") && applyOp(Op::Nest, QStringLiteral("^"), kSub) == QLatin1String("^_"),
          "M Nest: normal runs get the one level, superscript runs a nested one");
    check(applyOp(Op::Nest, QStringLiteral("^_"), kSub) == QLatin1String("^_"), "M Nest leaves a run already ending in that level");
    check(applyOp(Op::Remove, QStringLiteral("^_"), kSub) == QLatin1String("^")
              && applyOp(Op::Remove, QStringLiteral("^"), kSub) == QLatin1String("^"),
          "M Remove only takes off a matching level");

    // ODF positions (LibreOffice's 33% at 58% per level).
    check(odfTextPosition(QStringLiteral("^")) == QLatin1String("super") && odfTextPosition(QStringLiteral("_")) == QLatin1String("sub")
              && odfTextPosition(QString()).isEmpty(),
          "M one level is written as before: super / sub");
    check(odfTextPosition(QStringLiteral("^_")) == QLatin1String("14% 34%"), "M ^_ is 14% 34%", odfTextPosition(QStringLiteral("^_")));
    check(odfTextPosition(QStringLiteral("_^")) == QLatin1String("-14% 34%"), "M _^ is -14% 34%");
    check(odfTextPosition(QStringLiteral("^^")) == QLatin1String("52% 34%"), "M ^^ is 52% 34%");
    check(odfTextPosition(QStringLiteral("^_^")) == QLatin1String("25% 20%"), "M ^_^ is 25% 20%", odfTextPosition(QStringLiteral("^_^")));
    int bad = 0;
    int count = 0;
    for (int depth = 2; depth <= kMaxDepth; ++depth) {
        for (int bits = 0; bits < (1 << depth); ++bits) {
            QString s;
            for (int i = 0; i < depth; ++i) {
                s += (bits >> i) & 1 ? kSub : kSuper;
            }
            ++count;
            if (stackFromOdf(odfTextPosition(s)) != s) {
                ++bad;
                std::printf("      %s -> %s -> %s\n", qPrintable(s), qPrintable(odfTextPosition(s)),
                            qPrintable(stackFromOdf(odfTextPosition(s))));
            }
        }
    }
    check(bad == 0, QStringLiteral("M every stack of 2 and 3 levels survives its own ODF position (%1)").arg(count));
    // Reading other files: everything LibreOffice and older zwriter write.
    struct Row {
        const char *pos;
        const char *stack;
    };
    const Row rows[] = {
        {"super", "^"},       {"sub", "_"},           {"super 58%", "^"},   {"sub 58%", "_"},   {"33% 58%", "^"},
        {"-33% 58%", "_"},    {"50%", "^"},           {"-20%", "_"},        {"33% 100%", "^"},  {"0%", ""},
        {"", ""},             {"0% 100%", ""},        {"14% 34%", "^_"},    {"-14% 34%", "_^"}, {"52% 34%", "^^"},
        {"-52% 34%", "__"},   {"25% 20%", "^_^"},     {"33% 46%", "^"},     {"33% 47%", "^"},   {"SUPER", "^"},
        {"garbage", ""},
    };
    for (const Row &r : rows) {
        check(stackFromOdf(QString::fromLatin1(r.pos)) == QLatin1String(r.stack),
              QStringLiteral("M reads \"%1\" as \"%2\"").arg(QString::fromLatin1(r.pos), QString::fromLatin1(r.stack)),
              stackFromOdf(QString::fromLatin1(r.pos)));
    }

    {
        // setStack drops characters that are not levels and caps the depth.
        struct Row { const char *in, *out; };
        const Row rows[] = {{"^x_", "^_"}, {"x", ""}, {"abc", ""}, {"_^q", "_^"}, {"^_^_^", "^_^"}, {"^^", "^^"}, {"", ""}};
        for (const Row &r : rows) {
            QTextCharFormat f;
            setStack(&f, QString::fromLatin1(r.in));
            const QString want = QString::fromLatin1(r.out);
            check(stackOf(f) == want, QStringLiteral("M setStack(\"%1\") gives \"%2\"").arg(QString::fromLatin1(r.in), want), stackOf(f));
            if (want.isEmpty()) {
                check(f.verticalAlignment() == QTextCharFormat::AlignNormal && !f.hasProperty(StackProperty),
                      "M ... an invalid stack is normal text and stores no property");
            }
        }
    }
}

// ------------------------------------------------------------ D: display
double ink(const QImage &img, int x0, int x1, int *top, int *bot, int *left = nullptr, int *right = nullptr,
           int threshold = 245)
{
    *top = 1 << 30;
    *bot = -1;
    int l = 1 << 30;
    int r = -1;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = x0; x < x1 && x < img.width(); ++x) {
            if (qGray(img.pixel(x, y)) < threshold) {
                *top = qMin(*top, y);
                *bot = qMax(*bot, y);
                l = qMin(l, x);
                r = qMax(r, x);
            }
        }
    }
    if (left) {
        *left = l;
    }
    if (right) {
        *right = r;
    }
    return *bot - *top + 1;
}

// A line "H" + (nested) "H", grabbed from the editor at `zoom`. Returns the
// second glyph's ink rows and columns.
struct Glyph {
    int top = 0, bot = 0, left = 0, right = 0;
    int height() const { return bot - top + 1; }
    int width() const { return right - left + 1; }
};
Glyph render(const QString &stack, qreal pointSize, qreal zoom, bool reference, int lineHeightPercent = 0)
{
    PageTextEdit edit;
    edit.setFrameShape(QFrame::NoFrame);
    edit.setCursorWidth(0); // no caret in the grab ...
    edit.setReadOnly(true); // ... (Qt 6.4 and macOS still draw a 1 px caret in an editable view)
    edit.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    edit.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QFont f(QStringLiteral("Courier"), 12);
    f.setPointSizeF(pointSize);
    edit.document()->setDefaultFont(f);
    WritingHighlighter hl(edit.document());
    QTextCursor c(edit.document());
    if (lineHeightPercent > 0) {
        QTextBlockFormat bf;
        bf.setLineHeight(lineHeightPercent, QTextBlockFormat::ProportionalHeight);
        c.setBlockFormat(bf);
    }
    put(c, QStringLiteral("H"), QString());
    if (reference) {
        // The same glyph at the nested size, on the line's baseline: nothing
        // shifted, so nothing can be cut.
        QTextCharFormat small;
        small.setFontPointSize(pointSize * Scripts::displayScale(int(stack.size())));
        put(c, QStringLiteral("H"), QString(), small);
    } else {
        put(c, QStringLiteral("H"), stack);
    }
    edit.setZoom(zoom);
    edit.resize(int(400 * zoom), int(pointSize * 6 * zoom));
    edit.show();
    QApplication::processEvents();
    hl.refreshAll();
    QApplication::processEvents();
    const QImage img = edit.viewport()->grab().toImage();
    // The first glyph is the first ink cluster: the second starts after a gap.
    int t, b, l, r;
    ink(img, 0, img.width(), &t, &b, &l, &r, 160);
    int firstRight = l;
    for (int x = l; x < img.width(); ++x) {
        bool any = false;
        for (int y = 0; y < img.height() && !any; ++y) {
            any = qGray(img.pixel(x, y)) < 160; // the full-size first glyph: its dark core, not the faint edge
        }
        if (!any) {
            break;
        }
        firstRight = x;
    }
    Glyph g;
    ink(img, firstRight + 2, img.width(), &g.top, &g.bot, &g.left, &g.right);
    return g;
}

void displayTests()
{
    using namespace Scripts;
    QFont base(QStringLiteral("Courier"), 12);
    QTextCharFormat one;
    setStack(&one, QStringLiteral("^"));
    check(displayFormat(one, base).properties().isEmpty(), "D one level: nothing extra (Qt draws it)");
    check(displayFormat(QTextCharFormat(), base).properties().isEmpty(), "D normal text: nothing extra");
    double prev = 1.0;
    bool shrinking = true;
    for (int depth = 1; depth <= kMaxDepth; ++depth) {
        const double s = displayScale(depth);
        shrinking = shrinking && s < prev && s > 0.2;
        prev = s;
    }
    check(shrinking && qAbs(displayScale(1) - 2.0 / 3.0) < 1e-9, "D each level is smaller, the first is Qt's 2/3",
          QStringLiteral("%1 %2 %3").arg(displayScale(1)).arg(displayScale(2)).arg(displayScale(3)));
    check(displayScale(2) / displayScale(1) > 0.58 && displayScale(2) / displayScale(1) < 0.65,
          "D a nested level is 58-65% of the one around it", QString::number(displayScale(2) / displayScale(1)));
    QTextCharFormat two;
    setStack(&two, QStringLiteral("^_"));
    const QTextCharFormat o2 = displayFormat(two, base);
    check(qAbs(o2.fontPointSize() - 12 * displayScale(2)) < 1e-6 && o2.hasProperty(QTextFormat::TextVerticalAlignment)
              && o2.verticalAlignment() == QTextCharFormat::AlignNormal,
          "D two levels: the point size of level 2, shifted by the baseline offset not the alignment",
          QString::number(o2.fontPointSize()));
    QTextCharFormat three;
    setStack(&three, QStringLiteral("^_^"));
    check(displayFormat(three, base).fontPointSize() < o2.fontPointSize(), "D three levels are smaller still");
    QTextCharFormat sized = two;
    sized.setFontPointSize(24);
    check(qAbs(displayFormat(sized, base).fontPointSize() - 24 * displayScale(2)) < 1e-6,
          "D the characters' own size is the base (24 pt text gets 24 pt x level 2)");
    // A subscript in a superscript is shifted up, a superscript in a subscript down.
    QTextCharFormat a, b;
    setStack(&a, QStringLiteral("^_"));
    setStack(&b, QStringLiteral("_^"));
    check(displayFormat(a, base).baselineOffset() > displayFormat(b, base).baselineOffset(),
          "D ^_ sits higher than _^", QStringLiteral("%1 vs %2").arg(displayFormat(a, base).baselineOffset()).arg(displayFormat(b, base).baselineOffset()));

    // Rendering: the nested glyph is drawn whole (as tall and wide as the
    // same glyph at that size with no shift) at every zoom, at a small and a
    // big size, with line spacing 100 % and the default.
    const QStringList stacks = {QStringLiteral("^"), QStringLiteral("_"), QStringLiteral("^_"), QStringLiteral("_^"),
                                QStringLiteral("^^"), QStringLiteral("__"), QStringLiteral("^_^"), QStringLiteral("_^_")};
    int fails = 0;
    int cases = 0;
    for (const double pt : {12.0, 36.0}) {
        for (const double zoom : {1.0, 1.62, 2.0}) {
            for (const int lh : {0, 100}) {
                for (const QString &s : stacks) {
                    if (s.size() == 1) {
                        continue; // one level is Qt's own drawing, unchanged
                    }
                    const Glyph g = render(s, pt, zoom, false, lh);
                    const Glyph ref = render(s, pt, zoom, true, lh);
                    ++cases;
                    const bool whole = g.bot >= g.top && qAbs(g.height() - ref.height()) <= (pt > 20 ? 2 : 1)
                                       && qAbs(g.width() - ref.width()) <= (pt > 20 ? 2 : 1);
                    if (!whole) {
                        ++fails;
                        std::printf("      %s %.0fpt zoom %.2f lh %d: glyph %dx%d, whole glyph %dx%d\n", qPrintable(s), pt, zoom,
                                    lh, g.width(), g.height(), ref.width(), ref.height());
                    }
                }
            }
        }
    }
    check(cases == 72, "D all 72 nested-script renders were measured (none skipped: 12/36 pt x 3 zooms x 2 line spacings x 6 stacks)",
          QString::number(cases));
    check(fails == 0, QStringLiteral("D nested glyphs are never clipped (%1 renders: 12/36 pt, zoom 100/162/200 %, line spacing)").arg(cases));
    const Glyph z1 = render(QStringLiteral("^_"), 36, 1.0, false);
    const Glyph z2 = render(QStringLiteral("^_"), 36, 2.0, false);
    check(z2.height() > z1.height() * 1.7, "D zoom scales the nested glyph", QStringLiteral("%1 -> %2").arg(z1.height()).arg(z2.height()));
}

// ------------------------------------------------------------ O: ODT
// A minimal ODT with a styles.xml-less content.xml, for hand-made structure.
QString oddFile(const QString &dir, const QString &name, const QString &automatic, const QString &body)
{
    ZipPackage::Package p;
    p.setMember(QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text");
    const QString xml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><office:document-content "
        "xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
        "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
        "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" "
        "xmlns:xlink=\"http://www.w3.org/1999/xlink\" office:version=\"1.3\"><office:automatic-styles>%1"
        "</office:automatic-styles><office:body><office:text>%2</office:text></office:body></office:document-content>")
                            .arg(automatic, body);
    p.setMember(QStringLiteral("content.xml"), xml.toUtf8());
    p.setMember(QStringLiteral("META-INF/manifest.xml"),
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?><manifest:manifest "
                "xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.3\">"
                "<manifest:file-entry manifest:full-path=\"/\" manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>"
                "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/></manifest:manifest>");
    const QString path = dir + QLatin1Char('/') + name;
    QString err;
    if (!p.write(path, &err)) {
        std::printf("      could not write %s: %s\n", qPrintable(path), qPrintable(err));
    }
    return path;
}

void odtTests(const QString &dir)
{
    QString err;
    QTextDocument d;
    diode(&d);
    const QString path = dir + QStringLiteral("/diode.odt");
    check(DocumentIo::save(&d, path, DocumentIo::Format::Odt, &err), "O diode equation saved", err);
    const QString xml = member(path, QStringLiteral("content.xml"));
    check(xml.contains(QLatin1String("style:text-position=\"14% 34%\"")), "O a subscript in a superscript is written as 14% 34%");
    check(xml.contains(QLatin1String("style:text-position=\"super\"")) && xml.contains(QLatin1String("style:text-position=\"sub\"")),
          "O single levels are still super / sub");
    check(!xml.contains(QLatin1String("-14%")), "O (no superscript-in-subscript here)");
    QTextDocument back;
    check(DocumentIo::load(&back, path, &err), "O reopened", err);
    check(runsOf(back) == kDiodeRuns, "O every level survives the round trip", runsOf(back));
    check(back.toPlainText() == d.toPlainText(), "O the text is unchanged", back.toPlainText());
    // The font size: the characters keep their own (12 pt), not the display size.
    {
        QTextCursor c(&back);
        c.setPosition(back.toPlainText().indexOf(QLatin1Char('v')) + 2); // after the "D" in the exponent
        const QTextCharFormat cf = c.charFormat();
        check(Scripts::stackOf(cf) == QLatin1String("^_") && (cf.fontPointSize() <= 0 || qAbs(cf.fontPointSize() - 12) < 0.01),
              "O the nested run keeps the text's own size, not the display size", QString::number(cf.fontPointSize()));
    }
    const QString again = dir + QStringLiteral("/diode-again.odt");
    check(DocumentIo::save(&back, again, DocumentIo::Format::Odt, &err), "O saved again", err);
    QTextDocument twice;
    check(DocumentIo::load(&twice, again, &err) && runsOf(twice) == kDiodeRuns, "O second round trip", runsOf(twice));
    check(member(again, QStringLiteral("content.xml")).count(QLatin1String("14% 34%")) >= 1, "O ... still written the same way");

    // All the shapes: superscript in subscript, two same, three levels.
    {
        QTextDocument s;
        QTextCursor c(&s);
        put(c, QStringLiteral("a"), QStringLiteral("_^"));
        put(c, QStringLiteral("b"), QStringLiteral("^^"));
        put(c, QStringLiteral("c"), QStringLiteral("^_^"));
        put(c, QStringLiteral("d"), QStringLiteral("__"));
        put(c, QStringLiteral("e"), QStringLiteral("_^_"));
        put(c, QStringLiteral("f"), QStringLiteral("^"));
        const QString p = dir + QStringLiteral("/shapes.odt");
        check(DocumentIo::save(&s, p, DocumentIo::Format::Odt, &err), "O every shape saved", err);
        QTextDocument r;
        check(DocumentIo::load(&r, p, &err) && runsOf(r) == runsOf(s), "O every shape comes back", runsOf(r) + " vs " + runsOf(s));
    }
    // A bold or coloured nested run keeps its other formatting.
    {
        QTextDocument s;
        QTextCursor c(&s);
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        bold.setFontItalic(true);
        put(c, QStringLiteral("x"), QStringLiteral("^_"), bold);
        put(c, QStringLiteral("y"), QStringLiteral("^_"));
        const QString p = dir + QStringLiteral("/styled.odt");
        check(DocumentIo::save(&s, p, DocumentIo::Format::Odt, &err), "O bold nested run saved", err);
        QTextDocument r;
        DocumentIo::load(&r, p, &err);
        QTextCursor a(&r);
        a.setPosition(1);
        QTextCursor b(&r);
        b.setPosition(2);
        check(Scripts::stackOf(a.charFormat()) == QLatin1String("^_") && a.charFormat().fontWeight() >= QFont::DemiBold
                  && a.charFormat().fontItalic() && Scripts::stackOf(b.charFormat()) == QLatin1String("^_")
                  && b.charFormat().fontWeight() < QFont::DemiBold,
              "O bold italic stays on the run that has it, the next nested run is plain", runsOf(r));
    }
    // Single-level files: unchanged (no percent positions at all).
    {
        QTextDocument s;
        QTextCursor c(&s);
        put(c, QStringLiteral("H"), QString());
        put(c, QStringLiteral("2"), QStringLiteral("_"));
        put(c, QStringLiteral("O x"), QString());
        put(c, QStringLiteral("2"), QStringLiteral("^"));
        const QString p = dir + QStringLiteral("/single.odt");
        check(DocumentIo::save(&s, p, DocumentIo::Format::Odt, &err), "O single-level document saved", err);
        const QString x = member(p, QStringLiteral("content.xml"));
        check(!QRegularExpression(QStringLiteral("text-position=\"-?[1-9]")).match(x).hasMatch() && x.contains(QLatin1String("style:text-position=\"sub\""))
                  && x.contains(QLatin1String("style:text-position=\"super\"")),
              "O single levels: still plain super / sub, no percentages");
        QTextDocument r;
        check(DocumentIo::load(&r, p, &err) && runsOf(r) == QLatin1String("H[]2[_]O x[]2[^]"), "O ... and read back as before", runsOf(r));
    }

    // LibreOffice's own file (tests/data/lo-nested-scripts.odt, made from
    // lo-nested-scripts-source.fodt by LibreOffice).
    {
        QTextDocument lo;
        const QString p = QStringLiteral(ZW_SOURCE_DIR "/tests/data/lo-nested-scripts.odt");
        check(DocumentIo::load(&lo, p, &err), "O LibreOffice fixture opens", err);
        const QStringList lines = runsOf(lo).split(QStringLiteral("¶"));
        check(lines.value(0) == QStringLiteral("i[]D[_] = I[]0[_](e[]v[^]D[^_]/ηV[^]T[^_] − 1)[]"),
              "O the diode equation as LibreOffice wrote it (33% 58% and 14% 34%)", lines.value(0));
        check(lines.value(1) == QStringLiteral("x[]n[_]2[_^] and e[]x[^]2[^^]"), "O superscript in a subscript, superscript in a superscript",
              lines.value(1));
        check(lines.value(2) == QStringLiteral("Single level: H[]2[_]O, x[]2[^], m[]3[^].[]"),
              "O \"sub 58%\", \"super 58%\" and the bare \"super\" stay one level (loading unchanged)", lines.value(2));
        // And we save it, and it still reads the same.
        const QString out = dir + QStringLiteral("/lo-again.odt");
        check(DocumentIo::save(&lo, out, DocumentIo::Format::Odt, &err), "O LibreOffice's file saved by zwriter", err);
        QTextDocument r;
        check(DocumentIo::load(&r, out, &err) && runsOf(r) == runsOf(lo), "O ... and read back the same", runsOf(r));
    }

    // Nested text:span elements (what some other writers produce): an inner
    // position replaces the outer one, as in LibreOffice.
    {
        const QString auto_ = QStringLiteral(
            "<style:style style:name=\"S1\" style:family=\"text\"><style:text-properties style:text-position=\"super 58%\"/></style:style>"
            "<style:style style:name=\"S2\" style:family=\"text\"><style:text-properties style:text-position=\"sub 58%\"/></style:style>"
            "<style:style style:name=\"S3\" style:family=\"text\"><style:text-properties style:text-position=\"14% 34%\"/></style:style>"
            "<style:style style:name=\"B\" style:family=\"text\"><style:text-properties fo:font-weight=\"bold\"/></style:style>");
        const QString body = QStringLiteral(
            "<text:p>e<text:span text:style-name=\"S1\">v<text:span text:style-name=\"S2\">D</text:span>/V"
            "<text:span text:style-name=\"S3\">T</text:span><text:span text:style-name=\"B\">b</text:span></text:span> end</text:p>");
        const QString p = oddFile(dir, QStringLiteral("nested-spans.odt"), auto_, body);
        QTextDocument r;
        check(DocumentIo::load(&r, p, &err), "O nested text:span elements open", err);
        // Inner position replaces (sub, not sub-in-super); the plain span inside keeps the outer's.
        const QString runs = runsOf(r);
        check(runs.startsWith(QLatin1String("e[]v[^]D[_]/V[^]T[^_]b[^]")) && runs.endsWith(QLatin1String(" end[]")),
              "O an inner span's position replaces the outer one's; a span without one keeps it", runs);
    }

    // LibreOffice reading what zwriter wrote.
    {
        const LibreOfficeFlat office = libreOfficeFlat(path, dir);
        if (office.usable && !office.flat.isEmpty()) {
            check(office.flat.contains(QLatin1String("style:text-position=\"14% 34%\"")),
                  "O LibreOffice reads our nested position unchanged (14% 34%)");
            check(office.flat.contains(QLatin1String("style:text-position=\"super 58%\"")),
                  "O ... and the single levels as super 58%");
            // The text of the exponent is where we put it, in order.
            const int a = int(office.flat.indexOf(QLatin1String(">v<")));
            const int b = int(office.flat.indexOf(QStringLiteral(">/ηV<")));
            check(a > 0 && b > a, "O ... and the exponent's text is in order");
        } else {
            std::printf("SKIP  %s\n", qPrintable(office.why.isEmpty() ? QStringLiteral("LibreOffice gave no output") : office.why));
        }
    }
}

// ------------------------------------------------------------ R: RTF
void rtfTests(const QString &dir)
{
    QString err;
    QTextDocument d;
    diode(&d);
    const QString path = dir + QStringLiteral("/diode.rtf");
    check(DocumentIo::save(&d, path, DocumentIo::Format::Rtf, &err), "R diode equation saved as RTF", err);
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    const QString rtf = QString::fromLatin1(f.readAll());
    check(rtf.contains(QLatin1String("\\up")) && rtf.contains(QLatin1String("{\\*\\zwscript ^_ 24}")),
          "R nested runs: \\up for other readers and the {\\*\\zwscript} group for zwriter", rtf.mid(rtf.indexOf(QLatin1String("\\up")) - 30, 160));
    check(rtf.contains(QLatin1String("\\sub")) && rtf.contains(QLatin1String("\\super")), "R single levels are still \\super and \\sub");
    QTextDocument back;
    check(DocumentIo::load(&back, path, &err), "R reopened", err);
    check(runsOf(back) == kDiodeRuns, "R every level survives RTF", runsOf(back));
    // A reader that does not know \zwscript sees an ignorable destination: the text is unchanged.
    check(back.toPlainText() == d.toPlainText(), "R the text has no stray characters", back.toPlainText());
    // The size is the text's own (12 pt), not the \fs of the display.
    QTextDocument s;
    {
        QFont fo(QStringLiteral("Courier"), 12);
        s.setDefaultFont(fo);
        QTextCursor c(&s);
        QTextCharFormat big;
        big.setFontPointSize(20);
        put(c, QStringLiteral("x"), QStringLiteral("^_"), big);
    }
    const QString p2 = dir + QStringLiteral("/big.rtf");
    DocumentIo::save(&s, p2, DocumentIo::Format::Rtf, &err);
    QTextDocument r2;
    DocumentIo::load(&r2, p2, &err);
    QTextCursor c2(&r2);
    c2.setPosition(1);
    check(Scripts::stackOf(c2.charFormat()) == QLatin1String("^_") && qAbs(c2.charFormat().fontPointSize() - 20) < 0.6,
          "R a 20 pt nested run is 20 pt again", QString::number(c2.charFormat().fontPointSize()));
}

// ------------------------------------------------------------ E: export
void exportTests(const QString &dir)
{
    QString err;
    const QString chapter = dir + QStringLiteral("/Diodes");
    QDir().mkpath(chapter);
    {
        QTextDocument d;
        diode(&d);
        check(DocumentIo::save(&d, chapter + QStringLiteral("/01 Diode.odt"), DocumentIo::Format::Odt, &err), "E chapter saved", err);
    }
    BookManifest book = BookManifest::fromFolder(chapter);
    book.setTitle(QStringLiteral("Diodes"));
    const QPageLayout layout(QPageSize(QPageSize::Letter), QPageLayout::Portrait, QMarginsF(25, 25, 25, 25), QPageLayout::Millimeter);
    const QFont font(QStringLiteral("Courier"), 12);
    BookExport::Options opt;
    opt.toc = opt.titlePage = false;
    const BookExport::Result r = BookExport::build(book, opt, pageOf(layout), font);
    check(r.doc && runsOf(*r.doc).contains(QStringLiteral("e[]v[^]D[^_]/ηV[^]T[^_] − 1)")),
          "E the book layout that PDF export paints keeps every level", r.doc ? runsOf(*r.doc) : QString());
    const QString epub = dir + QStringLiteral("/diodes.epub");
    check(BookExport::writeEpub(book, opt, epub, &err), "E EPUB written", err);
    const QString ch = member(epub, QStringLiteral("OEBPS/ch01.xhtml"));
    check(ch.contains(QStringLiteral("<sup>v</sup><sup><sub>D</sub></sup><sup>/ηV</sup><sup><sub>T</sub></sup>")),
          "E EPUB nests the tags: <sup><sub>D</sub></sup>", ch.mid(ch.indexOf(QLatin1String("(e")), 160));
    check(ch.contains(QLatin1String("i<sub>D</sub>")) && ch.contains(QLatin1String("I<sub>0</sub>")), "E ... and single levels are as before");
    // A superscript in a subscript, three levels.
    {
        const QString d2 = dir + QStringLiteral("/Deep");
        QDir().mkpath(d2);
        QTextDocument d;
        QTextCursor c(&d);
        put(c, QStringLiteral("a"), QStringLiteral("_^"));
        put(c, QStringLiteral("b"), QStringLiteral("^_^"));
        DocumentIo::save(&d, d2 + QStringLiteral("/01 Deep.odt"), DocumentIo::Format::Odt, &err);
        BookManifest deep = BookManifest::fromFolder(d2);
        deep.setTitle(QStringLiteral("Deep"));
        const QString e2 = dir + QStringLiteral("/deep.epub");
        check(BookExport::writeEpub(deep, opt, e2, &err), "E deep EPUB written", err);
        const QString x = member(e2, QStringLiteral("OEBPS/ch01.xhtml"));
        check(x.contains(QLatin1String("<sub><sup>a</sup></sub>")) && x.contains(QLatin1String("<sup><sub><sup>b</sup></sub></sup>")),
              "E sub-in-sup order and three levels", x.right(300));
    }
    const QString pdf = dir + QStringLiteral("/diodes.pdf");
    check(BookExport::writePdf(book, opt, layout, font, pdf, nullptr, &err), "E PDF written", err);
    QProcess pt;
    pt.start(QStringLiteral("pdftotext"), {pdf, QStringLiteral("-")});
    if (pt.waitForStarted(3000) && pt.waitForFinished(10000) && pt.exitCode() == 0) {
        const QString txt = QString::fromUtf8(pt.readAllStandardOutput()).simplified();
        check(txt.contains(QStringLiteral("ηV")) && txt.contains(QStringLiteral("− 1)")), "E PDF text has the equation (pdftotext)", txt);
    } else {
        std::printf("SKIP  pdftotext not installed\n");
    }
    // The print copy (document PDF export) carries the display sizes.
    {
        QTextDocument d;
        diode(&d);
        const QTextDocument *src = &d;
        QScopedPointer<QTextDocument> copy(PrintLayout::copyForPrint(*src));
        QTextCursor c(copy.data());
        c.setPosition(copy->toPlainText().indexOf(QLatin1Char('v')) + 2);
        const QTextCharFormat cf = c.charFormat();
        check(cf.fontPointSize() > 0 && cf.fontPointSize() < 12 * Scripts::displayScale(1) && cf.baselineOffset() != 0,
              "E the print copy draws a nested run smaller and shifted", QString::number(cf.fontPointSize()));
        c.setPosition(copy->toPlainText().indexOf(QLatin1Char('v')) + 1);
        check(Scripts::stackOf(c.charFormat()) == QLatin1String("^") && c.charFormat().fontPointSize() <= 0,
              "E ... a single level is left to Qt");
        check(Scripts::stackOf(d.begin().begin().fragment().charFormat()).isEmpty()
                  && Scripts::depthOf(QTextCursor(&d).charFormat()) == 0,
              "E ... and the source document is not touched");
    }
}

// ------------------------------------------------------------ H: HTML marker
void markerTests()
{
    using namespace Scripts;
    {
        QTextDocument d;
        d.setHtml(QStringLiteral("<p>a <a name=\"%1\">D</a> b</p>").arg(htmlMarkerName(QStringLiteral("^_"))));
        adoptHtmlMarkers(&d);
        QTextCursor c(&d);
        c.setPosition(3);
        const QTextCharFormat f = c.charFormat();
        check(stackOf(f) == QLatin1String("^_") && !f.isAnchor() && f.anchorNames().isEmpty() && f.anchorHref().isEmpty(),
              "H the marker becomes the stack and leaves no anchor behind", runsOf(d));
        check(!f.fontUnderline() && !f.hasProperty(QTextFormat::ForegroundBrush) && !f.hasProperty(QTextFormat::TextUnderlineStyle),
              "H ... and no link styling (underline, link colour)");
        c.setPosition(2);
        check(!c.charFormat().isAnchor() && stackOf(c.charFormat()).isEmpty(), "H text next to it is unchanged");
    }
    {
        // A hyperlink around and beside a nested run keeps its href.
        QTextDocument d;
        d.setHtml(QStringLiteral("<p><a href=\"https://example.com/x\">see </a><a name=\"%1\">D</a>"
                                 "<a href=\"https://example.com/y\">more</a> plain</p>")
                      .arg(htmlMarkerName(QStringLiteral("^_"))));
        adoptHtmlMarkers(&d);
        QStringList hrefs;
        QString stacks;
        for (auto it = d.begin().begin(); !it.atEnd(); ++it) {
            hrefs << it.fragment().charFormat().anchorHref();
            stacks += stackOf(it.fragment().charFormat()) + QLatin1Char('|');
        }
        check(hrefs.contains(QStringLiteral("https://example.com/x")) && hrefs.contains(QStringLiteral("https://example.com/y")),
              "H neighbouring hyperlinks keep their href", hrefs.join(QLatin1Char(' ')));
        check(stacks.contains(QLatin1String("^_")), "H ... and the nested run is found", stacks);
    }
    {
        // A marker inside a hyperlink: the href is kept and the stack applied.
        QTextDocument d;
        d.setHtml(QStringLiteral("<p><a href=\"https://example.com/z\">link <a name=\"%1\">D</a> text</a></p>")
                      .arg(htmlMarkerName(QStringLiteral("^_"))));
        adoptHtmlMarkers(&d);
        QString hrefs, stacks;
        for (auto it = d.begin().begin(); !it.atEnd(); ++it) {
            hrefs += it.fragment().charFormat().anchorHref() + QLatin1Char('|');
            stacks += stackOf(it.fragment().charFormat()) + QLatin1Char('|');
        }
        // The fragment that carries the nested stack must still be the hyperlink.
        QString nestedHref;
        bool nestedFound = false;
        for (auto it = d.begin().begin(); !it.atEnd(); ++it) {
            if (stackOf(it.fragment().charFormat()) == QLatin1String("^_")) {
                nestedFound = true;
                nestedHref = it.fragment().charFormat().anchorHref();
            }
        }
        check(nestedFound && nestedHref == QLatin1String("https://example.com/z"),
              "H a marker inside a hyperlink: the nested fragment keeps the link's href",
              QStringLiteral("found=%1 href=%2 | %3 / %4").arg(nestedFound).arg(nestedHref, hrefs, stacks));
    }
    {
        // A real hyperlink in a document with a nested run: ODT save and open (the hyperlink is as before).
        QTextDocument d;
        QTextCursor c(&d);
        QTextCharFormat link;
        link.setAnchor(true);
        link.setAnchorHref(QStringLiteral("https://example.com/v"));
        link.setFontUnderline(true);
        put(c, QStringLiteral("see "), QString(), link);
        put(c, QStringLiteral("D"), QStringLiteral("^_"), link);
        put(c, QStringLiteral(" and "), QString());
        put(c, QStringLiteral("E"), QStringLiteral("^_"));
        QTemporaryDir tmp;
        QString err;
        const QString p = tmp.path() + QStringLiteral("/link.odt");
        check(DocumentIo::save(&d, p, DocumentIo::Format::Odt, &err), "H document with a hyperlink and nested runs saved", err);
        QTextDocument r;
        check(DocumentIo::load(&r, p, &err), "H ... and reopened", err);
        check(runsOf(r).contains(QLatin1String("E[^_]")), "H the nested run after the hyperlink is intact", runsOf(r));
        const QString x = member(p, QStringLiteral("content.xml"));
        check(x.contains(QLatin1String("xlink:href=\"https://example.com/v\"")), "H the hyperlink's href is in the file");
        // E is plain text, not a link: no anchor, no underline.
        QTextCursor e(&r);
        e.setPosition(r.toPlainText().indexOf(QLatin1Char('E')) + 1);
        check(!e.charFormat().isAnchor() && !e.charFormat().fontUnderline(), "H the nested run that is not a link has no link styling");
    }
}

// ------------------------------------------------------------ C: copy and paste
struct Paster : PageTextEdit {
    using PageTextEdit::insertFromMimeData;
};

void clipboardTests()
{
    PageTextEdit src;
    src.resize(600, 200);
    {
        QFont f(QStringLiteral("Courier"), 12);
        src.document()->setDefaultFont(f);
        QTextCursor c(src.document());
        put(c, QStringLiteral("(e"), QString());
        put(c, QStringLiteral("v"), QStringLiteral("^"));
        put(c, QStringLiteral("D"), QStringLiteral("^_"));
        put(c, QStringLiteral("/ηV"), QStringLiteral("^"));
        put(c, QStringLiteral("T"), QStringLiteral("^_"));
        put(c, QStringLiteral(")"), QString());
    }
    src.show();
    QApplication::processEvents();
    const QString before = runsOf(*src.document());
    QTextCursor sel(src.document());
    sel.setPosition(2);
    sel.setPosition(src.document()->characterCount() - 2, QTextCursor::KeepAnchor);
    src.setTextCursor(sel);
    src.copy();
    check(QApplication::clipboard()->mimeData()->hasFormat(QString::fromLatin1(Scripts::kMimeType)),
          "C copying a selection with nested runs puts the extra format on the clipboard",
          QApplication::clipboard()->mimeData()->formats().join(QLatin1Char(' ')));

    PageTextEdit dst;
    dst.resize(600, 200);
    dst.show();
    QApplication::processEvents();
    QTextCursor c(dst.document());
    c.insertText(QStringLiteral("X: "));
    dst.setTextCursor(c);
    dst.moveCursor(QTextCursor::End);
    const int undoBefore = dst.document()->availableUndoSteps();
    dst.paste();
    QApplication::processEvents();
    check(runsOf(*dst.document()) == QStringLiteral("X: []v[^]D[^_]/ηV[^]T[^_]"), "C paste in the same editor type keeps the nested levels",
          runsOf(*dst.document()));
    dst.undo();
    check(dst.toPlainText() == QLatin1String("X: "), "C one undo takes the whole paste back (text and levels)", dst.toPlainText());
    dst.redo();
    check(runsOf(*dst.document()) == QStringLiteral("X: []v[^]D[^_]/ηV[^]T[^_]"), "C redo brings the nested levels back", runsOf(*dst.document()));
    Q_UNUSED(undoBefore);

    // Cut keeps them too; paste into the middle of text.
    src.setTextCursor(sel);
    src.cut();
    check(src.toPlainText() == QLatin1String("(e)"), "C cut removes the selection", src.toPlainText());
    QTextCursor mid(src.document());
    mid.setPosition(2);
    src.setTextCursor(mid);
    src.paste();
    check(runsOf(*src.document()) == before, "C cut and paste back is the original", runsOf(*src.document()));

    // Text that is not what was copied (the clipboard changed under us) gets no levels.
    {
        QMimeData m;
        m.setHtml(QStringLiteral("<p>other</p>"));
        m.setText(QStringLiteral("other"));
        QByteArray json = "{\"text\":\"zzzzz\",\"runs\":[{\"at\":0,\"len\":5,\"stack\":\"^_\"}]}";
        m.setData(QString::fromLatin1(Scripts::kMimeType), json);
        Paster e3;
        e3.show();
        e3.insertFromMimeData(&m);
        check(runsOf(*e3.document()) == QLatin1String("other[]"), "C a mismatched payload is ignored", runsOf(*e3.document()));
    }
    // A selection with no nested run adds nothing to the clipboard.
    {
        QTextCursor s2(src.document());
        s2.setPosition(0);
        s2.setPosition(2, QTextCursor::KeepAnchor);
        src.setTextCursor(s2);
        src.copy();
        check(!QApplication::clipboard()->mimeData()->hasFormat(QString::fromLatin1(Scripts::kMimeType)),
              "C copying plain text adds no extra format");
    }
}
} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    modelTests();
    displayTests();
    odtTests(tmp.path());
    rtfTests(tmp.path());
    exportTests(tmp.path());
    markerTests();
    clipboardTests();
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
