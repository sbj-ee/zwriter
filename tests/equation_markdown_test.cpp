// Equations to and from Markdown ($$…$$).
#include "DocumentIo.hpp"
#include "Equation.hpp"
#include "EquationMarkdown.hpp"
#include "EquationObjects.hpp"
#include "Images.hpp"
#include "PrintLayout.hpp"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextList>

#include <cstdio>
#include <memory>

namespace {

int g_failures = 0;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", qPrintable(what), detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    g_failures += ok ? 0 : 1;
}

QStringList equationsIn(const QTextDocument &doc)
{
    QStringList out;
    for (const QTextImageFormat &f : Images::imageFormats(&doc)) {
        out << Equations::latexOf(f);
    }
    return out;
}

const QString kCases = QStringLiteral("\\begin{cases}\na & b < 3\\\\\n-c_1 & \\text{5\u202f\u00b5F}\n\\end{cases}");

QString saveAsMarkdown(const QTextDocument &doc, const QString &path)
{
    QString note, err;
    std::unique_ptr<QTextDocument> copy(Images::withPicturesAsMarkdownLinks(&doc, path, &note));
    check(note.isEmpty() && DocumentIo::save(copy.get(), path, DocumentIo::Format::Markdown, &err), "W saves", note + err);
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

void testWrite(const QString &dir)
{
    QTextDocument doc;
    QTextCursor c(&doc);
    c.insertText(QStringLiteral("Before"));
    Equations::insertDisplay(c, QStringLiteral("\\frac{a}{b}"), 12);
    c.insertText(QStringLiteral("After"));
    Equations::insertDisplay(c, kCases, 12);
    const QString path = dir + QStringLiteral("/a.md");
    const QString text = saveAsMarkdown(doc, path);
    check(text.startsWith(QStringLiteral("Before\n\n$$\\frac{a}{b}$$\n\nAfter\n\n$$\n%1\n$$").arg(kCases)), "W display equations", text);
    check(!QFileInfo::exists(dir + QStringLiteral("/a.assets")), "W no picture files for equations");
    check(equationsIn(doc).size() == 2, "W the open document is unchanged");

    // Reopened as text and saved as ODT: equations again.
    QTextDocument plain;
    QString err;
    check(DocumentIo::load(&plain, path, &err) && plain.toPlainText() == text, "W reopens as typed", err);
    check(Equations::adoptMarkdownText(&plain, 14, 600) == 2 && equationsIn(plain) == QStringList({QStringLiteral("\\frac{a}{b}"), kCases}),
          "R both are equations again", equationsIn(plain).join(QLatin1Char('|')));
    const QString odt = dir + QStringLiteral("/a.odt");
    QTextDocument back;
    check(DocumentIo::save(&plain, odt, DocumentIo::Format::Odt, &err) && DocumentIo::load(&back, odt, &err)
              && equationsIn(back) == equationsIn(plain) && equationsIn(back).size() == 2,
          "R and stay so in an ODT", err);
    check(Images::imageFormats(&back).constFirst().doubleProperty(Equations::PointSizeProperty) == 14, "R at the text's size");
}

void testWriteMixed(const QString &dir)
{
    // In a line of text (moved there by hand), next to an ordinary picture.
    QTextDocument doc;
    QTextCursor c(&doc);
    c.insertText(QStringLiteral("where "));
    const auto inLine = [&](const QString &latex) {
        QTextDocument one;
        QTextCursor o(&one);
        Equations::insertDisplay(o, latex, 12);
        const QTextImageFormat f = Images::imageFormats(&one).constFirst();
        const QString name = Images::addImageData(&doc, one.resource(QTextDocument::ImageResource, QUrl(f.name())).toByteArray(), QStringLiteral("png"));
        QTextImageFormat g = f;
        g.setName(name);
        c.insertImage(g);
        c.insertText(QStringLiteral(" and "), QTextCharFormat());
    };
    inLine(QStringLiteral("v_D"));
    inLine(QStringLiteral("\\text{cost \\$5}"));
    QImage red(20, 10, QImage::Format_RGB32);
    red.fill(Qt::red);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    red.save(&buf, "PNG");
    Images::insertImage(c, png);
    const QString text = saveAsMarkdown(doc, dir + QStringLiteral("/m.md"));
    check(text.contains(QLatin1String("where $v_D$ and $\\text{cost \\$5}$ and ")), "W in a line of text: $…$", text);
    check(text.contains(QLatin1String("](m.assets/image-001.png)")) && QFileInfo::exists(dir + QStringLiteral("/m.assets/image-001.png"))
              && !QFileInfo::exists(dir + QStringLiteral("/m.assets/image-002.png")),
          "W other pictures as before", text);
}

void testFind()
{
    const struct {
        const char *name, *text;
        QStringList latex;
    } cases[] = {
        {"one line", "a\n$$x^2$$\nb", {"x^2"}},
        {"two", "$$x$$\n\n$$y$$", {"x", "y"}},
        {"several lines", "$$\nx\n+ y\n$$", {"x\n+ y"}},
        {"closed at a line's end", "$$x\n+ y$$", {"x\n+ y"}},
        {"spaces around", "  $$ x $$  ", {"x"}},
        {"escaped dollar inside", "$$\\text{\\$5}$$", {"\\text{\\$5}"}},
        {"prices", "It costs $5 to $10, or $$ for short.", {}},
        {"in a sentence", "so $$x$$ holds", {}},
        {"text after", "$$x$$ holds", {}},
        {"two on a line", "$$x$$ $$y$$", {}},
        {"never closed", "$$x\n\ny$$", {}},
        {"unclosed, then a good one", "$$x\n\n$$y$$", {"y"}},
        {"empty", "$$$$\n$$\n$$", {}},
        {"fenced code", "```\n$$x$$\n```\n$$y$$", {"y"}},
        {"tilde fence", "~~~ tex\n$$x$$\n~~~", {}},
        {"indented code", "    $$x$$\n\t$$x$$", {}},
        {"inline code", "`$$x$$`", {}},
        {"can't be drawn", "$$\\nosuchcommand{x}$$\n$$x^{$$", {}},
    };
    for (const auto &k : cases) {
        QStringList got;
        for (const auto &e : Equations::findInMarkdown(QString::fromUtf8(k.text).split(QLatin1Char('\n')))) {
            got << e.latex;
        }
        check(got == k.latex, QStringLiteral("F %1").arg(QLatin1String(k.name)), got.join(QLatin1Char('|')));
        // What isn't an equation is not touched.
        QTextDocument doc;
        doc.setPlainText(QString::fromUtf8(k.text));
        const bool changed = Equations::adoptMarkdownText(&doc, 12, 600) > 0;
        check(changed != k.latex.isEmpty() && (changed || doc.toPlainText() == QString::fromUtf8(k.text)),
              QStringLiteral("F %1: the text").arg(QLatin1String(k.name)), doc.toPlainText());
    }
}

void testRendered()
{
    const QString md = QStringLiteral("# Title\r\n\r\nSome *text* first\r\n$$\\frac{a_1}{b_1} \\\\ x_2$$\r\nmore\r\n\r\n- item\r\n\r\n  $$y$$\r\n\r\n"
                                      "- next\r\n\r\n<!--\r\n$$z$$\r\n-->\r\n\r\n```\r\n$$w$$\r\n```\r\n\r\n$$\\bad$$\r\n\r\nEnd zwriterEquation0z\r\n");
    QTextDocument doc;
    Equations::setMarkdown(&doc, md, 12, 600);
    const QString text = doc.toPlainText();
    check(equationsIn(doc).mid(0, 2) == QStringList({QStringLiteral("\\frac{a_1}{b_1} \\\\ x_2"), QStringLiteral("y")}), "M equations",
          equationsIn(doc).join(QLatin1Char('|')));
    check(text.contains(QLatin1String("Some text first")) && text.contains(QLatin1String("more")) && text.contains(QLatin1String("$$w$$"))
              && text.contains(QLatin1String("bad$$")),
          "M the rest as before", text);
    check(text.count(QLatin1String("zwriterEquation")) == 1 && text.contains(QLatin1String("End zwriterEquation0z")), "M no stand-ins left", text);
    const int at = int(text.indexOf(QChar(0xFFFC)));
    check(doc.findBlock(at).text().size() == 1 && doc.findBlock(at).blockFormat().alignment().testFlag(Qt::AlignHCenter), "M centred on its own line");
    QTextDocument narrow;
    Equations::setMarkdown(&narrow, QStringLiteral("$$%1a$$").arg(QStringLiteral("a+").repeated(80)), 12, 200);
    check(qAbs(Images::imageFormats(&narrow).value(0).width() - 200) < 0.01, "M fits the page");
    QTextDocument a, b;
    a.setMarkdown(QStringLiteral("# T\n\nIt costs $5 to $10."));
    Equations::setMarkdown(&b, QStringLiteral("# T\n\nIt costs $5 to $10."), 12, 600);
    check(a.toHtml() == b.toHtml(), "M without equations nothing changes");
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    testWrite(dir.path());
    testWriteMixed(dir.path());
    testFind();
    testRendered();
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
