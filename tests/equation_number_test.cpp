// Numbered equations: "(2.1)" at the right margin, in order.
//   N  adding, removing, renumbering, undo
//   P  their place: centred, the number at the margin and on the baseline
//   F  ODT, RTF, LibreOffice
//   M  \tag{} in Markdown
#include "DocumentIo.hpp"
#include "Equation.hpp"
#include "EquationMarkdown.hpp"
#include "EquationObjects.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QFile>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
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

const QString kLatex = QStringLiteral("i_D = I_0\\left(e^{\\frac{v_D}{\\eta V_T}} - 1\\right)");

const Equations::Number kAuto{Equations::Number::Automatic};

QString numbers(const QTextDocument &doc)
{
    QStringList out;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        const QString n = Images::equationNumber(b);
        if (!n.isEmpty()) {
            out << n;
        }
    }
    return out.join(QLatin1Char(' '));
}

int positionOf(const QTextDocument &doc, int i = 0)
{
    qsizetype at = -1;
    for (; i >= 0; --i) {
        at = doc.toPlainText().indexOf(QChar(0xFFFC), at + 1);
    }
    return int(at);
}

void fill(QTextDocument *doc, int n = 3)
{
    QFont f(QStringList{QStringLiteral("TeX Gyre Heros"), QStringLiteral("Helvetica")});
    f.setPointSizeF(12);
    doc->setDefaultFont(f);
    QTextCursor c(doc);
    for (int i = 0; i < n; ++i) {
        c.insertText(QStringLiteral("Paragraph %1 comes before an equation:").arg(i));
        Equations::insertDisplay(c, i == 1 ? QStringLiteral("E = mc^2") : kLatex, 12, kAuto);
    }
    c.insertText(QStringLiteral("End."));
    Equations::renumber(doc, 0);
}

void testNumbers()
{
    QTextDocument doc;
    fill(&doc);
    check(numbers(doc) == QLatin1String("(1) (2) (3)"), "N in order", numbers(doc));
    check(Equations::renumber(&doc, 4) == 3 && numbers(doc) == QLatin1String("(4.1) (4.2) (4.3)"), "N by chapter", numbers(doc));
    check(Equations::renumber(&doc, 4) == 0, "N nothing to do the second time");
    Equations::renumber(&doc, 0);

    // One in between; one without a number is passed over.
    doc.clearUndoRedoStacks();
    QTextCursor c(&doc);
    c.setPosition(5);
    Equations::insertDisplay(c, QStringLiteral("a"), 12, kAuto);
    Equations::renumber(&doc, 0, true);
    check(numbers(doc) == QLatin1String("(1) (2) (3) (4)"), "N one added before them", numbers(doc));
    doc.undo();
    check(numbers(doc) == QLatin1String("(1) (2) (3)") && !doc.isUndoAvailable(), "N one undo step for both", numbers(doc));
    const QString before = doc.toPlainText();
    int at = positionOf(doc, 1);
    check((Equations::numberAt(&doc, at) == kAuto) && Equations::replaceAt(&doc, at, QStringLiteral("E = mc^2"), 12, Equation::Style::Display, &at), "N number taken away");
    const QTextBlock b = doc.findBlock(at);
    check(b.text() == QString(QChar(0xFFFC)) && b.position() == at && b.blockFormat().alignment().testFlag(Qt::AlignHCenter)
              && b.blockFormat().tabPositions().isEmpty(),
          "N centred again", b.text());
    Equations::renumber(&doc, 0, true);
    check(numbers(doc) == QLatin1String("(1) (2)") && doc.toPlainText() != before, "N the rest closes up", numbers(doc));
    check(!Equations::numberedBefore(&doc, at + 1) && Equations::numberedBefore(&doc, at - 1) && !Equations::numberedBefore(&doc, 0),
          "N a new one is like the last one");
    doc.undo();
    check(doc.toPlainText() == before, "N undone together", doc.toPlainText());

    // In the window: change the LaTeX, move it into the text and back.
    at = positionOf(doc, 1);
    doc.clearUndoRedoStacks();
    check(!Equations::replaceAt(&doc, at, QStringLiteral("x^{"), 12, Equation::Style::Display, &at, kAuto) && !doc.isUndoAvailable(),
          "N a mistake changes nothing");
    check(Equations::replaceAt(&doc, at, QStringLiteral("x"), 12, Equation::Style::Display, &at, kAuto) && (Equations::numberAt(&doc, at) == kAuto)
              && Equations::latexOf(Images::formatAt(&doc, at)) == QLatin1String("x"),
          "N changed, still numbered", doc.toPlainText());
    doc.undo();
    check(doc.toPlainText() == before && !doc.isUndoAvailable(), "N one undo step");
    check(Equations::replaceAt(&doc, at, kLatex, 12, Equation::Style::Inline, &at, kAuto)
              && Images::isInText(Images::formatAt(&doc, at)) && doc.findBlock(at).text() == QStringLiteral("Paragraph 1 comes before an equation: \uFFFC"),
          "N into the text: no number", doc.findBlock(at).text());
    check(Equations::replaceAt(&doc, at, kLatex, 12, Equation::Style::Display, &at, kAuto) && (Equations::numberAt(&doc, at) == kAuto), "N and back, with one");

    // The user's own: kept, and not counted.
    doc.undo();
    using Equations::Number;
    check(Number::fromText(QStringLiteral(" (3a) ")) == Number{Number::Own, QStringLiteral("3a")} && Number::fromText(QStringLiteral(" ")) == kAuto
              && Number::fromText(QStringLiteral("a\t(b)")) == Number{Number::Own, QStringLiteral("a b")},
          "N what may be typed");
    for (const char *own : {"3a", "*", "7", "A.1"}) {
        const Number number{Number::Own, QString::fromLatin1(own)};
        at = positionOf(doc, 1);
        check(Equations::replaceAt(&doc, at, kLatex, 12, Equation::Style::Display, &at, number) && Equations::numberAt(&doc, at) == number,
              QStringLiteral("N own number %1").arg(QLatin1String(own)));
        Equations::renumber(&doc, 5, true);
        check(numbers(doc) == QStringLiteral("(5.1) (%1) (5.2)").arg(QLatin1String(own)), QStringLiteral("N %1 is kept, not counted").arg(QLatin1String(own)),
              numbers(doc));
    }
    check(Equations::replaceAt(&doc, at, kLatex, 12, Equation::Style::Display, &at, kAuto), "N automatic again");
    Equations::renumber(&doc, 0);
    check(numbers(doc) == QLatin1String("(1) (2) (3)"), "N and in order", numbers(doc));
    // Changed in the document itself.
    QTextCursor hand(doc.findBlock(at));
    hand.movePosition(QTextCursor::EndOfBlock);
    hand.movePosition(QTextCursor::PreviousCharacter);
    hand.insertText(QStringLiteral("b"));
    Equations::renumber(&doc, 0, true);
    at = positionOf(doc, 1);
    check(numbers(doc) == QLatin1String("(1) (2b) (2)") && Equations::numberAt(&doc, at) == Number{Number::Own, QStringLiteral("2b")},
          "N a letter typed after it makes it the user's", numbers(doc));

    // What only looks like it.
    QTextDocument other(QStringLiteral("\ta\t(1)\n(3)\n\t\t(2)"));
    check(numbers(other).isEmpty() && Equations::renumber(&other, 1) == 0, "N other text is left alone");
}

// Every numbered equation: centre of the picture, right end of the number.
void checkPlaces(QTextDocument *doc, const QString &what)
{
    int n = 0;
    qreal centre = 0;
    qreal margin = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (Images::equationNumber(b).isEmpty()) {
            continue;
        }
        ++n;
        doc->documentLayout()->blockBoundingRect(b);
        const QTextLine l = b.layout()->lineAt(0);
        check(b.layout()->lineCount() == 1, QStringLiteral("P %1: on one line").arg(what));
        centre = qMax(centre, qAbs((l.cursorToX(1) + l.cursorToX(2)) / 2.0 - l.width() / 2.0));
        margin = qMax(margin, l.width() - l.cursorToX(b.length() - 1));
        margin = qMax(margin, l.cursorToX(b.length() - 1) - l.width());
    }
    check(n > 0 && centre < 1.5 && margin < 3.0, QStringLiteral("P %1: centred, number at the margin").arg(what),
          QStringLiteral("%1 of them, off by %2 and %3 px").arg(n).arg(centre).arg(margin));
}

void testPlaces()
{
    QTextDocument doc;
    EquationPainter::install(&doc);
    doc.setPageSize(QSizeF(700, 1000));
    fill(&doc);
    doc.setModified(false);
    Images::placeEquationNumbers(&doc);
    checkPlaces(&doc, QStringLiteral("page"));
    check(!doc.isModified(), "P placing is not an edit");
    doc.setPageSize(QSizeF(500, 1000));
    Images::placeEquationNumbers(&doc);
    checkPlaces(&doc, QStringLiteral("narrower page"));
    doc.undo();
    const bool redo = doc.isRedoAvailable();
    doc.setPageSize(QSizeF(600, 1000));
    Images::placeEquationNumbers(&doc);
    check(redo && doc.isRedoAvailable(), "P what can be redone is kept");

    QTextDocument clean;
    clean.setPageSize(QSizeF(700, 1000));
    fill(&clean);
    clean.clearUndoRedoStacks();
    clean.setModified(false);
    clean.setPageSize(QSizeF(500, 1000));
    Images::placeEquationNumbers(&clean);
    check(!clean.isUndoAvailable() && !clean.isModified(), "P nor in a document just opened");

    // The number is on the equation's baseline.
    const QTextBlock b = clean.findBlock(positionOf(clean, 0));
    const QTextImageFormat f = Images::formatAt(&clean, b.position() + 1).toImageFormat();
    const QTextLine l = b.layout()->lineAt(0);
    check(f.doubleProperty(Images::DepthProperty) > 0 && !Images::isInText(f) && l.height() < f.height() * 1.4 + 2, "P the picture has its baseline",
          QStringLiteral("%1 %2").arg(l.height()).arg(f.height()));

    // Too wide, and in a table's cell.
    QTextDocument wide;
    wide.setPageSize(QSizeF(400, 1000));
    QTextCursor c(&wide);
    Equations::insertDisplay(c, QStringLiteral("a+").repeated(60) + QLatin1Char('a'), 12, kAuto);
    Images::placeEquationNumbers(&wide);
    const QTextLine w = wide.begin().layout()->lineAt(0);
    check(wide.begin().layout()->lineCount() == 1 && w.cursorToX(2) < w.cursorToX(3), "P a wide one leaves room for its number");
    QTextDocument table;
    table.setPageSize(QSizeF(700, 1000));
    QTextCursor k(&table);
    QTextTable *t = k.insertTable(1, 2);
    QTextCursor cell = t->cellAt(0, 1).firstCursorPosition();
    Equations::insertDisplay(cell, QStringLiteral("E = mc^2"), 12, kAuto);
    Images::placeEquationNumbers(&table);
    checkPlaces(&table, QStringLiteral("table cell"));

    // Printed on another page size.
    PrintLayout::Page page;
    page.sheetMm = QSizeF(148, 210);
    page.marginsMm = QMarginsF(15, 15, 15, 15);
    std::unique_ptr<QTextDocument> pages(PrintLayout::copyForPrint(clean));
    pages->setDefaultFont(clean.defaultFont());
    pages->setUndoRedoEnabled(false);
    PrintLayout::preparePages(pages.get(), page);
    checkPlaces(pages.get(), QStringLiteral("printed"));
}

void testFiles(const QString &dir)
{
    QTextDocument doc;
    doc.setPageSize(QSizeF(700, 1000));
    fill(&doc);
    int own = positionOf(doc, 1);
    Equations::replaceAt(&doc, own, QStringLiteral("E = mc^2"), 12, Equation::Style::Display, &own, {Equations::Number::Own, QStringLiteral("7")});
    Equations::renumber(&doc, 0);
    Images::placeEquationNumbers(&doc);
    QString err;
    const auto back = [&](const QString &path, const QString &how) {
        QTextDocument d;
        d.setPageSize(QSizeF(700, 1000));
        check(DocumentIo::load(&d, path, &err), QStringLiteral("F %1 opens").arg(how), err);
        Equations::renumber(&d, 0);
        check(numbers(d) == QLatin1String("(1) (7) (2)") && d.toPlainText() == doc.toPlainText(), QStringLiteral("F %1: numbered").arg(how), d.toPlainText());
        const QTextCharFormat f = Images::formatAt(&d, positionOf(d));
        check(Equations::latexOf(f) == kLatex && Equations::styleOf(f) == Equation::Style::Display && f.doubleProperty(Images::DepthProperty) > 0,
              QStringLiteral("F %1: still on its own line, with its baseline").arg(how));
        d.setModified(false);
        Images::placeEquationNumbers(&d);
        checkPlaces(&d, how);
        check(!d.isModified() && !d.isUndoAvailable(), QStringLiteral("F %1: opening is not an edit").arg(how));
    };
    const QString odt = dir + QStringLiteral("/n.odt");
    check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "F saves ODT", err);
    back(odt, QStringLiteral("ODT"));
    const QString rtf = dir + QStringLiteral("/n.rtf");
    check(DocumentIo::save(&doc, rtf, DocumentIo::Format::Rtf, &err), "F saves RTF", err);
    back(rtf, QStringLiteral("RTF"));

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
    if (!QFile::exists(dir + QStringLiteral("/lo/n.odt"))) {
        std::printf("SKIP  F LibreOffice did not convert: %s\n", lo.readAll().constData());
        return;
    }
    back(dir + QStringLiteral("/lo/n.odt"), QStringLiteral("LibreOffice"));
}

void testMarkdown(const QString &dir)
{
    QTextDocument doc;
    fill(&doc, 2);
    QTextCursor end(&doc);
    end.movePosition(QTextCursor::End);
    Equations::insertDisplay(end, QStringLiteral("z"), 12);
    const QString md = dir + QStringLiteral("/n.md");
    QString err;
    std::unique_ptr<QTextDocument> copy(Images::withPicturesAsMarkdownLinks(&doc, md, &err));
    DocumentIo::save(copy.get(), md, DocumentIo::Format::Markdown, &err);
    QFile f(md);
    const QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    check(text.contains(QStringLiteral("equation:\n\n$$%1 \\tag{1}$$\n\nParagraph").arg(kLatex)) && text.contains(QStringLiteral("$$E = mc^2 \\tag{2}$$\n"))
              && text.contains(QStringLiteral("$$z$$")) && !text.contains(QLatin1Char('\t')) && !text.contains(QLatin1String("(1)")),
          "M written as \\tag{}", text);
    for (const bool rendered : {false, true}) {
        QTextDocument back;
        if (rendered) {
            Equations::setMarkdown(&back, text, 12, 600);
        } else {
            back.setPlainText(text);
            Equations::adoptMarkdownText(&back, 12, 600);
        }
        check(numbers(back) == QLatin1String("(1) (2)") && Images::imageFormats(&back).size() == 3
                  && Equations::latexOf(Images::imageFormats(&back).constFirst()) == kLatex,
              rendered ? QStringLiteral("M read back, rendered") : QStringLiteral("M read back, as text"), back.toPlainText());
    }
    int own = positionOf(doc, 0);
    Equations::replaceAt(&doc, own, kLatex, 12, Equation::Style::Display, &own, {Equations::Number::Own, QStringLiteral("9")});
    copy.reset(Images::withPicturesAsMarkdownLinks(&doc, md, &err));
    const QString withOwn = copy->toPlainText();
    QTextDocument ownBack;
    ownBack.setPlainText(withOwn);
    Equations::adoptMarkdownText(&ownBack, 12, 600);
    check(withOwn.contains(QLatin1String("\\tag*{(9)}$$")) && numbers(ownBack) == QLatin1String("(9) (1)"), "M a number of one's own", withOwn);
    QTextDocument typed;
    typed.setPlainText(QStringLiteral("$$\nx\n\\tag{7}\n$$"));
    check(Equations::adoptMarkdownText(&typed, 12, 600) == 1 && numbers(typed) == QLatin1String("(1)"), "M a plain \\tag{} is counted anew", typed.toPlainText());
}

void shoot()
{
    const QString dir = qEnvironmentVariable("ZW_SHOT_DIR");
    if (dir.isEmpty()) {
        return;
    }
    QTextDocument doc;
    PrintLayout::Page page;
    page.sheetMm = QSizeF(210, 297);
    page.marginsMm = QMarginsF(25, 25, 25, 25);
    doc.setPageSize(QSizeF(PrintLayout::textWidth(page) + 2 * doc.documentMargin(), 1000));
    fill(&doc);
    int own = positionOf(doc, 2);
    Equations::replaceAt(&doc, own, kLatex, 12, Equation::Style::Display, &own, {Equations::Number::Own, QStringLiteral("A.1")});
    Equations::renumber(&doc, 2);
    Images::placeEquationNumbers(&doc);
    DocumentIo::save(&doc, dir + QStringLiteral("/numbered.odt"), DocumentIo::Format::Odt, nullptr);
    DocumentIo::save(&doc, dir + QStringLiteral("/numbered.rtf"), DocumentIo::Format::Rtf, nullptr);
    QPdfWriter pdf(dir + QStringLiteral("/numbered.pdf"));
    pdf.setResolution(300);
    pdf.setPageMargins(QMarginsF());
    pdf.setPageSize(QPageSize(QPageSize::A4));
    QPainter p(&pdf);
    PrintLayout::paintDocument(doc, &p, page, 300, 300, [&] { return pdf.newPage(); }, {}, 0);
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir dir;
    testNumbers();
    testPlaces();
    testFiles(dir.path());
    testMarkdown(dir.path());
    shoot();
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
