// Whole-book export (1.10.0).
//   B the joined book: order, title page, ToC with page numbers and dot
//     leaders, figure labels per chapter, options off, skipped chapters
//   P PDF via QPrinter (the path Print Book uses), continuous pages
//   E EPUB 3.3: mimetype first and stored, files, nav, paragraph CSS,
//     well-formed XHTML (EPUBCheck runs on it in CI: ZW_EPUB_OUT)

#include "BookExport.hpp"
#include "PrintLayout.hpp"
#include <QScopedPointer>
#include <QXmlStreamReader>
#include "BookManifest.hpp"
#include "Captions.hpp"
#include "DocumentIo.hpp"
#include "Equation.hpp"
#include "EquationObjects.hpp"
#include "ParagraphStyles.hpp"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPageLayout>
#include <QPageSize>
#include <QPrinter>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <QXmlStreamReader>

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
void write(const QString &path, const QByteArray &b)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        qFatal("cannot open %s", qPrintable(f.fileName()));
    }
    f.write(b);
}
QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("cannot open %s", qPrintable(f.fileName()));
    }
    return f.readAll();
}
QString member(const QString &zip, const QString &name)
{
    QProcess p;
    p.start(QStringLiteral("unzip"), {QStringLiteral("-p"), zip, name});
    p.waitForFinished(15000);
    return QString::fromUtf8(p.readAllStandardOutput());
}
QStringList members(const QString &zip)
{
    QProcess p;
    p.start(QStringLiteral("unzip"), {QStringLiteral("-Z1"), zip});
    p.waitForFinished(15000);
    return QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}
int pdfPages(const QString &path)
{
    static const QRegularExpression re(QStringLiteral("/Type\\s*/Page[^s]"));
    const QString s = QString::fromLatin1(readAll(path));
    return int(s.count(re));
}
QPageLayout a5()
{
    return QPageLayout(QPageSize(QPageSize::A5), QPageLayout::Portrait, QMarginsF(15, 15, 15, 20),
                       QPageLayout::Millimeter);
}
PrintLayout::Page pageOf(const QPageLayout &l)
{
    PrintLayout::Page p;
    p.sheetMm = PrintLayout::sheetSizeMm(l);
    p.marginsMm = l.margins(QPageLayout::Millimeter);
    return p;
}
QStringList tocOf(const BookExport::Result &r)
{
    QStringList l;
    for (const auto &t : r.toc) {
        l << QStringLiteral("%1:%2@%3").arg(t.level).arg(t.text).arg(t.page);
    }
    return l;
}
QTextBlock findText(const QTextDocument &d, const QString &prefix)
{
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        if (b.text().startsWith(prefix)) {
            return b;
        }
    }
    return QTextBlock();
}
const QString kLift = QStringLiteral("L = \\frac{1}{2} \\rho v^2 S C_L \\quad\n\\text{\"if\" } \\alpha < \\alpha_s");
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString dir = tmp.path() + QStringLiteral("/The Harbor");

    QByteArray harbor = "# Harbor\n\nThe tide came in.\n\n";
    for (int i = 0; i < 40; ++i) {
        harbor += "Gulls wheeled over the breakwater while the boats came home one by one, low in the water.\n\n";
    }
    harbor += "## At night\n\nLights on the water.\n";
    harbor = "# Harbor\n\n## Morning\n\nThe tide came in.\n\n" + harbor.mid(QByteArray("# Harbor\n\nThe tide came in.\n\n").size());
    write(dir + QStringLiteral("/01 Harbor.md"), harbor);

    {
        QTextDocument d;
        QTextCursor c(&d);
        c.insertText(QStringLiteral("Birds on the shore."));
        QTextBlockFormat indented;
        indented.setLeftMargin(48);
        indented.setTextIndent(30);
        c.insertBlock(indented);
        c.insertText(QStringLiteral("An indented paragraph."));
        c.insertBlock(QTextBlockFormat());
        QImage img(40, 30, QImage::Format_RGB32);
        img.fill(Qt::red);
        d.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("pic.png")), img);
        QTextImageFormat imf;
        imf.setName(QStringLiteral("pic.png"));
        imf.setWidth(40);
        imf.setHeight(30);
        c.insertImage(imf);
        c.insertBlock(QTextBlockFormat());
        c.insertText(QStringLiteral("Swans"));
        ParagraphStyles::apply(c, QStringLiteral("Caption"));
        Captions::renumber(&d, 7); // a stale number; the export renumbers
        // Code (1.27.0): inline code in a paragraph, then a Code Block with a
        // tab and runs of spaces (EPUBCheck sees both in CI).
        c.movePosition(QTextCursor::End);
        c.insertBlock(QTextBlockFormat(), QTextCharFormat());
        c.insertText(QStringLiteral("Build with "));
        c.insertText(QStringLiteral("make  -j4"), ParagraphStyles::codeSpanFormat(true));
        c.insertText(QStringLiteral(" & <wait>."), QTextCharFormat());
        c.insertBlock(QTextBlockFormat(), QTextCharFormat());
        c.insertText(QStringLiteral("int main() {"));
        ParagraphStyles::apply(c, ParagraphStyles::codeBlockName());
        c.insertBlock();
        c.insertText(QStringLiteral("\treturn  a < b && c;"));
        c.insertBlock();
        c.insertText(QStringLiteral("}"));
        c.insertBlock(QTextBlockFormat(), QTextCharFormat());
        c.insertText(QStringLiteral("The lift of a wing:"));
        check(Equations::insertDisplay(c, kLift, 12), "setup: equation");
        c.insertText(QStringLiteral("where"));
        check(Equations::insertDisplay(c, QStringLiteral("q = \\frac{1}{2}\\rho v^2"), 12, {Equations::Number::Automatic}), "setup: numbered");
        c.insertText(QStringLiteral("and the density is "));
        check(Equations::insertInText(c, QStringLiteral("\\rho_0"), 12), "setup: equation in the text");
        QString err;
        const bool saved = DocumentIo::save(&d, dir + QStringLiteral("/02 Birds.odt"), DocumentIo::Format::Odt, &err);
        check(saved, "setup: ODT chapter saved", err);
    }
    write(dir + QStringLiteral("/03 Gone.md"), "# Gone\n");

    BookManifest book = BookManifest::fromFolder(dir);
    book.setTitle(QStringLiteral("The Harbor"));
    check(book.count() == 3, "setup: three chapters");
    BookChapter birds = book.at(1);
    birds.title = QStringLiteral("Birds"); // chapter 1 takes its title from its first heading
    book.setChapter(1, birds);
    QFile::remove(dir + QStringLiteral("/03 Gone.md"));

    const QFont font(QStringLiteral("Sans Serif"), 12);
    const QPageLayout layout = a5();

    // ------------------------------------------------------------ B
    BookExport::Options opt;
    BookExport::Result r = BookExport::build(book, opt, pageOf(layout), font);
    check(r.chapters == 2, "B two chapters joined", QString::number(r.chapters));
    check(r.skipped == QStringList{QStringLiteral("03 Gone.md")}, "B the missing chapter is skipped",
          r.skipped.join(QLatin1Char(',')));
    const QStringList toc = tocOf(r);
    // "Morning" comes right after the chapter's own title heading (which is
    // dropped): it must stay a heading.
    check(toc.size() == 4 && toc.value(0) == QLatin1String("1:1. Harbor@3") && toc.value(1) == QLatin1String("2:Morning@3")
              && toc.value(2).startsWith(QLatin1String("2:At night@")) && toc.value(3).startsWith(QLatin1String("1:2. Birds@")),
          "B ToC: chapters and headings with page numbers (title page 1, contents 2)", toc.join(QStringLiteral(" | ")));
    const int nightPage = r.toc.value(2).page;
    const int birdsPage = r.toc.value(3).page;
    check(nightPage > 3 && birdsPage == nightPage + 1, "B the long chapter runs over pages; Birds starts on a new one",
          QStringLiteral("%1 %2").arg(nightPage).arg(birdsPage));
    check(r.doc->pageCount() == birdsPage, "B page count", QString::number(r.doc->pageCount()));
    const QTextBlock tocLine = findText(*r.doc, QStringLiteral("1. Harbor"));
    check(tocLine.isValid() && tocLine.text().contains(QLatin1String(". . . .")) && tocLine.text().endsWith(QLatin1String("\t3")),
          "B ToC line has dot leaders and the page after a right tab", QString(tocLine.text()).replace(QLatin1Char('\t'), QLatin1String("<TAB>")));
    check(PrintLayout::pageOf(r.doc.get(), findText(*r.doc, QStringLiteral("Contents")).position()) == 2,
          "B Contents on page 2");
    {
        const QTextBlock t = findText(*r.doc, QStringLiteral("The Harbor"));
        const qreal y = r.doc->documentLayout()->blockBoundingRect(t).top();
        check(t.isValid() && y > r.doc->pageSize().height() / 5, "B the title sits lower on the title page", QString::number(y));
        QScopedPointer<QTextDocument> cl(PrintLayout::copyForPrint(*r.doc));
        PrintLayout::preparePages(cl.data(), pageOf(layout));
        const qreal yc = cl->documentLayout()->blockBoundingRect(findText(*cl, QStringLiteral("The Harbor"))).top();
        check(qAbs(yc - y) < 1, "B ... also in the copy that is printed", QString::number(yc));
    }
    check(findText(*r.doc, QStringLiteral("Figure 2.1. Swans")).isValid(), "B caption numbered for chapter 2");
    int harborTitles = 0;
    for (QTextBlock b = r.doc->begin(); b.isValid(); b = b.next()) {
        harborTitles += b.text() == QLatin1String("Harbor") ? 1 : 0;
    }
    check(harborTitles == 1, "B a first heading repeating the chapter title is not doubled", QString::number(harborTitles));
    bool hasImage = false;
    for (QTextBlock b = r.doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().isImageFormat()) {
                const QString n = it.fragment().charFormat().toImageFormat().name();
                hasImage = !r.doc->resource(QTextDocument::ImageResource, QUrl(n)).isNull();
            }
        }
    }
    check(hasImage, "B the picture comes along");

    BookExport::Options off;
    off.toc = off.titlePage = off.figureNumbers = false;
    BookExport::Result r2 = BookExport::build(book, off, pageOf(layout), font);
    check(r2.toc.isEmpty() && r2.doc->begin().text() == QLatin1String("Harbor")
              && r2.doc->begin().blockFormat().pageBreakPolicy() == QTextFormat::PageBreak_Auto,
          "B options off: no title page or contents, starts with chapter 1", r2.doc->begin().text());
    const QTextBlock bare = findText(*r2.doc, QStringLiteral("Swans"));
    check(bare.isValid() && bare.text() == QLatin1String("Swans"), "B figure numbering off removes the labels", bare.text());

    // ------------------------------------------------------------ P
    const QString pdf = tmp.path() + QStringLiteral("/book.pdf");
    int pages = 0;
    QString err;
    check(BookExport::writePdf(book, opt, layout, font, pdf, &pages, &err), "P book PDF written", err);
    check(readAll(pdf).startsWith("%PDF") && pages == birdsPage && pdfPages(pdf) == pages,
          "P one PDF, pages numbered through the book", QStringLiteral("%1 %2").arg(pages).arg(pdfPages(pdf)));
    {
        // Print Book paints the same document onto the chosen printer.
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        const QString printed = tmp.path() + QStringLiteral("/printed.pdf");
        printer.setOutputFileName(printed);
        printer.setPageLayout(layout);
        const int n = BookExport::paint(*r.doc, &printer, opt);
        check(n == pages && pdfPages(printed) == pages, "P printing uses the same layout", QString::number(n));
    }
    if (!qEnvironmentVariableIsEmpty("ZW_PDF_OUT")) {
        QFile::remove(qEnvironmentVariable("ZW_PDF_OUT"));
        QFile::copy(pdf, qEnvironmentVariable("ZW_PDF_OUT"));
    }
    check(!BookExport::writePdf(BookManifest(), opt, layout, font, tmp.path() + QStringLiteral("/none.pdf"), nullptr, &err)
              && !err.isEmpty(),
          "P an empty book is an error", err);

    // ------------------------------------------------------------ E
    const QString epub = tmp.path() + QStringLiteral("/book.epub");
    QStringList skipped;
    check(BookExport::writeEpub(book, opt, epub, &err, &skipped), "E EPUB written", err);
    const QByteArray zip = readAll(epub);
    check(zip.mid(30, 8) == "mimetype" && zip.at(8) == 0 && zip.at(9) == 0 && zip.mid(38, 20) == "application/epub+zip",
          "E mimetype is the first member, stored");
    const QStringList files = members(epub);
    for (const char *f : {"META-INF/container.xml", "OEBPS/content.opf", "OEBPS/nav.xhtml", "OEBPS/style.css",
                          "OEBPS/title.xhtml", "OEBPS/ch01.xhtml", "OEBPS/ch02.xhtml", "OEBPS/images/c2-1.png"}) {
        check(files.contains(QLatin1String(f)), "E member present", QLatin1String(f));
    }
    check(!files.contains(QStringLiteral("OEBPS/ch03.xhtml")) && skipped.size() == 1, "E missing chapter left out");
    const QString css = member(epub, QStringLiteral("OEBPS/style.css"));
    check(css.contains(QLatin1String("margin-left:48.0px;text-indent:30.0px;")), "E paragraph indents in the CSS", css);
    check(css.contains(QLatin1String("font-style:italic")), "E named style (Caption) in the CSS");
    {
        // K: code. A run of Code Block paragraphs is one <pre><code>, tab and
        // spaces exact; inline code is <code>; both monospace in the CSS.
        const QString ch2 = member(epub, QStringLiteral("OEBPS/ch02.xhtml"));
        check(ch2.contains(QRegularExpression(QStringLiteral("<pre[^>]*><code>int main\\(\\) \\{\n\t")))
              && ch2.contains(QStringLiteral("return  a &lt; b &amp;&amp; c;\n}</code></pre>")),
              "K a Code Block is <pre><code> with its tab and spaces", ch2.mid(ch2.indexOf(QLatin1String("<pre"))));
        check(ch2.contains(QStringLiteral("<code>make  -j4</code> &amp; &lt;wait&gt;.")),
              "K inline code is <code>, escaped, with its run of spaces");
        check(css.contains(QLatin1String("pre { font-family: monospace")) && css.contains(QLatin1String("white-space: pre-wrap")),
              "K the CSS keeps code monospace and its whitespace");
        check(css.contains(QLatin1String("code { font-family: monospace; font-size: 0.95em; white-space: pre-wrap;")),
              "K inline code CSS uses white-space: pre-wrap so space runs do not collapse");
        check(css.count(QLatin1String("background: #eeeeee; background: rgba(128, 128, 128, 0.13);")) == 2,
              "K code and code blocks have a see-through shade, readable on a dark page");
        QXmlStreamReader xr(ch2);
        while (!xr.atEnd()) {
            xr.readNext();
        }
        check(!xr.hasError(), "K the chapter is well-formed XHTML", xr.errorString());
    }
    {
        // The joined book keeps the code paragraphs, and the printed copy shades them.
        int codeBlocks = 0;
        for (QTextBlock b = r.doc->begin(); b.isValid(); b = b.next()) {
            codeBlocks += ParagraphStyles::isCodeBlock(b.blockFormat()) ? 1 : 0;
        }
        check(codeBlocks == 3, "K the joined book keeps the 3 Code Block paragraphs", QString::number(codeBlocks));
        QScopedPointer<QTextDocument> cl(PrintLayout::copyForPrint(*r.doc));
        const QTextBlock cb = findText(*cl, QStringLiteral("int main"));
        check(cb.isValid() && cb.blockFormat().background().color() == ParagraphStyles::printCodeShade(),
              "K the book PDF's copy shades the code light gray");
    }
    const QString ch2 = member(epub, QStringLiteral("OEBPS/ch02.xhtml"));
    check(ch2.contains(QLatin1String("Figure 2.1. Swans")) && ch2.contains(QLatin1String("class=\"caption"))
              && ch2.contains(QLatin1String("<img src=\"images/c2-1.png\"")) && ch2.contains(QLatin1String("<h1>Birds</h1>")),
          "E chapter 2: title, picture, numbered caption", ch2.left(600));
    {
        // Q: the equation, at the size of the text around it (it is a 600 dpi picture).
        const qsizetype at = ch2.indexOf(QLatin1String("<img src=\"images/c2-2.png\""));
        const QString tag = at < 0 ? QString() : ch2.mid(at, ch2.indexOf(QLatin1Char('>'), at) - at + 1);
        const qreal em = QRegularExpression(QStringLiteral("width:([0-9.]+)em;height:auto;")).match(tag).captured(1).toDouble();
        check(qAbs(em - Equation::parse(kLift, 12).size().width() / 12.0) < 0.02, "Q sized in em, like its text", tag);
        check(tag.contains(QLatin1String("alt=\"L = \\frac{1}{2} \\rho v^2 S C_L \\quad \\text{&quot;if&quot; } \\alpha &lt; \\alpha_s\"")),
              "Q the LaTeX is the alt text", tag);
        QProcess unzip;
        unzip.start(QStringLiteral("unzip"), {QStringLiteral("-p"), epub, QStringLiteral("OEBPS/images/c2-2.png")});
        unzip.waitForFinished(15000);
        const QImage img = QImage::fromData(unzip.readAllStandardOutput());
        check(!img.isNull() && !img.hasAlphaChannel() && img.pixel(0, 0) == qRgb(255, 255, 255), "Q on white, readable on a dark page");
        check(ch2.contains(QLatin1String("<img src=\"images/c2-1.png\" alt=\"\"/>")), "Q other pictures as before");
    }
    {
        // Q: $$…$$ in a Markdown chapter is an equation in the book.
        const QString folder = tmp.path() + QStringLiteral("/Math");
        write(folder + QStringLiteral("/01 Math.md"), "# Math\n\nIt costs $5.\n\nThe angle $x_1$ and $\\frac{a}{b}$ here.\n\n$$\n\\sin^2 x_1 +\n\\cos^2 x_1 = 1\n$$\n\n$$y \\tag{1}$$\n\n$$z \\tag{3a}$$\n\nEnd.\n");
        const BookManifest math = BookManifest::fromFolder(folder);
        const QString file = tmp.path() + QStringLiteral("/math.epub");
        check(BookExport::writeEpub(math, opt, file, &err), "Q EPUB of a Markdown chapter", err);
        const QString ch1 = member(file, QStringLiteral("OEBPS/ch01.xhtml"));
        check(ch1.contains(QLatin1String("alt=\"\\sin^2 x_1 + \\cos^2 x_1 = 1\"")) && ch1.contains(QLatin1String("It costs $5."))
                  && !ch1.contains(QLatin1String("$$")),
              "Q its equation is a picture", ch1.right(400));
        const BookExport::Result joined = BookExport::build(math, opt, pageOf(layout), font);
        const QList<QTextImageFormat> pictures = Images::imageFormats(joined.doc.get());
        check(pictures.size() == 5 && !Equations::latexOf(pictures.constLast()).isEmpty() && !Images::isInText(pictures.constLast()),
              "Q also in the joined book (PDF, print)");
        const QString all = joined.doc->toPlainText();
        check(all.contains(QStringLiteral("\t\uFFFC\t(1.1)\n")) && all.contains(QStringLiteral("\t\uFFFC\t(3a)\n")), "Q numbered by chapter, or as given", all);
        check(ch1.contains(QLatin1String("<p class=\"equation p1\"><span class=\"equation-number\">(1.1)</span><img "))
                  && ch1.contains(QLatin1String("<span class=\"equation-number\">(3a)</span><img ")),
              "Q numbered in the EPUB", ch1.right(700));
        check(Images::isInText(pictures.value(0)) && Images::isInText(pictures.value(1))
                  && pictures.value(1).verticalAlignment() == QTextCharFormat::AlignMiddle,
              "Q and $…$ in its line");
        // On the baseline: lowered by its depth, in em.
        const Equation x1 = Equation::parse(QStringLiteral("x_1"), 12, Equation::Style::Inline);
        const auto low = QRegularExpression(QStringLiteral("The angle <img [^>]*alt=\"x_1\" style=\"width:[0-9.]+em;height:auto;vertical-align:-([0-9.]+)em;\"/> and <img ")).match(ch1);
        check(qAbs(low.captured(1).toDouble() - x1.descent() / 12.0) < 0.01, "Q $…$ in the EPUB stands on the baseline", ch1);
    }
    const QString nav = member(epub, QStringLiteral("OEBPS/nav.xhtml"));
    check(nav.contains(QLatin1String("epub:type=\"toc\"")) && nav.contains(QLatin1String("1. Harbor"))
              && nav.contains(QLatin1String("ch01.xhtml#s1\">Morning")) && nav.contains(QLatin1String("ch01.xhtml#s2\">At night")) && !nav.contains(QLatin1String("01 Harbor")),
          "E nav lists chapters and headings", nav);
    const QString opf = member(epub, QStringLiteral("OEBPS/content.opf"));
    check(opf.contains(QLatin1String("version=\"3.0\"")) && opf.contains(QLatin1String("dcterms:modified"))
              && opf.contains(QLatin1String("<itemref idref=\"nav\"/>")),
          "E package: EPUB 3, modified date, contents in the reading order");
    for (const QString &f : files) {
        if (f.endsWith(QLatin1String(".xhtml")) || f.endsWith(QLatin1String(".opf")) || f.endsWith(QLatin1String(".xml"))) {
            QXmlStreamReader x(member(epub, f));
            while (!x.atEnd()) {
                x.readNext();
            }
            check(!x.hasError(), "E well-formed XML", f + QLatin1Char(' ') + x.errorString());
        }
    }
    if (!qEnvironmentVariableIsEmpty("ZW_EPUB_OUT")) {
        QFile::remove(qEnvironmentVariable("ZW_EPUB_OUT"));
        QFile::copy(epub, qEnvironmentVariable("ZW_EPUB_OUT"));
    }
    const QString epub2 = tmp.path() + QStringLiteral("/bare.epub");
    check(BookExport::writeEpub(book, off, epub2, &err), "E options off written", err);
    const QString opf2 = member(epub2, QStringLiteral("OEBPS/content.opf"));
    check(!members(epub2).contains(QStringLiteral("OEBPS/title.xhtml")) && !opf2.contains(QLatin1String("<itemref idref=\"nav\"/>"))
              && member(epub2, QStringLiteral("OEBPS/ch02.xhtml")).contains(QLatin1String(">Swans<"))
              && !member(epub2, QStringLiteral("OEBPS/ch02.xhtml")).contains(QLatin1String("Figure")),
          "E options off: no title page, contents not in the reading order, no labels");
    if (!qEnvironmentVariableIsEmpty("ZW_EPUB_OUT")) {
        const QString o2 = qEnvironmentVariable("ZW_EPUB_OUT").replace(QLatin1String(".epub"), QLatin1String("-bare.epub"));
        QFile::remove(o2);
        QFile::copy(epub2, o2);
    }

    // ------------------------------------------------------------ C (1.11.1, M1 + M3)
    // A book with a Contents chapter: its table is the only one, in its place,
    // with entries and page numbers; the Contents chapter is not numbered.
    {
        const QString cdir = tmp.path() + QStringLiteral("/Book C");
        QDir().mkpath(cdir);
        {
            // A saved Contents chapter whose old table came back as plain text,
            // as LibreOffice-edited files do: "1. Contents<TAB>3", a stray "3".
            QTextDocument d;
            QTextCursor c(&d);
            c.insertText(QStringLiteral("1. Contents\t3"));
            c.insertBlock();
            c.insertText(QStringLiteral("3"));
            check(DocumentIo::save(&d, cdir + QStringLiteral("/00 Contents.odt"), DocumentIo::Format::Odt),
                  "C setup: Contents chapter saved");
        }
        write(cdir + QStringLiteral("/01 Alpha.md"), "# Alpha\n\nA.\n\n## First\n\nText.\n");
        write(cdir + QStringLiteral("/02 Beta.md"), "# Beta\n\nB.\n");
        BookManifest cb = BookManifest::fromFolder(cdir);
        cb.setTitle(QStringLiteral("Book C"));
        check(cb.contentsIndex() == 0 && cb.chapterNumber(0) == 0 && cb.chapterNumber(1) == 1 && cb.chapterNumber(2) == 2,
              "C the Contents chapter is not numbered; Alpha is chapter 1");
        BookExport::Result rc = BookExport::build(cb, BookExport::Options(), pageOf(layout), font);
        const QStringList ct = tocOf(rc);
        check(ct.size() == 3 && ct.value(0).startsWith(QLatin1String("1:1. Alpha@")) && ct.value(1).startsWith(QLatin1String("2:First@"))
                  && ct.value(2).startsWith(QLatin1String("1:2. Beta@")),
              "C one ToC: Alpha is 1, the Contents chapter is not listed", ct.join(QStringLiteral(" | ")));
        int contentsHeads = 0;
        bool stray = false;
        for (QTextBlock b = rc.doc->begin(); b.isValid(); b = b.next()) {
            contentsHeads += b.text() == QLatin1String("Contents") ? 1 : 0;
            stray = stray || b.text().trimmed() == QLatin1String("3") || b.text().startsWith(QLatin1String("1. Contents"));
        }
        check(contentsHeads == 1, "C no second, automatic ToC", QString::number(contentsHeads));
        check(!stray, "C the Contents page shows its entries, not the saved leftovers");
        const QTextBlock head = findText(*rc.doc, QStringLiteral("Contents"));
        const QTextBlock first = head.next();
        check(first.isValid() && first.text().startsWith(QLatin1String("1. Alpha")) && first.text().contains(QLatin1Char('\t')),
              "C entries follow the Contents heading, with page numbers", first.text());
        check(PrintLayout::pageOf(rc.doc.get(), head.position()) == 2, "C Contents after the title page");
        check(rc.toc.value(0).page == 3 && rc.toc.value(0).chapter == 1, "C Alpha on page 3",
              QString::number(rc.toc.value(0).page));
        BookExport::Options noToc;
        noToc.toc = false;
        BookExport::Result rn = BookExport::build(cb, noToc, pageOf(layout), font);
        check(!findText(*rn.doc, QStringLiteral("Contents")).isValid() && rn.chapters == 2,
              "C ToC off leaves the Contents chapter out");
    }

    // ------------------------------------------------------------ M (1.35.4)
    // Markdown pictures: found from the chapter's file, only inside the book.
    {
        const QString mdir = tmp.path() + QStringLiteral("/Book M");
        QDir().mkpath(mdir + QStringLiteral("/images"));
        QImage img(3000, 1500, QImage::Format_RGB32);
        img.fill(Qt::blue);
        check(img.save(mdir + QStringLiteral("/images/a b.png")) && img.save(tmp.path() + QStringLiteral("/private.png")),
              "M setup: pictures");
        QFile::link(tmp.path() + QStringLiteral("/private.png"), mdir + QStringLiteral("/images/link.png"));
        write(mdir + QStringLiteral("/01 One.md"),
              "# One\n\n![in](images/a%20b.png)\n\n![again](images/a%20b.png)\n\n![up](../private.png)\n\n![abs]("
                  + tmp.path().toUtf8()
                  + "/private.png)\n\n![link](images/link.png)\n\n![dev](/dev/zero)\n\n![web](https://example.com/x.png)\n\nEnd.\n");
        const BookManifest mb = BookManifest::fromFolder(mdir);
        const QString mepub = tmp.path() + QStringLiteral("/m.epub");
        QStringList left;
        check(BookExport::writeEpub(mb, BookExport::Options(), mepub, &err, nullptr, &left), "M EPUB written", err);
        const QString mch = member(mepub, QStringLiteral("OEBPS/ch01.xhtml"));
        check(mch.count(QLatin1String("<img ")) == 2 && mch.contains(QLatin1String("End.")), "M only the book's own picture, twice", mch);
        check(left.size() == 5, "M the others are reported", left.join(QLatin1Char(' ')));
        const BookExport::Result rm = BookExport::build(mb, BookExport::Options(), pageOf(layout), font);
        const QList<QTextImageFormat> mf = Images::imageFormats(rm.doc.get());
        check(mf.size() == 2 && rm.picturesLeft.size() == 5, "M the same in PDF and print", QString::number(mf.size()));
        const double width = PrintLayout::textWidth(pageOf(layout));
        check(!mf.isEmpty() && mf.last().width() > 0 && mf.last().width() <= width + 1
                  && qAbs(mf.last().width() / mf.last().height() - 2.0) < 0.05
                  && !rm.doc->resource(QTextDocument::ImageResource, QUrl(mf.last().name())).isNull(),
              "M a wide picture fits the page");
    }

    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
