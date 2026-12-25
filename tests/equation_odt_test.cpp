// Equations through files: the LaTeX and the size survive ODT, RTF and LibreOffice.
#include "DocumentIo.hpp"
#include "Equation.hpp"
#include "EquationObjects.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"
#include "ZipPackage.hpp"

#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QUrl>

#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", qPrintable(what), detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    g_failures += ok ? 0 : 1;
}

QByteArray redPng()
{
    QImage img(30, 20, QImage::Format_RGB32);
    img.fill(Qt::red);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return png;
}

QTextImageFormat pictureAt(const QTextDocument &doc, int i) { return Images::imageFormats(&doc).value(i); }

int positionOf(const QTextDocument &doc, int i)
{
    qsizetype at = -1;
    for (; i >= 0; --i) {
        at = doc.toPlainText().indexOf(QChar(0xFFFC), at + 1);
    }
    return int(at);
}

bool sameSize(const QTextImageFormat &a, const QTextImageFormat &b, qreal within = 0.02)
{
    return qAbs(a.width() - b.width()) <= within && qAbs(a.height() - b.height()) <= within;
}

QString sizes(const QTextImageFormat &a, const QTextImageFormat &b)
{
    return QStringLiteral("%1x%2 / %3x%4").arg(a.width()).arg(a.height()).arg(b.width()).arg(b.height());
}

const QString kTricky = QStringLiteral("\\begin{cases}\na & b < 3\\\\ % 100%25\nc > 1 & \\text{\"5\u202f\u00b5F\" \u03a9}\n\\end{cases}");
const QString kPlain = QStringLiteral("\\frac{a}{b}");

// Three equations (tricky text, resized, floating) and a picture that isn't one.
void fill(QTextDocument *doc)
{
    QTextCursor c(doc);
    c.insertText(QStringLiteral("Start"));
    check(Equations::insertDisplay(c, kTricky, 12) && Equations::insertDisplay(c, kPlain, 14.5)
              && Equations::insertDisplay(c, kPlain, 12),
          "S set up");
    Images::insertImage(c, redPng());
    QTextCursor big = Images::imageAt(doc, positionOf(*doc, 1));
    const QTextImageFormat f = big.charFormat().toImageFormat();
    Images::applyImage(big, f.name(), f.width() * 3, f.height() * 3, Images::Wrap::Inline);
    QTextCursor side = Images::imageAt(doc, positionOf(*doc, 2));
    const QTextImageFormat g = side.charFormat().toImageFormat();
    Images::applyImage(side, g.name(), g.width(), g.height(), Images::Wrap::Right);
}

void compare(const QString &how, const QTextDocument &doc, const QTextDocument &back, bool wrap = true)
{
    check(Images::imageFormats(&back).size() == 4, how + QStringLiteral(": every picture"));
    const QString latex[] = {kTricky, kPlain, kPlain, QString()};
    const qreal pt[] = {12, 14.5, 12, 0};
    for (int i = 0; i < 4; ++i) {
        const QTextImageFormat a = pictureAt(doc, i);
        const QTextImageFormat b = pictureAt(back, i);
        check(Equations::latexOf(b) == latex[i] && b.doubleProperty(Equations::PointSizeProperty) == pt[i],
              QStringLiteral("%1: LaTeX and size of %2").arg(how).arg(i), Equations::latexOf(b));
        if (i < 3) { // whole px is all a file keeps of a resized one
            check(sameSize(a, b, i == 0 ? 0.02 : 1.5), QStringLiteral("%1: drawn size of %2").arg(how).arg(i), sizes(a, b));
        }
    }
    if (wrap) {
        check(Images::wrapAt(&back, positionOf(back, 2)) == Images::Wrap::Right, how + QStringLiteral(": wrap"));
    }
}

void testFiles(const QString &dir)
{
    QTextDocument doc;
    doc.setPageSize(QSizeF(700, 1000));
    fill(&doc);
    QString err;
    const QString odt = dir + QStringLiteral("/a.odt");
    check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "O saves", err);
    QTextDocument back;
    back.setPageSize(QSizeF(700, 1000));
    check(DocumentIo::load(&back, odt, &err), "O loads", err);
    compare(QStringLiteral("O ODT"), doc, back);
    check(!back.isModified() && !back.isUndoAvailable(), "O loading is not an edit");
    // Sizes must not creep over many saves.
    for (int i = 0; i < 4; ++i) {
        DocumentIo::save(&back, odt, DocumentIo::Format::Odt, &err);
        DocumentIo::load(&back, odt, &err);
    }
    compare(QStringLiteral("O ODT five times"), doc, back);

    ZipPackage::Package pkg;
    check(pkg.read(odt, &err), "O package", err);
    const QString xml = QString::fromUtf8(pkg.member(QStringLiteral("content.xml")));
    check(xml.count(QLatin1String("<svg:desc>")) == 3 && xml.contains(QStringLiteral("<svg:title>Equation</svg:title>"))
              && xml.contains(QStringLiteral("b &lt; 3")),
          "O alt text");
    const auto m = QRegularExpression(QStringLiteral("svg:width=\"([0-9.]+)pt\"")).match(xml);
    check(qAbs(m.captured(1).toDouble() - Equation::parse(kTricky, 12).size().width()) < 0.01,
          "O true size in the file, whatever this screen's dpi", m.captured(1));

    const QString rtf = dir + QStringLiteral("/a.rtf");
    check(DocumentIo::save(&doc, rtf, DocumentIo::Format::Rtf, &err), "R saves", err);
    QTextDocument fromRtf;
    fromRtf.setPageSize(QSizeF(700, 1000));
    check(DocumentIo::load(&fromRtf, rtf, &err), "R loads", err);
    compare(QStringLiteral("R RTF"), doc, fromRtf, false);
}

QByteArray withFields(const QString &latex, const QString &layout)
{
    QImage img = QImage::fromData(redPng());
    img.setText(QStringLiteral("zwriter-latex"), QString::fromLatin1(QUrl::toPercentEncoding(latex)));
    img.setText(QStringLiteral("zwriter-equation"), layout);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return png;
}

// A file from somewhere else can claim anything.
void testHostile(const QString &dir)
{
    const struct {
        QString latex, layout;
        bool equation;
    } cases[] = {{kPlain, QStringLiteral("12 20 30"), true},
                 {kPlain, QString(), false},
                 {kPlain, QStringLiteral("nan nan nan"), false},
                 {kPlain, QStringLiteral("12 1e300 1"), false},
                 {kPlain, QStringLiteral("-12 0 0"), false},
                 {QString(), QStringLiteral("12 20 30"), false},
                 {QStringLiteral("\\frac{a"), QStringLiteral("12 20 30"), true}, // drawn from the PNG
                 {QStringLiteral("{").repeated(50000), QStringLiteral("12 20 30"), true}};
    QTextDocument doc;
    QTextCursor c(&doc);
    for (const auto &k : cases) {
        Images::insertImage(c, withFields(k.latex, k.layout));
    }
    const QString path = dir + QStringLiteral("/h.odt");
    QString err;
    check(DocumentIo::save(&doc, path, DocumentIo::Format::Odt, &err), "H saves", err);
    QTextDocument back;
    check(DocumentIo::load(&back, path, &err), "H loads", err);
    int i = 0;
    for (const auto &k : cases) {
        const QTextImageFormat f = pictureAt(back, i);
        check(Equations::latexOf(f).isEmpty() != k.equation && f.width() > 0 && f.width() < 100,
              QStringLiteral("H case %1").arg(i), QString::number(f.width()));
        ++i;
    }
    EquationPainter::install(&back);
    QImage out(400, 400, QImage::Format_RGB32);
    out.fill(Qt::white);
    QPainter p(&out);
    back.drawContents(&p);
    check(true, "H draws");
}

void testReplace()
{
    QTextDocument doc;
    doc.setPageSize(QSizeF(700, 1000));
    fill(&doc);
    const QString text = doc.toPlainText();
    const QTextImageFormat resized = pictureAt(doc, 1);
    doc.clearUndoRedoStacks();
    const QString latex = QStringLiteral("x^2");
    const QSizeF natural = Equation::parse(latex, 14.5).size() * PrintLayout::layoutDpi() / 72.0;

    check(!Equations::replaceAt(&doc, positionOf(doc, 1), QStringLiteral("x^{"), 12, Equation::Style::Display) && !doc.isUndoAvailable(), "E a mistake changes nothing");
    check(!Equations::replaceAt(&doc, positionOf(doc, 3), latex, 12, Equation::Style::Display) && !Equations::replaceAt(&doc, 0, latex, 12, Equation::Style::Display), "E only equations");
    check(Equations::replaceAt(&doc, positionOf(doc, 1), latex, 14.5, Equation::Style::Display), "E replaces");
    const QTextImageFormat f = pictureAt(doc, 1);
    check(Equations::latexOf(f) == latex && doc.toPlainText() == text, "E in place");
    check(qAbs(f.width() / natural.width() - 3.0) < 0.1 && qAbs(f.height() / natural.height() - 3.0) < 0.1, "E keeps its scale",
          QStringLiteral("%1 %2").arg(f.width() / natural.width()).arg(f.height() / natural.height()));
    doc.undo();
    check(pictureAt(doc, 1).name() == resized.name() && sameSize(pictureAt(doc, 1), resized) && !doc.isUndoAvailable(), "E one undo step");
    check(Equations::replaceAt(&doc, positionOf(doc, 2), latex, 14.5, Equation::Style::Display) && Images::wrapAt(&doc, positionOf(doc, 2)) == Images::Wrap::Right
              && sameSize(pictureAt(doc, 2), [&] { QTextImageFormat n; n.setWidth(natural.width()); n.setHeight(natural.height()); return n; }()),
          "E keeps its wrap, at the natural size");

    // Shrunk to the column, then made short: back to its natural size.
    QTextDocument narrow;
    narrow.setPageSize(QSizeF(200, 1000));
    QTextCursor c(&narrow);
    Equations::insertDisplay(c, QStringLiteral("a+").repeated(50) + QLatin1Char('a'), 14.5);
    Equations::replaceAt(&narrow, 0, latex, 14.5, Equation::Style::Display);
    check(qAbs(pictureAt(narrow, 0).width() - natural.width()) < 0.02, "E not shrunk any more", QString::number(pictureAt(narrow, 0).width()));
}

// Opened and saved by LibreOffice, the equations are still equations.
void testLibreOffice(const QString &dir)
{
    const QString soffice = QStandardPaths::findExecutable(QStringLiteral("soffice"));
    if (soffice.isEmpty()) {
        std::printf("SKIP  L LibreOffice not installed\n");
        return;
    }
    QTextDocument doc;
    doc.setPageSize(QSizeF(700, 1000));
    fill(&doc);
    QString err;
    const QString odt = dir + QStringLiteral("/lo.odt");
    check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "L saves", err);
    QProcess lo;
    lo.setProcessChannelMode(QProcess::MergedChannels);
    lo.start(soffice, {QStringLiteral("--headless"), QStringLiteral("-env:UserInstallation=file://") + dir + QStringLiteral("/lo-profile"),
                       QStringLiteral("--convert-to"), QStringLiteral("odt"), QStringLiteral("--outdir"), dir + QStringLiteral("/lo"), odt});
    lo.waitForFinished(60000);
    QTextDocument back;
    back.setPageSize(QSizeF(700, 1000));
    if (!QFile::exists(dir + QStringLiteral("/lo/lo.odt"))) {
        std::printf("SKIP  L LibreOffice did not convert: %s\n", lo.readAll().constData());
        return;
    }
    check(DocumentIo::load(&back, dir + QStringLiteral("/lo/lo.odt"), &err), "L loads LibreOffice's copy", err);
    compare(QStringLiteral("L LibreOffice"), doc, back, false);
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    testFiles(dir.path());
    testHostile(dir.path());
    testReplace();
    testLibreOffice(dir.path());
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
