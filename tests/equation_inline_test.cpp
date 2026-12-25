// Equations in a line of text.
//   B  on the baseline: paragraphs, tables, any line spacing, screen and page
//   I  inserting, typing on, moving out to a line of its own and back
//   F  ODT, RTF, LibreOffice
//   M  $…$ in Markdown
#include "DocumentIo.hpp"
#include "Equation.hpp"
#include "EquationMarkdown.hpp"
#include "EquationObjects.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"
#include "ZipPackage.hpp"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPdfWriter>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextLayout>
#include <QTextTable>

#include <cstdio>
#include <memory>

namespace {

int g_failures = 0;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", qPrintable(what), detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    g_failures += ok ? 0 : 1;
}

const QChar kPicture(0xFFFC);
// A block that stands on the baseline, then something flat or deep.
const QString kFlat = QStringLiteral("\\rule{6pt}{6pt}_D");
const QString kDeep = QStringLiteral("\\rule{6pt}{6pt}\\frac{a}{\\frac{b}{\\frac{c}{d}}}");

QTextImageFormat pictureAt(const QTextDocument &doc, int i) { return Images::imageFormats(&doc).value(i); }

int positionOf(const QTextDocument &doc, int i = 0)
{
    qsizetype at = -1;
    for (; i >= 0; --i) {
        at = doc.toPlainText().indexOf(kPicture, at + 1);
    }
    return int(at);
}

constexpr int kZoom = 8;

QImage draw(QTextDocument *doc, qreal top, qreal height)
{
    QImage img(700 * kZoom, int(height * kZoom), QImage::Format_Grayscale8);
    img.fill(Qt::white);
    QPainter p(&img);
    p.scale(kZoom, kZoom);
    p.translate(0, -top);
    QAbstractTextDocumentLayout::PaintContext ctx;
    ctx.palette = QPalette(Qt::black, Qt::white);
    doc->documentLayout()->draw(&p, ctx);
    return img;
}

// Bottom of the block of every equation in the document against the baseline of
// its line, and whether it stays within the line, or below it only as far as
// text does.
void checkBaselines(QTextDocument *doc, const QString &what)
{
    int n = 0;
    qreal worst = 0;
    qreal out = 0;
    qreal spare = 0; // room on both sides that nothing needs
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        for (int i = 0; i < b.text().size(); ++i) {
            if (b.text().at(i) != kPicture) {
                continue;
            }
            ++n;
            const QRectF place = doc->documentLayout()->blockBoundingRect(b);
            const QTextLine l = b.layout()->lineForTextPosition(i);
            const qreal top = place.top() + l.y() + l.ascent() - 9; // below the line above
            const QImage img = draw(doc, top, l.height() + 60);
            const qreal x0 = place.left() + l.cursorToX(i);
            const int x = int((x0 + 3.5 * PrintLayout::layoutDpi() / 72.0) * kZoom); // inside the block
            int bottom = -1;
            int first = -1;
            for (int y = 0; y < img.height(); ++y) {
                if (img.constScanLine(y)[x] < 128) {
                    first = first < 0 ? y : first;
                    bottom = y;
                } else if (bottom >= 0 && bottom - first > 4 * kZoom) {
                    break;
                }
            }
            worst = qMax(worst, qAbs((bottom + 1) / qreal(kZoom) + top - (place.top() + l.y() + l.ascent())));
            const QTextImageFormat f = Images::formatAt(doc, b.position() + i).toImageFormat();
            const qreal below = f.height() * f.doubleProperty(Images::DepthProperty);
            const qreal em = 12.0 * PrintLayout::layoutDpi() / 72.0;
            const qreal room = f.verticalAlignment() == QTextCharFormat::AlignMiddle ? l.height() - l.ascent() : 0.376 * em;
            if (f.verticalAlignment() == QTextCharFormat::AlignMiddle) {
                spare = qMax(spare, qMin(l.ascent() - (f.height() - below), room - below));
            }
            out = qMax(out, qMax(f.height() - below - l.ascent(), below - room));
        }
    }
    check(n > 0 && worst < 0.4, QStringLiteral("B %1: on the baseline").arg(what), QStringLiteral("%1 of them, off by %2 px").arg(n).arg(worst));
    check(out < 0.6, QStringLiteral("B %1: nothing sticks out").arg(what), QString::number(out));
    check(spare < 1.6, QStringLiteral("B %1: no more room than it needs").arg(what), QString::number(spare));
}

void fill(QTextDocument *doc)
{
    QFont f(QStringList{QStringLiteral("TeX Gyre Heros"), QStringLiteral("Helvetica")});
    f.setPointSizeF(12);
    doc->setDefaultFont(f);
    QTextCursor c(doc);
    c.insertText(QStringLiteral("Hxg "));
    for (int i = 0; i < 6; ++i) {
        Equations::insertInText(c, i % 3 == 1 ? kDeep : kFlat, 12);
        c.insertText(QStringLiteral(" and some more text to wrap at the end of the line Hxg "), Equations::textFormatAt(c));
    }
    QTextTable *t = c.insertTable(2, 2);
    QTextCursor cell = t->cellAt(1, 1).firstCursorPosition();
    cell.insertText(QStringLiteral("cell "));
    Equations::insertInText(cell, kDeep, 12);
    Equations::insertInText(cell, kFlat, 12);
}

void testBaseline()
{
    for (const bool painter : {true, false}) { // the editor's, and the one for pages
        for (const int spacing : {100, 200}) {
            QTextDocument doc;
            painter ? void(EquationPainter::install(&doc)) : Images::layOutInText(&doc);
            doc.setTextWidth(600);
            fill(&doc);
            QTextCursor all(&doc);
            all.select(QTextCursor::Document);
            QTextBlockFormat bf;
            bf.setLineHeight(spacing, QTextBlockFormat::ProportionalHeight);
            all.mergeBlockFormat(bf);
            checkBaselines(&doc, QStringLiteral("%1, %2 %").arg(painter ? QStringLiteral("screen") : QStringLiteral("page")).arg(spacing));
        }
    }
    // A subscript keeps the lines as they are; other pictures are left alone.
    QTextDocument doc;
    EquationPainter::install(&doc);
    doc.setTextWidth(600);
    QTextCursor c(&doc);
    c.insertText(QStringLiteral("Text "));
    const qreal before = doc.size().height();
    Equations::insertInText(c, QStringLiteral("v_D"), doc.defaultFont().pointSizeF());
    check(qAbs(doc.size().height() - before) <= 1.0, "B a subscript does not push the lines apart",
          QStringLiteral("%1 -> %2").arg(before).arg(doc.size().height()));
    Images::layOutInText(&doc);
    check(dynamic_cast<EquationPainter *>(doc.documentLayout()->handlerForObject(QTextFormat::ImageObject)), "B the editor keeps its painter");

    // Resized or floating.
    QTextDocument big;
    EquationPainter::install(&big);
    big.setTextWidth(600);
    fill(&big);
    const int at = positionOf(big);
    QTextCursor sel = Images::imageAt(&big, at);
    const QTextImageFormat f = sel.charFormat().toImageFormat();
    Images::applyImage(sel, f.name(), f.width() * 3, f.height() * 3, Images::Wrap::Inline);
    const QTextImageFormat g = Images::formatAt(&big, at).toImageFormat();
    check(g.verticalAlignment() == QTextCharFormat::AlignMiddle && Images::isInText(g), "B resized: gets its room");
    checkBaselines(&big, QStringLiteral("one three times the size"));
    sel = Images::imageAt(&big, at);
    Images::applyImage(sel, f.name(), f.width(), f.height(), Images::Wrap::Left);
    draw(&big, 0, 300);
    check(Images::wrapAt(&big, at) == Images::Wrap::Left, "B may float");

    // Printed: the page has them on the baseline too (more than one page).
    QTextDocument src;
    fill(&src);
    QTextCursor end(&src);
    end.movePosition(QTextCursor::End);
    for (int i = 0; i < 80; ++i) {
        end.insertBlock(QTextBlockFormat(), QTextCharFormat());
        end.insertText(QStringLiteral("Line "));
        Equations::insertInText(end, i % 2 ? kDeep : kFlat, 12);
    }
    PrintLayout::Page page;
    page.sheetMm = QSizeF(210, 297);
    page.marginsMm = QMarginsF(25, 25, 25, 25);
    std::unique_ptr<QTextDocument> pages(PrintLayout::copyForPrint(src));
    pages->setDefaultFont(src.defaultFont());
    PrintLayout::preparePages(pages.get(), page);
    check(pages->pageCount() > 1, "B pages");
    checkBaselines(pages.get(), QStringLiteral("printed"));
}

void testInsert()
{
    const QString latex = QStringLiteral("\\frac{a}{b}");
    QTextDocument doc(QStringLiteral("Hello world"));
    QTextCursor c(&doc);
    c.setPosition(6);
    QTextCharFormat red;
    red.setFontItalic(true);
    QTextCursor all(&doc);
    all.select(QTextCursor::Document);
    all.mergeCharFormat(red);
    doc.clearUndoRedoStacks();
    check(!Equations::insertInText(c, QStringLiteral("\\frac{a"), 12) && !doc.isUndoAvailable(), "I a mistake changes nothing");
    check(Equations::insertInText(c, latex, 12) && doc.toPlainText() == QStringLiteral("Hello \uFFFCworld") && c.position() == 7, "I in the text");
    const QTextImageFormat f = pictureAt(doc, 0);
    const Equation eq = Equation::parse(latex, 12, Equation::Style::Inline);
    check(qAbs(f.height() - eq.size().height() * PrintLayout::layoutDpi() / 72.0) < 0.01 && Images::isInText(f)
              && qAbs(f.doubleProperty(Images::DepthProperty) - eq.descent() / eq.size().height()) < 0.001,
          "I compact, with its depth");
    c.insertText(QStringLiteral("x"), Equations::textFormatAt(c));
    const QTextCharFormat typed = Images::formatAt(&doc, 7);
    check(typed.fontItalic() && !typed.isImageFormat() && Equations::latexOf(typed).isEmpty() && !Images::isInText(typed), "I typing goes on as text");
    doc.undo();
    doc.undo();
    check(doc.toPlainText() == QLatin1String("Hello world"), "I one undo step", doc.toPlainText());

    const auto inSentence = [](const char *text, int at) {
        QTextDocument d(QString::fromUtf8(text));
        QTextCursor k(&d);
        k.setPosition(at);
        return Equations::isInSentence(k);
    };
    check(!inSentence("", 0) && !inSentence("Done. ", 6) && !inSentence("It is given by:", 15) && inSentence("where ", 6) && inSentence("a b", 0)
              && inSentence("Done. Next", 6),
          "I the choice the window starts with");

    // Out to a line of its own, and back.
    const auto moved = [&](const QStringList &paragraphs, Equation::Style to) {
        auto d = std::make_unique<QTextDocument>();
        QTextCursor k(d.get());
        for (int i = 0; i < paragraphs.size(); ++i) {
            if (i > 0) {
                k.insertBlock(QTextBlockFormat(), QTextCharFormat());
            }
            const QStringList parts = paragraphs.at(i).split(QLatin1Char('@'));
            k.insertText(parts.at(0));
            if (parts.size() > 1) {
                if (to == Equation::Style::Display) {
                    Equations::insertInText(k, latex, 12);
                } else {
                    QTextCursor whole(k.block());
                    Equations::replaceWithDisplay(whole, latex, 12, 0);
                    k = whole;
                }
                if (!parts.at(1).isEmpty() && to == Equation::Style::Inline) {
                    k.setBlockFormat(QTextBlockFormat()); // text beside it: not centred
                }
                k.insertText(parts.at(1), QTextCharFormat());
            }
        }
        const QString text = d->toPlainText();
        d->clearUndoRedoStacks();
        int p = -1;
        check(Equations::replaceAt(d.get(), positionOf(*d), latex, 12, to, &p), "I moves");
        QString now = d->toPlainText();
        check(p == positionOf(*d) && Equations::styleOf(Images::formatAt(d.get(), p)) == to, "I and says where it went",
              QStringLiteral("%1 %2").arg(p).arg(positionOf(*d)));
        const bool centred = d->findBlock(p).blockFormat().alignment().testFlag(Qt::AlignHCenter);
        check(centred == (to == Equation::Style::Display), "I centred only on its own line", now);
        for (const QTextBlock &b : {d->findBlock(p).previous(), d->findBlock(p).next()}) {
            check(!b.isValid() || !b.blockFormat().alignment().testFlag(Qt::AlignHCenter), "I the text around it is not centred");
        }
        d->undo();
        check(d->toPlainText() == text && !d->isUndoAvailable(), "I moving is one undo step", d->toPlainText());
        return now.replace(kPicture, QLatin1Char('@')).split(QLatin1Char('\n'));
    };
    const auto same = [&](const char *name, const QStringList &got, const QStringList &want) {
        check(got == want, QStringLiteral("I %1").arg(QLatin1String(name)), got.join(QLatin1Char('|')));
    };
    using S = QStringList;
    const auto out = Equation::Style::Display;
    const auto in = Equation::Style::Inline;
    same("out of a sentence", moved(S{"The value @ is small.", "Next."}, out), S{"The value", "@", "is small.", "Next."});
    same("out of a sentence's end", moved(S{"The value @", "Next."}, out), S{"The value", "@", "Next."});
    same("out of a sentence's start", moved(S{"First.", "@ is small."}, out), S{"First.", "@", "is small."});
    same("out, alone", moved(S{"First.", "@", "Next."}, out), S{"First.", "@", "Next."});
    same("into the sentence around it", moved(S{"The value", "@", "is small."}, in), S{"The value @ is small."});
    same("before a comma", moved(S{"The value is", "@", ", where"}, in), S{"The value is @, where"});
    same("after a colon", moved(S{"The value is:", "@", "Next."}, in), S{"The value is: @", "Next."});
    same("between sentences: stays", moved(S{"First.", "@", "Next."}, in), S{"First.", "@", "Next."});
    same("starts the next one", moved(S{"First.", "@", "is small."}, in), S{"First.", "@ is small."});
    same("at the start", moved(S{"@", "Next."}, in), S{"@", "Next."});
    same("with text beside it", moved(S{"a", "@ b"}, in), S{"a", "@ b"});

    // Not out of a table's cell, not into a heading.
    QTextDocument d;
    QTextCursor k(&d);
    k.insertText(QStringLiteral("before"));
    QTextTable *t = k.insertTable(1, 2);
    QTextCursor a = t->cellAt(0, 0).firstCursorPosition();
    a.insertText(QStringLiteral("cell"));
    QTextCursor b = t->cellAt(0, 1).firstCursorPosition();
    Equations::replaceWithDisplay(b, latex, 12, 0);
    check(Equations::replaceAt(&d, positionOf(d), latex, 12, in) && t->cellAt(0, 1).firstCursorPosition().block().text() == QString(kPicture)
              && t->cellAt(0, 0).firstCursorPosition().block().text() == QLatin1String("cell"),
          "I stays in its table cell", d.toPlainText());
}

QByteArray member(const QString &odt, const QString &name)
{
    ZipPackage::Package pkg;
    QString err;
    pkg.read(odt, &err);
    return pkg.member(name);
}

void compare(const QString &how, const QTextDocument &doc, const QTextDocument &back)
{
    const auto a = Images::imageFormats(&doc);
    const auto b = Images::imageFormats(&back);
    bool same = a.size() == b.size() && !a.isEmpty();
    for (int i = 0; same && i < a.size(); ++i) {
        same = Equations::latexOf(a.at(i)) == Equations::latexOf(b.at(i)) && Images::isInText(b.at(i)) && qAbs(a.at(i).width() - b.at(i).width()) < 0.05
               && qAbs(a.at(i).height() - b.at(i).height()) < 0.05
               && qAbs(a.at(i).doubleProperty(Images::DepthProperty) - b.at(i).doubleProperty(Images::DepthProperty)) < 0.001
               && a.at(i).verticalAlignment() == b.at(i).verticalAlignment();
    }
    check(same, QStringLiteral("F %1: the same equations, in the text").arg(how), QString::number(b.size()));
}

void testFiles(const QString &dir)
{
    QTextDocument doc;
    fill(&doc);
    QString err;
    const QString odt = dir + QStringLiteral("/a.odt");
    QTextDocument back;
    check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err) && DocumentIo::load(&back, odt, &err), "F ODT", err);
    compare(QStringLiteral("ODT"), doc, back);
    check(back.toPlainText() == doc.toPlainText(), "F ODT: the text", back.toPlainText());
    const QString xml = QString::fromUtf8(member(odt, QStringLiteral("content.xml")));
    const Equation eq = Equation::parse(kFlat, 12, Equation::Style::Inline);
    const auto y = QRegularExpression(QStringLiteral("svg:y=\"(-[0-9.]+)pt\"")).match(xml);
    check(qAbs(-y.captured(1).toDouble() - (eq.size().height() - eq.descent())) < 0.01, "F ODT: placed from the baseline", y.captured(1));
    check(xml.count(QLatin1String("draw:style-name=\"zwEquationInText\"")) == 8 && xml.count(QLatin1String("style:name=\"zwEquationInText\"")) == 1,
          "F ODT: its style");

    // LibreOffice puts an empty paragraph into each picture.
    ZipPackage::Package pkg;
    pkg.read(odt, &err);
    QString theirXml = xml;
    theirXml.replace(QRegularExpression(QStringLiteral("(<draw:image[^>]*[^/>])\\s*/>")), QStringLiteral("\\1><text:p/></draw:image>"));
    theirXml.replace(QLatin1String("></draw:image>"), QLatin1String("><text:p/></draw:image>"));
    pkg.setMember(QStringLiteral("content.xml"), theirXml.toUtf8());
    const QString theirOdt = dir + QStringLiteral("/theirs.odt");
    QTextDocument theirDoc;
    check(theirXml.count(QLatin1String("<text:p/></draw:image>")) >= 8 && pkg.write(theirOdt, &err) && DocumentIo::load(&theirDoc, theirOdt, &err)
              && theirDoc.toPlainText() == doc.toPlainText(),
          "F a paragraph inside a picture does not end the text's", theirDoc.toPlainText());

    const QString rtf = dir + QStringLiteral("/a.rtf");
    QTextDocument fromRtf;
    check(DocumentIo::save(&doc, rtf, DocumentIo::Format::Rtf, &err) && DocumentIo::load(&fromRtf, rtf, &err), "F RTF", err);
    const auto a = Images::imageFormats(&doc);
    const auto b = Images::imageFormats(&fromRtf);
    check(a.size() == b.size() && Images::isInText(b.value(0)) && Equations::latexOf(b.value(1)) == kDeep
              && qAbs(a.value(1).height() - b.value(1).height()) < 1.5,
          "F RTF: still in the text");
    QFile f(rtf);
    check(f.open(QIODevice::ReadOnly) && f.readAll().count("{\\dn") == 8, "F RTF: lowered");

    const QString soffice = QStandardPaths::findExecutable(QStringLiteral("soffice"));
    if (soffice.isEmpty()) {
        std::printf("SKIP  F LibreOffice not installed\n");
        return;
    }
    QProcess lo;
    lo.setProcessChannelMode(QProcess::MergedChannels);
    lo.start(soffice, {QStringLiteral("--headless"), QStringLiteral("-env:UserInstallation=file://") + dir + QStringLiteral("/lo-profile"),
                       QStringLiteral("--convert-to"), QStringLiteral("odt"), QStringLiteral("--outdir"), dir + QStringLiteral("/lo"), odt});
    lo.waitForFinished(60000);
    QTextDocument fromLo;
    if (!QFile::exists(dir + QStringLiteral("/lo/a.odt"))) {
        std::printf("SKIP  F LibreOffice did not convert: %s\n", lo.readAll().constData());
        return;
    }
    check(DocumentIo::load(&fromLo, dir + QStringLiteral("/lo/a.odt"), &err), "F LibreOffice's copy", err);
    compare(QStringLiteral("LibreOffice"), doc, fromLo);
    check(fromLo.toPlainText() == doc.toPlainText(), "F LibreOffice: the text after a picture is there", fromLo.toPlainText());
    const QString theirs = QString::fromUtf8(member(dir + QStringLiteral("/lo/a.odt"), QStringLiteral("content.xml")));
    check(theirs.count(QRegularExpression(QStringLiteral("<draw:frame[^>]*svg:y=\"-0"))) == 8, "F LibreOffice understood the place");
}

void testMarkdown(const QString &dir)
{
    const struct {
        const char *text;
        QStringList latex;
    } cases[] = {
        {"where $v_D$ is", {"v_D"}},
        {"$x$", {"x"}},
        {"$x$, $y$.", {"x", "y"}},
        {"It costs $5 to $10.", {}},
        {"$5 and $6, or 7$", {"6, or 7"}},
        {"from $5 to 6$8", {}},
        {"$ x$ and $x $", {}},
        {"a \\$x$ b", {}},
        {"\\$5 is $x$", {"x"}},
        {"$\\text{\\$5}$", {"\\text{\\$5}"}},
        {"`$x$` and $y$", {"y"}},
        {"[a](http://b.c/$x$)", {}},
        {"so $$x$$ holds, $y$", {"y"}},
        {"    $x$", {}},
        {"    - item $x$", {"x"}},
        {"# On $x^2$", {"x^2"}},
        {"$\\nosuch{x}$", {}},
        {"$", {}},
        {"$$", {}},
        {"$$$", {}},
        {"$x\\", {}},
        {"$x\\$", {}},
    };
    for (const auto &k : cases) {
        const QString text = QString::fromUtf8(k.text);
        QStringList got;
        for (const auto &e : Equations::findInMarkdownLine(text, 0)) {
            got << e.latex;
            check(text.mid(e.start, e.length) == QStringLiteral("$%1$").arg(e.latex), "M where it is");
        }
        check(got == k.latex, QStringLiteral("M %1").arg(text), got.join(QLatin1Char('|')));
        QTextDocument doc;
        doc.setPlainText(text);
        check(Equations::adoptMarkdownText(&doc, 12, 600) == k.latex.size() && (!k.latex.isEmpty() || doc.toPlainText() == text),
              QStringLiteral("M %1: the document").arg(text), doc.toPlainText());
    }

    // Written, and read back.
    QTextDocument doc;
    QTextCursor c(&doc);
    c.insertText(QStringLiteral("Here "));
    Equations::insertInText(c, QStringLiteral("a_1 % note\n+ b_2"), 12);
    c.insertText(QStringLiteral(" and "), QTextCharFormat());
    Equations::insertInText(c, QStringLiteral("\\frac{a}{b}"), 12);
    c.insertText(QStringLiteral(", then"), QTextCharFormat());
    Equations::insertDisplay(c, QStringLiteral("x^2"), 12);
    Equations::insertInText(c, QStringLiteral("y"), 12);
    const QString md = dir + QStringLiteral("/m.md");
    QString err;
    std::unique_ptr<QTextDocument> copy(Images::withPicturesAsMarkdownLinks(&doc, md, &err));
    check(DocumentIo::save(copy.get(), md, DocumentIo::Format::Markdown, &err), "M saves", err);
    QFile f(md);
    const QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    check(text.startsWith(QLatin1String("Here $a_1 + b_2$ and $\\frac{a}{b}$, then\n\n$$x^2$$\n\n$y$")), "M writes $…$", text);
    for (const bool rendered : {false, true}) {
        QTextDocument back;
        if (rendered) {
            Equations::setMarkdown(&back, text + QStringLiteral("\n\n## On $z_1$ *and* $5 to $10\n\n- item $w$\n\n`$c$`\n"), 12, 600);
        } else {
            back.setPlainText(text);
            Equations::adoptMarkdownText(&back, 12, 600);
        }
        const auto all = Images::imageFormats(&back);
        const QString how = rendered ? QStringLiteral("M rendered") : QStringLiteral("M as text");
        check(all.size() == (rendered ? 6 : 4) && Images::isInText(all.value(0)) && Images::isInText(all.value(1)) && !Images::isInText(all.value(2))
                  && Images::isInText(all.value(3)),
              how + QStringLiteral(": each as it was"), QString::number(all.size()));
        if (rendered) {
            check(back.toPlainText().contains(QStringLiteral("On \uFFFC and $5 to $10")) && back.toPlainText().contains(QLatin1String("$c$"))
                      && !back.toPlainText().contains(QLatin1String("zwriterEquation")),
                  how + QStringLiteral(": the rest"), back.toPlainText());
            check(all.value(4).doubleProperty(Images::PointSizeProperty) > 14, how + QStringLiteral(": the size of its heading"),
                  QString::number(all.value(4).doubleProperty(Images::PointSizeProperty)));
        }
    }
    const auto typed = [](const QString &latex) {
        QTextDocument d(QStringLiteral("a  b"));
        QTextCursor k(&d);
        k.setPosition(2);
        Equations::insertMarkdown(k, latex, Equation::Style::Inline);
        return d.toPlainText();
    };
    check(typed(QStringLiteral("x_1")) == QLatin1String("a $x_1$ b"), "M inserted in Markdown text");
    check(typed(QStringLiteral("\\text{$x$}")) == QLatin1String("a $$\\text{$x$}$$ b"), "M a $ inside");
    check(typed(QStringLiteral("5\\% % five\n+ 1")) == QLatin1String("a $5\\% + 1$ b"), "M a comment ends with its line", typed(QStringLiteral("5\\% % five\n+ 1")));
}

// Samples to look at.
void shoot()
{
    const QString dir = qEnvironmentVariable("ZW_SHOT_DIR");
    if (dir.isEmpty()) {
        return;
    }
    QTextDocument doc;
    QFont f(QStringList{QStringLiteral("TeX Gyre Heros"), QStringLiteral("Helvetica")});
    f.setPointSizeF(12);
    doc.setDefaultFont(f);
    Equations::setMarkdown(&doc, QStringLiteral(
        "The diode current $i_D$ depends on the voltage $v_D$ across it, and $e^{v_D/\\eta V_T}$ grows fast. Its small-signal resistance is "
        "$r_d = \\frac{\\eta V_T}{I_D}$, the sum $\\sum_{n=1}^{N} a_n$ is finite, and the root $\\sqrt{x^2+y^2}$ sits in the line. More plain text "
        "follows here, so that the spacing of ordinary lines can be compared with the lines above it.\n\n"
        "## A heading with $\\alpha_0$\n\n$$i_D = I_0\\left(e^{\\frac{v_D}{\\eta V_T}} - 1\\right)$$\n\nIt costs $5 to $10.\n"), 12, 600);
    DocumentIo::save(&doc, dir + QStringLiteral("/sample.odt"), DocumentIo::Format::Odt, nullptr);
    DocumentIo::save(&doc, dir + QStringLiteral("/sample.rtf"), DocumentIo::Format::Rtf, nullptr);
    QPdfWriter pdf(dir + QStringLiteral("/sample.pdf"));
    pdf.setResolution(300);
    pdf.setPageMargins(QMarginsF());
    pdf.setPageSize(QPageSize(QPageSize::A4));
    QPainter p(&pdf);
    PrintLayout::Page page;
    page.sheetMm = QSizeF(210, 297);
    page.marginsMm = QMarginsF(25, 25, 25, 25);
    PrintLayout::paintDocument(doc, &p, page, 300, 300, [&] { return pdf.newPage(); }, {}, 0);
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir dir;
    testBaseline();
    testInsert();
    testFiles(dir.path());
    testMarkdown(dir.path());
    shoot();
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
