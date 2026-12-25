// Insert > Equation…: the editor window and what it puts in a document.
#include "Equation.hpp"
#include "EquationDialog.hpp"
#include "EquationObjects.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
#include <QDir>
#include <QImage>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QTabWidget>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>

#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", qPrintable(what), detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    g_failures += ok ? 0 : 1;
}

ThemeColors paper() { return Theme::colors(QStringLiteral("paper")); }

// T: everything the window offers is LaTeX the renderer accepts.
void testPalette()
{
    int n = 0;
    for (const EquationPalette::Group &g : EquationPalette::groups()) {
        for (const EquationPalette::Item &i : g.items) {
            const Equation eq = Equation::parse(i.latex, 12);
            check(eq.isValid(), QStringLiteral("T button %1").arg(i.latex.simplified()), eq.error());
            ++n;
        }
    }
    check(n > 100, QStringLiteral("T %1 buttons").arg(n));
    for (const QString &c : EquationPalette::commands()) {
        const Equation eq = Equation::parse(QLatin1String("x") + EquationPalette::templateFor(c) + QLatin1String("x"), 12);
        check(eq.isValid(), QStringLiteral("T command %1").arg(c), eq.error());
    }
}

// B: buttons, slots and Tab.
void testTemplates()
{
    EquationDialog dlg(paper());
    dlg.show();
    EquationEdit *e = dlg.edit();
    const auto click = [&](const char *latex) {
        QToolButton *b = dlg.buttonFor(QString::fromUtf8(latex));
        check(b != nullptr, QStringLiteral("B has a button for %1").arg(QString::fromUtf8(latex)));
        if (b) {
            b->click();
        }
    };
    click("\\frac{□}{□}");
    check(e->textCursor().selectedText() == QStringLiteral("□") && e->textCursor().selectionStart() == 6, "B first slot selected");
    check(!dlg.insertButton()->isEnabled() && dlg.message().contains(QStringLiteral("□")), "B can't insert with a slot left", dlg.message());
    QTest::keyClicks(e, QStringLiteral("a"));
    QTest::keyClick(e, Qt::Key_Tab);
    click("\\sqrt{□}");
    QTest::keyClicks(e, QStringLiteral("b"));
    check(e->toPlainText() == QStringLiteral("\\frac{a}{\\sqrt{b}}"), "B a button fills the selected slot", e->toPlainText());
    check(dlg.insertButton()->isEnabled() && dlg.message().isEmpty(), "B complete: can insert", dlg.message());

    // Selected text goes into the template, and one undo takes it out again.
    e->setPlainText(QStringLiteral("a + b"));
    e->selectAll();
    click("\\sqrt{□}");
    check(e->toPlainText() == QStringLiteral("\\sqrt{a + b}"), "B wraps the selection", e->toPlainText());
    e->undo();
    check(e->toPlainText() == QStringLiteral("a + b"), "B one undo step", e->toPlainText());
    e->selectAll();
    click("\\alpha");
    check(e->toPlainText() == QStringLiteral("a + b\\alpha "), "B a symbol does not delete the selection", e->toPlainText());

    e->setPlainText(QStringLiteral("□ + □ + □"));
    e->moveCursor(QTextCursor::Start);
    QList<int> at;
    for (int i = 0; i < 4; ++i) {
        QTest::keyClick(e, Qt::Key_Tab);
        at << e->textCursor().selectionStart();
    }
    QTest::keyClick(e, Qt::Key_Backtab);
    at << e->textCursor().selectionStart();
    check(at == QList<int>({0, 4, 8, 0, 8}), "B Tab and Shift+Tab go round the slots");
}

// K: typing.
void testTyping()
{
    EquationDialog dlg(paper());
    dlg.show();
    EquationEdit *e = dlg.edit();
    const auto fresh = [&] { e->clear(); };
    const auto popup = [&] { return e->completer()->popup()->isVisible(); };

    QTest::keyClicks(e, QStringLiteral("x^{2}"));
    check(e->toPlainText() == QStringLiteral("x^{2}"), "K typing over the added }", e->toPlainText());
    fresh();
    QTest::keyClicks(e, QStringLiteral("{"));
    QTest::keyClick(e, Qt::Key_Backspace);
    check(e->toPlainText().isEmpty(), "K Backspace takes both braces", e->toPlainText());
    QTest::keyClicks(e, QStringLiteral("\\{1, 2\\} [0, 1) \\\\ab"));
    check(e->toPlainText() == QStringLiteral("\\{1, 2\\} [0, 1) \\\\ab"), "K escaped and unpaired brackets stay as typed", e->toPlainText());
    check(!popup(), "K \\\\ab is a line break, not a command");

    fresh();
    QTest::keyClicks(e, QStringLiteral("\\fra"));
    check(popup(), "K \\fra offers commands");
    QTest::keyClick(e->completer()->popup(), Qt::Key_Return);
    check(e->toPlainText() == QStringLiteral("\\frac{□}{□}") && e->textCursor().selectionStart() == 6, "K Enter completes \\frac", e->toPlainText());
    fresh();
    QTest::keyClicks(e, QStringLiteral("\\begin{bm"));
    check(popup(), "K \\begin{bm offers environments");
    QTest::keyClick(e->completer()->popup(), Qt::Key_Return);
    check(e->toPlainText() == EquationPalette::templateFor(QStringLiteral("begin{bmatrix}")), "K completes a matrix, no brace left over", e->toPlainText());
    fresh();
    QTest::keyClicks(e, QStringLiteral("\\alpha+\\beta"));
    check(e->toPlainText() == QStringLiteral("\\alpha+\\beta") && !popup(), "K typed in full: nothing in the way", e->toPlainText());

    // Every keystroke of a real equation: exactly what was typed, no crash.
    fresh();
    const QString typed = QStringLiteral("i_D = I_0\\left(e^{\\frac{v_D}{\\eta V_T}} - 1\\right)");
    QTest::keyClicks(e, typed);
    check(e->toPlainText() == typed, "K the diode equation comes out as typed", e->toPlainText());
    check(dlg.insertButton()->isEnabled(), "K and can be inserted", dlg.message());
}

// M: messages, normalizing, closing.
void testStates()
{
    EquationDialog dlg(paper());
    dlg.show();
    check(!dlg.insertButton()->isEnabled() && !dlg.message().isEmpty(), "M empty: a hint, no Insert");
    dlg.edit()->setPlainText(QStringLiteral("\\frac{a}{b"));
    check(!dlg.insertButton()->isEnabled() && !dlg.message().isEmpty(), "M a mistake is explained", dlg.message());
    dlg.edit()->setPlainText(QStringLiteral("a + \\nosuch"));
    check(dlg.message() == QStringLiteral("Unknown command: \\nosuch"), "M names an unknown command", dlg.message());
    dlg.edit()->setPlainText(QStringLiteral("$$\n\nE = mc^2\n\n$$"));
    check(dlg.latex() == QStringLiteral("E = mc^2") && dlg.insertButton()->isEnabled(), "M pasted $$…$$ is unwrapped", dlg.latex());
    using Equations::normalized;
    check(normalized(QStringLiteral("\\[a\\]")) == QLatin1String("a") && normalized(QStringLiteral("\\(a\\)")) == QLatin1String("a")
              && normalized(QStringLiteral(" $a$ ")) == QLatin1String("a") && normalized(QStringLiteral("$")) == QLatin1String("$"),
          "M other delimiters");
    check(normalized(QStringLiteral("$a$ and $b$")) == QLatin1String("$a$ and $b$"), "M two formulas are left alone");

    // Closing asks first, but only when something would be lost.
    int asked = 0;
    const auto answer = [&](QMessageBox::StandardButton which) {
        QTimer::singleShot(0, &dlg, [&asked, which] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++asked;
                box->button(which)->click();
            }
        });
    };
    answer(QMessageBox::Cancel);
    dlg.reject();
    check(asked == 1 && dlg.isVisible(), "M Cancel keeps the window open");
    answer(QMessageBox::Discard);
    dlg.reject();
    check(asked == 2 && !dlg.isVisible(), "M Discard closes it");
    EquationDialog same(paper());
    same.setLatex(QStringLiteral("a"));
    same.show();
    same.reject();
    check(!same.isVisible(), "M nothing changed: closes without asking");
}

// D: the document.
void testInsert()
{
    const QString latex = QStringLiteral("\\frac{a}{b}");
    const auto images = [](const QTextDocument &d) { return Images::imageFormats(&d); };
    {
        QTextDocument doc(QStringLiteral("Hello world"));
        QTextCursor c(&doc);
        c.setPosition(6);
        check(Equations::insertDisplay(c, latex, 12), "D inserts");
        check(doc.toPlainText() == QStringLiteral("Hello \n\uFFFC\nworld"), "D on a line of its own", doc.toPlainText());
        check(c.block().text() == QLatin1String("world") && c.atBlockStart(), "D caret after it");
        const QTextBlock line = doc.findBlockByNumber(1);
        check(line.blockFormat().alignment() == Qt::AlignHCenter && c.blockFormat().alignment() != Qt::AlignHCenter, "D centred, the text after it is not");
        const QTextImageFormat f = images(doc).value(0);
        const QSizeF want = Equation::parse(latex, 12).size() * PrintLayout::layoutDpi() / 72.0;
        check(qAbs(f.width() - want.width()) < 0.01 && qAbs(f.height() - want.height()) < 0.01, "D its true size, whatever the picture's resolution");
        const QImage img = QImage::fromData(doc.resource(QTextDocument::ImageResource, QUrl(f.name())).toByteArray());
        check(img.width() > 600 / PrintLayout::layoutDpi() * f.width() * 0.95 && qAlpha(img.pixel(0, 0)) == 0, "D picture: 600 dpi, transparent");
        doc.undo();
        check(doc.toPlainText() == QLatin1String("Hello world"), "D one undo step", doc.toPlainText());
    }
    {
        QTextDocument doc;
        QTextCursor c(&doc);
        check(!Equations::insertDisplay(c, QStringLiteral("\\frac{a"), 12) && doc.isEmpty() && !doc.isUndoAvailable(), "D a mistake changes nothing");
        Equations::insertDisplay(c, latex, 12);
        check(doc.blockCount() == 2, "D uses an empty paragraph");
        doc.setPlainText(QStringLiteral("keep this"));
        c = QTextCursor(&doc);
        c.setPosition(5, QTextCursor::KeepAnchor);
        Equations::insertDisplay(c, latex, 12);
        check(doc.toPlainText().startsWith(QLatin1String("keep ")), "D selected text is kept", doc.toPlainText());
        const int at = int(doc.toPlainText().indexOf(QChar(0xFFFC)));
        for (const Images::Wrap wrap : {Images::Wrap::Inline, Images::Wrap::Left}) {
            QTextCursor sel = Images::imageAt(&doc, at);
            Images::applyImage(sel, sel.charFormat().toImageFormat().name(), 200, 100, wrap);
            check(Equations::latexOf(Images::formatAt(&doc, at)) == latex, "D resizing or wrapping keeps the LaTeX");
        }
    }
    {
        QTextDocument doc;
        doc.setTextWidth(300);
        QTextCursor c(&doc);
        Equations::insertDisplay(c, QStringLiteral("a+").repeated(60) + QLatin1Char('a'), 12);
        check(images(doc).value(0).width() <= Images::columnWidth(&doc) + 0.01, "D fits the column");
    }
    const auto markdown = [&](const QString &text, int at) {
        QTextDocument doc(text);
        QTextCursor c(&doc);
        c.setPosition(at);
        Equations::insertMarkdown(c, latex, Equation::Style::Display);
        return doc.toPlainText();
    };
    check(markdown(QString(), 0) == QStringLiteral("$$\\frac{a}{b}$$"), "D Markdown: $$…$$");
    check(markdown(QStringLiteral("ab"), 1) == QStringLiteral("a\n\n$$\\frac{a}{b}$$\n\nb"), "D Markdown: its own paragraph");

    // On screen: the theme's colour, and ordinary pictures untouched.
    QTextDocument doc;
    QTextCursor c(&doc);
    Equations::insertDisplay(c, latex, 24);
    QImage red(20, 20, QImage::Format_RGB32);
    red.fill(Qt::red);
    doc.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("red")), red);
    c.insertImage(QStringLiteral("red"));
    EquationPainter::install(&doc)->setColor(Qt::green);
    QImage out(400, 300, QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter p(&out);
    doc.drawContents(&p);
    p.end();
    int green = 0;
    int reds = 0;
    int black = 0;
    for (int y = 0; y < out.height(); ++y) {
        for (int x = 0; x < out.width(); ++x) {
            const QRgb v = out.pixel(x, y) & 0xffffff;
            green += qGreen(v) > 200 && qRed(v) < 128 && qBlue(v) < 128; // thin strokes are blended
            reds += v == 0xff0000;
            black += v == 0;
        }
    }
    check(green > 50 && black == 0, "D drawn in the theme's colour", QStringLiteral("%1 %2").arg(green).arg(black));
    check(reds >= 400, "D other pictures still draw", QString::number(reds));
}

void shoot()
{
    const QString dir = qEnvironmentVariable("ZW_SHOT_DIR");
    if (dir.isEmpty()) {
        return;
    }
    QDir().mkpath(dir);
    for (const char *theme : {"paper", "dark"}) {
        const ThemeColors c = Theme::colors(QString::fromLatin1(theme));
        qApp->setStyleSheet(Theme::styleSheet(c, false, 12));
        EquationDialog dlg(c);
        dlg.show();
        auto *tabs = dlg.findChild<QTabWidget *>();
        const QStringList sources{QStringLiteral("x = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}"), QStringLiteral("\\int_{□}^{□} □ \\, d□"),
                                  QStringLiteral("\\begin{bmatrix}\n1 & 0 \\\\\n0 & 1\n\\end{bmatrix} \\nosuch"), QStringLiteral("\\vec{F} = q\\vec{E}"),
                                  QStringLiteral("\\alpha + {"), QStringLiteral("a \\neq b"), QStringLiteral("\\sin")};
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            dlg.setLatex(sources.value(i));
            QApplication::processEvents();
            dlg.grab().save(QStringLiteral("%1/dialog-%2-%3.png").arg(dir, QString::fromLatin1(theme)).arg(i));
        }
        dlg.setLatex(QString());
    }
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    testPalette();
    testTemplates();
    testTyping();
    testStates();
    testInsert();
    shoot();
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
